#include "../Engine/MacAudioDevices.h"
#include "SettingsWindow.h"
#include "../Controllers/Push2Controller.h"
#include "../Controllers/DDJ400Controller.h"

namespace torna
{
    namespace
    {
        // Onglet DJ & contrôleurs
        class DJSettings : public juce::Component, private juce::Timer
        {
        public:
            explicit DJSettings (Studio& s) : studio (s)
            {
                auto pairs = [this] (juce::ComboBox& b, bool allowNone)
                {
                    b.clear();
                    int numOut = 2;
                    if (auto* d = studio.deviceManager.getCurrentAudioDevice()) numOut = std::max (2, d->getActiveOutputChannels().countNumberOfSetBits());
                    if (allowNone) b.addItem ("Aucune", 1);
                    if (allowNone) b.addItem ("Split : gauche = master, droite = casque (sortie stereo seule)", 100);
                    for (int p = 0; p < std::max (2, numOut / 2); ++p)
                        b.addItem ("Sorties " + juce::String (p * 2 + 1) + "/" + juce::String (p * 2 + 2), p + 2);
                };
                pairs (mainPair, false);
                pairs (cuePair, true);
                mainPair.setSelectedId (studio.engine.mainOutPair.load() + 2, juce::dontSendNotification);
                cuePair.setSelectedId (studio.engine.cueOutPair.load() == -2 ? 100 : studio.engine.cueOutPair.load() + 2, juce::dontSendNotification);
                mainPair.onChange = [this] { studio.engine.mainOutPair = mainPair.getSelectedId() - 2; };
                cuePair.onChange = [this] { studio.engine.cueOutPair = cuePair.getSelectedId() == 100 ? -2 : cuePair.getSelectedId() - 2; };

                autoDDJ.setToggleState (studio.autoDDJAudio, juce::dontSendNotification);
                autoDDJ.onClick = [this] { studio.autoDDJAudio = autoDDJ.getToggleState(); };
                invert.setToggleState (studio.ddj && studio.ddj->invertTempo.load(), juce::dontSendNotification);
                invert.onClick = [this] { if (studio.ddj) studio.ddj->invertTempo = invert.getToggleState(); studio.settings->setValue ("ddjInvertTempo", invert.getToggleState()); };
                useDDJ.onClick = [this] { studio.routeAudioToDDJ (true); };

                waveMode.addItemList ({ "3 bandes (Rekordbox)", "RGB", "Bleu" }, 1);
                waveMode.setSelectedItemIndex (studio.waveColourMode, juce::dontSendNotification);
                waveMode.onChange = [this] { studio.waveColourMode = waveMode.getSelectedItemIndex(); };

                metroLevel.setRange (0, 1);
                metroLevel.setValue (studio.engine.metronomeLevel.load(), juce::dontSendNotification);
                metroLevel.onValueChange = [this] { studio.engine.metronomeLevel = (float) metroLevel.getValue(); };
                metroLevel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);

                // pré-écoute casque : enceintes / casque sur deux cartes (carte agrégée) ou une carte 4 sorties
                devs = macaudio::outputDevices();
                for (int i = 0; i < (int) devs.size(); ++i)
                {
                    const auto label = devs[(size_t) i].name + (devs[(size_t) i].bluetooth ? "  [Bluetooth]" : "") + " (" + juce::String (devs[(size_t) i].outputs) + " sorties)";
                    spkDev.addItem (label, i + 1); hpDev.addItem (label, i + 1);
                    if (devs[(size_t) i].uid == studio.speakersUid
                        || (studio.speakersUid.isEmpty() && (devs[(size_t) i].name.containsIgnoreCase ("Scarlett") || devs[(size_t) i].name.containsIgnoreCase ("Focusrite"))))
                        spkDev.setSelectedId (i + 1, juce::dontSendNotification);
                    if (studio.headphonesUid.isNotEmpty() ? devs[(size_t) i].uid == studio.headphonesUid
                                                          : ((devs[(size_t) i].uid.startsWith ("BuiltIn") && hpDev.getSelectedId() == 0) || devs[(size_t) i].uid.containsIgnoreCase ("Headphone")))
                        hpDev.setSelectedId (i + 1, juce::dontSendNotification);
                }
                applyHp.onClick = [this]
                {
                    const int a = spkDev.getSelectedId() - 1, b = hpDev.getSelectedId() - 1;
                    if (a < 0 || b < 0) { studio.status ("Choisissez la carte des enceintes et celle du casque"); return; }
                    // ces enceintes deviennent les enceintes choisies : le mode automatique les remet en place à chaque branchement
                    studio.status (studio.setupHeadphones (devs[(size_t) a].uid, devs[(size_t) b].uid));
                    refreshPairs();
                };
                autoHp.onClick = [this] { studio.status (studio.autoHeadphones()); refreshPairs(); };
                macTest.onClick = [this]
                {
                    studio.status (studio.macSpeakersAndHeadphones());
                    autoRoute.setToggleState (studio.autoDJRouting, juce::dontSendNotification);
                    refreshPairs();
                };
                autoRoute.setToggleState (studio.autoDJRouting, juce::dontSendNotification);
                autoRoute.onClick = [this] { studio.autoDJRouting = autoRoute.getToggleState(); if (studio.autoDJRouting) studio.checkDJRouting(); refreshPairs(); };
                refreshPairs = [this, pairs]
                {
                    pairs (mainPair, false); pairs (cuePair, true);
                    mainPair.setSelectedId (studio.engine.mainOutPair.load() + 2, juce::dontSendNotification);
                    cuePair.setSelectedId (studio.engine.cueOutPair.load() == -2 ? 100 : studio.engine.cueOutPair.load() + 2, juce::dontSendNotification);
                };

                for (int p = 0; p < 4; ++p) inPair.addItem ("Entrees " + juce::String (p * 2 + 1) + "/" + juce::String (p * 2 + 2), p + 1);
                inPair.setSelectedItemIndex (studio.dj.aux.inputPair.load(), juce::dontSendNotification);
                inPair.onChange = [this] { studio.dj.aux.inputPair = inPair.getSelectedItemIndex(); };
                useOP1.onClick = [this]
                {
                    if (! studio.routeOP1Input())
                        studio.status ("Carte son OP-1 introuvable : l'OP-1 Field est une carte son USB ; avec l'OP-1 original, reliez sa sortie jack a l'entree de votre carte son et choisissez la paire d'entrees ci-dessus");
                };
                clockBtn.onClick = [this]
                {
                    juce::PopupMenu m;
                    m.addItem (1, "Horloge MIDI active", true, studio.midiClockOn.load());
                    m.addSeparator();
                    const auto outs = juce::MidiOutput::getAvailableDevices();
                    const auto extra = studio.midiClockExtraTargets();
                    const auto active = studio.midiClockOutputs();
                    for (int i = 0; i < outs.size(); ++i)
                    {
                        const auto n = outs[i].name;
                        if (n.containsIgnoreCase ("Push") || n.containsIgnoreCase ("DDJ")) continue;
                        const bool auto_ = n.containsIgnoreCase ("OP-1") || n.containsIgnoreCase ("OP-Z") || n.containsIgnoreCase ("OP-XY");
                        m.addItem (100 + i, n + (auto_ ? "  (auto)" : ""), ! auto_, auto_ || extra.contains (n));
                    }
                    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&clockBtn), [this, outs, extra] (int r)
                    {
                        if (r == 1) studio.midiClockOn = ! studio.midiClockOn.load();
                        if (r >= 100) { const auto n = outs[r - 100].name; studio.setMidiClockTarget (n, ! extra.contains (n)); }
                    });
                };
                autoGain.setToggleState (studio.dj.autoGainOn.load(), juce::dontSendNotification);
                autoGain.onClick = [this]
                {
                    studio.dj.autoGainOn = autoGain.getToggleState();
                    for (int d = 0; d < 2; ++d) if (auto t = studio.dj.deck (d).getTrack()) studio.dj.deck (d).autoGain = autoGain.getToggleState() ? t->autoGainDb() : 0.0f;
                };
                limiter.setToggleState (studio.dj.limiterOn.load(), juce::dontSendNotification);
                limiter.onClick = [this] { studio.dj.limiterOn = limiter.getToggleState(); };
                autoCues.setToggleState (studio.autoHotCues, juce::dontSendNotification);
                autoCues.onClick = [this] { studio.autoHotCues = autoCues.getToggleState(); };
                autoOP1.setToggleState (studio.settings->getBoolValue ("autoOP1Audio", true), juce::dontSendNotification);
                autoOP1.onClick = [this] { studio.settings->setValue ("autoOP1Audio", autoOP1.getToggleState()); };
                latency.setRange (0, 250, 0.5);
                latency.setValue (studio.engine.inputLatencyMs.load(), juce::dontSendNotification);
                latency.setTextValueSuffix (" ms");
                latency.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
                latency.onValueChange = [this] { studio.engine.inputLatencyMs = (float) latency.getValue(); };

                for (auto* c : std::initializer_list<juce::Component*> { &mainPair, &cuePair, &autoDDJ, &invert, &useDDJ, &waveMode, &metroLevel, &status,
                                                                         &inPair, &useOP1, &clockBtn, &autoGain, &limiter, &autoCues, &autoOP1, &latency,
                                                                         &spkDev, &hpDev, &applyHp, &autoHp, &autoRoute, &macTest })
                    addAndMakeVisible (c);
                status.setJustificationType (juce::Justification::topLeft);
                status.setColour (juce::Label::textColourId, Theme::textDim);
                timerCallback();
                startTimer (1000);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (Theme::bg);
                g.setColour (Theme::text); g.setFont (Theme::font (13.0f));
                for (auto& [c, label] : std::initializer_list<std::pair<juce::Component*, const char*>> {
                         { &spkDev, "Carte des ENCEINTES" }, { &hpDev, "Carte du CASQUE" },
                         { &mainPair, "Sortie MASTER" }, { &cuePair, "Sortie CASQUE (CUE)" }, { &waveMode, "Couleurs des formes d'onde" },
                         { &metroLevel, "Volume du metronome" }, { &inPair, "Entree OP-1 / ligne" }, { &clockBtn, "Horloge MIDI" },
                         { &latency, "Latence de capture" } })
                    g.drawText (label, 16, c->getY(), 200, c->getHeight(), juce::Justification::centredLeft);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (16);
                auto row = [&] (juce::Component& c, bool labelled)
                {
                    auto rr = r.removeFromTop (28);
                    r.removeFromTop (8);
                    if (labelled) rr.removeFromLeft (210);
                    c.setBounds (rr.withWidth (std::min (rr.getWidth(), 320)));
                };
                row (spkDev, true); row (hpDev, true);
                {
                    auto b = r.removeFromTop (26); r.removeFromTop (4);
                    b.removeFromLeft (210);
                    b = b.withWidth (std::min (b.getWidth(), 420));
                    applyHp.setBounds (b.removeFromLeft (b.getWidth() / 2).reduced (2, 0));
                    autoHp.setBounds (b.reduced (2, 0));
                }
                row (autoRoute, true);
                row (macTest, true);
                autoRoute.setTooltip ("Comme une DDJ-400 : Scarlett branchee = enceintes, casque sur la prise du Mac = pre-ecoute. Casque debranche = enceintes seules.");
                macTest.setTooltip ("Pour tester sans Scarlett : le public entend les haut-parleurs du MacBook, vous le casque branche sur le Mac.");
                row (mainPair, true); row (cuePair, true);
                row (inPair, true); row (useOP1, true); row (autoOP1, true); row (latency, true); row (clockBtn, true);
                row (autoGain, true); row (limiter, true); row (autoCues, true);
                row (waveMode, true); row (metroLevel, true);
                row (useDDJ, true); row (autoDDJ, true); row (invert, true);
                status.setBounds (r);
            }

        private:
            Studio& studio;
            juce::ComboBox mainPair, cuePair, waveMode;
            juce::ToggleButton autoDDJ { "Basculer automatiquement sur la carte son du DDJ-400" },
                               invert { "Inverser le sens du tempo du DDJ-400" };
            juce::TextButton useDDJ { "Utiliser la carte son du DDJ-400 maintenant" };
            juce::ComboBox inPair, spkDev, hpDev;
            juce::TextButton applyHp { "Configurer enceintes + casque" }, autoHp { "Auto (Scarlett + casque du Mac)" };
            juce::TextButton macTest { "Test : haut-parleurs du Mac + casque du Mac" };
            juce::ToggleButton autoRoute { "Auto : enceintes choisies + casque du Mac" };
            std::vector<macaudio::OutputDevice> devs;
            std::function<void()> refreshPairs;
            juce::TextButton useOP1 { "Utiliser l'OP-1 comme entree audio" }, clockBtn { "Sorties de l'horloge MIDI..." };
            juce::ToggleButton autoGain { "Auto-gain (meme volume percu pour tous les morceaux)" },
                               limiter { "Limiteur sur la sortie master DJ" },
                               autoCues { "Hot cues automatiques sur les phrases (morceaux non prepares)" },
                               autoOP1 { "Brancher automatiquement l'OP-1 (audio + horloge)" };
            juce::Slider latency;
            juce::Slider metroLevel;
            juce::Label status;

            void timerCallback() override
            {
                juce::String s;
                auto* d = studio.deviceManager.getCurrentAudioDevice();
                s << "Carte son : " << (d ? d->getName() + " (" + juce::String (d->getActiveOutputChannels().countNumberOfSetBits()) + " sorties, "
                                              + juce::String (d->getCurrentSampleRate(), 0) + " Hz, " + juce::String (d->getCurrentBufferSizeSamples()) + " ech.)"
                                          : juce::String ("aucune")) << "\n";
                s << "Push 2 : " << (studio.push && studio.push->isConnected() ? "connecte" : "non detecte")
                  << (studio.push && studio.push->isDisplayConnected() ? " - ecran USB actif" : "") << "\n";
                s << "OP-1 : " << (studio.op1Connected() ? "connecte" : "non detecte");
                const auto clk = studio.midiClockOutputs();
                s << "   |   Horloge MIDI -> " << (clk.isEmpty() ? juce::String ("aucune sortie") : clk.joinIntoString (", ")) << "\n";
                s << "DDJ-400 : " << (studio.ddj && studio.ddj->isConnected() ? "connecte" : "non detecte") << " (optionnel)\n\n";
                s << "Casque : avec une carte son 4 sorties, sorties 1/2 = enceintes et 3/4 = casque (pre-ecoute CUE).\n"
                     "OP-1 : entree audio dans la voie AUX, horloge MIDI pour caler ses sequenceurs, encodeurs = filtres / crossfader.\n"
                     "Fermez Ableton Live : il bloque l'acces au Push 2.";
                status.setText (s, juce::dontSendNotification);
            }
        };
    }

    SettingsWindow::SettingsWindow (Studio& s, int initialTab)
        : DocumentWindow ("Reglages - TornaDAW", Theme::bg, juce::DocumentWindow::closeButton), studio (s)
    {
        setUsingNativeTitleBar (true);
        tabs = std::make_unique<juce::TabbedComponent> (juce::TabbedButtonBar::TabsAtTop);
        tabs->setColour (juce::TabbedComponent::backgroundColourId, Theme::bg);

        auto* audio = new juce::AudioDeviceSelectorComponent (studio.deviceManager, 0, 8, 2, 8, true, false, true, false);
        tabs->addTab ("Audio / MIDI", Theme::panel, audio, true);

        auto pedal = appDataDir().getChildFile ("plugin-scan-crash.txt");
        auto* pl = new juce::PluginListComponent (studio.pluginFormats, studio.knownPlugins, pedal, studio.settings.get(), true);
        pl->setNumberOfThreadsForScanning (4);   // chaque plugin est scanné dans sa propre copie de TornaDAW : 4 à la fois
        tabs->addTab ("Plugins VST3 / AU", Theme::panel, pl, true);

        tabs->addTab ("DJ & controleurs", Theme::panel, new DJSettings (studio), true);
        tabs->setCurrentTabIndex (initialTab);
        tabs->setSize (760, 600);
        setContentOwned (tabs.release(), true);
        setResizable (true, false);
        centreWithSize (760, 600);
        setVisible (true);
    }

    void SettingsWindow::showTab (int t)
    {
        if (auto* tc = dynamic_cast<juce::TabbedComponent*> (getContentComponent())) tc->setCurrentTabIndex (t);
        toFront (true);
    }

    void SettingsWindow::closeButtonPressed()
    {
        studio.savePluginList();
        studio.settings->saveIfNeeded();
        setVisible (false);
        if (onClose) onClose();
    }
}

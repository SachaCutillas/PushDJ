#include "MainComponent.h"
#include "../Controllers/Push2Controller.h"

namespace pushdj
{
    namespace Menu
    {
        enum
        {
            New = 1, Open, Save, SaveAs, ExportWav, ImportMidi, ExportMidi,
            Undo = 20, Redo, Quantize, Double, ClearPattern,
            AddSynth = 40, AddSampler, AddSample, AddPluginBase = 1000, AddDrumBase = 3000,
            NewPattern = 60, ClonePattern, DeletePattern, SelectPatternBase = 5000,
            ViewBase = 80,
            Audio = 100, Plugins, DJ, Metronome, RecQuantize, DDJAudio, CountIn,
            HelpKeys = 120, HelpPush, HelpDDJ
        };
    }

    MainComponent::MainComponent (Studio& s)
        : studio (s), topBar (s), statusBar (s), browser (s), rack (s), pianoRoll (s), playlist (s), session (s), mixer (s), dj (s), prep (s), pushEditor (s)
    {
        addAndMakeVisible (topBar);
        addAndMakeVisible (statusBar);
        addAndMakeVisible (browser);
        for (auto* t : { &upper, &lower })
        {
            t->setTabBarDepth (26);
            t->setOutline (0);
            t->setColour (juce::TabbedComponent::backgroundColourId, Theme::bg);
            addAndMakeVisible (t);
        }
        upper.addTab ("Playlist", Theme::panel, &playlist, false);
        upper.addTab ("Session (Live)", Theme::panel, &session, false);
        upper.addTab ("DJ", Theme::panel, &dj, false);
        upper.addTab (L ("Preparation", "Prep"), Theme::panel, &prep, false);
        upper.addTab ("Push 2", Theme::panel, &pushEditor, false);
        lower.addTab ("Channel Rack", Theme::panel, &rack, false);
        lower.addTab ("Piano Roll", Theme::panel, &pianoRoll, false);
        lower.addTab ("Mixer", Theme::panel, &mixer, false);
        addAndMakeVisible (vBar);
        addAndMakeVisible (hBar);

        vLayout.setItemLayout (0, 140, -1.0, -0.55);
        vLayout.setItemLayout (1, 6, 6, 6);
        vLayout.setItemLayout (2, 120, -1.0, -0.45);
        hLayout.setItemLayout (0, 150, 520, 240);
        hLayout.setItemLayout (1, 5, 5, 5);
        hLayout.setItemLayout (2, 400, -1.0, -1.0);

        auto openPiano = [this] { showView (4); };
        rack.onOpenPianoRoll = openPiano;
        playlist.onOpenPattern = openPiano;
        session.onOpenPattern = openPiano;
        browser.onScanPlugins = [this] { showSettings (1); };

        topBar.onView = [this] (int v) { showView (v); };
        // Push <-> ordinateur : le mode DJ du Push ouvre l'onglet DJ, l'onglet DJ met le Push en mode DJ
        studio.onRequestView = [safe = juce::Component::SafePointer<MainComponent> (this)] (int v)
        {
            if (safe != nullptr && safe->upper.getCurrentTabIndex() != v) safe->showView (v);
        };
        upper.getTabbedButtonBar().addChangeListener (this);
        topBar.isViewActive = [this] (int v) { return isViewActive (v); };
        studio.onStatus = [this, safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::String& msg)
        {
            auto show = [safe, msg] { if (safe != nullptr) safe->statusBar.showHint (msg); };
            if (juce::MessageManager::getInstance()->isThisTheMessageThread()) show();
            else juce::MessageManager::callAsync (show);
        };
        studio.addChangeListener (this);

        // Les boutons / potards ne gardent pas le focus : Espace = lecture partout (comme FL Studio)
        std::function<void (juce::Component&)> noFocus = [&noFocus] (juce::Component& c)
        {
            if (dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<juce::Slider*> (&c) != nullptr
                || dynamic_cast<juce::TabBarButton*> (&c) != nullptr)
                c.setWantsKeyboardFocus (false);
            for (auto* ch : c.getChildren()) noFocus (*ch);
        };
        noFocus (*this);

        setWantsKeyboardFocus (true);
        juce::MenuBarModel::setMacMainMenu (this);
        updateTitle();

        // au démarrage : si l'onglet DJ est déjà affiché, le Push passe directement en mode DJ
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            if (safe == nullptr) return;
            safe->studio.appView = safe->upper.getCurrentTabIndex();
            if (safe->upper.getCurrentTabIndex() == 2 && safe->studio.push != nullptr) safe->studio.push->setDJMode (true, true);
        });
    }

    MainComponent::~MainComponent()
    {
        juce::MenuBarModel::setMacMainMenu (nullptr);
        studio.removeChangeListener (this);
        upper.getTabbedButtonBar().removeChangeListener (this);
        studio.onStatus = nullptr;
        studio.onRequestView = nullptr;
        settingsWindow.reset();
    }

    void MainComponent::paint (juce::Graphics& g) { g.fillAll (Theme::bgDarker); }

    void MainComponent::resized()
    {
        auto r = getLocalBounds();
        topBar.setBounds (r.removeFromTop (46));
        statusBar.setBounds (r.removeFromBottom (22));

        browser.setVisible (browserVisible);
        hBar.setVisible (browserVisible);
        if (browserVisible)
        {
            // mainArea : composant fantôme qui reçoit la zone principale
            juce::Component* h[] = { &browser, &hBar, &mainArea };
            hLayout.layOutComponents (h, 3, r.getX(), r.getY(), r.getWidth(), r.getHeight(), false, true);
            r = mainArea.getBounds();
        }

        lower.setVisible (lowerVisible);
        vBar.setVisible (lowerVisible);
        if (lowerVisible)
        {
            juce::Component* v[] = { &upper, &vBar, &lower };
            vLayout.layOutComponents (v, 3, r.getX(), r.getY(), r.getWidth(), r.getHeight(), true, true);
        }
        else upper.setBounds (r);
    }

    bool MainComponent::isViewActive (int v) const
    {
        if (v == 8) return upper.getCurrentTabIndex() == 3;
        if (v == 9) return upper.getCurrentTabIndex() == 4;
        if (v <= 2) return upper.getCurrentTabIndex() == v;
        if (v <= 5) return lowerVisible && lower.getCurrentTabIndex() == v - 3;
        if (v == 6) return browserVisible;
        return settingsWindow != nullptr && settingsWindow->isVisible();
    }

    void MainComponent::showView (int v)
    {
        if (v <= 2 || v == 8 || v == 9)
        {
            upper.setCurrentTabIndex (v == 8 ? 3 : v == 9 ? 4 : v);
            const bool djLike = v == 2 || v == 8 || v == 9;
            if (djLike && lowerVisible) { lowerVisible = false; lowerHiddenByDJ = true; }
            else if (! djLike && lowerHiddenByDJ) { lowerVisible = true; lowerHiddenByDJ = false; }
        }
        else if (v <= 5)
        {
            if (lowerVisible && lower.getCurrentTabIndex() == v - 3) lowerVisible = false;
            else { lower.setCurrentTabIndex (v - 3); lowerVisible = true; }
            lowerHiddenByDJ = false;
            if (v == 4) pianoRoll.grabKeyboardFocus();
        }
        else if (v == 6) browserVisible = ! browserVisible;
        else if (v == 7) showSettings (0);
        resized();
    }

    void MainComponent::showSettings (int tab)
    {
        if (settingsWindow == nullptr) settingsWindow = std::make_unique<SettingsWindow> (studio, tab);
        else { settingsWindow->setVisible (true); settingsWindow->showTab (tab); }
        settingsWindow->onClose = [this] { browser.refreshPlugins(); };
    }

    void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* src)
    {
        if (src == &upper.getTabbedButtonBar())
        {
            // onglet DJ affiché -> Push en mode DJ ; onglet Session -> Push en Session
            const int tab = upper.getCurrentTabIndex();
            studio.appView = tab;
            if (studio.push != nullptr)
            {
                if (tab == 2) studio.push->setDJMode (true, true);
                else if (tab == 1 && studio.push->isDJMode()) studio.push->setDJMode (false, true);
            }
            return;
        }
        updateTitle();
        menuItemsChanged();
    }

    void MainComponent::updateTitle()
    {
        if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
        {
            auto& p = studio.project;
            w->setName ("PushDJ - " + (p.file.existsAsFile() ? p.file.getFileNameWithoutExtension() : L ("Nouveau projet", "New project")) + (p.dirty ? " *" : ""));
        }
    }

    //==============================================================================
    void MainComponent::confirmDiscard (std::function<void()> then)
    {
        if (! studio.project.dirty) { then(); return; }
        auto opts = juce::MessageBoxOptions()
                        .withIconType (juce::MessageBoxIconType::QuestionIcon)
                        .withTitle ("PushDJ")
                        .withMessage (L ("Enregistrer les modifications du projet ?", "Save changes to the project?"))
                        .withButton (L ("Enregistrer", "Save"))
                        .withButton (L ("Ne pas enregistrer", "Don't save"))
                        .withButton (L ("Annuler", "Cancel"));
        juce::NativeMessageBox::showAsync (opts, [this, then] (int r)
        {
            if (r == 0) save (false, then);
            else if (r == 1) then();
        });
    }

    void MainComponent::save (bool saveAs, std::function<void()> then)
    {
        auto& p = studio.project;
        if (! saveAs && p.file.existsAsFile())
        {
            studio.saveProject (p.file);
            updateTitle();
            if (then) then();
            return;
        }
        chooser = std::make_unique<juce::FileChooser> (L ("Enregistrer le projet", "Save project"), studio.projectsDir().getChildFile ("Projet.pushdj"), "*.pushdj");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this, then] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (! f.hasFileExtension ("pushdj")) f = f.withFileExtension ("pushdj");
            studio.saveProject (f);
            updateTitle();
            if (then) then();
        });
    }

    void MainComponent::open()
    {
        confirmDiscard ([this]
        {
            chooser = std::make_unique<juce::FileChooser> (L ("Ouvrir un projet", "Open a project"), studio.projectsDir(), "*.pushdj;*.tdaw");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                if (fc.getResult().existsAsFile()) studio.loadProject (fc.getResult());
                updateTitle();
            });
        });
    }

    void MainComponent::exportWav()
    {
        auto& p = studio.project;
        auto name = p.file.existsAsFile() ? p.file.getFileNameWithoutExtension() : juce::String ("Export");
        chooser = std::make_unique<juce::FileChooser> (L ("Exporter en WAV", "Export as WAV"), studio.projectsDir().getChildFile (name + ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            studio.exportWav (f.withFileExtension ("wav"));
        });
    }

    //==============================================================================
    bool MainComponent::keyPressed (const juce::KeyPress& k)
    {
        const auto m = k.getModifiers();
        const int code = k.getKeyCode();
        if (code == juce::KeyPress::spaceKey && ! m.isAnyModifierKeyDown()) { studio.engine.togglePlay(); return true; }
        if (m.isCommandDown())
        {
            const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter() != 0 ? k.getTextCharacter() : (juce::juce_wchar) code);
            if (c == 'z') { m.isShiftDown() ? studio.redo() : studio.undo(); return true; }
            if (c == 's') { save (m.isShiftDown()); return true; }
            if (c == 'o') { open(); return true; }
            if (c == 'n') { confirmDiscard ([this] { studio.newProject (true); updateTitle(); }); return true; }
            if (c == 'e') { exportWav(); return true; }
            if (c == ',') { showSettings (0); return true; }
            return false;
        }
        if (code == juce::KeyPress::F4Key) { showView (8); return true; }
        if (code == juce::KeyPress::F5Key) { showView (0); return true; }
        if (code == juce::KeyPress::F6Key) { showView (3); return true; }
        if (code == juce::KeyPress::F7Key) { showView (4); return true; }
        if (code == juce::KeyPress::F8Key) { showView (6); return true; }
        if (code == juce::KeyPress::F9Key) { showView (5); return true; }
        if (code == juce::KeyPress::F10Key) { showView (7); return true; }
        if (code == juce::KeyPress::F11Key) { showView (1); return true; }
        if (code == juce::KeyPress::F12Key) { showView (2); return true; }
        if (! m.isAnyModifierKeyDown())
        {
            const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
            if (c == 'l')
            {
                auto& e = studio.engine;
                e.playMode = e.playMode.load() == PlayMode::Song ? PlayMode::Pattern : PlayMode::Song;
                studio.changed();
                return true;
            }
            if (c == 'r') { studio.engine.recording = ! studio.engine.recording; return true; }
            if (c == 'm') { studio.engine.metronome = ! studio.engine.metronome; return true; }
        }
        return false;
    }

    //==============================================================================
    juce::StringArray MainComponent::getMenuBarNames()
    {
        return { L ("Fichier", "File"), L ("Edition", "Edit"), L ("Ajouter", "Add"), "Patterns", L ("Vue", "View"), "Options", L ("Aide", "Help") };
    }

    static void addItem (juce::PopupMenu& m, int id, const juce::String& text, const juce::String& key = {}, bool enabled = true, bool ticked = false)
    {
        juce::PopupMenu::Item it (text);
        it.itemID = id;
        it.shortcutKeyDescription = key;
        it.isEnabled = enabled;
        it.isTicked = ticked;
        m.addItem (it);
    }

    juce::PopupMenu MainComponent::getMenuForIndex (int idx, const juce::String&)
    {
        juce::PopupMenu m;
        auto& p = studio.project;
        switch (idx)
        {
            case 0:
                addItem (m, Menu::New, L ("Nouveau projet", "New project"), juce::CharPointer_UTF8 ("\xe2\x8c\x98N"));
                addItem (m, Menu::Open, L ("Ouvrir...", "Open..."), juce::CharPointer_UTF8 ("\xe2\x8c\x98O"));
                m.addSeparator();
                addItem (m, Menu::Save, L ("Enregistrer", "Save"), juce::CharPointer_UTF8 ("\xe2\x8c\x98S"));
                addItem (m, Menu::SaveAs, L ("Enregistrer sous...", "Save as..."), juce::CharPointer_UTF8 ("\xe2\x87\xa7\xe2\x8c\x98S"));
                m.addSeparator();
                addItem (m, Menu::ExportWav, L ("Exporter en WAV...", "Export as WAV..."), juce::CharPointer_UTF8 ("\xe2\x8c\x98" "E"));
                addItem (m, Menu::ImportMidi, L ("Importer un fichier MIDI dans le canal selectionne...", "Import a MIDI file into the selected channel..."));
                addItem (m, Menu::ExportMidi, L ("Exporter le pattern en MIDI...", "Export pattern as MIDI..."));
                break;
            case 1:
                addItem (m, Menu::Undo, L ("Annuler", "Undo"), juce::CharPointer_UTF8 ("\xe2\x8c\x98Z"));
                addItem (m, Menu::Redo, L ("Retablir", "Redo"), juce::CharPointer_UTF8 ("\xe2\x87\xa7\xe2\x8c\x98Z"));
                m.addSeparator();
                addItem (m, Menu::Quantize, L ("Quantifier le pattern (canal selectionne)", "Quantize pattern (selected channel)"));
                addItem (m, Menu::Double, L ("Doubler le pattern", "Double pattern"));
                addItem (m, Menu::ClearPattern, L ("Effacer le canal dans le pattern", "Clear channel in pattern"));
                break;
            case 2:
            {
                addItem (m, Menu::AddSynth, "PushDJ Synth");
                addItem (m, Menu::AddSampler, L ("Sampler vide", "Empty sampler"));
                addItem (m, Menu::AddSample, L ("Sample depuis un fichier...", "Sample from file..."));
                juce::PopupMenu drums;
                auto ids = builtinDrumIds();
                for (int i = 0; i < ids.size(); ++i) drums.addItem (Menu::AddDrumBase + i, ids[i].fromFirstOccurrenceOf (":", false, false).toUpperCase());
                m.addSubMenu (L ("Batterie integree", "Built-in drums"), drums);
                juce::PopupMenu plugs;
                auto items = studio.instrumentItems();
                for (int i = 0; i < (int) items.size(); ++i)
                    if (items[(size_t) i].kind == LoadableItem::PluginInstrument) plugs.addItem (Menu::AddPluginBase + i, items[(size_t) i].name);
                m.addSubMenu ("Instruments VST3 / AU", plugs, plugs.getNumItems() > 0);
                break;
            }
            case 3:
                addItem (m, Menu::NewPattern, L ("Nouveau pattern", "New pattern"));
                addItem (m, Menu::ClonePattern, L ("Cloner le pattern courant", "Clone current pattern"));
                addItem (m, Menu::DeletePattern, L ("Supprimer le pattern courant", "Delete current pattern"), {}, p.patterns.size() > 1);
                m.addSeparator();
                for (auto& pat : p.patterns) addItem (m, Menu::SelectPatternBase + pat->id, pat->name, {}, true, pat->id == p.currentPatternId);
                break;
            case 4:
            {
                const char* names[] = { "Playlist", "Session (Live)", "DJ", "Channel Rack", "Piano Roll", "Mixer", Lc ("Navigateur", "Browser"), Lc ("Reglages", "Settings"), Lc ("Preparation du set", "Set preparation") };
                const char* keys[] = { "F5", "F11", "F12", "F6", "F7", "F9", "F8", "F10", "F4" };
                for (int i = 0; i < 9; ++i) addItem (m, Menu::ViewBase + i, names[i], keys[i], true, isViewActive (i));
                break;
            }
            case 5:
                addItem (m, Menu::Audio, "Audio / MIDI...", juce::CharPointer_UTF8 ("\xe2\x8c\x98,"));
                addItem (m, Menu::Plugins, L ("Plugins VST3 / AU (scanner)...", "VST3 / AU plugins (scan)..."));
                addItem (m, Menu::DJ, L ("DJ & controleurs...", "DJ & controllers..."));
                m.addSeparator();
                addItem (m, Menu::Metronome, "Metronome", "M", true, studio.engine.metronome.load());
                addItem (m, Menu::RecQuantize, L ("Quantifier l'enregistrement", "Quantize recording"), {}, true, studio.engine.recordQuantize.load());
                addItem (m, Menu::CountIn, L ("Decompte avant enregistrement", "Count-in before recording"), {}, true, studio.engine.countIn.load());
                m.addSeparator();
                addItem (m, Menu::DDJAudio, L ("Utiliser la carte son du DDJ-400 (master 1/2, casque 3/4)", "Use the DDJ-400 sound card (master 1/2, headphones 3/4)"));
                break;
            case 6:
                addItem (m, Menu::HelpKeys, L ("Raccourcis clavier", "Keyboard shortcuts"));
                addItem (m, Menu::HelpPush, L ("Ableton Push 2 : commandes", "Ableton Push 2: controls"));
                addItem (m, Menu::HelpDDJ, L ("Pioneer DDJ-400 : commandes", "Pioneer DDJ-400: controls"));
                break;
            default: break;
        }
        return m;
    }

    void MainComponent::menuItemSelected (int id, int)
    {
        auto& p = studio.project;
        switch (id)
        {
            case Menu::New: confirmDiscard ([this] { studio.newProject (true); updateTitle(); }); return;
            case Menu::Open: open(); return;
            case Menu::Save: save (false); return;
            case Menu::SaveAs: save (true); return;
            case Menu::ExportWav: exportWav(); return;
            case Menu::ImportMidi:
                chooser = std::make_unique<juce::FileChooser> (L ("Importer MIDI", "Import MIDI"), studio.lastSampleDir, "*.mid;*.midi");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile()) studio.importMidi (fc.getResult(), std::max (0, studio.project.selectedChannel));
                });
                return;
            case Menu::ExportMidi:
                chooser = std::make_unique<juce::FileChooser> (L ("Exporter MIDI", "Export MIDI"), studio.projectsDir().getChildFile ("pattern.mid"), "*.mid");
                chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
                {
                    if (fc.getResult() != juce::File()) studio.exportPatternMidi (studio.project.currentPatternId, fc.getResult().withFileExtension ("mid"));
                });
                return;
            case Menu::Undo: studio.undo(); return;
            case Menu::Redo: studio.redo(); return;
            case Menu::Quantize: if (auto* c = p.selected()) studio.quantizePattern (p.currentPatternId, c->id, TICKS_PER_STEP); return;
            case Menu::Double: studio.doublePattern (p.currentPatternId); return;
            case Menu::ClearPattern:
                if (auto* c = p.selected(); c != nullptr && p.currentPattern() != nullptr)
                {
                    studio.history.snapshot();
                    { const juce::ScopedLock sl (p.lock); p.currentPattern()->notes.erase (c->id); }
                    studio.changed (true);
                }
                return;
            case Menu::AddSynth: studio.addSynthChannel(); return;
            case Menu::AddSampler: studio.addSamplerChannel (nullptr, "Sampler"); return;
            case Menu::AddSample:
                chooser = std::make_unique<juce::FileChooser> (L ("Charger un sample", "Load a sample"), studio.lastSampleDir, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                                      [this] (const juce::FileChooser& fc)
                {
                    for (auto& f : fc.getResults())
                    {
                        studio.lastSampleDir = f.getParentDirectory();
                        studio.addSamplerChannel (studio.loadSample (f));
                    }
                });
                return;
            case Menu::NewPattern: studio.selectPattern (studio.newPattern()); return;
            case Menu::ClonePattern: studio.clonePattern (p.currentPatternId); return;
            case Menu::DeletePattern: studio.deletePattern (p.currentPatternId); return;
            case Menu::Audio: showSettings (0); return;
            case Menu::Plugins: showSettings (1); return;
            case Menu::DJ: showSettings (2); return;
            case Menu::Metronome: studio.engine.metronome = ! studio.engine.metronome; return;
            case Menu::RecQuantize: studio.engine.recordQuantize = ! studio.engine.recordQuantize; return;
            case Menu::CountIn: studio.engine.countIn = ! studio.engine.countIn; return;
            case Menu::DDJAudio: studio.routeAudioToDDJ (true); return;
            case Menu::HelpKeys: case Menu::HelpPush: case Menu::HelpDDJ: showHelp (id - Menu::HelpKeys); return;
            default: break;
        }
        if (id >= Menu::ViewBase && id < Menu::ViewBase + 9) { showView (id - Menu::ViewBase); return; }
        if (id >= Menu::SelectPatternBase) { studio.selectPattern (id - Menu::SelectPatternBase); return; }
        if (id >= Menu::AddDrumBase)
        {
            auto ids = builtinDrumIds();
            if (juce::isPositiveAndBelow (id - Menu::AddDrumBase, ids.size())) studio.addSamplerChannel (studio.resolveSample (ids[id - Menu::AddDrumBase]));
            return;
        }
        if (id >= Menu::AddPluginBase)
        {
            auto items = studio.instrumentItems();
            if (juce::isPositiveAndBelow (id - Menu::AddPluginBase, (int) items.size())) studio.addPluginChannel (items[(size_t) (id - Menu::AddPluginBase)].desc);
        }
    }

    void MainComponent::showHelp (int which)
    {
        juce::String title, text;
        if (which == 0)
        {
            title = L ("Raccourcis clavier", "Keyboard shortcuts");
            text = L ("Espace : lecture / pause\nL : mode PAT / SONG\nR : enregistrement\nM : metronome\n"
                      "F5 Playlist - F6 Channel Rack - F7 Piano Roll - F8 Navigateur - F9 Mixer\nF10 Reglages - F11 Session - F12 DJ - F4 Preparation\n\n"
                      "Cmd+N / O / S / Maj+S : nouveau, ouvrir, enregistrer, enregistrer sous\nCmd+Z / Maj+Cmd+Z : annuler / retablir\nCmd+E : export WAV\n\n"
                      "Piano roll : clic = note, clic droit = effacer, Maj+glisser = selection,\nCmd+A tout, fleches = deplacer/transposer, Cmd+D dupliquer, Suppr effacer\n"
                      "Playlist : clic = peindre le pattern choisi a gauche, Maj+glisser = dupliquer,\nCmd+clic = muter, Cmd+molette = zoom, clic droit = effacer\n"
                      "Mixer : Maj+clic sur un insert = y router le canal selectionne, Alt+clic sur un fader = 0 dB",
                      "Space: play / pause\nL: PAT / SONG mode\nR: record\nM: metronome\n"
                      "F5 Playlist - F6 Channel Rack - F7 Piano Roll - F8 Browser - F9 Mixer\nF10 Settings - F11 Session - F12 DJ - F4 Prep\n\n"
                      "Cmd+N / O / S / Shift+S: new, open, save, save as\nCmd+Z / Shift+Cmd+Z: undo / redo\nCmd+E: export WAV\n\n"
                      "Piano roll: click = note, right-click = delete, Shift+drag = select,\nCmd+A all, arrows = move/transpose, Cmd+D duplicate, Delete removes\n"
                      "Playlist: click = paint the pattern chosen on the left, Shift+drag = duplicate,\nCmd+click = mute, Cmd+wheel = zoom, right-click = delete\n"
                      "Mixer: Shift+click on an insert = route the selected channel to it, Alt+click on a fader = 0 dB");
        }
        else if (which == 1)
        {
            title = "Ableton Push 2";
            text = L ("Fermez Ableton Live, puis branchez le Push 2 (USB + alimentation).\n\n"
                      "SESSION : grille de clips (8 canaux x 8 scenes), boutons de droite = scenes, Stop Clip + pad = stop.\n"
                      "NOTE : batterie = 32 pas + 16 pads de canaux (Layout = 64 pads) ; melodique = clavier en gamme (Scale).\n"
                      "USER : mode DJ (hot cues, boucles, saut de temps, CUE/PLAY/SYNC/PFL des 2 decks), touch strip = volume du deck choisi (MUTE = A, SOLO = B).\n\n"
                      "Device : parametres de l'instrument / des effets (encodeurs). Mix : volumes / pans / inserts.\n"
                      "Browse : instruments, effets, samples, batterie, morceaux DJ, projets.\n"
                      "Clip : longueur, quantification, doubler. Setup : luminosite, sorties.\n"
                      "Play / Record / Automate (PAT-SONG) / Metronome / Tap Tempo / Undo / Delete / Duplicate / Quantize / Double Loop\n"
                      "Fixed Length / New / Capture MIDI / Repeat (note repeat) / Accent / Octave / Page / Shift : comme dans Live.\n"
                      "Encodeur Tempo = BPM, Swing = swing, Master = volume master.",
                      "Quit Ableton Live, then plug in the Push 2 (USB + power).\n\n"
                      "SESSION: clip grid (8 channels x 8 scenes), right-hand buttons = scenes, Stop Clip + pad = stop.\n"
                      "NOTE: drums = 32 steps + 16 channel pads (Layout = 64 pads); melodic = in-key keyboard (Scale).\n"
                      "USER: DJ mode (hot cues, loops, beat jump, CUE/PLAY/SYNC/PFL of both decks), touch strip = volume of the chosen deck (MUTE = A, SOLO = B).\n\n"
                      "Device: instrument / effect parameters (encoders). Mix: volumes / pans / inserts.\n"
                      "Browse: instruments, effects, samples, drums, DJ tracks, projects.\n"
                      "Clip: length, quantize, double. Setup: brightness, outputs.\n"
                      "Play / Record / Automate (PAT-SONG) / Metronome / Tap Tempo / Undo / Delete / Duplicate / Quantize / Double Loop\n"
                      "Fixed Length / New / Capture MIDI / Repeat (note repeat) / Accent / Octave / Page / Shift: same as in Live.\n"
                      "Tempo encoder = BPM, Swing = swing, Master = master volume.");
        }
        else
        {
            title = "Pioneer DDJ-400";
            text = L ("Fermez Rekordbox, puis branchez le DDJ-400 en USB.\nPushDJ bascule automatiquement sur sa carte son : master = sorties 1/2, casque = 3/4.\n\n"
                      "PLAY/PAUSE, CUE (comportement Pioneer), BEAT SYNC (appui long = le DAW suit ce deck)\n"
                      "Jog : dessus = scratch (mode vinyl), cote = pitch bend, Shift + jog = recherche rapide\n"
                      "TEMPO, plage de tempo (Shift + BEAT SYNC), Quantize (Shift + CUE casque)\n"
                      "LOOP IN / OUT / RELOOP-EXIT, CUE/LOOP CALL < > (memory cues / taille de boucle)\n"
                      "Shift + > = MEMORY (ajouter un memory cue), Shift + < = DELETE\n"
                      "Pads : HOT CUE (Shift = effacer), BEAT JUMP, SAMPLER (joue les 16 premiers canaux du Channel Rack), BEAT LOOP\n"
                      "Mixer : TRIM, EQ 3 bandes, CFX (filtre), faders, crossfader, CUE casque, niveau / mix casque\n"
                      "BEAT FX : selection, < > temps, canal, niveau, ON\n"
                      "BROWSE : tourner = naviguer, appuyer = pre-ecoute au casque, LOAD = charger sur le deck\n"
                      "Shift + BROWSE = changer de dossier source.",
                      "Quit Rekordbox, then plug in the DDJ-400 over USB.\nPushDJ switches to its sound card automatically: master = outputs 1/2, headphones = 3/4.\n\n"
                      "PLAY/PAUSE, CUE (Pioneer behaviour), BEAT SYNC (long press = the DAW follows this deck)\n"
                      "Jog: top = scratch (vinyl mode), side = pitch bend, Shift + jog = fast search\n"
                      "TEMPO, tempo range (Shift + BEAT SYNC), Quantize (Shift + headphone CUE)\n"
                      "LOOP IN / OUT / RELOOP-EXIT, CUE/LOOP CALL < > (memory cues / loop size)\n"
                      "Shift + > = MEMORY (add a memory cue), Shift + < = DELETE\n"
                      "Pads: HOT CUE (Shift = delete), BEAT JUMP, SAMPLER (plays the first 16 Channel Rack channels), BEAT LOOP\n"
                      "Mixer: TRIM, 3-band EQ, CFX (filter), faders, crossfader, headphone CUE, headphone level / mix\n"
                      "BEAT FX: select, < > beats, channel, level, ON\n"
                      "BROWSE: turn = navigate, press = headphone preview, LOAD = load onto the deck\n"
                      "Shift + BROWSE = change source folder.");
        }
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle (title).withMessage (text).withButton ("OK"), nullptr);
    }
}

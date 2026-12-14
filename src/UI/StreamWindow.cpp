#include "StreamWindow.h"

namespace torna
{
    namespace
    {
        juce::String deckName (int d) { return d == 0 ? "A" : "B"; }

        void styleInfo (juce::Label& l, float size = 12.0f)
        {
            l.setColour (juce::Label::textColourId, Theme::textDim);
            l.setFont (Theme::font (size));
            l.setJustificationType (juce::Justification::topLeft);
        }

        //==============================================================================
        // Onglet "A la demande" : YouTube / SoundCloud via yt-dlp
        class SearchTab : public juce::Component, private juce::ListBoxModel
        {
        public:
            explicit SearchTab (Studio& s) : studio (s)
            {
                site.addItem ("YouTube", 1);
                site.addItem ("SoundCloud", 2);
                site.setSelectedId (1, juce::dontSendNotification);
                addAndMakeVisible (site);

                query.setTextToShowWhenEmpty ("Artiste, titre...  (Entree = chercher)", Theme::textDim);
                query.onReturnKey = [this] { runSearch(); };
                addAndMakeVisible (query);

                searchBtn.onClick = [this] { runSearch(); };
                addAndMakeVisible (searchBtn);

                list.setModel (this);
                list.setRowHeight (34);
                list.setColour (juce::ListBox::backgroundColourId, Theme::bgDarker);
                addAndMakeVisible (list);

                toA.setColour (juce::TextButton::buttonColourId, Theme::deckA.darker (0.5f));
                toB.setColour (juce::TextButton::buttonColourId, Theme::deckB.darker (0.5f));
                toA.onClick = [this] { fetch (0); };
                toB.onClick = [this] { fetch (1); };
                toFree.onClick = [this] { fetch (-1); };
                toFree.setTooltip ("Le deck qui n'est pas a l'antenne (double-clic sur un resultat)");
                cancelBtn.onClick = [this] { studio.fetcher.cancel(); };
                for (auto* b : { &toA, &toB, &toFree, &cancelBtn }) addAndMakeVisible (b);

                addAndMakeVisible (progress);
                styleInfo (info);
                addAndMakeVisible (info);
                updateInfo();
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto top = r.removeFromTop (28);
                site.setBounds (top.removeFromLeft (120)); top.removeFromLeft (6);
                searchBtn.setBounds (top.removeFromRight (90)); top.removeFromRight (6);
                query.setBounds (top);
                r.removeFromTop (8);
                info.setBounds (r.removeFromBottom (36));
                auto bar = r.removeFromBottom (28);
                r.removeFromBottom (8);
                toA.setBounds (bar.removeFromLeft (100)); bar.removeFromLeft (6);
                toB.setBounds (bar.removeFromLeft (100)); bar.removeFromLeft (6);
                toFree.setBounds (bar.removeFromLeft (120)); bar.removeFromLeft (10);
                cancelBtn.setBounds (bar.removeFromRight (80)); bar.removeFromRight (8);
                progress.setBounds (bar);
                list.setBounds (r);
            }

            void paint (juce::Graphics& g) override { g.fillAll (Theme::bg); }

        private:
            Studio& studio;
            juce::ComboBox site;
            juce::TextEditor query;
            juce::TextButton searchBtn { "Chercher" }, toA { "-> Deck A" }, toB { "-> Deck B" }, toFree { "-> Deck libre" }, cancelBtn { "Annuler" };
            juce::ListBox list;
            double progressValue = 0.0;
            juce::ProgressBar progress { progressValue };
            juce::Label info;
            std::vector<StreamHit> hits;

            void updateInfo (const juce::String& msg = {})
            {
                if (msg.isNotEmpty()) { info.setText (msg, juce::dontSendNotification); return; }
                if (! studio.fetcher.hasYtDlp())
                    info.setText ("yt-dlp n'est pas installe. Dans le Terminal :  brew install yt-dlp ffmpeg  puis relancez la recherche.",
                                  juce::dontSendNotification);
                else
                    info.setText ("Les morceaux sont enregistres dans Musique/TornaDAW Streams puis analyses comme les autres (BPM, grille, tonalite). "
                                  "Verifiez que vous avez le droit de les jouer en public.", juce::dontSendNotification);
            }

            void runSearch()
            {
                const auto q = query.getText().trim();
                if (q.isEmpty() || studio.fetcher.isBusy()) return;
                hits.clear();
                list.updateContent();
                progressValue = -1.0;     // barre animée
                updateInfo ("Recherche sur " + site.getText() + "...");
                juce::Component::SafePointer<SearchTab> safe (this);
                studio.fetcher.search ((StreamFetcher::Site) (site.getSelectedId() - 1), q, [safe] (std::vector<StreamHit> h, juce::String err)
                {
                    if (safe == nullptr) return;
                    safe->hits = std::move (h);
                    safe->progressValue = 0.0;
                    safe->list.updateContent();
                    safe->list.repaint();
                    if (! safe->hits.empty()) safe->list.selectRow (0);
                    safe->updateInfo (err.isNotEmpty() ? err : juce::String (safe->hits.size()) + " resultats : double-clic = deck libre");
                });
            }

            void fetch (int deck)
            {
                const int row = list.getSelectedRow();
                if (! juce::isPositiveAndBelow (row, (int) hits.size())) { updateInfo ("Choisissez d'abord un resultat"); return; }
                if (studio.fetcher.isBusy()) { updateInfo ("Un telechargement est deja en cours"); return; }
                if (deck >= 0 && studio.deckOnAir (deck)) { updateInfo ("Deck " + deckName (deck) + " a l'antenne : choisissez l'autre deck"); return; }
                const auto hit = hits[(size_t) row];
                progressValue = 0.0;
                updateInfo ("Telechargement : " + hit.displayName());
                juce::Component::SafePointer<SearchTab> safe (this);
                Studio* st = &studio;
                studio.fetcher.download (hit,
                    [safe] (float p) { if (safe != nullptr) safe->progressValue = p; },
                    [safe, st, deck, hit] (juce::File f, juce::String err)
                    {
                        // le chargement a lieu même si la fenêtre a été fermée entre-temps
                        if (err.isEmpty() && f.existsAsFile())
                        {
                            const int d = deck >= 0 ? deck : st->freeDeck();
                            st->loadDeck (d, f);
                            if (safe != nullptr)
                            {
                                safe->progressValue = 1.0;
                                safe->updateInfo ("Deck " + deckName (d) + " : " + f.getFileNameWithoutExtension() + " (analyse en cours)");
                                safe->list.repaint();
                            }
                        }
                        else if (safe != nullptr)
                        {
                            safe->progressValue = 0.0;
                            safe->updateInfo ("Echec : " + err);
                        }
                    });
            }

            // ListBoxModel
            int getNumRows() override { return (int) hits.size(); }
            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (! juce::isPositiveAndBelow (row, (int) hits.size())) return;
                const auto& hit = hits[(size_t) row];
                g.fillAll (selected ? Theme::panelLight : (row % 2 ? Theme::bgDarker : Theme::bgDark));
                const bool have = StreamFetcher::existingFile (hit).existsAsFile();
                g.setColour (Theme::text); g.setFont (Theme::font (13.0f, true));
                g.drawText (hit.title, 10, 2, w - 90, 17, juce::Justification::centredLeft, true);
                g.setColour (Theme::textDim); g.setFont (Theme::font (11.5f));
                g.drawText (hit.uploader + (have ? "   (deja telecharge)" : ""), 10, 18, w - 90, 14, juce::Justification::centredLeft, true);
                if (hit.duration > 0)
                    g.drawText (juce::String ((int) hit.duration / 60) + ":" + juce::String ((int) hit.duration % 60).paddedLeft ('0', 2),
                                w - 70, 0, 60, h, juce::Justification::centredRight);
            }
            void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { list.selectRow (row); fetch (-1); }
            void returnKeyPressed (int) override { fetch (-1); }
        };

        //==============================================================================
        // Onglet "Capture live" : Spotify, navigateur... -> deck LIVE
        class LiveTab : public juce::Component, private juce::ListBoxModel, private juce::Timer
        {
        public:
            explicit LiveTab (Studio& s) : studio (s)
            {
                list.setModel (this);
                list.setRowHeight (30);
                list.setColour (juce::ListBox::backgroundColourId, Theme::bgDarker);
                addAndMakeVisible (list);

                refreshBtn.onClick = [this] { refreshSources(); };
                addAndMakeVisible (refreshBtn);

                deckBox.addItem ("Deck libre", 1);
                deckBox.addItem ("Deck A", 2);
                deckBox.addItem ("Deck B", 3);
                deckBox.setSelectedId (1, juce::dontSendNotification);
                addAndMakeVisible (deckBox);

                restart.setButtonText ("Spotify : reprendre le morceau au debut");
                restart.setToggleState (true, juce::dontSendNotification);
                restart.setTooltip ("Spotify : choisissez le morceau (lecture ou pause), TornaDAW le remet au debut, le lance et reprend titre, artiste et duree");
                addAndMakeVisible (restart);

                captureBtn.onClick = [this] { toggleCapture(); };
                addAndMakeVisible (captureBtn);
                releaseBtn.onClick = [this]
                {
                    if (studio.live != nullptr) studio.live->release();
                    studio.status ("Son rendu a l'application : elle sort de nouveau sur la sortie par defaut du Mac");
                };
                releaseBtn.setTooltip ("Supprime la capture : l'application ressort sur la sortie par defaut du Mac (attention si c'est la sono)");
                addAndMakeVisible (releaseBtn);

                styleInfo (info);
                addAndMakeVisible (info);
                styleInfo (help, 11.5f);
                help.setText (LiveCapture::isSupported()
                                  ? "Pendant la capture, l'application est coupee sur les enceintes : on ne l'entend qu'a travers le deck (casque, volume 0 au depart). "
                                    "Le deck reste derriere l'enregistrement : PLAY quand vous voulez, plus vous attendez, plus vous avez d'avance. "
                                    "BPM et grille arrivent apres quelques secondes. Usage personnel : pour un set en public, preferez un fichier achete."
                                  : "La capture live demande macOS 14.2 ou plus recent.",
                              juce::dontSendNotification);
                addAndMakeVisible (help);

                refreshSources();
                startTimerHz (10);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                help.setBounds (r.removeFromBottom (62));
                r.removeFromBottom (6);
                info.setBounds (r.removeFromBottom (22));
                auto bar = r.removeFromBottom (30);
                r.removeFromBottom (8);
                deckBox.setBounds (bar.removeFromLeft (120)); bar.removeFromLeft (8);
                captureBtn.setBounds (bar.removeFromLeft (150)); bar.removeFromLeft (8);
                meterR = bar.removeFromLeft (110).reduced (0, 9);
                bar.removeFromLeft (8);
                releaseBtn.setBounds (bar.removeFromRight (190));
                auto top = r.removeFromTop (26);
                refreshBtn.setBounds (top.removeFromRight (100));
                restart.setBounds (top);
                r.removeFromTop (6);
                list.setBounds (r);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (Theme::bg);
                g.setColour (Theme::bgDarker); g.fillRect (meterR);
                const float lv = studio.isLiveCapturing() ? juce::jlimit (0.0f, 1.0f, studio.liveLevel()) : 0.0f;
                g.setColour (lv > 0.95f ? Theme::red : Theme::green);
                g.fillRect (meterR.withWidth ((int) (meterR.getWidth() * lv)));
                g.setColour (Theme::outline); g.drawRect (meterR);
            }

        private:
            Studio& studio;
            juce::ListBox list;
            juce::TextButton refreshBtn { "Actualiser" }, captureBtn { "CAPTURER" }, releaseBtn { "Rendre le son" };
            juce::ComboBox deckBox;
            juce::ToggleButton restart;
            juce::Label info, help;
            juce::Rectangle<int> meterR;
            std::vector<LiveSource> sources;
            int ticks = 0;

            void refreshSources()
            {
                const int row = list.getSelectedRow();
                const auto keep = juce::isPositiveAndBelow (row, (int) sources.size()) ? sources[(size_t) row].key : juce::String();
                sources = LiveCapture::listSources();
                list.updateContent();
                int sel = -1;
                for (size_t i = 0; i < sources.size(); ++i)
                    if (sources[i].key == keep) sel = (int) i;
                if (sel < 0 && ! sources.empty()) sel = 0;
                if (sel >= 0) list.selectRow (sel, true, true);
                list.repaint();
            }

            void toggleCapture()
            {
                if (studio.isLiveCapturing()) { studio.stopLiveCapture(); return; }
                const int row = list.getSelectedRow();
                if (! juce::isPositiveAndBelow (row, (int) sources.size())) { info.setText ("Choisissez une source (lancez d'abord la lecture dans l'application)", juce::dontSendNotification); return; }
                const int sel = deckBox.getSelectedId();
                const int deck = sel == 2 ? 0 : sel == 3 ? 1 : studio.freeDeck();
                const auto err = studio.startLiveCapture (deck, sources[(size_t) row], restart.getToggleState());
                info.setText (err.isNotEmpty() ? err : "Deck " + deckName (deck) + " LIVE : capture de " + sources[(size_t) row].name, juce::dontSendNotification);
            }

            void timerCallback() override
            {
                const bool rec = studio.isLiveCapturing();
                const bool holding = studio.live != nullptr && studio.live->isHolding();
                captureBtn.setButtonText (rec ? "ARRETER" : "CAPTURER");
                captureBtn.setColour (juce::TextButton::buttonColourId, rec ? Theme::red.darker (0.2f) : Theme::panelLight);
                captureBtn.setEnabled (LiveCapture::isSupported());
                releaseBtn.setEnabled (holding && ! rec);
                releaseBtn.setButtonText (holding && ! rec ? "Rendre le son a " + studio.live->sourceName() : juce::String ("Rendre le son"));
                if (rec)
                {
                    const int d = studio.liveCaptureDeck();
                    const auto& deck = studio.dj.deck (d);
                    juce::String s = "Deck " + deckName (d) + " LIVE  |  REC " + formatTime (studio.liveRecordedSeconds());
                    if (auto t = deck.getTrack())
                    {
                        s << "  |  avance " << juce::String (deck.liveMarginSeconds(), 1) << " s";
                        if (t->bpm > 0) s << "  |  " << juce::String (t->bpm, 2) << " BPM  " << Keys::camelot (t->key);
                        else s << "  |  BPM : analyse...";
                        if (deck.starved.load()) s << "  |  ATTENTE (lecture trop rapide)";
                    }
                    info.setText (s, juce::dontSendNotification);
                }
                if (! rec && ++ticks % 20 == 0) refreshSources();   // toutes les 2 s : qui joue du son ?
                repaint (meterR);
            }

            // ListBoxModel
            int getNumRows() override { return (int) sources.size(); }
            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (! juce::isPositiveAndBelow (row, (int) sources.size())) return;
                const auto& s = sources[(size_t) row];
                g.fillAll (selected ? Theme::panelLight : (row % 2 ? Theme::bgDarker : Theme::bgDark));
                g.setColour (s.playing ? Theme::green : Theme::panel);
                g.fillEllipse (10.0f, h * 0.5f - 4.0f, 8.0f, 8.0f);
                g.setColour (Theme::text); g.setFont (Theme::font (13.5f, true));
                g.drawText (s.name, 26, 0, w - 200, h, juce::Justification::centredLeft, true);
                g.setColour (Theme::textDim); g.setFont (Theme::font (11.5f));
                g.drawText (juce::String (s.playing ? "joue du son" : "silencieux") + (s.isSpotify ? "  -  pilotage Spotify" : ""),
                            w - 180, 0, 170, h, juce::Justification::centredRight);
            }
            void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { if (! studio.isLiveCapturing()) toggleCapture(); }
        };
    }

    //==============================================================================
    StreamWindow::StreamWindow (Studio& s)
        : DocumentWindow ("Stream - morceau a la demande / capture live", Theme::bg, juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        auto tabs = std::make_unique<juce::TabbedComponent> (juce::TabbedButtonBar::TabsAtTop);
        tabs->setColour (juce::TabbedComponent::backgroundColourId, Theme::bg);
        tabs->addTab ("A la demande", Theme::panel, new SearchTab (s), true);
        tabs->addTab ("Capture live", Theme::panel, new LiveTab (s), true);
        tabs->setSize (720, 520);
        setContentOwned (tabs.release(), true);
        setResizable (true, false);
        centreWithSize (720, 520);
        setAlwaysOnTop (true);       // reste visible au-dessus de la vue DJ pendant le set
        setVisible (true);
    }

    void StreamWindow::showTab (int t)
    {
        if (auto* tc = dynamic_cast<juce::TabbedComponent*> (getContentComponent())) tc->setCurrentTabIndex (t);
        setVisible (true);
        toFront (true);
    }
}

#include "PrepView.h"

namespace pushdj
{
    //==============================================================================
    TrackInspector::TrackInspector (Studio& s) : studio (s)
    {
        comment.setMultiLine (true);
        comment.setReturnKeyStartsNewLine (true);
        comment.setTextToShowWhenEmpty (L ("Commentaire (ex : intro 32 temps, vocal au drop...)", "Comment (e.g. 32-beat intro, vocal on the drop...)"), Theme::textDim);
        comment.onFocusLost = [this]
        {
            if (entry.file.existsAsFile() && comment.getText() != entry.comment)
            {
                const auto txt = comment.getText();
                studio.library->update (entry.file, [txt] (LibraryEntry& e) { e.comment = txt; });
            }
        };
        addAndMakeVisible (comment);
        addAndMakeVisible (livePanel);
        for (auto* b : { &loadA, &loadB, &preview, &reanalyse, &reveal, &toPlaylist, &playDown, &playBpmBtn, &playUp, &playOrigin }) addAndMakeVisible (b);
        // BPM DE JEU : - 1 / + 1 (Maj : 0,1), clic au centre = saisir, ORIGINE = revenir au BPM du morceau
        auto step = [this] (double dir)
        {
            const double k = juce::ModifierKeys::currentModifiers.isShiftDown() ? 0.1 : 1.0;
            const double cur = entry.refBpm();
            if (cur > 0) changePlayBpm (std::round ((cur + dir * k) / k) * k);
        };
        playDown.onClick = [step] { step (-1.0); };
        playUp.onClick = [step] { step (1.0); };
        playOrigin.onClick = [this] { changePlayBpm (0.0); };
        playBpmBtn.onClick = [this] { askPlayBpm(); };
        playDown.setTooltip (L ("BPM DE JEU - 1 (Maj : - 0,1). Le morceau se chargera sur les decks a ce tempo, sans changer la hauteur (Master Tempo)", "PLAY BPM - 1 (Shift: - 0.1). The track will load on the decks at this tempo, without changing the pitch (Master Tempo)"));
        playUp.setTooltip (L ("BPM DE JEU + 1 (Maj : + 0,1). Le morceau se chargera sur les decks a ce tempo, sans changer la hauteur (Master Tempo)", "PLAY BPM + 1 (Shift: + 0.1). The track will load on the decks at this tempo, without changing the pitch (Master Tempo)"));
        playBpmBtn.setTooltip (L ("Saisir le BPM DE JEU : tempo auquel le morceau se charge sur un deck (sa grille et son BPM d'origine ne changent pas)", "Enter the PLAY BPM: tempo at which the track loads on a deck (its grid and original BPM don't change)"));
        playOrigin.setTooltip (L ("Revenir au BPM d'origine du morceau", "Back to the track's original BPM"));
        loadA.setColour (juce::TextButton::buttonColourId, Theme::deckA.darker (0.5f));
        loadB.setColour (juce::TextButton::buttonColourId, Theme::deckB.darker (0.5f));
        loadA.onClick = [this] { studio.loadDeck (0, entry.file); };
        loadB.onClick = [this] { studio.loadDeck (1, entry.file); };
        preview.onClick = [this] { studio.prepListen (entry.file); };
        reanalyse.onClick = [this] { studio.library->reanalyse ({ entry.path() }); };
        reveal.onClick = [this] { entry.file.revealToUser(); };
        toPlaylist.onClick = [this]
        {
            juce::PopupMenu m;
            const auto names = studio.library->playlistNames();
            for (int i = 0; i < names.size(); ++i) m.addItem (1 + i, names[i]);
            m.addSeparator();
            m.addItem (1000, L ("Nouveau dossier", "New playlist"));
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toPlaylist), [this] (int r)
            {
                auto& lib = *studio.library;
                if (r == 1000) lib.addToPlaylist (lib.createPlaylist (L ("Dossier ", "Playlist ") + juce::String (lib.playlistNames().size() + 1)), { entry.file });
                else if (r > 0) lib.addToPlaylist (r - 1, { entry.file });
            });
        };
        startTimerHz (4);
    }

    void TrackInspector::show (const LibraryEntry& e)
    {
        entry = e;
        livePanel.setTrack (e.file);
        if (! comment.hasKeyboardFocus (true)) comment.setText (e.comment, juce::dontSendNotification);
        const bool has = e.bpm > 0;
        for (auto* b : { &playDown, &playBpmBtn, &playUp, &playOrigin }) b->setEnabled (has);
        playOrigin.setEnabled (has && e.playBpm > 0);
        playBpmBtn.setButtonText (! has ? L ("BPM DE JEU", "PLAY BPM") : e.playBpm > 0 ? L ("JOUER A ", "PLAY AT ") + juce::String (e.playBpm, 2) + " BPM"
                                                                                    : L ("JOUER A ", "PLAY AT ") + juce::String (e.bpm, 2) + L (" (origine)", " (original)"));
        playBpmBtn.setColour (juce::TextButton::buttonColourId, e.playBpm > 0 ? Theme::accent.darker (0.3f) : Theme::panel);
        repaint();
    }

    void TrackInspector::changePlayBpm (double target)
    {
        if (entry.file == juce::File()) return;
        studio.status (studio.setTrackPlayBpm (entry.file, target));
        show (studio.library->info (entry.file));
    }

    void TrackInspector::askPlayBpm()
    {
        if (entry.file == juce::File() || entry.bpm <= 0) return;
        auto* aw = new juce::AlertWindow (L ("BPM DE JEU", "PLAY BPM"), entry.title + L ("\nBPM d'origine : ", "\nOriginal BPM: ") + juce::String (entry.bpm, 2)
                                          + L ("\nLe morceau se chargera a ce tempo sur les decks, sans changer la hauteur.", "\nThe track will load on the decks at this tempo, without changing the pitch."), juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("bpm", juce::String (entry.refBpm(), 2), L ("BPM :", "BPM:"));
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton (L ("Annuler", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<TrackInspector> safe (this);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw] (int res)
        {
            const double v = aw->getTextEditorContents ("bpm").replaceCharacter (',', '.').getDoubleValue();
            if (safe != nullptr && res == 1 && v > 0) safe->changePlayBpm (v);
        }), true);
    }

    void TrackInspector::refreshEntry()
    {
        if (entry.file == juce::File()) return;
        const auto e = studio.library->info (entry.file);
        if (e.analysed != entry.analysed || e.rating != entry.rating || e.colour != entry.colour || e.bpm != entry.bpm || e.key != entry.key
            || e.playBpm != entry.playBpm)
            show (e);
    }

    void TrackInspector::timerCallback() { if (isShowing()) refreshEntry(); }

    void TrackInspector::resized()
    {
        auto r = getLocalBounds().reduced (10);
        r.removeFromTop (54);                 // titre
        infoR = r.removeFromTop (150);
        ratingR = r.removeFromTop (24);
        r.removeFromTop (4);
        colourR = r.removeFromTop (22);
        r.removeFromTop (8);
        auto b1 = r.removeFromTop (26);
        loadA.setBounds (b1.removeFromLeft (b1.getWidth() / 3).reduced (2, 0));
        loadB.setBounds (b1.removeFromLeft (b1.getWidth() / 2).reduced (2, 0));
        preview.setBounds (b1.reduced (2, 0));
        r.removeFromTop (4);
        auto b2 = r.removeFromTop (26);
        reanalyse.setBounds (b2.removeFromLeft (b2.getWidth() / 3).reduced (2, 0));
        toPlaylist.setBounds (b2.removeFromLeft (b2.getWidth() / 2).reduced (2, 0));
        reveal.setBounds (b2.reduced (2, 0));
        r.removeFromTop (4);
        auto b3 = r.removeFromTop (26);
        playDown.setBounds (b3.removeFromLeft (44).reduced (2, 0));
        playOrigin.setBounds (b3.removeFromRight (70).reduced (2, 0));
        playUp.setBounds (b3.removeFromRight (44).reduced (2, 0));
        playBpmBtn.setBounds (b3.reduced (2, 0));
        r.removeFromTop (8);
        // place restante : le cadre LIVE (boutons + état) passe d'abord, puis l'enchaînement, puis le commentaire ;
        // la grille LIVE prend ce qui reste (lecteur de pré-écoute fermé)
        const int rem = r.getHeight();
        const int liveH = juce::jmax (LiveKitPanel::minHeight, rem - 70 - 8 - 56 - 6);
        const int compatH = juce::jlimit (0, 56, rem - liveH - 6);
        int commentH = juce::jlimit (0, 70, rem - liveH - 6 - compatH - 8);
        if (commentH < 30) commentH = 0;
        comment.setVisible (commentH > 0);
        comment.setBounds (r.removeFromTop (commentH));
        if (commentH > 0) r.removeFromTop (8);
        compatR = r.removeFromTop (compatH);
        r.removeFromTop (6);
        livePanel.setBounds (r);
    }

    void TrackInspector::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDarker);
        auto r = getLocalBounds().reduced (10);
        const auto& e = entry;
        if (e.file == juce::File())
        {
            g.setColour (Theme::textDim); g.setFont (Theme::font (13.0f));
            g.drawFittedText (L ("Selectionnez un morceau.\n\nGlissez des dossiers ou des fichiers audio ici pour les importer : "
                                 "PushDJ detecte le BPM, la grille, la tonalite (Camelot), la loudness (auto-gain) et l'energie, "
                                 "et pose des hot cues sur les phrases (intro, drop, break...).",
                                 "Select a track.\n\nDrag folders or audio files here to import them: "
                                 "PushDJ detects the BPM, beat grid, key (Camelot), loudness (auto-gain) and energy, "
                                 "and sets hot cues on the phrases (intro, drop, break...)."),
                              r, juce::Justification::topLeft, 12);
            return;
        }
        if (e.colour > 0) { g.setColour (tagColour (e.colour)); g.fillRect (getLocalBounds().removeFromLeft (4)); }
        g.setColour (Theme::text); g.setFont (Theme::font (17.0f, true));
        g.drawText (e.title, r.removeFromTop (24), juce::Justification::centredLeft, true);
        g.setColour (Theme::textDim); g.setFont (Theme::font (13.0f));
        g.drawText (e.artist + (e.album.isNotEmpty() ? "  -  " + e.album : juce::String()), r.removeFromTop (20), juce::Justification::centredLeft, true);

        // grosses valeurs : BPM / tonalité / énergie
        auto info = infoR;
        auto big = info.removeFromTop (64);
        const int cellW = big.getWidth() / 3;
        auto cell = [&] (const juce::String& label, const juce::String& value, juce::Colour bg, juce::Colour fg)
        {
            auto c = big.removeFromLeft (cellW).reduced (3);
            g.setColour (bg); g.fillRoundedRectangle (c.toFloat(), 5);
            g.setColour (fg.withAlpha (0.7f)); g.setFont (Theme::font (10.0f, true));
            g.drawText (label, c.removeFromTop (16), juce::Justification::centred);
            g.setColour (fg); g.setFont (Theme::font (22.0f, true));
            g.drawFittedText (value, c, juce::Justification::centred, 1, 0.6f);
        };
        const bool an = e.analysed;
        if (e.playBpm > 0) cell (L ("BPM DE JEU (origine ", "PLAY BPM (original ") + juce::String (e.bpm, 1) + ")", juce::String (e.playBpm, 2), Theme::accent.darker (0.3f), juce::Colours::white);
        else cell ("BPM", e.bpm > 0 ? juce::String (e.bpm, 2) : (an ? "-" : "..."), Theme::panel, Theme::text);
        cell (L ("TONALITE", "KEY"), e.key >= 0 ? Keys::camelot (e.key) + " " + Keys::name (e.key) : (an ? "-" : "..."),
              e.key >= 0 ? Keys::colour (e.key) : Theme::panel, e.key >= 0 ? juce::Colours::black : Theme::text);
        cell (L ("ENERGIE", "ENERGY"), e.energy > 0 ? juce::String (e.energy) + "/10" : (an ? "-" : "..."), Theme::panel,
              e.energy > 0 ? juce::Colour::fromHSV (0.33f - e.energy * 0.033f, 0.8f, 0.95f, 1.0f) : Theme::text);

        info.removeFromTop (6);
        g.setFont (Theme::font (12.5f));
        auto line = [&] (const juce::String& k, const juce::String& v)
        {
            auto l = info.removeFromTop (16);
            g.setColour (Theme::textDim); g.drawText (k, l.removeFromLeft (120), juce::Justification::centredLeft);
            g.setColour (Theme::text); g.drawText (v, l, juce::Justification::centredLeft, true);
        };
        line (L ("Duree", "Duration"), e.duration > 0 ? formatTime (e.duration) : "-");
        line ("Loudness", e.lufs > -70 ? juce::String (e.lufs, 1) + " LUFS  (auto-gain " + juce::String (e.autoGainDb(), 1) + " dB)" : "-");
        line (L ("Premier temps", "First beat"), e.bpm > 0 ? juce::String (e.firstBeat, 3) + " s" + (e.gridEdited ? L ("  (grille corrigee)", "  (grid edited)") : juce::String()) : "-");
        line ("Cues", e.hasCues ? juce::String ([&] { int n = 0; for (auto h : e.hot) n += h >= 0 ? 1 : 0; return n; }()) + " hot cues, " + juce::String ((int) e.mem.size()) + " memory" : "auto (phrases)");
        line (L ("Joue", "Played"), e.playCount > 0 ? juce::String (e.playCount) + L (" fois, dernier ", " times, last ") + juce::Time (e.lastPlayed).formatted ("%d/%m %H:%M") : L ("jamais", "never"));

        // note
        g.setColour (Theme::textDim); g.drawText (L ("Note", "Rating"), ratingR.withWidth (120), juce::Justification::centredLeft);
        for (int k = 0; k < 5; ++k)
        {
            g.setColour (k < e.rating ? juce::Colour (0xffffc040) : Theme::panel);
            g.fillEllipse ((float) ratingR.getX() + 120 + k * 22, (float) ratingR.getCentreY() - 7, 14, 14);
        }
        g.setColour (Theme::textDim); g.drawText (L ("Couleur", "Color"), colourR.withWidth (120), juce::Justification::centredLeft);
        for (int c = 0; c <= 8; ++c)
        {
            auto cr = juce::Rectangle<float> ((float) colourR.getX() + 120 + c * 20, (float) colourR.getY() + 3, 16, 16);
            g.setColour (c == 0 ? Theme::panel : tagColour (c)); g.fillRoundedRectangle (cr, 3);
            if (c == e.colour) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (cr.expanded (1.5f), 3, 1.5f); }
        }

        // compatibilité avec ce qui joue
        auto cr = compatR;
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
        g.drawText (L ("ENCHAINEMENT", "TRANSITION"), cr.removeFromTop (16), juce::Justification::centredLeft);
        g.setFont (Theme::font (12.5f));
        for (int d = 0; d < 2; ++d)
        {
            auto& deck = studio.dj.deck (d);
            auto t = deck.getTrack();
            auto l = cr.removeFromTop (18);
            g.setColour ((d == 0 ? Theme::deckA : Theme::deckB)); g.drawText (d == 0 ? "Deck A" : "Deck B", l.removeFromLeft (60), juce::Justification::centredLeft);
            if (t == nullptr || e.bpm <= 0) { g.setColour (Theme::textDim); g.drawText ("-", l, juce::Justification::centredLeft); continue; }
            const double bpm = studio.project.bpm.load();
            const int k = deck.effectiveKey (bpm);
            const double eb = deck.effectiveBpm (bpm);
            double diff = 1e9;
            for (double m : { 0.5, 1.0, 2.0 }) diff = std::min (diff, std::abs (e.refBpm() * m / eb - 1.0) * 100.0);
            const int c = (k >= 0 && e.key >= 0) ? Keys::compatibility (k, e.key) : 3;
            static const char* cn[] = { Lc ("meme tonalite", "same key"), Lc ("harmonique", "harmonic"), Lc ("energie (+/-2)", "energy (+/-2)"), "dissonant" };
            g.setColour (c <= 1 && diff < 6 ? Theme::green : c <= 2 && diff < 8 ? juce::Colour (0xffe8c040) : Theme::red);
            juce::String s = juce::String (diff, 1) + L (" % de tempo, ", " % tempo, ") + cn[c];
            if (c == 3 && k >= 0 && e.key >= 0)
            {
                const int sh = Keys::syncShift (e.key, k);
                if (sh != 0) s << " (KEY SYNC " << (sh > 0 ? "+" : "") << sh << ")";
            }
            g.drawText (s, l, juce::Justification::centredLeft, true);
        }
    }

    void TrackInspector::mouseDown (const juce::MouseEvent& ev)
    {
        if (entry.file == juce::File()) return;
        if (ratingR.contains (ev.getPosition()))
        {
            const int k = (ev.x - ratingR.getX() - 120) / 22;
            if (k >= 0 && k < 5) studio.library->setRating (entry.file, entry.rating == k + 1 ? 0 : k + 1);
        }
        if (colourR.contains (ev.getPosition()))
        {
            const int c = (ev.x - colourR.getX() - 120) / 20;
            if (c >= 0 && c <= 8) studio.library->setColour (entry.file, c);
        }
        refreshEntry();
    }

    //==============================================================================
    PrepPlayer::PrepPlayer (Studio& s) : studio (s), deck (s.dj.deckP), zoom (s, DJEngine::prepDeck), overview (s, DJEngine::prepDeck)
    {
        addAndMakeVisible (zoom);
        addAndMakeVisible (overview);
        for (auto* b : { (juce::Button*) &play, (juce::Button*) &cue, (juce::Button*) &back, (juce::Button*) &fwd, (juce::Button*) &memory,
                         (juce::Button*) &gridEarly, (juce::Button*) &gridLate, (juce::Button*) &downbeat,
                         (juce::Button*) &barEnd, (juce::Button*) &refine, (juce::Button*) &toA,
                         (juce::Button*) &toB, (juce::Button*) &close })
            addAndMakeVisible (b);
        play.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1f6e45));
        cue.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff7a4a10));
        downbeat.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff7a1d1d));
        toA.setColour (juce::TextButton::buttonColourId, Theme::deckA.darker (0.5f));
        toB.setColour (juce::TextButton::buttonColourId, Theme::deckB.darker (0.5f));

        play.onClick = [this] { deck.playPause(); };
        play.setTooltip (L ("Lecture / pause (au casque)", "Play / pause (in headphones)"));
        cue.setTooltip (L ("CUE : a l'arret, pose le point de CUE ici (et l'ecoute tant qu'on appuie) ; en lecture, revient au CUE", "CUE: when stopped, sets the CUE point here (and plays while held); when playing, returns to the CUE"));
        cue.onDown = [this] (const juce::ModifierKeys&) { deck.cueDown(); };
        cue.onUp = [this] { deck.cueUp(); };
        back.onClick = [this] { deck.beatJump (-4.0); };
        fwd.onClick = [this] { deck.beatJump (4.0); };
        memory.setTooltip (L ("Pose une memory cue ici (clic droit : supprime la plus proche)", "Sets a memory cue here (right-click: deletes the nearest one)"));
        memory.onDown = [this] (const juce::ModifierKeys& m) { if (m.isPopupMenu() || m.isShiftDown()) deck.deleteMemoryCue(); else deck.addMemoryCue(); };
        gridEarly.setTooltip (L ("Decale toute la grille de 2 ms plus tot (Maj : 0,5 ms)", "Shifts the whole grid 2 ms earlier (Shift: 0.5 ms)"));
        gridLate.setTooltip (L ("Decale toute la grille de 2 ms plus tard (Maj : 0,5 ms)", "Shifts the whole grid 2 ms later (Shift: 0.5 ms)"));
        auto nudge = [this] (double dir)
        {
            const double step = juce::ModifierKeys::currentModifiers.isShiftDown() ? 0.0005 : 0.002;
            deck.gridNudge (dir * step);
            if (auto t = deck.getTrack()) t->computePhrases();
            studio.saveDeckCues (DJEngine::prepDeck);
        };
        gridEarly.onClick = [nudge] { nudge (-1.0); };
        gridLate.onClick = [nudge] { nudge (1.0); };
        downbeat.setTooltip (L ("Faites glisser la forme d'onde pour amener le curseur blanc sur le temps 1 d'une mesure, puis cliquez : "
                                "toute la grille est recalee sur ce point (le BPM ne change pas)",
                                "Drag the waveform to bring the white cursor onto beat 1 of a bar, then click: "
                                "the whole grid snaps to this point (the BPM doesn't change)"));
        downbeat.onClick = [this] { studio.deckSetDownbeatHere (DJEngine::prepDeck); };
        barEnd.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff7a1d1d).withRotatedHue (0.08f));
        refine.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff7a1d1d).withRotatedHue (0.16f));
        barEnd.setTooltip (L ("Corriger le BPM : apres TEMPS 1 ICI, amenez le curseur sur le temps 1 de la mesure SUIVANTE puis cliquez. "
                              "Le BPM devient 4 temps entre les deux reperes (le TEMPS 1 ne bouge pas)",
                              "Fix the BPM: after BEAT 1 HERE, bring the cursor onto beat 1 of the NEXT bar then click. "
                              "The BPM becomes 4 beats between the two markers (BEAT 1 doesn't move)"));
        refine.setTooltip (L ("Affiner le BPM : amenez le curseur sur un temps 1 bien plus loin (16, 32 mesures... plus c'est loin, plus c'est precis) "
                              "puis cliquez. La grille est etiree pour tomber juste a cet endroit, sans bouger le TEMPS 1",
                              "Refine the BPM: bring the cursor onto a beat 1 much further on (16, 32 bars... the further, the more precise) "
                              "then click. The grid is stretched to land exactly there, without moving BEAT 1"));
        barEnd.onClick = [this] { studio.deckSetBarEndHere (DJEngine::prepDeck); };
        refine.onClick = [this] { studio.deckRefineBpmHere (DJEngine::prepDeck); };
        auto toDeck = [this] (int d)
        {
            if (auto t = deck.getTrack())
            {
                const auto f = t->file;
                studio.saveDeckCues (DJEngine::prepDeck);
                if (deck.playing.load()) deck.playPause();
                studio.loadDeck (d, f);
            }
        };
        toA.onClick = [toDeck] { toDeck (0); };
        toB.onClick = [toDeck] { toDeck (1); };
        close.onClick = [this]
        {
            studio.saveDeckCues (DJEngine::prepDeck);
            deck.playing = false;
            deck.setTrack (nullptr);
            if (onTrackChanged) onTrackChanged();
        };

        for (int i = 0; i < 8; ++i)
        {
            auto b = std::make_unique<HoldButton> (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
            b->setTooltip ("Hot cue " + juce::String::charToString ((juce::juce_wchar) ('A' + i))
                           + L (" : clic = le poser ici (vide) ou y aller ; a l'arret, joue tant qu'on appuie. Clic droit ou Maj + clic = l'effacer",
                                ": click = set it here (if empty) or jump to it; when stopped, plays while held. Right-click or Shift + click = delete it"));
            b->onDown = [this, i] (const juce::ModifierKeys& m)
            {
                if (m.isPopupMenu() || m.isShiftDown()) deck.hotCue (i, true);
                else deck.hotCue (i, false);
            };
            b->onUp = [this, i] { deck.hotCueUp (i); };
            addAndMakeVisible (*b);
            pads[(size_t) i] = std::move (b);
        }
        addAndMakeVisible (addNext);
        addNext.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff35d0a0).darker (0.6f));
        addNext.setTooltip (L ("Selectionnez dans la liste les morceaux que vous comptez jouer APRES celui-ci, puis cliquez "
                               "(ou glissez-les sur le lecteur). En live, ils s'affichent quand ce morceau est charge sur un deck.",
                               "Select in the list the tracks you plan to play AFTER this one, then click "
                               "(or drag them onto the player). Live, they show up when this track is loaded on a deck."));
        addNext.onClick = [this]
        {
            auto files = getSelection ? getSelection() : juce::Array<juce::File>();
            if (files.isEmpty()) { studio.status (L ("Selectionnez dans la liste les morceaux a enchainer apres celui-ci (Cmd + clic pour plusieurs)", "Select in the list the tracks to play after this one (Cmd + click for several)")); return; }
            addPlanned (files);
        };
        startTimerHz (15);
    }

    juce::File PrepPlayer::currentFile() const
    {
        auto t = deck.getTrack();
        return t != nullptr ? t->file : juce::File();
    }

    void PrepPlayer::addPlanned (const juce::Array<juce::File>& files)
    {
        const auto from = currentFile();
        if (from == juce::File()) return;
        juce::Array<juce::File> fs;
        for (auto& f : files) if (f != from) fs.add (f);
        if (fs.isEmpty()) { studio.status (L ("Un morceau ne peut pas s'enchainer sur lui-meme", "A track can't be followed by itself")); return; }
        studio.library->addNext (from, fs);
        studio.status (juce::String (fs.size()) + L (" enchainement(s) prevu(s) apres ", " next track(s) planned after ") + studio.library->info (from).title
                       + L (" - en live, ils s'afficheront quand ce morceau sera sur un deck", " - live, they will show up when this track is on a deck"));
        timerCallback();
    }

    void PrepPlayer::itemDropped (const SourceDetails& d)
    {
        dragOver = false; repaint();
        auto p = decodeDrag (studio, d.description, d.sourceComponent.get());
        if (! p.isFile) return;
        // plusieurs morceaux sélectionnés dans la liste : on les prend tous si le morceau glissé en fait partie
        auto files = getSelection ? getSelection() : juce::Array<juce::File>();
        if (! files.contains (p.file)) files = { p.file };
        addPlanned (files);
    }

    void PrepPlayer::mouseDown (const juce::MouseEvent& e)
    {
        const auto from = currentFile();
        for (auto& c : chips)
        {
            if (! c.r.contains (e.getPosition())) continue;
            if (c.x.contains (e.getPosition())) { studio.library->removeNext (from, c.file); timerCallback(); return; }
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addItem (1, L ("Ecouter (lecteur de preparation)", "Listen (prep player)"));
                m.addItem (2, L ("Deplacer avant", "Move up"));
                m.addItem (3, L ("Deplacer apres", "Move down"));
                m.addSeparator();
                m.addItem (4, L ("Retirer des enchainements", "Remove from next tracks"));
                const auto f = c.file;
                m.showMenuAsync (juce::PopupMenu::Options(), [this, from, f] (int r)
                {
                    if (r == 1) studio.prepListen (f);
                    if (r == 2) studio.library->moveNext (from, f, -1);
                    if (r == 3) studio.library->moveNext (from, f, 1);
                    if (r == 4) studio.library->removeNext (from, f);
                    timerCallback();
                });
                return;
            }
            // clic : écouter ce morceau dans le lecteur (on prépare ainsi la suite du set de proche en proche)
            studio.prepListen (c.file);
            return;
        }
    }

    void PrepPlayer::visibilityChanged()
    {
        // on quitte l'onglet : le lecteur s'arrête
        if (! isShowing() && deck.playing.load()) deck.playPause();
    }

    void PrepPlayer::timerCallback()
    {
        auto t = deck.getTrack();
        if (t.get() != lastTrack) { lastTrack = t.get(); if (onTrackChanged) onTrackChanged(); }
        if (t == nullptr || ! isShowing()) return;
        play.setButtonText (deck.playing.load() ? "PAUSE" : "PLAY");
        for (int i = 0; i < 8; ++i)
        {
            const bool set = deck.hotCues[(size_t) i].load() >= 0;
            pads[(size_t) i]->setColour (juce::TextButton::buttonColourId, set ? hotCueColour (i).darker (0.25f) : Theme::panel);
            pads[(size_t) i]->setColour (juce::TextButton::textColourOffId, set ? juce::Colours::black : Theme::textDim);
        }
        studio.saveDeckCues (DJEngine::prepDeck);       // cues et grille enregistrés au fil de l'eau
        repaint (infoR);
        auto nx = studio.library->nextOf (t->file);
        if (nx != nextShown) { nextShown = std::move (nx); resized(); repaint(); }
    }

    void PrepPlayer::resized()
    {
        auto r = getLocalBounds().reduced (6, 4);
        auto top = r.removeFromTop (22);
        infoR = top;
        r.removeFromTop (2);
        // enchaînements prévus (bas du lecteur)
        nextR = r.removeFromBottom (24);
        r.removeFromBottom (4);
        {
            auto nr = nextR;
            nr.removeFromLeft (118);
            addNext.setBounds (nr.removeFromRight (170).reduced (2, 0));
            chips.clear();
            int x = nr.getX();
            for (int i = 0; i < nextShown.size(); ++i)
            {
                const juce::File f (nextShown[i]);
                auto info = studio.library->info (f);
                const auto label = juce::String (i + 1) + ". " + (info.title.isNotEmpty() ? info.title : f.getFileNameWithoutExtension());
                const int w = juce::jlimit (90, 240, juce::GlyphArrangement::getStringWidthInt (Theme::font (11.5f, true), label) + 66);
                if (x + w > nr.getRight()) break;
                Chip c { f, { x, nr.getY() + 1, w, nr.getHeight() - 2 }, {} };
                c.x = c.r.withLeft (c.r.getRight() - 18);
                chips.push_back (c);
                x += w + 4;
            }
        }
        zoom.setBounds (r.removeFromTop (juce::jmax (60, r.getHeight() - 22 - 30 - 8)));
        r.removeFromTop (3);
        overview.setBounds (r.removeFromTop (22));
        r.removeFromTop (5);
        auto b = r.removeFromTop (28);
        auto place = [&] (juce::Component& c, int w) { c.setBounds (b.removeFromLeft (w).reduced (2, 0)); };
        place (play, 70); place (cue, 56); place (back, 62); place (fwd, 62);
        b.removeFromLeft (8);
        for (auto& p : pads) place (*p, 34);
        b.removeFromLeft (8);
        place (memory, 74);
        b.removeFromLeft (8);
        place (downbeat, 92); place (barEnd, 112); place (refine, 92); place (gridEarly, 66); place (gridLate, 66);
        close.setBounds (b.removeFromRight (70).reduced (2, 0));
        toB.setBounds (b.removeFromRight (86).reduced (2, 0));
        toA.setBounds (b.removeFromRight (86).reduced (2, 0));
    }

    void PrepPlayer::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDarker);
        g.setColour (juce::Colour (0xff35d0a0)); g.fillRect (0, 0, getWidth(), 2);
        auto t = deck.getTrack();
        if (t == nullptr) return;
        auto r = infoR;
        g.setColour (juce::Colour (0xff35d0a0)); g.setFont (Theme::font (11.0f, true));
        g.drawText (L ("ECOUTE AU CASQUE", "HEADPHONE CUE"), r.removeFromLeft (120), juce::Justification::centredLeft);
        const double pos = deck.positionSeconds(), len = t->lengthSeconds();
        g.setColour (Theme::text); g.setFont (Theme::font (12.0f, true));
        g.drawText (formatTime (pos) + "  /  -" + formatTime (std::max (0.0, len - pos)), r.removeFromRight (150), juce::Justification::centredRight);
        juce::String meta;
        if (t->bpm > 0) meta << juce::String (t->bpm, 2) << " BPM   ";
        if (t->key >= 0) meta << Keys::camelot (t->key) << " " << Keys::name (t->key) << "   ";
        if (t->bpm > 0) meta << L ("mesure ", "bar ") << (int) std::floor (deck.beatPosition() / 4.0) + 1 << "." << (int) std::fmod (std::floor (deck.beatPosition()), 4.0) + (deck.beatPosition() >= 0 ? 1 : 4);
        g.setColour (Theme::textDim); g.setFont (Theme::font (12.0f));
        g.drawText (meta, r.removeFromRight (260), juce::Justification::centredRight);
        g.setColour (Theme::text); g.setFont (Theme::font (13.0f, true));
        g.drawText ((t->artist.isNotEmpty() ? t->artist + " - " : juce::String()) + t->title, r, juce::Justification::centredLeft, true);

        // enchaînements prévus
        const auto teal = juce::Colour (0xff35d0a0);
        g.setColour (teal); g.setFont (Theme::font (11.0f, true));
        g.drawText (L ("ENCHAINEMENTS ->", "NEXT TRACKS ->"), nextR.withWidth (114), juce::Justification::centredLeft);
        if (chips.empty())
        {
            g.setColour (Theme::textDim); g.setFont (Theme::font (11.5f));
            g.drawText (L ("aucun : selectionnez dans la liste les morceaux a jouer apres celui-ci, puis + Enchainer (ou glissez-les ici)",
                               "none: select in the list the tracks to play after this one, then + Play selection after (or drag them here)"),
                        nextR.withTrimmedLeft (118).withTrimmedRight (176), juce::Justification::centredLeft, true);
        }
        for (size_t i = 0; i < chips.size(); ++i)
        {
            const auto& c = chips[i];
            const auto info = studio.library->info (c.file);
            g.setColour (teal.withAlpha (0.2f)); g.fillRoundedRectangle (c.r.toFloat(), 4);
            g.setColour (teal); g.drawRoundedRectangle (c.r.toFloat().reduced (0.5f), 4, 1.0f);
            auto tr = c.r.withTrimmedLeft (6).withTrimmedRight (20);
            if (info.key >= 0)
            {
                auto kr = tr.removeFromRight (30).reduced (1, 3).toFloat();
                g.setColour (Keys::colour (info.key)); g.fillRoundedRectangle (kr, 3);
                g.setColour (juce::Colours::black); g.setFont (Theme::font (10.0f, true));
                g.drawText (Keys::camelot (info.key), kr, juce::Justification::centred);
            }
            g.setColour (Theme::text); g.setFont (Theme::font (11.5f, true));
            g.drawText (juce::String ((int) i + 1) + ". " + (info.title.isNotEmpty() ? info.title : c.file.getFileNameWithoutExtension()),
                        tr, juce::Justification::centredLeft, true);
            g.setColour (Theme::textDim); g.setFont (Theme::font (12.0f, true));
            g.drawText ("x", c.x, juce::Justification::centred);
        }
    }

    void PrepPlayer::paintOverChildren (juce::Graphics& g)
    {
        if (! dragOver) return;
        g.setColour (juce::Colour (0xff35d0a0)); g.drawRect (getLocalBounds(), 3);
        g.setColour (juce::Colour (0xff35d0a0).withAlpha (0.9f)); g.setFont (Theme::font (13.0f, true));
        g.drawText (L ("Deposer = enchainer apres ce morceau", "Drop = play after this track"), nextR, juce::Justification::centred);
    }

    //==============================================================================
    PrepView::PrepView (Studio& s) : StudioView (s), library (s, true), inspector (s), player (s)
    {
        addAndMakeVisible (library);
        addAndMakeVisible (inspector);
        addChildComponent (player);
        player.onTrackChanged = [this] { resized(); };
        player.getSelection = [this] { return library.getSelectedFiles(); };
        library.onSelection = [this] (const LibraryEntry& e) { inspector.show (e); };
    }

    void PrepView::resized()
    {
        auto r = getLocalBounds().reduced (4);
        helpR = r.removeFromBottom (22);
        // lecteur en bas dès qu'un morceau y est chargé (bouton Ecouter / double-clic)
        const bool showPlayer = studio.dj.deckP.hasTrack();
        player.setVisible (showPlayer);
        if (showPlayer) { player.setBounds (r.removeFromBottom (juce::jlimit (200, 262, r.getHeight() / 3))); r.removeFromBottom (4); }
        inspector.setBounds (r.removeFromRight (juce::jlimit (300, 420, r.getWidth() / 4)));
        r.removeFromRight (4);
        library.setBounds (r);
    }

    void PrepView::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDark);
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.5f));
        g.drawText (L ("Ecouter ou double-clic = lecteur au casque (cues, grille)  -  glissez des morceaux sur un dossier  -  clic droit = note, couleur, dossier, reanalyse  -  "
                       "clic droit sur un morceau = Enchainer apres le morceau du lecteur  -  Suggestions = ce qui s'enchaine avec le deck MASTER",
                       "Listen or double-click = headphone player (cues, grid)  -  drag tracks onto a playlist  -  right-click = rating, color, playlist, reanalyse  -  "
                       "right-click a track = Play after the player's track  -  Suggestions = what mixes with the MASTER deck"),
                    helpR, juce::Justification::centredLeft, true);
    }
}

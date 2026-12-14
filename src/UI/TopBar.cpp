#include "TopBar.h"
#include "../Controllers/Push2Controller.h"
#include "../Controllers/DDJ400Controller.h"

namespace pushdj
{
    TopBar::TopBar (Studio& s) : StudioView (s)
    {
        play.setButtonText (juce::CharPointer_UTF8 ("\xe2\x96\xb6"));
        stop.setButtonText (juce::CharPointer_UTF8 ("\xe2\x96\xa0"));
        rec.setButtonText (juce::CharPointer_UTF8 ("\xe2\x97\x8f"));
        for (auto* b : { &patSong, &play, &stop, &rec, &metro, &tap, &addPattern }) addAndMakeVisible (b);
        patSong.setTooltip (L ("Mode PATTERN / SONG (L)", "PATTERN / SONG mode (L)"));
        play.setTooltip (L ("Lecture / pause (Espace)", "Play / pause (Space)"));
        stop.setTooltip (L ("Stop (2e appui = retour au debut)", "Stop (2nd press = back to start)"));
        rec.setTooltip (L ("Enregistrement (R)", "Record (R)"));
        metro.setTooltip ("Metronome");
        tap.setTooltip ("Tap tempo");
        addPattern.setTooltip (L ("Nouveau pattern", "New pattern"));
        play.setColour (juce::TextButton::buttonOnColourId, Theme::green.darker (0.2f));
        rec.setColour (juce::TextButton::buttonOnColourId, Theme::red);
        rec.setColour (juce::TextButton::textColourOffId, Theme::red);
        metro.setColour (juce::TextButton::buttonOnColourId, Theme::accent.darker (0.2f));
        patSong.setColour (juce::TextButton::buttonOnColourId, Theme::green.darker (0.3f));

        patSong.onClick = [this]
        {
            auto& e = studio.engine;
            e.playMode = e.playMode.load() == PlayMode::Song ? PlayMode::Pattern : PlayMode::Song;
            studio.changed();
        };
        play.onClick = [this] { studio.engine.togglePlay(); };
        stop.onClick = [this] { studio.engine.stop(); };
        rec.onClick = [this] { studio.engine.recording = ! studio.engine.recording; };
        metro.onClick = [this] { studio.engine.metronome = ! studio.engine.metronome; };
        tap.onClick = [this] { studio.tapTempo(); };
        addPattern.onClick = [this] { studio.selectPattern (studio.newPattern()); };

        addAndMakeVisible (patternBox);
        patternBox.setTooltip (L ("Pattern courant", "Current pattern"));
        patternBox.onChange = [this]
        {
            const int id = patternBox.getSelectedId();
            if (id > 0 && id != project.currentPatternId) studio.selectPattern (id);
        };

        const char* names[] = { "Playlist", "Session", "DJ", "Rack", "Piano", "Mixer", Lc ("Nav.", "Browse"), Lc ("Reglages", "Settings"), Lc ("Prepa", "Prep") };
        const char* keys[] = { "F5", "F11", "F12", "F6", "F7", "F9", "F8", "F10", "F4" };
        const int order[] = { 8, 0, 1, 2, 3, 4, 5, 6, 7 };
        for (int k = 0; k < 9; ++k)
        {
            const int i = order[k];
            auto* b = viewButtons.add (new juce::TextButton (names[i]));
            b->getProperties().set ("view", i);
            b->setTooltip (juce::String (names[i]) + " (" + keys[i] + ")");
            b->setColour (juce::TextButton::buttonOnColourId, Theme::accent.darker (0.35f));
            b->onClick = [this, i] { if (onView) onView (i); };
            addAndMakeVisible (b);
        }
        refreshPatterns();
    }

    void TopBar::refreshPatterns()
    {
        patternBox.clear (juce::dontSendNotification);
        for (auto& p : project.patterns) patternBox.addItem (p->name, p->id);
        patternBox.setSelectedId (project.currentPatternId, juce::dontSendNotification);
    }

    void TopBar::projectChanged()
    {
        refreshPatterns();
        repaint();
    }

    void TopBar::tick()
    {
        auto& e = studio.engine;
        play.setToggleState (e.isPlaying(), juce::dontSendNotification);
        rec.setToggleState (e.recording.load(), juce::dontSendNotification);
        metro.setToggleState (e.metronome.load(), juce::dontSendNotification);
        const bool song = e.playMode.load() == PlayMode::Song;
        patSong.setButtonText (song ? "SONG" : "PAT");
        patSong.setToggleState (song, juce::dontSendNotification);
        for (int i = 0; i < viewButtons.size(); ++i)
            viewButtons[i]->setToggleState (isViewActive && isViewActive ((int) viewButtons[i]->getProperties()["view"]), juce::dontSendNotification);
        if (patternBox.getSelectedId() != project.currentPatternId) refreshPatterns();
        repaint (tempoR); repaint (timeR); repaint (cpuR); repaint (meterR); repaint (devR);
    }

    void TopBar::resized()
    {
        auto r = getLocalBounds().reduced (6, 5);
        r.removeFromLeft (118);                                   // logo
        patSong.setBounds (r.removeFromLeft (52)); r.removeFromLeft (6);
        play.setBounds (r.removeFromLeft (36)); r.removeFromLeft (2);
        stop.setBounds (r.removeFromLeft (36)); r.removeFromLeft (2);
        rec.setBounds (r.removeFromLeft (36)); r.removeFromLeft (8);
        tempoR = r.removeFromLeft (90); r.removeFromLeft (2);
        tap.setBounds (r.removeFromLeft (40)); r.removeFromLeft (4);
        metro.setBounds (r.removeFromLeft (58)); r.removeFromLeft (8);
        timeR = r.removeFromLeft (110); r.removeFromLeft (8);
        patternBox.setBounds (r.removeFromLeft (140)); r.removeFromLeft (2);
        addPattern.setBounds (r.removeFromLeft (26)); r.removeFromLeft (10);
        meterR = r.removeFromLeft (60); r.removeFromLeft (6);
        cpuR = r.removeFromLeft (50); r.removeFromLeft (8);
        devR = r.removeFromLeft (84);

        // boutons de vue : prennent la place restante (largeur 52..70)
        const int nb = viewButtons.size();
        const int bw = juce::jlimit (48, 70, (r.getWidth() - (nb - 1) * 2) / nb);
        auto right = r.removeFromRight (std::min (r.getWidth(), bw * nb + (nb - 1) * 2));
        for (int i = viewButtons.size(); --i >= 0;)
        {
            viewButtons[i]->setBounds (right.removeFromRight (bw)); right.removeFromRight (2);
        }
    }

    void TopBar::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::panel);
        g.setColour (Theme::outline); g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());

        // logo
        g.setColour (Theme::accent); g.setFont (Theme::font (19.0f, true));
        g.drawText ("PUSH", 10, 0, 64, getHeight(), juce::Justification::centredLeft);
        g.setColour (Theme::text);
        g.drawText ("DJ", 10 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "PUSH")) + 4, 0, 50, getHeight(), juce::Justification::centredLeft);

        // tempo
        g.setColour (Theme::bgDarker); g.fillRoundedRectangle (tempoR.toFloat(), 3);
        g.setColour (Theme::accent); g.setFont (Theme::font (20.0f, true));
        g.drawText (juce::String (project.bpm.load(), 2), tempoR.withTrimmedRight (6), juce::Justification::centredRight);
        g.setColour (Theme::textDim); g.setFont (Theme::font (8.5f, true));
        g.drawText ("BPM", tempoR.getX() + 4, tempoR.getY() + 2, 30, 10, juce::Justification::topLeft);

        // position
        g.setColour (Theme::bgDarker); g.fillRoundedRectangle (timeR.toFloat(), 3);
        const auto& e = studio.engine;
        const double t = e.playMode.load() == PlayMode::Song ? e.getTransportTick() : e.getTransportTick();
        const int bar = (int) (t / TICKS_PER_BAR) + 1, beat = (int) std::fmod (t / PPQ, 4.0) + 1, step = (int) std::fmod (t / TICKS_PER_STEP, 4.0) + 1;
        g.setColour (Theme::green); g.setFont (Theme::font (20.0f, true));
        g.drawText (juce::String (bar) + ":" + juce::String (beat) + ":" + juce::String (step), timeR.withTrimmedRight (8), juce::Justification::centredRight);
        g.setColour (Theme::textDim); g.setFont (Theme::font (8.5f, true));
        g.drawText (e.playMode.load() == PlayMode::Song ? "SONG" : "PAT", timeR.getX() + 4, timeR.getY() + 2, 40, 10, juce::Justification::topLeft);

        // contrôleurs
        auto dv = devR;
        const bool pushOk = studio.push && studio.push->isConnected();
        const bool ddjOk = studio.ddj && studio.ddj->isConnected();
        g.setFont (Theme::font (10.5f, true));
        auto line1 = dv.removeFromTop (dv.getHeight() / 2);
        drawLed (g, line1.removeFromLeft (12).toFloat().withSizeKeepingCentre (8, 8), pushOk);
        g.setColour (pushOk ? Theme::text : Theme::textDim); g.drawText ("PUSH 2", line1.withTrimmedLeft (4), juce::Justification::centredLeft);
        drawLed (g, dv.removeFromLeft (12).toFloat().withSizeKeepingCentre (8, 8), ddjOk, Theme::blue);
        g.setColour (ddjOk ? Theme::text : Theme::textDim); g.drawText ("DDJ-400", dv.withTrimmedLeft (4), juce::Justification::centredLeft);

        // vumètre master
        auto m = meterR.reduced (0, 6);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar2 = m.removeFromTop (m.getHeight() / (2 - ch)).reduced (0, 1);
            g.setColour (Theme::bgDarker); g.fillRect (bar2);
            const float pk = ch == 0 ? e.masterPeakL.load() : e.masterPeakR.load();
            const float v = juce::jlimit (0.0f, 1.0f, juce::jmap (gainToDb (pk), -48.0f, 3.0f, 0.0f, 1.0f));
            g.setColour (v > 0.94f ? Theme::red : Theme::green);
            g.fillRect (bar2.withWidth ((int) (bar2.getWidth() * v)));
        }
        // CPU
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.0f, true));
        g.drawText ("CPU", cpuR.withHeight (cpuR.getHeight() / 2), juce::Justification::centredLeft);
        const float cpu = juce::jlimit (0.0f, 1.0f, e.cpuLoad.load());
        auto cb = cpuR.withTrimmedTop (cpuR.getHeight() / 2).reduced (0, 4);
        g.setColour (Theme::bgDarker); g.fillRect (cb);
        g.setColour (cpu > 0.8f ? Theme::red : Theme::accent); g.fillRect (cb.withWidth ((int) (cb.getWidth() * cpu)));
    }

    void TopBar::mouseDown (const juce::MouseEvent& e)
    {
        if (tempoR.contains (e.getPosition())) dragBpm = project.bpm.load();
    }

    void TopBar::mouseDrag (const juce::MouseEvent& e)
    {
        if (! tempoR.contains (e.getMouseDownPosition())) return;
        // glisser vertical : 1 BPM / 4 px (Maj = 0,01)
        const double fine = e.mods.isShiftDown() ? 0.01 : 0.25;
        studio.setBpm (juce::jlimit (40.0, 300.0, std::round ((dragBpm - e.getDistanceFromDragStartY() * fine) * 100.0) / 100.0));
    }

    void TopBar::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        if (tempoR.contains (e.getPosition()))
            studio.setBpm (juce::jlimit (40.0, 300.0, project.bpm.load() + (w.deltaY > 0 ? 1.0 : -1.0) * (e.mods.isShiftDown() ? 0.1 : 1.0)));
    }

    void TopBar::mouseDoubleClick (const juce::MouseEvent& e)
    {
        if (! tempoR.contains (e.getPosition())) return;
        auto* aw = new juce::AlertWindow ("Tempo", "BPM", juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("bpm", juce::String (project.bpm.load(), 2));
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton (L ("Annuler", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
        {
            if (r == 1) studio.setBpm (juce::jlimit (40.0, 300.0, aw->getTextEditorContents ("bpm").getDoubleValue()));
        }), true);
    }
}

namespace pushdj
{
    void StatusBar::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::panel);
        g.setColour (Theme::outline); g.drawHorizontalLine (0, 0, (float) getWidth());
        auto r = getLocalBounds().reduced (8, 0);

        juce::String right;
        if (auto* d = studio.deviceManager.getCurrentAudioDevice())
            right << d->getName() << "  " << juce::String (d->getCurrentSampleRate() / 1000.0, 1) << " kHz  " << d->getCurrentBufferSizeSamples() << L (" ech.", " samples");
        else right << L ("Aucune sortie audio (Reglages > Audio)", "No audio output (Settings > Audio)");
        g.setFont (Theme::font (11.5f));
        g.setColour (Theme::textDim);
        const int rw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), right) + 10;
        g.drawText (right, r.removeFromRight (rw), juce::Justification::centredRight);

        auto& p = project;
        const juce::String name = (p.file.existsAsFile() ? p.file.getFileNameWithoutExtension() : L ("Nouveau projet", "New project")) + (p.dirty ? " *" : "");
        const bool fresh = juce::Time::getMillisecondCounter() - hintTime < 8000 && hint.isNotEmpty();
        g.setColour (Theme::accent);
        g.drawText (name, r.removeFromLeft (200), juce::Justification::centredLeft, true);
        g.setColour (fresh ? Theme::text : Theme::textDim);
        g.drawText (fresh ? hint : L ("Glissez des sons, plugins et morceaux depuis le navigateur.  Espace = lecture, F5-F12 = vues.", "Drag sounds, plugins and tracks from the browser.  Space = play, F5-F12 = views."),
                    r, juce::Justification::centredLeft, true);
    }
}

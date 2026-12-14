#include "SessionView.h"
#include "../Controllers/Push2Controller.h"
#include "../DJ/Analysis.h"

namespace pushdj
{
    SessionView::SessionView (Studio& s) : StudioView (s)
    {
        for (auto* b : { &stopAllBtn, &captureBtn, &addSceneBtn }) addAndMakeVisible (b);
        addAndMakeVisible (quantBox); addAndMakeVisible (fixedBox); addAndMakeVisible (recArm);
        stopAllBtn.onClick = [this] { studio.engine.stopAllClips(); };
        captureBtn.onClick = [this] { studio.captureMidi(); };
        addSceneBtn.onClick = [this] { const juce::ScopedLock sl (project.lock); project.ensureScenes (project.numScenes + 1); studio.changed (true); };

        quantBox.addItemList ({ L ("Aucune", "None"), "1/16", "1/4", L ("1 mesure", "1 bar"), L ("2 mesures", "2 bars"), L ("4 mesures", "4 bars") }, 1);
        quantBox.setTooltip (L ("Quantification du lancement", "Launch quantization"));
        quantBox.setSelectedId (4, juce::dontSendNotification);
        quantBox.onChange = [this]
        {
            static const int q[] = { 1, TICKS_PER_STEP, PPQ, TICKS_PER_BAR, 2 * TICKS_PER_BAR, 4 * TICKS_PER_BAR };
            studio.engine.launchQuantizeTicks = q[juce::jlimit (0, 5, quantBox.getSelectedItemIndex())];
        };
        fixedBox.addItemList ({ L ("Longueur libre", "Free length"), L ("1 mesure", "1 bar"), L ("2 mesures", "2 bars"), L ("4 mesures", "4 bars"), L ("8 mesures", "8 bars"), L ("16 mesures", "16 bars") }, 1);
        fixedBox.setSelectedId (1, juce::dontSendNotification);
        fixedBox.onChange = [this]
        {
            static const int b[] = { 0, 1, 2, 4, 8, 16 };
            studio.fixedLengthBars = b[juce::jlimit (0, 5, fixedBox.getSelectedItemIndex())];
        };
        recArm.setTooltip (L ("Clic sur un slot vide = enregistrer un nouveau clip", "Click an empty slot = record a new clip"));
        recArm.onClick = [this] { studio.engine.recording = recArm.getToggleState(); };
    }

    juce::Rectangle<int> SessionView::pushArea() const
    {
        return getLocalBounds().removeFromBottom (getHeight() > 420 ? 130 : 0).reduced (8, 6);
    }

    juce::Rectangle<int> SessionView::gridArea() const
    {
        auto r = getLocalBounds();
        r.removeFromTop (34);
        r.removeFromBottom (getHeight() > 420 ? 130 : 0);
        return r;
    }

    void SessionView::resized()
    {
        auto top = getLocalBounds().removeFromTop (34).reduced (6, 4);
        stopAllBtn.setBounds (top.removeFromLeft (90)); top.removeFromLeft (6);
        recArm.setBounds (top.removeFromLeft (90)); top.removeFromLeft (6);
        captureBtn.setBounds (top.removeFromLeft (120)); top.removeFromLeft (6);
        addSceneBtn.setBounds (top.removeFromLeft (80)); top.removeFromLeft (12);
        quantBox.setBounds (top.removeFromLeft (110)); top.removeFromLeft (6);
        fixedBox.setBounds (top.removeFromLeft (140));
    }

    juce::Rectangle<int> SessionView::slotRect (int col, int scene) const
    {
        auto g = gridArea();
        return { g.getX() + col * colW - scrollX, g.getY() + headerH + scene * slotH - scrollY, colW - 2, slotH - 2 };
    }

    bool SessionView::hitSlot (juce::Point<int> p, int& col, int& scene) const
    {
        auto g = gridArea();
        if (p.y < g.getY() + headerH || p.x >= g.getRight() - sceneW) return false;
        col = (p.x - g.getX() + scrollX) / colW;
        scene = (p.y - g.getY() - headerH + scrollY) / slotH;
        return juce::isPositiveAndBelow (col, (int) project.channels.size()) && scene >= 0 && scene <= project.numScenes;
    }

    void SessionView::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDark);
        g.setColour (Theme::panel); g.fillRect (getLocalBounds().removeFromTop (34));
        {
            // tempo et tonalité du set (deck MASTER) : les boucles s'y calent
            auto info = getLocalBounds().removeFromTop (34).withLeft (fixedBox.getRight() + 12).reduced (4, 0);
            const int k = studio.setKey(), d = studio.setKeyDeck();
            juce::String s;
            s << juce::String (project.bpm.load(), 2) << " BPM";
            if (k >= 0) s << L ("   |   tonalite du set : ", "   |   set key: ") << Keys::camelot (k) << " " << Keys::name (k) << " (deck " << (d == 0 ? "A" : "B") << ")";
            s << L ("   |   B = bascule (lance a la mesure, re-clic = stop)   M = maintien (Maj+clic sur un clip pour changer)", "   |   T = toggle (launches on the bar, click again = stop)   G = gate (Shift+click a clip to change)");
            g.setColour (Theme::textDim); g.setFont (Theme::font (12.0f));
            g.drawFittedText (s, info, juce::Justification::centredLeft, 1, 0.8f);
        }

        const auto area = gridArea();
        const auto& eng = studio.engine;
        const double sessTick = (double) eng.getSessionTick();
        const bool blink = std::fmod (eng.getClockBeats(), 1.0) < 0.5;

        g.saveState();
        g.reduceClipRegion (area.withTrimmedRight (sceneW));
        for (int ci = 0; ci < (int) project.channels.size(); ++ci)
        {
            auto& c = *project.channels[(size_t) ci];
            const int x = area.getX() + ci * colW - scrollX;
            if (x > area.getRight() || x + colW < area.getX()) continue;
            // en-tête
            auto h = juce::Rectangle<int> (x, area.getY(), colW - 2, headerH - 2);
            const bool sel = project.selectedChannel == ci;
            g.setColour (sel ? c.colour : c.colour.withAlpha (0.45f));
            g.fillRect (h);
            g.setColour (sel ? juce::Colours::black : Theme::text);
            g.setFont (Theme::font (12.0f, true));
            g.drawText (c.name, h.reduced (4, 0).withTrimmedRight (20), juce::Justification::centredLeft);
            // mode de lancement : B = bascule, M = maintien
            {
                auto b = juce::Rectangle<int> (h.getRight() - 22, h.getY() + 7, 15, 15);
                g.setColour (c.launchMode.load() == 1 ? Theme::accent : juce::Colours::black.withAlpha (0.35f));
                g.fillRoundedRectangle (b.toFloat(), 3);
                g.setColour (c.launchMode.load() == 1 ? juce::Colours::black : Theme::text);
                g.setFont (Theme::font (10.0f, true));
                g.drawText (c.launchMode.load() == 1 ? L ("M", "G") : L ("B", "T"), b, juce::Justification::centred);
                if (c.preCue.load())      // pré-écoute au casque
                {
                    auto q = b.translated (-18, 0);
                    g.setColour (juce::Colour (255, 110, 0));
                    g.fillRoundedRectangle (q.toFloat(), 3);
                    g.setColour (juce::Colours::black);
                    g.drawText ("C", q, juce::Justification::centred);
                }
            }
            // vumètre
            const float pk = juce::jlimit (0.0f, 1.0f, c.peak.load());
            g.setColour (Theme::green.withAlpha (0.8f));
            g.fillRect (h.getRight() - 4, h.getBottom() - (int) (pk * h.getHeight()), 3, (int) (pk * h.getHeight()));

            for (int sc = 0; sc <= project.numScenes; ++sc)
            {
                auto r = slotRect (ci, sc);
                if (r.getBottom() < area.getY() + headerH) continue;
                if (sc == project.numScenes)
                {
                    // bouton stop du canal
                    g.setColour (Theme::panel); g.fillRect (r);
                    g.setColour (c.playingScene >= 0 ? Theme::text : Theme::textDim);
                    g.fillRect (r.withSizeKeepingCentre (10, 10));
                    continue;
                }
                const int pid = project.sessionSlot (c.id, sc);
                const bool playing = c.playingScene.load() == sc;
                const bool queued = c.queuedScene.load() == sc;
                const bool rec = studio.sessionRec.channelId == c.id && studio.sessionRec.scene == sc;
                auto* p = project.patternById (pid);
                if (p == nullptr)
                {
                    g.setColour (juce::Colour (0xff2a2e33)); g.fillRect (r);
                    g.setColour (studio.engine.recording ? Theme::red.withAlpha (0.6f) : Theme::panelLight);
                    if (studio.engine.recording) g.fillEllipse (r.withSizeKeepingCentre (8, 8).toFloat());
                    else g.fillRect (r.withSizeKeepingCentre (8, 8));
                    continue;
                }
                auto col = p->colour;
                g.setColour (playing ? col : col.withAlpha (0.55f));
                if (queued && ! blink) g.setColour (col.brighter (0.5f));
                if (rec) g.setColour (blink ? Theme::red : Theme::red.darker (0.4f));
                g.fillRect (r);
                // triangle play / point rec
                auto ic = r.removeFromLeft (18).toFloat().withSizeKeepingCentre (9, 10);
                g.setColour (playing ? juce::Colours::white : juce::Colours::black.withAlpha (0.6f));
                juce::Path tri; tri.addTriangle (ic.getX(), ic.getY(), ic.getX(), ic.getBottom(), ic.getRight(), ic.getCentreY());
                g.fillPath (tri);
                g.setColour (juce::Colours::black);
                g.setFont (Theme::font (11.5f, playing));
                juce::String label = p->name;
                if (auto* sp = dynamic_cast<SamplerProcessor*> (c.processor.get()); sp != nullptr && sp->isWarp() && sp->getLoopBpm() > 0)
                {
                    label << "  " << juce::String (sp->getLoopBpm(), 0);
                    if (const int tr = sp->keyTranspose(); tr != 0) label << (tr > 0 ? " +" : " ") << tr;
                }
                if (playing && c.queuedScene.load() == -2 && ! blink) g.setColour (juce::Colours::white);
                g.drawText (label, r.reduced (2, 0), juce::Justification::centredLeft);
                if (playing)
                {
                    const double prog = eng.clipProgress (c);
                    g.setColour (juce::Colours::white.withAlpha (0.8f));
                    g.fillRect (r.getX() - 18, r.getBottom() - 3, (int) ((r.getWidth() + 18) * prog), 3);
                }
            }
        }
        g.restoreState();

        // colonne des scènes
        auto sceneCol = area.withLeft (area.getRight() - sceneW);
        g.setColour (Theme::bgDarker); g.fillRect (sceneCol);
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
        g.drawText ("SCENES", sceneCol.withHeight (headerH), juce::Justification::centred);
        for (int sc = 0; sc <= project.numScenes; ++sc)
        {
            auto r = juce::Rectangle<int> (sceneCol.getX() + 2, area.getY() + headerH + sc * slotH - scrollY, sceneW - 4, slotH - 2);
            if (r.getY() < area.getY() + headerH) continue;
            g.setColour (Theme::panel); g.fillRect (r);
            if (sc == project.numScenes)
            {
                g.setColour (Theme::text); g.setFont (Theme::font (11.0f, true));
                g.drawText (L ("STOP TOUT", "STOP ALL"), r, juce::Justification::centred);
                continue;
            }
            auto ic = r.removeFromLeft (18).toFloat().withSizeKeepingCentre (9, 10);
            juce::Path tri; tri.addTriangle (ic.getX(), ic.getY(), ic.getX(), ic.getBottom(), ic.getRight(), ic.getCentreY());
            g.setColour (Theme::green); g.fillPath (tri);
            g.setColour (Theme::text); g.setFont (Theme::font (12.0f));
            const auto name = sc < project.sceneNames.size() && project.sceneNames[sc].isNotEmpty() ? project.sceneNames[sc] : "Scene " + juce::String (sc + 1);
            g.drawText (name, r.reduced (2, 0), juce::Justification::centredLeft);
        }

        // ---- Miroir de l'écran du Push 2 ----
        auto pa = pushArea();
        if (! pa.isEmpty())
        {
            g.setColour (Theme::bgDarker); g.fillRoundedRectangle (pa.toFloat(), 6);
            auto frame = studio.push ? studio.push->getFrame() : juce::Image();
            auto inner = pa.reduced (8);
            const bool connected = studio.push && studio.push->isConnected();
            g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
            g.drawText (connected ? (studio.push->isDisplayConnected() ? L ("PUSH 2 - connecte (ecran USB actif)", "PUSH 2 - connected (USB display active)") : L ("PUSH 2 - connecte (ecran USB indisponible)", "PUSH 2 - connected (USB display unavailable)"))
                                  : L ("PUSH 2 - non detecte (branchez-le en USB)", "PUSH 2 - not detected (plug it in over USB)"),
                        inner.removeFromTop (14), juce::Justification::centredLeft);
            if (frame.isValid())
            {
                auto fr = inner.withSizeKeepingCentre (std::min (inner.getWidth(), inner.getHeight() * 6), std::min (inner.getHeight(), inner.getWidth() / 6));
                g.drawImage (frame, fr.toFloat(), juce::RectanglePlacement::centred);
                g.setColour (Theme::outline); g.drawRect (fr);
            }
        }
    }

    void SessionView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
    {
        const auto area = gridArea();
        scrollX = juce::jlimit (0, std::max (0, (int) project.channels.size() * colW - (area.getWidth() - sceneW)), scrollX - (int) (w.deltaX * 400));
        scrollY = juce::jlimit (0, std::max (0, (project.numScenes + 1) * slotH - (area.getHeight() - headerH)), scrollY - (int) (w.deltaY * 300));
        repaint();
    }

    void SessionView::mouseDown (const juce::MouseEvent& e)
    {
        const auto area = gridArea();
        // colonne des scènes
        if (e.x >= area.getRight() - sceneW && e.y > area.getY() + headerH)
        {
            const int sc = (e.y - area.getY() - headerH + scrollY) / slotH;
            if (sc == project.numScenes) { studio.engine.stopAllClips(); return; }
            if (! juce::isPositiveAndBelow (sc, project.numScenes)) return;
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addItem (1, L ("Lancer la scene", "Launch scene"));
                m.addItem (2, L ("Copier la scene dans la playlist", "Copy scene to playlist"));
                m.addItem (3, L ("Renommer...", "Rename..."));
                m.showMenuAsync ({}, [this, sc] (int r)
                {
                    if (r == 1) studio.engine.launchScene (sc);
                    if (r == 2) studio.sceneToPlaylist (sc);
                    if (r == 3)
                    {
                        auto* aw = new juce::AlertWindow ("Scene", L ("Nom de la scene", "Scene name"), juce::MessageBoxIconType::NoIcon);
                        aw->addTextEditor ("n", sc < project.sceneNames.size() ? project.sceneNames[sc] : juce::String());
                        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                        aw->addButton (L ("Annuler", "Cancel"), 0);
                        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, sc] (int res)
                        {
                            if (res == 1)
                            {
                                while (project.sceneNames.size() <= sc) project.sceneNames.add ({});
                                project.sceneNames.set (sc, aw->getTextEditorContents ("n"));
                                studio.changed (true);
                            }
                        }), true);
                    }
                });
            }
            else studio.engine.launchScene (sc);
            return;
        }
        // en-têtes de canaux
        if (e.y >= area.getY() && e.y < area.getY() + headerH)
        {
            const int col = (e.x - area.getX() + scrollX) / colW;
            if (juce::isPositiveAndBelow (col, (int) project.channels.size())) studio.selectChannel (col);
            return;
        }
        int col, sc;
        if (! hitSlot (e.getPosition(), col, sc)) return;
        if (sc == project.numScenes) { studio.engine.stopClip (project.channels[(size_t) col]->id); return; }
        studio.selectChannel (col);
        if (e.mods.isPopupMenu()) { slotMenu (col, sc); return; }
        if (e.mods.isShiftDown()) { studio.toggleLaunchMode (col); repaint(); return; }
        studio.sessionPad (col, sc, true);
        heldCol = col; heldScene = sc;
        if (const int pid = project.sessionSlot (project.channels[(size_t) col]->id, sc); pid >= 0) studio.selectPattern (pid);
    }

    void SessionView::mouseUp (const juce::MouseEvent&)
    {
        if (heldCol >= 0) studio.sessionPad (heldCol, heldScene, false);
        heldCol = heldScene = -1;
    }

    void SessionView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        int col, sc;
        if (! hitSlot (e.getPosition(), col, sc) || sc >= project.numScenes) return;
        auto& c = *project.channels[(size_t) col];
        int pid = project.sessionSlot (c.id, sc);
        if (pid < 0)
        {
            // double-clic sur un slot vide : crée un clip vide d'une mesure
            studio.history.snapshot();
            const juce::ScopedLock sl (project.lock);
            auto& p = project.addPattern (c.name + " " + juce::String (sc + 1));
            p.colour = c.colour;
            p.lengthTicks = TICKS_PER_BAR;
            project.setSessionSlot (c.id, sc, p.id);
            pid = p.id;
        }
        studio.selectPattern (pid);
        studio.changed (true);
        if (onOpenPattern) onOpenPattern();
    }

    void SessionView::slotMenu (int col, int sc)
    {
        auto& c = *project.channels[(size_t) col];
        const int pid = project.sessionSlot (c.id, sc);
        juce::PopupMenu m;
        m.addItem (1, L ("Lancer", "Launch"), pid >= 0);
        m.addItem (2, L ("Editer dans le piano roll", "Edit in Piano Roll"), pid >= 0);
        m.addItem (3, L ("Dupliquer", "Duplicate"), pid >= 0);
        m.addItem (4, L ("Supprimer", "Delete"), pid >= 0);
        m.addSeparator();
        juce::PopupMenu pats;
        for (auto& p : project.patterns) pats.addItem (1000 + p->id, p->name, true, p->id == pid);
        m.addSubMenu (L ("Assigner un pattern", "Assign a pattern"), pats);
        m.addItem (5, L ("Arreter ce canal", "Stop this channel"));
        m.addSeparator();
        m.addItem (6, L ("Lancement : BASCULE (lance a la mesure, re-clic = stop)", "Launch: TOGGLE (launches on the bar, click again = stop)"), true, c.launchMode.load() == 0);
        m.addItem (7, L ("Lancement : MAINTIEN (joue tant que le pad est tenu)", "Launch: GATE (plays while the pad is held)"), true, c.launchMode.load() == 1);
        m.addItem (11, L ("CASQUE : pre-ecouter ce canal au casque seulement", "CUE: preview this channel in headphones only"), true, c.preCue.load());
        auto* sp = dynamic_cast<SamplerProcessor*> (c.processor.get());
        if (sp != nullptr)
        {
            juce::String loopInfo = sp->getLoopBpm() > 0 ? " (" + juce::String (sp->getLoopBpm(), 1) + " BPM, " + juce::String (sp->getLoopBeats()) + L (" temps)", " beats)") : L (" (tempo inconnu)", " (unknown tempo)");
            m.addItem (8, L ("Boucle calee sur le tempo du set", "Loop synced to the set tempo") + loopInfo, true, sp->isWarp());
            m.addItem (9, L ("Suivre la tonalite du set", "Follow the set key") + (sp->getLoopKey() >= 0 ? L (" (boucle en ", " (loop in ") + Keys::camelot (sp->getLoopKey()) + ")" : juce::String()), true, sp->isKeyFollow());
            m.addItem (10, L ("Pads : one shot (le son va jusqu'au bout)", "Pads: one shot (sound plays to the end)"), true, sp->isOneShot());
        }
        m.showMenuAsync ({}, [this, col, sc, cid = c.id, sp] (int r)
        {
            if (r == 6 || r == 7) if (auto* ch = project.channelById (cid)) { if ((ch->launchMode.load() == 1) != (r == 7)) studio.toggleLaunchMode (col); }
            if (r == 11) if (auto* ch = project.channelById (cid)) { ch->preCue = ! ch->preCue.load(); studio.changed(); }
            if (sp != nullptr && project.channelById (cid) != nullptr)
            {
                if (r == 8) sp->setWarp (! sp->isWarp());
                if (r == 9) sp->setKeyFollow (! sp->isKeyFollow());
                if (r == 10) sp->setOneShot (! sp->isOneShot());
                if (r >= 8 && r <= 10) studio.changed (true);
            }
            if (r == 1) studio.sessionSlotPressed (col, sc);
            if (r == 2) { studio.selectPattern (project.sessionSlot (cid, sc)); if (onOpenPattern) onOpenPattern(); }
            if (r == 3) studio.duplicateSessionSlot (col, sc);
            if (r == 4) studio.deleteSessionSlot (col, sc);
            if (r == 5) studio.engine.stopClip (cid);
            if (r >= 1000)
            {
                studio.history.snapshot();
                { const juce::ScopedLock sl (project.lock); project.setSessionSlot (cid, sc, r - 1000); }
                studio.changed (true);
            }
        });
    }

    // Déposer un son sur une case : clip prêt à lancer (boucle calée tempo + tonalité, ou rythme de départ)
    void SessionView::dropSound (const juce::File& f, juce::Point<int> pos)
    {
        int col = -1, sc = -1;
        if (! hitSlot (pos, col, sc)) { col = (pos.x - gridArea().getX() + scrollX) / colW; sc = -1; }
        if (sc >= project.numScenes) sc = -1;
        studio.addSoundToSession (f, col, sc);
    }

    void SessionView::filesDropped (const juce::StringArray& files, int x, int y)
    {
        for (auto& f : files) dropSound (juce::File (f), { x, y });
    }

    void SessionView::itemDropped (const SourceDetails& d)
    {
        auto p = decodeDrag (studio, d.description, d.sourceComponent.get());
        const int col = (d.localPosition.x - gridArea().getX() + scrollX) / colW;
        if (p.isFile) dropSound (p.file, d.localPosition);
        if (p.isItem && (p.item.kind == LoadableItem::BuiltinInstrument || p.item.kind == LoadableItem::PluginInstrument)
            && juce::isPositiveAndBelow (col, (int) project.channels.size()))
            studio.replaceInstrument (col, p.item);
    }
}

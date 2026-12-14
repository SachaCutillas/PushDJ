#include "PianoRollView.h"

namespace pushdj
{
    PianoRollView::PianoRollView (Studio& s) : StudioView (s)
    {
        setWantsKeyboardFocus (true);
        addAndMakeVisible (snapBox);
        snapBox.addItemList ({ L ("Aucune grille", "No snap"), "1/32", "1/16", "1/8", "1/4", L ("Mesure", "Bar"), L ("1/16 triolet", "1/16 triplet") }, 1);
        snapBox.setSelectedId (3, juce::dontSendNotification);
        snapBox.setTooltip (L ("Grille d'aimantation", "Snap grid"));
        addAndMakeVisible (channelBox);
        channelBox.setTooltip (L ("Canal edite", "Edited channel"));
        channelBox.onChange = [this] { if (channelBox.getSelectedId() > 0) studio.selectChannel (channelBox.getSelectedId() - 1); selection.clear(); };
        addAndMakeVisible (quantizeBtn);
        quantizeBtn.onClick = [this] { if (auto* c = channel()) studio.quantizePattern (project.currentPatternId, c->id, std::max (1, snap())); };
        addAndMakeVisible (clearBtn);
        clearBtn.onClick = [this]
        {
            if (auto* n = notes()) { studio.history.snapshot(); const juce::ScopedLock sl (project.lock); n->clear(); selection.clear(); studio.changed (true); }
        };
        scrollY = (127 - 84) * noteH;
        refreshChannelBox();
    }

    void PianoRollView::resized()
    {
        channelBox.setBounds (keysW + 4, 4, 200, 22);
        snapBox.setBounds (keysW + 210, 4, 120, 22);
        quantizeBtn.setBounds (keysW + 336, 4, 90, 22);
        clearBtn.setBounds (keysW + 430, 4, 70, 22);
    }

    void PianoRollView::refreshChannelBox()
    {
        channelBox.clear (juce::dontSendNotification);
        for (size_t i = 0; i < project.channels.size(); ++i) channelBox.addItem (project.channels[i]->name, (int) i + 1);
        channelBox.setSelectedId (project.selectedChannel + 1, juce::dontSendNotification);
    }

    int PianoRollView::snap() const
    {
        switch (snapBox.getSelectedId())
        {
            case 1: return 1;
            case 2: return PPQ / 8;
            case 3: return PPQ / 4;
            case 4: return PPQ / 2;
            case 5: return PPQ;
            case 6: return TICKS_PER_BAR;
            case 7: return PPQ / 6;
            default: return PPQ / 4;
        }
    }

    Channel* PianoRollView::channel() { return project.selected(); }

    std::vector<Note>* PianoRollView::notes()
    {
        auto* c = channel();
        auto* p = project.currentPattern();
        if (c == nullptr || p == nullptr) return nullptr;
        return &p->notesFor (c->id);
    }

    int PianoRollView::noteAt (juce::Point<int> pt, bool& onEdge)
    {
        onEdge = false;
        auto* ns = notes();
        if (ns == nullptr) return -1;
        for (int i = (int) ns->size(); --i >= 0;)
        {
            auto& n = (*ns)[(size_t) i];
            auto r = juce::Rectangle<int> (tickToX (n.start), keyToY (n.key), std::max (4, (int) (n.length * pxPerTick)), noteH);
            if (r.contains (pt)) { onEdge = pt.x > r.getRight() - 6; return i; }
        }
        return -1;
    }

    void PianoRollView::previewNote (int key, bool on)
    {
        if (auto* c = channel())
            studio.playLive (c->id, on ? juce::MidiMessage::noteOn (1, key, 0.8f) : juce::MidiMessage::noteOff (1, key));
    }

    void PianoRollView::paint (juce::Graphics& g)
    {
        if (channelBox.getNumItems() != (int) project.channels.size() || channelBox.getSelectedId() != project.selectedChannel + 1)
            refreshChannelBox();

        // Nouveau canal / pattern : centrer la vue sur ses notes
        if (auto* cc = channel(); cc != nullptr && (cc->id != centredChannel || project.currentPatternId != centredPattern) && gridArea().getHeight() > 0)
        {
            centredChannel = cc->id;
            centredPattern = project.currentPatternId;
            int lo = 128, hi = -1;
            if (auto* n = notes()) for (auto& x : *n) { lo = std::min (lo, x.key); hi = std::max (hi, x.key); }
            const int centreKey = hi >= 0 ? (lo + hi) / 2 : 60;
            scrollY = juce::jlimit (0, std::max (0, 128 * noteH - gridArea().getHeight()),
                                    (127 - centreKey) * noteH - gridArea().getHeight() / 2);
        }

        g.fillAll (Theme::bgDark);
        auto* p = project.currentPattern();
        auto* c = channel();
        const auto grid = gridArea();
        const juce::Colour noteCol = c != nullptr ? c->colour : Theme::accent;

        // Lignes de touches
        for (int key = 127; key >= 0; --key)
        {
            const int y = keyToY (key);
            if (y > grid.getBottom() || y + noteH < grid.getY()) continue;
            const bool black = juce::MidiMessage::isMidiNoteBlack (key);
            g.setColour (black ? juce::Colour (0xff272b30) : juce::Colour (0xff30353b));
            g.fillRect (grid.getX(), y, grid.getWidth(), noteH);
            g.setColour (juce::Colour (0xff23272b));
            g.drawHorizontalLine (y + noteH - 1, (float) grid.getX(), (float) grid.getRight());
        }
        // Grille verticale
        const int len = p != nullptr ? p->lengthTicks : TICKS_PER_BAR;
        g.saveState();
        g.reduceClipRegion (grid);
        const int first = std::max (0, xToTick (grid.getX()) / TICKS_PER_STEP);
        const int last = xToTick (grid.getRight()) / TICKS_PER_STEP + 1;
        for (int s = first; s <= last; ++s)
        {
            const int x = tickToX (s * TICKS_PER_STEP);
            g.setColour (s % 16 == 0 ? juce::Colour (0xff15181b) : s % 4 == 0 ? juce::Colour (0xff22262a) : juce::Colour (0xff2a2e33));
            g.drawVerticalLine (x, (float) grid.getY(), (float) grid.getBottom());
        }
        // Zone hors pattern
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<int>::leftTopRightBottom (tickToX (len), grid.getY(), grid.getRight(), grid.getBottom()));

        // Notes fantômes des autres canaux
        if (p != nullptr)
            for (auto& [chId, ns] : p->notes)
            {
                if (c != nullptr && chId == c->id) continue;
                for (auto& n : ns)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.06f));
                    g.fillRect (tickToX (n.start), keyToY (n.key), std::max (3, (int) (n.length * pxPerTick)), noteH - 1);
                }
            }

        if (auto* ns = notes())
            for (size_t i = 0; i < ns->size(); ++i)
            {
                auto& n = (*ns)[i];
                auto r = juce::Rectangle<float> ((float) tickToX (n.start), (float) keyToY (n.key), std::max (4.0f, n.length * pxPerTick), (float) noteH - 1);
                const bool sel = isSelected (i);
                g.setColour ((sel ? juce::Colour (0xfff0607a) : noteCol).withMultipliedBrightness (0.6f + 0.5f * n.velocity));
                g.fillRoundedRectangle (r, 2);
                g.setColour (sel ? juce::Colours::white : juce::Colours::black.withAlpha (0.5f));
                g.drawRoundedRectangle (r, 2, 1);
                if (r.getWidth() > 26 && noteH >= 11)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.7f));
                    g.setFont (Theme::font (9.5f));
                    g.drawText (noteName (n.key), r.reduced (3, 0), juce::Justification::centredLeft);
                }
            }

        // Tête de lecture
        if (studio.engine.isPlaying() && p != nullptr)
        {
            double t = std::fmod (studio.engine.getTransportTick(), (double) p->lengthTicks);
            if (c != nullptr && c->playingScene >= 0) t = studio.engine.clipProgress (*c) * p->lengthTicks;
            g.setColour (Theme::green);
            g.drawVerticalLine (tickToX (t), (float) grid.getY(), (float) grid.getBottom());
        }
        if (drag == Drag::Select)
        {
            g.setColour (Theme::accent.withAlpha (0.2f)); g.fillRect (rubber);
            g.setColour (Theme::accent); g.drawRect (rubber);
        }
        g.restoreState();

        // Règle
        auto ruler = juce::Rectangle<int> (keysW, toolbarH, getWidth() - keysW, rulerH);
        g.setColour (Theme::panel); g.fillRect (ruler);
        g.saveState(); g.reduceClipRegion (ruler);
        for (int b = std::max (0, xToTick (keysW) / TICKS_PER_BAR); b <= xToTick (getWidth()) / TICKS_PER_BAR + 1; ++b)
        {
            const int x = tickToX (b * TICKS_PER_BAR);
            g.setColour (Theme::textDim); g.drawVerticalLine (x, (float) ruler.getY() + 10, (float) ruler.getBottom());
            g.setColour (Theme::text); g.setFont (Theme::font (11.0f));
            g.drawText (juce::String (b + 1), x + 3, ruler.getY(), 30, 14, juce::Justification::centredLeft);
        }
        // fin de pattern (déplaçable)
        g.setColour (Theme::accent);
        const int ex = tickToX (len);
        juce::Path tri; tri.addTriangle ((float) ex - 6, (float) ruler.getY() + 8, (float) ex + 6, (float) ruler.getY() + 8, (float) ex, (float) ruler.getBottom());
        g.fillPath (tri);
        g.restoreState();

        // Clavier
        auto keys = juce::Rectangle<int> (0, grid.getY(), keysW, grid.getHeight());
        g.saveState(); g.reduceClipRegion (keys);
        for (int key = 127; key >= 0; --key)
        {
            const int y = keyToY (key);
            if (y > keys.getBottom() || y + noteH < keys.getY()) continue;
            const bool black = juce::MidiMessage::isMidiNoteBlack (key);
            g.setColour (key == previewKey ? Theme::accent : black ? juce::Colour (0xff1b1d20) : juce::Colour (0xffe8e8e8));
            g.fillRect (black ? 0 : 0, y, black ? keysW - 18 : keysW, noteH - 1);
            if (key % 12 == 0)
            {
                g.setColour (juce::Colours::black); g.setFont (Theme::font (10.0f, true));
                g.drawText (noteName (key), keysW - 34, y, 32, noteH, juce::Justification::centredRight);
            }
        }
        g.restoreState();

        // Vélocités
        auto va = velArea();
        g.setColour (Theme::bgDarker); g.fillRect (va);
        g.setColour (Theme::outline); g.drawHorizontalLine (va.getY(), 0, (float) getWidth());
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.0f));
        g.drawText (L ("VELOCITE", "VELOCITY"), 2, va.getY() + 2, keysW - 4, 14, juce::Justification::centredLeft);
        g.saveState(); g.reduceClipRegion (va);
        if (auto* ns = notes())
            for (size_t i = 0; i < ns->size(); ++i)
            {
                auto& n = (*ns)[i];
                const int x = tickToX (n.start);
                const int h = (int) ((va.getHeight() - 8) * n.velocity);
                g.setColour (isSelected (i) ? juce::Colour (0xfff0607a) : noteCol);
                g.fillRect (x, va.getBottom() - h, 3, h);
                g.fillEllipse ((float) x - 2, (float) (va.getBottom() - h - 3), 7, 7);
            }
        g.restoreState();

        // Barre d'outils
        g.setColour (Theme::panel); g.fillRect (0, 0, getWidth(), toolbarH);
        g.setColour (Theme::textDim); g.setFont (Theme::font (12.0f));
        g.drawText ((p ? p->name : juce::String()) + L ("   |   clic : dessiner   clic droit : effacer   Maj+glisser : selection   Cmd+molette : zoom", "   |   click: draw   right-click: delete   Shift+drag: select   Cmd+wheel: zoom"),
                    keysW + 510, 0, getWidth() - keysW - 520, toolbarH, juce::Justification::centredLeft);
    }

    void PianoRollView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        if (e.mods.isCommandDown())
        {
            const int tickAtMouse = xToTick (e.x);
            pxPerTick = juce::jlimit (0.05f, 6.0f, pxPerTick * (w.deltaY > 0 ? 1.15f : 1 / 1.15f));
            scrollX = std::max (0, (int) (tickAtMouse * pxPerTick) - (e.x - keysW));
        }
        else if (e.mods.isAltDown()) noteH = juce::jlimit (6, 30, noteH + (w.deltaY > 0 ? 1 : -1));
        else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            scrollX = std::max (0, scrollX - (int) ((e.mods.isShiftDown() ? w.deltaY : w.deltaX) * 400));
        else scrollY = juce::jlimit (0, std::max (0, 128 * noteH - gridArea().getHeight()), scrollY - (int) (w.deltaY * 300));
        repaint();
    }

    void PianoRollView::mouseMove (const juce::MouseEvent& e)
    {
        bool edge = false;
        if (gridArea().contains (e.getPosition()) && noteAt (e.getPosition(), edge) >= 0)
            setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
        else setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    void PianoRollView::mouseDown (const juce::MouseEvent& e)
    {
        grabKeyboardFocus();
        dragStart = e.getPosition();
        drag = Drag::None;
        auto* ns = notes();
        auto* p = project.currentPattern();
        if (ns == nullptr || p == nullptr) return;

        if (e.x < keysW && e.y > toolbarH + rulerH && e.y < velArea().getY())
        {
            previewKey = yToKey (e.y); previewNote (previewKey, true); drag = Drag::Preview; repaint(); return;
        }
        if (e.y >= toolbarH && e.y < toolbarH + rulerH)
        {
            if (std::abs (e.x - tickToX (p->lengthTicks)) < 10) { studio.history.snapshot(); drag = Drag::PatternEnd; }
            return;
        }
        if (velArea().contains (e.getPosition())) { studio.history.snapshot(); drag = Drag::Velocity; mouseDrag (e); return; }
        if (! gridArea().contains (e.getPosition())) return;

        bool edge = false;
        const int hit = noteAt (e.getPosition(), edge);
        if (e.mods.isPopupMenu())
        {
            studio.history.snapshot();
            drag = Drag::Erase;
            if (hit >= 0) { const juce::ScopedLock sl (project.lock); ns->erase (ns->begin() + hit); selection.clear(); studio.changed (true); }
            return;
        }
        if (e.mods.isShiftDown() && hit < 0) { drag = Drag::Select; rubber = {}; return; }

        studio.history.snapshot();
        if (hit >= 0)
        {
            if (! isSelected ((size_t) hit)) { if (! e.mods.isShiftDown()) selection.clear(); selection.push_back ((size_t) hit); }
            drag = edge ? Drag::Resize : Drag::Move;
            lastLength = (*ns)[(size_t) hit].length;
            previewNote ((*ns)[(size_t) hit].key, true);
            previewKey = (*ns)[(size_t) hit].key;
        }
        else
        {
            const int sn = snap();
            const int t = std::max (0, xToTick (e.x) / sn * sn);
            const int key = juce::jlimit (0, 127, yToKey (e.y));
            {
                const juce::ScopedLock sl (project.lock);
                ns->push_back ({ key, t, lastLength, 0.78f });
                if (t + lastLength > p->lengthTicks) p->lengthTicks = juce::jmin (TICKS_PER_BAR * 64, (t + lastLength + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR);
            }
            selection = { ns->size() - 1 };
            drag = Drag::Move;
            previewNote (key, true); previewKey = key;
        }
        dragOrig.clear();
        for (auto i : selection) dragOrig.push_back ((*ns)[i]);
        studio.changed (true);
    }

    void PianoRollView::mouseDrag (const juce::MouseEvent& e)
    {
        auto* ns = notes();
        auto* p = project.currentPattern();
        if (ns == nullptr || p == nullptr) return;
        const int sn = snap();
        switch (drag)
        {
            case Drag::Preview:
            {
                const int k = yToKey (e.y);
                if (k != previewKey) { previewNote (previewKey, false); previewKey = k; previewNote (k, true); }
                break;
            }
            case Drag::PatternEnd:
            {
                const int t = std::max (TICKS_PER_STEP, (xToTick (e.x) + TICKS_PER_STEP / 2) / TICKS_PER_STEP * TICKS_PER_STEP);
                const juce::ScopedLock sl (project.lock);
                p->lengthTicks = std::min (t, TICKS_PER_BAR * 64);
                break;
            }
            case Drag::Velocity:
            {
                const auto va = velArea();
                const float v = juce::jlimit (0.02f, 1.0f, (va.getBottom() - e.y) / (float) (va.getHeight() - 8));
                const int t = xToTick (e.x);
                const juce::ScopedLock sl (project.lock);
                for (size_t i = 0; i < ns->size(); ++i)
                {
                    auto& n = (*ns)[i];
                    if (std::abs (tickToX (n.start) - e.x) <= 4 || (! selection.empty() && isSelected (i) && std::abs (n.start - t) < sn))
                        n.velocity = v;
                }
                break;
            }
            case Drag::Erase:
            {
                bool edge;
                const int hit = noteAt (e.getPosition(), edge);
                if (hit >= 0) { const juce::ScopedLock sl (project.lock); ns->erase (ns->begin() + hit); }
                break;
            }
            case Drag::Select:
            {
                rubber = juce::Rectangle<int> (dragStart, e.getPosition());
                selection.clear();
                for (size_t i = 0; i < ns->size(); ++i)
                {
                    auto& n = (*ns)[i];
                    auto r = juce::Rectangle<int> (tickToX (n.start), keyToY (n.key), std::max (4, (int) (n.length * pxPerTick)), noteH);
                    if (r.intersects (rubber)) selection.push_back (i);
                }
                break;
            }
            case Drag::Move:
            {
                const int dt = (int) std::round ((e.x - dragStart.x) / pxPerTick / sn) * sn;
                const int dk = (dragStart.y - e.y + (dragStart.y > e.y ? noteH / 2 : -noteH / 2)) / noteH;
                const juce::ScopedLock sl (project.lock);
                for (size_t k = 0; k < selection.size() && k < dragOrig.size(); ++k)
                {
                    auto& n = (*ns)[selection[k]];
                    n.start = std::max (0, dragOrig[k].start + dt);
                    n.key = juce::jlimit (0, 127, dragOrig[k].key + dk);
                }
                if (! selection.empty())
                {
                    const int k = (*ns)[selection[0]].key;
                    if (k != previewKey) { previewNote (previewKey, false); previewKey = k; previewNote (k, true); }
                }
                break;
            }
            case Drag::Resize:
            {
                const int dt = (int) std::round ((e.x - dragStart.x) / pxPerTick / sn) * sn;
                const juce::ScopedLock sl (project.lock);
                for (size_t k = 0; k < selection.size() && k < dragOrig.size(); ++k)
                {
                    auto& n = (*ns)[selection[k]];
                    n.length = std::max (std::max (1, sn), dragOrig[k].length + dt);
                    lastLength = n.length;
                }
                break;
            }
            default: break;
        }
        repaint();
    }

    void PianoRollView::mouseUp (const juce::MouseEvent&)
    {
        if (previewKey >= 0) { previewNote (previewKey, false); previewKey = -1; }
        if (drag != Drag::None && drag != Drag::Select && drag != Drag::Preview) studio.changed (true);
        drag = Drag::None;
        repaint();
    }

    void PianoRollView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        bool edge;
        auto* ns = notes();
        const int hit = noteAt (e.getPosition(), edge);
        if (ns != nullptr && hit >= 0)
        {
            const juce::ScopedLock sl (project.lock);
            ns->erase (ns->begin() + hit);
            selection.clear();
            studio.changed (true);
        }
    }

    bool PianoRollView::keyPressed (const juce::KeyPress& k)
    {
        auto* ns = notes();
        if (ns == nullptr) return false;
        const int code = k.getKeyCode();
        if (k.getModifiers().isCommandDown() && code == 'A') { selection.clear(); for (size_t i = 0; i < ns->size(); ++i) selection.push_back (i); repaint(); return true; }
        if (selection.empty()) return false;
        if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
        {
            studio.history.snapshot();
            std::sort (selection.rbegin(), selection.rend());
            const juce::ScopedLock sl (project.lock);
            for (auto i : selection) if (i < ns->size()) ns->erase (ns->begin() + (long) i);
            selection.clear();
            studio.changed (true);
            return true;
        }
        int dk = 0, dt = 0;
        if (code == juce::KeyPress::upKey) dk = k.getModifiers().isShiftDown() ? 12 : 1;
        if (code == juce::KeyPress::downKey) dk = k.getModifiers().isShiftDown() ? -12 : -1;
        if (code == juce::KeyPress::rightKey) dt = snap();
        if (code == juce::KeyPress::leftKey) dt = -snap();
        if (dk != 0 || dt != 0)
        {
            studio.history.snapshot();
            const juce::ScopedLock sl (project.lock);
            for (auto i : selection)
                if (i < ns->size()) { auto& n = (*ns)[i]; n.key = juce::jlimit (0, 127, n.key + dk); n.start = std::max (0, n.start + dt); }
            studio.changed (true);
            return true;
        }
        if (k.getModifiers().isCommandDown() && code == 'D')
        {
            studio.history.snapshot();
            int mn = INT_MAX, mx = 0;
            for (auto i : selection) { mn = std::min (mn, (*ns)[i].start); mx = std::max (mx, (*ns)[i].start + (*ns)[i].length); }
            const int span = ((mx - mn + snap() - 1) / std::max (1, snap())) * std::max (1, snap());
            const juce::ScopedLock sl (project.lock);
            std::vector<size_t> ns2;
            const size_t count = selection.size();
            for (size_t k2 = 0; k2 < count; ++k2) { auto n = (*ns)[selection[k2]]; n.start += span; ns->push_back (n); ns2.push_back (ns->size() - 1); }
            selection = ns2;
            studio.changed (true);
            return true;
        }
        return false;
    }
}

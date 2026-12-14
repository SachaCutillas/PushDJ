#include "PlaylistView.h"
#include "../Engine/BuiltinProcessors.h"

namespace pushdj
{
    PlaylistView::PlaylistView (Studio& s) : StudioView (s) {}

    std::vector<PlaylistView::PickItem> PlaylistView::pickItems() const
    {
        std::vector<PickItem> v;
        for (auto& p : project.patterns) v.push_back ({ p->name, p->colour, p->id, -1 });
        for (auto& c : project.channels)
            if (auto* sp = dynamic_cast<SamplerProcessor*> (c->processor.get()))
                if (sp->getSample() != nullptr && sp->getSample()->lengthSeconds() > 1.5)
                    v.push_back ({ "~ " + c->name, c->colour, -1, c->id });
        return v;
    }

    int PlaylistView::clipAt (juce::Point<int> pt, bool& edge) const
    {
        edge = false;
        for (int i = (int) project.clips.size(); --i >= 0;)
        {
            auto& c = project.clips[(size_t) i];
            auto r = juce::Rectangle<int> (tickToX (c.start), trackToY (c.track) + 1, std::max (4, (int) (c.length * pxPerTick)), trackH - 2);
            if (r.contains (pt)) { edge = pt.x > r.getRight() - 7; return i; }
        }
        return -1;
    }

    void PlaylistView::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDark);

        // ---- Picker (patterns / clips audio) ----
        auto items = pickItems();
        if (brushPattern < 0 && brushChannel < 0) brushPattern = project.currentPatternId;
        g.setColour (Theme::bgDarker); g.fillRect (0, 0, pickerW, getHeight());
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
        g.drawText ("PATTERNS / AUDIO", 6, 2, pickerW - 8, 18, juce::Justification::centredLeft);
        for (size_t i = 0; i < items.size(); ++i)
        {
            auto r = juce::Rectangle<int> (4, 22 + (int) i * 22, pickerW - 8, 20);
            const bool sel = (items[i].patternId >= 0 && items[i].patternId == brushPattern) || (items[i].channelId >= 0 && items[i].channelId == brushChannel);
            g.setColour (sel ? items[i].col : items[i].col.withAlpha (0.35f));
            g.fillRoundedRectangle (r.toFloat(), 3);
            g.setColour (sel ? juce::Colours::black : Theme::text);
            g.setFont (Theme::font (12.0f, sel));
            g.drawText (items[i].name, r.reduced (6, 0), juce::Justification::centredLeft);
        }

        // ---- Pistes ----
        const auto L = lanes();
        g.saveState();
        g.reduceClipRegion (pickerW, rulerH, getWidth() - pickerW, getHeight() - rulerH);
        for (int t = 0; t < (int) project.tracks.size(); ++t)
        {
            const int y = trackToY (t);
            if (y > getHeight() || y + trackH < rulerH) continue;
            auto& tr = project.tracks[(size_t) t];
            g.setColour (t % 2 ? juce::Colour (0xff2d3238) : juce::Colour (0xff30363c));
            g.fillRect (L.getX(), y, L.getWidth(), trackH);
            g.setColour (Theme::panel); g.fillRect (pickerW, y, headerW, trackH - 1);
            drawLed (g, juce::Rectangle<float> ((float) pickerW + 6, (float) y + trackH / 2 - 5, 10, 10), ! tr.mute);
            g.setColour (Theme::text); g.setFont (Theme::font (12.0f));
            g.drawText (tr.name, pickerW + 22, y, headerW - 24, trackH, juce::Justification::centredLeft);
            g.setColour (Theme::outline); g.drawHorizontalLine (y + trackH - 1, (float) pickerW, (float) getWidth());
        }
        // grille
        g.reduceClipRegion (L);
        for (int b = std::max (0, xToTick (L.getX()) / PPQ); b <= xToTick (getWidth()) / PPQ + 1; ++b)
        {
            const int x = tickToX (b * PPQ);
            if (b % 4 != 0 && pxPerTick < 0.08f) continue;
            g.setColour (b % 4 == 0 ? juce::Colour (0xff1c1f23) : juce::Colour (0xff292d32));
            g.drawVerticalLine (x, (float) L.getY(), (float) L.getBottom());
        }
        // clips
        for (size_t i = 0; i < project.clips.size(); ++i)
        {
            auto& c = project.clips[i];
            auto r = juce::Rectangle<float> ((float) tickToX (c.start), (float) trackToY (c.track) + 1, std::max (4.0f, c.length * pxPerTick), (float) trackH - 2);
            if (r.getRight() < L.getX() || r.getX() > getWidth()) continue;
            juce::Colour col = Theme::accent;
            juce::String name;
            if (c.isAudio()) { if (auto* ch = project.channelById (c.channelId)) { col = ch->colour; name = ch->name; } }
            else if (auto* p = project.patternById (c.patternId)) { col = p->colour; name = p->name; }
            if (c.muted) col = col.withSaturation (0.1f).darker (0.4f);
            g.setColour (col.withAlpha (0.35f)); g.fillRoundedRectangle (r, 3);
            g.setColour (col); g.fillRect (r.withHeight (14));
            g.setColour (juce::Colours::black); g.setFont (Theme::font (11.0f, true));
            g.drawText (name, r.withHeight (14).reduced (4, 0), juce::Justification::centredLeft);
            auto body = r.withTrimmedTop (15).reduced (1, 2);
            if (c.isAudio())
            {
                if (auto* ch = project.channelById (c.channelId))
                    if (auto* sp = dynamic_cast<SamplerProcessor*> (ch->processor.get()))
                        if (auto smp = sp->getSample(); smp != nullptr && ! smp->peaks.empty())
                        {
                            const double secPerTick = 60.0 / (project.bpm.load() * PPQ);
                            g.setColour (col.brighter (0.4f));
                            for (int x = 0; x < (int) body.getWidth(); ++x)
                            {
                                const double sec = (c.offset + x / pxPerTick) * secPerTick;
                                const int k = (int) (sec * smp->sampleRate / 256);
                                if (k < 0 || k >= (int) smp->peaks.size()) break;
                                const float h = smp->peaks[(size_t) k] * body.getHeight() * 0.5f;
                                g.drawVerticalLine ((int) body.getX() + x, body.getCentreY() - h, body.getCentreY() + h);
                            }
                        }
            }
            else if (auto* p = project.patternById (c.patternId))
            {
                int lo = 127, hi = 0;
                for (auto& [chId, ns] : p->notes) for (auto& n : ns) { lo = std::min (lo, n.key); hi = std::max (hi, n.key); }
                if (lo <= hi)
                {
                    const float rh = body.getHeight() / (float) (hi - lo + 1);
                    g.setColour (col.brighter (0.5f));
                    for (int rep = 0; rep * p->lengthTicks < c.length; ++rep)
                        for (auto& [chId, ns] : p->notes)
                            for (auto& n : ns)
                            {
                                const double t = rep * p->lengthTicks + n.start - c.offset;
                                if (t < 0 || t >= c.length) continue;
                                g.fillRect (body.getX() + (float) t * pxPerTick, body.getBottom() - (n.key - lo + 1) * rh,
                                            std::max (1.5f, n.length * pxPerTick), std::max (1.5f, rh));
                            }
                }
            }
            g.setColour (Theme::outline); g.drawRoundedRectangle (r, 3, 1);
        }
        // tête de lecture
        if (studio.engine.playMode.load() == PlayMode::Song)
        {
            g.setColour (Theme::green);
            g.drawVerticalLine (tickToX (studio.engine.getTransportTick()), (float) L.getY(), (float) L.getBottom());
        }
        g.restoreState();

        // ---- Règle ----
        auto ruler = juce::Rectangle<int> (pickerW + headerW, 0, getWidth() - pickerW - headerW, rulerH);
        g.setColour (Theme::panel); g.fillRect (pickerW, 0, getWidth() - pickerW, rulerH);
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
        g.drawText (studio.engine.playMode.load() == PlayMode::Song ? "SONG" : pushdj::L ("PAT (L pour SONG)", "PAT (L for SONG)"), pickerW + 4, 0, headerW - 8, rulerH, juce::Justification::centredLeft);
        g.saveState(); g.reduceClipRegion (ruler);
        const int barStep = pxPerTick * TICKS_PER_BAR < 30 ? 4 : 1;
        for (int b = std::max (0, xToTick (ruler.getX()) / TICKS_PER_BAR); b <= xToTick (getWidth()) / TICKS_PER_BAR + 1; ++b)
        {
            if (b % barStep) continue;
            const int x = tickToX (b * TICKS_PER_BAR);
            g.setColour (Theme::textDim); g.drawVerticalLine (x, 12, (float) rulerH);
            g.setColour (Theme::text); g.drawText (juce::String (b + 1), x + 3, 0, 40, 14, juce::Justification::centredLeft);
        }
        const int px = tickToX (studio.engine.getTransportTick());
        juce::Path tri; tri.addTriangle ((float) px - 6, 12, (float) px + 6, 12, (float) px, (float) rulerH);
        g.setColour (studio.engine.playMode.load() == PlayMode::Song ? Theme::green : Theme::textDim);
        g.fillPath (tri);
        g.restoreState();
    }

    void PlaylistView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        if (e.mods.isCommandDown())
        {
            const int t = xToTick (e.x);
            pxPerTick = juce::jlimit (0.01f, 2.0f, pxPerTick * (w.deltaY > 0 ? 1.15f : 1 / 1.15f));
            scrollX = std::max (0, (int) (t * pxPerTick) - (e.x - pickerW - headerW));
        }
        else if (e.mods.isAltDown()) trackH = juce::jlimit (22, 120, trackH + (w.deltaY > 0 ? 4 : -4));
        else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            scrollX = std::max (0, scrollX - (int) ((e.mods.isShiftDown() ? w.deltaY : w.deltaX) * 500));
        else scrollY = juce::jlimit (0, std::max (0, (int) project.tracks.size() * trackH - (getHeight() - rulerH)), scrollY - (int) (w.deltaY * 300));
        repaint();
    }

    void PlaylistView::mouseMove (const juce::MouseEvent& e)
    {
        bool edge = false;
        const int c = lanes().contains (e.getPosition()) ? clipAt (e.getPosition(), edge) : -1;
        setMouseCursor (c >= 0 ? (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor) : juce::MouseCursor::NormalCursor);
    }

    void PlaylistView::mouseDown (const juce::MouseEvent& e)
    {
        dragStart = e.getPosition();
        drag = Drag::None;
        if (e.x < pickerW)
        {
            auto items = pickItems();
            const int i = (e.y - 22) / 22;
            if (juce::isPositiveAndBelow (i, (int) items.size()))
            {
                brushPattern = items[(size_t) i].patternId;
                brushChannel = items[(size_t) i].channelId;
                if (brushPattern >= 0) studio.selectPattern (brushPattern);
                if (e.mods.isPopupMenu() && brushPattern >= 0)
                {
                    juce::PopupMenu m;
                    m.addItem (1, L ("Cloner", "Clone")); m.addItem (2, L ("Supprimer", "Delete")); m.addItem (3, L ("Ouvrir dans le piano roll", "Open in Piano Roll"));
                    const int pid = brushPattern;
                    m.showMenuAsync ({}, [this, pid] (int r)
                    {
                        if (r == 1) studio.clonePattern (pid);
                        if (r == 2) studio.deletePattern (pid);
                        if (r == 3 && onOpenPattern) { studio.selectPattern (pid); onOpenPattern(); }
                    });
                }
            }
            repaint();
            return;
        }
        if (e.y < rulerH && e.x > pickerW + headerW)
        {
            drag = Drag::Ruler;
            studio.engine.playMode = PlayMode::Song;
            studio.engine.setPosition (std::max (0, xToTick (e.x) / PPQ * PPQ));
            studio.changed();
            return;
        }
        const int track = yToTrack (e.y);
        if (! juce::isPositiveAndBelow (track, (int) project.tracks.size())) return;
        if (e.x < pickerW + headerW)
        {
            if (e.x < pickerW + 20) { project.tracks[(size_t) track].mute = ! project.tracks[(size_t) track].mute; studio.changed (true); }
            return;
        }

        bool edge = false;
        const int hit = clipAt (e.getPosition(), edge);
        studio.history.snapshot();
        if (e.mods.isPopupMenu())
        {
            drag = Drag::Erase;
            if (hit >= 0) { const juce::ScopedLock sl (project.lock); project.clips.erase (project.clips.begin() + hit); studio.changed (true); }
            return;
        }
        if (hit >= 0)
        {
            if (e.mods.isCommandDown()) { project.clips[(size_t) hit].muted = ! project.clips[(size_t) hit].muted; studio.changed (true); return; }
            dragClip = hit;
            dragOrig = project.clips[(size_t) hit];
            drag = edge ? Drag::Resize : Drag::Move;
            if (! dragOrig.isAudio()) studio.selectPattern (dragOrig.patternId);
            if (e.mods.isShiftDown() && drag == Drag::Move)
            {
                // Maj + glisser : duplique le clip
                const juce::ScopedLock sl (project.lock);
                project.clips.push_back (dragOrig);
                dragClip = (int) project.clips.size() - 1;
            }
            return;
        }

        // Peindre l'élément sélectionné
        PlaylistClip c;
        c.track = track;
        c.start = std::max (0, xToTick (e.x) / snapTicks() * snapTicks());
        if (brushChannel >= 0)
        {
            auto* ch = project.channelById (brushChannel);
            auto* sp = ch ? dynamic_cast<SamplerProcessor*> (ch->processor.get()) : nullptr;
            if (sp == nullptr || sp->getSample() == nullptr) return;
            c.channelId = brushChannel;
            c.length = std::max (TICKS_PER_STEP, (int) (sp->getSample()->lengthSeconds() * project.bpm.load() * PPQ / 60.0));
        }
        else
        {
            auto* p = project.patternById (brushPattern >= 0 ? brushPattern : project.currentPatternId);
            if (p == nullptr) return;
            c.patternId = p->id;
            c.length = p->lengthTicks;
        }
        {
            const juce::ScopedLock sl (project.lock);
            project.clips.push_back (c);
        }
        dragClip = (int) project.clips.size() - 1;
        dragOrig = c;
        drag = Drag::Move;
        studio.engine.playMode = PlayMode::Song;
        studio.changed (true);
    }

    void PlaylistView::mouseDrag (const juce::MouseEvent& e)
    {
        if (drag == Drag::Ruler) { studio.engine.setPosition (std::max (0, xToTick (e.x) / PPQ * PPQ)); return; }
        if (drag == Drag::Erase)
        {
            bool edge;
            const int hit = clipAt (e.getPosition(), edge);
            if (hit >= 0) { const juce::ScopedLock sl (project.lock); project.clips.erase (project.clips.begin() + hit); repaint(); }
            return;
        }
        if (! juce::isPositiveAndBelow (dragClip, (int) project.clips.size())) return;
        const int sn = e.mods.isAltDown() ? TICKS_PER_STEP : snapTicks();
        const int dt = (int) std::round ((e.x - dragStart.x) / pxPerTick / sn) * sn;
        const juce::ScopedLock sl (project.lock);
        auto& c = project.clips[(size_t) dragClip];
        if (drag == Drag::Move)
        {
            c.start = std::max (0, dragOrig.start + dt);
            c.track = juce::jlimit (0, (int) project.tracks.size() - 1, yToTrack (e.y));
        }
        else if (drag == Drag::Resize) c.length = std::max (sn, dragOrig.length + dt);
        repaint();
    }

    void PlaylistView::mouseUp (const juce::MouseEvent&)
    {
        if (drag == Drag::Move || drag == Drag::Resize || drag == Drag::Erase) studio.changed (true);
        drag = Drag::None;
        dragClip = -1;
    }

    void PlaylistView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        bool edge;
        const int hit = clipAt (e.getPosition(), edge);
        if (hit >= 0 && ! project.clips[(size_t) hit].isAudio())
        {
            studio.selectPattern (project.clips[(size_t) hit].patternId);
            if (onOpenPattern) onOpenPattern();
        }
    }

    void PlaylistView::addAudioClip (const juce::File& f, int x, int y)
    {
        if (! Library::isAudioFile (f)) return;
        auto s = studio.loadSample (f);
        if (s == nullptr) return;
        auto* ch = studio.addSamplerChannel (s);
        if (ch == nullptr) return;
        if (auto* sp = dynamic_cast<SamplerProcessor*> (ch->processor.get()))
            if (auto* p = sp->getParameters()[6]) p->setValueNotifyingHost (1.0f);   // one-shot
        studio.history.snapshot();
        PlaylistClip c;
        c.track = juce::jlimit (0, (int) project.tracks.size() - 1, yToTrack (y));
        c.start = std::max (0, xToTick (x) / PPQ * PPQ);
        c.channelId = ch->id;
        c.length = std::max (TICKS_PER_STEP, (int) (s->lengthSeconds() * project.bpm.load() * PPQ / 60.0));
        {
            const juce::ScopedLock sl (project.lock);
            project.clips.push_back (c);
        }
        brushChannel = ch->id; brushPattern = -1;
        studio.engine.playMode = PlayMode::Song;
        studio.changed (true);
    }

    void PlaylistView::filesDropped (const juce::StringArray& files, int x, int y)
    {
        int yy = y;
        for (auto& f : files) { addAudioClip (juce::File (f), x, yy); yy += trackH; }
    }

    void PlaylistView::itemDropped (const SourceDetails& d)
    {
        auto p = decodeDrag (studio, d.description, d.sourceComponent.get());
        if (p.isFile) addAudioClip (p.file, d.localPosition.x, d.localPosition.y);
    }
}

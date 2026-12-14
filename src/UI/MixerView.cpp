#include "MixerView.h"

namespace pushdj
{
    MixerView::MixerView (Studio& s) : StudioView (s) {}

    juce::Rectangle<int> MixerView::stripRect (int i) const
    {
        auto a = stripsArea();
        // Le master est fixe à gauche, les inserts défilent
        if (i == 0) return { a.getX() + 2, a.getY() + 4, stripW + 8, a.getHeight() - 8 };
        return { a.getX() + stripW + 16 + (i - 1) * stripW - scrollX, a.getY() + 4, stripW - 2, a.getHeight() - 8 };
    }

    int MixerView::stripAt (int x) const
    {
        for (int i = 0; i < (int) project.inserts.size(); ++i)
        {
            auto r = stripRect (i);
            if (i > 0 && r.getX() < stripRect (0).getRight()) continue;
            if (x >= r.getX() && x < r.getRight()) return i;
        }
        return -1;
    }

    int MixerView::fxSlotAt (juce::Point<int> p) const
    {
        auto a = fxArea();
        const int i = (p.y - a.getY() - 30) / fxRowH;
        return p.x >= a.getX() && juce::isPositiveAndBelow (i, FX_SLOTS) ? i : -1;
    }

    void MixerView::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDark);
        // canaux du Channel Rack routés vers chaque insert (comme les flèches de FL)
        const int selIns = project.selected() ? project.selected()->insert : -1;

        auto drawStrip = [&] (int i)
        {
            auto& ins = *project.inserts[(size_t) i];
            auto s = stripRect (i);
            const bool sel = i == selectedInsert;
            g.setColour (sel ? Theme::panelLight : Theme::panel);
            g.fillRoundedRectangle (s.toFloat(), 3);
            if (i == selIns) { g.setColour (Theme::accent); g.drawRoundedRectangle (s.toFloat(), 3, 1.5f); }
            // en-tête
            auto head = s.withHeight (20);
            g.setColour (ins.colour.withAlpha (i == 0 ? 0.9f : 0.6f));
            g.fillRect (head.reduced (2, 2));
            g.setColour (Theme::text); g.setFont (Theme::font (10.5f, true));
            g.drawText (i == 0 ? "MASTER" : (ins.name.isNotEmpty() ? ins.name : "Insert " + juce::String (i)), head.reduced (3, 0), juce::Justification::centred);
            drawMiniKnob (g, panRect (s).toFloat(), (ins.pan + 1) * 0.5f, true);
            g.setFont (Theme::font (9.5f, true));
            drawLed (g, muteRect (s).toFloat().withSizeKeepingCentre (10, 10), ! ins.mute);
            g.setColour (ins.solo ? Theme::accent : Theme::stepOff);
            g.fillRoundedRectangle (soloRect (s).toFloat(), 2);
            g.setColour (ins.solo ? juce::Colours::black : Theme::textDim);
            g.drawText ("S", soloRect (s), juce::Justification::centred);

            // fader
            auto fr = faderRect (s);
            g.setColour (Theme::bgDarker); g.fillRect (fr.withSizeKeepingCentre (4, fr.getHeight()));
            const int zeroY = fr.getBottom() - (int) (0.8f * fr.getHeight());
            g.setColour (Theme::textDim); g.drawHorizontalLine (zeroY, (float) fr.getX(), (float) fr.getRight());
            const int capY = fr.getBottom() - (int) (ins.volume * fr.getHeight());
            g.setColour (juce::Colour (0xffbfc5cb)); g.fillRoundedRectangle (juce::Rectangle<float> ((float) fr.getX(), (float) capY - 7, (float) fr.getWidth(), 14), 2);
            g.setColour (Theme::outline); g.drawHorizontalLine (capY, (float) fr.getX() + 2, (float) fr.getRight() - 2);

            // vumètre stéréo
            auto mr = meterRect (s);
            g.setColour (Theme::bgDarker); g.fillRect (mr);
            auto drawBar = [&] (juce::Rectangle<int> r, float pk)
            {
                const float db = gainToDb (pk);
                const float h = juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 6.0f, 0.0f, 1.0f));
                juce::ColourGradient gr (Theme::green, 0, (float) r.getBottom(), Theme::red, 0, (float) r.getY(), false);
                gr.addColour (0.75, juce::Colour (0xffe0d040));
                g.setGradientFill (gr);
                g.fillRect (r.withTop (r.getBottom() - (int) (h * r.getHeight())));
            };
            drawBar (mr.withWidth (5), ins.peakL.load());
            drawBar (mr.withTrimmedLeft (7), ins.peakR.load());

            // dB + insert FX actifs
            g.setColour (Theme::textDim); g.setFont (Theme::font (10.0f));
            const float db = gainToDb (faderToGain (ins.volume));
            g.drawText (db <= -59.0f ? "-inf" : juce::String (db, 1), s.getX(), s.getBottom() - 24, s.getWidth(), 12, juce::Justification::centred);
            int nfx = 0; for (auto& f : ins.fx) nfx += f != nullptr;
            g.setColour (nfx ? Theme::accent : Theme::textDim.withAlpha (0.4f));
            g.drawText (nfx ? juce::String (nfx) + " FX" : "-", s.getX(), s.getBottom() - 12, s.getWidth(), 12, juce::Justification::centred);
        };

        g.saveState();
        g.reduceClipRegion (stripsArea().withTrimmedLeft (stripW + 14));
        for (int i = 1; i < (int) project.inserts.size(); ++i)
        {
            auto r = stripRect (i);
            if (r.getRight() < 0 || r.getX() > stripsArea().getRight()) continue;
            drawStrip (i);
        }
        g.restoreState();
        drawStrip (0);

        // ---- panneau FX de l'insert sélectionné ----
        auto fa = fxArea();
        g.setColour (Theme::bgDarker); g.fillRect (fa);
        if (! juce::isPositiveAndBelow (selectedInsert, (int) project.inserts.size())) return;
        auto& ins = *project.inserts[(size_t) selectedInsert];
        g.setColour (Theme::text); g.setFont (Theme::font (13.0f, true));
        g.drawText ((selectedInsert == 0 ? juce::String ("Master") : (ins.name.isNotEmpty() ? ins.name : "Insert " + juce::String (selectedInsert))) + L (" - effets", " - effects"),
                    fa.getX() + 8, fa.getY() + 4, fa.getWidth() - 16, 22, juce::Justification::centredLeft);
        for (int k = 0; k < FX_SLOTS; ++k)
        {
            auto r = juce::Rectangle<int> (fa.getX() + 6, fa.getY() + 30 + k * fxRowH, fa.getWidth() - 12, fxRowH - 3);
            auto* f = ins.fx[(size_t) k].get();
            g.setColour (f ? Theme::panelLight : Theme::panel);
            g.fillRoundedRectangle (r.toFloat(), 3);
            drawLed (g, r.removeFromLeft (20).toFloat().withSizeKeepingCentre (10, 10), f && ! f->bypass);
            g.setColour (f ? Theme::text : Theme::textDim);
            g.setFont (Theme::font (12.0f));
            g.drawText (f ? f->name : "Slot " + juce::String (k + 1) + L ("  (clic = ajouter)", "  (click = add)"), r.reduced (4, 0), juce::Justification::centredLeft);
        }
        // routage : quels canaux arrivent ici
        juce::StringArray from;
        for (auto& c : project.channels) if (c->insert == selectedInsert) from.add (c->name);
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f));
        const int ty = fa.getY() + 34 + FX_SLOTS * fxRowH;
        g.drawFittedText (L ("Canaux routes : ", "Routed channels: ") + (from.isEmpty() ? L ("aucun", "none") : from.joinIntoString (", ")),
                          fa.getX() + 8, ty, fa.getWidth() - 16, 32, juce::Justification::topLeft, 2);
        if (fa.getBottom() - (ty + 34) >= 30)
            g.drawFittedText (L ("Glissez un effet du navigateur ici. Clic = editeur, clic sur la LED = bypass, clic droit = menu.", "Drag an effect here from the browser. Click = editor, click the LED = bypass, right-click = menu."),
                              fa.getX() + 8, ty + 34, fa.getWidth() - 16, fa.getBottom() - ty - 38, juce::Justification::topLeft, 3);
    }

    void MixerView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        const int i = stripAt (e.x);
        if (i >= 0 && faderRect (stripRect (i)).expanded (6).contains (e.getPosition()))
        {
            project.inserts[(size_t) i]->volume = juce::jlimit (0.0f, 1.0f, project.inserts[(size_t) i]->volume + w.deltaY * 0.1f);
            repaint();
            return;
        }
        const int total = (int) (project.inserts.size() - 1) * stripW;
        scrollX = juce::jlimit (0, std::max (0, total - (stripsArea().getWidth() - stripW - 16)), scrollX - (int) ((w.deltaX != 0 ? w.deltaX : w.deltaY) * 400));
        repaint();
    }

    void MixerView::mouseDown (const juce::MouseEvent& e)
    {
        drag = Drag::None;
        if (fxArea().contains (e.getPosition()))
        {
            const int k = fxSlotAt (e.getPosition());
            if (k < 0) return;
            auto& ins = *project.inserts[(size_t) selectedInsert];
            auto* f = ins.fx[(size_t) k].get();
            if (f && e.x < fxArea().getX() + 26 && ! e.mods.isPopupMenu()) { f->bypass = ! f->bypass; studio.changed (true); repaint(); return; }
            if (f && ! e.mods.isPopupMenu()) { studio.openEditor (f->processor.get(), f->name); return; }
            fxSlotMenu (k);
            return;
        }
        const int i = stripAt (e.x);
        if (i < 0) return;
        selectedInsert = i;
        auto s = stripRect (i);
        auto& ins = *project.inserts[(size_t) i];
        if (e.mods.isPopupMenu()) { insertMenu (i); repaint(); return; }
        if (muteRect (s).expanded (2).contains (e.getPosition()))
        {
            if (e.mods.isCommandDown()) { for (size_t k = 1; k < project.inserts.size(); ++k) project.inserts[k]->solo = (int) k == i ? ! ins.solo : false; }
            else ins.mute = ! ins.mute;
            studio.changed (true);
        }
        else if (soloRect (s).expanded (2).contains (e.getPosition())) { ins.solo = ! ins.solo; studio.changed (true); }
        else if (panRect (s).contains (e.getPosition())) { drag = Drag::Pan; dragInsert = i; knob.begin (ins.pan, e.y); }
        else if (faderRect (s).expanded (4).contains (e.getPosition()))
        {
            drag = Drag::Fader; dragInsert = i;
            if (e.mods.isAltDown()) { ins.volume = 0.8f; drag = Drag::None; }
            else knob.begin (ins.volume, e.y);
        }
        // Sélectionner un insert route le canal sélectionné quand on Maj+clique (raccourci FL : Ctrl+L)
        if (e.mods.isShiftDown() && i > 0)
            if (auto* c = project.selected()) { c->insert = i; studio.status (c->name + " -> " + (ins.name.isNotEmpty() ? ins.name : "Insert " + juce::String (i))); studio.changed (true); }
        repaint();
    }

    void MixerView::mouseDrag (const juce::MouseEvent& e)
    {
        if (! juce::isPositiveAndBelow (dragInsert, (int) project.inserts.size())) return;
        auto& ins = *project.inserts[(size_t) dragInsert];
        if (drag == Drag::Pan) ins.pan = knob.update (e.y, -1.0f, 1.0f, e.mods.isShiftDown());
        else if (drag == Drag::Fader)
        {
            const auto fr = faderRect (stripRect (dragInsert));
            const float startV = knob.startValue;
            ins.volume = juce::jlimit (0.0f, 1.0f, startV + (knob.startY - e.y) / (float) fr.getHeight() * (e.mods.isShiftDown() ? 0.25f : 1.0f));
        }
        repaint();
    }

    void MixerView::mouseUp (const juce::MouseEvent&)
    {
        if (drag != Drag::None) studio.changed (true);
        drag = Drag::None; dragInsert = -1;
    }

    void MixerView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        const int i = stripAt (e.x);
        if (i < 0 || fxArea().contains (e.getPosition())) return;
        auto s = stripRect (i);
        auto& ins = *project.inserts[(size_t) i];
        if (panRect (s).contains (e.getPosition())) ins.pan = 0;
        else if (faderRect (s).expanded (4).contains (e.getPosition())) ins.volume = 0.8f;
        repaint();
    }

    void MixerView::fxSlotMenu (int slot)
    {
        auto& ins = *project.inserts[(size_t) selectedInsert];
        const bool has = ins.fx[(size_t) slot] != nullptr;
        auto items = studio.effectItems();
        juce::PopupMenu m, builtin, plugins;
        for (int k = 0; k < (int) items.size(); ++k)
            (items[(size_t) k].kind == LoadableItem::BuiltinEffect ? builtin : plugins).addItem (100 + k, items[(size_t) k].name);
        m.addSubMenu (L ("Effets PushDJ", "PushDJ effects"), builtin);
        m.addSubMenu ("Plugins (VST3 / AU)", plugins, plugins.getNumItems() > 0);
        if (has)
        {
            m.addSeparator();
            m.addItem (1, L ("Ouvrir l'editeur", "Open editor"));
            m.addItem (2, "Bypass", true, ins.fx[(size_t) slot]->bypass);
            m.addItem (3, L ("Monter", "Move up"), slot > 0);
            m.addItem (4, L ("Descendre", "Move down"), slot < FX_SLOTS - 1);
            m.addItem (5, L ("Retirer", "Remove"));
        }
        const int insIdx = selectedInsert;
        m.showMenuAsync ({}, [this, items, slot, insIdx] (int r)
        {
            if (r >= 100) { studio.setInsertFx (insIdx, slot, items[(size_t) r - 100]); return; }
            auto& in = *project.inserts[(size_t) insIdx];
            auto* f = in.fx[(size_t) slot].get();
            if (f == nullptr) return;
            if (r == 1) studio.openEditor (f->processor.get(), f->name);
            if (r == 2) f->bypass = ! f->bypass;
            if (r == 3 || r == 4)
            {
                const int other = slot + (r == 3 ? -1 : 1);
                const juce::ScopedLock sl (project.lock);
                std::swap (in.fx[(size_t) slot], in.fx[(size_t) other]);
            }
            if (r == 5) studio.removeInsertFx (insIdx, slot);
            studio.changed (true);
        });
    }

    void MixerView::insertMenu (int i)
    {
        juce::PopupMenu m;
        m.addItem (1, L ("Renommer...", "Rename..."), i > 0);
        m.addItem (2, L ("Router le canal selectionne ici", "Route selected channel here"));
        m.addItem (3, L ("Reinitialiser (volume / pan)", "Reset (volume / pan)"));
        juce::PopupMenu cols;
        for (int k = 0; k < 12; ++k) cols.addColouredItem (10 + k, L ("Couleur ", "Colour ") + juce::String (k + 1), channelPalette (k));
        m.addSubMenu (L ("Couleur", "Colour"), cols);
        m.showMenuAsync ({}, [this, i] (int r)
        {
            auto& ins = *project.inserts[(size_t) i];
            if (r == 1)
            {
                auto* aw = new juce::AlertWindow ("Insert", L ("Nom de l'insert", "Insert name"), juce::MessageBoxIconType::NoIcon);
                aw->addTextEditor ("n", ins.name);
                aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                aw->addButton (L ("Annuler", "Cancel"), 0);
                aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, i] (int res)
                {
                    if (res == 1) { project.inserts[(size_t) i]->name = aw->getTextEditorContents ("n"); studio.changed (true); }
                }), true);
            }
            if (r == 2) if (auto* c = project.selected()) c->insert = i;
            if (r == 3) { ins.volume = 0.8f; ins.pan = 0; }
            if (r >= 10) ins.colour = channelPalette (r - 10);
            studio.changed (true);
        });
    }

    void MixerView::itemDropped (const SourceDetails& d)
    {
        auto p = decodeDrag (studio, d.description, d.sourceComponent.get());
        if (! p.isItem || (p.item.kind != LoadableItem::BuiltinEffect && p.item.kind != LoadableItem::PluginEffect)) return;
        int target = selectedInsert, slot = -1;
        if (fxArea().contains (d.localPosition)) slot = fxSlotAt (d.localPosition);
        else if (const int i = stripAt (d.localPosition.x); i >= 0) target = selectedInsert = i;
        if (slot < 0) slot = studio.firstFreeFxSlot (target);
        if (slot < 0) { studio.status (L ("Plus de slot libre sur cet insert", "No free slot left on this insert")); return; }
        studio.setInsertFx (target, slot, p.item);
    }
}

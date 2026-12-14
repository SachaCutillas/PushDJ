#include "ChannelRackView.h"

namespace pushdj
{
    ChannelRackView::ChannelRackView (Studio& s) : StudioView (s)
    {
        addAndMakeVisible (addButton);
        addButton.setTooltip (L ("Ajouter un canal (instrument, sampler, plugin)", "Add a channel (instrument, sampler, plugin)"));
        addButton.onClick = [this] { showAddMenu(); };

        addAndMakeVisible (lengthBox);
        for (int b : { 1, 2, 3, 4, 8, 16 }) lengthBox.addItem (juce::String (b) + (b == 1 ? L (" mesure", " bar") : L (" mesures", " bars")), b);
        lengthBox.setTooltip (L ("Longueur du pattern", "Pattern length"));
        lengthBox.onChange = [this]
        {
            if (auto* p = project.currentPattern())
                if (lengthBox.getSelectedId() * TICKS_PER_BAR != p->lengthTicks)
                    studio.setPatternLength (p->id, lengthBox.getSelectedId() * TICKS_PER_BAR);
        };
        setWantsKeyboardFocus (false);
    }

    void ChannelRackView::resized()
    {
        addButton.setBounds (4, 4, 26, 22);
        lengthBox.setBounds (getWidth() - 118, 4, 112, 22);
    }

    int ChannelRackView::numSteps() const
    {
        auto* p = project.currentPattern();
        return p != nullptr ? std::max (16, (p->lengthTicks + TICKS_PER_STEP - 1) / TICKS_PER_STEP) : 16;
    }

    float ChannelRackView::stepWidth() const
    {
        const int x0 = nameX + nameW + 14;
        return std::max (10.0f, (getWidth() - x0 - 8) / (float) numSteps());
    }

    juce::Rectangle<int> ChannelRackView::stepsArea (int row) const
    {
        auto r = rowBounds (row);
        const int x0 = nameX + nameW + 14;
        return { x0, r.getY() + 3, (int) (stepWidth() * numSteps()), rowH - 6 };
    }

    bool ChannelRackView::isMelodic (const Channel& c, const Pattern* p) const
    {
        if (p == nullptr) return false;
        auto it = p->notes.find (c.id);
        if (it == p->notes.end()) return false;
        for (auto& n : it->second)
            if (n.key != 60 || n.start % TICKS_PER_STEP != 0 || n.length != TICKS_PER_STEP) return true;
        return false;
    }

    void ChannelRackView::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bg);
        auto* p = project.currentPattern();
        if (p != nullptr && lengthBox.getSelectedId() != p->lengthTicks / TICKS_PER_BAR)
            lengthBox.setSelectedId (p->lengthTicks / TICKS_PER_BAR, juce::dontSendNotification);

        // En-tête : pattern + swing
        g.setColour (Theme::bgDark);
        g.fillRect (0, 0, getWidth(), headerH);
        g.setColour (Theme::text);
        g.setFont (Theme::font (14.0f, true));
        g.drawText (p != nullptr ? p->name : juce::String(), 38, 0, 260, headerH, juce::Justification::centredLeft);
        g.setFont (Theme::font (12.0f));
        g.setColour (Theme::textDim);
        g.drawText ("SWING", getWidth() - 220, 0, 50, headerH, juce::Justification::centredRight);
        drawMiniKnob (g, juce::Rectangle<float> ((float) getWidth() - 162, 5, 20, 20), project.swing.load(), false);

        const int ns = numSteps();
        const float sw = stepWidth();
        const int playStep = studio.engine.isPlaying() && studio.engine.playMode.load() == PlayMode::Pattern && p != nullptr
                                 ? (int) (std::fmod (studio.engine.getTransportTick(), (double) p->lengthTicks) / TICKS_PER_STEP) : -1;

        g.saveState();
        g.reduceClipRegion (0, headerH, getWidth(), getHeight() - headerH);
        for (int row = 0; row < (int) project.channels.size(); ++row)
        {
            auto& c = *project.channels[(size_t) row];
            auto r = rowBounds (row);
            if (r.getBottom() < headerH || r.getY() > getHeight()) continue;
            const bool sel = row == project.selectedChannel;

            g.setColour (sel ? Theme::panelLight : Theme::panel);
            g.fillRect (r.reduced (0, 1));

            // LED mute (vert = actif)
            drawLed (g, juce::Rectangle<float> (8, (float) r.getCentreY() - 6, 12, 12), ! c.mute, c.solo ? Theme::blue : Theme::green);
            // Pan / volume
            drawMiniKnob (g, juce::Rectangle<float> (26, (float) r.getY() + 3, 22, 22), (c.pan + 1) * 0.5f, true);
            drawMiniKnob (g, juce::Rectangle<float> (50, (float) r.getY() + 3, 22, 22), c.volume, false);
            // Insert du mixer
            auto ib = juce::Rectangle<int> (76, r.getY() + 5, 26, r.getHeight() - 10);
            g.setColour (Theme::bgDarker); g.fillRect (ib);
            g.setColour (Theme::accent); g.setFont (Theme::font (11.0f, true));
            g.drawText (c.insert == 0 ? "--" : juce::String (c.insert), ib, juce::Justification::centred);

            // Bouton nom
            auto nb = juce::Rectangle<int> (nameX, r.getY() + 3, nameW, r.getHeight() - 6);
            const bool flash = c.peak.load() > 0.02f;
            g.setColour (c.colour.withMultipliedBrightness (flash ? 1.0f : 0.55f).withMultipliedSaturation (0.7f));
            g.fillRoundedRectangle (nb.toFloat(), 3);
            g.setColour (sel ? juce::Colours::white : Theme::outline);
            g.drawRoundedRectangle (nb.toFloat(), 3, sel ? 1.5f : 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.setFont (Theme::font (12.5f, true));
            juce::String label = c.name;
            if (c.kind == ChannelKind::Plugin && c.processor == nullptr) label << " (...)";
            g.drawFittedText (label, nb.reduced (6, 0), juce::Justification::centredLeft, 1);
            // sélection
            g.setColour (sel ? Theme::green : Theme::bgDarker);
            g.fillRect (nameX + nameW + 4, r.getY() + 6, 5, r.getHeight() - 12);

            auto sa = stepsArea (row);
            if (isMelodic (c, p))
            {
                // Mini piano roll (comme FL quand le canal contient des mélodies)
                g.setColour (Theme::bgDarker);
                g.fillRect (sa);
                auto& notes = p->notes.at (c.id);
                int lo = 127, hi = 0;
                for (auto& n : notes) { lo = std::min (lo, n.key); hi = std::max (hi, n.key); }
                const float rh = sa.getHeight() / (float) std::max (1, hi - lo + 1);
                for (auto& n : notes)
                {
                    const float x = sa.getX() + sw * n.start / (float) TICKS_PER_STEP;
                    const float w = std::max (2.0f, sw * n.length / (float) TICKS_PER_STEP);
                    g.setColour (c.colour.brighter (0.3f));
                    g.fillRect (x, sa.getBottom() - (n.key - lo + 1) * rh, w - 1, std::max (1.5f, rh - 0.5f));
                }
                if (playStep >= 0)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.6f));
                    g.drawVerticalLine ((int) (sa.getX() + sw * playStep), (float) sa.getY(), (float) sa.getBottom());
                }
                continue;
            }

            std::vector<bool> on ((size_t) ns, false);
            if (p != nullptr)
                if (auto it = p->notes.find (c.id); it != p->notes.end())
                    for (auto& n : it->second)
                        if (n.start / TICKS_PER_STEP < ns) on[(size_t) (n.start / TICKS_PER_STEP)] = true;
            for (int s = 0; s < ns; ++s)
            {
                auto b = juce::Rectangle<float> (sa.getX() + s * sw + 1, (float) sa.getY(), sw - 2, (float) sa.getHeight());
                const bool beyond = p != nullptr && s * TICKS_PER_STEP >= p->lengthTicks;
                juce::Colour col = on[(size_t) s] ? juce::Colour (0xffe9ecef)
                                                  : ((s / 4) % 2 == 0 ? Theme::stepOff : Theme::stepOffAlt);
                if (beyond) col = col.darker (0.6f);
                if (s == playStep) col = on[(size_t) s] ? Theme::green : col.brighter (0.35f);
                g.setColour (col);
                g.fillRoundedRectangle (b, 2.5f);
                if (on[(size_t) s]) { g.setColour (c.colour.withAlpha (0.35f)); g.fillRect (b.removeFromBottom (3)); }
            }
        }
        g.restoreState();

        if (project.channels.empty())
        {
            g.setColour (Theme::textDim);
            g.setFont (Theme::font (15.0f));
            g.drawText (L ("Glissez des samples ou un plugin ici, ou cliquez sur +", "Drop samples or a plugin here, or click +"), getLocalBounds(), juce::Justification::centred);
        }
    }

    void ChannelRackView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
    {
        const int total = (int) project.channels.size() * rowH;
        scrollY = juce::jlimit (0, std::max (0, total - (getHeight() - headerH)), scrollY - (int) (w.deltaY * 120));
        repaint();
    }

    void ChannelRackView::setStep (int row, int step, bool onState)
    {
        auto* p = project.currentPattern();
        if (p == nullptr || ! juce::isPositiveAndBelow (row, (int) project.channels.size())) return;
        const int chId = project.channels[(size_t) row]->id;
        const int start = step * TICKS_PER_STEP;
        const juce::ScopedLock sl (project.lock);
        auto& v = p->notesFor (chId);
        const bool exists = std::any_of (v.begin(), v.end(), [&] (const Note& n) { return n.start == start; });
        if (onState && ! exists)
        {
            v.push_back ({ 60, start, TICKS_PER_STEP, 0.78f });
            if (start >= p->lengthTicks) p->lengthTicks = (start / TICKS_PER_BAR + 1) * TICKS_PER_BAR;
        }
        else if (! onState && exists)
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.start == start; }), v.end());
    }

    void ChannelRackView::mouseDown (const juce::MouseEvent& e)
    {
        drag = Drag::None;
        if (e.y < headerH)
        {
            if (e.x > getWidth() - 166 && e.x < getWidth() - 138) { drag = Drag::Swing; knob.begin (project.swing.load(), e.y); }
            return;
        }
        const int row = rowAt (e.y);
        if (! juce::isPositiveAndBelow (row, (int) project.channels.size()))
        {
            if (e.mods.isPopupMenu()) showAddMenu();
            return;
        }
        auto& c = *project.channels[(size_t) row];
        dragRow = row;

        if (e.x < 22)
        {
            if (e.mods.isCommandDown() || e.mods.isCtrlDown()) c.solo = ! c.solo;
            else c.mute = ! c.mute;
            studio.changed();
            return;
        }
        if (e.x < 49) { drag = Drag::Pan; knob.begin (c.pan, e.y); if (e.mods.isAltDown()) c.pan = 0; return; }
        if (e.x < 74) { drag = Drag::Volume; knob.begin (c.volume, e.y); if (e.mods.isAltDown()) c.volume = 0.78f; return; }
        if (e.x < nameX) { drag = Drag::Insert; knob.begin ((float) c.insert, e.y); return; }
        if (e.x < nameX + nameW + 12)
        {
            studio.selectChannel (row);
            if (e.mods.isPopupMenu()) showChannelMenu (row);
            return;
        }
        auto* p = project.currentPattern();
        if (isMelodic (c, p)) { studio.selectChannel (row); if (onOpenPianoRoll) onOpenPianoRoll(); return; }
        auto sa = stepsArea (row);
        const int step = (int) ((e.x - sa.getX()) / stepWidth());
        if (step < 0 || step >= numSteps()) return;
        studio.history.snapshot();
        bool exists = false;
        if (p != nullptr)
            if (auto it = p->notes.find (c.id); it != p->notes.end())
                for (auto& n : it->second) exists |= n.start == step * TICKS_PER_STEP;
        paintValue = e.mods.isPopupMenu() ? false : ! exists;
        setStep (row, step, paintValue);
        lastPaintStep = step;
        drag = Drag::Steps;
        studio.changed (true);
    }

    void ChannelRackView::mouseDrag (const juce::MouseEvent& e)
    {
        if (drag == Drag::Swing) { project.swing = knob.update (e.y, 0, 1, e.mods.isShiftDown()); repaint(); return; }
        if (! juce::isPositiveAndBelow (dragRow, (int) project.channels.size())) return;
        auto& c = *project.channels[(size_t) dragRow];
        switch (drag)
        {
            case Drag::Volume: c.volume = knob.update (e.y, 0, 1, e.mods.isShiftDown()); studio.status (c.name + " volume " + juce::String (gainToDb (faderToGain (c.volume)), 1) + " dB"); break;
            case Drag::Pan: c.pan = knob.update (e.y, -1, 1, e.mods.isShiftDown()); studio.status (c.name + " pan " + juce::String (juce::roundToInt (c.pan * 100))); break;
            case Drag::Insert: c.insert = juce::roundToInt (knob.update (e.y, 0, (float) MAX_INSERTS, true)); studio.status (c.name + " -> insert " + juce::String (c.insert)); break;
            case Drag::Steps:
            {
                const int row = rowAt (e.y);
                if (row != dragRow) break;
                const int step = (int) ((e.x - stepsArea (row).getX()) / stepWidth());
                if (step >= 0 && step < numSteps() && step != lastPaintStep) { setStep (row, step, paintValue); lastPaintStep = step; }
                break;
            }
            default: break;
        }
        repaint();
    }

    void ChannelRackView::mouseUp (const juce::MouseEvent&)
    {
        if (drag == Drag::Steps || drag == Drag::Insert) studio.changed (true);
        drag = Drag::None;
    }

    void ChannelRackView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        const int row = rowAt (e.y);
        if (! juce::isPositiveAndBelow (row, (int) project.channels.size())) return;
        if (e.x >= nameX && e.x < nameX + nameW)
        {
            auto& c = *project.channels[(size_t) row];
            studio.openEditor (c.processor.get(), c.name);
        }
    }

    void ChannelRackView::showAddMenu()
    {
        juce::PopupMenu m, plugins;
        m.addItem (1, "PushDJ Synth");
        m.addItem (2, L ("Sampler (charger un fichier...)", "Sampler (load a file...)"));
        juce::PopupMenu drums;
        int k = 100;
        for (auto& id : builtinDrumIds()) drums.addItem (k++, id.fromFirstOccurrenceOf (":", false, false));
        m.addSubMenu (L ("Kit de batterie integre", "Built-in drum kit"), drums);
        auto items = studio.instrumentItems();
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].kind == LoadableItem::PluginInstrument) plugins.addItem (1000 + (int) i, items[i].name);
        m.addSubMenu ("Plugins (VST3 / AU)", plugins, plugins.getNumItems() > 0);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addButton), [this, items] (int r)
        {
            if (r == 1) studio.addSynthChannel();
            else if (r == 2)
            {
                auto fc = std::make_shared<juce::FileChooser> (L ("Charger un sample", "Load a sample"), studio.lastSampleDir, "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg;*.m4a");
                fc->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems, [this, fc] (const juce::FileChooser& c)
                {
                    for (auto& f : c.getResults()) if (auto s = studio.loadSample (f)) studio.addSamplerChannel (s);
                    studio.changed (true);
                });
            }
            else if (r >= 100 && r < 1000) { studio.addSamplerChannel (studio.resolveSample (builtinDrumIds()[r - 100])); studio.changed (true); }
            else if (r >= 1000) studio.addPluginChannel (items[(size_t) (r - 1000)].desc);
            studio.changed (true);
        });
    }

    void ChannelRackView::showChannelMenu (int row)
    {
        auto& c = *project.channels[(size_t) row];
        juce::PopupMenu m, replace, colours;
        m.addSectionHeader (c.name);
        m.addItem (1, L ("Ouvrir l'editeur", "Open editor"), c.processor != nullptr);
        m.addItem (2, "Piano roll");
        m.addItem (3, L ("Renommer...", "Rename..."));
        m.addItem (4, L ("Charger un sample...", "Load a sample..."));
        auto items = studio.instrumentItems();
        for (size_t i = 0; i < items.size(); ++i) replace.addItem (1000 + (int) i, items[i].name);
        m.addSubMenu (L ("Remplacer par", "Replace with"), replace);
        for (int i = 0; i < 12; ++i) colours.addColouredItem (200 + i, L ("Couleur ", "Colour ") + juce::String (i + 1), channelPalette (i));
        m.addSubMenu (L ("Couleur", "Colour"), colours);
        m.addSeparator();
        m.addItem (5, L ("Cloner le canal", "Clone channel"));
        m.addItem (6, L ("Monter", "Move up"));
        m.addItem (7, L ("Descendre", "Move down"));
        m.addItem (8, L ("Effacer les notes du pattern", "Clear notes in pattern"));
        m.addItem (9, L ("Router vers un nouvel insert libre", "Route to a new free insert"));
        m.addSeparator();
        m.addItem (10, L ("Supprimer le canal", "Delete channel"));
        m.showMenuAsync ({}, [this, row, items] (int r)
        {
            if (! juce::isPositiveAndBelow (row, (int) project.channels.size())) return;
            auto& ch = *project.channels[(size_t) row];
            switch (r)
            {
                case 1: studio.openEditor (ch.processor.get(), ch.name); break;
                case 2: studio.selectChannel (row); if (onOpenPianoRoll) onOpenPianoRoll(); break;
                case 3:
                {
                    auto* aw = new juce::AlertWindow (L ("Renommer", "Rename"), L ("Nom du canal :", "Channel name:"), juce::MessageBoxIconType::NoIcon);
                    aw->addTextEditor ("name", ch.name);
                    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                    aw->addButton (L ("Annuler", "Cancel"), 0);
                    const int id = ch.id;
                    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, id] (int res)
                    {
                        if (res == 1) if (auto* cc = project.channelById (id)) { cc->name = aw->getTextEditorContents ("name"); studio.changed (true); }
                    }), true);
                    break;
                }
                case 4:
                {
                    auto fc = std::make_shared<juce::FileChooser> (L ("Charger un sample", "Load a sample"), studio.lastSampleDir, "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg;*.m4a");
                    fc->launchAsync (juce::FileBrowserComponent::openMode, [this, fc, row] (const juce::FileChooser& c)
                    {
                        if (c.getResult().existsAsFile()) studio.setChannelSample (row, studio.loadSample (c.getResult()));
                    });
                    break;
                }
                case 5: studio.cloneChannel (row); break;
                case 6: studio.moveChannel (row, -1); break;
                case 7: studio.moveChannel (row, 1); break;
                case 8:
                    studio.history.snapshot();
                    if (auto* p = project.currentPattern()) { const juce::ScopedLock sl (project.lock); p->notes.erase (ch.id); }
                    studio.changed (true);
                    break;
                case 9: ch.insert = project.firstFreeInsert(); if (ch.insert > 0) project.inserts[(size_t) ch.insert]->name = ch.name; studio.changed (true); break;
                case 10: studio.deleteChannel (row); break;
                default:
                    if (r >= 200 && r < 212) { ch.colour = channelPalette (r - 200); studio.changed (true); }
                    if (r >= 1000) studio.replaceInstrument (row, items[(size_t) (r - 1000)]);
                    break;
            }
        });
    }

    void ChannelRackView::dropOnRow (int row, const juce::File& f)
    {
        if (f.hasFileExtension ("mid;midi")) { studio.importMidi (f, std::max (0, row)); return; }
        if (! Library::isAudioFile (f)) return;
        auto s = studio.loadSample (f);
        if (s == nullptr) return;
        if (juce::isPositiveAndBelow (row, (int) project.channels.size())) studio.setChannelSample (row, s);
        else studio.addSamplerChannel (s);
    }

    void ChannelRackView::filesDropped (const juce::StringArray& files, int, int y)
    {
        const int row = rowAt (y);
        if (files.size() == 1) dropOnRow (row, juce::File (files[0]));
        else for (auto& f : files) dropOnRow (-1, juce::File (f));
        studio.changed (true);
    }

    void ChannelRackView::itemDropped (const SourceDetails& d)
    {
        auto p = decodeDrag (studio, d.description, d.sourceComponent.get());
        const int row = rowAt (d.localPosition.y);
        if (p.isFile) { dropOnRow (row, p.file); studio.changed (true); return; }
        if (! p.isItem) return;
        if (p.item.kind == LoadableItem::Sample && p.item.id.startsWith ("builtin:"))
        {
            auto s = studio.resolveSample (p.item.id);
            if (juce::isPositiveAndBelow (row, (int) project.channels.size())) studio.setChannelSample (row, s);
            else studio.addSamplerChannel (s);
        }
        else if (p.item.kind == LoadableItem::PluginInstrument)
        {
            if (juce::isPositiveAndBelow (row, (int) project.channels.size())) studio.replaceInstrument (row, p.item);
            else studio.addPluginChannel (p.item.desc);
        }
        else if (p.item.kind == LoadableItem::BuiltinInstrument)
        {
            if (juce::isPositiveAndBelow (row, (int) project.channels.size())) studio.replaceInstrument (row, p.item);
            else if (p.item.id == "pushdj.synth") studio.addSynthChannel();
            else studio.addSamplerChannel (nullptr, "Sampler");
        }
        studio.changed (true);
    }
}

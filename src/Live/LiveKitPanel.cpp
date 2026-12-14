#include "LiveKitPanel.h"
#include "LiveSet.h"
#include "../UI/Theme.h"

namespace pushdj
{
    namespace
    {
        const char* scaleNames[] = { "Major", "Minor", "Dorian", "Mixolydian", "Lydian", "Phrygian", "Locrian", "Harmonic Minor",
                                     "Melodic Minor", "Minor Penta", "Major Penta", "Blues", "Whole Tone", "Phrygian Dom" };
        constexpr int labelW = 50, headerH = 16;
    }

    LiveKitPanel::LiveKitPanel (Studio& s) : studio (s)
    {
        for (auto* b : { &prepareB, &loadB, &synthB }) addChildComponent (b);   // visibles avec un morceau
        loadB.setColour (juce::TextButton::buttonColourId, live::stemColour (0).darker (0.6f));
        prepareB.onClick = [this]
        {
            if (! file.existsAsFile()) return;
            if (LiveKit::exists (file))
            {
                juce::PopupMenu m;
                const auto old = LiveKit::load (file);
                const bool hq = LiveKitBuilder::hasSeparator();
                m.addItem (1, L ("Refaire l'analyse (sections, tonalite, accords, chops de la voix)", "Redo the analysis (sections, key, chords, vocal chops)"));
                m.addItem (2, L ("Tout refaire (stems + analyse)", "Redo everything (stems + analysis)") + (hq ? L ("  -  separation RoFormer haute qualite, ~1 min 30", "  -  high-quality RoFormer separation, ~1 min 30") : juce::String()));
                if (old != nullptr && old->engine != "roformer" && hq) m.addSectionHeader (L ("Ce kit a ete separe avec l'ancien moteur (demucs) : Tout refaire = bien plus propre", "This kit was separated with the old engine (demucs): Redo everything = much cleaner"));
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&prepareB), [this] (int r)
                {
                    if (r == 1) studio.liveSet->builder.reanalyse (file);
                    if (r == 2) { LiveKit::dirFor (file).deleteRecursively(); local.reset(); studio.liveSet->prepare (file); }
                    repaint();
                });
                return;
            }
            studio.liveSet->prepare (file);
            repaint();
        };
        loadB.onClick = [this] { if (file.existsAsFile()) studio.liveSet->load (file); repaint(); };
        synthB.onClick = [this] { synthMenu(); };
        startTimerHz (5);
    }

    void LiveKitPanel::setTrack (const juce::File& f)
    {
        if (f == file) return;
        file = f;
        for (auto* b : { &prepareB, &loadB, &synthB }) b->setVisible (f != juce::File());
        local.reset();
        localStamp = {};
        reloadLocal();
        repaint();
    }

    bool LiveKitPanel::isLoadedKit() const
    {
        const auto* k = studio.liveSet->kit();
        return k != nullptr && file != juce::File() && k->source == file;
    }

    LiveKit* LiveKitPanel::kit()
    {
        if (isLoadedKit()) return studio.liveSet->editableKit();
        return local.get();
    }

    void LiveKitPanel::reloadLocal()
    {
        if (file == juce::File() || isLoadedKit()) return;
        const auto x = LiveKit::dirFor (file).getChildFile ("kit.xml");
        const auto stamp = x.getLastModificationTime();
        if (! LiveKit::exists (file)) { local.reset(); localStamp = {}; return; }
        if (local != nullptr && stamp == localStamp) return;
        local = LiveKit::load (file);
        localStamp = stamp;
    }

    void LiveKitPanel::edited()
    {
        if (isLoadedKit()) studio.liveSet->kitEdited();
        else if (local != nullptr) { local->save(); localStamp = LiveKit::dirFor (file).getChildFile ("kit.xml").getLastModificationTime(); }
        repaint();
    }

    void LiveKitPanel::timerCallback()
    {
        if (! isShowing()) return;
        reloadLocal();
        auto& b = studio.liveSet->builder;
        juce::String st;
        if (b.current() == file && file != juce::File()) st = b.stage() + juce::String (juce::roundToInt (b.progress() * 100));
        else if (b.isQueued (file)) st = "file";
        st << (isLoadedKit() ? "L" : "") << (studio.liveSet->isLoading() ? "C" : "") << (local != nullptr ? "K" : "");
        for (int s = 0; s < live::numStems; ++s) st << studio.liveSet->playingSection (s) << studio.liveSet->queuedSection (s);
        if (st != lastState) { lastState = st; repaint(); }
        prepareB.setButtonText (LiveKit::exists (file) ? L ("Refaire...", "Redo...") : L ("Preparer LIVE", "Prepare LIVE"));
        synthB.setEnabled (kit() != nullptr);
    }

    void LiveKitPanel::resized()
    {
        auto r = getLocalBounds();
        r.removeFromTop (16);                               // titre
        auto b = r.removeFromTop (24);
        prepareB.setBounds (b.removeFromLeft (b.getWidth() / 3).reduced (2, 0));
        loadB.setBounds (b.removeFromLeft (b.getWidth() / 2).reduced (2, 0));
        synthB.setBounds (b.reduced (2, 0));
        r.removeFromTop (4);
        stateR = r.removeFromTop (30);
        r.removeFromTop (2);
        gridR = r.withHeight (juce::jmin (r.getHeight(), headerH + live::numStems * 22));
    }

    juce::Rectangle<int> LiveKitPanel::cell (int stem, int section) const
    {
        const int cw = (gridR.getWidth() - labelW) / live::numSections;
        const int ch = juce::jmax (10, (gridR.getHeight() - headerH) / live::numStems);
        const int x = gridR.getX() + labelW + section * cw;
        if (stem < 0) return { x, gridR.getY(), cw, headerH };
        return { x, gridR.getY() + headerH + stem * ch, cw, ch };
    }

    void LiveKitPanel::paint (juce::Graphics& g)
    {
        if (file == juce::File()) return;
        auto r = getLocalBounds();
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
        g.drawText (L ("LIVE (Push : Session en mode DJ)", "LIVE (Push: Session in DJ mode)"), r.removeFromTop (16), juce::Justification::centredLeft);

        // état
        auto& b = studio.liveSet->builder;
        auto* k = kit();
        juce::String l1, l2;
        juce::Colour c1 = Theme::text;
        if (file == juce::File()) l1 = "-";
        else if (b.current() == file)
        {
            l1 = L ("Preparation : ", "Preparing: ") + b.stage() + "  " + juce::String (juce::roundToInt (b.progress() * 100)) + " %";
            c1 = Theme::accent;
        }
        else if (b.isQueued (file)) { l1 = L ("En file d'attente (", "Queued (") + juce::String (b.queueSize()) + ")"; c1 = Theme::accent; }
        else if (k != nullptr)
        {
            int nSec = 0;
            for (int s = 0; s < live::numSections; ++s)
                for (int st = 0; st < live::numStems; ++st) if (! k->clips[(size_t) st][(size_t) s].isEmpty()) { ++nSec; break; }
            l1 = (isLoadedKit() ? L ("CHARGE  ", "LOADED  ") : L ("Kit pret  ", "Kit ready  ")) + juce::String (nSec) + " sections, "
                 + (k->key >= 0 ? Keys::name (k->key) + " (" + Keys::camelot (k->key) + ")" : L ("tonalite ?", "key ?")) + " "
                 + scaleNames[juce::jlimit (0, 13, k->scale)];
            c1 = isLoadedKit() ? Theme::green : Theme::text;
            l2 = juce::String (k->bpm, 1) + " BPM, " + juce::String (k->numBars) + L (" mesures, voix : ", " bars, vocals: ") + juce::String (k->voxCount (0)) + " phrases + "
                 + juce::String (k->voxCount (1)) + L (" mots, stems ", " words, stems ") + (k->engine == "roformer" ? juce::String ("RoFormer") : L ("demucs (Refaire... = haute qualite)", "demucs (Redo... = high quality)"));
            if (isLoadedKit()) l2 << L (", synthe : ", ", synth: ") << studio.liveSet->synthName();
            else if (studio.liveSet->isLoading()) l2 << L (" - chargement...", " - loading...");
        }
        else if (! LiveKitBuilder::hasDemucs()) { l1 = L ("demucs absent : ", "demucs missing: ") + LiveKitBuilder::installHint(); c1 = Theme::red; }
        else { l1 = L ("Pas encore de kit : Preparer LIVE (stems + analyse, ~20 s)", "No kit yet: Prepare LIVE (stems + analysis, ~20 s)"); c1 = Theme::textDim; }
        g.setFont (Theme::font (12.0f));
        g.setColour (c1); g.drawText (l1, stateR.withHeight (15), juce::Justification::centredLeft, true);
        g.setColour (Theme::textDim); g.drawText (l2, stateR.withTrimmedTop (15), juce::Justification::centredLeft, true);

        if (k == nullptr) return;
        if (gridR.getHeight() < headerH + 4 * 10)
        {
            g.setColour (Theme::textDim); g.setFont (Theme::font (10.5f));
            g.drawText (L ("Grille : fermez le lecteur de pre-ecoute pour la voir.", "Grid: close the preview player to see it."), getLocalBounds().withTop (stateR.getBottom() + 2).withHeight (14),
                        juce::Justification::centredLeft, true);
            return;
        }

        // grille : noms des sections, puis un stem par ligne
        g.setFont (Theme::font (10.5f, true));
        for (int s = 0; s < live::numSections; ++s)
        {
            g.setColour (Theme::textDim);
            g.drawFittedText (k->sectionNames[(size_t) s].isEmpty() ? juce::String (s + 1) : live::sectionDisplayName (k->sectionNames[(size_t) s]),
                              cell (-1, s).reduced (1, 0), juce::Justification::centred, 1, 0.55f);
        }
        const bool loaded = isLoadedKit();
        for (int st = 0; st < live::numStems; ++st)
        {
            const auto col = live::stemColour (st);
            auto lr = juce::Rectangle<int> (gridR.getX(), cell (st, 0).getY(), labelW - 4, cell (st, 0).getHeight());
            g.setColour (col); g.setFont (Theme::font (10.5f, true));
            g.drawText (live::stemName (st), lr, juce::Justification::centredLeft, true);
            const int playing = loaded ? studio.liveSet->playingSection (st) : -1;
            const int queued = loaded ? studio.liveSet->queuedSection (st) : -1;
            for (int s = 0; s < live::numSections; ++s)
            {
                const auto& c = k->clips[(size_t) st][(size_t) s];
                auto cr = cell (st, s).reduced (1).toFloat();
                if (c.isEmpty()) { g.setColour (Theme::bgDark); g.fillRoundedRectangle (cr, 2); continue; }
                g.setColour (playing == s ? col : col.withMultipliedSaturation (0.7f).darker (0.9f));
                g.fillRoundedRectangle (cr, 2);
                if (queued == s || (queued == -2 && playing == s)) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (cr, 2, 1.2f); }
                // mesure de départ ; la longueur de la boucle en trait sous le numéro (plein = 8 mesures)
                g.setColour (playing == s ? juce::Colours::black : Theme::text);
                g.setFont (Theme::font (10.0f));
                const bool wide = cr.getWidth() >= 50.0f;
                g.drawText (wide ? "m" + juce::String (c.startBar + 1) + " x" + juce::String (c.bars) : juce::String (c.startBar + 1),
                            cr.toNearestInt().withTrimmedBottom (3), juce::Justification::centred, false);
                if (! wide)
                {
                    const float w = (cr.getWidth() - 6.0f) * (float) juce::jmin (c.bars, 16) / 8.0f;
                    g.fillRect (cr.getX() + 3.0f, cr.getBottom() - 4.0f, juce::jmin (w, cr.getWidth() - 6.0f), 2.0f);
                }
            }
        }
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.0f));
        auto hint = getLocalBounds().withTop (gridR.getBottom() + 2).withHeight (14);
        g.drawText (L ("Case = mesure de depart (trait = longueur). Clic : modifier ; clic sur un nom : renommer.", "Cell = start bar (line = length). Click: edit; click a name: rename."), hint, juce::Justification::centredLeft, true);
    }

    void LiveKitPanel::mouseDown (const juce::MouseEvent& e)
    {
        if (kit() == nullptr) return;
        for (int s = 0; s < live::numSections; ++s)
        {
            if (cell (-1, s).contains (e.getPosition())) { nameMenu (s); return; }
            for (int st = 0; st < live::numStems; ++st)
                if (cell (st, s).contains (e.getPosition())) { cellMenu (st, s); return; }
        }
    }

    void LiveKitPanel::cellMenu (int stem, int section)
    {
        auto* k = kit();
        if (k == nullptr) return;
        const auto c = k->clips[(size_t) stem][(size_t) section];
        juce::PopupMenu m;
        m.addSectionHeader (live::stemName (stem) + " - " + live::sectionDisplayName (k->sectionNames[(size_t) section])
                            + (c.isEmpty() ? L (" (vide)", " (empty)") : "  m" + juce::String (c.startBar + 1) + " x" + juce::String (c.bars)));
        const bool loaded = isLoadedKit();
        if (loaded && ! c.isEmpty()) m.addItem (1, L ("Lancer (a la mesure)", "Launch (on the bar)"));
        if (c.isEmpty())
        {
            // remplir : même début que la colonne (sinon la mesure 1)
            m.addItem (10, L ("Remplir (debut de la section)", "Fill (section start)"));
        }
        else
        {
            juce::PopupMenu start;
            start.addItem (20, L ("-8 mesures", "-8 bars")); start.addItem (21, L ("-4 mesures", "-4 bars")); start.addItem (22, L ("-1 mesure", "-1 bar"));
            start.addItem (23, L ("+1 mesure", "+1 bar")); start.addItem (24, L ("+4 mesures", "+4 bars")); start.addItem (25, L ("+8 mesures", "+8 bars"));
            m.addSubMenu (L ("Debut (m", "Start (m") + juce::String (c.startBar + 1) + ")", start);
            juce::PopupMenu len;
            for (int i = 0; i < 5; ++i) len.addItem (30 + i, juce::String (1 << i) + (i == 0 ? L (" mesure", " bar") : L (" mesures", " bars")), true, c.bars == (1 << i));
            m.addSubMenu (L ("Longueur de la boucle", "Loop length"), len);
            juce::PopupMenu same;
            for (int st = 0; st < live::numStems; ++st)
                if (st != stem && ! k->clips[(size_t) st][(size_t) section].isEmpty())
                    same.addItem (40 + st, L ("Comme ", "Same as ") + live::stemName (st));
            m.addSubMenu (L ("Caler sur", "Align to"), same, same.getNumItems() > 0);
            m.addSeparator();
            m.addItem (50, L ("Vider la case", "Clear cell"));
        }
        m.showMenuAsync (juce::PopupMenu::Options(), [this, stem, section] (int r)
        {
            auto* kk = kit();
            if (kk == nullptr || r == 0) return;
            auto& cl = kk->clips[(size_t) stem][(size_t) section];
            const int maxBar = juce::jmax (0, kk->numBars - 1);
            if (r == 1) { studio.liveSet->launch (stem, section, false); return; }
            if (r == 10)
            {
                cl = {};
                cl.startBar = 0; cl.bars = 8;
                for (int st = 0; st < live::numStems; ++st)
                    if (! kk->clips[(size_t) st][(size_t) section].isEmpty()) { cl = kk->clips[(size_t) st][(size_t) section]; break; }
            }
            else if (r >= 20 && r <= 25)
            {
                static const int d[] = { -8, -4, -1, 1, 4, 8 };
                cl.startBar = juce::jlimit (0, maxBar, cl.startBar + d[r - 20]);
            }
            else if (r >= 30 && r < 35) cl.bars = 1 << (r - 30);
            else if (r >= 40 && r < 44) cl = kk->clips[(size_t) (r - 40)][(size_t) section];
            else if (r == 50) cl = {};
            if (! cl.isEmpty()) cl.bars = juce::jmin (cl.bars, juce::jmax (1, kk->numBars - cl.startBar));
            edited();
        });
    }

    void LiveKitPanel::nameMenu (int section)
    {
        juce::PopupMenu m;
        const juce::StringArray names { "Intro", "Couplet", "Montee", "Drop", "Break", "Refrain", "Pont", "Outro" };
        for (int i = 0; i < names.size(); ++i) m.addItem (1 + i, live::sectionDisplayName (names[i]));   // noms enregistrés en français
        m.addSeparator();
        m.addItem (100, L ("Vider la colonne", "Clear column"));
        m.showMenuAsync (juce::PopupMenu::Options(), [this, section, names] (int r)
        {
            auto* k = kit();
            if (k == nullptr || r == 0) return;
            if (r == 100) { for (auto& row : k->clips) row[(size_t) section] = {}; k->sectionNames[(size_t) section] = {}; }
            else
            {
                // numérotation si le nom existe déjà (Drop 2)
                juce::String n = names[r - 1];
                int count = 1;
                for (int s = 0; s < live::numSections; ++s)
                    if (s != section && k->sectionNames[(size_t) s].upToFirstOccurrenceOf (" ", false, false) == n) ++count;
                k->sectionNames[(size_t) section] = count > 1 ? n + " " + juce::String (count) : n;
            }
            edited();
        });
    }

    void LiveKitPanel::synthMenu()
    {
        const auto items = studio.instrumentItems();
        juce::PopupMenu m;
        m.addSectionHeader (L ("Synthe de surcouche (clavier du Push)", "Overlay synth (Push keyboard)"));
        const auto* k = kit();
        for (int i = 0; i < (int) items.size(); ++i)
        {
            const auto& it = items[(size_t) i];
            if (it.id.containsIgnoreCase ("sampler")) continue;
            const auto id = it.kind == LoadableItem::PluginInstrument ? it.desc.createIdentifierString() : it.id;
            m.addItem (1 + i, it.name, true, k != nullptr && k->synth == id);
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&synthB), [this, items] (int r)
        {
            if (r <= 0) return;
            const auto& it = items[(size_t) (r - 1)];
            if (isLoadedKit()) studio.liveSet->setSynth (r - 1);
            else if (local != nullptr)
            {
                local->synth = it.kind == LoadableItem::PluginInstrument ? it.desc.createIdentifierString() : it.id;
                edited();
            }
            repaint();
        });
    }
}

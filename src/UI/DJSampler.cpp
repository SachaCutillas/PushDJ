#include "DJSampler.h"
#include "../Engine/BuiltinProcessors.h"
#include <map>

namespace pushdj
{
    static juce::Colour categoryColour (const juce::String& c)
    {
        if (c == "kick") return juce::Colour (0xffe5484d);
        if (c == "clap" || c == "snare") return juce::Colour (0xffff8c00);
        if (c == "hat" || c == "top") return juce::Colour (0xffe8d040);
        if (c == "perc" || c == "fill") return juce::Colour (0xffb0e040);
        if (c == "drums") return juce::Colour (0xff40c080);
        if (c == "bass") return juce::Colour (0xff4f8cff);
        if (c == "vocal") return juce::Colour (0xffd070ff);
        if (c == "fx") return juce::Colour (0xff35d0d0);
        return juce::Colour (0xff9aa0a8);
    }

    DJSamplerPanel::DJSamplerPanel (Studio& s) : studio (s)
    {
        addAndMakeVisible (list);
        list.setRowHeight (20);
        list.setColour (juce::ListBox::backgroundColourId, Theme::bgDarker);
        addAndMakeVisible (search);
        search.setTextToShowWhenEmpty (L ("Rechercher (kick, 125, Am, house...)", "Search (kick, 125, Am, house...)"), Theme::textDim);
        search.onTextChange = [this] { applyFilter(); };
        for (auto* b : { &fAll, &fLoops, &fShots, &rescan, &addFolder }) addAndMakeVisible (b);
        fAll.onClick = [this] { filter = 0; applyFilter(); };
        fLoops.onClick = [this] { filter = 1; applyFilter(); };
        fShots.onClick = [this] { filter = 2; applyFilter(); };
        rescan.onClick = [this] { startScan(); };
        rescan.setTooltip (L ("Relit la bibliotheque Splice (sons telecharges dans l'application Splice) et vos dossiers d'echantillons", "Rescans the Splice library (sounds downloaded in the Splice app) and your sample folders"));
        addFolder.setTooltip (L ("Ajoute un dossier d'echantillons du Mac (boucles et one-shots)", "Adds a sample folder from the Mac (loops and one-shots)"));
        addFolder.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (L ("Dossier d'echantillons", "Sample folder"), juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
            {
                const auto d = fc.getResult();
                if (! d.isDirectory()) return;
                auto folders = juce::StringArray::fromLines (studio.settings->getValue ("samplerFolders"));
                folders.removeEmptyStrings();
                folders.addIfNotAlreadyThere (d.getFullPathName());
                studio.settings->setValue ("samplerFolders", folders.joinIntoString ("\n"));
                startScan();
            });
        };
        startTimerHz (20);
    }

    void DJSamplerPanel::visibilityChanged()
    {
        if (isVisible() && all.empty() && ! scanning) startScan();
    }

    //==============================================================================
    // Sons
    void DJSamplerPanel::startScan()
    {
        if (scanning) return;
        scanning = true;
        sourceInfo = L ("Lecture de la bibliotheque Splice...", "Reading the Splice library...");
        repaint();
        juce::Array<juce::File> extra;
        for (auto& p : juce::StringArray::fromLines (studio.settings->getValue ("samplerFolders")))
            if (p.isNotEmpty()) extra.addIfNotAlreadyThere (juce::File (p));
        for (auto& k : SpliceLibrary::bundledPacks()) extra.addIfNotAlreadyThere (k);      // KSHMR Vol. 4 (FL Studio)
        roots.clear();
        if (SpliceLibrary::soundsFolder().isDirectory()) roots.push_back (SpliceLibrary::soundsFolder());
        for (auto& d : extra) if (d.isDirectory()) roots.push_back (d);
        juce::Component::SafePointer<DJSamplerPanel> safe (this);
        juce::Thread::launch ([safe, extra]
        {
            auto found = std::make_shared<std::vector<LoopSample>> (SpliceLibrary::scan (extra));
            juce::MessageManager::callAsync ([safe, found]
            {
                if (safe == nullptr) return;
                safe->all = std::move (*found);
                safe->scanning = false;
                int splice = 0, loops = 0;
                for (auto& x : safe->all) { splice += x.fromSplice ? 1 : 0; loops += x.isLoop ? 1 : 0; }
                safe->sourceInfo = juce::String (safe->all.size()) + L (" sons (", " sounds (") + juce::String (loops) + L (" boucles)", " loops)")
                                   + (SpliceLibrary::isInstalled() ? L ("  -  Splice : ", "  -  Splice: ") + juce::String (splice) + L (" avec infos (BPM, tonalite)", " with info (BPM, key)")
                                                                   : L ("  -  Splice non trouve", "  -  Splice not found"));
                safe->applyFilter();
            });
        });
    }

    juce::File DJSamplerPanel::rootOf (const juce::File& f) const
    {
        for (auto& r : roots) if (f == r || f.isAChildOf (r)) return r;
        return {};
    }

    void DJSamplerPanel::openFolder (const juce::File& d)
    {
        currentDir = d.isDirectory() ? d : juce::File();
        if (currentDir != juce::File() && rootOf (currentDir) == juce::File()) currentDir = juce::File();
        list.deselectAllRows();
        lastOpenMs = juce::Time::getMillisecondCounter();
        applyFilter();
        list.scrollToEnsureRowIsOnscreen (0);
    }

    void DJSamplerPanel::goUp()
    {
        if (currentDir == juce::File()) return;
        const bool isRoot = std::find (roots.begin(), roots.end(), currentDir) != roots.end();
        openFolder (isRoot ? juce::File() : currentDir.getParentDirectory());
    }

    void DJSamplerPanel::applyFilter()
    {
        rows.clear();
        juce::StringArray words;
        words.addTokens (search.getText().toLowerCase(), " ", "\"");
        words.removeEmptyStrings();
        const bool searching = ! words.isEmpty();
        if (currentDir != juce::File()) { Row up; up.kind = 0; rows.push_back (up); }

        // dossiers affichés : racines (à la racine) ou sous-dossiers directs du dossier courant ;
        // en recherche : tous les sons du dossier courant et de ses sous-dossiers
        std::map<juce::String, Row> folders;
        std::vector<Row> sounds;
        const auto base = currentDir == juce::File() ? juce::String() : currentDir.getFullPathName() + "/";
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto& x = all[i];
            if (filter == 1 && ! x.isLoop) continue;
            if (filter == 2 && x.isLoop) continue;
            const auto path = x.file.getFullPathName();
            juce::File child;                     // dossier de la ligne où ce son est compté (vide : son affiché ici)
            if (base.isEmpty())
            {
                if (! searching) child = rootOf (x.file);
            }
            else
            {
                if (! path.startsWith (base)) continue;
                const auto rest = path.substring (base.length());
                if (! searching && rest.containsChar ('/')) child = currentDir.getChildFile (rest.upToFirstOccurrenceOf ("/", false, false));
            }
            if (child != juce::File())
            {
                auto& f = folders[child.getFullPathName()];
                f.kind = 1; f.dir = child; ++f.count; f.loops += x.isLoop ? 1 : 0;
                continue;
            }
            if (searching)
            {
                const auto hay = (x.name + " " + x.pack + " " + x.tags + " " + x.category + " " + x.file.getParentDirectory().getFileName() + " "
                                  + (x.bpm > 0 ? juce::String ((int) x.bpm) : juce::String())
                                  + " " + (x.key >= 0 ? Keys::name (x.key) + " " + Keys::camelot (x.key) : juce::String())).toLowerCase();
                bool ok = true;
                for (auto& w : words) if (! hay.contains (w)) { ok = false; break; }
                if (! ok) continue;
            }
            Row r; r.kind = 2; r.sound = i;
            sounds.push_back (r);
        }
        std::vector<Row> fl;
        for (auto& [p, f] : folders) fl.push_back (f);
        std::sort (fl.begin(), fl.end(), [] (const Row& a, const Row& b) { return a.dir.getFileName().compareNatural (b.dir.getFileName()) < 0; });
        rows.insert (rows.end(), fl.begin(), fl.end());
        if (! searching)       // dans un dossier : ordre des noms (Loop 01, Loop 02...)
            std::stable_sort (sounds.begin(), sounds.end(), [this] (const Row& a, const Row& b) { return all[a.sound].name.compareNatural (all[b.sound].name) < 0; });
        rows.insert (rows.end(), sounds.begin(), sounds.end());

        fAll.setToggleState (filter == 0, juce::dontSendNotification);
        fLoops.setToggleState (filter == 1, juce::dontSendNotification);
        fShots.setToggleState (filter == 2, juce::dontSendNotification);
        list.updateContent();
        repaint();
    }

    const LoopSample* DJSamplerPanel::soundAt (int row) const
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()) || rows[(size_t) row].kind != 2) return nullptr;
        const auto i = rows[(size_t) row].sound;
        return i < all.size() ? &all[i] : nullptr;
    }

    juce::String DJSamplerPanel::rowText (int row) const
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return {};
        const auto& r = rows[(size_t) row];
        if (r.kind == 0) return "..";
        if (r.kind == 1) return "[" + r.dir.getFileName() + "] " + juce::String (r.count) + L (" sons, ", " sounds, ") + juce::String (r.loops) + L (" boucles", " loops");
        if (auto* x = soundAt (row))
            return x->name + "  " + (x->isLoop ? "LOOP " + juce::String ((int) x->bpm) + " BPM" : juce::String ("SHOT"))
                   + (x->key >= 0 ? " " + Keys::camelot (x->key) : juce::String()) + " " + x->category;
        return {};
    }

    const LoopSample* DJSamplerPanel::infoFor (const juce::File& f) const
    {
        for (auto& x : all) if (x.file == f) return &x;
        return nullptr;
    }

    void DJSamplerPanel::previewSound (const LoopSample& x)
    {
        const int token = ++previewToken;
        if (studio.previewActive() && studio.previewing == x.file) { studio.stopPreview(); return; }
        const double bpm = studio.project.bpm.load();
        auto s = x.isLoop && x.bpm > 0 ? loadWithInfo (x.file) : nullptr;
        if (s == nullptr || ! s->isLoop || s->loopBpm <= 0 || bpm <= 0 || std::abs (bpm / s->loopBpm - 1.0) < 0.003)
        {
            studio.previewFile (x.file);
            return;
        }
        // boucle : écoutée au BPM du set (deck MASTER), sans changer la hauteur, comme quand elle sera lancée
        const double rate = bpm / s->loopBpm;
        const auto info = "  (" + juce::String (s->loopBpm, 0) + " -> " + juce::String (bpm, 1) + L (" BPM, au tempo du MASTER)", " BPM, at the MASTER tempo)");
        const auto file = x.file;
        studio.status (L ("Calage de ", "Syncing ") + x.name + L (" au tempo du set...", " to the set tempo..."));
        juce::Component::SafePointer<DJSamplerPanel> safe (this);
        juce::Thread::launch ([safe, s, rate, info, file, token]
        {
            auto out = stretchedCopy (*s, rate);
            juce::MessageManager::callAsync ([safe, out, s, info, file, token]
            {
                if (safe == nullptr || safe->previewToken != token) return;
                if (out != nullptr) safe->studio.previewData (file, out, info);
                else safe->studio.previewData (file, s);
            });
        });
    }

    void DJSamplerPanel::clickRow (int row)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
        const auto r = rows[(size_t) row];
        if (r.kind == 0) { goUp(); return; }
        if (r.kind == 1) { openFolder (r.dir); return; }
        if (auto* x = soundAt (row)) previewSound (*x);       // clic : écoute au casque
    }

    void DJSamplerPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
        const auto& rw = rows[(size_t) row];
        if (selected) g.fillAll (Theme::accent.withAlpha (0.35f));
        else if (row % 2) g.fillAll (juce::Colour (0xff1d2024));
        auto r = juce::Rectangle<int> (0, 0, w, h).reduced (3, 2);
        if (rw.kind != 2)
        {
            auto badge = r.removeFromLeft (52).toFloat();
            g.setColour (rw.kind == 0 ? Theme::panelLight : juce::Colour (0xff4f8cff)); g.fillRoundedRectangle (badge, 3);
            g.setColour (rw.kind == 0 ? Theme::text : juce::Colours::black); g.setFont (Theme::font (9.5f, true));
            g.drawText (rw.kind == 0 ? L ("<  RETOUR", "<  BACK") : L ("DOSSIER", "FOLDER"), badge, juce::Justification::centred);
            r.removeFromLeft (8);
            if (rw.kind == 0)
            {
                g.setColour (Theme::textDim); g.setFont (Theme::font (11.5f, true));
                g.drawText (L (".. dossier parent", ".. parent folder"), r, juce::Justification::centredLeft, true);
                return;
            }
            g.setColour (Theme::text); g.setFont (Theme::font (12.0f, true));
            const int nameW = std::max (80, (int) (r.getWidth() * 0.62f));
            g.drawText (rw.dir == SpliceLibrary::soundsFolder() ? juce::String ("Splice") : rw.dir.getFileName(), r.removeFromLeft (nameW), juce::Justification::centredLeft, true);
            g.setColour (Theme::textDim); g.setFont (Theme::font (10.5f));
            g.drawText (juce::String (rw.count) + L (" sons", " sounds") + (rw.loops > 0 ? " (" + juce::String (rw.loops) + L (" boucles)", " loops)") : juce::String()),
                        r.withTrimmedLeft (4), juce::Justification::centredLeft, true);
            return;
        }
        auto* xp = soundAt (row);
        if (xp == nullptr) return;
        const auto& x = *xp;
        const bool playing = studio.previewing == x.file && studio.previewActive();
        auto badge = r.removeFromLeft (38).toFloat();
        g.setColour (x.isLoop ? juce::Colour (0xff35d0a0) : juce::Colour (0xffe8a040)); g.fillRoundedRectangle (badge, 3);
        g.setColour (juce::Colours::black); g.setFont (Theme::font (9.5f, true));
        g.drawText (x.isLoop ? "LOOP" : "SHOT", badge, juce::Justification::centred);
        r.removeFromLeft (4);
        g.setColour (categoryColour (x.category)); g.setFont (Theme::font (10.5f, true));
        g.drawText (x.category.toUpperCase(), r.removeFromLeft (46), juce::Justification::centredLeft);
        g.setColour (Theme::text); g.setFont (Theme::font (11.0f));
        g.drawText (x.bpm > 0 ? juce::String ((int) x.bpm) : juce::String ("-"), r.removeFromLeft (28), juce::Justification::centredRight);
        r.removeFromLeft (4);
        auto kr = r.removeFromLeft (30).reduced (0, 1).toFloat();
        if (x.key >= 0)
        {
            g.setColour (Keys::colour (x.key)); g.fillRoundedRectangle (kr, 2);
            g.setColour (juce::Colours::black); g.setFont (Theme::font (9.5f, true));
            g.drawText (Keys::camelot (x.key), kr, juce::Justification::centred);
        }
        r.removeFromLeft (6);
        g.setColour (playing ? juce::Colour (0xff35d0a0) : Theme::text); g.setFont (Theme::font (11.5f, playing));
        const int nameW = std::max (60, (int) (r.getWidth() * 0.62f));
        g.drawText ((playing ? "> " : "") + x.name, r.removeFromLeft (nameW), juce::Justification::centredLeft, true);
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.5f));
        // en recherche : le dossier du son ; sinon le pack
        const auto where = search.getText().trim().isNotEmpty() ? x.file.getParentDirectory().getFileName() : x.pack;
        g.drawText (where, r.withTrimmedLeft (4), juce::Justification::centredLeft, true);
    }

    void DJSamplerPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
    {
        if (juce::Time::getMillisecondCounter() - lastOpenMs < 400) return;     // 2e clic d'un double-clic sur un dossier : ignoré
        auto* xp = soundAt (row);
        if (xp == nullptr) { if (! e.mods.isPopupMenu()) clickRow (row); return; }
        const auto x = *xp;
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, L ("Ecouter au casque", "Preview in headphones") + (x.isLoop ? L (" (au tempo du MASTER)", " (at the MASTER tempo)") : juce::String()));
            m.addSeparator();
            for (int i = 0; i < numLoops; ++i) m.addItem (100 + i, L ("Mettre sur la boucle ", "Put on loop ") + juce::String (i + 1), x.isLoop);
            m.addSeparator();
            m.addItem (200 + selectedPad, L ("Mettre sur le pad ", "Put on pad ") + juce::String (selectedPad + 1) + L (" (selectionne)", " (selected)"));
            m.addItem (3, L ("Afficher dans le Finder", "Show in Finder"));
            m.addItem (4, L ("Ouvrir son dossier ici", "Open its folder here"));
            m.showMenuAsync (juce::PopupMenu::Options(), [this, x] (int r)
            {
                if (r == 1) previewSound (x);
                if (r == 3) x.file.revealToUser();
                if (r == 4) { search.clear(); openFolder (x.file.getParentDirectory()); }
                if (r >= 100 && r < 100 + numLoops) setLoopSound (r - 100, x.file);
                if (r >= 200 && r < 200 + numPads) setPadSound (r - 200, x.file);
            });
            return;
        }
        previewSound (x);       // clic : écoute au casque
    }

    void DJSamplerPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
    {
        auto* xp = soundAt (row);
        if (xp == nullptr || juce::Time::getMillisecondCounter() - lastOpenMs < 400) return;     // dossier : déjà ouvert au premier clic
        const auto x = *xp;
        ++previewToken;
        studio.stopPreview();
        if (! x.isLoop) { setPadSound (selectedPad, x.file); return; }
        // boucle : première boucle libre
        for (int i = 0; i < numLoops; ++i)
        {
            int st = 0; loopLabel (i, st);
            if (st == 0) { setLoopSound (i, x.file); return; }
        }
        studio.status (L ("Les 8 boucles sont occupees : clic droit sur une boucle > Vider, ou glissez le son dessus", "All 8 loops are taken: right-click a loop > Clear, or drag the sound onto it"));
    }

    juce::var DJSamplerPanel::getDragSourceDescription (const juce::SparseSet<int>& sel)
    {
        if (sel.isEmpty()) return {};
        if (auto* x = soundAt (sel[0])) return encodeFile (x->file);
        return {};
    }

    //==============================================================================
    // Pads et boucles
    juce::Rectangle<int> DJSamplerPanel::padRect (int i) const
    {
        const int cw = padsR.getWidth() / 8, ch = (padsR.getHeight() - 18) / 2;
        return { padsR.getX() + (i % 8) * cw, padsR.getY() + 18 + (i / 8) * ch, cw - 4, ch - 4 };
    }

    juce::Rectangle<int> DJSamplerPanel::loopRect (int i) const
    {
        const int cw = loopsR.getWidth() / 4, ch = (loopsR.getHeight() - 18) / 2;
        return { loopsR.getX() + (i % 4) * cw, loopsR.getY() + 18 + (i / 4) * ch, cw - 4, ch - 4 };
    }

    int DJSamplerPanel::padAt (juce::Point<int> p) const
    {
        for (int i = 0; i < numPads; ++i) if (padRect (i).contains (p)) return i;
        return -1;
    }

    int DJSamplerPanel::loopAt (juce::Point<int> p) const
    {
        for (int i = 0; i < numLoops; ++i) if (loopRect (i).contains (p)) return i;
        return -1;
    }

    juce::String DJSamplerPanel::loopLabel (int loop, int& state) const
    {
        juce::String name;
        state = studio.samplerLoopState (loop, &name);
        return name;
    }

    SampleData::Ptr DJSamplerPanel::loadWithInfo (const juce::File& f)
    {
        auto s = studio.loadSample (f);
        if (s == nullptr) return s;
        // infos Splice (BPM, tonalité, boucle) : plus fiables que la détection
        if (auto* x = infoFor (f))
        {
            if (x->isLoop && x->bpm > 0)
            {
                const double beatsF = s->lengthSeconds() * x->bpm / 60.0;
                int beats = std::max (1, juce::roundToInt (beatsF));
                s->isLoop = true;
                s->loopBpm = x->bpm;
                s->loopBeats = beats;
            }
            if (! x->isLoop) s->isLoop = false;
            if (x->key >= 0) s->key = x->key;
            if (x->category == "kick" || x->category == "clap" || x->category == "snare" || x->category == "hat"
                || x->category == "perc" || x->category == "drums" || x->category == "top" || x->category == "fill")
                s->percussive = true;
        }
        return s;
    }

    void DJSamplerPanel::setPadSound (int pad, const juce::File& f)
    {
        auto s = loadWithInfo (f);
        if (s == nullptr) { studio.status (L ("Format audio non reconnu : ", "Unrecognised audio format: ") + f.getFileName()); return; }
        int index = pad;
        if (juce::isPositiveAndBelow (pad, (int) studio.project.channels.size())) studio.setChannelSample (pad, s);
        else if (studio.addSamplerChannel (s) != nullptr) index = (int) studio.project.channels.size() - 1;
        if (juce::isPositiveAndBelow (index, (int) studio.project.channels.size()))
            if (auto* sp = dynamic_cast<SamplerProcessor*> (studio.project.channels[(size_t) index]->processor.get()))
            {
                // pad : le son part en entier au toucher (une boucle sur un pad joue tant qu'on appuie, calée sur le tempo)
                sp->setWarp (s->isLoop);
                sp->setOneShot (! s->isLoop);
            }
        selectedPad = index;
        studio.status ("Pad " + juce::String (index + 1) + L (" : ", ": ") + s->name + L ("  (Push : rangees du bas en mode DJ)", "  (Push: bottom rows in DJ mode)"));
        repaint();
    }

    void DJSamplerPanel::setPadBuiltin (int pad, const juce::String& id)
    {
        auto s = studio.resolveSample ("builtin:" + id);
        if (s == nullptr) return;
        if (juce::isPositiveAndBelow (pad, (int) studio.project.channels.size())) studio.setChannelSample (pad, s);
        else studio.addSamplerChannel (s);
        repaint();
    }

    void DJSamplerPanel::setLoopSound (int loop, const juce::File& f)
    {
        auto s = loadWithInfo (f);
        if (s == nullptr) { studio.status (L ("Format audio non reconnu : ", "Unrecognised audio format: ") + f.getFileName()); return; }
        if (! s->isLoop)
        {
            studio.status (s->name + L (" n'est pas une boucle (BPM inconnu) : mettez-le plutot sur un pad", " is not a loop (unknown BPM): put it on a pad instead"));
            return;
        }
        int st = 0; loopLabel (loop, st);
        if (st != 0) clearLoop (loop);
        studio.addSoundToSession (f, -1, loop);
        // boucle du sampler : toujours au BPM du MASTER (étirée), hauteur d'origine (pas de transposition vers la tonalité du set)
        {
            const juce::ScopedLock sl (studio.project.lock);
            for (auto& c : studio.project.channels)
                if (studio.project.sessionSlot (c->id, loop) >= 0)
                    if (auto* sp = dynamic_cast<SamplerProcessor*> (c->processor.get()); sp != nullptr && sp->getSample() == s)
                    {
                        sp->setWarp (true);
                        sp->setKeyFollow (false);
                    }
        }
        studio.status (L ("Boucle ", "Loop ") + juce::String (loop + 1) + L (" : ", ": ") + s->name + "  (" + juce::String (s->loopBpm, 0) + " BPM, " + juce::String (s->loopBeats) + L (" temps)", " beats)")
                       + L (" -> toujours au tempo du MASTER, hauteur d'origine. Clic / pad du Push : lancer a la mesure", " -> always at the MASTER tempo, original pitch. Click / Push pad: launch on the bar"));
        repaint();
    }

    void DJSamplerPanel::setLoopPattern (int loop, int patternId)
    {
        int st = 0; loopLabel (loop, st);
        if (st != 0) clearLoop (loop);
        juce::String name;
        int nChannels = 0;
        {
            studio.history.snapshot();
            const juce::ScopedLock sl (studio.project.lock);
            auto* p = studio.project.patternById (patternId);
            if (p == nullptr) return;
            name = p->name;
            // pattern à la FL Studio : toutes ses pistes (canaux) partent ensemble
            for (auto& [chId, notes] : p->notes)
                if (! notes.empty() && studio.project.channelById (chId) != nullptr)
                {
                    studio.project.setSessionSlot (chId, loop, patternId);
                    ++nChannels;
                }
        }
        if (nChannels == 0) { studio.status (L ("Le pattern \"", "Pattern \"") + name + L ("\" est vide : ecrivez-le d'abord dans le Channel Rack", "\" is empty: write it in the Channel Rack first")); return; }
        studio.status (L ("Boucle ", "Loop ") + juce::String (loop + 1) + L (" : pattern \"", ": pattern \"") + name + "\" (" + juce::String (nChannels) + L (" canal(aux)), calee sur le MASTER", " channel(s)), synced to the MASTER"));
        studio.changed (true);
        repaint();
    }

    void DJSamplerPanel::clearLoop (int loop)
    {
        const juce::ScopedLock sl (studio.project.lock);
        for (auto& c : studio.project.channels)
            if (studio.project.sessionSlot (c->id, loop) >= 0)
            {
                if (c->playingScene.load() == loop || c->queuedScene.load() == loop) studio.engine.stopClip (c->id, 0);
                studio.project.setSessionSlot (c->id, loop, -1);
            }
        studio.changed (true);
    }

    void DJSamplerPanel::toggleLoop (int loop)
    {
        int st = 0; loopLabel (loop, st);
        if (st == 0) { loopMenu (loop); return; }
        studio.toggleSamplerLoop (loop);
    }

    void DJSamplerPanel::padMenu (int pad)
    {
        juce::PopupMenu m, kit;
        const auto ids = builtinDrumIds();
        for (int i = 0; i < ids.size(); ++i) kit.addItem (300 + i, ids[i]);
        const int row = list.getSelectedRow();
        const juce::File selFile = soundAt (row) != nullptr ? soundAt (row)->file : juce::File();
        if (soundAt (row) != nullptr) m.addItem (1, L ("Mettre le son selectionne : ", "Use the selected sound: ") + soundAt (row)->name);
        m.addSubMenu (L ("Son du kit integre", "Built-in kit sound"), kit);
        SamplerProcessor* sp = nullptr;
        if (juce::isPositiveAndBelow (pad, (int) studio.project.channels.size()))
            sp = dynamic_cast<SamplerProcessor*> (studio.project.channels[(size_t) pad]->processor.get());
        if (sp != nullptr)
        {
            m.addSeparator();
            m.addItem (2, L ("One-shot (joue en entier au toucher)", "One-shot (plays in full when hit)"), true, sp->isOneShot());
            m.addItem (3, L ("Ecouter / editer dans le Channel Rack", "Listen / edit in the Channel Rack"));
        }
        m.showMenuAsync (juce::PopupMenu::Options(), [this, pad, selFile, sp, ids] (int r)
        {
            if (r == 1 && selFile != juce::File()) setPadSound (pad, selFile);
            if (r == 2 && sp != nullptr) sp->setOneShot (! sp->isOneShot());
            if (r == 3) studio.selectChannel (pad);
            if (r >= 300 && r < 300 + ids.size()) setPadBuiltin (pad, ids[r - 300]);
        });
    }

    void DJSamplerPanel::loopMenu (int loop)
    {
        juce::PopupMenu m, pats;
        std::vector<int> ids;
        {
            const juce::ScopedLock sl (studio.project.lock);
            for (auto& p : studio.project.patterns)
            {
                int n = 0;
                for (auto& [ch, notes] : p->notes) n += (int) notes.size();
                pats.addItem (1000 + (int) ids.size(), p->name + "  (" + juce::String (p->lengthTicks / TICKS_PER_BAR) + L (" mes., ", " bars, ") + juce::String (n) + " notes)", n > 0);
                ids.push_back (p->id);
            }
        }
        m.addSectionHeader (L ("Boucle ", "Loop ") + juce::String (loop + 1) + L (" (calee sur le deck MASTER)", " (synced to the MASTER deck)"));
        m.addSubMenu (L ("Pattern du DAW (Channel Rack, a la FL Studio)", "DAW pattern (Channel Rack, FL Studio style)"), pats);
        const int row = list.getSelectedRow();
        const auto* selX = soundAt (row);
        const juce::File selFile = selX != nullptr && selX->isLoop ? selX->file : juce::File();
        if (selFile != juce::File()) m.addItem (1, L ("Boucle selectionnee : ", "Selected loop: ") + selX->name);
        int st = 0; loopLabel (loop, st);
        if (st != 0) { m.addSeparator(); m.addItem (2, L ("Vider la boucle", "Clear loop")); }
        m.showMenuAsync (juce::PopupMenu::Options(), [this, loop, ids, selFile] (int r)
        {
            if (r == 1 && selFile != juce::File()) setLoopSound (loop, selFile);
            if (r == 2) clearLoop (loop);
            if (r >= 1000 && r - 1000 < (int) ids.size()) setLoopPattern (loop, ids[(size_t) (r - 1000)]);
        });
    }

    //==============================================================================
    void DJSamplerPanel::mouseDown (const juce::MouseEvent& e)
    {
        if (crumbR.contains (e.getPosition()))
        {
            for (auto& [r, d] : crumbs) if (r.contains (e.getPosition())) { openFolder (d); return; }
            return;
        }
        if (const int p = padAt (e.getPosition()); p >= 0)
        {
            if (e.mods.isPopupMenu()) { selectedPad = p; padMenu (p); repaint(); return; }
            selectedPad = p;
            if (juce::isPositiveAndBelow (p, (int) studio.project.channels.size()))
            {
                heldPad = p;
                hitMs[(size_t) p] = juce::Time::getMillisecondCounter();
                studio.playSamplerShot (p, true);
            }
            else padMenu (p);
            repaint();
            return;
        }
        if (const int l = loopAt (e.getPosition()); l >= 0)
        {
            if (e.mods.isPopupMenu()) loopMenu (l);
            else toggleLoop (l);
            repaint();
        }
    }

    void DJSamplerPanel::mouseUp (const juce::MouseEvent&)
    {
        if (heldPad >= 0) studio.playSamplerShot (heldPad, false);
        heldPad = -1;
        repaint();
    }

    void DJSamplerPanel::itemDragMove (const SourceDetails& d)
    {
        dropPad = padAt (d.localPosition.toInt());
        dropLoop = loopAt (d.localPosition.toInt());
        repaint();
    }

    void DJSamplerPanel::itemDropped (const SourceDetails& d)
    {
        const int p = padAt (d.localPosition.toInt()), l = loopAt (d.localPosition.toInt());
        dropPad = dropLoop = -1;
        repaint();
        auto pl = decodeDrag (studio, d.description, d.sourceComponent.get());
        if (! pl.isFile) return;
        if (p >= 0) setPadSound (p, pl.file);
        else if (l >= 0) setLoopSound (l, pl.file);
    }

    void DJSamplerPanel::timerCallback()
    {
        if (isShowing()) repaint (padsR.getUnion (loopsR).getUnion (headerR));
    }

    void DJSamplerPanel::resized()
    {
        auto r = getLocalBounds().reduced (4);
        headerR = r.removeFromTop (20);
        auto left = r.removeFromLeft (juce::jlimit (420, 760, r.getWidth() / 2));
        r.removeFromLeft (8);
        padsR = left.removeFromTop (left.getHeight() / 2).reduced (0, 2);
        loopsR = left.reduced (0, 2);
        auto bar = r.removeFromTop (24);
        rescan.setBounds (bar.removeFromRight (78)); bar.removeFromRight (4);
        addFolder.setBounds (bar.removeFromRight (74)); bar.removeFromRight (4);
        fShots.setBounds (bar.removeFromRight (76)); fLoops.setBounds (bar.removeFromRight (66)); fAll.setBounds (bar.removeFromRight (44));
        bar.removeFromRight (6);
        search.setBounds (bar);
        r.removeFromTop (3);
        crumbR = r.removeFromTop (18);
        listR = r;
        list.setBounds (r.withTrimmedBottom (16));
    }

    void DJSamplerPanel::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDark);
        // ---- en-tête : calage sur le MASTER ----
        {
            const int m = studio.dj.masterDeck.load();
            const bool follow = studio.dj.dawFollowsMaster.load();
            juce::String s = L ("SAMPLER & BOUCLES   -   ", "SAMPLER & LOOPS   -   ");
            if (m >= 0 && follow) s << L ("cale sur le deck MASTER ", "synced to MASTER deck ") << (m == 0 ? "A" : "B") << L (" : ", ": ") << juce::String (studio.project.bpm.load(), 2) << L (" BPM, lancement a la mesure", " BPM, launch on the bar");
            else s << juce::String (studio.project.bpm.load(), 2) << L (" BPM (aucun deck MASTER : appuyez sur MASTER d'un deck pour caler les boucles)", " BPM (no MASTER deck: press MASTER on a deck to sync the loops)");
            g.setColour (follow && m >= 0 ? juce::Colour (0xff35d0a0) : Theme::accent); g.setFont (Theme::font (12.0f, true));
            g.drawText (s, headerR, juce::Justification::centredLeft, true);
        }
        // ---- pads one-shot ----
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.5f, true));
        g.drawText (L ("ONE-SHOTS  (= rangees du bas du Push en mode DJ)  -  clic : jouer, clic droit : changer le son, glisser un son ici",
                       "ONE-SHOTS  (= bottom rows of the Push in DJ mode)  -  click: play, right-click: change sound, drag a sound here"),
                    padsR.withHeight (16), juce::Justification::centredLeft, true);
        const auto now = juce::Time::getMillisecondCounter();
        for (int i = 0; i < numPads; ++i)
        {
            auto r = padRect (i).toFloat();
            const bool has = juce::isPositiveAndBelow (i, (int) studio.project.channels.size());
            juce::Colour c = Theme::panel;
            juce::String name = L ("+ son", "+ sound");
            if (has)
            {
                auto& ch = *studio.project.channels[(size_t) i];
                c = ch.colour;
                name = ch.name;
            }
            const float flash = has ? juce::jlimit (0.0f, 1.0f, 1.0f - (now - hitMs[(size_t) i]) / 250.0f) : 0.0f;
            g.setColour (has ? c.withAlpha (0.35f + 0.65f * (heldPad == i ? 1.0f : flash)) : Theme::panel.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 4);
            if (i == selectedPad) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r.reduced (0.5f), 4, 1.5f); }
            if (i == dropPad) { g.setColour (juce::Colour (0xff35d0a0)); g.drawRoundedRectangle (r.reduced (1), 4, 3); }
            g.setColour (has ? juce::Colours::white : Theme::textDim); g.setFont (Theme::font (10.0f, true));
            g.drawText (juce::String (i + 1), r.reduced (4, 2), juce::Justification::topLeft);
            g.setFont (Theme::font (11.0f, has));
            g.drawFittedText (name, r.reduced (4, 2).withTrimmedTop (10).toNearestInt(), juce::Justification::centred, 2);
        }
        // ---- boucles ----
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.5f, true));
        g.drawText (L ("BOUCLES  -  clic : lancer / arreter a la mesure (superposables), clic droit : pattern du DAW ou boucle Splice",
                       "LOOPS  -  click: launch / stop on the bar (stackable), right-click: DAW pattern or Splice loop"),
                    loopsR.withHeight (16), juce::Justification::centredLeft, true);
        const bool blink = (now / 250) % 2 == 0;
        for (int i = 0; i < numLoops; ++i)
        {
            auto r = loopRect (i).toFloat();
            int st = 0;
            const auto name = loopLabel (i, st);
            const auto green = juce::Colour (0xff40c060);
            g.setColour (st == 2 ? green : st == 3 ? (blink ? green.withAlpha (0.8f) : Theme::panel) : st == 1 ? Theme::panelLight : Theme::panel.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 4);
            if (i == dropLoop) { g.setColour (juce::Colour (0xff35d0a0)); g.drawRoundedRectangle (r.reduced (1), 4, 3); }
            g.setColour (st >= 2 ? juce::Colours::black : st == 1 ? Theme::text : Theme::textDim);
            g.setFont (Theme::font (10.0f, true));
            g.drawText (juce::String (i + 1) + (st == 2 ? Lc ("  JOUE", "  PLAYING") : st == 3 ? "  ..." : ""), r.reduced (5, 3), juce::Justification::topLeft);
            g.setFont (Theme::font (11.5f, st >= 1));
            g.drawFittedText (st == 0 ? L ("vide (clic : choisir)", "empty (click: choose)") : name, r.reduced (5, 3).withTrimmedTop (12).toNearestInt(),
                              juce::Justification::centred, 2);
        }
        // ---- chemin dans l'arborescence (cliquable) ----
        {
            crumbs.clear();
            std::vector<juce::File> chain;
            const auto root = rootOf (currentDir);
            if (currentDir != juce::File() && root != juce::File())
                for (auto d = currentDir; ; d = d.getParentDirectory()) { chain.insert (chain.begin(), d); if (d == root || d.getParentDirectory() == d) break; }
            chain.insert (chain.begin(), juce::File());
            auto r = crumbR;
            const auto f = Theme::font (11.5f, true);
            for (size_t i = 0; i < chain.size() && r.getWidth() > 20; ++i)
            {
                const auto name = chain[i] == juce::File() ? L ("DOSSIERS", "FOLDERS")
                                : chain[i] == SpliceLibrary::soundsFolder() ? juce::String ("Splice") : chain[i].getFileName();
                const bool last = i + 1 == chain.size();
                const int w = std::min (r.getWidth(), juce::GlyphArrangement::getStringWidthInt (f, name) + 10);
                auto cr = r.removeFromLeft (w);
                g.setColour (last ? Theme::text : Theme::accent); g.setFont (f);
                g.drawText (name, cr, juce::Justification::centredLeft, true);
                if (! last) crumbs.push_back ({ cr, chain[i] });
                if (! last) { g.setColour (Theme::textDim); g.drawText (">", r.removeFromLeft (12), juce::Justification::centredLeft); }
            }
            if (search.getText().trim().isNotEmpty() && r.getWidth() > 60)
            {
                g.setColour (Theme::textDim); g.setFont (Theme::font (10.5f));
                g.drawText (L ("   recherche dans ce dossier et ses sous-dossiers", "   searching this folder and its subfolders"), r, juce::Justification::centredLeft, true);
            }
        }
        // ---- sons ----
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.5f));
        g.drawText (scanning ? L ("Lecture de la bibliotheque...", "Reading the library...") : sourceInfo + L ("   -   clic : ouvrir un dossier / ecouter (boucles au tempo du MASTER), double-clic : boucle libre / pad, glisser sur un pad ou une boucle",
                                                                                                       "   -   click: open a folder / preview (loops at the MASTER tempo), double-click: free loop / pad, drag onto a pad or a loop"),
                    listR.removeFromBottom (14), juce::Justification::centredLeft, true);
    }
}

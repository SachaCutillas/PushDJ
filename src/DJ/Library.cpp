#include "Library.h"

namespace pushdj
{
    //==============================================================================
    juce::Colour tagColour (int i)
    {
        static const juce::uint32 c[] = { 0x00000000, 0xffec4fa0, 0xffe5383b, 0xfff28b2c, 0xffefd33a,
                                          0xff4cc04f, 0xff30c8c8, 0xff3a7bec, 0xff9c5ce6 };
        return juce::Colour (c[juce::jlimit (0, 8, i)]);
    }

    juce::String tagColourName (int i)
    {
        static const char* n[] = { "Aucune", "Rose", "Rouge", "Orange", "Jaune", "Vert", "Aqua", "Bleu", "Violet" };
        static const char* e[] = { "None", "Pink", "Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple" };
        return (english() ? e : n)[juce::jlimit (0, 8, i)];
    }

    bool LibraryEntry::needsAnalysis() const
    {
        return ! analysed || rbRaw || (! gridEdited && gridVersion < gridAnalysisVersion);
    }

    float LibraryEntry::autoGainDb() const
    {
        if (! analysed || lufs <= -70.0f) return 0.0f;
        const float headroom = -juce::Decibels::gainToDecibels (std::max (peak, 0.001f)) + 3.0f;
        return juce::jlimit (-12.0f, 12.0f, std::min (autoGainTarget - lufs, headroom));
    }

    //==============================================================================
    Library::Library (juce::AudioFormatManager& fm) : juce::Thread ("Library analysis"), formats (fm)
    {
        // PUSHDJ_LIBRARY_DIR : collection ailleurs (tests sur une copie)
        const auto dirOverride = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIBRARY_DIR", {});
        dbFile = (dirOverride.isNotEmpty() ? juce::File (dirOverride) : appDataDir()).getChildFile ("collection.xml");
        load();
        if (! dbFile.existsAsFile()) migrateOldFiles();
        {
            const juce::ScopedLock sl (lock);
            source = { SourceKind::Collection, "Collection" };
            rebuildView();
        }
        startThread (juce::Thread::Priority::low);
    }

    Library::~Library()
    {
        stopThread (6000);
        save();
    }

    bool Library::isAudioFile (const juce::File& f)
    {
        return f.hasFileExtension ("wav;aif;aiff;mp3;m4a;aac;flac;ogg;caf;alac");
    }

    //==============================================================================
    // Persistance
    static juce::String joinDoubles (const double* v, size_t n)
    {
        juce::StringArray s;
        for (size_t i = 0; i < n; ++i) s.add (juce::String (v[i], 4));
        return s.joinIntoString (",");
    }

    // collection.xml, puis la copie de secours : ce qui manque (ex. écrasé par une autre instance) est repris
    void Library::load()
    {
        loadFrom (dbFile, false);
        loadFrom (dbFile.getSiblingFile ("collection.backup.xml"), true);
    }

    void Library::loadFrom (const juce::File& file, bool merge)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr) return;
        const juce::ScopedLock sl (lock);
        if (auto* tracks = xml->getChildByName ("COLLECTION"))
            for (auto* e : tracks->getChildIterator())
            {
                LibraryEntry t;
                t.file = juce::File (e->getStringAttribute ("path"));
                if (merge && db.count (t.file.getFullPathName()) > 0) continue;
                t.title = e->getStringAttribute ("title");
                t.artist = e->getStringAttribute ("artist");
                t.album = e->getStringAttribute ("album");
                t.genre = e->getStringAttribute ("genre");
                t.comment = e->getStringAttribute ("comment");
                t.bpm = e->getDoubleAttribute ("bpm");
                t.firstBeat = e->getDoubleAttribute ("first");
                t.duration = e->getDoubleAttribute ("dur");
                t.key = e->getIntAttribute ("key", -1);
                t.lufs = (float) e->getDoubleAttribute ("lufs", -100.0);
                t.peak = (float) e->getDoubleAttribute ("peak", 1.0);
                t.energy = e->getIntAttribute ("energy");
                t.rating = e->getIntAttribute ("rating");
                t.colour = e->getIntAttribute ("colour");
                t.playCount = e->getIntAttribute ("plays");
                t.added = e->getStringAttribute ("added").getLargeIntValue();
                t.lastPlayed = e->getStringAttribute ("played").getLargeIntValue();
                t.analysed = e->getBoolAttribute ("analysed");
                t.inCollection = e->getBoolAttribute ("col");
                t.gridEdited = e->getBoolAttribute ("gridEdited");
                t.gridVersion = e->getIntAttribute ("gv", 0);
                t.rbBpm = e->getDoubleAttribute ("rbBpm");
                t.rbFirst = e->getDoubleAttribute ("rbFirst");
                t.rbRaw = e->getBoolAttribute ("rbRaw");

                t.keyEdited = e->getBoolAttribute ("keyEdited");
                t.playBpm = e->getDoubleAttribute ("playBpm", 0.0);
                if (e->hasAttribute ("cue"))
                {
                    t.hasCues = true;
                    t.cue = e->getDoubleAttribute ("cue");
                    auto hc = juce::StringArray::fromTokens (e->getStringAttribute ("hot"), ",", "");
                    for (int i = 0; i < 8 && i < hc.size(); ++i) t.hot[(size_t) i] = hc[i].getDoubleValue();
                    for (auto& m : juce::StringArray::fromTokens (e->getStringAttribute ("mem"), ",", ""))
                        if (m.isNotEmpty()) t.mem.push_back (m.getDoubleValue());
                }
                for (auto* n : e->getChildWithTagNameIterator ("NEXT"))
                    t.next.addIfNotAlreadyThere (n->getStringAttribute ("path"));
                t.next.removeEmptyStrings();
                if (! e->hasAttribute ("gv") && t.gridEdited)
                {
                    // ancienne collection : "gridEdited" venait de l'import Rekordbox (grille et cues en temps
                    // Rekordbox) -> grille importée, fusionnée avec l'analyse, cues recalées
                    t.rbBpm = t.bpm; t.rbFirst = t.firstBeat;
                    t.gridEdited = false;
                    t.rbRaw = t.hasCues;
                }
                db[t.path()] = std::move (t);
            }
        if (auto* pl = xml->getChildByName ("PLAYLISTS"))
            for (auto* p : pl->getChildIterator())
            {
                Playlist l; l.name = p->getStringAttribute ("name");
                if (merge && std::any_of (playlists.begin(), playlists.end(), [&] (const Playlist& x) { return x.name == l.name; })) continue;
                for (auto* i : p->getChildIterator()) l.paths.add (i->getStringAttribute ("path"));
                playlists.push_back (l);
            }
        if (auto* h = xml->getChildByName ("HISTORY"); h != nullptr && ! merge)
            for (auto* p : h->getChildIterator())
            {
                HistorySession s; s.start = p->getStringAttribute ("start").getLargeIntValue();
                for (auto* i : p->getChildIterator()) s.paths.add (i->getStringAttribute ("path"));
                history.push_back (s);
            }
        if (auto* r = xml->getChildByName ("ROOTS"))
            for (auto* p : r->getChildIterator()) extraRoots.addIfNotAlreadyThere (juce::File (p->getStringAttribute ("path")));
    }

    void Library::save()
    {
        juce::XmlElement root ("PUSHDJ_LIBRARY");
        root.setAttribute ("version", 1);
        {
            const juce::ScopedLock sl (lock);
            auto* tracks = root.createNewChildElement ("COLLECTION");
            for (auto& [path, t] : db)
            {
                auto* e = tracks->createNewChildElement ("T");
                e->setAttribute ("path", path);
                e->setAttribute ("title", t.title);
                if (t.artist.isNotEmpty()) e->setAttribute ("artist", t.artist);
                if (t.album.isNotEmpty()) e->setAttribute ("album", t.album);
                if (t.genre.isNotEmpty()) e->setAttribute ("genre", t.genre);
                if (t.comment.isNotEmpty()) e->setAttribute ("comment", t.comment);
                e->setAttribute ("bpm", t.bpm);
                e->setAttribute ("first", t.firstBeat);
                e->setAttribute ("dur", t.duration);
                e->setAttribute ("key", t.key);
                e->setAttribute ("lufs", t.lufs);
                e->setAttribute ("peak", t.peak);
                e->setAttribute ("energy", t.energy);
                if (t.rating) e->setAttribute ("rating", t.rating);
                if (t.colour) e->setAttribute ("colour", t.colour);
                if (t.playCount) e->setAttribute ("plays", t.playCount);
                e->setAttribute ("added", juce::String (t.added));
                if (t.lastPlayed) e->setAttribute ("played", juce::String (t.lastPlayed));
                e->setAttribute ("analysed", t.analysed);
                e->setAttribute ("col", t.inCollection);
                if (t.gridEdited) e->setAttribute ("gridEdited", true);
                e->setAttribute ("gv", t.gridVersion);
                if (t.rbBpm > 0) { e->setAttribute ("rbBpm", t.rbBpm); e->setAttribute ("rbFirst", t.rbFirst); }
                if (t.rbRaw) e->setAttribute ("rbRaw", true);
                if (t.keyEdited) e->setAttribute ("keyEdited", true);
                if (t.playBpm > 0) e->setAttribute ("playBpm", t.playBpm);
                if (t.hasCues)
                {
                    e->setAttribute ("cue", t.cue);
                    e->setAttribute ("hot", joinDoubles (t.hot.data(), t.hot.size()));
                    e->setAttribute ("mem", joinDoubles (t.mem.data(), t.mem.size()));
                }
                for (auto& n : t.next) e->createNewChildElement ("NEXT")->setAttribute ("path", n);
            }
            auto* pl = root.createNewChildElement ("PLAYLISTS");
            for (auto& l : playlists)
            {
                auto* p = pl->createNewChildElement ("PLAYLIST");
                p->setAttribute ("name", l.name);
                for (auto& s : l.paths) p->createNewChildElement ("T")->setAttribute ("path", s);
            }
            auto* h = root.createNewChildElement ("HISTORY");
            for (auto& s : history)
            {
                auto* p = h->createNewChildElement ("SESSION");
                p->setAttribute ("start", juce::String (s.start));
                for (auto& x : s.paths) p->createNewChildElement ("T")->setAttribute ("path", x);
            }
            auto* r = root.createNewChildElement ("ROOTS");
            for (auto& f : extraRoots) r->createNewChildElement ("R")->setAttribute ("path", f.getFullPathName());
        }
        const auto tmp = dbFile.getSiblingFile ("collection.tmp");
        if (root.writeTo (tmp))
        {
            tmp.moveFileTo (dbFile);
            dbFile.copyFileTo (dbFile.getSiblingFile ("collection.backup.xml"));
        }
        dirty = false;
    }

    void Library::saveNow() { save(); }

    // Reprend l'ancien cache BPM et les cues (versions précédentes)
    void Library::migrateOldFiles()
    {
        const juce::ScopedLock sl (lock);
        if (auto xml = juce::XmlDocument::parse (appDataDir().getChildFile ("cues.xml")))
            for (auto* e : xml->getChildIterator())
            {
                const juce::File f (e->getStringAttribute ("path"));
                if (! f.existsAsFile()) continue;
                auto& t = getOrCreate (f);
                t.inCollection = true;
                t.hasCues = true;
                t.cue = e->getDoubleAttribute ("cue");
                auto hc = juce::StringArray::fromTokens (e->getStringAttribute ("hot"), ",", "");
                for (int i = 0; i < 8 && i < hc.size(); ++i) t.hot[(size_t) i] = hc[i].getDoubleValue();
                for (auto& m : juce::StringArray::fromTokens (e->getStringAttribute ("mem"), ",", ""))
                    if (m.isNotEmpty()) t.mem.push_back (m.getDoubleValue());
                if (e->hasAttribute ("bpm")) { t.bpm = e->getDoubleAttribute ("bpm"); t.firstBeat = e->getDoubleAttribute ("first"); }
            }
        dirty = true;
    }

    LibraryEntry& Library::getOrCreate (const juce::File& f)
    {
        auto& t = db[f.getFullPathName()];
        if (t.file == juce::File())
        {
            t.file = f;
            parseTitleArtist (f, {}, t.title, t.artist);
            t.added = juce::Time::currentTimeMillis();
        }
        return t;
    }

    //==============================================================================
    // Sources
    juce::Array<juce::File> Library::getRoots() const
    {
        juce::Array<juce::File> r;
        r.add (juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        r.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));
        r.add (juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        const juce::ScopedLock sl (lock);
        for (auto& f : extraRoots) r.addIfNotAlreadyThere (f);
        return r;
    }

    void Library::addRoot (const juce::File& f)
    {
        if (! f.isDirectory()) return;
        { const juce::ScopedLock sl (lock); extraRoots.addIfNotAlreadyThere (f); }
        dirty = true;
        changedAsync();
    }

    void Library::removeRoot (const juce::File& f)
    {
        { const juce::ScopedLock sl (lock); extraRoots.removeFirstMatchingValue (f); }
        dirty = true;
        changedAsync();
    }

    std::vector<LibrarySource> Library::getSources() const
    {
        std::vector<LibrarySource> s;
        const juce::ScopedLock sl (lock);
        int n = 0;
        for (auto& [p, t] : db) n += t.inCollection ? 1 : 0;
        s.push_back ({ SourceKind::Collection, "Collection (" + juce::String (n) + ")" });
        s.push_back ({ SourceKind::Suggestions, "Suggestions" });
        for (int i = 0; i < (int) playlists.size(); ++i)
            s.push_back ({ SourceKind::Playlist, playlists[(size_t) i].name + " (" + juce::String (playlists[(size_t) i].paths.size()) + ")", {}, i });
        for (int i = (int) history.size() - 1, k = 0; i >= 0 && k < 12; --i, ++k)
            s.push_back ({ SourceKind::History, L ("Historique ", "History ") + juce::Time (history[(size_t) i].start).formatted ("%d/%m %H:%M"), {}, i });
        juce::Array<juce::File> roots;
        roots.add (juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        roots.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));
        roots.add (juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        for (auto& f : extraRoots) roots.addIfNotAlreadyThere (f);
        for (auto& f : roots) s.push_back ({ SourceKind::Folder, f.getFileName(), f });

        // classements automatiques (seulement les cases non vides)
        const auto genres = smartGenres();
        auto addSmart = [&] (int index, const juce::String& name)
        {
            int c = 0;
            for (auto& [p, t] : db) if (t.inCollection && inSmart (t, index, genres)) ++c;
            if (c > 0) s.push_back ({ SourceKind::Smart, name + " (" + juce::String (c) + ")", {}, index });
        };
        static const char* tempoNames[] = { "< 100 BPM", "100-115 BPM", "115-122 BPM", "122-126 BPM", "126-130 BPM", "130-140 BPM", "> 140 BPM" };
        for (int i = 0; i < 7; ++i) addSmart (SmartTempo + i, L ("Tempo : ", "Tempo: ") + tempoNames[i]);
        for (int n = 1; n <= 12; ++n)
            for (bool minor : { true, false })
            {
                const int k = Keys::fromCamelot (juce::String (n) + (minor ? "A" : "B"));
                addSmart (SmartKey + k, L ("Tonalite : ", "Key: ") + Keys::camelot (k) + "  " + Keys::name (k));
            }
        static const char* energyNames[] = { "Energie : calme (1-3)", "Energie : moyenne (4-6)", "Energie : forte (7-10)" };
        static const char* energyNamesEn[] = { "Energy: low (1-3)", "Energy: medium (4-6)", "Energy: high (7-10)" };
        for (int i = 0; i < 3; ++i) addSmart (SmartEnergy + i, (english() ? energyNamesEn : energyNames)[i]);
        for (int i = 0; i < genres.size(); ++i) addSmart (SmartGenre + i, L ("Genre : ", "Genre: ") + genres[i]);
        return s;
    }

    juce::StringArray Library::smartGenres() const
    {
        std::map<juce::String, int> count;
        for (auto& [p, t] : db) if (t.inCollection && t.genre.trim().isNotEmpty()) ++count[t.genre.trim()];
        juce::StringArray g;
        for (auto& [name, c] : count) g.add (name);
        return g;
    }

    bool Library::inSmart (const LibraryEntry& e, int index, const juce::StringArray& genres)
    {
        if (index >= SmartEnergy) { const int lv = index - SmartEnergy; return e.energy > 0 && (lv == 0 ? e.energy <= 3 : lv == 1 ? (e.energy >= 4 && e.energy <= 6) : e.energy >= 7); }
        if (index >= SmartGenre) return genres[index - SmartGenre].equalsIgnoreCase (e.genre.trim());
        if (index >= SmartTempo)
        {
            static const double lo[] = { 0, 100, 115, 122, 126, 130, 140 }, hi[] = { 100, 115, 122, 126, 130, 140, 1000 };
            const int i = index - SmartTempo;
            return e.refBpm() > 0 && e.refBpm() >= lo[i] && e.refBpm() < hi[i];
        }
        return e.key >= 0 && e.key == index - SmartKey;
    }

    void Library::setSource (const LibrarySource& s)
    {
        juce::StringArray scan;
        if (s.kind == SourceKind::Folder && s.folder.isDirectory())
            for (const auto& entry : juce::RangedDirectoryIterator (s.folder, true, "*", juce::File::findFiles))
            {
                const auto file = entry.getFile();
                if (! isAudioFile (file) || file.getFullPathName().contains ("/.")) continue;   // ignore les dossiers cachés (aperçus NI...)
                scan.add (file.getFullPathName());
                if (scan.size() > 8000) break;
            }
        {
            const juce::ScopedLock sl (lock);
            source = s;
            folderPaths = scan;
            if (s.kind == SourceKind::Playlist || s.kind == SourceKind::History) sortColumn = -1;
            else if (s.kind == SourceKind::Suggestions) { sortColumn = colMatch; sortForwards = false; }
            else if (s.kind == SourceKind::Smart) { sortColumn = s.index >= SmartTempo && s.index < SmartGenre ? colKey : colBpm; sortForwards = true; }
            else if (sortColumn < 0 || sortColumn == colMatch) { sortColumn = colTitle; sortForwards = true; }
            rebuildView();
            cursor = 0;
        }
        wake = true; notify();
        sendChangeMessage();
    }

    void Library::setFolder (const juce::File& f) { setSource ({ SourceKind::Folder, f.getFileName(), f }); }

    juce::StringArray Library::sourcePaths() const
    {
        juce::StringArray p;
        switch (source.kind)
        {
            case SourceKind::Collection:
            case SourceKind::Suggestions:
                for (auto& [path, t] : db) if (t.inCollection) p.add (path);
                break;
            case SourceKind::Playlist:
                if (juce::isPositiveAndBelow (source.index, (int) playlists.size())) p = playlists[(size_t) source.index].paths;
                break;
            case SourceKind::History:
                if (juce::isPositiveAndBelow (source.index, (int) history.size())) p = history[(size_t) source.index].paths;
                break;
            case SourceKind::Folder:
                p = folderPaths;
                break;
            case SourceKind::Smart:
            {
                const auto genres = smartGenres();
                for (auto& [path, t] : db) if (t.inCollection && inSmart (t, source.index, genres)) p.add (path);
                break;
            }
        }
        return p;
    }

    //==============================================================================
    // Vue
    static bool bpmCompatible (double a, double ref, float pct)
    {
        if (a <= 0 || ref <= 0) return false;
        for (double m : { 0.5, 1.0, 2.0 })
            if (std::abs (a * m / ref - 1.0) * 100.0 <= pct) return true;
        return false;
    }

    int Library::matchScore (const LibraryEntry& e) const
    {
        const int rk = refKey.load(); const double rb = refBpm.load();
        if (rb <= 0 || e.refBpm() <= 0) return 0;
        double best = 1e9;
        for (double m : { 0.5, 1.0, 2.0 }) best = std::min (best, std::abs (e.refBpm() * m / rb - 1.0) * 100.0);
        double score = 100.0 - best * 6.0;                      // -6 points par % d'écart de tempo
        if (rk >= 0 && e.key >= 0)
        {
            const int c = Keys::compatibility (rk, e.key);
            score -= c == 0 ? 0 : c == 1 ? 4 : c == 2 ? 15 : 45;
        }
        else score -= 20;
        if (refEnergy > 0 && e.energy > 0)
        {
            const int de = e.energy - refEnergy;
            score -= de >= 0 && de <= 1 ? 0 : std::abs (de) * 5;   // monter un peu l'énergie = parfait
        }
        return juce::jlimit (0, 100, (int) std::round (score));
    }

    void Library::rebuildView()
    {
        auto paths = sourcePaths();
        std::vector<LibraryEntry> list;
        list.reserve ((size_t) paths.size());
        juce::StringArray words;
        words.addTokens (search.toLowerCase(), " ", "\"");
        words.removeEmptyStrings();
        const bool sugg = source.kind == SourceKind::Suggestions;
        const int rk = refKey.load(); const double rb = refBpm.load();
        juce::StringArray playedNow;
        if (juce::isPositiveAndBelow (currentSession, (int) history.size())) playedNow = history[(size_t) currentSession].paths;
        juce::StringArray planned;      // enchaînements prévus après la référence : toujours en tête des suggestions
        if (auto rit = db.find (refFile.getFullPathName()); rit != db.end()) planned = rit->second.next;
        if (sugg) for (auto& p : planned) paths.addIfNotAlreadyThere (p);

        for (auto& p : paths)
        {
            LibraryEntry e;
            auto it = db.find (p);
            if (it != db.end()) e = it->second;
            else { e.file = juce::File (p); parseTitleArtist (e.file, {}, e.title, e.artist); }

            if (! words.isEmpty())
            {
                const auto hay = (e.title + " " + e.artist + " " + e.album + " " + e.genre + " " + e.comment + " "
                                  + Keys::camelot (e.key) + " " + Keys::name (e.key)).toLowerCase();
                bool ok = true;
                for (auto& w : words) if (! hay.contains (w)) { ok = false; break; }
                if (! ok) continue;
            }
            if (sugg && planned.contains (p) && p != refFile.getFullPathName()) { list.push_back (std::move (e)); continue; }
            if (filterColour > 0 && e.colour != filterColour) continue;
            if ((filterKey || sugg) && rk >= 0 && (e.key < 0 || Keys::compatibility (rk, e.key) > (sugg ? 2 : 1))) continue;
            if (filterShift > 0 && ! sugg && rk >= 0
                && (e.key < 0 || (Keys::compatibility (rk, e.key) > 1 && std::abs (Keys::semitoneDiff (e.key, rk)) > filterShift))) continue;
            if ((filterBpm || sugg) && rb > 0 && ! bpmCompatible (e.refBpm(), rb, sugg ? std::max (bpmRange, 8.0f) : bpmRange)) continue;
            if (sugg && (p == refFile.getFullPathName() || playedNow.contains (p))) continue;
            list.push_back (std::move (e));
        }

        if (sortColumn >= 0)
        {
            const int col = sortColumn;
            auto keyOrder = [] (int k) { return k < 0 ? 999 : Keys::camelotNumber (k) * 2 + (Keys::isMinor (k) ? 0 : 1); };
            std::stable_sort (list.begin(), list.end(), [&] (const LibraryEntry& a, const LibraryEntry& b)
            {
                switch (col)
                {
                    case colArtist:   return a.artist.compareIgnoreCase (b.artist) < 0;
                    case colBpm:      return a.refBpm() < b.refBpm();
                    case colDuration: return a.duration < b.duration;
                    case colKey:      return keyOrder (a.key) < keyOrder (b.key);
                    case colEnergy:   return a.energy < b.energy;
                    case colRating:   return a.rating < b.rating;
                    case colColour:   return a.colour < b.colour;
                    case colLufs:     return a.lufs < b.lufs;
                    case colAdded:    return a.added < b.added;
                    case colPlays:    return a.playCount < b.playCount;
                    case colGenre:    return a.genre.compareIgnoreCase (b.genre) < 0;
                    case colAlbum:    return a.album.compareIgnoreCase (b.album) < 0;
                    case colMatch:    return matchScore (a) < matchScore (b);
                    case colShift:
                    {
                        // le plus proche d'abord ; à écart égal, la descente avant la montée
                        // même tonalité, puis harmoniques, puis transpositions les plus courtes (descente avant montée)
                        auto ord = [rk] (int k)
                        {
                            if (k < 0 || rk < 0) return 999;
                            const int s = Keys::semitoneDiff (k, rk);
                            if (s == 0) return 0;
                            if (Keys::compatibility (rk, k) <= 1) return 1;
                            return 2 + std::abs (s) * 2 + (s > 0 ? 1 : 0);
                        };
                        return ord (a.key) < ord (b.key);
                    }
                    default:          return a.title.compareIgnoreCase (b.title) < 0;
                }
            });
            if (! sortForwards) std::reverse (list.begin(), list.end());
        }
        if (sugg && ! planned.isEmpty())
        {
            std::stable_sort (list.begin(), list.end(), [&] (const LibraryEntry& a, const LibraryEntry& b)
            {
                auto r = [&] (const LibraryEntry& e) { const int i = planned.indexOf (e.path()); return i < 0 ? 1 << 20 : i; };
                return r (a) < r (b);
            });
        }
        if (sugg && list.size() > 200) list.resize (200);

        // Enchaînements prévus des morceaux chargés sur les decks : rangés juste sous eux (déplacés, pas copiés ;
        // ajoutés depuis la collection s'ils ne sont pas dans la vue)
        if (source.kind != SourceKind::Suggestions)
            for (int d = 0; d < 2; ++d)
            {
                if (loaded[d] == juce::File()) continue;
                const auto lp = loaded[d].getFullPathName();
                auto lit = db.find (lp);
                if (lit == db.end() || lit->second.next.isEmpty()) continue;
                auto at = std::find_if (list.begin(), list.end(), [&] (const LibraryEntry& e) { return e.path() == lp; });
                if (at == list.end()) continue;
                const auto nx = lit->second.next;
                std::vector<LibraryEntry> group;
                for (int i = 0; i < nx.size(); ++i)
                {
                    if (nx[i] == lp || nx[i] == loaded[1 - d].getFullPathName()) continue;   // déjà sur l'autre deck
                    LibraryEntry e;
                    auto it = std::find_if (list.begin(), list.end(), [&] (const LibraryEntry& x) { return x.path() == nx[i]; });
                    if (it != list.end())
                    {
                        if (it->plannedDeck >= 0) continue;       // déjà rangé sous l'autre deck
                        e = std::move (*it); list.erase (it);
                    }
                    else if (auto dit = db.find (nx[i]); dit != db.end()) e = dit->second;
                    else { e.file = juce::File (nx[i]); parseTitleArtist (e.file, {}, e.title, e.artist); }
                    e.plannedDeck = d; e.plannedRank = i + 1;
                    group.push_back (std::move (e));
                }
                at = std::find_if (list.begin(), list.end(), [&] (const LibraryEntry& e) { return e.path() == lp; });
                if (at != list.end())
                    list.insert (at + 1, std::make_move_iterator (group.begin()), std::make_move_iterator (group.end()));
            }

        // garde le curseur sur le même morceau si possible
        juce::File cur;
        if (juce::isPositiveAndBelow (cursor.load(), (int) entries.size())) cur = entries[(size_t) cursor.load()].file;
        entries = std::move (list);
        int ci = 0;
        for (int i = 0; i < (int) entries.size(); ++i) if (entries[(size_t) i].file == cur) { ci = i; break; }
        cursor = juce::jlimit (0, std::max (0, (int) entries.size() - 1), ci);

        // mêmes critères que run() : un fichier absent ou illisible (failed) n'est jamais repris,
        // il ne doit donc pas compter, sinon le compteur ne retombe jamais à 0 ; chaque morceau une seule fois
        int pending = 0;
        std::set<juce::String> seen;
        auto count = [&] (const LibraryEntry& e)
        {
            const auto p = e.path();
            if (! seen.insert (p).second) return;
            const auto it = db.find (p);
            const LibraryEntry& ref = it != db.end() ? it->second : e;
            if (ref.needsAnalysis() && ! failed.count (p) && ref.file.existsAsFile()) ++pending;
        };
        for (auto& e : entries) count (e);
        for (auto& [p, t] : db) if (t.inCollection) count (t);
        pendingAnalysis = pending;
    }

    LibraryEntry Library::entry (int i) const
    {
        const juce::ScopedLock sl (lock);
        if (juce::isPositiveAndBelow (i, (int) entries.size())) return entries[(size_t) i];
        return {};
    }

    void Library::sortBy (int column, bool fwd)
    {
        { const juce::ScopedLock sl (lock); sortColumn = column; sortForwards = fwd; rebuildView(); }
        sendChangeMessage();
    }

    void Library::setSearch (const juce::String& text)
    {
        { const juce::ScopedLock sl (lock); if (search == text) return; search = text; rebuildView(); }
        sendChangeMessage();
    }

    void Library::setHarmonicFilter (bool on) { { const juce::ScopedLock sl (lock); filterKey = on; if (on) filterShift = 0; rebuildView(); } sendChangeMessage(); }
    void Library::setKeyShiftFilter (int n)
    {
        {
            const juce::ScopedLock sl (lock);
            filterShift = std::max (0, n);
            if (filterShift > 0) { filterKey = false; sortColumn = colShift; sortForwards = true; }
            else if (sortColumn == colShift) { sortColumn = colTitle; sortForwards = true; }
            rebuildView();
        }
        sendChangeMessage();
    }
    juce::String Library::keyMatchCode (const LibraryEntry& e, int& kind) const
    {
        const int rk = refKey.load();
        kind = 4;
        if (e.key < 0 || rk < 0) return {};
        const int s = Keys::semitoneDiff (e.key, rk);
        if (s == 0) { kind = 0; return "="; }
        if (Keys::compatibility (rk, e.key) <= 1) { kind = 1; return "H"; }
        const int a = std::abs (s);
        kind = a <= 2 ? 2 : a <= 4 ? 3 : 4;
        return (s > 0 ? "+" : "") + juce::String (s);
    }

    int Library::keyShiftToReference (const LibraryEntry& e) const
    {
        const int rk = refKey.load();
        return e.key < 0 || rk < 0 ? 99 : Keys::semitoneDiff (e.key, rk);
    }
    void Library::setBpmFilter (bool on)      { { const juce::ScopedLock sl (lock); filterBpm = on; rebuildView(); } sendChangeMessage(); }
    void Library::setColourFilter (int c)     { { const juce::ScopedLock sl (lock); filterColour = c; rebuildView(); } sendChangeMessage(); }

    void Library::setReference (const juce::File& f, int key, double bpm, int energy)
    {
        {
            const juce::ScopedLock sl (lock);
            if (refFile == f && refKey.load() == key && std::abs (refBpm.load() - bpm) < 0.05 && refEnergy == energy) return;
            refFile = f; refKey = key; refBpm = bpm; refEnergy = energy;
            if (filterKey || filterBpm || filterShift > 0 || sortColumn == colShift || source.kind == SourceKind::Suggestions) rebuildView();
        }
        changedAsync();
    }

    void Library::moveCursor (int delta)
    {
        const int n = size();
        if (n == 0) { cursor = 0; return; }
        cursor = juce::jlimit (0, n - 1, cursor.load() + delta);
        triggerAsyncUpdate();
    }

    void Library::handleAsyncUpdate()
    {
        sendChangeMessage();
    }

    //==============================================================================
    // Collection
    void Library::importFiles (const juce::Array<juce::File>& items)
    {
        int added = 0;
        {
            const juce::ScopedLock sl (lock);
            auto addOne = [&] (const juce::File& f)
            {
                if (! isAudioFile (f) || f.getFullPathName().contains ("/.")) return;
                auto& t = getOrCreate (f);
                if (! t.inCollection) { t.inCollection = true; t.added = juce::Time::currentTimeMillis(); ++added; rbFresh.insert (t.path()); }
            };
            rbFresh.clear();
            for (auto& f : items)
            {
                if (f.isDirectory())
                {
                    for (const auto& e : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
                        addOne (e.getFile());
                    extraRoots.addIfNotAlreadyThere (f);
                }
                else addOne (f);
            }
            rebuildView();
        }
        // cues / grilles / tonalités déjà préparées dans Rekordbox
        for (auto& f : items)
            if (f.isDirectory()) lastRekordboxReport = importRekordboxAuto (f);
        { const juce::ScopedLock sl (lock); rbFresh.clear(); }
        dirty = true; wake = true; notify();
        sendChangeMessage();
        juce::ignoreUnused (added);
    }

    void Library::removeFromCollection (const juce::StringArray& paths)
    {
        {
            const juce::ScopedLock sl (lock);
            for (auto& p : paths)
            {
                auto it = db.find (p);
                if (it != db.end()) it->second.inCollection = false;
                for (auto& l : playlists) l.paths.removeString (p);
            }
            rebuildView();
        }
        dirty = true;
        sendChangeMessage();
    }

    bool Library::contains (const juce::File& f) const
    {
        const juce::ScopedLock sl (lock);
        auto it = db.find (f.getFullPathName());
        return it != db.end() && it->second.inCollection;
    }

    int Library::collectionSize() const
    {
        const juce::ScopedLock sl (lock);
        int n = 0;
        for (auto& [p, t] : db) n += t.inCollection ? 1 : 0;
        return n;
    }

    LibraryEntry Library::info (const juce::File& f) const
    {
        const juce::ScopedLock sl (lock);
        auto it = db.find (f.getFullPathName());
        if (it != db.end()) return it->second;
        LibraryEntry e; e.file = f;
        parseTitleArtist (f, {}, e.title, e.artist);
        return e;
    }

    void Library::update (const juce::File& f, std::function<void (LibraryEntry&)> fn)
    {
        {
            const juce::ScopedLock sl (lock);
            fn (getOrCreate (f));
            rebuildView();
        }
        dirty = true;
        changedAsync();
    }

    void Library::addNext (const juce::File& from, const juce::Array<juce::File>& to)
    {
        if (from == juce::File()) return;
        update (from, [&] (LibraryEntry& e)
        {
            for (auto& f : to)
                if (f != from && f != juce::File()) e.next.addIfNotAlreadyThere (f.getFullPathName());
        });
    }

    void Library::removeNext (const juce::File& from, const juce::File& to)
    {
        update (from, [&] (LibraryEntry& e) { e.next.removeString (to.getFullPathName()); });
    }

    void Library::moveNext (const juce::File& from, const juce::File& to, int delta)
    {
        update (from, [&] (LibraryEntry& e)
        {
            const int i = e.next.indexOf (to.getFullPathName());
            const int j = juce::jlimit (0, e.next.size() - 1, i + delta);
            if (i >= 0 && j != i) e.next.move (i, j);
        });
    }

    void Library::setLoadedTracks (const juce::File& a, const juce::File& b)
    {
        {
            const juce::ScopedLock sl (lock);
            if (loaded[0] == a && loaded[1] == b) return;
            loaded[0] = a; loaded[1] = b;
            rebuildView();
        }
        changedAsync();
    }

    juce::StringArray Library::nextOf (const juce::File& from) const
    {
        const juce::ScopedLock sl (lock);
        auto it = db.find (from.getFullPathName());
        return it != db.end() ? it->second.next : juce::StringArray();
    }

    int Library::plannedRank (const juce::File& f) const
    {
        const juce::ScopedLock sl (lock);
        auto it = db.find (refFile.getFullPathName());
        return it != db.end() ? it->second.next.indexOf (f.getFullPathName()) + 1 : 0;
    }

    void Library::reanalyse (const juce::StringArray& paths)
    {
        {
            const juce::ScopedLock sl (lock);
            for (auto& p : paths)
            {
                auto it = db.find (p);
                if (it != db.end()) { it->second.analysed = false; it->second.gridEdited = false; it->second.gridVersion = 0; }
            }
            rebuildView();
        }
        wake = true; notify();
        sendChangeMessage();
    }

    //==============================================================================
    // Grille finale d'une fiche : notre analyse, fusionnée avec la grille Rekordbox s'il y en a une
    void Library::computeGrid (LibraryEntry& e, const OnsetEnvelope& env, double decoderShift)
    {
        if (e.gridEdited) return;
        const auto ours = analyseGrid (env);
        const auto g = e.rbBpm > 0 ? mergeGrid (env, ours, e.rbBpm, e.rbFirst - decoderShift) : ours;
        if (g.bpm <= 0) return;
        const double bar = 4.0 * 60.0 / g.bpm;
        double first = std::fmod (g.firstBeat, bar);
        if (first < 0) first += bar;
        e.bpm = g.bpm;
        e.firstBeat = first;
    }

    // Cues importées de Rekordbox : même recalage que la grille
    void Library::shiftRekordboxTimes (LibraryEntry& e, double decoderShift)
    {
        e.rbRaw = false;
        if (decoderShift == 0.0) return;
        auto sh = [decoderShift] (double t) { return std::max (0.0, t - decoderShift); };
        if (e.hasCues)
        {
            e.cue = sh (e.cue);
            for (auto& h : e.hot) if (h >= 0) h = sh (h);
            for (auto& m : e.mem) m = sh (m);
        }
    }

    void Library::prepareGrid (Track& t)
    {
        if (t.file == juce::File()) return;
        auto e = info (t.file);
        const double shift = decoderOffsetSec (t.file, t.sampleRate);
        const bool analyse = ! e.gridEdited && e.gridVersion < gridAnalysisVersion;
        if (analyse)
        {
            // pas encore analysé au préalable : on le fait maintenant (même algorithme)
            OnsetEnvelope env;
            env.prepare (t.sampleRate);
            const int len = t.audio.getNumSamples();
            std::vector<float> mono (65536);
            const float* l = t.audio.getReadPointer (0);
            const float* r = t.audio.getReadPointer (std::min (1, t.audio.getNumChannels() - 1));
            for (int p = 0; p < len; p += 65536)
            {
                const int n = std::min (65536, len - p);
                for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (l[p + i] + r[p + i]);
                env.push (mono.data(), n);
            }
            env.finish();
            computeGrid (e, env, shift);
        }
        {
            const juce::ScopedLock sl (lock);
            auto& le = getOrCreate (t.file);
            if (le.rbRaw) shiftRekordboxTimes (le, shift);
            if (analyse && ! le.gridEdited && e.bpm > 0) { le.bpm = e.bpm; le.firstBeat = e.firstBeat; }
            if (analyse) le.gridVersion = gridAnalysisVersion;
            if (le.bpm > 0) { t.bpm = le.bpm; t.firstBeat = le.firstBeat; }
            rebuildView();
        }
        dirty = true;
        changedAsync();
        t.computePhrases();
    }

    void Library::trackLoaded (const Track& t)
    {
        {
            const juce::ScopedLock sl (lock);
            auto& e = getOrCreate (t.file);
            if (! e.inCollection) { e.inCollection = true; e.added = juce::Time::currentTimeMillis(); }
            if (e.title.isEmpty() || ! e.analysed) { e.title = t.title; if (t.artist.isNotEmpty()) e.artist = t.artist; }
            if (! e.gridEdited) { e.bpm = t.bpm; e.firstBeat = t.firstBeat; }
            if (! (e.keyEdited && e.key >= 0)) e.key = t.key; e.lufs = t.lufs; e.peak = t.peak; e.energy = t.energy;
            e.duration = t.lengthSeconds();
            e.analysed = true;
            rebuildView();
        }
        dirty = true;
        changedAsync();
    }

    static const juce::int64 appStartMs = juce::Time::currentTimeMillis();   // lancement de PushDJ
    bool LibraryEntry::playedThisRun() const { return lastPlayed >= appStartMs; }

    void Library::markPlayed (const juce::File& f)
    {
        {
            const juce::ScopedLock sl (lock);
            const auto now = juce::Time::currentTimeMillis();
            // nouvelle session d'historique si la dernière date de plus de 6 h
            if (currentSession < 0)
            {
                if (! history.empty() && now - history.back().start < 6LL * 3600 * 1000 && ! history.back().paths.isEmpty()
                    && now - db[history.back().paths[history.back().paths.size() - 1]].lastPlayed < 3LL * 3600 * 1000)
                    currentSession = (int) history.size() - 1;
                else
                {
                    history.push_back ({ now, {} });
                    if (history.size() > 100) history.erase (history.begin());
                    currentSession = (int) history.size() - 1;
                }
            }
            auto& s = history[(size_t) currentSession];
            if (s.paths.isEmpty() || s.paths[s.paths.size() - 1] != f.getFullPathName()) s.paths.add (f.getFullPathName());
            auto& e = getOrCreate (f);
            e.playCount++;
            e.lastPlayed = now;
            e.inCollection = true;
            rebuildView();
        }
        dirty = true;
        changedAsync();
    }

    //==============================================================================
    // Playlists
    juce::StringArray Library::playlistNames() const
    {
        const juce::ScopedLock sl (lock);
        juce::StringArray n;
        for (auto& l : playlists) n.add (l.name);
        return n;
    }

    int Library::createPlaylist (const juce::String& name)
    {
        int i;
        { const juce::ScopedLock sl (lock); playlists.push_back ({ name, {} }); i = (int) playlists.size() - 1; }
        dirty = true; sendChangeMessage();
        return i;
    }

    void Library::renamePlaylist (int i, const juce::String& name)
    {
        { const juce::ScopedLock sl (lock); if (juce::isPositiveAndBelow (i, (int) playlists.size())) playlists[(size_t) i].name = name; }
        dirty = true; sendChangeMessage();
    }

    void Library::deletePlaylist (int i)
    {
        {
            const juce::ScopedLock sl (lock);
            if (! juce::isPositiveAndBelow (i, (int) playlists.size())) return;
            playlists.erase (playlists.begin() + i);
            if (source.kind == SourceKind::Playlist)
            {
                if (source.index == i) source = { SourceKind::Collection, "Collection" };
                else if (source.index > i) source.index--;
            }
            rebuildView();
        }
        dirty = true; sendChangeMessage();
    }

    void Library::addToPlaylist (int i, const juce::Array<juce::File>& files)
    {
        {
            const juce::ScopedLock sl (lock);
            if (! juce::isPositiveAndBelow (i, (int) playlists.size())) return;
            for (auto& f : files)
            {
                if (f.isDirectory())
                {
                    for (const auto& e : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
                        if (isAudioFile (e.getFile()) && ! e.getFile().getFullPathName().contains ("/."))
                        {
                            auto& t = getOrCreate (e.getFile()); t.inCollection = true;
                            playlists[(size_t) i].paths.addIfNotAlreadyThere (e.getFile().getFullPathName());
                        }
                    continue;
                }
                if (! isAudioFile (f)) continue;
                auto& t = getOrCreate (f); t.inCollection = true;
                playlists[(size_t) i].paths.addIfNotAlreadyThere (f.getFullPathName());
            }
            rebuildView();
        }
        dirty = true; wake = true; notify();
        sendChangeMessage();
    }

    void Library::removeFromPlaylist (int i, const juce::StringArray& paths)
    {
        {
            const juce::ScopedLock sl (lock);
            if (! juce::isPositiveAndBelow (i, (int) playlists.size())) return;
            for (auto& p : paths) playlists[(size_t) i].paths.removeString (p);
            rebuildView();
        }
        dirty = true; sendChangeMessage();
    }

    void Library::movePlaylistItems (int i, const juce::StringArray& paths, int insertBefore)
    {
        {
            const juce::ScopedLock sl (lock);
            if (! juce::isPositiveAndBelow (i, (int) playlists.size())) return;
            auto& l = playlists[(size_t) i].paths;
            juce::String anchor = juce::isPositiveAndBelow (insertBefore, l.size()) ? l[insertBefore] : juce::String();
            while (anchor.isNotEmpty() && paths.contains (anchor))
            {
                const int k = l.indexOf (anchor) + 1;
                anchor = k < l.size() ? l[k] : juce::String();
            }
            for (auto& p : paths) l.removeString (p);
            int at = anchor.isEmpty() ? l.size() : l.indexOf (anchor);
            for (auto& p : paths) l.insert (at++, p);
            rebuildView();
        }
        dirty = true; sendChangeMessage();
    }

    juce::StringArray Library::playlistPaths (int i) const
    {
        const juce::ScopedLock sl (lock);
        return juce::isPositiveAndBelow (i, (int) playlists.size()) ? playlists[(size_t) i].paths : juce::StringArray();
    }

    juce::StringArray Library::historyPaths (int i) const
    {
        const juce::ScopedLock sl (lock);
        return juce::isPositiveAndBelow (i, (int) history.size()) ? history[(size_t) i].paths : juce::StringArray();
    }

    //==============================================================================
    // Analyse complète d'un fichier (sans garder l'audio)
    bool Library::analyseFile (const juce::File& f, LibraryEntry& e, bool gridOnly, double& decoderShift)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0) return false;
        const double sr = reader->sampleRate;
        const juce::int64 total = reader->lengthInSamples;
        decoderShift = decoderOffsetSec (f, sr);
        e.duration = (double) total / sr;
        if (! gridOnly)
        {
            juce::String t, a;
            parseTitleArtist (f, reader->metadataValues, t, a);
            e.title = t; if (a.isNotEmpty()) e.artist = a;
            for (auto& k : reader->metadataValues.getAllKeys())
            {
                const auto lk = k.toLowerCase();
                if (e.album.isEmpty() && (lk == "album" || lk == "talb" || lk.endsWith ("album"))) e.album = reader->metadataValues[k];
                if (e.genre.isEmpty() && (lk == "genre" || lk == "tcon" || lk.endsWith ("genre"))) e.genre = reader->metadataValues[k];
            }
        }
        if (total > (juce::int64) (sr * 60 * 30)) return true;   // > 30 min : mix, on ne l'analyse pas

        // Lecture par blocs : enveloppe d'attaques pleine résolution (grille, tout le morceau) et
        // signal décimé pour la tonalité / loudness / énergie
        const int D = sr >= 64000 ? 4 : sr >= 32000 ? 2 : 1;
        const double dsr = sr / D;
        const int dlen = gridOnly ? 0 : (int) (total / D);
        std::vector<float> L ((size_t) dlen), R ((size_t) dlen), M ((size_t) dlen);
        OnsetEnvelope env;
        env.prepare (sr);
        juce::AudioBuffer<float> buf (2, 65536);
        std::vector<float> mono ((size_t) buf.getNumSamples());
        float peak = 0;
        int di = 0;
        for (juce::int64 pos = 0; pos < total && ! threadShouldExit(); pos += buf.getNumSamples())
        {
            const int n = (int) std::min<juce::int64> (buf.getNumSamples(), total - pos);
            reader->read (&buf, 0, n, pos, true, true);
            if (reader->numChannels < 2) buf.copyFrom (1, 0, buf, 0, 0, n);
            const float* l = buf.getReadPointer (0); const float* r = buf.getReadPointer (1);
            peak = std::max ({ peak, buf.getMagnitude (0, 0, n), buf.getMagnitude (1, 0, n) });
            for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (l[i] + r[i]);
            env.push (mono.data(), n);
            for (int i = 0; i + D <= n && di < dlen; i += D, ++di)
            {
                float a = 0, b = 0;
                for (int k = 0; k < D; ++k) { a += l[i + k]; b += r[i + k]; }
                L[(size_t) di] = a / D; R[(size_t) di] = b / D; M[(size_t) di] = 0.5f * (a + b) / D;
            }
        }
        if (threadShouldExit()) return false;
        env.finish();
        computeGrid (e, env, decoderShift);
        if (gridOnly) return true;
        const int len = di;
        e.key = detectKey (M.data(), len, dsr);
        e.lufs = measureLoudness (L.data(), R.data(), len, dsr);
        e.peak = peak;
        e.energy = measureEnergy (M.data(), len, dsr, e.lufs, e.bpm);
        return true;
    }

    void Library::run()
    {
        int sinceSave = 0;
        while (! threadShouldExit())
        {
            juce::File file;
            {
                const juce::ScopedLock sl (lock);
                // priorité : la vue courante, puis le reste de la collection
                for (auto& e : entries)
                    if (e.needsAnalysis()) { auto it = db.find (e.path()); if ((it == db.end() || it->second.needsAnalysis()) && e.file.existsAsFile() && ! failed.count (e.path())) { file = e.file; break; } }
                if (file == juce::File())
                    for (auto& [p, t] : db) if (t.inCollection && t.needsAnalysis() && t.file.existsAsFile() && ! failed.count (p)) { file = t.file; break; }
                analysing = file == juce::File() ? juce::String() : file.getFileNameWithoutExtension();
            }
            if (file == juce::File())
            {
                if (dirty) save();
                wait (1500);
                continue;
            }
            LibraryEntry result;
            {
                const juce::ScopedLock sl (lock);
                auto it = db.find (file.getFullPathName());
                if (it != db.end()) result = it->second;
                else { result.file = file; result.added = juce::Time::currentTimeMillis(); parseTitleArtist (file, {}, result.title, result.artist); }
            }
            // déjà analysé : on ne refait que la grille (nouvelle version) sans toucher au reste de la fiche
            const bool gridOnly = result.analysed;
            double shift = 0;
            const bool ok = file.existsAsFile() && analyseFile (file, result, gridOnly, shift);
            if (threadShouldExit()) break;
            {
                const juce::ScopedLock sl (lock);
                auto& e = getOrCreate (file);
                if (! ok) failed.insert (file.getFullPathName());
                if (ok && e.rbRaw) shiftRekordboxTimes (e, shift);
                if (ok && ! e.gridEdited) { e.bpm = result.bpm; e.firstBeat = result.firstBeat; }
                if (ok) e.gridVersion = gridAnalysisVersion;
                if (gridOnly)
                {
                    rebuildView();
                    analysing.clear();
                }
            }
            if (gridOnly)
            {
                dirty = true;
                if (++sinceSave >= 20) { save(); sinceSave = 0; }
                triggerAsyncUpdate();
                continue;
            }
            {
                const juce::ScopedLock sl (lock);
                auto& e = getOrCreate (file);
                const bool keepGrid = true, keepKey = e.keyEdited && e.key >= 0;
                const int prevKey = e.key;
                const double gb = e.bpm, gf = e.firstBeat;
                const auto title = e.title, artist = e.artist;
                const int rating = e.rating, colour = e.colour;
                const bool col = e.inCollection;
                if (ok)
                {
                    e.duration = result.duration; e.key = keepKey ? prevKey : result.key; e.lufs = result.lufs; e.peak = result.peak; e.energy = result.energy;
                    e.album = result.album; e.genre = result.genre;
                    e.title = result.title.isNotEmpty() ? result.title : title;
                    e.artist = result.artist.isNotEmpty() ? result.artist : artist;
                    e.bpm = keepGrid ? gb : result.bpm; e.firstBeat = keepGrid ? gf : result.firstBeat;
                }
                e.rating = rating; e.colour = colour; e.inCollection = col;
                e.analysed = true;                   // même en cas d'échec : on ne boucle pas dessus
                rebuildView();
                analysing.clear();
            }
            dirty = true;
            if (++sinceSave >= 20) { save(); sinceSave = 0; }
            triggerAsyncUpdate();
        }
    }
}

// Reprise des préparations Rekordbox : export XML de la collection et fichiers d'analyse ANLZ
// (clé USB "PIONEER/USBANLZ" ou analyses locales de rekordbox 6/7).
// Format ANLZ : voir la documentation publique de Deep Symmetry (crate-digger / dysentery).
#include "Library.h"

namespace pushdj
{
    juce::String Library::RekordboxReport::summary() const
    {
        if (sources.isEmpty()) return L ("aucune donnee Rekordbox trouvee (export XML ou cle USB PIONEER)", "no Rekordbox data found (XML export or PIONEER USB stick)");
        juce::String s;
        s << matched << "/" << tracks << L (" morceaux retrouves : ", " tracks matched: ") << hotCues << " hot cues, " << memoryCues << " memory cues, "
          << grids << L (" grilles, ", " beat grids, ") << keys << L (" tonalites", " keys");
        if (playlists > 0) s << ", " << playlists << " playlists";
        s << "  (" << sources.joinIntoString (", ") << ")";
        return s;
    }

    //==============================================================================
    namespace
    {
        // "Am", "F#m", "Ebm", "Db", "8A", "11B" -> Keys
        int parseTonality (juce::String s)
        {
            s = s.trim();
            if (s.isEmpty()) return -1;
            if (juce::CharacterFunctions::isDigit (s[0])) return Keys::fromCamelot (s);
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            int pc = -1;
            const juce::juce_wchar l = juce::CharacterFunctions::toUpperCase (s[0]);
            for (int i = 0; i < 12; ++i) if (names[i][0] == (char) l && names[i][1] == 0) pc = i;
            if (pc < 0) return -1;
            int i = 1;
            if (s.length() > 1 && (s[1] == '#' || s[1] == 0x266F)) { pc = (pc + 1) % 12; i = 2; }
            else if (s.length() > 1 && (s[1] == 'b' || s[1] == 0x266D)) { pc = (pc + 11) % 12; i = 2; }
            const auto rest = s.substring (i).trim().toLowerCase();
            const bool minor = rest.startsWith ("m") && ! rest.startsWith ("maj");
            return minor ? 12 + pc : pc;
        }

        // couleurs de tag Rekordbox -> index 1..8 (rose, rouge, orange, jaune, vert, aqua, bleu, violet)
        int parseColour (const juce::String& hex)
        {
            if (hex.isEmpty()) return -1;
            const auto c = juce::Colour ((juce::uint32) hex.getHexValue64()).withAlpha (1.0f);
            static const juce::uint32 tags[] = { 0xffff007f, 0xffff0000, 0xffffa500, 0xffffff00, 0xff00ff00, 0xff25fde9, 0xff0000ff, 0xff660099 };
            int best = -1; float bestD = 1e9f;
            for (int i = 0; i < 8; ++i)
            {
                const auto t = juce::Colour (tags[i]);
                const float d = std::abs (t.getFloatRed() - c.getFloatRed()) + std::abs (t.getFloatGreen() - c.getFloatGreen()) + std::abs (t.getFloatBlue() - c.getFloatBlue());
                if (d < bestD) { bestD = d; best = i + 1; }
            }
            return bestD < 0.6f ? best : -1;
        }

        juce::uint32 be32 (const juce::uint8* p) { return ((juce::uint32) p[0] << 24) | ((juce::uint32) p[1] << 16) | ((juce::uint32) p[2] << 8) | p[3]; }
        juce::uint16 be16 (const juce::uint8* p) { return (juce::uint16) ((p[0] << 8) | p[1]); }

        // index nom de fichier -> chemin complet (pour retrouver un morceau déplacé)
        bool isRekordboxXml (const juce::File& f)
        {
            juce::FileInputStream in (f);
            if (! in.openedOk()) return false;
            char buf[4096] {};
            const int n = in.read (buf, (int) sizeof (buf) - 1);
            return n > 0 && juce::String::fromUTF8 (buf, n).contains ("DJ_PLAYLISTS");
        }

        void indexFolder (const juce::File& root, std::map<juce::String, juce::String>& byName)
        {
            if (! root.isDirectory()) return;
            for (const auto& e : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles))
            {
                const auto f = e.getFile();
                if (Library::isAudioFile (f) && ! f.getFullPathName().contains ("/.")) byName.emplace (f.getFileName().toLowerCase(), f.getFullPathName());
            }
        }
    }

    //==============================================================================
    bool Library::applyRekordbox (const RbTrack& t, const std::map<juce::String, juce::String>& byName, RekordboxReport& r, juce::String* resolved)
    {
        ++r.tracks;
        juce::File f (t.path);
        if (! f.existsAsFile())
        {
            const auto it = byName.find (juce::File (t.path).getFileName().toLowerCase());
            if (it == byName.end()) return false;
            f = juce::File (it->second);
        }
        ++r.matched;
        if (resolved != nullptr) *resolved = f.getFullPathName();
        auto& e = getOrCreate (f);
        // Morceau nouveau (absent de la collection, ou ajouté par l'import en cours) : fiche Rekordbox complète.
        // Morceau déjà dans la collection : on ne fait que compléter ce qui manque, sans jamais écraser
        // une grille recalée, des cues, une note, une couleur ou une tonalité (chaque import de dossier
        // relit toutes les données Rekordbox trouvées, pas seulement celles du dossier).
        const bool fresh = ! e.inCollection || rbFresh.count (e.path()) > 0;
        if (! e.inCollection) { e.inCollection = true; e.added = juce::Time::currentTimeMillis(); rbFresh.insert (e.path()); }
        if (t.title.isNotEmpty() && (fresh || e.title.isEmpty())) e.title = t.title;
        if (t.artist.isNotEmpty() && (fresh || e.artist.isEmpty())) e.artist = t.artist;
        if (t.album.isNotEmpty() && (fresh || e.album.isEmpty())) e.album = t.album;
        if (t.genre.isNotEmpty() && (fresh || e.genre.isEmpty())) e.genre = t.genre;
        if (t.comment.isNotEmpty() && e.comment.isEmpty()) e.comment = t.comment;
        if (t.rating >= 0 && (fresh || e.rating <= 0)) e.rating = t.rating;
        if (t.colour > 0 && (fresh || e.colour <= 0)) e.colour = t.colour;
        if (t.hasGrid && t.bpm > 0 && (fresh || (! e.gridEdited && e.rbBpm <= 0)))
        {
            // grille Rekordbox : gardée telle quelle (temps Rekordbox), puis recalée sur notre décodage et
            // affinée par l'analyse de fond (voir Library::computeGrid). En attendant : approximation MP3.
            e.rbBpm = t.bpm;
            e.rbFirst = t.firstBeat;
            e.bpm = t.bpm;
            e.firstBeat = t.firstBeat - decoderOffsetSec (f, 44100.0);
            if (e.firstBeat < 0) e.firstBeat += 4.0 * 60.0 / t.bpm;
            e.gridEdited = false;
            e.gridVersion = 0;
            ++r.grids;
        }
        if (t.key >= 0 && (fresh || ! e.keyEdited)) { e.key = t.key; e.keyEdited = true; ++r.keys; }
        int nh = 0;
        for (auto h : t.hot) nh += h >= 0 ? 1 : 0;
        if ((nh > 0 || ! t.mem.empty()) && (fresh || ! e.hasCues))
        {
            e.rbRaw = true;     // cues en temps Rekordbox : recalées à l'analyse
            e.hot = t.hot;
            e.mem = t.mem;
            std::sort (e.mem.begin(), e.mem.end());
            e.cue = ! t.mem.empty() ? e.mem.front() : (t.hot[0] >= 0 ? t.hot[0] : std::max (0.0, t.firstBeat));
            e.hasCues = true;
            r.hotCues += nh;
            r.memoryCues += (int) t.mem.size();
        }
        return true;
    }

    //==============================================================================
    // XML : <DJ_PLAYLISTS><COLLECTION><TRACK ...><TEMPO/><POSITION_MARK/></TRACK></COLLECTION><PLAYLISTS>...</PLAYLISTS>
    Library::RekordboxReport Library::importRekordboxXml (const juce::File& xmlFile, const juce::Array<juce::File>& searchRoots)
    {
        RekordboxReport r;
        auto xml = juce::XmlDocument::parse (xmlFile);
        if (xml == nullptr || ! xml->hasTagName ("DJ_PLAYLISTS")) return r;
        r.sources.add (xmlFile.getFileName());
        std::map<juce::String, juce::String> byName;
        for (auto& root : searchRoots) indexFolder (root, byName);

        std::map<juce::String, juce::String> idToPath;
        struct PendingList { juce::String name; juce::StringArray paths; };
        std::vector<PendingList> lists;
        {
            const juce::ScopedLock sl (lock);
            if (auto* col = xml->getChildByName ("COLLECTION"))
                for (auto* tr : col->getChildWithTagNameIterator ("TRACK"))
                {
                    RbTrack t;
                    auto loc = tr->getStringAttribute ("Location");
                    if (loc.startsWith ("file://localhost")) loc = loc.substring (16);
                    else if (loc.startsWith ("file://")) loc = loc.substring (7);
                    t.path = juce::URL::removeEscapeChars (loc);
                    t.title = tr->getStringAttribute ("Name");
                    t.artist = tr->getStringAttribute ("Artist");
                    t.album = tr->getStringAttribute ("Album");
                    t.genre = tr->getStringAttribute ("Genre");
                    t.comment = tr->getStringAttribute ("Comments");
                    if (tr->hasAttribute ("Rating")) t.rating = juce::jlimit (0, 5, juce::roundToInt (tr->getIntAttribute ("Rating") / 51.0));
                    t.colour = parseColour (tr->getStringAttribute ("Colour"));
                    t.key = parseTonality (tr->getStringAttribute ("Tonality"));
                    t.bpm = tr->getDoubleAttribute ("AverageBpm");
                    if (auto* tempo = tr->getChildByName ("TEMPO"))
                    {
                        const double bpm = tempo->getDoubleAttribute ("Bpm", t.bpm);
                        if (bpm > 0)
                        {
                            const double beat = 60.0 / bpm;
                            const int battito = juce::jlimit (1, 4, tempo->getIntAttribute ("Battito", 1));
                            double down = tempo->getDoubleAttribute ("Inizio") + ((5 - battito) % 4) * beat;   // premier temps 1
                            while (down - 4 * beat >= 0) down -= 4 * beat;
                            t.firstBeat = down;
                            if (t.bpm <= 0) t.bpm = bpm;
                            t.hasGrid = true;
                        }
                    }
                    for (auto* pm : tr->getChildWithTagNameIterator ("POSITION_MARK"))
                    {
                        const int num = pm->getIntAttribute ("Num", -1);
                        const double start = pm->getDoubleAttribute ("Start");
                        if (num >= 0 && num < 8) t.hot[(size_t) num] = start;
                        else if (num < 0) t.mem.push_back (start);
                    }
                    juce::String resolved;
                    if (applyRekordbox (t, byName, r, &resolved)) idToPath[tr->getStringAttribute ("TrackID")] = resolved;
                }

            // playlists (arborescence de NODE ; Type 1 = playlist)
            std::function<void (const juce::XmlElement&, const juce::String&)> walk = [&] (const juce::XmlElement& node, const juce::String& prefix)
            {
                for (auto* n : node.getChildWithTagNameIterator ("NODE"))
                {
                    const auto name = n->getStringAttribute ("Name");
                    if (n->getIntAttribute ("Type") == 1)
                    {
                        PendingList pl { prefix + name, {} };
                        for (auto* t : n->getChildWithTagNameIterator ("TRACK"))
                            if (auto it = idToPath.find (t->getStringAttribute ("Key")); it != idToPath.end()) pl.paths.add (it->second);
                        if (! pl.paths.isEmpty()) lists.push_back (pl);
                    }
                    else walk (*n, name == "ROOT" ? juce::String() : prefix + name + " / ");
                }
            };
            if (auto* pls = xml->getChildByName ("PLAYLISTS")) walk (*pls, {});
            rebuildView();
        }
        for (auto& pl : lists)
        {
            const auto names = playlistNames();
            int idx = names.indexOf ("RB " + pl.name);
            if (idx < 0) idx = createPlaylist ("RB " + pl.name);
            juce::Array<juce::File> files;
            const auto existing = playlistPaths (idx);
            for (auto& p : pl.paths) if (! existing.contains (p)) files.add (juce::File (p));
            if (! files.isEmpty()) addToPlaylist (idx, files);
            ++r.playlists;
        }
        dirty = true;
        sendChangeMessage();
        return r;
    }

    //==============================================================================
    // ANLZ : sections PPTH (chemin), PQTZ (grille), PCOB / PCO2 (cues). Big-endian.
    Library::RekordboxReport Library::importRekordboxAnlz (const juce::File& pioneerDir, const juce::Array<juce::File>& searchRoots)
    {
        RekordboxReport r;
        if (! pioneerDir.isDirectory()) return r;
        std::map<juce::String, juce::String> byName;
        for (auto& root : searchRoots) indexFolder (root, byName);

        // un morceau = ANLZ0000.DAT (+ .EXT, plus complet pour les cues)
        std::map<juce::String, RbTrack> tracks;     // dossier d'analyse -> fiche
        for (const auto& de : juce::RangedDirectoryIterator (pioneerDir, true, "ANLZ0000.*", juce::File::findFiles))
        {
            const auto f = de.getFile();
            if (! (f.hasFileExtension ("DAT") || f.hasFileExtension ("EXT"))) continue;
            juce::MemoryBlock mb;
            if (! f.loadFileAsData (mb) || mb.getSize() < 28) continue;
            const auto* d = static_cast<const juce::uint8*> (mb.getData());
            const size_t size = mb.getSize();
            if (std::memcmp (d, "PMAI", 4) != 0) continue;
            auto& t = tracks[f.getParentDirectory().getFullPathName()];
            const bool ext = f.hasFileExtension ("EXT");
            std::array<double, 8> hot { -1, -1, -1, -1, -1, -1, -1, -1 };
            std::vector<double> mem;
            bool sawCues = false;

            size_t pos = be32 (d + 4);                 // longueur de l'en-tête du fichier
            while (pos + 12 <= size)
            {
                const auto* s = d + pos;
                const juce::uint32 lenHeader = be32 (s + 4), lenTag = be32 (s + 8);
                if (lenTag < 12 || pos + lenTag > size) break;
                if (std::memcmp (s, "PPTH", 4) == 0 && lenTag >= 16)
                {
                    const juce::uint32 lenPath = be32 (s + 12);
                    juce::String p;
                    for (juce::uint32 i = 0; i + 1 < lenPath && 16 + i + 1 < lenTag; i += 2)
                    {
                        const juce::juce_wchar c = be16 (s + 16 + i);
                        if (c == 0) break;
                        p << juce::String::charToString (c);
                    }
                    if (p.isNotEmpty()) t.path = p;
                }
                else if (std::memcmp (s, "PQTZ", 4) == 0 && lenTag >= 24 && ! t.hasGrid)
                {
                    const juce::uint32 n = be32 (s + 20);
                    const auto* b = s + lenHeader;
                    if (n > 0 && lenHeader + n * 8 <= lenTag)
                    {
                        // premier temps 1 de la grille, BPM = moyenne des premiers temps
                        double down = -1, bpmSum = 0; int cnt = 0;
                        for (juce::uint32 i = 0; i < n; ++i)
                        {
                            const int beatNum = be16 (b + i * 8);
                            const double bpm = be16 (b + i * 8 + 2) / 100.0;
                            const double tm = be32 (b + i * 8 + 4) / 1000.0;
                            if (down < 0 && beatNum == 1) down = tm;
                            if (i < 64 && bpm > 0) { bpmSum += bpm; ++cnt; }
                        }
                        if (cnt > 0 && down >= 0)
                        {
                            t.bpm = bpmSum / cnt;
                            const double beat = 60.0 / t.bpm;
                            while (down - 4 * beat >= 0) down -= 4 * beat;
                            t.firstBeat = down;
                            t.hasGrid = true;
                        }
                    }
                }
                else if ((std::memcmp (s, "PCOB", 4) == 0 || std::memcmp (s, "PCO2", 4) == 0) && lenTag > lenHeader)
                {
                    const bool v2 = s[3] == '2';
                    size_t q = pos + lenHeader;
                    while (q + 12 <= pos + lenTag)
                    {
                        const auto* e = d + q;
                        const juce::uint32 elen = be32 (e + 8);
                        if (elen < 12 || q + elen > pos + lenTag) break;
                        if (std::memcmp (e, v2 ? "PCP2" : "PCPT", 4) == 0 && elen >= (v2 ? 28u : 40u))
                        {
                            const juce::uint32 hc = be32 (e + 12);              // 0 = memory cue, 1.. = hot cue A..
                            const double tm = be32 (e + (v2 ? 20 : 32)) / 1000.0;
                            if (hc == 0) mem.push_back (tm);
                            else if (hc <= 8) hot[(size_t) hc - 1] = tm;
                            sawCues = true;
                        }
                        q += elen;
                    }
                }
                pos += lenTag;
            }
            // l'EXT (PCO2) est la source la plus complète ; le DAT complète si l'EXT n'a rien
            if (sawCues && (ext || (t.mem.empty() && std::all_of (t.hot.begin(), t.hot.end(), [] (double h) { return h < 0; }))))
            {
                t.hot = hot;
                t.mem = mem;
            }
        }
        if (tracks.empty()) return r;
        r.sources.add ("ANLZ " + pioneerDir.getFullPathName());

        {
            const juce::ScopedLock sl (lock);
            for (auto& [dir, t] : tracks)
            {
                if (t.path.isEmpty()) continue;
                RbTrack x = t;
                if (! juce::File::isAbsolutePath (x.path) || ! juce::File (x.path).existsAsFile())
                {
                    // chemin sur la clé USB (/Contents/...) : relatif à la racine du volume
                    const auto onVolume = pioneerDir.getParentDirectory().getChildFile (x.path.trimCharactersAtStart ("/"));
                    if (onVolume.existsAsFile()) x.path = onVolume.getFullPathName();
                }
                applyRekordbox (x, byName, r);
            }
            rebuildView();
        }
        dirty = true;
        sendChangeMessage();
        return r;
    }

    //==============================================================================
    Library::RekordboxReport Library::importRekordboxAuto (const juce::File& folder)
    {
        RekordboxReport total;
        juce::Array<juce::File> roots { folder };
        auto merge = [&] (const RekordboxReport& r)
        {
            total.sources.addArray (r.sources);
            total.tracks += r.tracks; total.matched += r.matched; total.hotCues += r.hotCues; total.memoryCues += r.memoryCues;
            total.grids += r.grids; total.keys += r.keys; total.playlists += r.playlists;
        };
        // 1. exports XML dans le dossier (2 niveaux)
        for (const auto& de : juce::RangedDirectoryIterator (folder, true, "*.xml", juce::File::findFiles))
        {
            const auto f = de.getFile();
            if (f.getRelativePathFrom (folder).containsChar ('/') && f.getRelativePathFrom (folder).upToLastOccurrenceOf ("/", false, false).containsChar ('/')) continue;
            if (f.getSize() < 64 || f.getSize() > 400 * 1024 * 1024) continue;
            if (isRekordboxXml (f)) merge (importRekordboxXml (f, roots));
        }
        // 2. dossiers PIONEER : dans le dossier, sur les clés USB, analyses locales de rekordbox
        juce::Array<juce::File> pioneer;
        pioneer.add (folder.getChildFile ("PIONEER"));
        for (const auto& v : juce::RangedDirectoryIterator (juce::File ("/Volumes"), false, "*", juce::File::findDirectories))
            pioneer.add (v.getFile().getChildFile ("PIONEER"));
        pioneer.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Pioneer/rekordbox/share/PIONEER"));
        pioneer.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Pioneer/rekordbox/PIONEER"));
        // copies rapatriées d'un autre ordinateur : <données PushDJ>/Rekordbox*/ (PIONEER/ et exports .xml)
        for (const auto& d : juce::RangedDirectoryIterator (appDataDir(), false, "Rekordbox*", juce::File::findDirectories))
        {
            pioneer.add (d.getFile().getChildFile ("PIONEER"));
            for (const auto& x : juce::RangedDirectoryIterator (d.getFile(), false, "*.xml", juce::File::findFiles))
            {
                if (isRekordboxXml (x.getFile())) merge (importRekordboxXml (x.getFile(), roots));
            }
        }
        for (auto& p : pioneer)
            if (p.getChildFile ("USBANLZ").isDirectory()) merge (importRekordboxAnlz (p.getChildFile ("USBANLZ"), roots));
        return total;
    }
}

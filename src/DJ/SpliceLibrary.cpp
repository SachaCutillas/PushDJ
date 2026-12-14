#include "SpliceLibrary.h"
#include <sqlite3.h>
#include <map>

namespace torna
{
    namespace SpliceLibrary
    {
        static juce::File spliceSupportDir()
        {
            return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("Application Support/com.splice.Splice");
        }

        juce::File soundsFolder()
        {
            // Splice peut être réglé sur un autre dossier : on le déduit des chemins de la base si besoin
            return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Splice/sounds");
        }

        juce::Array<juce::File> databases()
        {
            juce::Array<juce::File> out;
            const auto users = spliceSupportDir().getChildFile ("users");
            if (! users.isDirectory()) return out;
            for (const auto& e : juce::RangedDirectoryIterator (users, true, "sounds.db", juce::File::findFiles))
                if (e.getFile().getParentDirectory().getParentDirectory().getParentDirectory() == users)
                    out.add (e.getFile());
            return out;
        }

        bool isInstalled()
        {
            return soundsFolder().isDirectory() || ! databases().isEmpty()
                   || juce::File ("/Applications/Splice.app").exists();
        }

        juce::Array<juce::File> bundledPacks()
        {
            juce::Array<juce::File> apps;
            for (const auto& e : juce::RangedDirectoryIterator (juce::File ("/Applications"), false, "FL Studio*.app", juce::File::findDirectories))
                apps.add (e.getFile());
            std::sort (apps.begin(), apps.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) > 0; });
            juce::Array<juce::File> out;
            for (auto& app : apps)
            {
                const auto k = app.getChildFile ("Contents/Resources/FL/Data/Patches/Packs/KSHMR Vol. 4");
                if (k.isDirectory()) { out.add (k); break; }       // une seule copie (FL Studio 2025 et 2026 ont la même)
            }
            return out;
        }

        //==============================================================================
        static int keyFrom (juce::String note, bool minor)
        {
            note = note.trim();
            if (note.isEmpty()) return -1;
            static const char* names[] = { "c", "c#", "d", "d#", "e", "f", "f#", "g", "g#", "a", "a#", "b" };
            auto n = note.toLowerCase();
            // bémols -> dièses
            static const std::pair<const char*, const char*> flats[] = { { "db", "c#" }, { "eb", "d#" }, { "gb", "f#" }, { "ab", "g#" }, { "bb", "a#" } };
            for (auto& [f, s] : flats) if (n == f) n = s;
            for (int i = 0; i < 12; ++i)
                if (n == names[i]) return i + (minor ? 12 : 0);
            return -1;
        }

        juce::String categoryFrom (const juce::String& text)
        {
            const auto t = text.toLowerCase();
            auto has = [&] (const char* w) { return t.contains (w); };
            if (has ("fill")) return "fill";
            if (has ("kick") || has ("bassdrum")) return "kick";
            if (has ("clap")) return "clap";
            if (has ("snare") || has ("rim")) return "snare";
            if (has ("hihat") || has ("hi-hat") || has ("hi_hat") || has ("hat") || has ("cymbal") || has ("ride") || has ("crash")) return "hat";
            if (has ("top")) return "top";
            if (has ("perc") || has ("shaker") || has ("tom") || has ("conga") || has ("bongo")) return "perc";
            if (has ("drum") || has ("beat") || has ("groove") || has ("break")) return "drums";
            if (has ("bass") || has ("sub") || has ("808")) return "bass";
            if (has ("vocal") || has ("vox") || has ("voice") || has ("acapella")) return "vocal";
            if (has ("fx") || has ("riser") || has ("impact") || has ("sweep") || has ("transition") || has ("noise") || has ("texture") || has ("downlifter"))
                return "fx";
            return "music";
        }

        LoopSample fromFileName (const juce::File& f)
        {
            LoopSample s;
            s.file = f;
            s.name = f.getFileNameWithoutExtension();
            const auto lower = s.name.toLowerCase();
            auto bpmOf = [] (juce::String w) -> int
            {
                w = w.trim().toLowerCase();
                if (w.endsWith ("bpm")) w = w.dropLastCharacters (3).trim();
                if (! w.containsOnly ("0123456789.") || w.isEmpty() || w.length() > 6) return 0;
                const double v = w.getDoubleValue();
                return v >= 50.0 && v <= 220.0 ? juce::roundToInt (v) : 0;
            };
            auto keyOf = [] (juce::String w) -> int
            {
                // tonalité : "Am", "F#m", "Cmaj", "Dmin", "Gb", "C" (lettre majuscule)
                w = w.trim();
                if (w.isEmpty() || ! juce::String ("ABCDEFG").containsChar (w[0])) return -1;
                juce::String note = w.substring (0, 1), rest = w.substring (1);
                if (rest.startsWithChar ('#') || rest.startsWithChar ('b')) { note += rest.substring (0, 1); rest = rest.substring (1); }
                const auto r = rest.toLowerCase();
                if (r.isEmpty() || r == "maj" || r == "major") return w.length() <= 2 || r.isNotEmpty() ? keyFrom (note, false) : -1;
                if (r == "m" || r == "min" || r == "minor") return keyFrom (note, true);
                return -1;
            };
            // 1) indications sûres : "95BPM" / "126 BPM", ou entre parenthèses "(130, E)", "(Em, 120)", "(E)" (noms KSHMR, packs FL Studio...)
            {
                juce::StringArray words;
                words.addTokens (s.name.replaceCharacters ("-_.,()[]", "        "), " ", "");
                words.removeEmptyStrings();
                for (int i = 0; i < words.size() && s.bpm <= 0; ++i)
                {
                    const auto lw = words[i].toLowerCase();
                    if (lw.endsWith ("bpm") && lw.length() > 3) s.bpm = bpmOf (lw);
                    else if (lw == "bpm" && i > 0) s.bpm = bpmOf (words[i - 1]);
                }
                for (int open = s.name.indexOfChar ('('); open >= 0; open = s.name.indexOfChar (open + 1, '('))
                {
                    const int close = s.name.indexOfChar (open, ')');
                    if (close < 0) break;
                    for (auto& part : juce::StringArray::fromTokens (s.name.substring (open + 1, close), ",;/", ""))
                    {
                        if (s.bpm <= 0) s.bpm = bpmOf (part);
                        if (s.key < 0) s.key = keyOf (part);
                    }
                }
            }
            // 2) sinon, noms "à la Splice" sans espaces ("..._drum_loop_127_Am") : premier nombre plausible. Un nom avec
            //    des espaces ("Kick 82", "Loop 75") porte plutôt un numéro d'ordre : on ne le prend pas pour un tempo.
            juce::StringArray tok;
            tok.addTokens (s.name.replaceCharacters ("-. ()[],", "________"), "_", "");
            tok.removeEmptyStrings();
            if (s.bpm <= 0 && ! s.name.containsChar (' '))
                for (auto& w : tok)
                {
                    auto lw = w.toLowerCase();
                    if (lw.endsWith ("bpm")) lw = lw.dropLastCharacters (3);
                    if (lw.containsOnly ("0123456789") && lw.length() >= 2 && lw.length() <= 3)
                    {
                        const int v = lw.getIntValue();
                        if (v >= 60 && v <= 200) { s.bpm = v; break; }
                    }
                }
            if (s.key < 0)
                for (int i = tok.size(); --i >= 0;)
                    if ((s.key = keyOf (tok[i])) >= 0) break;
            const bool oneShot = lower.contains ("one_shot") || lower.contains ("oneshot") || lower.contains ("one shot") || lower.contains ("one-shot")
                                 || lower.contains ("_hit");
            s.isLoop = ! oneShot && (lower.contains ("loop") || lower.contains ("fill") || s.bpm > 0);
            if (! s.isLoop) s.bpm = 0;
            s.category = categoryFrom (lower);
            // nom de pack : dossier sous ".../packs/<pack>/" (Splice) ou ".../Packs/<pack>/" (FL Studio)
            for (auto p = f.getParentDirectory(); p.getParentDirectory() != p; p = p.getParentDirectory())
                if (p.getParentDirectory().getFileName().equalsIgnoreCase ("packs")) { s.pack = p.getFileName(); break; }
            // catégorie introuvable dans le nom : celle du dossier ("Drums/Snares", "Synths/BASS - Loops"...)
            if (s.category == "music")
                s.category = categoryFrom (f.getParentDirectory().getFileName() + " " + f.getParentDirectory().getParentDirectory().getFileName());
            return s;
        }

        //==============================================================================
        // Lecture d'une copie de la base (l'application Splice peut l'écrire en même temps)
        static void readDatabase (const juce::File& db, std::map<juce::String, LoopSample>& out)
        {
            auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("TornaDAW-splice");
            tmp.createDirectory();
            const auto copy = tmp.getChildFile ("sounds.db");
            copy.deleteFile(); tmp.getChildFile ("sounds.db-wal").deleteFile(); tmp.getChildFile ("sounds.db-shm").deleteFile();
            if (! db.copyFileTo (copy)) return;
            for (auto* ext : { "-wal", "-shm" })
                if (auto side = juce::File (db.getFullPathName() + ext); side.existsAsFile()) side.copyFileTo (juce::File (copy.getFullPathName() + ext));

            sqlite3* h = nullptr;
            if (sqlite3_open_v2 (copy.getFullPathName().toRawUTF8(), &h, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) { if (h) sqlite3_close (h); return; }
            const char* sql =
                "SELECT s.local_path, s.filename, s.audio_key, s.bpm, s.chord_type, s.sample_type, s.tags, p.name "
                "FROM samples s LEFT JOIN packs p ON p.uuid = s.pack_uuid "
                "WHERE s.local_path IS NOT NULL AND s.local_path <> ''";
            sqlite3_stmt* st = nullptr;
            if (sqlite3_prepare_v2 (h, sql, -1, &st, nullptr) == SQLITE_OK)
            {
                auto text = [st] (int c) { auto* p = sqlite3_column_text (st, c); return p != nullptr ? juce::String::fromUTF8 ((const char*) p) : juce::String(); };
                while (sqlite3_step (st) == SQLITE_ROW)
                {
                    const juce::File f (text (0));
                    if (! f.existsAsFile()) continue;
                    auto s = fromFileName (f);          // valeurs par défaut (nom de fichier), remplacées par Splice
                    s.fromSplice = true;
                    s.tags = text (6);
                    const auto type = text (5).toLowerCase();
                    if (type == "loop") s.isLoop = true;
                    else if (type == "oneshot") s.isLoop = false;
                    const int bpm = sqlite3_column_int (st, 3);
                    if (s.isLoop && bpm > 0) s.bpm = bpm;
                    if (! s.isLoop) s.bpm = 0;
                    const int k = keyFrom (text (2), text (4).toLowerCase() == "minor");
                    if (k >= 0) s.key = k;
                    if (text (7).isNotEmpty()) s.pack = text (7);
                    // catégorie : tags Splice d'abord (plus fiables), sinon nom de fichier
                    if (s.tags.isNotEmpty())
                    {
                        const auto c = categoryFrom (s.tags.replace ("drums", "", true) + " " + s.name);
                        s.category = c != "music" ? c : categoryFrom (s.tags);
                    }
                    out[f.getFullPathName()] = std::move (s);
                }
                sqlite3_finalize (st);
            }
            sqlite3_close (h);
            copy.deleteFile();
        }

        std::vector<LoopSample> scan (const juce::Array<juce::File>& extraFolders)
        {
            std::map<juce::String, LoopSample> found;
            for (auto& db : databases()) readDatabase (db, found);
            juce::Array<juce::File> folders { soundsFolder() };
            folders.addArray (extraFolders);
            for (auto& dir : folders)
            {
                if (! dir.isDirectory()) continue;
                for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg", juce::File::findFiles))
                {
                    const auto p = e.getFile().getFullPathName();
                    if (found.count (p) == 0) found[p] = fromFileName (e.getFile());
                }
            }
            std::vector<LoopSample> out;
            out.reserve (found.size());
            for (auto& [p, s] : found) out.push_back (std::move (s));
            std::sort (out.begin(), out.end(), [] (const LoopSample& a, const LoopSample& b)
            {
                if (a.isLoop != b.isLoop) return a.isLoop;
                if (a.category != b.category) return a.category < b.category;
                return a.name.compareIgnoreCase (b.name) < 0;
            });
            return out;
        }
    }
}

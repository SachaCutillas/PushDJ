#include "StreamFetch.h"

namespace pushdj
{
    namespace
    {
        const char* const sep = "|~|";
        juce::String toolPath()
        {
            return "/opt/homebrew/bin:/usr/local/bin:" + juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                       .getChildFile (".local/bin").getFullPathName() + ":/usr/bin:/bin:/usr/sbin:/sbin";
        }

        juce::StringArray splitFields (const juce::String& line)
        {
            juce::StringArray parts;
            int start = 0;
            for (;;)
            {
                const int i = line.indexOf (start, sep);
                parts.add (line.substring (start, i < 0 ? line.length() : i));
                if (i < 0) break;
                start = i + 3;
            }
            return parts;
        }

        // Lance un outil en ligne de commande (PATH complet : une app lancée du Finder n'a pas celui du terminal).
        // onLine reçoit chaque ligne (stdout + stderr). Renvoie le code de sortie, -1 si non lancé, -2 si annulé.
        int runTool (const juce::File& tool, const juce::StringArray& toolArgs, std::atomic<bool>& cancel,
                     const std::function<void (const juce::String&)>& onLine, juce::String& output)
        {
            juce::StringArray args { "/usr/bin/env", "PATH=" + toolPath(), tool.getFullPathName() };
            args.addArray (toolArgs);
            juce::ChildProcess p;
            if (! p.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr)) return -1;
            juce::MemoryBlock line;
            char c = 0;
            // lecture octet par octet : la progression arrive ligne par ligne (fread bloque jusqu'à remplir le tampon)
            while (p.readProcessOutput (&c, 1) == 1)
            {
                if (cancel.load()) { p.kill(); return -2; }
                if (c == '\n' || c == '\r')
                {
                    if (line.getSize() > 0)
                    {
                        const auto s = juce::String::fromUTF8 (static_cast<const char*> (line.getData()), (int) line.getSize());
                        output << s << "\n";
                        if (onLine) onLine (s);
                        line.reset();
                    }
                }
                else line.append (&c, 1);
            }
            if (line.getSize() > 0)
            {
                const auto s = juce::String::fromUTF8 (static_cast<const char*> (line.getData()), (int) line.getSize());
                output << s << "\n";
                if (onLine) onLine (s);
            }
            if (cancel.load()) return -2;
            p.waitForProcessToFinish (5000);
            return (int) p.getExitCode();
        }

        // Dernière ligne d'erreur lisible de yt-dlp
        juce::String lastError (const juce::String& output)
        {
            if (output.contains ("DRM")) return L ("morceau protege (DRM) : la plateforme ne le laisse pas telecharger, essayez une autre version", "protected track (DRM): the platform won't allow the download, try another version");
            if (output.containsIgnoreCase ("Private video") || output.containsIgnoreCase ("unavailable")) return L ("morceau indisponible (prive ou supprime)", "track unavailable (private or removed)");
            juce::StringArray lines;
            lines.addLines (output);
            for (int i = lines.size(); --i >= 0;)
                if (lines[i].startsWith ("ERROR")) return lines[i].fromFirstOccurrenceOf (":", false, false).trim().substring (0, 160);
            for (int i = lines.size(); --i >= 0;)
                if (lines[i].trim().isNotEmpty()) return lines[i].trim().substring (0, 160);
            return L ("erreur inconnue", "unknown error");
        }

        bool readableAudio (const juce::File& f) { return f.hasFileExtension ("m4a;mp3;wav;aif;aiff;flac;aac;caf"); }
    }

    //==============================================================================
    juce::String StreamHit::displayName() const
    {
        // "(Official Video)", "[Lyrics]", "(Audio)"... : retirés du titre
        static const char* noise[] = { "official", "lyric", "audio", "video", "visuali", "clip", " hd", "4k", "hq", "explicit" };
        juce::String t = title.trim();
        for (int guard = 0; guard < 8; ++guard)
        {
            bool removed = false;
            for (auto [open, close] : { std::pair<char, char> { '(', ')' }, std::pair<char, char> { '[', ']' } })
            {
                const int a = t.lastIndexOfChar ((juce::juce_wchar) open);
                if (a < 0) continue;
                const int b = t.indexOfChar (a, (juce::juce_wchar) close);
                if (b < 0) continue;
                const auto inside = " " + t.substring (a + 1, b).toLowerCase();
                for (auto* n : noise)
                    if (inside.contains (n)) { t = (t.substring (0, a) + t.substring (b + 1)).trim(); removed = true; break; }
                if (removed) break;
            }
            if (! removed) break;
        }
        auto up = uploader.trim();
        if (up.endsWithIgnoreCase (" - Topic")) up = up.dropLastCharacters (8).trim();
        if (up.endsWithIgnoreCase ("VEVO")) up = up.dropLastCharacters (4).trim();
        if (! t.contains (" - ") && up.isNotEmpty()) t = up + " - " + t;
        if (t.isEmpty()) t = id;
        return juce::File::createLegalFileName (t).substring (0, 140).trim();
    }

    //==============================================================================
    StreamFetcher::StreamFetcher() = default;

    StreamFetcher::~StreamFetcher()
    {
        *alive = false;
        cancelFlag = true;
        pool.removeAllJobs (true, 8000);
    }

    juce::File StreamFetcher::findTool (const juce::String& name)
    {
        for (auto& dir : juce::StringArray::fromTokens (toolPath(), ":", {}))
        {
            const auto f = juce::File (dir).getChildFile (name);
            if (f.existsAsFile()) return f;
        }
        return {};
    }

    juce::File StreamFetcher::downloadsDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("PushDJ Streams");
        d.createDirectory();
        return d;
    }

    juce::File StreamFetcher::existingFile (const StreamHit& hit)
    {
        const auto name = hit.displayName();
        for (auto& f : downloadsDir().findChildFiles (juce::File::findFiles, false))
            if (f.getFileNameWithoutExtension() == name && readableAudio (f)) return f;
        return {};
    }

    void StreamFetcher::post (std::function<void()> fn)
    {
        juce::MessageManager::callAsync ([a = alive, fn = std::move (fn)] { if (a->load()) fn(); });
    }

    void StreamFetcher::cancel() { cancelFlag = true; }

    void StreamFetcher::search (Site site, const juce::String& query, std::function<void (std::vector<StreamHit>, juce::String)> done)
    {
        const auto tool = findTool ("yt-dlp");
        if (! tool.existsAsFile()) { done ({}, L ("yt-dlp introuvable : dans le Terminal, tapez  brew install yt-dlp ffmpeg", "yt-dlp not found: in Terminal, type  brew install yt-dlp ffmpeg")); return; }
        cancelFlag = false;
        ++busy;
        const juce::String target = (site == Site::YouTube ? "ytsearch12:" : "scsearch12:") + query.trim();
        pool.addJob ([this, tool, target, done]
        {
            juce::String out;
            std::vector<StreamHit> hits;
            const int code = runTool (tool, { "--ignore-config", "--no-warnings", "--flat-playlist",
                                              "--print", juce::String ("%(id)s") + sep + "%(title|)s" + sep + "%(channel,uploader|)s" + sep
                                                         + "%(duration|0)s" + sep + "%(webpage_url,url|)s",
                                              target },
                                      cancelFlag, [&hits] (const juce::String& line)
            {
                const auto f = splitFields (line);
                if (f.size() < 5 || f[4].isEmpty()) return;
                StreamHit h;
                h.id = f[0]; h.title = f[1]; h.uploader = f[2];
                h.duration = f[3].getDoubleValue();
                h.url = f[4];
                if (h.title.isEmpty()) h.title = h.url.fromLastOccurrenceOf ("/", false, false).replaceCharacter ('-', ' ');
                hits.push_back (h);
            }, out);
            juce::String err;
            if (code == -2) err = L ("Recherche annulee", "Search cancelled");
            else if (code == -1) err = L ("Impossible de lancer yt-dlp", "Cannot launch yt-dlp");
            else if (hits.empty()) err = code != 0 ? lastError (out) : L ("Aucun resultat", "No results");
            post ([this, hits, err, done] { --busy; done (hits, err); });
        });
    }

    void StreamFetcher::download (const StreamHit& hit, std::function<void (float)> progress, std::function<void (juce::File, juce::String)> done)
    {
        if (auto f = existingFile (hit); f.existsAsFile()) { done (f, {}); return; }   // déjà téléchargé
        const auto tool = findTool ("yt-dlp");
        if (! tool.existsAsFile()) { done ({}, L ("yt-dlp introuvable : dans le Terminal, tapez  brew install yt-dlp ffmpeg", "yt-dlp not found: in Terminal, type  brew install yt-dlp ffmpeg")); return; }
        cancelFlag = false;
        ++busy;
        pool.addJob ([this, tool, hit, progress, done]
        {
            const auto dir = downloadsDir();
            const auto tmp = dir.getChildFile (".download");
            tmp.createDirectory();
            juce::String out;
            juce::File got;
            float lastP = -1.0f;
            const int code = runTool (tool, { "--ignore-config", "--no-warnings", "--no-playlist", "--newline", "--progress", "--no-mtime",
                                              "-f", "bestaudio[ext=m4a]/bestaudio[ext=mp3]/bestaudio",
                                              "-o", tmp.getChildFile ("%(id)s.%(ext)s").getFullPathName(),
                                              "--print", "after_move:filepath",
                                              hit.url },
                                      cancelFlag, [&] (const juce::String& line)
            {
                // "[download]  42.3% of 3.45MiB at 1.2MiB/s ETA 00:02"
                if (line.startsWith ("[download]") && line.contains ("%"))
                {
                    const float p = line.upToFirstOccurrenceOf ("%", false, false).fromLastOccurrenceOf (" ", false, false).getFloatValue() / 100.0f;
                    if (p - lastP >= 0.01f || p >= 1.0f)
                    {
                        lastP = p;
                        post ([progress, p] { if (progress) progress (juce::jlimit (0.0f, 1.0f, p) * 0.95f); });
                    }
                }
                else if (juce::File::isAbsolutePath (line.trim()) && juce::File (line.trim()).existsAsFile()) got = juce::File (line.trim());
            }, out);

            juce::String err;
            juce::File result;
            if (code == -2) err = L ("Telechargement annule", "Download cancelled");
            else if (code == -1) err = L ("Impossible de lancer yt-dlp", "Cannot launch yt-dlp");
            else if (! got.existsAsFile()) err = lastError (out);
            else
            {
                // Format que macOS ne lit pas (Opus / WebM) : conversion WAV avec ffmpeg
                if (! readableAudio (got))
                {
                    const auto ffmpeg = findTool ("ffmpeg");
                    if (! ffmpeg.existsAsFile()) err = "Format " + got.getFileExtension() + L (" : installez ffmpeg (brew install ffmpeg)", ": install ffmpeg (brew install ffmpeg)");
                    else
                    {
                        const auto wav = got.withFileExtension ("wav");
                        juce::String o2;
                        const int c2 = runTool (ffmpeg, { "-y", "-loglevel", "error", "-i", got.getFullPathName(), "-c:a", "pcm_s16le", wav.getFullPathName() },
                                                cancelFlag, {}, o2);
                        got.deleteFile();
                        if (c2 != 0 || ! wav.existsAsFile()) err = L ("Conversion ffmpeg impossible", "ffmpeg conversion failed");
                        else got = wav;
                    }
                }
                if (err.isEmpty())
                {
                    auto dest = dir.getChildFile (hit.displayName() + got.getFileExtension());
                    if (dest.exists()) dest = dest.getNonexistentSibling();
                    result = got.moveFileTo (dest) ? dest : got;
                }
            }
            post ([this, result, err, done] { --busy; done (result, err); });
        });
    }
}

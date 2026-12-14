// Vérification des grilles (développement) : PUSHDJ_GRID_TEST=<rekordbox.xml> [PUSHDJ_GRID_LIMIT=n]
// Pour chaque morceau qui a une grille Rekordbox : décodage comme dans l'application, analyse PushDJ,
// et mesure de l'écart entre les attaques réelles et la grille Rekordbox (et la nôtre).
#include "../DJ/BeatGrid.h"
#include "../DJ/DJEngine.h"
#include "../DJ/Library.h"

namespace pushdj
{
    namespace
    {
        struct RbTrack { juce::File file; juce::String kind; double bpm = 0, down = 0; };

        bool hasLameHeader (const juce::File& f)
        {
            juce::FileInputStream in (f);
            if (! in.openedOk()) return false;
            juce::MemoryBlock mb;
            in.readIntoMemoryBlock (mb, 64 * 1024);
            const auto s = juce::String::fromUTF8 ((const char*) mb.getData(), (int) mb.getSize());
            const char* d = (const char*) mb.getData();
            for (size_t i = 0; i + 4 < mb.getSize(); ++i)
                if ((d[i] == 'X' && d[i + 1] == 'i' && d[i + 2] == 'n' && d[i + 3] == 'g') || (d[i] == 'I' && d[i + 1] == 'n' && d[i + 2] == 'f' && d[i + 3] == 'o'))
                    return true;
            juce::ignoreUnused (s);
            return false;
        }
    }

    int runGridTest()
    {
        auto xmlPath = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_GRID_TEST", {});
        if (xmlPath.isEmpty()) return -1;
        const int limit = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_GRID_LIMIT", "100000").getIntValue();
        if (xmlPath == "synth")
        {
            // kick synthétique : 128 BPM, premier temps à 0,300 s, charleys sur les contretemps
            for (double bpm : { 128.0, 174.0, 92.5 })
            {
                const double sr = 44100.0, P = 60.0 / bpm, t0 = 0.300;
                const int n = (int) (sr * 180);
                std::vector<float> x ((size_t) n, 0.0f);
                juce::Random rnd (1);
                for (int k = 0; t0 + k * P < 180.0; ++k)
                {
                    const int a = (int) ((t0 + k * P) * sr);
                    for (int i = 0; i < 4000 && a + i < n; ++i)
                        x[(size_t) (a + i)] += 0.8f * std::sin (2.0 * juce::MathConstants<double>::pi * (55.0 + 100.0 * std::exp (-i / 300.0)) * i / sr) * (float) std::exp (-i / 2500.0);
                    const int h = (int) ((t0 + (k + 0.5) * P) * sr);
                    for (int i = 0; i < 1500 && h + i < n; ++i) x[(size_t) (h + i)] += 0.3f * (rnd.nextFloat() * 2 - 1) * (float) std::exp (-i / 300.0);
                }
                OnsetEnvelope env; env.prepare (sr);
                env.push (x.data(), n); env.finish();
                const auto g = analyseGrid (env);
                const auto c = checkGrid (env, bpm, t0);
                std::printf ("synth %.2f : attaque grosse caisse %.4f (attendu %.4f mod %.4f)\n", bpm, kickAttackTime (env, bpm, t0, 0.1), t0, P);
                std::printf ("synth %.2f : trouve %.3f BPM, temps 1 %.4f s (attendu %.4f mod %.4f) conf %.2f jitter %.1f ms | check offset %+.1f ms spread %.1f drift %+.1f\n",
                             bpm, g.bpm, g.firstBeat, t0, 4 * P, g.confidence, g.jitterMs, c.offsetMs, c.spreadMs, c.driftMs);
            }
            return 0;
        }
        if (xmlPath.startsWith ("file:"))
        {
            // un fichier : notre analyse + vérification d'un tempo donné (PUSHDJ_GRID_BPM)
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            const juce::File f (xmlPath.substring (5));
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
            if (rd == nullptr) { std::printf ("illisible\n"); return 1; }
            const int n = (int) rd->lengthInSamples;
            juce::AudioBuffer<float> buf (2, n);
            rd->read (&buf, 0, n, 0, true, true);
            std::vector<float> mono ((size_t) n);
            for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (buf.getSample (0, i) + buf.getSample (rd->numChannels > 1 ? 1 : 0, i));
            OnsetEnvelope env;
            const auto g = analyseGrid (mono.data(), n, rd->sampleRate, &env);
            std::printf ("%s : %.4f BPM first %.4f conf %.2f jitter %.1f\n", f.getFileName().toRawUTF8(), g.bpm, g.firstBeat, g.confidence, g.jitterMs);
            for (auto b : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_GRID_BPM", {}), ",", ""))
            {
                const double bpm = b.getDoubleValue();
                if (bpm <= 0) continue;
                const auto c = checkGrid (env, bpm, g.firstBeat);
                std::printf ("  %.4f : offset %+.1f ms spread %.1f drift %+.1f strength %.3f\n", bpm, c.offsetMs, c.spreadMs, c.driftMs, c.strength);
            }
            return 0;
        }
        if (xmlPath.startsWith ("img:") || xmlPath.startsWith ("imgm:"))
        {
            const bool merged = xmlPath.startsWith ("imgm:");
            if (merged) xmlPath = xmlPath.fromFirstOccurrenceOf (":", false, false);
            else xmlPath = xmlPath.substring (4);
            // image de contrôle : forme d'onde zoomée (graves en orange, tout en gris) + grille, à plusieurs endroits
            // PUSHDJ_GRID_TEST="img:<fichier>|<bpm>|<premier temps>|<sortie.png>"
            const auto parts = juce::StringArray::fromTokens (xmlPath, "|", "");
            if (parts.size() < 4) return 1;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (parts[0])));
            if (rd == nullptr) return 1;
            const double sr = rd->sampleRate;
            double bpm = parts[1].getDoubleValue(), first = parts[2].getDoubleValue();
            const int n = (int) std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (sr * 60 * 12));
            juce::AudioBuffer<float> buf (2, n);
            rd->read (&buf, 0, n, 0, true, true);
            if (merged)
            {
                std::vector<float> m ((size_t) n);
                for (int i = 0; i < n; ++i) m[(size_t) i] = 0.5f * (buf.getSample (0, i) + buf.getSample (rd->numChannels > 1 ? 1 : 0, i));
                OnsetEnvelope env;
                const auto ours = analyseGrid (m.data(), n, sr, &env);
                const double shift = decoderOffsetSec (juce::File (parts[0]), sr);
                const auto g = bpm > 0 ? mergeGrid (env, ours, bpm, first - shift) : ours;
                std::printf ("ours %.3f %.4f | rekordbox %.3f %.4f | final %.3f %.4f (decalage %+.1f ms)\n", ours.bpm, ours.firstBeat, bpm, first, g.bpm, g.firstBeat,
                             std::remainder (g.firstBeat - first, 60.0 / g.bpm) * 1000.0);
                bpm = g.bpm; first = g.firstBeat;
            }
            const double P = 60.0 / bpm;
            std::vector<float> mono ((size_t) n), low ((size_t) n);
            juce::dsp::IIR::Filter<float> f1 (juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, 150.0)), f2 (juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, 150.0));
            for (int i = 0; i < n; ++i)
            {
                mono[(size_t) i] = 0.5f * (buf.getSample (0, i) + buf.getSample (rd->numChannels > 1 ? 1 : 0, i));
                low[(size_t) i] = f2.processSample (f1.processSample (mono[(size_t) i]));
            }
            const int rows = 6, W = 1600, H = 150;
            juce::Image img (juce::Image::RGB, W, rows * H, true);
            juce::Graphics g (img);
            g.fillAll (juce::Colours::black);
            const double len = n / sr, span = 4.0 * P;
            for (int r = 0; r < rows; ++r)
            {
                double t0 = len * (r + 0.5) / (rows + 0.5);
                t0 = first + std::floor ((t0 - first) / (4 * P)) * 4 * P - 0.5 * P;   // une mesure, un demi-temps avant
                const int y0 = r * H, cy = y0 + H / 2;
                for (int x = 0; x < W; ++x)
                {
                    const int a = (int) ((t0 + span * x / W) * sr), b = (int) ((t0 + span * (x + 1) / W) * sr);
                    float mn = 0, mx = 0, lm = 0;
                    for (int i = std::max (0, a); i < std::min (n, b); ++i) { mn = std::min (mn, mono[(size_t) i]); mx = std::max (mx, mono[(size_t) i]); lm = std::max (lm, std::abs (low[(size_t) i])); }
                    g.setColour (juce::Colour (0xff707070)); g.drawVerticalLine (x, (float) (cy - mx * H * 0.45f), (float) (cy - mn * H * 0.45f));
                    g.setColour (juce::Colour (0xffff9020)); g.drawVerticalLine (x, (float) (cy - lm * H * 0.45f), (float) (cy + lm * H * 0.45f));
                }
                for (int k = -1; k < 6; ++k)
                {
                    const double tb = first + (std::floor ((t0 - first) / P) + k) * P;
                    const int x = (int) ((tb - t0) / span * W);
                    if (x < 0 || x >= W) continue;
                    const long idx = std::lround ((tb - first) / P);
                    g.setColour (((idx % 4) + 4) % 4 == 0 ? juce::Colours::red : juce::Colours::cyan);
                    g.drawVerticalLine (x, (float) y0, (float) (y0 + H));
                }
                g.setColour (juce::Colours::white); g.setFont (12.0f);
                g.drawText (juce::String (t0, 2) + " s", 4, y0 + 2, 100, 14, juce::Justification::left);
                g.setColour (juce::Colour (0xff303030)); g.drawHorizontalLine (y0 + H - 1, 0.0f, (float) W);
            }
            juce::File out (parts[3]);
            out.deleteFile();
            juce::FileOutputStream os (out);
            juce::PNGImageFormat().writeImageToStream (img, os);
            return 0;
        }
        if (xmlPath.startsWith ("check:"))
        {
            // contrôle des grilles enregistrées d'une collection : écart des attaques mesurées, par tranches de 30 s
            auto col = juce::XmlDocument::parse (juce::File (xmlPath.substring (6)));
            if (col == nullptr) { std::printf ("collection illisible\n"); return 1; }
            struct E { juce::File f; double bpm, first; };
            std::vector<E> es;
            if (auto* c = col->getChildByName ("COLLECTION"))
                for (auto* t : c->getChildIterator())
                    if (t->getDoubleAttribute ("bpm") > 0 && juce::File (t->getStringAttribute ("path")).existsAsFile())
                        es.push_back ({ juce::File (t->getStringAttribute ("path")), t->getDoubleAttribute ("bpm"), t->getDoubleAttribute ("first") });
            std::printf ("bpm;first;offsetMs;spreadMs;driftMs;strength;segMinMs;segMaxMs;segBad;segs;durS;file\n");
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            juce::CriticalSection outLock;
            juce::ThreadPool pool (std::max (2, juce::SystemStats::getNumCpus() - 2));
            for (auto& e : es)
                pool.addJob ([&fm, &outLock, e]
                {
                    std::unique_ptr<juce::AudioFormatReader> rd;
                    { const juce::ScopedLock sl (outLock); rd.reset (fm.createReaderFor (e.f)); }
                    if (rd == nullptr) return;
                    const double sr = rd->sampleRate;
                    const auto total = std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (sr * 60 * 70));
                    OnsetEnvelope env; env.prepare (sr);
                    juce::AudioBuffer<float> buf (2, 65536);
                    std::vector<float> mono (65536);
                    for (juce::int64 p = 0; p < total; p += 65536)
                    {
                        const int n = (int) std::min<juce::int64> (65536, total - p);
                        rd->read (&buf, 0, n, p, true, true);
                        if (rd->numChannels < 2) buf.copyFrom (1, 0, buf, 0, 0, n);
                        for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (buf.getSample (0, i) + buf.getSample (1, i));
                        env.push (mono.data(), n);
                    }
                    env.finish();
                    const auto c = checkGrid (env, e.bpm, e.first);
                    const auto segs = checkGridSegments (env, e.bpm, e.first, 30.0);
                    double mn = 1e9, mx = -1e9; int bad = 0, cnt = 0;
                    for (auto& s : segs) { if (s.strength < 0.15f) continue; ++cnt; mn = std::min (mn, s.offsetMs); mx = std::max (mx, s.offsetMs); if (std::abs (s.offsetMs) > 20.0) ++bad; }
                    const juce::ScopedLock sl (outLock);
                    std::printf ("%.3f;%.4f;%+.1f;%.1f;%+.1f;%.3f;%+.1f;%+.1f;%d;%d;%.0f;%s\n", e.bpm, e.first, c.offsetMs, c.spreadMs, c.driftMs, c.strength,
                                 cnt ? mn : 0.0, cnt ? mx : 0.0, bad, cnt, total / sr, e.f.getFileName().toRawUTF8());
                    std::fflush (stdout);
                });
            while (pool.getNumJobs() > 0) juce::Thread::sleep (200);
            return 0;
        }
        if (xmlPath == "library")
        {
            // analyse de fond d'une collection (PUSHDJ_LIBRARY_DIR = copie) jusqu'au bout
            if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIBRARY_DIR", {}).isEmpty()) { std::printf ("PUSHDJ_LIBRARY_DIR manquant\n"); return 1; }
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            {
                Library lib (fm);
                int idle = 0;
                for (int i = 0; ; ++i)
                {
                    juce::Thread::sleep (2000);
                    const int p = lib.pendingAnalysis.load();
                    if (i % 15 == 0) std::printf ("%.0f s : %d a analyser (%s)\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, p, lib.analysingName().toRawUTF8());
                    std::fflush (stdout);
                    if (lib.analysingName().isEmpty()) { if (++idle >= 3) break; } else idle = 0;
                }
            }
            std::printf ("fini en %.0f s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
            return 0;
        }
        auto xml = juce::XmlDocument::parse (juce::File (xmlPath));
        if (xml == nullptr) { std::printf ("XML illisible\n"); return 1; }
        std::vector<RbTrack> tracks;
        if (auto* col = xml->getChildByName ("COLLECTION"))
            for (auto* t : col->getChildWithTagNameIterator ("TRACK"))
            {
                auto* tempo = t->getChildByName ("TEMPO");
                if (tempo == nullptr) continue;
                auto loc = t->getStringAttribute ("Location");
                loc = juce::URL::removeEscapeChars (loc.fromFirstOccurrenceOf ("file://localhost", false, false));
                RbTrack r;
                r.file = juce::File (loc);
                if (! r.file.existsAsFile()) continue;
                r.kind = t->getStringAttribute ("Kind");
                r.bpm = tempo->getDoubleAttribute ("Bpm");
                const double beat = 60.0 / r.bpm;
                const int battito = tempo->getIntAttribute ("Battito", 1);
                r.down = tempo->getDoubleAttribute ("Inizio") + ((5 - battito) % 4) * beat;
                tracks.push_back (r);
                if ((int) tracks.size() >= limit) break;
            }
        std::printf ("%d morceaux avec grille Rekordbox\n", (int) tracks.size());
        std::printf ("kind;lame;rbBpm;ourBpm;dBpm;rbOffsetMs;rbSpreadMs;rbDriftMs;ourVsRbMs;barDiff;mergedBpm;mergedVsRbMs;conf;jitterMs;oldBpm;oldVsRbMs;file\n");

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        juce::CriticalSection outLock;
        juce::ThreadPool pool (std::max (2, juce::SystemStats::getNumCpus() - 2));
        for (auto& tr : tracks)
            pool.addJob ([&fm, &outLock, tr]
            {
                std::unique_ptr<juce::AudioFormatReader> rd;
                { const juce::ScopedLock sl (outLock); rd.reset (fm.createReaderFor (tr.file)); }
                if (rd == nullptr) return;
                const double sr = rd->sampleRate;
                const auto total = std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (sr * 60 * 20));
                OnsetEnvelope env; env.prepare (sr);
                juce::AudioBuffer<float> buf (2, 65536);
                std::vector<float> mono (65536);
                std::vector<float> all;   // pour l'ancien algorithme (fenêtre centrale de 2 min)
                all.reserve ((size_t) total);
                for (juce::int64 p = 0; p < total; p += 65536)
                {
                    const int n = (int) std::min<juce::int64> (65536, total - p);
                    rd->read (&buf, 0, n, p, true, true);
                    if (rd->numChannels < 2) buf.copyFrom (1, 0, buf, 0, 0, n);
                    for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (buf.getSample (0, i) + buf.getSample (1, i));
                    env.push (mono.data(), n);
                    all.insert (all.end(), mono.begin(), mono.begin() + n);
                }
                env.finish();
                const auto g = analyseGrid (env);
                const auto c = checkGrid (env, tr.bpm, tr.down);
                const double beat = 60.0 / tr.bpm;
                // notre grille vs Rekordbox : écart de phase (ms, ramené à ±1/2 temps) et écart de temps 1 (en temps)
                double d = std::remainder (g.firstBeat - tr.down, beat) * 1000.0;
                int barDiff = (int) std::lround (std::remainder (g.firstBeat - tr.down, 4.0 * beat) / beat);
                // ancien algorithme
                const int len = (int) all.size();
                const int start = std::min (len / 4, (int) (sr * 20));
                const int count = std::min (len - start, (int) (sr * 120));
                const auto ob = detectBpm (all.data() + start, count, sr);
                double oldD = 0;
                if (ob.bpm > 0) oldD = std::remainder (start / sr + ob.firstBeat - tr.down, beat) * 1000.0;
                const auto dbg = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_GRID_DEBUG", {});
                if (dbg.isNotEmpty() && tr.file.getFileName().containsIgnoreCase (dbg))
                {
                    // histogramme (32 cases par temps Rekordbox) de l'énergie des attaques par bande
                    const juce::ScopedLock sl (outLock);
                    for (int band = 0; band < 6; ++band)
                    {
                        const auto& v = band == 0 ? env.fLow : band == 1 ? env.fAll : band == 2 ? env.fHigh : band == 3 ? env.eLow : band == 4 ? env.eMid : env.eHigh;
                        std::array<double, 32> h {};
                        for (int f = 0; f < env.size(); ++f)
                        {
                            double ph = std::fmod ((env.frameTime (f + 0.5) - tr.down) / beat, 1.0);
                            if (ph < 0) ph += 1.0;
                            h[(size_t) (ph * 32) % 32] += v[(size_t) f];
                        }
                        double mx = 0; for (auto x : h) mx = std::max (mx, x);
                        std::printf ("%s ", band == 0 ? "LOW " : band == 1 ? "ALL " : band == 2 ? "HIGH" : band == 3 ? "eLOW" : band == 4 ? "eMID" : "eHI ");
                        if (band >= 3) { double mn = 1e30; for (auto x : h) mn = std::min (mn, x); for (auto& x : h) x -= mn * 0.999; }
                        for (auto x : h) std::printf ("%c", " .:-=+*#%@"[juce::jlimit (0, 9, (int) (x / mx * 9.99))]);
                        std::printf ("   (1 case = %.1f ms, grille Rekordbox au debut)\n", beat * 1000.0 / 32.0);
                    }
                    std::printf ("rb %.2f  new %.3f first %.4f rbdown %.4f\n", tr.bpm, g.bpm, g.firstBeat, tr.down);
                }
                const double shift = decoderOffsetSec (tr.file, sr);
                const auto mg = mergeGrid (env, g, tr.bpm, tr.down - shift);
                const double mgd = std::remainder (mg.firstBeat - (tr.down - shift), 4.0 * beat) * 1000.0;
                const juce::ScopedLock sl (outLock);
                std::printf ("%s;%d;%.2f;%.3f;%+.3f;%+.1f;%.1f;%+.1f;%+.1f;%d;%.3f;%+.1f;%.2f;%.1f;%.2f;%+.1f;%s\n",
                             tr.kind.toRawUTF8(), tr.kind.startsWith ("MP3") ? (int) hasLameHeader (tr.file) : -1,
                             tr.bpm, g.bpm, g.bpm - tr.bpm, c.offsetMs, c.spreadMs, c.driftMs, d, barDiff, mg.bpm, mgd, g.confidence, g.jitterMs,
                             ob.bpm, oldD, tr.file.getFileName().toRawUTF8());
                std::fflush (stdout);
            });
        while (pool.getNumJobs() > 0) juce::Thread::sleep (200);
        return 0;
    }
}

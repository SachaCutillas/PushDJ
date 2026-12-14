// Test du mode LIVE (développement) : PUSHDJ_LIVEKIT_TEST=<morceau> [PUSHDJ_LIVE_DIR=<dossier des kits>]
//  1. pré-traitement complet : décodage, séparation (RoFormer, sinon demucs), analyse (sections, tonalité, gamme, accords,
//     phrases et mots de la voix), kit.xml
//  2. moteur hors ligne : la section lancée part pile sur la mesure de l'horloge, calée sur l'audio du stem ;
//     changement de section à la mesure, arrêt à la mesure, tempo différent (time-stretch), suivi de tonalité ;
//     aucun saut d'échantillon anormal (clic) ; la voie LIVE passe bien par le mixer DJ (master).
#include "../Live/LiveKit.h"
#include "../Live/LiveEngine.h"

namespace pushdj
{
    int runLiveKitTest()
    {
        const auto path = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEKIT_TEST", {});
        if (path.isEmpty()) return -1;
        int failures = 0;
        auto check = [&] (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "OK  " : "ECHEC", what.toRawUTF8()); if (! ok) ++failures; };
        const juce::File f (path);
        if (! f.existsAsFile()) { std::printf ("introuvable : %s\n", path.toRawUTF8()); return 1; }
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        // ---- 1. pré-traitement ----
        LibraryEntry info;
        info.file = f;
        {
            auto t = loadTrack (f, fm);
            if (t == nullptr) { std::printf ("lecture impossible\n"); return 1; }
            info.bpm = t->bpm; info.firstBeat = t->firstBeat; info.key = t->key; info.lufs = t->lufs; info.peak = t->peak;
            info.title = t->title; info.artist = t->artist; info.analysed = true;
            std::printf ("morceau : %s  %.2f BPM  premier temps %.3f s  tonalite %s\n", t->title.toRawUTF8(), t->bpm, t->firstBeat, Keys::name (t->key).toRawUTF8());
        }
        const bool reuse = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEKIT_REUSE", {}).isNotEmpty() && LiveKit::exists (f);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto err = LiveKitBuilder::makeKit (fm, f, info, reuse,
                                                  [] (const juce::String& st, float p) { std::printf ("  [%3d %%] %s\n", juce::roundToInt (p * 100), st.toRawUTF8()); },
                                                  [] (float) {}, [] { return false; });
        std::printf ("pre-traitement : %.1f s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
        check (err.isEmpty(), "kit prepare" + (err.isNotEmpty() ? " : " + err : juce::String()));
        auto kit = LiveKit::load (f);
        check (kit != nullptr, "kit relu (kit.xml + 4 stems FLAC)");
        if (kit == nullptr) return 1;

        static const char* scaleNames[] = { "Major", "Minor", "Dorian", "Mixolydian", "Lydian", "Phrygian", "Locrian", "Harmonic Minor" };
        std::printf ("\nKIT : %s  %.2f BPM  %d mesures  tonalite %s (%s)  gamme %s  chops %d  gain stems %.2f\n",
                     kit->title.toRawUTF8(), kit->bpm, kit->numBars, Keys::name (kit->key).toRawUTF8(), Keys::camelot (kit->key).toRawUTF8(),
                     scaleNames[juce::jlimit (0, 7, kit->scale)], kit->numChops, kit->stemGain);
        int sections = 0;
        std::array<int, live::numStems> perStem {};
        std::printf ("%-10s", "");
        for (int c = 0; c < live::numSections; ++c) std::printf ("%-11s", kit->sectionNames[(size_t) c].substring (0, 10).toRawUTF8());
        std::printf ("\n");
        for (int s = 0; s < live::numStems; ++s)
        {
            std::printf ("%-10s", live::stemName (s).toRawUTF8());
            for (int c = 0; c < live::numSections; ++c)
            {
                const auto& clip = kit->clips[(size_t) s][(size_t) c];
                if (clip.isEmpty()) std::printf ("%-11s", "  .");
                else { std::printf ("m%-3d x%-5d", clip.startBar + 1, clip.bars); ++perStem[(size_t) s]; }
            }
            std::printf ("\n");
        }
        for (auto& n : kit->sectionNames) if (n.isNotEmpty()) ++sections;
        juce::String chords;
        for (int b = 0; b < std::min (32, (int) kit->chords.size()); ++b)
        {
            const int k = kit->chords[(size_t) b];
            static const char* n[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            chords << (k < 0 ? juce::String ("-") : juce::String (n[k % 12]) + (k >= 12 ? "m" : "")) << " ";
        }
        std::printf ("accords (32 premieres mesures) : %s\n\n", chords.toRawUTF8());
        check (sections >= 3 && sections <= live::numSections, "sections : " + juce::String (sections));
        check (kit->key >= 0, "tonalite detectee sans la batterie : " + Keys::name (kit->key));
        for (int s = 0; s < live::numStems; ++s) check (perStem[(size_t) s] > 0 || s == 2, live::stemName (s) + " : " + juce::String (perStem[(size_t) s]) + " section(s)");
        int knownChords = 0;
        for (int k : kit->chords) knownChords += k >= 0;
        check (knownChords > kit->numBars / 3, "accords reconnus sur " + juce::String (knownChords) + " / " + juce::String (kit->numBars) + " mesures");

        // ---- mode VOIX : phrases et mots ----
        {
            const int np = kit->voxCount (0), nw = kit->voxCount (1);
            std::printf ("\nVOIX : %d phrases, %d mots\n", np, nw);
            const double beat = 60.0 / kit->bpm;
            for (int kind = 0; kind < 2; ++kind)
            {
                juce::String l;
                int k = 0;
                for (auto& v : kit->vox)
                    if (v.kind == kind && k++ < 12)
                        l << juce::String (v.start, 1) << "s/" << juce::String (v.len / beat, 2) << "t ";
                std::printf ("  %s : %s...\n", kind == 0 ? "phrases" : "mots   ", l.toRawUTF8());
            }
            check (np >= 8, "VOIX : au moins 8 phrases (" + juce::String (np) + ")");
            check (nw >= 16, "VOIX : au moins 16 mots (" + juce::String (nw) + ")");
            bool okLen = true;
            for (auto& v : kit->vox) okLen &= v.len > 0.05 && (v.kind == 0 ? v.len <= 8.5 * beat : v.len <= beat + 1.0e-6);
            check (okLen, "VOIX : longueurs (phrase <= 2 mesures, mot <= 1 temps)");
            // écoute : tous les chops à la suite (phrases puis mots), 0,3 s de silence entre deux
            if (const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {}); dir.isNotEmpty())
            {
                juce::AudioBuffer<float> voc; double vr = 44100.0;
                if (auto t = loadStemTrack (*kit, 2, fm)) { voc = t->audio; vr = t->sampleRate; }
                for (int kind = 0; kind < 2; ++kind)
                {
                    int total = 0;
                    for (auto& v : kit->vox) if (v.kind == kind) total += (int) ((v.len + 0.3) * vr);
                    juce::AudioBuffer<float> o (2, std::max (1, total));
                    o.clear();
                    int w = 0;
                    for (auto& v : kit->vox)
                    {
                        if (v.kind != kind) continue;
                        const int a = (int) (v.start * vr), len = std::min ((int) (v.len * vr), voc.getNumSamples() - a);
                        for (int ch = 0; ch < 2 && len > 0; ++ch) o.copyFrom (ch, w, voc, ch, a, len);
                        const int fo = std::min (len, (int) (0.01 * vr));
                        if (len > 0) o.applyGainRamp (w + len - fo, fo, 1.0f, 0.0f);
                        w += (int) ((v.len + 0.3) * vr);
                    }
                    juce::File out (dir + (kind == 0 ? "/voix_phrases.wav" : "/voix_mots.wav"));
                    out.deleteFile();
                    juce::WavAudioFormat wf;
                    if (auto os = out.createOutputStream())
                        if (std::unique_ptr<juce::AudioFormatWriter> wr (wf.createWriterFor (os.get(), vr, 2, 24, {}, 0)); wr != nullptr)
                        {
                            os.release();
                            wr->writeFromAudioSampleBuffer (o, 0, o.getNumSamples());
                        }
                }
            }
        }

        // ---- 2. moteur ----
        std::array<Track::Ptr, live::numStems> tracks;
        for (int s = 0; s < live::numStems; ++s) tracks[(size_t) s] = loadStemTrack (*kit, s, fm);
        check (tracks[0] != nullptr && tracks[3] != nullptr, "stems charges");
        if (tracks[0] == nullptr) return 1;
        const double sr = tracks[0]->sampleRate;
        const int bs = 512;
        DJEngine dj;
        dj.prepare (sr, bs);
        dj.limiterOn = false;
        auto& le = *dj.live;
        le.setTracks (tracks, 0.0f);
        le.fader = 1.0f;
        for (int s = 0; s < live::numStems; ++s) le.stem (s).fader = 1.0f;

        juce::AudioBuffer<float> master (2, bs), cue (2, bs), daw (2, bs);
        daw.clear();
        double clock = 0.37;                 // milieu de mesure
        double bpm = kit->bpm;
        std::vector<float> outL;
        std::vector<double> clockAt;
        auto run = [&] (double beats)
        {
            const double end = clock + beats;
            while (clock < end)
            {
                dj.process (master.getWritePointer (0), master.getWritePointer (1), cue.getWritePointer (0), cue.getWritePointer (1),
                            daw.getReadPointer (0), daw.getReadPointer (1), nullptr, nullptr, bs, bpm, clock);
                for (int i = 0; i < bs; ++i) { outL.push_back (master.getSample (0, i)); clockAt.push_back (clock + i * bpm / (60.0 * sr)); }
                clock += bs * bpm / (60.0 * sr);
            }
        };
        auto indexAtBeat = [&] (double beat) { for (size_t i = 0; i < clockAt.size(); ++i) if (clockAt[i] >= beat) return (int) i; return (int) clockAt.size() - 1; };
        auto rms = [&] (int a, int b) { double acc = 0; for (int i = a; i < b; ++i) acc += (double) outL[(size_t) i] * outL[(size_t) i]; return std::sqrt (acc / std::max (1, b - a)); };

        // section de batterie la plus fournie
        int dc = -1;
        for (int c = 0; c < live::numSections && dc < 0; ++c) if (kit->sectionNames[(size_t) c].startsWith ("Drop") && ! kit->clips[0][(size_t) c].isEmpty()) dc = c;
        for (int c = 0; c < live::numSections && dc < 0; ++c) if (! kit->clips[0][(size_t) c].isEmpty()) dc = c;
        const auto& clip = kit->clips[0][(size_t) juce::jmax (0, dc)];
        const double secStart = kit->barStart (clip.startBar), secLen = clip.bars * kit->barSeconds();
        run (0.5);
        le.launch (0, dc, secStart, secLen, false);
        run (8.0);
        const int bar = indexAtBeat (4.0);
        check (le.playingClip (0) == dc, "DRUMS : la section joue");
        check (rms (indexAtBeat (1.0), bar - bs - 16) < 1.0e-5, "rien avant la mesure (hors pre-lecture de moins d'un bloc)");
        check (rms (bar, bar + (int) (sr * 0.5)) > 1.0e-3, "le son part a la mesure");
        {
            // calage : la sortie après la barre = le stem à partir du début de la section (sans time-stretch ici)
            const float* src = tracks[0]->audio.getReadPointer (0);
            const int s0 = (int) std::round (secStart * sr);
            const int len = (int) (sr * 1.0);
            int bestLag = 0; double best = -1.0;
            for (int lag = -400; lag <= 400; ++lag)
            {
                double acc = 0, na = 0, nb = 0;
                for (int i = 0; i < len; i += 2)
                {
                    const int oi = bar + i + lag;
                    if (oi < 0 || oi >= (int) outL.size()) continue;
                    const double x = outL[(size_t) oi], y = src[s0 + i];
                    acc += x * y; na += x * x; nb += y * y;
                }
                const double c = acc / std::sqrt (na * nb + 1e-20);
                if (c > best) { best = c; bestLag = lag; }
            }
            std::printf ("  calage : decalage %.2f ms, correlation %.3f\n", bestLag * 1000.0 / sr, best);
            check (std::abs (bestLag) <= (int) (sr * 0.003) && best > 0.9, "DRUMS cales sur la mesure (< 3 ms)");
        }

        // tous les stems de la section, à 5 % plus vite (time-stretch, Master Tempo), tonalité +2
        bpm = kit->bpm * 1.05;
        le.keyShift = 2;
        for (int s = 1; s < live::numStems; ++s)
        {
            int c = dc;
            if (kit->clips[(size_t) s][(size_t) c].isEmpty()) for (int k = 0; k < live::numSections; ++k) if (! kit->clips[(size_t) s][(size_t) k].isEmpty()) { c = k; break; }
            const auto& cl = kit->clips[(size_t) s][(size_t) c];
            if (! cl.isEmpty()) le.launch (s, c, kit->barStart (cl.startBar), cl.bars * kit->barSeconds(), false);
        }
        run (12.0);
        int playingStems = 0;
        for (int s = 0; s < live::numStems; ++s) playingStems += le.playingClip (s) >= 0;
        check (playingStems >= 3, "stems en jeu : " + juce::String (playingStems));

        // autre section à la mesure, puis arrêt à la mesure
        int other = -1;
        for (int c = 0; c < live::numSections; ++c) if (c != dc && ! kit->clips[0][(size_t) c].isEmpty()) { other = c; break; }
        if (other >= 0)
        {
            const auto& oc = kit->clips[0][(size_t) other];
            le.launch (0, other, kit->barStart (oc.startBar), oc.bars * kit->barSeconds(), false);
            run (4.5);
            check (le.playingClip (0) == other, "DRUMS : changement de section a la mesure");
        }
        le.stopAll (false);
        const double stopBar = std::ceil ((clock - 0.06) / 4.0) * 4.0;
        run (stopBar - clock + 1.0);
        check (! le.anyPlaying(), "arret a la mesure");
        check (rms (indexAtBeat (stopBar + 0.2), (int) outL.size()) < 1.0e-4, "silence apres l'arret");

        // ---- 3. mode VOIX : chops calés sur la double-croche, TENU, une seule voix, transposition ----
        bpm = kit->bpm;
        le.keyShift = 0;
        run (1.13);                                   // hors grille
        {
            const float* src = tracks[2]->audio.getReadPointer (0);
            auto corrAt = [&] (int outStart, double srcSec, int len, int& lagOut)
            {
                const int s0 = (int) std::round (srcSec * sr);
                double best = -1; lagOut = 0;
                for (int lag = -300; lag <= 300; ++lag)
                {
                    double acc = 0, na = 0, nb = 0;
                    for (int i = 0; i < len; i += 2)
                    {
                        const int oi = outStart + i + lag;
                        if (oi < 0 || oi >= (int) outL.size() || s0 + i >= tracks[2]->frames()) continue;
                        const double x = outL[(size_t) oi], y = src[s0 + i];
                        acc += x * y; na += x * x; nb += y * y;
                    }
                    const double c = acc / std::sqrt (na * nb + 1e-20);
                    if (c > best) { best = c; lagOut = lag; }
                }
                return best;
            };
            // un mot assez long (au moins 1/2 temps) qui part du silence
            const LiveVox* w = nullptr;
            int wSlot = -1;
            for (int k = 0; k < live::numVoxPerKind && w == nullptr; ++k)
                if (auto* v = kit->voxSlot (live::numVoxPerKind + k); v != nullptr && v->len > 0.4 * 60.0 / bpm) { w = v; wSlot = live::numVoxPerKind + k; }
            check (w != nullptr, "VOIX : un mot a jouer");
            if (w != nullptr)
            {
                const double trigClock = clock;
                const double grid = std::ceil ((trigClock - std::min (0.03 * bpm / 60.0, 0.0625)) / 0.25) * 0.25;
                le.voxTrigger (wSlot, w->start, w->len, 0.25, 0, true);
                run (0.6);
                const int g = indexAtBeat (grid);
                const int trig = indexAtBeat (trigClock);
                check (g - bs - 16 <= trig || rms (trig, g - bs - 16) < 1.0e-5, "VOIX : rien avant la double-croche");
                int lag = 0;
                const double c = corrAt (g, w->start, (int) (sr * std::min (0.15, w->len - 0.03)), lag);
                std::printf ("  chop : depart %.2f ms apres la double-croche, correlation %.3f\n", lag * 1000.0 / sr, c);
                check (std::abs (lag) <= (int) (sr * 0.003) && c > 0.8, "VOIX : le mot part sur la double-croche (< 3 ms)");
                // TENU : relâché -> silence en ~20 ms
                le.voxRelease (wSlot);
                const double rel = clock;
                run (0.5);
                check (rms (indexAtBeat (rel) + (int) (sr * 0.03) + bs, indexAtBeat (rel + 0.45)) < 1.0e-4, "VOIX : TENU, le chop s'arrete au relache");
            }
            // une seule voix : une phrase (ENTIER), puis un mot la coupe
            const auto* ph = kit->voxSlot (0);
            if (ph != nullptr && w != nullptr)
            {
                run (std::ceil (clock) - clock + 0.01);
                le.voxTrigger (0, ph->start, ph->len, 0.25, 0, false);
                run (1.0);
                check (le.voxPlaying() == 0, "VOIX : la phrase joue (ENTIER)");
                const double t2 = std::ceil (clock / 0.25) * 0.25 + 0.25;
                run (t2 - clock - 0.1);
                le.voxTrigger (wSlot, w->start, w->len, 0.25, 0, false);
                run (0.6);
                check (le.voxPlaying() == wSlot, "VOIX : le mot coupe la phrase (une seule voix)");
                int lag = 0;
                const double c = corrAt (indexAtBeat (t2) + (int) (sr * 0.03), w->start + 0.03, (int) (sr * std::min (0.12, w->len - 0.06)), lag);
                check (c > 0.8, "VOIX : apres la coupure, on n'entend que le mot (correlation " + juce::String (c, 3) + ")");
                // transposé d'une octave (chop au clavier) : la hauteur double
                le.voxStop();
                run (1.0);
                // hauteur : autocorrélation sur des fenêtres de 40 ms (médiane), 70 à 1000 Hz
                auto pitchOf = [&] (const float* x, int len)
                {
                    const int w = (int) (sr * 0.04), minLag = (int) (sr / 1000.0), maxLag = (int) (sr / 70.0);
                    std::vector<double> f0s;
                    for (int st = 0; st + w + maxLag < len; st += w / 2)
                    {
                        double e0 = 0; for (int i = 0; i < w; ++i) e0 += (double) x[st + i] * x[st + i];
                        if (e0 < 1.0e-4) continue;
                        int best = 0; double bv = 0;
                        for (int lag = minLag; lag <= maxLag; ++lag)
                        {
                            double acc = 0, el = 0;
                            for (int i = 0; i < w; ++i) { acc += (double) x[st + i] * x[st + i + lag]; el += (double) x[st + i + lag] * x[st + i + lag]; }
                            const double c = acc / std::sqrt (e0 * el + 1e-20);
                            if (c > bv + 0.02) { bv = c; best = lag; }      // le premier grand pic (pas ses multiples)
                        }
                        if (bv > 0.7 && best > 0) f0s.push_back (sr / best);
                    }
                    if (f0s.empty()) return 0.0;
                    std::sort (f0s.begin(), f0s.end());
                    return f0s[f0s.size() / 2];
                };
                const double t3 = std::ceil (clock / 0.25) * 0.25;
                le.voxTrigger (1000, ph->start, ph->len, 0.25, 12, false);
                run (2.0);
                const int a3 = indexAtBeat (t3) + (int) (sr * 0.05), n3 = (int) (sr * 0.6);
                const int s0 = (int) (ph->start * sr) + (int) (sr * 0.05);
                const double fo = pitchOf (outL.data() + a3, n3), fs = pitchOf (src + s0, n3);
                const double ratio = fs > 0 ? fo / fs : 0.0;
                std::printf ("  chop +12 : %.1f Hz -> %.1f Hz (x%.2f)\n", fs, fo, ratio);
                check (ratio > 1.85 && ratio < 2.15, "VOIX : transposition d'une octave (chop au clavier)");
                le.voxStop();
                run (1.0);
                check (le.voxPlaying() < 0, "VOIX : stop");
            }
        }

        // clics : plus grand saut d'un échantillon au suivant, comparé au signal
        double maxJump = 0, maxAbs = 0;
        for (size_t i = 1; i < outL.size(); ++i) { maxJump = std::max (maxJump, (double) std::abs (outL[i] - outL[i - 1])); maxAbs = std::max (maxAbs, (double) std::abs (outL[i])); }
        std::printf ("  plus grand saut %.3f pour un pic de %.3f\n", maxJump, maxAbs);
        check (maxJump < 0.6 * std::max (0.05, maxAbs) + 0.05, "pas de saut brutal (clic)");

        // ---- 3. STEMS sur un deck DJ : le morceau entier, stems coupés / remis en direct ----
        {
            std::printf ("\nSTEMS sur un deck\n");
            check (! kit->blocks.empty(), "le kit decoupe le morceau en blocs (" + juce::String ((int) kit->blocks.size()) + ")");
            int lastEnd = 0; bool contiguous = true;
            for (auto& b : kit->blocks) { contiguous &= b.startBar == lastEnd && b.endBar > b.startBar; lastEnd = b.endBar; }
            check (contiguous && lastEnd == kit->numBars, "blocs contigus du debut a la fin");
            auto track = loadTrack (f, fm);
            Deck::Stems::Ptr st = new Deck::Stems();
            for (int s = 0; s < live::numStems; ++s)
            {
                auto stem = loadStemTrack (*kit, s, fm);
                st->audio[(size_t) s].setSize (2, track->audio.getNumSamples());
                st->audio[(size_t) s].clear();
                const int n = std::min (track->audio.getNumSamples(), stem->audio.getNumSamples());
                for (int c = 0; c < 2; ++c) st->audio[(size_t) s].copyFrom (c, 0, stem->audio, c, 0, n);
            }
            // un morceau "sans batterie" de référence : l'original moins le stem de batterie (même décodage)
            Track::Ptr noDrums = new Track();
            noDrums->sampleRate = track->sampleRate; noDrums->bpm = track->bpm; noDrums->firstBeat = track->firstBeat;
            noDrums->audio.makeCopyOf (track->audio);
            for (int c = 0; c < 2; ++c) noDrums->audio.addFrom (c, 0, st->audio[0], c, 0, noDrums->audio.getNumSamples(), -1.0f);
            // départ : un bloc où la batterie joue fort
            double startSec = kit->barStart (kit->blocks.front().startBar);
            for (int c = 0; c < live::numSections; ++c)
                if (! kit->clips[0][(size_t) c].isEmpty() && kit->sectionNames[(size_t) c].startsWith ("Drop")) { startSec = kit->barStart (kit->clips[0][(size_t) c].startBar); break; }
            const double dsr = 44100.0; const int dbs = 512;
            // rend un deck : setup avant PLAY, action(i) à chaque bloc
            auto render = [&] (Track::Ptr t, Deck::Stems::Ptr stems, double seconds, std::function<void (Deck&)> setup,
                               std::function<void (Deck&, int)> action, std::vector<float>& out)
            {
                Deck dk (0);
                dk.prepare (dsr, dbs);
                dk.setTrack (t);
                if (stems != nullptr) dk.setStems (t, stems);
                dk.seekSeconds (startSec);
                if (setup) setup (dk);
                dk.playPause();
                const int blocks = (int) (seconds * dsr / dbs);
                out.assign ((size_t) (blocks * dbs), 0.0f);
                std::vector<float> L ((size_t) dbs), R ((size_t) dbs);
                for (int b = 0; b < blocks; ++b)
                {
                    if (action) action (dk, b);
                    dk.render (L.data(), R.data(), dbs, t->bpm, -1.0, ColorFxType::Filter);
                    std::copy (L.begin(), L.end(), out.begin() + b * dbs);
                }
            };
            auto maxDiff = [] (const std::vector<float>& a, const std::vector<float>& b, size_t from)
            { double m = 0; for (size_t i = from; i < std::min (a.size(), b.size()); ++i) m = std::max (m, (double) std::abs (a[i] - b[i])); return m; };
            auto corr = [] (const std::vector<float>& a, const std::vector<float>& b, size_t from)
            {
                double ab = 0, aa = 0, bb = 0;
                for (size_t i = from; i < std::min (a.size(), b.size()); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
                return ab / std::sqrt (aa * bb + 1.0e-20);
            };
            auto rms = [] (const std::vector<float>& a, size_t from, size_t to)
            { double e = 0; for (size_t i = from; i < std::min (to, a.size()); ++i) e += a[i] * a[i]; return std::sqrt (e / std::max<size_t> (1, to - from)); };
            const size_t skip = (size_t) (0.05 * dsr);
            std::vector<float> plain, allOn, cut, ref;

            render (track, nullptr, 4.0, nullptr, nullptr, plain);
            render (track, st, 4.0, nullptr, nullptr, allOn);
            check (maxDiff (plain, allOn, 0) == 0.0, "tous les stems ON = le morceau d'origine, a l'identique (bit pour bit)");

            render (track, st, 4.0, [] (Deck& d) { d.stemOn[0] = false; }, nullptr, cut);
            render (noDrums, nullptr, 4.0, nullptr, nullptr, ref);
            std::printf ("  DRUMS OFF : ecart max %.2e avec (original - drums), correlation %.6f\n", maxDiff (cut, ref, skip), corr (cut, ref, skip));
            check (maxDiff (cut, ref, skip) < 1.0e-4, "DRUMS OFF = original moins le stem de batterie");
            {
                std::vector<float> drumsOnly (plain.size());
                for (size_t i = 0; i < plain.size(); ++i) drumsOnly[i] = plain[i] - cut[i];
                std::printf ("  niveau : morceau %.4f, coupe %.4f, retire %.4f (rms)\n", rms (plain, skip, plain.size()), rms (cut, skip, cut.size()), rms (drumsOnly, skip, drumsOnly.size()));
            }

            // basculer en pleine lecture : fondu (pas de clic), puis retour
            const int toggleBlock = (int) (1.0 * dsr / dbs), backBlock = (int) (2.5 * dsr / dbs);
            std::vector<float> live;
            render (track, st, 4.0, nullptr, [&] (Deck& d, int b) { if (b == toggleBlock) d.stemOn[0] = false; if (b == backBlock) d.stemOn[0] = true; }, live);
            {
                const size_t t0 = (size_t) toggleBlock * dbs, t1 = (size_t) backBlock * dbs, ramp = (size_t) (2 * dbs);   // fondu : ~12 ms, arrondi au bloc
                check (maxDiff (live, plain, 0) > 0.0 && maxDiff (std::vector<float> (live.begin(), live.begin() + (long) t0), plain, 0) == 0.0, "avant la coupure : identique");
                check (maxDiff (std::vector<float> (live.begin() + (long) (t0 + ramp), live.begin() + (long) t1), std::vector<float> (ref.begin() + (long) (t0 + ramp), ref.begin() + (long) t1), 0) < 1.0e-4,
                       "pendant la coupure : sans batterie");
                check (maxDiff (std::vector<float> (live.begin() + (long) (t1 + ramp), live.end()), std::vector<float> (plain.begin() + (long) (t1 + ramp), plain.end()), 0) < 1.0e-4,
                       "apres le retour : le morceau d'origine");
                // fondu : l'écart avec l'original monte progressivement (jamais d'un coup)
                double jumpLive = 0, jumpRef = 0;
                for (size_t i = t0 - 200; i < t0 + ramp + 200; ++i) { jumpLive = std::max (jumpLive, (double) std::abs (live[i] - live[i - 1])); jumpRef = std::max (jumpRef, std::max ((double) std::abs (plain[i] - plain[i - 1]), (double) std::abs (ref[i] - ref[i - 1]))); }
                std::printf ("  coupure en lecture : plus grand saut %.4f (original / sans batterie : %.4f)\n", jumpLive, jumpRef);
                check (jumpLive <= jumpRef * 1.15 + 1.0e-3, "coupure en lecture sans clic");
            }

            // Master Tempo (time-stretch) et boucle : la coupure suit aussi
            auto mt = [] (Deck& d) { d.tempoSlider = 0.5f; d.keyLock = true; d.stemOn[0] = false; };
            auto mtRef = [] (Deck& d) { d.tempoSlider = 0.5f; d.keyLock = true; };
            {
                std::vector<float> a, b2, plainMt;
                render (track, nullptr, 4.0, mtRef, nullptr, plainMt);
                render (track, st, 4.0, mtRef, nullptr, b2);
                check (maxDiff (plainMt, b2, 0) == 0.0, "Master Tempo, tous ON : le morceau d'origine a l'identique");
                render (track, st, 4.0, mt, nullptr, cut);
                render (noDrums, nullptr, 4.0, mtRef, nullptr, ref);
                // le vocodeur de phase garde la mémoire des phases : on compare les niveaux (fenêtres de 0.25 s),
                // en entier et dans les graves (grosse caisse), pas les échantillons
                auto lowpass = [] (const std::vector<float>& x) { std::vector<float> y (x.size()); float s1 = 0, s2 = 0; const float k = 0.0142f;   // ~100 Hz
                                                                   for (size_t i = 0; i < x.size(); ++i) { s1 += k * (x[i] - s1); s2 += k * (s1 - s2); y[i] = s2; } return y; };
                const auto cutLo = lowpass (cut), refLo = lowpass (ref), plainLo = lowpass (plainMt);
                double worst = 0, worstLo = 0, plainGap = 0;
                const size_t W = (size_t) (0.25 * dsr);
                for (size_t w = (size_t) (0.5 * dsr); w + W <= cut.size(); w += W)
                {
                    const double rc = rms (cut, w, w + W), rr = rms (ref, w, w + W), rp = rms (plainMt, w, w + W);
                    const double lc = rms (cutLo, w, w + W), lr = rms (refLo, w, w + W), lp2 = rms (plainLo, w, w + W);
                    worst = std::max (worst, std::abs (20.0 * std::log10 ((rc + 1e-9) / (rr + 1e-9))));
                    worstLo = std::max (worstLo, std::abs (20.0 * std::log10 ((lc + 1e-9) / (lr + 1e-9))));
                    plainGap = std::max (plainGap, std::abs (20.0 * std::log10 ((lp2 + 1e-9) / (lr + 1e-9))));
                }
                std::printf ("  Master Tempo +4 %%, DRUMS OFF : ecart de niveau max %.2f dB (graves %.2f dB) ; avec la batterie, les graves different de %.1f dB\n",
                             worst, worstLo, plainGap);
                check (worst < 0.5 && worstLo < 0.5 && plainGap > 3.0, "DRUMS OFF aussi en Master Tempo (time-stretch)");
            }
            auto lp = [&] (Deck& d) { d.stemOn[1] = false; d.beatLoop (4.0); };
            Track::Ptr noBass = new Track();
            noBass->sampleRate = track->sampleRate; noBass->bpm = track->bpm; noBass->firstBeat = track->firstBeat;
            noBass->audio.makeCopyOf (track->audio);
            for (int c = 0; c < 2; ++c) noBass->audio.addFrom (c, 0, st->audio[1], c, 0, noBass->audio.getNumSamples(), -1.0f);
            render (track, st, 5.0, lp, nullptr, cut);
            render (noBass, nullptr, 5.0, [] (Deck& d) { d.beatLoop (4.0); }, nullptr, ref);
            std::printf ("  boucle 4 temps, BASSE OFF : ecart max %.2e\n", maxDiff (cut, ref, skip));
            check (maxDiff (cut, ref, skip) < 1.0e-4, "BASSE OFF dans une boucle (retours de boucle compris)");

            // stems d'un autre morceau : refusés
            Track::Ptr other = new Track();
            Deck dk (1);
            dk.prepare (dsr, dbs);
            dk.setTrack (track);
            check (! dk.setStems (other, st) && ! dk.hasStems(), "stems refuses si le deck a change de morceau");
            dk.setStems (track, st);
            dk.setTrack (other);
            check (! dk.hasStems(), "nouveau morceau sur le deck : stems detaches");
        }

        if (const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {}); dir.isNotEmpty())
        {
            juce::AudioBuffer<float> b (1, (int) outL.size());
            for (size_t i = 0; i < outL.size(); ++i) b.setSample (0, (int) i, outL[i]);
            juce::File out (juce::File (dir).getChildFile ("live_test.wav"));
            out.deleteFile();
            if (auto os = std::unique_ptr<juce::OutputStream> (out.createOutputStream()))
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (juce::WavAudioFormat().createWriterFor (os.get(), sr, 1, 24, {}, 0)))
                { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); std::printf ("  -> %s\n", out.getFullPathName().toRawUTF8()); }
        }
        std::printf ("\n%s (%d echec%s)\n", failures == 0 ? "TOUT EST OK" : "ECHECS", failures, failures > 1 ? "s" : "");
        return failures == 0 ? 0 : 1;
    }
}

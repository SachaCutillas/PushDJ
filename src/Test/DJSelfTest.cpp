// Test hors ligne du moteur DJ (développement) : PUSHDJ_DJ_TEST=<dossier> PUSHDJ_TEST_TRACK_A=... PUSHDJ_TEST_TRACK_B=...
// Rend un scénario (Master Tempo, Key Shift, pad FX, Beat FX, Color FX, sync) dans dj_test.wav et affiche les mesures.
#include "../DJ/DJEngine.h"

namespace pushdj
{
    // Test anti-clics : une sinusoïde pure (437 Hz, pour que les sauts tombent hors phase) et toutes les
    // manipulations d'un set. Sur une sinusoïde propre, l'écart entre deux échantillons voisins ne dépasse
    // jamais 2*pi*f/sr * amplitude : tout clic le fait exploser.
    static int runClickTest (const juce::String& dir)
    {
        const double sr = 44100.0; const int bs = 512;
        DJEngine dj;
        dj.prepare (sr, bs);
        dj.limiterOn = false;
        Track::Ptr t = new Track();
        t->sampleRate = sr; t->bpm = 120.0; t->firstBeat = 0.0; t->title = "sinus 437 Hz";
        const int len = (int) (sr * 90);
        t->audio.setSize (2, len);
        for (int i = 0; i < len; ++i)
        {
            const float v = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 437.0 * i / sr);
            t->audio.setSample (0, i, v); t->audio.setSample (1, i, v);
        }
        auto& A = dj.deckA;
        A.setTrack (t);
        A.keyLock = false;
        dj.crossfader = -1.0f;
        dj.setMaster (0);

        juce::AudioBuffer<float> out (2, (int) (sr * 40)), cue (2, bs), daw (2, bs);
        out.clear(); daw.clear();
        int pos = 0;
        float prev = 0.0f;
        const float natural = 0.5f * (float) (juce::MathConstants<double>::twoPi * 437.0 / sr);   // ~0,031
        int fails = 0;
        auto run = [&] (const char* label, double seconds, float tolerance = 1.6f)
        {
            float worst = 0.0f;
            for (int done = 0; done < (int) (seconds * sr) && pos + bs <= out.getNumSamples(); done += bs)
            {
                float* L = out.getWritePointer (0, pos); float* R = out.getWritePointer (1, pos);
                dj.process (L, R, cue.getWritePointer (0), cue.getWritePointer (1), daw.getReadPointer (0), daw.getReadPointer (1),
                            nullptr, nullptr, bs, 120.0, pos / sr * 2.0);
                for (int i = 0; i < bs; ++i) { worst = std::max (worst, std::abs (L[i] - prev)); prev = L[i]; }
                pos += bs;
            }
            const bool ok = worst <= natural * tolerance;
            if (! ok) ++fails;
            std::printf ("%-34s saut max %.4f (sinus propre %.4f)  %s\n", label, worst, natural, ok ? "ok" : "CLIC");
        };

        A.seekSeconds (10.0);
        run ("arret", 0.2);
        A.playPause();                         run ("PLAY", 0.3);
        A.playPause();                         run ("PAUSE", 0.3);
        A.playPause();                         run ("PLAY (reprise)", 0.3);
        A.seekSeconds (25.3);                  run ("saut (cue / hot cue)", 0.3);
        A.beatJump (4.0);                      run ("BEAT JUMP +4", 0.3);
        A.beatLoop (1.0);                      run ("boucle 1 temps (4 retours)", 2.0);
        A.reloopExit();                        run ("sortie de boucle", 0.3);
        A.killLow = true;                      run ("EQ LOW OFF", 0.3);
        A.killLow = false;                     run ("EQ LOW ON", 0.3);
        A.killMid = true;                      run ("EQ MID OFF", 0.3);
        A.killMid = false;                     run ("EQ MID ON", 0.3);
        A.eqMid = 9.0f;                        run ("EQ MID +9 dB d'un coup", 0.3, 4.6f);
        A.eqMid = 0.0f;                        run ("EQ MID 0 dB d'un coup", 0.3, 4.6f);
        A.fader = 0.0f;                        run ("fader en bas d'un coup", 0.3);
        A.fader = 1.0f;                        run ("fader en haut d'un coup", 0.3);
        dj.crossfader = 1.0f;                  run ("crossfader vers B d'un coup", 0.3);
        dj.crossfader = -1.0f;                 run ("crossfader vers A d'un coup", 0.3);
        A.trim = 6.0f;                         run ("TRIM +6 dB d'un coup", 0.3, 3.4f);
        A.trim = 0.0f;                         run ("TRIM 0 dB", 0.3, 2.1f);
        A.filter = -0.6f;                      run ("filtre passe-bas d'un coup", 0.3);
        A.filter = 0.0f;                       run ("filtre au centre", 0.3);
        A.filter = 0.5f;                       run ("filtre passe-haut d'un coup", 0.3, 2.2f);
        A.filter = 0.0f;                       run ("filtre au centre", 0.3);
        A.cueOnly = true;                      run ("CASQUE SEUL", 0.3);
        A.cueOnly = false;                     run ("retour en salle", 0.3);
        A.keyLock = true; A.tempoSlider = 0.5f; run ("Master Tempo +4 %", 0.6, 2.0f);
        A.seekSeconds (30.7);                  run ("saut pendant Master Tempo", 0.6, 2.0f);
        A.keyShift = 2;                        run ("KEY +2", 0.6, 2.4f);
        A.keyShift = 0; A.tempoSlider = 0.0f;  run ("retour lecture directe", 0.6, 2.0f);
        A.keyLock = false; A.tempoSlider = 0.5f; run ("tempo +4 % sans Master Tempo", 0.6);
        A.tempoSlider = 0.0f;                  run ("tempo 0", 0.3);
        A.playPause();                         run ("PAUSE finale", 0.3);

        juce::File wav (juce::File (dir).getChildFile ("click_test.wav"));
        wav.deleteFile();
        if (auto os = std::unique_ptr<juce::OutputStream> (wav.createOutputStream()))
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (juce::WavAudioFormat().createWriterFor (os.get(), sr, 2, 24, {}, 0)))
            {
                os.release();
                w->writeFromAudioSampleBuffer (out, 0, pos);
            }
        std::printf ("CLICS : %s -> %s\n", fails == 0 ? "AUCUN" : (juce::String (fails) + " manipulation(s) avec clic").toRawUTF8(), wav.getFullPathName().toRawUTF8());
        return fails == 0 ? 0 : 1;
    }

    // Test du calage SYNC au lancement (PUSHDJ_CLICK_TEST=snap) : A joue (MASTER, 120 BPM), B (126 BPM, SYNC)
    // est lancé depuis son cue à différents moments du temps de A. On mesure, dans l'AUDIO de B, sur quel
    // temps de A tombe le premier temps de B (le cue) : il doit tomber sur le temps de A le plus proche de l'appui.
    // PUSHDJ_CLICK_TEST=backspin (+ PUSHDJ_TEST_TRACK_A, PUSHDJ_BACKSPIN_WAV facultatif) : profil de vitesse,
    // durée, clics et retour sur la grille du backspin façon platine
    static int runBackspinTest()
    {
        const double sr = 44100.0; const int bs = 512;
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        auto t = loadTrack (juce::File (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_A", {})), fm);
        if (t == nullptr || t->bpm <= 0) { std::printf ("piste A introuvable\n"); return 1; }
        std::printf ("Piste : %s  %.2f BPM\n", t->title.toRawUTF8(), t->bpm);
        int fails = 0;
        juce::AudioBuffer<float> all (2, (int) (sr * 40)); all.clear(); int wpos = 0;
        for (int variant = 0; variant < 3; ++variant)
        {
            const bool longSpin = variant == 1, keyLock = variant != 2;
            const double beats = longSpin ? 8.0 : 4.0;
            DJEngine dj; dj.prepare (sr, bs); dj.limiterOn = false;
            auto& A = dj.deckA;
            A.setTrack (t); dj.setMaster (0); A.keyLock = keyLock; A.slip = false;
            A.tempoSlider = variant == 2 ? 0.4f : 0.0f;
            dj.crossfader = -1.0f;
            juce::AudioBuffer<float> out (2, bs), cue (2, bs), daw (2, bs); daw.clear();
            const double bpm = t->bpm * A.tempoFactor (t->bpm);
            double clock = 0;
            auto block = [&]
            {
                out.clear();
                dj.process (out.getWritePointer (0), out.getWritePointer (1), cue.getWritePointer (0), cue.getWritePointer (1),
                            daw.getReadPointer (0), daw.getReadPointer (1), nullptr, nullptr, bs, bpm, clock);
                clock += bs / sr * bpm / 60.0;
                float jump = 0;
                for (int i = 0; i < bs; ++i)
                {
                    if (! std::isfinite (out.getSample (0, i))) jump = 99.0f;
                    if (wpos < all.getNumSamples()) { all.setSample (0, wpos, out.getSample (0, i)); all.setSample (1, wpos, out.getSample (1, i)); ++wpos; }
                }
                return jump;
            };
            A.seekSeconds (60.0); A.playPause();
            for (int i = 0; i < (int) (1.5 * sr / bs); ++i) block();
            const double speedNormal = bpm / t->bpm;
            const double pressPos = A.positionSeconds();
            const double beatOut = 60.0 / bpm;
            std::printf ("---- BACKSPIN %s, %s, %.0f BPM (%.0f temps = %.2f s) ----\n", longSpin ? "LONG (SHIFT)" : "normal",
                         keyLock ? "Master Tempo" : "sans Master Tempo", bpm, beats, beats * beatOut);
            A.padFxDown (PadFxType::Backspin, beats);
            double last = A.positionSeconds(), stopAt = -1, minSpeed = 0, timeToPeak = 0; int nb = 0; bool nan = false;
            const int holdBlocks = (int) ((beats * beatOut + 0.6) * sr / bs);
            for (int i = 0; i < holdBlocks; ++i)
            {
                if (block() > 50.0f) nan = true;
                const double now = A.positionSeconds();
                const double v = (now - last) / (bs / sr) / speedNormal;      // x la vitesse de lecture
                last = now; ++nb;
                const double tms = nb * bs / sr;
                if (v < minSpeed) { minSpeed = v; timeToPeak = tms; }
                if (stopAt < 0 && minSpeed < -1.0 && std::abs (v) < 1e-6) stopAt = tms;
                if (nb % 9 == 0) std::printf ("   %5.0f ms  vitesse %+5.2f x\n", tms * 1000.0, v);
            }
            std::printf ("   pointe %+.2f x a %.0f ms ; arret a %.2f s (voulu %.2f s) ; recul %.2f s de morceau\n",
                         minSpeed, timeToPeak * 1000.0, stopAt, beats * beatOut, pressPos - A.positionSeconds());
            if (nan) { std::printf ("   ECHEC : NaN\n"); ++fails; }
            if (minSpeed > -3.0) { std::printf ("   ECHEC : pas assez rapide en arriere\n"); ++fails; }
            if (stopAt < 0 || std::abs (stopAt - beats * beatOut) > 0.08) { std::printf ("   ECHEC : duree\n"); ++fails; }
            const double heldSec = holdBlocks * bs / sr;
            A.padFxUp();
            block();
            const double expect = pressPos + heldSec * speedNormal + bs / sr * speedNormal;
            const double err = (A.positionSeconds() - expect) * 1000.0;
            std::printf ("   relache : reprise %+.1f ms de la ou le morceau serait (sur la grille)\n", err);
            if (std::abs (err) > 15.0) { std::printf ("   ECHEC : reprise decalee\n"); ++fails; }
            for (int i = 0; i < (int) (1.2 * sr / bs); ++i) block();
        }
        // clics : sauts d'échantillon anormaux pendant tout le rendu (comparés au morceau lui-même)
        const auto wav = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_BACKSPIN_WAV", {});
        if (wav.isNotEmpty())
        {
            juce::File f (wav); f.deleteFile();
            juce::WavAudioFormat wf;
            if (auto os = f.createOutputStream())
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wf.createWriterFor (os.release(), sr, 2, 24, {}, 0)))
                    w->writeFromAudioSampleBuffer (all, 0, wpos);
            std::printf ("WAV : %s\n", wav.toRawUTF8());
        }
        std::printf (fails == 0 ? "BACKSPIN : TOUT OK\n" : "BACKSPIN : %d ECHEC(S)\n", fails);
        return fails == 0 ? 0 : 1;
    }

    static int runSnapTest()
    {
        const double sr = 44100.0; const int bs = 512;
        auto clicks = [sr] (double bpm, double first, double seconds, float tone = 0.0f)
        {
            Track::Ptr t = new Track();
            t->sampleRate = sr; t->bpm = bpm; t->firstBeat = first; t->title = "clics";
            const int len = (int) (sr * seconds);
            t->audio.setSize (2, len); t->audio.clear();
            for (int i = 0; i < len && tone > 0.0f; ++i)          // fond continu : rend audible tout ce qui joue avant le cue
            {
                const float v = tone * (float) std::sin (juce::MathConstants<double>::twoPi * 300.0 * i / sr);
                t->audio.setSample (0, i, v); t->audio.setSample (1, i, v);
            }
            for (int k = 0; ; ++k)
            {
                const int at = (int) std::round ((first + k * 60.0 / bpm) * sr);
                if (at + 200 >= len) break;
                for (int i = 0; i < 200; ++i)
                {
                    const float v = 0.8f * (float) std::sin (juce::MathConstants<double>::twoPi * 2000.0 * i / sr) * (1.0f - i / 200.0f);
                    t->audio.setSample (0, at + i, v); t->audio.setSample (1, at + i, v);
                }
            }
            return t;
        };
        int fails = 0;
        for (int lockMode = 0; lockMode < 3; ++lockMode)
        {
            std::printf ("---- B %s ----\n", lockMode == 1 ? "en MASTER TEMPO (time-stretch)" : lockMode == 2 ? "cue sur le 1er temps, tout au debut du morceau" : "sans Master Tempo (vitesse)");
            for (int step = 0; step < 10; ++step)
            {
                static const double phis[] = { 0.05, 0.12, 0.18, 0.35, 0.45, 0.55, 0.65, 0.75, 0.85, 0.95 };
                const double phi = phis[step];
                DJEngine dj;
                dj.prepare (sr, bs);
                dj.limiterOn = false;
                auto& A = dj.deckA; auto& B = dj.deckB;
                A.setTrack (clicks (120.0, 0.25, 60.0));
                const double bFirst = lockMode == 2 ? 0.02 : 0.13;
                B.setTrack (clicks (126.0, bFirst, 60.0, 0.05f));
                dj.setMaster (0);
                A.keyLock = false; B.keyLock = lockMode == 1;
                A.fader = 0.0f; B.fader = 1.0f; dj.crossfader = 0.0f;
                const double cueSec = lockMode == 2 ? bFirst : 0.13 + 16 * 60.0 / 126.0;      // 17e temps de B (ou le 1er)
                const double cueBeatB = lockMode == 2 ? 0.0 : 16.0;
                B.cuePoint = cueSec; B.seekSeconds (cueSec);
                B.syncOn = true;
                juce::AudioBuffer<float> out (2, bs), cue (2, bs), daw (2, bs);
                daw.clear();
                auto block = [&] { out.clear();
                                   dj.process (out.getWritePointer (0), out.getWritePointer (1), cue.getWritePointer (0), cue.getWritePointer (1),
                                               daw.getReadPointer (0), daw.getReadPointer (1), nullptr, nullptr, bs, 120.0, A.beatPosition()); };
                block();
                A.playPause();
                // A joue jusqu'à la phase voulue (temps >= 8)
                while (! (A.beatPosition() >= 8.0 && A.beatPosition() - std::floor (A.beatPosition()) >= phi)) block();
                const double pressBeat = A.beatPosition();
                B.playPause();
                // audio de B : premier clic après l'appui
                long n = 0; double onset = -1;
                float before = 0.0f;                                    // ce qu'on entend de B avant son 1er clic
                std::vector<float> heard;
                for (int b = 0; b < 400 && onset < 0; ++b)
                {
                    const double aStart = A.beatPosition();
                    block();
                    for (int i = 0; i < bs; ++i)
                    {
                        if (std::abs (out.getSample (0, i)) > 0.2f) { onset = aStart + i / sr * 2.0; break; }   // en temps de A (120 BPM = 2 temps / s)
                        heard.push_back (std::abs (out.getSample (0, i)));
                    }
                    n += bs;
                }
                for (size_t i = 0; i + 64 < heard.size(); ++i) before = std::max (before, heard[i]);   // hors début du clic
                // ce clic est-il le temps 17 (le cue) ou un temps suivant ? position de B au même instant
                const double bBeat = B.beatPosition();
                const double aNow = A.beatPosition();
                const double cueOnA = aNow - (bBeat - cueBeatB);         // temps de A où tombe le cue de B
                // visé : le temps qui vient de passer si l'appui est à moins de 1/4 de temps après lui, sinon le suivant
                const double frac = pressBeat - std::floor (pressBeat);
                const double want = frac <= Deck::launchLateBeats ? std::floor (pressBeat) : std::ceil (pressBeat);
                // appui avant le temps : le cue de B part sur le temps SUIVANT, en silence jusque-là (rien de ce qui
                // précède le cue), et son 1er clic entendu est le cue lui-même ; appui après le temps : il entre dans le temps
                const bool early = want > pressBeat;
                const bool silentWait = ! early || before < 0.01f;
                const bool cueHeard = ! early || std::abs (onset - want) < 0.03;
                const bool ok = std::abs (cueOnA - want) < 0.03 && (onset < 0 || std::abs ((onset - std::round (onset))) < 0.03) && silentWait && cueHeard;
                if (! ok) ++fails;
                std::printf ("  appui a la phase %.2f (temps A %.2f) : cue de B sur le temps A %.3f (vise : %.0f) | 1er clic de B entendu sur A %.3f (ecart %+.1f ms) | avant : %s  %s\n",
                             phi, pressBeat, cueOnA, want, onset, (onset - std::round (onset)) * 500.0,
                             (early ? (before < 0.01f ? juce::String ("silence (attend le temps, ") + juce::String (B.snapWaitMs.load(), 0) + " ms)" : juce::String ("B JOUE AVANT SON CUE ") + juce::String (before, 3) + " attente " + juce::String (B.snapWaitMs.load(), 0) + " ms") : juce::String ("entre dans le temps")).toRawUTF8(), ok ? "ok" : "ECHEC");
            }
        }
        std::printf ("CALAGE SYNC : %s\n", fails == 0 ? "TOUT OK" : (juce::String (fails) + " ECHEC(S)").toRawUTF8());
        return fails == 0 ? 0 : 1;
    }

    int runDJSelfTest()
    {
        if (const auto cdir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_CLICK_TEST", {}); cdir == "snap")
            return runSnapTest();
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_CLICK_TEST", {}) == "backspin")
            return runBackspinTest();
        if (const auto cdir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_CLICK_TEST", {}); cdir.isNotEmpty())
            return runClickTest (cdir);
        const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_DJ_TEST", {});
        if (dir.isEmpty()) return -1;
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        DJEngine dj;
        const double sr = 44100.0; const int bs = 512;
        dj.prepare (sr, bs);

        for (int d = 0; d < 2; ++d)
        {
            const auto path = juce::SystemStats::getEnvironmentVariable (d == 0 ? "PUSHDJ_TEST_TRACK_A" : "PUSHDJ_TEST_TRACK_B", {});
            if (path.isEmpty()) continue;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            auto t = loadTrack (juce::File (path), fm);
            if (t == nullptr) { std::printf ("echec chargement %s\n", path.toRawUTF8()); continue; }
            std::printf ("Deck %c : %s — %s | %.2f BPM, 1er temps %.3f s | %s (%s) | %.1f LUFS | energie %d | %.0f ms\n",
                         'A' + d, t->artist.toRawUTF8(), t->title.toRawUTF8(), t->bpm, t->firstBeat,
                         Keys::name (t->key).toRawUTF8(), Keys::camelot (t->key).toRawUTF8(), t->lufs, t->energy,
                         juce::Time::getMillisecondCounterHiRes() - t0);
            for (auto& p : t->phrases)
                std::printf ("   %6.1f - %6.1f s  %s\n", p.start, p.end, phraseName (p.type).toRawUTF8());
            dj.deck (d).setTrack (t);
            dj.deck (d).autoGain = t->autoGainDb();
            std::printf ("   pic %.2f -> auto-gain %+.1f dB\n", t->peak, t->autoGainDb());
        }
        auto& A = dj.deckA; auto& B = dj.deckB;
        if (! A.hasTrack()) return 1;

        juce::AudioBuffer<float> out (2, (int) (sr * 120));
        out.clear();
        juce::AudioBuffer<float> cue (2, bs), daw (2, bs);
        daw.clear();
        int pos = 0;
        double clock = 0, bpm = A.getTrack()->bpm > 0 ? A.getTrack()->bpm : 120.0;
        dj.setMaster (0);

        auto run = [&] (const char* label, double seconds)
        {
            const int total = (int) (seconds * sr);
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            float peak = 0; bool bad = false;
            for (int done = 0; done < total && pos + bs <= out.getNumSamples(); done += bs)
            {
                auto t = A.getTrack();
                if (t != nullptr && t->bpm > 0) bpm = t->bpm * A.tempoFactor (bpm);
                float* L = out.getWritePointer (0, pos); float* R = out.getWritePointer (1, pos);
                dj.process (L, R, cue.getWritePointer (0), cue.getWritePointer (1), daw.getReadPointer (0), daw.getReadPointer (1),
                            nullptr, nullptr, bs, bpm, clock);
                // horloge suit le master (comme AudioEngine::followMasterDeck)
                clock += bs / sr * bpm / 60.0;
                double diff = A.beatPhase() - (clock - std::floor (clock));
                if (diff > 0.5) diff -= 1; if (diff < -0.5) diff += 1;
                clock += std::abs (diff) > 0.2 ? diff : diff * 0.08;
                for (int i = 0; i < bs; ++i)
                {
                    if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) bad = true;
                    peak = std::max ({ peak, std::abs (L[i]), std::abs (R[i]) });
                }
                pos += bs;
            }
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            std::printf ("%-28s pic %.2f  %s  charge %.1f %%  (pos A %.2f s, B %.2f s)\n", label, peak, bad ? "NaN!" : "ok",
                         100.0 * ms / (seconds * 1000.0), A.positionSeconds(), B.positionSeconds());
        };

        dj.crossfader = -1.0f;
        A.seekSeconds (40.0);
        A.playPause();
        run ("A lecture normale", 4);
        A.tempoSlider = 0.5f;                       // +4 %
        run ("A +4% Master Tempo", 4);
        A.keyShift = 2;
        run ("A Key Shift +2", 3);
        A.keyShift = 0; A.keyLock = false;
        run ("A +4% sans Master Tempo", 3);
        A.keyLock = true; A.tempoSlider = 0.0f;

        const auto& b1 = padFxBank (0); const auto& b2 = padFxBank (1);
        for (int k : { 0, 2, 4, 7 }) { A.padFxDown (b1[k].type, b1[k].beats); run (b1[k].name, 1.5); A.padFxUp(); run ("  relachement", 1.0); }
        for (int k : { 0, 2, 4, 6 }) { A.padFxDown (b2[k].type, b2[k].beats); run (b2[k].name, 1.5); A.padFxUp(); run ("  relachement", 1.0); }
        A.slip = true; A.setReverse (true); run ("Slip + Reverse", 2); A.setReverse (false); run ("  retour slip", 1); A.slip = false;
        A.padFxDown (b2[7].type, b2[7].beats); run (b2[7].name, 1.5); A.padFxUp();
        if (! A.playing.load()) A.playPause();
        run ("  reprise", 1);

        for (int c = 0; c < (int) ColorFxType::NumTypes; ++c)
        {
            dj.colorFx = c; A.filter = 0.6f;
            run (colorFxName ((ColorFxType) c).toRawUTF8(), 1.5);
        }
        A.filter = 0.0f; dj.colorFx = 0;

        dj.fxTarget = 2;
        for (int f = 0; f < (int) BeatFxType::NumTypes; ++f)
        {
            dj.fxType = f; dj.fxOn = true; dj.fxLevel = 0.6f;
            run (("Beat FX " + beatFxName ((BeatFxType) f)).toRawUTF8(), 1.5);
        }
        for (int tg : { 0, 3 })
        {
            dj.fxType = 1; dj.fxTarget = tg; dj.fxOn = true; dj.fxLevel = 0.6f;
            run (tg == 0 ? "Beat FX sur deck A" : "Beat FX sur A + B", 1.5);
        }
        dj.fxTarget = 2;
        dj.fxOn = false;

        if (B.hasTrack())
        {
            B.seekSeconds (std::min (20.0, B.getTrack()->lengthSeconds() * 0.3));
            B.setSync (true, clock - std::floor (clock));
            B.playPause();
            for (int i = 0; i <= 10; ++i) { dj.crossfader = -1.0f + i * 0.2f; run ("transition A>B", 0.6); }
            const double phA = A.beatPhase(), phB = B.beatPhase();
            std::printf ("Phase A %.3f / B %.3f (ecart %.1f ms)\n", phA, phB,
                         1000.0 * std::abs (phA - phB) * 60.0 / bpm);

            // ---- BOUCLES : longueur, réglage IN / OUT, déplacement, LOOP SYNC entre les deux decks ----
            int lf = 0;
            auto check = [&] (const char* what, bool ok) { std::printf ("  %-44s %s\n", what, ok ? "ok" : "ECHEC"); if (! ok) ++lf; };
            auto near = [] (double a, double b) { return std::abs (a - b) < 0.01; };
            A.setLoopBeats (4);
            check ("A boucle 4 temps", near (A.loopBeats(), 4.0) && A.loopActive.load());
            run ("A en boucle", 6);
            {
                const double p = A.positionSeconds();
                check ("A reste dans la boucle", p >= A.loopStart.load() - 0.01 && p <= A.loopEnd.load() + 0.01);
            }
            const double st0 = A.loopStart.load();
            A.moveLoopIn (1);   check ("IN +1 temps -> 3 temps", near (A.loopBeats(), 3.0));
            A.moveLoopOut (1);  check ("OUT +1 temps -> 4 temps", near (A.loopBeats(), 4.0));
            A.moveLoopIn (-1);  A.moveLoopOut (-1);
            check ("IN / OUT -1 -> retour au depart", near (A.loopStart.load(), st0) && near (A.loopBeats(), 4.0));
            A.moveLoop (2);     check ("deplacer +2 temps", near (A.loopStart.load() - st0, 2 * A.getTrack()->beatSeconds()) && near (A.loopBeats(), 4.0));
            A.scaleLoop (0.5);  check ("x 1/2 -> 2 temps", near (A.loopBeats(), 2.0));
            A.scaleLoop (2.0);  check ("x 2 -> 4 temps", near (A.loopBeats(), 4.0));
            run ("A boucle reglee", 3);
            B.loopSyncTo (A);
            check ("LOOP SYNC B : meme longueur que A", near (B.loopBeats(), A.loopBeats()));
            run ("A + B en boucle (LOOP SYNC)", 8);
            {
                auto inLoop = [] (const Deck& d)
                {
                    auto t = d.getTrack();
                    const double base = (d.loopStart.load() - t->firstBeat) / t->beatSeconds();
                    return std::fmod (d.beatPosition() - base + 1000.0 * d.loopBeats(), d.loopBeats());
                };
                const double pa = inLoop (A), pb = inLoop (B);
                double e = std::abs (pa - pb); e = std::min (e, A.loopBeats() - e);
                std::printf ("  position dans la boucle : A %.3f / B %.3f temps (ecart %.1f ms)\n", pa, pb, e * 60000.0 / bpm);
                check ("A et B bouclent ensemble", e < 0.03);
                const double p = B.positionSeconds();
                check ("B reste dans sa boucle", p >= B.loopStart.load() - 0.01 && p <= B.loopEnd.load() + 0.01);
            }
            // ---- B (en SYNC) devient MASTER : il garde le BPM qu'il jouait, pas celui de son fader ----
            {
                const float s0 = B.tempoSlider.load(), r0 = B.tempoRange.load();
                B.tempoSlider = 0.0f;                               // fader au BPM d'origine du morceau
                const double before = B.effectiveBpm (bpm);
                dj.setMaster (1);
                const double after = B.effectiveBpm (bpm);
                std::printf ("  B SYNC -> MASTER : %.2f -> %.2f BPM (morceau %.2f)\n", before, after, B.getTrack()->bpm);
                check ("B devenu MASTER garde son BPM", std::abs (after - before) < 0.02);
                dj.setMaster (0);
                check ("B redevient SYNC sur A", std::abs (B.effectiveBpm (bpm) - bpm) < 0.001);
                B.tempoSlider = s0; B.tempoRange = r0;
            }
            // ---- toujours sur la grille : boucle décalée de 0.3 temps, chaque réglage la recale ----
            {
                auto t = A.getTrack();
                auto onGrid = [&] (double sec, double res)
                {
                    const double b = (sec - t->firstBeat) / (t->beatSeconds() * res);
                    return std::abs (b - std::round (b)) < 0.002;
                };
                const double bsec = t->beatSeconds();
                const double s0 = A.loopStart.load(), e0 = A.loopEnd.load();
                A.loopStart = s0 + 0.3 * bsec; A.loopEnd = e0 + 0.3 * bsec;
                A.moveLoop (1);     check ("GRILLE : deplacer recale le bloc", onGrid (A.loopStart.load(), 1) && onGrid (A.loopEnd.load(), 1) && near (A.loopBeats(), 4.0));
                A.loopEnd = A.loopEnd.load() + 0.3 * bsec;
                A.moveLoopOut (-1); check ("GRILLE : OUT recale", onGrid (A.loopEnd.load(), 1));
                A.loopStart = A.loopStart.load() + 0.2 * bsec;
                A.moveLoopIn (0.25); check ("GRILLE : IN 1/4 de temps recale", onGrid (A.loopStart.load(), 0.25));
                A.moveLoopIn (-0.25); A.moveLoop (-1); A.moveLoop (1);
                check ("GRILLE : bloc toujours sur les temps", onGrid (A.loopStart.load(), 1) && onGrid (A.loopEnd.load(), 1));
                A.loopStart = s0; A.loopEnd = e0;
            }
            A.reloopExit(); B.reloopExit();
            check ("sortie des boucles", ! A.loopActive.load() && ! B.loopActive.load());
            run ("sortie de boucle", 2);
            {
                // LOOP IN / OUT et boucle auto : toujours sur la grille, même QUANTIZE coupé
                auto t = A.getTrack();
                auto onGrid = [&] (double sec) { const double b = (sec - t->firstBeat) / t->beatSeconds(); return std::abs (b - std::round (b)) < 0.002; };
                const bool q = A.quantize.load();
                A.quantize = false;
                run ("(entre deux temps)", 0.37);
                A.loopIn();
                run ("LOOP IN sans quantize", 1.3);
                A.loopOut();
                check ("GRILLE : LOOP IN / OUT sans quantize", A.loopActive.load() && onGrid (A.loopStart.load()) && onGrid (A.loopEnd.load()));
                A.reloopExit();
                run ("(entre deux temps)", 0.41);
                A.beatLoop (2);
                check ("GRILLE : boucle 2 temps sans quantize", A.loopActive.load() && onGrid (A.loopStart.load()) && near (A.loopBeats(), 2.0));
                A.reloopExit();
                A.quantize = q;
            }
            // ---- SYNC : un deck lancé se cale sur celui qui joue (master ou non) : au TEMPS ; en boucle, à la MESURE ----
            {
                auto barOf = [] (const Deck& d) { const double b = d.beatPosition(); return b - 4.0 * std::floor (b / 4.0); };
                auto gap = [&] (double period)
                {
                    double e = std::fmod (std::abs (barOf (A) - barOf (B)), period);
                    return std::min (e, period - e);
                };
                const bool syncA = A.syncOn.load();
                if (! A.playing.load()) A.playPause();
                if (! B.playing.load()) B.playPause();
                B.syncOn = true;
                auto relaunch = [&] (Deck& d, double offsetBeats, bool loop)
                {
                    d.playPause();
                    d.seekSeconds (d.positionSeconds() + offsetBeats * d.getTrack()->beatSeconds());
                    run ("(pause, decale)", 0.05);
                    if (loop) d.beatLoop (4);
                    d.playPause();
                };
                auto barShift = [&] { const double d = barOf (B) - barOf (A); return (int) std::round (d - 4.0 * std::floor (d / 4.0)) % 4; };
                const int k0 = barShift();
                relaunch (B, 1.37, false);
                run ("B relance (SYNC, pas master)", 0.3);
                std::printf ("  mesure A %.3f / B %.3f temps\n", barOf (A), barOf (B));
                check ("B (pas master) cale sur le TEMPS de A", gap (1.0) < 0.03);
                check ("B garde son decalage de 1 temps (pas de calage a la mesure)", barShift() == (k0 + 1) % 4);
                A.syncOn = true;
                relaunch (A, 2.61, false);
                run ("A relance (SYNC, MASTER)", 0.3);
                std::printf ("  mesure A %.3f / B %.3f temps\n", barOf (A), barOf (B));
                check ("A (MASTER) cale sur le TEMPS de B", gap (1.0) < 0.03);
                // en boucle : à la MESURE
                relaunch (B, 1.37, true);
                run ("B relance en boucle 4 temps", 0.4);
                std::printf ("  mesure A %.3f / B %.3f temps (boucle B %s)\n", barOf (A), barOf (B), B.loopActive.load() ? "oui" : "non");
                check ("B en boucle cale sur la MESURE de A", gap (4.0) < 0.03);
                check ("B reste dans sa boucle", B.loopActive.load() && B.positionSeconds() >= B.loopStart.load() - 0.01
                                                  && B.positionSeconds() <= B.loopEnd.load() + 0.01);
                B.reloopExit();
                A.syncOn = syncA;
            }
            std::printf ("BOUCLES : %s\n", lf == 0 ? "TOUT OK" : "ECHECS");
        }

        // ---- CASQUE SEUL : le deck quitte la salle mais reste au casque ; désactivé, il revient ----
        if (B.hasTrack())
        {
            const float oldX = dj.crossfader.load(), oldHm = dj.headphoneMix.load();
            dj.crossfader = 1.0f; dj.headphoneMix = 0.0f;           // seul B en salle
            A.fader = 0.0f; B.fader = 1.0f;
            if (! B.playing.load()) B.playPause();
            auto measure = [&] (float& mst, float& hp)
            {
                mst = hp = 0;
                juce::AudioBuffer<float> m (2, bs);
                for (int k = 0; k < 40; ++k)
                {
                    dj.process (m.getWritePointer (0), m.getWritePointer (1), cue.getWritePointer (0), cue.getWritePointer (1),
                                daw.getReadPointer (0), daw.getReadPointer (1), nullptr, nullptr, bs, bpm, clock);
                    if (k > 2) { mst = std::max (mst, m.getMagnitude (0, bs)); hp = std::max (hp, cue.getMagnitude (0, bs)); }
                }
            };
            float m0, h0, m1, h1, m2, h2;
            measure (m0, h0);
            B.pfl = true; B.cueOnly = true;
            measure (m1, h1);
            B.pfl = false; B.cueOnly = false;
            measure (m2, h2);
            const bool ok = m0 > 0.05f && m1 < 0.0005f && h1 > 0.05f && m2 > 0.05f && h2 < 0.0005f;
            std::printf ("CASQUE SEUL : salle %.3f -> %.4f (casque %.3f) -> retour salle %.3f (casque %.4f)  %s\n", m0, m1, h1, m2, h2, ok ? "ok" : "ECHEC");
            // ---- EQ : bandes ON / OFF (deck et master), filtre ON / OFF ----
            {
                float ref, h, mk, mm, dk, f1, f0;
                measure (ref, h);
                B.killLow = true; B.killMid = true; B.killHi = true; measure (dk, h);
                B.killLow = false; B.killMid = false; B.killHi = false;
                dj.mKillLow = true; dj.mKillMid = true; dj.mKillHi = true; measure (mk, h);
                dj.mKillLow = false; dj.mKillMid = false; dj.mKillHi = false;
                { const bool lim = dj.limiterOn.load(); dj.limiterOn = false; dj.mEqLow = 12.0f; measure (mm, h); dj.mEqLow = 0.0f; dj.limiterOn = lim; }
                B.filter = -1.0f; measure (f1, h);
                B.filterOn = false; measure (f0, h);
                B.filter = 0.0f; B.filterOn = true;
                const bool ok = dk < ref * 0.1f && mk < ref * 0.1f && mm > ref * 1.2f && f1 < ref * 0.3f && f0 > ref * 0.7f;
                std::printf ("EQ : ref %.3f | B tout OFF %.4f | MASTER tout OFF %.4f | MASTER LOW +12 %.3f | filtre ferme %.3f, filtre OFF %.3f  %s\n",
                             ref, dk, mk, mm, f1, f0, ok ? "ok" : "ECHEC");
            }
            dj.crossfader = oldX; dj.headphoneMix = oldHm;
        }

        out.setSize (2, pos, true);
        juce::File f (dir + "/dj_test.wav");
        f.deleteFile();
        if (auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream()))
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (juce::WavAudioFormat().createWriterFor (os.get(), sr, 2, 24, {}, 0)))
            {
                os.release();
                w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
            }
        std::printf ("ecrit %s\n", f.getFullPathName().toRawUTF8());
        return 0;
    }
}

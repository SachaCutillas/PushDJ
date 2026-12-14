// Test du deck LIVE (développement) : PUSHDJ_LIVE_TEST=1 [PUSHDJ_LIVE_CAPTURE=<nom de l'application>]
//  1. hors ligne : un morceau synthétique (124 BPM) est "capturé" bloc par bloc pendant qu'un deck le lit à +8 %
//     (Master Tempo) : le deck doit attendre à la tête d'enregistrement sans s'arrêter, puis s'arrêter à la fin.
//  2. analyse partielle (10 s) : BPM attendu ~124.
//  3. option : vraie capture Core Audio de l'application nommée pendant 4 s.
#include "../DJ/LiveCapture.h"

namespace pushdj
{
    int runLiveSelfTest()
    {
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVE_TEST", {}).isEmpty()) return -1;
        int failures = 0;
        auto check = [&] (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK  " : "ECHEC", what); if (! ok) ++failures; };

        const double sr = 48000.0;
        const int bs = 512;
        const double bpm = 124.0;
        const int total = (int) (sr * 90);
        juce::AudioBuffer<float> src (2, total);
        {
            juce::Random rnd (7);
            const double beat = 60.0 / bpm;
            for (int i = 0; i < total; ++i)
            {
                const double t = i / sr;
                const double inBeat = std::fmod (t, beat);
                const float kick = (float) (std::sin (juce::MathConstants<double>::twoPi * (50.0 + 80.0 * std::exp (-inBeat * 30.0)) * inBeat) * std::exp (-inBeat * 9.0));
                const double off = std::fmod (t + beat * 0.5, beat);
                const float hat = (rnd.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-off * 60.0) * 0.25f;
                const float pad = 0.08f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * t);
                src.setSample (0, i, 0.7f * kick + hat + pad);
                src.setSample (1, i, 0.7f * kick + hat + pad);
            }
        }

        // ---- 1. lecture derrière l'enregistrement ----
        Track::Ptr t = new Track();
        t->sampleRate = sr;
        t->audio.setSize (2, total);
        t->audio.clear();
        t->wLow.assign ((size_t) (total / Track::hop + 1), 0);
        t->wMid = t->wLow; t->wHigh = t->wLow;
        t->bpm = bpm;
        t->liveFrames = 0;
        t->liveRecording = true;

        Deck deck (0);
        deck.prepare (sr, bs);
        deck.setTrack (t);
        int written = 0;
        auto write = [&] (int n)
        {
            n = std::min (n, total - written);
            if (n <= 0) return;
            t->audio.copyFrom (0, written, src, 0, written, n);
            t->audio.copyFrom (1, written, src, 1, written, n);
            written += n;
            t->liveFrames.store (written, std::memory_order_release);
        };
        write ((int) (sr * 5));              // 5 s d'avance au départ
        deck.keyLock = true;
        deck.tempoRange = 0.08f;
        deck.tempoSlider = 1.0f;             // +8 % : on consomme l'avance (épuisée après ~62 s)
        deck.playing = true;

        juce::AudioBuffer<float> out (2, bs);
        bool sawStarve = false, stoppedEarly = false, overran = false;
        double firstStarveAt = -1;
        double energyBefore = 0;
        int blocksBefore = 0;
        const int blocks = (int) (sr * 80 / bs);
        for (int b = 0; b < blocks; ++b)
        {
            write (bs);
            deck.render (out.getWritePointer (0), out.getWritePointer (1), bs, 120.0, -1.0, ColorFxType::Filter);
            if (! deck.playing.load()) stoppedEarly = true;
            if (deck.positionSeconds() * sr > t->frames()) overran = true;
            if (deck.starved.load() && ! sawStarve) { sawStarve = true; firstStarveAt = b * bs / sr; }
            if (! sawStarve && b * bs / sr > 2.0) { energyBefore += out.getRMSLevel (0, 0, bs); ++blocksBefore; }
        }
        std::printf ("     avance au depart 5 s, lecture +8 %% : premiere attente a %.1f s (theorie ~62 s)\n", firstStarveAt);
        check (sawStarve, "le deck rattrape l'enregistrement et attend (ATTENTE)");
        check (firstStarveAt > 55 && firstStarveAt < 70, "moment de l'attente coherent avec l'avance");
        check (! stoppedEarly, "le deck ne s'arrete pas pendant la capture");
        check (! overran, "la lecture ne depasse jamais l'enregistrement");
        check (blocksBefore > 0 && energyBefore / blocksBefore > 0.05, "du son sort tant qu'il reste de l'avance");

        // fin de capture : le morceau devient un morceau ordinaire, le deck s'arrête au bout
        t->liveRecording = false;
        for (int b = 0; b < 200 && deck.playing.load(); ++b)
            deck.render (out.getWritePointer (0), out.getWritePointer (1), bs, 120.0, -1.0, ColorFxType::Filter);
        check (! deck.playing.load(), "capture terminee : le deck s'arrete a la fin");
        check (std::abs (deck.liveMarginSeconds()) < 0.2, "avance nulle a la fin");

        // ---- 2. analyse partielle ----
        {
            Track::Ptr a = new Track();
            a->sampleRate = sr;
            a->audio.makeCopyOf (src);
            a->liveFrames = (int) (sr * 10);
            const auto res = analyseTrackRange (*a, a->frames());
            std::printf ("     analyse sur 10 s : %.2f BPM, 1er temps %.3f s\n", res.bpm, res.firstBeat);
            check (std::abs (res.bpm - bpm) < 0.6, "BPM detecte apres 10 s de capture");
        }

        // ---- 3. vraie capture (facultatif) ----
        const auto app = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVE_CAPTURE", {});
        if (app.isNotEmpty())
        {
            std::printf ("     sources audio :\n");
            const auto sources = LiveCapture::listSources();
            const LiveSource* pick = nullptr;
            for (auto& s : sources)
            {
                std::printf ("       %s %s (%d processus)%s\n", s.playing ? "[joue]" : "      ", s.name.toRawUTF8(), (int) s.processObjects.size(), s.isSpotify ? " spotify" : "");
                if (pick == nullptr && s.name.containsIgnoreCase (app)) pick = &s;
            }
            check (pick != nullptr, "source demandee trouvee");
            if (pick != nullptr)
            {
                LiveCapture cap;
                juce::String err;
                auto lt = cap.start (*pick, 60.0, err);
                check (lt != nullptr, ("demarrage de la capture " + err).toRawUTF8());
                if (lt != nullptr)
                {
                    juce::Thread::sleep (4000);
                    cap.stop();
                    const int n = lt->frames();
                    const float pk = n > 0 ? std::max (lt->audio.getMagnitude (0, 0, n), lt->audio.getMagnitude (1, 0, n)) : 0.0f;
                    std::printf ("     capture : %.2f s a %.0f Hz, crete %.3f, encore coupee : %s\n", n / lt->sampleRate, lt->sampleRate, pk, cap.isHolding() ? "oui" : "non");
                    check (n > lt->sampleRate * 3.5, "environ 4 s capturees");
                    check (pk > 0.001f, "signal non nul (sinon : autorisation Enregistrement audio refusee ?)");
                    check (! lt->liveRecording.load(), "stop : le morceau n'est plus en enregistrement");
                    cap.release();
                    check (! cap.isHolding(), "release : le son est rendu a l'application");
                }
            }
        }

        std::printf (failures == 0 ? "\nTous les tests LIVE passent\n" : "\n%d test(s) en echec\n", failures);
        return failures == 0 ? 0 : 1;
    }
}

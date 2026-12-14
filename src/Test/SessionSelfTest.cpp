// Test hors ligne de la session par-dessus un set DJ (développement) :
// PUSHDJ_SESSION_TEST=<dossier> PUSHDJ_TEST_TRACK_A=<morceau>
// Vérifie : analyse d'une boucle, lancement calé sur la mesure du deck MASTER, boucle étirée qui reste
// sur les temps du morceau, arrêt en BASCULE (à la mesure) et en MAINTIEN (immédiat), notes coupées par STOP.
#include "../Core/Studio.h"

namespace pushdj
{
    int runSessionSelfTest (Studio& studio)
    {
        const auto dirName = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SESSION_TEST", {});
        if (dirName.isEmpty()) return -1;
        const juce::File dir (dirName);
        dir.createDirectory();
        auto& eng = studio.engine;
        auto& dj = studio.dj;
        auto& project = studio.project;

        // le moteur est piloté à la main (pas par la carte son)
        studio.deviceManager.removeAudioCallback (&eng);
        studio.deviceManager.closeAudioDevice();
        eng.prepareAll();
        const double sr = eng.getSampleRate();

        // ---- boucle de test : 2 mesures à 120 BPM, un clic par temps + un La tenu ----
        const juce::File loopFile = dir.getChildFile ("testloop_120bpm.wav");
        {
            const double lsr = 44100.0;
            const int len = (int) (lsr * 4.0);
            juce::AudioBuffer<float> b (2, len);
            b.clear();
            juce::Random rnd (1);
            for (int beat = 0; beat < 8; ++beat)
                for (int i = 0; i < (int) (lsr * 0.012); ++i)
                    b.addSample (0, (int) (beat * lsr * 0.5) + i, (rnd.nextFloat() * 2 - 1) * 0.9f * std::exp (-i / (lsr * 0.003f)));
            for (int i = 0; i < len; ++i)
            {
                const float t = (float) (i / lsr);
                b.addSample (0, i, 0.12f * (std::sin (juce::MathConstants<float>::twoPi * 220.0f * t)
                                          + 0.5f * std::sin (juce::MathConstants<float>::twoPi * 261.63f * t)
                                          + 0.5f * std::sin (juce::MathConstants<float>::twoPi * 329.63f * t)));
            }
            b.copyFrom (1, 0, b, 0, 0, len);
            loopFile.deleteFile();
            std::unique_ptr<juce::OutputStream> os (loopFile.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (os.get(), lsr, 2, 16, {}, 0));
            if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, len); }
        }

        // ---- deck A = morceau de référence, MASTER ----
        const auto path = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_A", {});
        auto t = loadTrack (juce::File (path), studio.formats);
        if (t == nullptr) { std::printf ("morceau introuvable\n"); return 1; }
        dj.deckA.setTrack (t);
        dj.deckA.seekSeconds (31.3);
        dj.deckA.playPause();
        dj.setMaster (0);
        SamplerProcessor::setKey = dj.deckA.effectiveKey (project.bpm.load());
        std::printf ("Deck A : %s  %.2f BPM  %s (%s)\n", t->title.toRawUTF8(), t->bpm, Keys::name (t->key).toRawUTF8(), Keys::camelot (t->key).toRawUTF8());

        juce::AudioBuffer<float> rec (2, (int) (sr * 40));
        rec.clear();
        int recPos = 0;
        juce::AudioBuffer<float> io (2, 64);
        juce::AudioIODeviceCallbackContext ctx {};
        auto step = [&] (int n)
        {
            float* outs[2] = { io.getWritePointer (0), io.getWritePointer (1) };
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, n, ctx);
            if (recPos + n <= rec.getNumSamples())
            {
                rec.copyFrom (0, recPos, io, 0, 0, n);
                rec.copyFrom (1, recPos, io, 1, 0, n);
                recPos += n;
            }
        };
        auto runSeconds = [&] (double s, std::function<void()> each = {})
        {
            const int chunks = (int) (s * sr / 64);
            for (int i = 0; i < chunks; ++i) { step (64); if (each) each(); }
        };
        auto barPhaseMs = [&]   // écart (ms) entre maintenant et la mesure du deck A la plus proche
        {
            const double b = dj.deckA.beatPosition();
            double ph = b - 4.0 * std::floor (b / 4.0);
            if (ph > 2.0) ph -= 4.0;
            return ph * 60.0 / project.bpm.load() * 1000.0;
        };
        auto beatPhaseMs = [&]
        {
            double ph = dj.deckA.beatPhase();
            if (ph > 0.5) ph -= 1.0;
            return ph * 60.0 / project.bpm.load() * 1000.0;
        };

        runSeconds (2.0);
        std::printf ("DAW suit le deck master : %.2f BPM\n", project.bpm.load());

        // ---- analyse + clip ----
        studio.addSoundToSession (loopFile, -1, 0);
        auto* ch = project.selected();
        auto* sp = ch != nullptr ? dynamic_cast<SamplerProcessor*> (ch->processor.get()) : nullptr;
        if (sp == nullptr || sp->getSample() == nullptr) { std::printf ("echec ajout a la session\n"); return 1; }
        const auto smp = sp->getSample();
        std::printf ("Boucle analysee : boucle=%d  %.2f BPM  %d temps  tonalite %s  | warp=%d suivre=%d transpo %+d\n",
                     (int) smp->isLoop, smp->loopBpm, smp->loopBeats, smp->key >= 0 ? Keys::name (smp->key).toRawUTF8() : "-",
                     (int) sp->isWarp(), (int) sp->isKeyFollow(), sp->keyTranspose());
        const int idx = project.selectedChannel;
        ch->volume = 0.8f;
        int fails = 0;

        // ---- BASCULE : lancement ----
        runSeconds (0.77);
        studio.sessionPad (idx, 0, true);
        studio.sessionPad (idx, 0, false);
        bool started = false; double startErr = 0; double waitMs = 0;
        std::vector<double> onsetErr;
        float prevMag = 0;
        int quiet = 0;
        runSeconds (12.0, [&]
        {
            const float mag = ch->buffer.getMagnitude (0, 0, 64);
            if (! started) waitMs += 64.0 / sr * 1000.0;
            if (! started && mag > 0.02f) { started = true; startErr = barPhaseMs(); }
            // clic = forte montée après un passage calme
            if (started && mag > 0.35f && prevMag < 0.25f && quiet > 20) { onsetErr.push_back (beatPhaseMs()); quiet = 0; }
            quiet = mag < 0.25f ? quiet + 1 : 0;
            prevMag = mag;
        });
        double meanAbs = 0, maxAbs = 0;
        for (double e : onsetErr) { meanAbs += std::abs (e); maxAbs = std::max (maxAbs, std::abs (e)); }
        if (! onsetErr.empty()) meanAbs /= (double) onsetErr.size();
        std::printf ("BASCULE lancement : attente %.0f ms, depart a %+.1f ms de la mesure du deck A  %s\n", waitMs, startErr,
                     std::abs (startErr) < 15 ? "ok" : "ECHEC");
        if (std::abs (startErr) >= 15) ++fails;
        std::printf ("Boucle etiree 120 -> %.2f BPM : %d temps mesures, ecart moyen %.1f ms, max %.1f ms  %s\n",
                     project.bpm.load(), (int) onsetErr.size(), meanAbs, maxAbs, (maxAbs < 25 && onsetErr.size() > 10) ? "ok" : "ECHEC");
        if (! (maxAbs < 25 && onsetErr.size() > 10)) ++fails;

        // ---- BASCULE : arrêt à la mesure ----
        studio.sessionPad (idx, 0, true);
        studio.sessionPad (idx, 0, false);
        double stopErr = 1e9; bool stopped = false;
        runSeconds (4.0, [&] { if (! stopped && ch->playingScene.load() < 0) { stopped = true; stopErr = barPhaseMs(); } });
        runSeconds (0.1);
        const float after = ch->buffer.getMagnitude (0, 0, 64);
        std::printf ("BASCULE arret : a %+.1f ms de la mesure, niveau apres %.4f  %s\n", stopErr, after, (std::abs (stopErr) < 15 && after < 0.001f) ? "ok" : "ECHEC");
        if (! (std::abs (stopErr) < 15 && after < 0.001f)) ++fails;

        // ---- MAINTIEN ----
        ch->launchMode = 1;
        runSeconds (0.33);
        studio.sessionPad (idx, 0, true);
        double gateWait = 0; bool gOn = false;
        runSeconds (1.0, [&] { if (! gOn) { gateWait += 64.0 / sr * 1000.0; if (ch->buffer.getMagnitude (0, 0, 64) > 0.02f) gOn = true; } });
        studio.sessionPad (idx, 0, false);
        double relMs = 0; bool silent = false;
        runSeconds (0.5, [&] { if (! silent) { relMs += 64.0 / sr * 1000.0; if (ch->buffer.getMagnitude (0, 0, 64) < 0.0005f) silent = true; } });
        const double sixteenth = 60.0 / project.bpm.load() / 4.0 * 1000.0;
        std::printf ("MAINTIEN : son apres %.0f ms (max une double-croche = %.0f ms), silence %.0f ms apres le relachement  %s\n",
                     gateWait, sixteenth, relMs, (gOn && gateWait <= sixteenth + 10 && silent && relMs < 30) ? "ok" : "ECHEC");
        if (! (gOn && gateWait <= sixteenth + 10 && silent && relMs < 30)) ++fails;

        // ---- CASQUE : le clip pré-écouté part au casque seulement ----
        {
            const int oldCue = eng.cueOutPair.load();
            const float oldHp = dj.headphoneMix.load(), oldFader = dj.deckA.fader.load();
            eng.cueOutPair = -2;               // split : G = façade (mono), D = casque (mono)
            dj.headphoneMix = 0.0f;            // casque = cue seulement
            dj.deckA.fader = 0.0f;             // façade : rien d'autre que la session
            dj.deckA.pfl = false;
            ch->launchMode = 0;
            ch->preCue = true;
            eng.cueDelayMs = 100.0f;           // enceinte Bluetooth : casque retardé de 100 ms
            studio.sessionPad (idx, 0, true);
            studio.sessionPad (idx, 0, false);
            double tSrc = -1, tCue = -1, tNow = 0;
            runSeconds (3.0, [&]
            {
                tNow += 64.0 / sr * 1000.0;
                if (tSrc < 0 && ch->buffer.getMagnitude (0, 0, 64) > 0.02f) tSrc = tNow;
                if (tCue < 0 && io.getMagnitude (1, 0, 64) > 0.02f) tCue = tNow;
            });
            const double lag = tCue - tSrc;
            std::printf ("CASQUE retarde : %.1f ms (attendu 100)  %s\n", lag, (tSrc >= 0 && tCue >= 0 && std::abs (lag - 100.0) < 4.0) ? "ok" : "ECHEC");
            if (! (tSrc >= 0 && tCue >= 0 && std::abs (lag - 100.0) < 4.0)) ++fails;
            eng.cueDelayMs = 0.0f;
            float mainPk = 0, cuePk = 0;
            runSeconds (1.0, [&] { mainPk = std::max (mainPk, io.getMagnitude (0, 0, 64)); cuePk = std::max (cuePk, io.getMagnitude (1, 0, 64)); });
            ch->preCue = false;
            runSeconds (0.3);
            float mainPk2 = 0;
            runSeconds (1.0, [&] { mainPk2 = std::max (mainPk2, io.getMagnitude (0, 0, 64)); });
            const bool ok = cuePk > 0.05f && mainPk < 0.001f && mainPk2 > 0.05f;
            std::printf ("CASQUE : facade %.4f / casque %.3f pendant la pre-ecoute, facade %.3f apres  %s\n", mainPk, cuePk, mainPk2, ok ? "ok" : "ECHEC");
            if (! ok) ++fails;
            studio.sessionPad (idx, 0, true);
            studio.sessionPad (idx, 0, false);
            runSeconds (3.0);
            eng.cueOutPair = oldCue; dj.headphoneMix = oldHp; dj.deckA.fader = oldFader;
        }

        // ---- STOP : plus aucune note tenue ----
        eng.stop();
        runSeconds (0.2);
        studio.addSynthChannel();
        auto* syn = project.selected();
        {
            const juce::ScopedLock sl (project.lock);
            auto& p = project.addPattern ("tenue");
            p.lengthTicks = 4 * TICKS_PER_BAR;
            p.notes[syn->id] = { { 57, 0, 4 * TICKS_PER_BAR, 0.9f }, { 64, 0, 4 * TICKS_PER_BAR, 0.9f } };
            project.currentPatternId = p.id;
        }
        eng.playMode = PlayMode::Pattern;
        eng.play();
        runSeconds (1.5);
        const float playingLevel = syn->buffer.getMagnitude (0, 0, 64);
        eng.stop();
        runSeconds (2.5);
        const float stopLevel = syn->buffer.getMagnitude (0, 0, 64);
        std::printf ("STOP : synthe %.3f pendant la note, %.5f 2,5 s apres STOP  %s\n", playingLevel, stopLevel,
                     (playingLevel > 0.01f && stopLevel < 0.001f) ? "ok" : "ECHEC (note tenue)");
        if (! (playingLevel > 0.01f && stopLevel < 0.001f)) ++fails;

        // ---- rendu pour écoute ----
        const auto wav = dir.getChildFile ("session_test.wav");
        wav.deleteFile();
        std::unique_ptr<juce::OutputStream> os (wav.createOutputStream());
        if (std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (os.get(), sr, 2, 16, {}, 0)); w != nullptr)
        {
            os.release();
            w->writeFromAudioSampleBuffer (rec, 0, recPos);
        }
        std::printf ("%s -> %s\n", fails == 0 ? "TOUT OK" : "ECHECS", wav.getFullPathName().toRawUTF8());
        return fails;
    }
}

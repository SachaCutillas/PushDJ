#include "LiveEngine.h"

namespace pushdj
{
    LiveEngine::LiveEngine()
    {
        for (int s = 0; s < numStems; ++s)
        {
            decks[(size_t) s] = std::make_unique<Deck> (10 + s);
            auto& d = *decks[(size_t) s];
            d.keyLock = true;          // Master Tempo : le tempo suit le set sans changer la hauteur
            d.quantize = false;
            d.vinylMode = false;
            d.fader = 0.8f;
            playing[(size_t) s] = -1;
            queued[(size_t) s] = -1;
        }
        for (int v = 0; v < numVox; ++v)
        {
            vox[(size_t) v] = std::make_unique<Deck> (14 + v);
            auto& d = *vox[(size_t) v];
            d.keyLock = true;
            d.quantize = false;
            d.vinylMode = false;
            d.fader = 1.0f;
        }
    }

    LiveEngine::~LiveEngine() = default;

    void LiveEngine::setTracks (const std::array<Track::Ptr, numStems>& tracks, float autoGainDb)
    {
        stopAll (true);
        for (int s = 0; s < numStems; ++s)
        {
            auto& d = *decks[(size_t) s];
            d.setTrack (tracks[(size_t) s]);
            d.autoGain = autoGainDb;
            d.keyShift = keyShift.load();
            d.setSync (true, 0.0);
            playing[(size_t) s] = -1;
            queued[(size_t) s] = -1;
        }
        // les chops jouent le stem de voix
        voxStop();
        for (auto& v : vox) { v->setTrack (tracks[2]); v->autoGain = autoGainDb; v->setSync (true, 0.0); }
    }

    //==============================================================================
    void LiveEngine::voxPush (const VoxCmd& c)
    {
        const juce::SpinLock::ScopedLockType sl (voxLock);     // plusieurs écrivains possibles (MIDI, interface)
        int s1, n1, s2, n2;
        voxFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0) voxFifoBuf[(size_t) s1] = c;
        else if (n2 > 0) voxFifoBuf[(size_t) s2] = c;
        voxFifo.finishedWrite (n1 + n2);
    }

    void LiveEngine::voxTrigger (int id, double startSec, double lenSec, double quantBeats, int pitch, bool gate)
    {
        if (lenSec <= 0) return;
        voxQueuedId = id;
        voxPush ({ 1, id, startSec, lenSec, quantBeats, pitch, gate });
    }

    void LiveEngine::voxRelease (int id) { voxPush ({ 2, id }); }
    void LiveEngine::voxStop() { voxPush ({ 3 }); }

    void LiveEngine::voxStart (const VoxCmd& c, double clockBeats, double bpm)
    {
        // la voix libre (sinon la plus ancienne) ; l'autre se tait en fondu : une seule voix, comme un chanteur
        int v = voxNext;
        voxNext = (voxNext + 1) % numVox;
        for (int k = 0; k < numVox; ++k)
            if (k != v && voice[(size_t) k].id >= 0) { voice[(size_t) k].releasing = true; voice[(size_t) k].target = 0.0f; }
        auto& d = *vox[(size_t) v];
        auto t = d.getTrack();
        if (t == nullptr || t->bpm <= 0) return;
        // le chop part sur la grille : position = début + ce qui s'est écoulé depuis (le bloc en cours)
        const double into = (clockBeats - voxTarget) * 60.0 / bpm * (bpm / t->bpm);
        const double startPos = std::max (0.0, c.start + into);
        d.loopActive = false;
        d.seekSeconds (startPos);
        // SYNC au tempo du set sans recaler la phase du chop : décalage de phase gardé pour toute sa durée
        const double srcBeats = (c.start - t->firstBeat) / t->beatSeconds();
        auto& vv = voice[(size_t) v];
        vv.phaseOff = (srcBeats - std::floor (srcBeats)) - (voxTarget - std::floor (voxTarget));
        vv.id = c.id;
        vv.end = c.start + c.len;
        vv.gain = 1.0f; vv.target = 1.0f;
        vv.releasing = false;
        vv.gate = c.gate;
        d.keyShift = keyShift.load() + c.pitch;
        voxPitch[(size_t) v] = c.pitch;
        d.setSync (true, 0.0);
        d.playing = true;
        voxPlayingId = c.id;
        if (voxQueuedId.load() == c.id) voxQueuedId = -1;
    }

    void LiveEngine::voxRenderAll (int n, double bpm, double clockBeats, double masterPhase, int ks, float* oL, float* oR)
    {
        // commandes
        {
            int s1, n1, s2, n2;
            voxFifo.prepareToRead (voxFifo.getNumReady(), s1, n1, s2, n2);
            auto handle = [&] (const VoxCmd& c)
            {
                if (c.type == 1)
                {
                    voxPending = c;
                    voxWaiting = true;
                    voxReleasedEarly = false;
                    const double q = c.quant;
                    // tolérance : un pad tapé juste après la grille part tout de suite (au plus 30 ms, au plus 1/4 de la grille)
                    const double tol = std::min (0.03 * bpm / 60.0, q * 0.25);
                    voxTarget = q > 0 ? std::ceil ((clockBeats - tol) / q) * q : clockBeats;
                }
                else if (c.type == 2)
                {
                    if (voxWaiting && voxPending.id == c.id && voxPending.gate) voxReleasedEarly = true;
                    for (auto& v : voice) if (v.id == c.id && v.gate) { v.releasing = true; v.target = 0.0f; }
                }
                else if (c.type == 3)
                {
                    voxWaiting = false;
                    voxQueuedId = -1;
                    for (auto& v : voice) if (v.id >= 0) { v.releasing = true; v.target = 0.0f; }
                }
            };
            for (int i = 0; i < n1; ++i) handle (voxFifoBuf[(size_t) (s1 + i)]);
            for (int i = 0; i < n2; ++i) handle (voxFifoBuf[(size_t) (s2 + i)]);
            voxFifo.finishedRead (n1 + n2);
        }
        const double blockBeats = n * bpm / (60.0 * rate);
        if (voxWaiting && voxTarget < clockBeats + blockBeats)
        {
            voxWaiting = false;
            auto c = voxPending;
            if (voxReleasedEarly) c.len = std::min (c.len, 0.25 * 60.0 / bpm);   // tapé très court : une double-croche
            voxStart (c, clockBeats, bpm);
        }

        // rendu : relâchement de 20 ms en fin de chop ou au relâché (mode TENU)
        const float relStep = 1.0f / (float) std::max (1.0, 0.020 * rate);
        const float f = decks[2]->fader.load();                    // volume de la VOIX
        bool any = false;
        for (int v = 0; v < numVox; ++v)
        {
            auto& vv = voice[(size_t) v];
            auto& d = *vox[(size_t) v];
            if (vv.id < 0 && ! d.playing.load()) continue;
            if (vv.id >= 0 && ! vv.releasing && d.positionSeconds() >= vv.end - 0.020) { vv.releasing = true; vv.target = 0.0f; }
            const int want = ks + voxPitch[(size_t) v];
            if (d.keyShift.load() != want) d.keyShift = want;
            float* tL = tmp.getWritePointer (0); float* tR = tmp.getWritePointer (1);
            double ph = masterPhase + vv.phaseOff;
            ph -= std::floor (ph);
            d.render (tL, tR, n, bpm, ph, ColorFxType::Filter);
            float g = vv.gain;
            const float gf = f * f;
            for (int i = 0; i < n; ++i)
            {
                if (vv.releasing) g = std::max (0.0f, g - relStep);
                oL[i] += tL[i] * g * gf; oR[i] += tR[i] * g * gf;
            }
            vv.gain = g;
            if (vv.releasing && g <= 0.0f)
            {
                d.playing = false;
                if (voxPlayingId.load() == vv.id) voxPlayingId = -1;
                vv.id = -1;
                vv.releasing = false;
            }
            any |= vv.id >= 0;
        }
        if (! any && ! voxWaiting) voxPlayingId = -1;
        juce::ignoreUnused (clockBeats);
    }

    void LiveEngine::launch (int s, int clip, double startSec, double lenSec, bool now)
    {
        if (! juce::isPositiveAndBelow (s, numStems) || lenSec <= 0) return;
        {
            const juce::SpinLock::ScopedLockType sl (cmdLock);
            cmds[(size_t) s] = { 1, clip, startSec, lenSec, now };
        }
        queued[(size_t) s] = clip;
    }

    void LiveEngine::stop (int s, bool now)
    {
        if (! juce::isPositiveAndBelow (s, numStems)) return;
        if (playing[(size_t) s].load() < 0 && queued[(size_t) s].load() < 0) return;
        {
            const juce::SpinLock::ScopedLockType sl (cmdLock);
            cmds[(size_t) s] = { 2, -1, 0, 0, now };
        }
        queued[(size_t) s] = -2;
    }

    void LiveEngine::stopAll (bool now)
    {
        for (int s = 0; s < numStems; ++s) stop (s, now);
    }

    bool LiveEngine::anyPlaying() const
    {
        for (int s = 0; s < numStems; ++s) if (playing[(size_t) s].load() >= 0) return true;
        return false;
    }

    double LiveEngine::loopProgress (int s) const
    {
        auto& d = *decks[(size_t) s];
        const double a = d.loopStart.load(), b = d.loopEnd.load();
        if (playing[(size_t) s].load() < 0 || b <= a) return 0.0;
        return juce::jlimit (0.0, 1.0, (d.positionSeconds() - a) / (b - a));
    }

    void LiveEngine::prepare (double sampleRate, int maxBlock)
    {
        rate = sampleRate;
        out.setSize (2, maxBlock);
        tmp.setSize (2, maxBlock);
        for (auto& d : decks) d->prepare (sampleRate, maxBlock);
        for (auto& d : vox) d->prepare (sampleRate, maxBlock);
        for (auto& r : ramps) r = {};
        sweep.prepare (sampleRate);
    }

    void LiveEngine::render (int n, double bpm, double clockBeats)
    {
        if (n > out.getNumSamples()) { out.setSize (2, n, false, false, true); tmp.setSize (2, n, false, false, true); }
        float* oL = out.getWritePointer (0); float* oR = out.getWritePointer (1);
        juce::FloatVectorOperations::clear (oL, n);
        juce::FloatVectorOperations::clear (oR, n);

        // nouvelles commandes (pads) : prises sans jamais attendre
        {
            const juce::SpinLock::ScopedTryLockType sl (cmdLock);
            if (sl.isLocked())
                for (int s = 0; s < numStems; ++s)
                    if (cmds[(size_t) s].type != 0)
                    {
                        active[(size_t) s] = cmds[(size_t) s];
                        cmds[(size_t) s].type = 0;
                        waiting[(size_t) s] = true;
                        // départ : mesure suivante de l'horloge (à 30 ms près, un pad tapé juste après la barre part tout de suite)
                        targetBeat[(size_t) s] = active[(size_t) s].now ? std::floor (clockBeats / 4.0) * 4.0
                                                                        : std::ceil ((clockBeats - 0.06) / 4.0) * 4.0;
                    }
        }

        const double blockBeats = n * bpm / (60.0 * rate);
        const double masterPhase = clockBeats - std::floor (clockBeats);
        const int ks = keyShift.load();
        for (int s = 0; s < numStems; ++s)
        {
            auto& d = *decks[(size_t) s];
            if (waiting[(size_t) s] && targetBeat[(size_t) s] < clockBeats + blockBeats)
            {
                waiting[(size_t) s] = false;
                const auto& c = active[(size_t) s];
                if (c.type == 1)
                {
                    if (auto t = d.getTrack(); t != nullptr && t->bpm > 0)
                    {
                        // position dans la section = place de l'horloge par rapport à la barre de départ
                        const double into = (clockBeats - targetBeat[(size_t) s]) * t->beatSeconds();
                        d.loopStart = c.start;
                        d.loopEnd = c.start + c.len;
                        d.loopActive = true;
                        d.seekSeconds (std::max (0.0, c.start + into));
                        d.setSync (true, masterPhase);
                        d.playing = true;
                        playing[(size_t) s] = c.clip;
                    }
                    if (queued[(size_t) s].load() == c.clip) queued[(size_t) s] = -1;
                }
                else if (c.type == 2)
                {
                    d.playing = false;
                    playing[(size_t) s] = -1;
                    if (queued[(size_t) s].load() == -2) queued[(size_t) s] = -1;
                }
            }
            if (d.keyShift.load() != ks) d.keyShift = ks;

            float* tL = tmp.getWritePointer (0); float* tR = tmp.getWritePointer (1);
            d.render (tL, tR, n, bpm, masterPhase, ColorFxType::Filter);
            const float f = d.fader.load();
            float step = 0.0f;
            float g = ramps[(size_t) s].begin (f * f, n, step);
            for (int i = 0; i < n; ++i) { g += step; oL[i] += tL[i] * g; oR[i] += tR[i] * g; }
            if (! d.playing.load() && playing[(size_t) s].load() >= 0) playing[(size_t) s] = -1;   // fin du morceau
        }

        voxRenderAll (n, bpm, clockBeats, masterPhase, ks, oL, oR);

        const float fv = filter.load();
        sweep.process (oL, oR, n, std::abs (fv) > 0.03f ? fv : 0.0f);
        float pk = 0;
        for (int i = 0; i < n; ++i) pk = std::max (pk, std::max (std::abs (oL[i]), std::abs (oR[i])));
        meter = std::max (pk, meter.load() * 0.85f);
    }
}

#include "AudioEngine.h"
#include "BuiltinProcessors.h"

namespace pushdj
{
    static constexpr int MAX_CHUNK = 2048;

    AudioEngine::AudioEngine (Project& p, DJEngine& d) : project (p), dj (d)
    {
        scratch.setSize (16, MAX_CHUNK);
        masterBuf.setSize (2, MAX_CHUNK);
        djOut.setSize (2, MAX_CHUNK);
        cueBuf.setSize (2, MAX_CHUNK);
        preCueBuf.setSize (2, MAX_CHUNK);
        cueDelayLine.setSize (2, 96000);
        cueDelayLine.clear();
        emptyMidi.ensureSize (64);
    }

    AudioEngine::~AudioEngine()
    {
        stopMixRecording();
        recThread.stopThread (2000);
    }

    //==============================================================================
    void AudioEngine::play()  { if (! playing) { sessionOnly = false; playRequested = true; } }
    void AudioEngine::stop()  { stopRequested = true; playRequested = false; }

    void AudioEngine::launchClip (int channelId, int scene, int quantTicks)
    {
        if (auto* c = project.channelById (channelId))
        {
            c->queuedQuant = quantTicks;
            c->queuedScene = scene;
            // la matrice ne lance QUE ce clip : le pattern courant / la playlist se taisent (Play les rétablit)
            sessionOnly = true;
            if (! playing && ! playRequested) playRequested = true;
        }
    }

    void AudioEngine::stopClip (int channelId, int quantTicks)
    {
        if (auto* c = project.channelById (channelId))
        {
            c->queuedQuant = quantTicks;
            c->queuedScene = c->playingScene >= 0 ? -2 : -1;
        }
    }

    bool AudioEngine::isClipActive (const Channel& c, int scene) const
    {
        const int q = c.queuedScene.load();
        if (q == scene) return true;
        return c.playingScene.load() == scene && q != -2;
    }

    void AudioEngine::launchScene (int scene)
    {
        for (auto& c : project.channels)
        {
            c->queuedQuant = -1;
            if (project.sessionSlot (c->id, scene) >= 0) c->queuedScene = scene;
            else if (c->playingScene >= 0) c->queuedScene = -2;
        }
        sessionOnly = true;
        if (! playing && ! playRequested) playRequested = true;
    }

    void AudioEngine::stopAllClips()
    {
        for (auto& c : project.channels)
            if (c->playingScene >= 0) c->queuedScene = -2;
    }

    double AudioEngine::clipProgress (const Channel& c) const
    {
        const int sc = c.playingScene;
        if (sc < 0) return 0;
        if (auto* p = project.patternById (project.sessionSlot (c.id, sc)))
        {
            const double local = sessionTick.load() - (double) c.clipStartTick.load();
            return std::fmod (std::max (0.0, local), (double) p->lengthTicks) / p->lengthTicks;
        }
        return 0;
    }

    void AudioEngine::sendLiveMidi (int channelId, const juce::MidiMessage& m)
    {
        if (m.getRawDataSize() > 3) return;
        const juce::SpinLock::ScopedLockType sl (liveWriteLock);
        auto scope = liveFifo.write (1);
        if (scope.blockSize1 > 0)
        {
            auto& e = liveEvents[(size_t) scope.startIndex1];
            e.channelId = channelId;
            e.size = m.getRawDataSize();
            std::memcpy (e.data, m.getRawData(), (size_t) e.size);
        }
    }

    void AudioEngine::previewSample (SampleData::Ptr s)
    {
        const juce::SpinLock::ScopedLockType sl (previewLock);
        previewPending = s;
        previewSwap = true;   // le thread audio efface l'aperçu en cours puis démarre celui-ci
    }

    int AudioEngine::popRecorded (RecordedEvent* dest, int max)
    {
        auto scope = recFifo.read (std::min (max, recFifo.getNumReady()));
        int k = 0;
        for (int i = 0; i < scope.blockSize1; ++i) dest[k++] = recEvents[(size_t) (scope.startIndex1 + i)];
        for (int i = 0; i < scope.blockSize2; ++i) dest[k++] = recEvents[(size_t) (scope.startIndex2 + i)];
        return k;
    }

    void AudioEngine::pushRecorded (const RecordedEvent& e)
    {
        auto scope = recFifo.write (1);
        if (scope.blockSize1 > 0) recEvents[(size_t) scope.startIndex1] = e;
    }

    //==============================================================================
    void AudioEngine::prepareProcessor (juce::AudioProcessor& p)
    {
        p.setPlayHead (this);
        p.enableAllBuses();
        p.setNonRealtime (offline);
        p.setRateAndBufferSizeDetails (sampleRate, MAX_CHUNK);
        p.prepareToPlay (sampleRate, MAX_CHUNK);
    }

    void AudioEngine::prepareChannelBuffers (Channel& c)
    {
        int chans = 2;
        if (c.processor != nullptr)
            chans = std::max ({ 2, c.processor->getTotalNumInputChannels(), c.processor->getTotalNumOutputChannels() });
        c.buffer.setSize (chans, MAX_CHUNK, false, true, true);
        c.midi.ensureSize (4096);
        c.pendingOffs.reserve (1024);
    }

    void AudioEngine::prepareAll()
    {
        const juce::ScopedLock sl (project.lock);
        for (auto& c : project.channels)
        {
            if (c->processor != nullptr) prepareProcessor (*c->processor);
            prepareChannelBuffers (*c);
        }
        for (auto& ins : project.inserts)
        {
            ins->buffer.setSize (2, MAX_CHUNK, false, true, true);
            for (auto& s : ins->fx)
                if (s != nullptr && s->processor != nullptr) prepareProcessor (*s->processor);
        }
        dj.prepare (sampleRate, MAX_CHUNK);
        if (! offline)
        {
            const juce::SpinLock::ScopedLockType rl (inRingLock);
            inRing.setSize (2, (int) (sampleRate * 60.0));
            inRing.clear();
            inRingWrite = 0;
        }
    }

    void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
    {
        sampleRate = device->getCurrentSampleRate();
        blockSize = device->getCurrentBufferSizeSamples();
        prepareAll();
    }

    void AudioEngine::audioDeviceStopped() {}

    //==============================================================================
    void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                                        int numSamples, const juce::AudioIODeviceCallbackContext&)
    {
        const juce::ScopedNoDenormals noDenormals;     // pas de chute de performance sur les queues de filtres / réverbes
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        ++callbackCount;
        int done = 0;
        float* ptrs[64];
        const int nOut = std::min (numOut, 64);
        while (done < numSamples)
        {
            int chunk = std::min (numSamples - done, MAX_CHUNK);

            // Démarrage calé sur le prochain temps de l'horloge maître (si un deck DJ tourne)
            if (playRequested && ! playing && (dj.deckA.playing || dj.deckB.playing))
            {
                const double spb = sampleRate * 60.0 / project.bpm.load();
                const double cb = clockBeats.load();
                const double frac = cb - std::floor (cb);
                if (std::min (frac, 1.0 - frac) * spb < 2.0) waitingForBeat = false;   // sur le temps : départ
                else
                {
                    // rend jusqu'au temps ; le départ se fait au morceau suivant
                    const int k = (int) std::ceil ((1.0 - frac) * spb);
                    if (k < chunk) chunk = std::max (1, k);
                    waitingForBeat = true;
                }
            }
            else waitingForBeat = false;

            for (int c = 0; c < nOut; ++c) ptrs[c] = out[c] + done;
            {
                const int ip = dj.aux.inputPair.load() * 2;
                blockInL = (ip < numIn && in[ip] != nullptr) ? in[ip] + done : nullptr;
                blockInR = (ip + 1 < numIn && in[ip + 1] != nullptr) ? in[ip + 1] + done : blockInL;
            }
            renderBlock (ptrs, nOut, chunk);
            done += chunk;
        }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const float load = (float) (ms / (numSamples / sampleRate * 1000.0));
        cpuLoad = cpuLoad.load() * 0.9f + load * 0.1f;
    }

    //==============================================================================
    bool AudioEngine::startMixRecording (const juce::File& f)
    {
        stopMixRecording();
        f.getParentDirectory().createDirectory();
        auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream());
        if (os == nullptr) return false;
        std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (os.get(), sampleRate, 2, 24, {}, 0));
        if (w == nullptr) return false;
        os.release();
        if (! recThread.isThreadRunning()) recThread.startThread (juce::Thread::Priority::high);
        auto tw = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), recThread, 1 << 18);
        {
            const juce::ScopedLock sl (mixLock);
            mixWriter = std::move (tw);
            mixSamples = 0;
        }
        mixRecording = true;
        return true;
    }

    void AudioEngine::stopMixRecording()
    {
        mixRecording = false;
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> old;
        {
            const juce::ScopedLock sl (mixLock);
            old = std::move (mixWriter);
        }
        old.reset();   // vide le tampon et ferme le fichier
    }

    void AudioEngine::writeInputRing (int n, double clockAtEnd, double bpm)
    {
        const juce::SpinLock::ScopedLockType sl (inRingLock);
        const int cap = inRing.getNumSamples();
        if (cap > 0)
        {
            int w = (int) (inRingWrite % cap);
            for (int done = 0; done < n;)
            {
                const int k = std::min (n - done, cap - w);
                for (int c = 0; c < 2; ++c)
                {
                    const float* src = c == 0 ? blockInL : blockInR;
                    if (src != nullptr) inRing.copyFrom (c, w, src + done, k);
                    else inRing.clear (c, w, k);
                }
                done += k; w = (w + k) % cap;
            }
            inRingWrite += n;
        }
        inRingClock = clockAtEnd;
        snapBpm = bpm;
        snapMs = juce::Time::getMillisecondCounterHiRes();
    }

    void AudioEngine::getClockSnapshot (double& beats, double& bpmOut, double& msTime) const
    {
        const juce::SpinLock::ScopedLockType sl (inRingLock);
        beats = inRingClock; bpmOut = snapBpm; msTime = snapMs;
    }

    bool AudioEngine::captureInput (double beats, juce::AudioBuffer<float>& dest, double& srOut)
    {
        const juce::SpinLock::ScopedLockType sl (inRingLock);
        const int cap = inRing.getNumSamples();
        if (cap == 0 || snapBpm <= 0) return false;
        const double spb = sampleRate * 60.0 / snapBpm;
        const double endBeat = std::floor (inRingClock / 4.0 + 1e-6) * 4.0;               // dernière barre de mesure
        const juce::int64 latency = (juce::int64) (inputLatencyMs.load() * 0.001 * sampleRate);
        const juce::int64 endIdx = inRingWrite - (juce::int64) std::round ((inRingClock - endBeat) * spb) + latency;
        const int len = (int) std::round (beats * spb);
        const juce::int64 startIdx = endIdx - len;
        if (len <= 0 || startIdx < 0 || startIdx < inRingWrite - cap || endIdx > inRingWrite) return false;
        dest.setSize (2, len);
        for (int i = 0; i < len;)
        {
            const int r = (int) ((startIdx + i) % cap);
            const int k = std::min (len - i, cap - r);
            dest.copyFrom (0, i, inRing, 0, r, k);
            dest.copyFrom (1, i, inRing, 1, r, k);
            i += k;
        }
        srOut = sampleRate;
        return true;
    }

    void AudioEngine::beginOffline (double sr, int bs)
    {
        offline = true;
        sampleRate = sr; blockSize = bs;
        prepareAll();
        const juce::ScopedLock sl (project.lock);
        for (auto& c : project.channels) { c->playingScene = -1; c->queuedScene = -1; c->pendingOffs.clear(); }
        transportTick = 0; sessionTick = clockBeats.load() * PPQ; schedFloor = sessionTick.load();
        sessionOnly = false;
        playing = true; playRequested = false; stopRequested = false;
    }

    void AudioEngine::renderOffline (juce::AudioBuffer<float>& outBuf, int numSamples)
    {
        int done = 0;
        float* ptrs[2];
        while (done < numSamples)
        {
            const int chunk = std::min (numSamples - done, MAX_CHUNK);
            ptrs[0] = outBuf.getWritePointer (0, done);
            ptrs[1] = outBuf.getWritePointer (1, done);
            blockInL = blockInR = nullptr;
            renderBlock (ptrs, 2, chunk);
            done += chunk;
        }
    }

    void AudioEngine::endOffline()
    {
        {
            const juce::ScopedLock sl (project.lock);
            playing = false;
            for (auto& c : project.channels) flushNotes (*c, 0);
        }
        offline = false;
        prepareAll();
    }

    juce::Optional<juce::AudioPlayHead::PositionInfo> AudioEngine::getPosition() const
    {
        return posInfo;
    }

    //==============================================================================
    void AudioEngine::runProcessor (juce::AudioProcessor& p, juce::AudioBuffer<float>& io, int n, juce::MidiBuffer& midi)
    {
        const juce::ScopedLock pl (p.getCallbackLock());
        if (p.isSuspended()) { io.clear (0, n); return; }

        const int need = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        if (need <= 0) return;
        if (need <= io.getNumChannels())
        {
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), need, n);
            p.processBlock (view, midi);
        }
        else
        {
            const int k = std::min (need, scratch.getNumChannels());
            for (int c = 0; c < k; ++c)
            {
                if (c < io.getNumChannels()) scratch.copyFrom (c, 0, io, c, 0, n);
                else scratch.clear (c, 0, n);
            }
            juce::AudioBuffer<float> view (scratch.getArrayOfWritePointers(), k, n);
            p.processBlock (view, midi);
            for (int c = 0; c < std::min (2, io.getNumChannels()); ++c) io.copyFrom (c, 0, scratch, c, 0, n);
        }
        if (p.getTotalNumOutputChannels() == 1 && io.getNumChannels() > 1) io.copyFrom (1, 0, io, 0, 0, n);
    }

    void AudioEngine::noteOn (Channel& c, int key, float vel, int offset, juce::int64 lengthSamples)
    {
        for (size_t i = 0; i < c.pendingOffs.size();)
        {
            if (c.pendingOffs[i].key == key)
            {
                c.midi.addEvent (juce::MidiMessage::noteOff (1, key), offset);
                c.pendingOffs[i] = c.pendingOffs.back();
                c.pendingOffs.pop_back();
            }
            else ++i;
        }
        c.midi.addEvent (juce::MidiMessage::noteOn (1, key, juce::jlimit (0.01f, 1.0f, vel)), offset);
        if (c.pendingOffs.size() < c.pendingOffs.capacity())
            c.pendingOffs.push_back ({ key, absSample + offset + std::max<juce::int64> (1, lengthSamples - 1) });
        c.noteFlash = c.noteFlash + 1;
    }

    void AudioEngine::flushNotes (Channel& c, int offset)
    {
        for (auto& po : c.pendingOffs) c.midi.addEvent (juce::MidiMessage::noteOff (1, po.key), offset);
        c.pendingOffs.clear();
    }

    void AudioEngine::emitNotes (Channel& c, const Pattern& p, const std::vector<Note>& notes, double localFrom, double localTo,
                                 double sessionAtLocalFrom, double s0, double spt, int loopLen)
    {
        if (localTo <= localFrom || loopLen <= 0) return;
        const float sw = project.swing.load();
        const int k0 = (int) std::floor (localFrom / loopLen);
        const int k1 = (int) std::floor ((localTo - 1e-9) / loopLen);
        for (auto& nt : notes)
        {
            if (nt.start >= p.lengthTicks) continue;
            double es = nt.start;
            if (sw > 0 && nt.start % TICKS_PER_STEP == 0 && (nt.start / TICKS_PER_STEP) % 2 == 1)
                es += sw * TICKS_PER_STEP * 0.5;
            for (int k = k0; k <= k1; ++k)
            {
                const double pos = (double) k * loopLen + es;
                if (pos >= localFrom && pos < localTo)
                {
                    const int off = juce::jlimit (0, MAX_CHUNK - 1, (int) ((sessionAtLocalFrom + (pos - localFrom) - s0) * spt));
                    noteOn (c, nt.key, nt.velocity, off, (juce::int64) (nt.length * spt));
                }
            }
        }
    }

    void AudioEngine::scheduleChannel (Channel& c, double sa, double sb, double spt, double t0, double loopStart, double loopEnd)
    {
        if (sb <= sa) return;
        const double s0 = sessionTick.load();

        if (c.playingScene >= 0)
        {
            auto* p = project.patternById (project.sessionSlot (c.id, c.playingScene));
            if (p == nullptr) return;
            auto it = p->notes.find (c.id);
            if (it == p->notes.end()) return;
            const double la = sa - (double) c.clipStartTick.load();
            emitNotes (c, *p, it->second, la, la + (sb - sa), sa, s0, spt, p->lengthTicks);
            return;
        }

        // Transport lancé depuis la matrice : seuls les clips jouent
        if (sessionOnly.load()) return;

        // Source transport : pattern courant ou playlist (song)
        const double loopLen = loopEnd - loopStart;
        double ta = t0 + (sa - s0);
        while (ta >= loopEnd && loopLen > 0) ta -= loopLen;
        const double span = sb - sa;

        struct Seg { double from, to, sess; };
        Seg segs[2]; int nseg = 0;
        if (ta + span <= loopEnd) segs[nseg++] = { ta, ta + span, sa };
        else
        {
            segs[nseg++] = { ta, loopEnd, sa };
            segs[nseg++] = { loopStart, loopStart + (ta + span - loopEnd), sa + (loopEnd - ta) };
        }

        if (playMode.load() == PlayMode::Pattern)
        {
            auto* p = project.currentPattern();
            if (p == nullptr) return;
            auto it = p->notes.find (c.id);
            if (it == p->notes.end()) return;
            for (int i = 0; i < nseg; ++i)
                emitNotes (c, *p, it->second, segs[i].from, segs[i].to, segs[i].sess, s0, spt, p->lengthTicks);
            return;
        }

        for (auto& clip : project.clips)
        {
            if (clip.muted || clip.isAudio()) continue;
            if (juce::isPositiveAndBelow (clip.track, (int) project.tracks.size()) && project.tracks[(size_t) clip.track].mute) continue;
            auto* p = project.patternById (clip.patternId);
            if (p == nullptr) continue;
            auto it = p->notes.find (c.id);
            if (it == p->notes.end() || it->second.empty()) continue;
            for (int i = 0; i < nseg; ++i)
            {
                const double a = std::max (segs[i].from, (double) clip.start);
                const double b = std::min (segs[i].to, (double) clip.end());
                if (b <= a) continue;
                const double localA = clip.offset + (a - clip.start);
                emitNotes (c, *p, it->second, localA, localA + (b - a), segs[i].sess + (a - segs[i].from), s0, spt, p->lengthTicks);
            }
        }
    }

    void AudioEngine::renderAudioClips (Channel& c, int n, double t0, double spt)
    {
        auto* sampler = dynamic_cast<SamplerProcessor*> (c.processor.get());
        if (sampler == nullptr) return;
        auto smp = sampler->getSample();
        if (smp == nullptr) return;
        const int slen = smp->buffer.getNumSamples();
        const float* sL = smp->buffer.getReadPointer (0);
        const float* sR = smp->buffer.getReadPointer (1);
        float* L = c.buffer.getWritePointer (0);
        float* R = c.buffer.getWritePointer (1);
        const double secPerTick = 60.0 / (project.bpm.load() * PPQ);
        const double inc = smp->sampleRate / sampleRate;
        const int songEnd = std::max (TICKS_PER_BAR, (project.songLengthTicks() + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR);

        for (auto& clip : project.clips)
        {
            if (clip.channelId != c.id || clip.muted) continue;
            if (juce::isPositiveAndBelow (clip.track, (int) project.tracks.size()) && project.tracks[(size_t) clip.track].mute) continue;
            for (int i = 0; i < n; ++i)
            {
                double t = t0 + i / spt;
                if (t >= songEnd) t -= songEnd;
                if (t < clip.start || t >= clip.end()) continue;
                const double srcPos = ((t - clip.start + clip.offset) * secPerTick) * smp->sampleRate;
                const int p0 = (int) srcPos;
                if (p0 < 0 || p0 >= slen - 1) continue;
                const float fr = (float) (srcPos - p0);
                L[i] += sL[p0] + fr * (sL[p0 + 1] - sL[p0]);
                R[i] += sR[p0] + fr * (sR[p0 + 1] - sR[p0]);
            }
            juce::ignoreUnused (inc);
        }
    }

    void AudioEngine::handleLiveEvents (double spt)
    {
        const int ready = liveFifo.getNumReady();
        if (ready <= 0) return;
        auto scope = liveFifo.read (ready);
        auto handle = [&] (const LiveEvent& e)
        {
            auto* c = project.channelById (e.channelId);
            if (c == nullptr) return;
            juce::MidiMessage m (e.data, e.size);
            const bool rep = repeatOn.load();
            if (m.isNoteOn())
            {
                c->liveHeld[(size_t) m.getNoteNumber()] = (juce::uint8) std::max (1, (int) m.getVelocity());
                c->noteFlash = c->noteFlash + 1;
                if (rep) return;
            }
            else if (m.isNoteOff())
            {
                c->liveHeld[(size_t) m.getNoteNumber()] = 0;
                if (rep) return;
            }
            c->midi.addEvent (m, 0);

            if (recording && playing && (m.isNoteOn() || m.isNoteOff()))
            {
                RecordedEvent r;
                r.channelId = c->id; r.key = m.getNoteNumber(); r.velocity = m.getFloatVelocity();
                r.noteOn = m.isNoteOn(); r.sessionTick = (juce::int64) sessionTick.load();
                if (c->playingScene >= 0)
                {
                    r.patternId = project.sessionSlot (c->id, c->playingScene);
                    auto* p = project.patternById (r.patternId);
                    const int len = p != nullptr ? p->lengthTicks : TICKS_PER_BAR;
                    r.tick = (int) std::fmod (std::max (0.0, sessionTick.load() - (double) c->clipStartTick.load()), (double) len);
                }
                else
                {
                    r.patternId = project.currentPatternId;
                    auto* p = project.currentPattern();
                    const int len = p != nullptr ? p->lengthTicks : TICKS_PER_BAR;
                    r.tick = (int) std::fmod (transportTick.load(), (double) len);
                }
                pushRecorded (r);
            }
        };
        for (int i = 0; i < scope.blockSize1; ++i) handle (liveEvents[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) handle (liveEvents[(size_t) (scope.startIndex2 + i)]);
        juce::ignoreUnused (spt);
    }

    void AudioEngine::processFxChain (MixerInsert& ins, int n)
    {
        for (auto& s : ins.fx)
        {
            if (s == nullptr || s->processor == nullptr || s->bypass) continue;
            emptyMidi.clear();
            runProcessor (*s->processor, ins.buffer, n, emptyMidi);
        }
    }

    void AudioEngine::renderMetronome (float* L, float* R, int n, double, double spt)
    {
        const bool on = metronome.load() && playing.load();
        const double s0 = sessionTick.load();
        const float lvl = metronomeLevel.load();
        for (int i = 0; i < n; ++i)
        {
            if (on)
            {
                const double beat = std::floor ((s0 + i / spt) / PPQ);
                if (beat != lastMetroBeat)
                {
                    lastMetroBeat = beat;
                    metroSamplesLeft = (int) (sampleRate * 0.03);
                    metroAccent = ((juce::int64) beat % std::max (1, project.beatsPerBar)) == 0;
                    metroPhase = 0;
                }
            }
            if (metroSamplesLeft > 0)
            {
                const double f = metroAccent ? 1760.0 : 1320.0;
                metroPhase += f / sampleRate;
                const float env = (float) metroSamplesLeft / (float) (sampleRate * 0.03);
                const float v = (float) std::sin (metroPhase * juce::MathConstants<double>::twoPi) * env * lvl * 0.5f;
                L[i] += v; R[i] += v;
                --metroSamplesLeft;
            }
        }
        if (! on) lastMetroBeat = -1;
    }

    void AudioEngine::renderPreview (float* L, float* R, int n)
    {
        // Aperçu au casque : lecture par sinc (comme les decks) et fondus de 5 ms au départ, à l'arrêt, au
        // changement de morceau et aux sauts (encodeur ECOUTE) : aucun clic dans le casque.
        const float fadeStep = 1.0f / (float) std::max (32, (int) (0.005 * sampleRate));
        if (previewSwap.load() && (preview == nullptr || previewEnv <= 0.0f))
        {
            const juce::SpinLock::ScopedTryLockType sl (previewLock);
            if (sl.isLocked())
            {
                std::swap (preview, previewPending);    // l'ancien est libéré par le thread UI au prochain aperçu
                previewPos = 0; previewEnv = 0.0f; previewSwap = false; previewSeekPending = -1.0;
            }
        }
        if (preview == nullptr) { previewProgress = -1.0f; return; }
        const int len = preview->buffer.getNumSamples();
        if (const double sk = previewSeek.exchange (-1.0); sk >= 0.0) previewSeekPending = sk;
        if (previewSeekPending >= 0.0 && previewEnv <= 0.0f)
        {
            previewPos = juce::jlimit (0.0, (double) std::max (0, len - 2), previewSeekPending * len);
            previewSeekPending = -1.0;
        }
        const bool fadingOut = previewSwap.load() || previewSeekPending >= 0.0;
        previewProgress = len > 1 && previewPos < len - 1 ? (float) (previewPos / len) : -1.0f;
        previewSeconds = (float) (previewPos / std::max (1.0, preview->sampleRate));
        const float* sL = preview->buffer.getReadPointer (0);
        const float* sR = preview->buffer.getReadPointer (1);
        const double inc = preview->sampleRate / sampleRate;
        const auto& sinc = djdsp::SincReader::get();
        for (int i = 0; i < n; ++i)
        {
            if (previewPos >= len - 1) break;
            previewEnv = fadingOut ? std::max (0.0f, previewEnv - fadeStep) : std::min (1.0f, previewEnv + fadeStep);
            if (previewEnv <= 0.0f && fadingOut) break;
            const float g = 0.8f * previewEnv;
            L[i] += sinc.read (sL, len, previewPos, inc) * g;
            R[i] += sinc.read (sR, len, previewPos, inc) * g;
            previewPos += inc;
        }
    }

    //==============================================================================
    // Le DAW (et donc les decks en SYNC, le Push, l'horloge MIDI) suit le deck MASTER :
    // tempo identique et phase de l'horloge recalée en douceur sur la grille du morceau.
    void AudioEngine::followMasterDeck()
    {
        auto playingWithGrid = [] (Deck& d) { auto t = d.getTrack(); return d.playing.load() && t != nullptr && t->bpm > 0; };

        // Pas encore de master : le premier deck qui joue le devient. Ensuite, le master passe au deck
        // à l'antenne dans Studio::autoMasterTick (et SYNC y est coupé).
        int m = dj.masterDeck.load();
        if (m < 0)
        {
            if (playingWithGrid (dj.deck (0))) dj.setMaster (m = 0);
            else if (playingWithGrid (dj.deck (1))) dj.setMaster (m = 1);
        }
        if (m < 0 || ! dj.dawFollowsMaster.load()) return;
        auto& d = dj.deck (m);
        if (! playingWithGrid (d)) return;
        auto t = d.getTrack();

        const double target = t->bpm * d.tempoFactor (project.bpm.load());
        if (std::abs (target - project.bpm.load()) > 0.0005) project.bpm = juce::jlimit (20.0, 999.0, target);
        // Master lancé en SYNC : il va se caler sur la mesure du deck qui joue (bloc suivant) ;
        // l'horloge ne saute pas vers lui en attendant (le deck qui joue ne bouge pas)
        if (d.syncSnapPending()) return;

        // Calage à la MESURE (4 temps) : les mesures de l'horloge (session, horloge MIDI, métronome)
        // tombent sur les mesures du morceau master (premier temps de la grille = temps 1).
        const double cb = clockBeats.load();
        const double bpb = 4.0;
        const double deckBar = d.beatPosition() - bpb * std::floor (d.beatPosition() / bpb);
        double diff = deckBar - (cb - bpb * std::floor (cb / bpb));
        if (diff > bpb * 0.5) diff -= bpb;
        if (diff < -bpb * 0.5) diff += bpb;
        if (std::abs (diff) > 0.2) clockBeats = cb + diff;            // gros écart : recalage immédiat
        else if (std::abs (diff) > 0.002) clockBeats = cb + diff * 0.08; // sinon correction progressive
    }

    void AudioEngine::renderBlock (float* const* out, int numOut, int n)
    {
        // Le DAW (patterns, session, mixer) est protégé par project.lock. Si l'interface le tient à cet instant,
        // on n'attend pas : les decks DJ jouent ce bloc sans le DAW (aucune coupure du mix). Hors temps réel
        // (export), on attend.
        juce::ScopedTryLock sl (project.lock);
        bool dawLocked = sl.isLocked();
        std::unique_ptr<juce::ScopedLock> waitLock;
        if (! dawLocked && offline) { waitLock = std::make_unique<juce::ScopedLock> (project.lock); dawLocked = true; }

        if (djEnabled.load() && ! offline) followMasterDeck();
        const double bpm = juce::jlimit (20.0, 999.0, project.bpm.load());
        if (const double shift = clockShift.exchange (0.0); shift != 0.0) clockBeats = clockBeats.load() + shift;
        const double spt = sampleRate * 60.0 / (bpm * PPQ);      // échantillons par tick
        double t0 = transportTick.load();
        double loopStart = 0, loopEnd = 1.0e12;
        float* mL = masterBuf.getWritePointer (0);
        float* mR = masterBuf.getWritePointer (1);
        if (! dawLocked)
        {
            masterBuf.clear (0, n);
            preCueUsed = false;      // (transport, MIDI : traités au bloc suivant)
        }
        else
        {
        // MIDI du bloc : vidé AVANT les requêtes de transport, sinon les note-off envoyés
        // par STOP (ou un saut de position) seraient effacés et les notes resteraient tenues
        for (auto& c : project.channels) c->midi.clear();

        // --- requêtes de transport ---
        if (stopRequested.exchange (false))
        {
            if (playing)
            {
                playing = false;
                transportTick = playStartTick;
            }
            else transportTick = 0;    // second stop : retour au début
            for (auto& c : project.channels)
            {
                flushNotes (*c, 0);
                c->midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
                c->playingScene = -1; c->queuedScene = -1;
            }
        }
        const double seek = pendingSeek.exchange (-1.0);
        if (seek >= 0)
        {
            transportTick = seek;
            if (! playing) playStartTick = seek;
            for (auto& c : project.channels) flushNotes (*c, 0);
        }
        if (playRequested && ! playing && ! waitingForBeat)
        {
            playRequested = false;
            playing = true;
            sessionTick = 0;
            playStartTick = transportTick.load();
            const double cb = clockBeats.load();
            if (dj.deckA.playing || dj.deckB.playing)
            {
                if (std::abs (cb - std::round (cb)) < 0.01) clockBeats = std::round (cb);
                else clockBeats = std::floor (cb);
            }
            else clockBeats = std::ceil (cb / 4.0 - 1e-6) * 4.0;   // sans DJ : la mesure 1 commence maintenant
            sessionTick = clockBeats.load() * PPQ;
            schedFloor = sessionTick.load();
            lastMetroBeat = -1;
        }
        // La session suit l'horloge maître (recalages du deck master compris)
        if (playing) sessionTick = clockBeats.load() * PPQ;

        // --- tampons ---
        for (auto& ins : project.inserts) { ins->buffer.clear (0, n); ins->usedThisBlock = false; }

        posInfo.setBpm (bpm);
        posInfo.setTimeSignature (juce::AudioPlayHead::TimeSignature { project.beatsPerBar, 4 });
        posInfo.setIsPlaying (playing.load());
        posInfo.setIsRecording (recording.load() && playing.load());
        posInfo.setPpqPosition (transportTick.load() / PPQ);
        posInfo.setPpqPositionOfLastBarStart (std::floor (transportTick.load() / (PPQ * project.beatsPerBar)) * project.beatsPerBar);
        posInfo.setTimeInSamples (absSample);
        posInfo.setTimeInSeconds (absSample / sampleRate);

        handleLiveEvents (spt);

        // --- séquenceur ---
        t0 = transportTick.load();
        loopEnd = TICKS_PER_BAR;
        if (playMode.load() == PlayMode::Pattern)
        {
            if (auto* p = project.currentPattern()) loopEnd = p->lengthTicks;
        }
        else
        {
            const int songLen = project.songLengthTicks();
            loopEnd = std::max (TICKS_PER_BAR, (songLen + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR);
            if (offline) loopEnd = 1.0e12;      // export : pas de bouclage, la fin laisse sonner les releases
        }

        if (playing)
        {
            const double s1 = sessionTick.load() + n / spt;
            // plage à jouer : jamais deux fois la même si l'horloge a été légèrement recalée en arrière
            // (un grand recul, au changement de deck master, rejoue plutôt que de laisser un trou)
            if (schedFloor - sessionTick.load() > PPQ / 4) schedFloor = sessionTick.load();
            const double s0 = std::min (s1, std::max (sessionTick.load(), schedFloor));
            schedFloor = s1;
            const int qGlobal = launchQuantizeTicks.load();
            for (auto& cp : project.channels)
            {
                auto& c = *cp;
                const int queued = c.queuedScene.load();
                const int qc = c.queuedQuant.load();
                const int q = qc >= 0 ? qc : qGlobal;
                double B = -1;
                if (queued != -1)
                {
                    B = q <= 1 ? s0 : std::ceil (s0 / q - 1e-9) * q;
                    if (B >= s1) B = -1;
                }
                if (B >= 0)
                {
                    const int off = juce::jlimit (0, n - 1, (int) ((B - s0) * spt));
                    scheduleChannel (c, s0, B, spt, t0, loopStart, loopEnd);
                    flushNotes (c, off);
                    if (queued == -2)
                    {
                        c.playingScene = -1;
                        // MAINTIEN : le son s'arrête au relâchement (même les one-shots)
                        if (c.launchMode.load() == 1) c.midi.addEvent (juce::MidiMessage::allNotesOff (1), off);
                    }
                    else { c.playingScene = queued; c.clipStartTick = (juce::int64) std::llround (B); }
                    c.queuedScene = -1;
                    c.queuedQuant = -1;
                    scheduleChannel (c, B, s1, spt, t0, loopStart, loopEnd);
                }
                else scheduleChannel (c, s0, s1, spt, t0, loopStart, loopEnd);
            }
        }

        // --- note repeat (aligné sur l'horloge maître) ---
        if (repeatOn.load())
        {
            const int r = std::max (1, repeatTicks.load());
            const double c0 = clockBeats.load() * PPQ, c1 = c0 + n / spt;
            for (double k = std::ceil (c0 / r) * r; k < c1; k += r)
            {
                const int off = juce::jlimit (0, n - 1, (int) ((k - c0) * spt));
                for (auto& cp : project.channels)
                    for (int key = 0; key < 128; ++key)
                        if (const int v = cp->liveHeld[(size_t) key])
                        {
                            noteOn (*cp, key, v / 127.0f, off, (juce::int64) (r * 0.5 * spt));
                            if (recording && playing)
                            {
                                RecordedEvent e;
                                e.channelId = cp->id; e.key = key; e.velocity = v / 127.0f; e.noteOn = true;
                                e.sessionTick = (juce::int64) sessionTick.load();
                                e.patternId = cp->playingScene >= 0 ? project.sessionSlot (cp->id, cp->playingScene) : project.currentPatternId;
                                auto* p = project.patternById (e.patternId);
                                const int len = p != nullptr ? p->lengthTicks : TICKS_PER_BAR;
                                const double base = cp->playingScene >= 0 ? sessionTick.load() - (double) cp->clipStartTick.load() : transportTick.load();
                                e.tick = (int) std::fmod (std::max (0.0, base + (k - c0)), (double) len);
                                pushRecorded (e);
                                e.noteOn = false; e.tick = (e.tick + r / 2) % len;
                                pushRecorded (e);
                            }
                        }
            }
        }

        // --- note-off en attente ---
        for (auto& cp : project.channels)
        {
            auto& offs = cp->pendingOffs;
            for (size_t i = 0; i < offs.size();)
            {
                if (offs[i].samplePos < absSample + n)
                {
                    cp->midi.addEvent (juce::MidiMessage::noteOff (1, offs[i].key),
                                       (int) juce::jlimit<juce::int64> (0, n - 1, offs[i].samplePos - absSample));
                    offs[i] = offs.back(); offs.pop_back();
                }
                else ++i;
            }
        }

        // --- instruments -> inserts ---
        bool anyChanSolo = false;
        for (auto& c : project.channels) anyChanSolo |= c->solo;
        preCueBuf.clear (0, n);
        preCueUsed = false;

        for (auto& cp : project.channels)
        {
            auto& c = *cp;
            c.buffer.clear (0, n);
            if (c.processor != nullptr) runProcessor (*c.processor, c.buffer, n, c.midi);
            if (playing && playMode.load() == PlayMode::Song && ! sessionOnly.load() && c.kind == ChannelKind::Sampler)
                renderAudioClips (c, n, t0, spt);

            const bool silent = c.mute || (anyChanSolo && ! c.solo);
            const float vol = silent ? 0.0f : faderToGain (c.volume);
            const float gl1 = vol * std::min (1.0f, 1.0f - c.pan), gr1 = vol * std::min (1.0f, 1.0f + c.pan);
            // gains en rampe depuis le bloc précédent : volume, pan, mute et solo sans clic
            if (c.lastGl < 0) { c.lastGl = gl1; c.lastGr = gr1; }
            const float gl0 = c.lastGl, gr0 = c.lastGr;
            c.lastGl = gl1; c.lastGr = gr1;
            if (silent && gl0 == 0.0f && gr0 == 0.0f) { c.peak = c.peak.load() * 0.8f; continue; }
            c.buffer.applyGainRamp (0, 0, n, gl0, gl1);
            c.buffer.applyGainRamp (1, 0, n, gr0, gr1);
            const float gl = 1.0f, gr = 1.0f;
            if (c.preCue.load())      // pré-écoute : casque seulement, pas la façade
            {
                preCueBuf.addFrom (0, 0, c.buffer, 0, 0, n, gl);
                preCueBuf.addFrom (1, 0, c.buffer, 1, 0, n, gr);
                preCueUsed = true;
                c.peak = std::max (c.buffer.getMagnitude (0, 0, n) * std::max (gl, gr), c.peak.load() * 0.8f);
                continue;
            }
            auto& ins = *project.inserts[(size_t) juce::jlimit (0, (int) project.inserts.size() - 1, c.insert)];
            ins.buffer.addFrom (0, 0, c.buffer, 0, 0, n, gl);
            ins.buffer.addFrom (1, 0, c.buffer, 1, 0, n, gr);
            ins.usedThisBlock = true;
            c.peak = std::max (c.buffer.getMagnitude (0, 0, n) * std::max (gl, gr), c.peak.load() * 0.8f);
        }

        // --- mixer ---
        bool anyInsSolo = false;
        for (size_t i = 1; i < project.inserts.size(); ++i) anyInsSolo |= project.inserts[i]->solo;
        auto& master = *project.inserts[0];
        for (size_t i = 1; i < project.inserts.size(); ++i)
        {
            auto& ins = *project.inserts[i];
            bool hasFx = false;
            for (auto& s : ins.fx) hasFx |= (s != nullptr && s->processor != nullptr);
            if (! ins.usedThisBlock && ! hasFx) { ins.peakL = ins.peakL * 0.8f; ins.peakR = ins.peakR * 0.8f; continue; }
            processFxChain (ins, n);
            const float vol = faderToGain (ins.volume);
            const float gl = vol * std::min (1.0f, 1.0f - ins.pan), gr = vol * std::min (1.0f, 1.0f + ins.pan);
            if (ins.lastGl < 0) { ins.lastGl = gl; ins.lastGr = gr; }
            ins.buffer.applyGainRamp (0, 0, n, ins.lastGl, gl);
            ins.buffer.applyGainRamp (1, 0, n, ins.lastGr, gr);
            ins.lastGl = gl; ins.lastGr = gr;
            ins.peakL = std::max (ins.buffer.getMagnitude (0, 0, n), ins.peakL * 0.8f);
            ins.peakR = std::max (ins.buffer.getMagnitude (1, 0, n), ins.peakR * 0.8f);
            if (ins.mute || (anyInsSolo && ! ins.solo)) continue;
            master.buffer.addFrom (0, 0, ins.buffer, 0, 0, n);
            master.buffer.addFrom (1, 0, ins.buffer, 1, 0, n);
        }
        processFxChain (master, n);
        {
            const float vol = master.mute ? 0.0f : faderToGain (master.volume);
            const float gl = vol * std::min (1.0f, 1.0f - master.pan), gr = vol * std::min (1.0f, 1.0f + master.pan);
            if (master.lastGl < 0) { master.lastGl = gl; master.lastGr = gr; }
            master.buffer.applyGainRamp (0, 0, n, master.lastGl, gl);
            master.buffer.applyGainRamp (1, 0, n, master.lastGr, gr);
            master.lastGl = gl; master.lastGr = gr;
        }
        mL = master.buffer.getWritePointer (0);
        mR = master.buffer.getWritePointer (1);
        renderMetronome (mL, mR, n, t0, spt);
        master.peakL = std::max (master.buffer.getMagnitude (0, 0, n), master.peakL * 0.8f);
        master.peakR = std::max (master.buffer.getMagnitude (1, 0, n), master.peakR * 0.8f);
        }

        // --- section DJ (decks + crossfader + casque) ---
        float* oL = djOut.getWritePointer (0);
        float* oR = djOut.getWritePointer (1);
        float* cL = cueBuf.getWritePointer (0);
        float* cR = cueBuf.getWritePointer (1);
        cueBuf.clear (0, n);
        if (djEnabled.load() && ! offline)
            dj.process (oL, oR, cL, cR, mL, mR, blockInL, blockInR, n, bpm, clockBeats.load());
        else
        {
            juce::FloatVectorOperations::copy (oL, mL, n);
            juce::FloatVectorOperations::copy (oR, mR, n);
        }

        // --- sorties ---
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
        const int mo = mainOutPair.load() * 2;
        const int co = cueOutPair.load() * 2;
        const bool split = cueOutPair.load() == -2 && numOut >= 2;      // casque seul : G = master, D = pré-écoute
        const bool hasCue = ! split && co >= 0 && co != mo && co + 1 < numOut;
        if (hasCue || split) renderPreview (cL, cR, n); else renderPreview (oL, oR, n);
        // deck de PRÉPARATION (onglet Préparation) : au casque, comme l'aperçu (ou sur la sortie unique)
        if (djEnabled.load() && ! offline && dj.prepActive.load())
        {
            const auto& pb = dj.prepOutput();
            const float g = 0.8f;      // même niveau que l'aperçu
            float* dl = (hasCue || split) ? cL : oL;
            float* dr = (hasCue || split) ? cR : oR;
            juce::FloatVectorOperations::addWithMultiply (dl, pb.getReadPointer (0), g, n);
            juce::FloatVectorOperations::addWithMultiply (dr, pb.getReadPointer (1), g, n);
        }
        if (preCueUsed && (hasCue || split))
        {
            juce::FloatVectorOperations::add (cL, preCueBuf.getReadPointer (0), n);
            juce::FloatVectorOperations::add (cR, preCueBuf.getReadPointer (1), n);
        }
        // retard du casque (enceinte Bluetooth en retard sur la prise casque)
        if (hasCue || split)
        {
            const int len = cueDelayLine.getNumSamples();
            const int d = juce::jlimit (0, len - 1, (int) (cueDelayMs.load() * 0.001 * sampleRate));
            if (d > 0)
            {
                float* dl = cueDelayLine.getWritePointer (0);
                float* dr = cueDelayLine.getWritePointer (1);
                for (int i = 0; i < n; ++i)
                {
                    dl[cueDelayWrite] = cL[i]; dr[cueDelayWrite] = cR[i];
                    int rd = cueDelayWrite - d; if (rd < 0) rd += len;
                    cL[i] = dl[rd]; cR[i] = dr[rd];
                    if (++cueDelayWrite >= len) cueDelayWrite = 0;
                }
            }
        }
        if (mo + 1 < numOut)
        {
            juce::FloatVectorOperations::copy (out[mo], oL, n);
            juce::FloatVectorOperations::copy (out[mo + 1], oR, n);
        }
        else if (numOut >= 2)
        {
            juce::FloatVectorOperations::copy (out[0], oL, n);
            juce::FloatVectorOperations::copy (out[1], oR, n);
        }
        if (hasCue)
        {
            juce::FloatVectorOperations::copy (out[co], cL, n);
            juce::FloatVectorOperations::copy (out[co + 1], cR, n);
        }
        if (split)
        {
            const int sp = mo + 1 < numOut ? mo : 0;
            if (out[sp] != nullptr && out[sp + 1] != nullptr)
                for (int i = 0; i < n; ++i)
                {
                    out[sp][i] = 0.5f * (oL[i] + oR[i]);
                    out[sp + 1][i] = 0.5f * (cL[i] + cR[i]);
                }
        }
        if (mixRecording.load())
        {
            const juce::ScopedTryLock tl (mixLock);
            if (tl.isLocked() && mixWriter != nullptr)
            {
                const float* ch[2] = { oL, oR };
                if (mixWriter->write (ch, n)) mixSamples = mixSamples.load() + n;
            }
        }
        masterPeakL = std::max (djOut.getMagnitude (0, 0, n), masterPeakL * 0.85f);
        masterPeakR = std::max (djOut.getMagnitude (1, 0, n), masterPeakR * 0.85f);

        // --- avance du temps ---
        const double dt = n / spt;
        clockBeats = clockBeats.load() + dt / PPQ;
        if (! offline) writeInputRing (n, clockBeats.load(), bpm);
        if (playing)
        {
            sessionTick = clockBeats.load() * PPQ;
            double t = t0 + dt;
            if (t >= loopEnd && loopEnd > loopStart) t = loopStart + std::fmod (t - loopStart, loopEnd - loopStart);
            transportTick = t;
        }
        absSample += n;
    }
}

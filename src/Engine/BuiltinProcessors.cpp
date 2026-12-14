#include "BuiltinProcessors.h"
#include "../DJ/Analysis.h"
#include <signalsmith-stretch/signalsmith-stretch.h>

namespace pushdj
{
    //==============================================================================
    BuiltinProcessor::BuiltinProcessor (const juce::String& id, const juce::String& name, bool instrument)
        : juce::AudioProcessor (instrument
              ? BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)
              : BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)
                                 .withOutput ("Out", juce::AudioChannelSet::stereo(), true)),
          builtinId (id), displayName (name), isInstrument (instrument)
    {
    }

    juce::AudioProcessorEditor* BuiltinProcessor::createEditor()
    {
        return new juce::GenericAudioProcessorEditor (*this);
    }

    juce::AudioParameterFloat* BuiltinProcessor::addFloat (const juce::String& id, const juce::String& name,
                                                            float mn, float mx, float def, float skew,
                                                            const juce::String& label)
    {
        juce::NormalisableRange<float> r (mn, mx, 0.0f, skew);
        auto* prm = new juce::AudioParameterFloat (juce::ParameterID { id, 1 }, name, r, def,
                                                   juce::AudioParameterFloatAttributes().withLabel (label));
        addParameter (prm);
        return prm;
    }

    juce::AudioParameterChoice* BuiltinProcessor::addChoice (const juce::String& id, const juce::String& name,
                                                              const juce::StringArray& items, int def)
    {
        auto* prm = new juce::AudioParameterChoice (juce::ParameterID { id, 1 }, name, items, def);
        addParameter (prm);
        return prm;
    }

    juce::AudioParameterBool* BuiltinProcessor::addBool (const juce::String& id, const juce::String& name, bool def)
    {
        auto* prm = new juce::AudioParameterBool (juce::ParameterID { id, 1 }, name, def);
        addParameter (prm);
        return prm;
    }

    void BuiltinProcessor::getStateInformation (juce::MemoryBlock& mb)
    {
        juce::XmlElement xml ("STATE");
        for (auto* prm : getParameters())
            if (auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
                xml.setAttribute (wid->paramID, (double) prm->getValue());
        copyXmlToBinary (xml, mb);
    }

    void BuiltinProcessor::setStateInformation (const void* data, int size)
    {
        if (auto xml = getXmlFromBinary (data, size))
        {
            for (auto* prm : getParameters())
                if (auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
                    if (xml->hasAttribute (wid->paramID))
                        prm->setValueNotifyingHost ((float) xml->getDoubleAttribute (wid->paramID));
            stateLoaded();
        }
    }

    //==============================================================================
    // SAMPLER
    //==============================================================================
    SamplerProcessor::SamplerProcessor() : BuiltinProcessor ("pushdj.sampler", "PushDJ Sampler", true)
    {
        tune    = addFloat ("tune", "Pitch", -24.0f, 24.0f, 0.0f, 1.0f, "st");
        fine    = addFloat ("fine", "Fine", -100.0f, 100.0f, 0.0f, 1.0f, "ct");
        attack  = addFloat ("attack", "Attack", 0.0f, 2.0f, 0.0f, 0.4f, "s");
        release = addFloat ("release", "Release", 0.005f, 4.0f, 0.08f, 0.4f, "s");
        gain    = addFloat ("gain", "Volume", -48.0f, 12.0f, 0.0f, 1.0f, "dB");
        pan     = addFloat ("pan", "Pan", -1.0f, 1.0f, 0.0f);
        oneShot = addBool ("oneshot", "One shot", true);
        reverse = addBool ("reverse", "Reverse", false);
        sliceMode = addChoice ("slicemode", "Slices", { "Off", L ("Grille", "Grid"), L ("Transitoires", "Transients") }, 0);
        sliceGrid = addChoice ("slicegrid", L ("Grille", "Grid"), { "4", "8", "16", "32", "64" }, 2);
        choke = addBool ("choke", "Choke slices", true);
        warp = addBool ("warp", L ("Boucle synchro", "Loop sync"), false);
        keyFollow = addBool ("keyfollow", L ("Suivre tonalite", "Follow key"), false);
    }

    SamplerProcessor::~SamplerProcessor() = default;

    void SamplerProcessor::setLoopInfo (double bpm, int beats, int key)
    {
        loopBpm = bpm; loopBeats = beats; loopKey = key;
    }

    void SamplerProcessor::ensureStretch()
    {
        if (stretch != nullptr) return;
        auto s = std::make_unique<Stretch>();
        s->presetDefault (2, (float) outRate);
        juce::AudioBuffer<float> buf (2, 8192 + s->outputSeekLength (4.0f) + 64);
        const juce::SpinLock::ScopedLockType sl (sampleLock);
        stretch = std::move (s);
        wIn = std::move (buf);
        wActive = false;
    }

    void SamplerProcessor::setWarp (bool on)
    {
        if (on) ensureStretch();
        warp->setValueNotifyingHost (on ? 1.0f : 0.0f);
    }

    int SamplerProcessor::keyTranspose() const
    {
        if (! keyFollow->get()) return 0;
        return Keys::syncShift (loopKey.load(), setKey.load());
    }

    double SamplerProcessor::loopLenSrc() const
    {
        const int len = sample != nullptr ? sample->buffer.getNumSamples() : 0;
        const double bpm = loopBpm.load();
        const int beats = loopBeats.load();
        if (bpm > 0 && beats > 0 && sample != nullptr)
            return juce::jlimit (1.0, (double) len - 2, beats * 60.0 / bpm * sample->sampleRate);
        return std::max (1.0, (double) len - 2);
    }

    // Démarre la boucle à son début (la sortie de l'étireur commence exactement ici)
    void SamplerProcessor::warpStart (double hostBpm)
    {
        const double rate = loopBpm.load() > 0 ? juce::jlimit (0.25, 4.0, hostBpm / loopBpm.load()) : 1.0;
        const double step = sample->sampleRate / outRate;
        const double L = loopLenSrc();
        const int seekLen = std::min (wIn.getNumSamples(), stretch->outputSeekLength ((float) rate));
        const float* sL = sample->buffer.getReadPointer (0);
        const float* sR = sample->buffer.getReadPointer (1);
        float* iL = wIn.getWritePointer (0); float* iR = wIn.getWritePointer (1);
        wFeed = 0;
        for (int k = 0; k < seekLen; ++k)
        {
            const int p0 = (int) wFeed; const float fr = (float) (wFeed - p0);
            iL[k] = sL[p0] + fr * (sL[p0 + 1] - sL[p0]);
            iR[k] = sR[p0] + fr * (sR[p0 + 1] - sR[p0]);
            wFeed += step; if (wFeed >= L) wFeed -= L;
        }
        float* ins[2] = { iL, iR };
        stretch->outputSeek (ins, seekLen);
        wOut = 0; wFrac = 0;
        wEnv = 0.0f;
        wActive = true; wReleasing = false; wReleaseIn = -1;
    }

    void SamplerProcessor::renderWarp (float* L, float* R, int n, double hostBpm)
    {
        if (! wActive.load() || n <= 0) { juce::FloatVectorOperations::clear (L, n); juce::FloatVectorOperations::clear (R, n); return; }
        const double rate = loopBpm.load() > 0 ? juce::jlimit (0.25, 4.0, hostBpm / loopBpm.load()) : 1.0;
        const double step = sample->sampleRate / outRate;
        const double Ls = loopLenSrc();
        const float tr = tune->get() + fine->get() / 100.0f + (float) keyTranspose();
        if (std::abs (tr - wTr) > 0.001f) { stretch->setTransposeSemitones (tr); wTr = tr; }

        const float* sL = sample->buffer.getReadPointer (0);
        const float* sR = sample->buffer.getReadPointer (1);
        float* iL = wIn.getWritePointer (0); float* iR = wIn.getWritePointer (1);
        const double want = n * rate + wFrac;
        const int m = juce::jlimit (0, wIn.getNumSamples(), (int) want);
        wFrac = want - m;
        for (int k = 0; k < m; ++k)
        {
            const int p0 = (int) wFeed; const float fr = (float) (wFeed - p0);
            iL[k] = sL[p0] + fr * (sL[p0 + 1] - sL[p0]);
            iR[k] = sR[p0] + fr * (sR[p0 + 1] - sR[p0]);
            wFeed += step; if (wFeed >= Ls) wFeed -= Ls;
        }
        float* ins[2] = { iL, iR };
        float* outs[2] = { L, R };
        stretch->process (ins, m, outs, n);
        wOut += n * rate * step;
        while (wOut >= Ls) wOut -= Ls;

        // enveloppe : fondu d'entrée 3 ms, de sortie 12 ms
        const float up = (float) (1.0 / (0.003 * outRate)), down = (float) (1.0 / (0.012 * outRate));
        for (int i = 0; i < n; ++i)
        {
            if (wReleaseIn >= 0 && --wReleaseIn < 0) wReleasing = true;
            if (wReleasing) { wEnv -= down; if (wEnv <= 0) { wEnv = 0; wActive = false; } }
            else if (wEnv < 1.0f) wEnv = std::min (1.0f, wEnv + up);
            L[i] *= wEnv; R[i] *= wEnv;
            if (! wActive.load()) { for (int k = i + 1; k < n; ++k) L[k] = R[k] = 0; break; }
        }
    }

    SampleData::Ptr stretchedCopy (const SampleData& s, double rate)
    {
        const int inN = s.buffer.getNumSamples();
        if (inN <= 0 || rate <= 0.0 || s.buffer.getNumChannels() < 2) return nullptr;
        rate = juce::jlimit (0.25, 4.0, rate);
        const int outN = juce::roundToInt (inN / rate);
        if (outN <= 0 || outN > (int) (s.sampleRate * 120)) return nullptr;
        signalsmith::stretch::SignalsmithStretch<float, void> st;
        st.presetDefault (2, (float) s.sampleRate);
        SampleData::Ptr out = new SampleData();
        out->file = s.file;
        out->name = s.name;
        out->sampleRate = s.sampleRate;
        out->isLoop = s.isLoop;
        out->loopBpm = s.loopBpm * rate;
        out->loopBeats = s.loopBeats;
        out->key = s.key;
        out->percussive = s.percussive;
        out->buffer.setSize (2, outN);
        const float* ins[2] = { s.buffer.getReadPointer (0), s.buffer.getReadPointer (1) };
        float* outs[2] = { out->buffer.getWritePointer (0), out->buffer.getWritePointer (1) };
        if (! st.exact (ins, inN, outs, outN)) return nullptr;
        out->computePeaks();
        return out;
    }

    static const int sliceGridValues[] = { 4, 8, 16, 32, 64 };

    void SamplerProcessor::setSliceMode (int mode, int grid)
    {
        int gi = 2;
        for (int k = 0; k < 5; ++k) if (sliceGridValues[k] == grid) gi = k;
        sliceGrid->setValueNotifyingHost (sliceGrid->convertTo0to1 ((float) gi));
        sliceMode->setValueNotifyingHost (sliceMode->convertTo0to1 ((float) juce::jlimit (0, 2, mode)));
    }

    int SamplerProcessor::getNumSlices() const
    {
        switch (sliceMode->getIndex())
        {
            case SliceGrid: return sliceGridValues[juce::jlimit (0, 4, sliceGrid->getIndex())];
            case SliceTransients: return std::max (1, (int) transients.size());
            default: return 0;
        }
    }

    std::vector<int> SamplerProcessor::getSliceStarts() const
    {
        std::vector<int> v;
        auto s = sample;
        if (s == nullptr) return v;
        const int len = s->buffer.getNumSamples();
        for (int i = 0; i < getNumSlices(); ++i) { double a, b; sliceBounds (i, len, a, b); v.push_back ((int) a); }
        return v;
    }

    void SamplerProcessor::sliceBounds (int i, int len, double& start, double& end) const
    {
        if (sliceMode->getIndex() == SliceTransients && ! transients.empty())
        {
            start = transients[(size_t) i];
            end = (size_t) i + 1 < transients.size() ? transients[(size_t) i + 1] : len - 1;
            return;
        }
        const int n = sliceGridValues[juce::jlimit (0, 4, sliceGrid->getIndex())];
        start = (double) len * i / n;
        end = (double) len * (i + 1) / n;
    }

    // Attaques : flux d'énergie positif, seuil adaptatif, 70 ms minimum entre deux slices
    std::vector<int> SamplerProcessor::detectTransients (const juce::AudioBuffer<float>& b, double sr, int maxSlices)
    {
        const int hop = 256, len = b.getNumSamples();
        const int frames = len / hop;
        std::vector<float> flux ((size_t) std::max (1, frames), 0.0f);
        float prev = 0;
        for (int f = 0; f < frames; ++f)
        {
            double e = 0;
            for (int c = 0; c < b.getNumChannels(); ++c)
            {
                const float* x = b.getReadPointer (c, f * hop);
                for (int i = 0; i < hop; ++i) e += x[i] * x[i];
            }
            const float le = std::log1p (1000.0f * (float) e / hop);
            flux[(size_t) f] = std::max (0.0f, le - prev);
            prev = le;
        }
        std::vector<std::pair<float, int>> cands;
        const int w = 6;
        for (int f = 1; f < frames - 1; ++f)
        {
            float mean = 0; int cnt = 0;
            for (int k = std::max (0, f - w * 2); k < std::min (frames, f + w * 2); ++k) { mean += flux[(size_t) k]; ++cnt; }
            mean /= std::max (1, cnt);
            const float v = flux[(size_t) f];
            if (v > mean * 1.6f + 0.05f && v >= flux[(size_t) f - 1] && v >= flux[(size_t) f + 1]) cands.push_back ({ v, f });
        }
        std::sort (cands.begin(), cands.end(), [] (auto& a, auto& c) { return a.first > c.first; });
        std::vector<int> pts { 0 };
        const int minDist = (int) (0.07 * sr);
        for (auto& [v, f] : cands)
        {
            if ((int) pts.size() >= maxSlices) break;
            const int p = f * hop;
            bool ok = true;
            for (int q : pts) if (std::abs (q - p) < minDist) { ok = false; break; }
            if (ok) pts.push_back (std::max (0, p - hop / 2));
        }
        std::sort (pts.begin(), pts.end());
        return pts;
    }

    void SamplerProcessor::stateLoaded()
    {
        if (auto s = sample) transients = detectTransients (s->buffer, s->sampleRate, 64);
        if (warp->get()) ensureStretch();
    }

    void SamplerProcessor::prepareToPlay (double sr, int)
    {
        const bool rateChanged = std::abs (sr - outRate) > 1.0;
        outRate = sr;
        for (auto& v : voices) v.active = false;
        if (rateChanged && stretch != nullptr)
        {
            const juce::SpinLock::ScopedLockType sl (sampleLock);
            stretch.reset();
        }
        if (warp->get()) ensureStretch();
        wActive = false;
    }

    void SamplerProcessor::setSample (SampleData::Ptr s)
    {
        std::vector<int> tr;
        if (s != nullptr) tr = detectTransients (s->buffer, s->sampleRate, 64);
        const juce::SpinLock::ScopedLockType sl (sampleLock);
        sample = s;
        transients = std::move (tr);
        for (auto& v : voices) v.active = false;
        wActive = false;
        if (s != nullptr) setLoopInfo (s->loopBpm, s->loopBeats, s->key);
    }

    void SamplerProcessor::startVoice (int key, float vel)
    {
        if (sample == nullptr) return;
        Voice* chosen = nullptr;
        for (auto& v : voices) if (! v.active) { chosen = &v; break; }
        if (chosen == nullptr)
        {
            chosen = &voices[0];
            for (auto& v : voices) if (v.pos > chosen->pos) chosen = &v;
        }
        const int len = sample->buffer.getNumSamples();
        const bool sliced = sliceMode->getIndex() != SliceOff;
        double start = 0, end = -1;
        if (sliced)
        {
            const int idx = key - 36;
            if (idx < 0 || idx >= getNumSlices()) return;
            sliceBounds (idx, len, start, end);
            if (choke->get()) for (auto& o : voices) if (o.active) o.releasing = true;
        }
        auto& v = *chosen;
        v.active = true;
        v.key = key;
        v.releasing = false;
        v.env = attack->get() <= 0.0005f ? 1.0f : 0.0f;
        v.gain = vel * vel;
        const double semis = (sliced ? 0 : key - 60) + tune->get() + fine->get() / 100.0;
        v.inc = std::pow (2.0, semis / 12.0) * sample->sampleRate / outRate;
        if (sliced) { v.pos = reverse->get() ? end - 2 : start; v.end = reverse->get() ? start : end; }
        else { v.pos = reverse->get() ? len - 2 : 0.0; v.end = -1; }
    }

    void SamplerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        buffer.clear();
        const juce::SpinLock::ScopedTryLockType sl (sampleLock);
        if (! sl.isLocked() || sample == nullptr) return;

        const int n = buffer.getNumSamples();

        if (warp->get() && stretch != nullptr && sample->buffer.getNumSamples() > 64)
        {
            double hostBpm = 120.0;
            if (auto* ph = getPlayHead())
                if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) hostBpm = *b;
            float* oL = buffer.getWritePointer (0);
            float* oR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : oL;
            int done = 0;
            auto renderTo = [&] (int upTo)
            {
                if (upTo > done) renderWarp (oL + done, oR + done, upTo - done, hostBpm);
                done = std::max (done, upTo);
            };
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                renderTo (juce::jlimit (0, n, meta.samplePosition));
                if (m.isNoteOn())
                {
                    // déjà en route et calée sur le début de boucle : on continue sans couper
                    const double Ls = loopLenSrc();
                    const double near = std::min (wOut, Ls - wOut) / sample->sampleRate;
                    if (wActive.load() && ! wReleasing && near < 0.035) wReleaseIn = -1;
                    else warpStart (hostBpm);
                }
                else if (m.isNoteOff()) { if (wActive.load() && wReleaseIn < 0) wReleaseIn = (int) (0.006 * outRate); }
                else if (m.isAllNotesOff() || m.isAllSoundOff()) wReleasing = true;
            }
            renderTo (n);
            const float g = juce::Decibels::decibelsToGain (gain->get());
            const float pn = pan->get();
            juce::FloatVectorOperations::multiply (oL, g * std::min (1.0f, 1.0f - pn), n);
            if (oR != oL) juce::FloatVectorOperations::multiply (oR, g * std::min (1.0f, 1.0f + pn), n);
            return;
        }
        wActive = false;

        const auto& src = sample->buffer;
        const int len = src.getNumSamples();
        const float* sL = src.getReadPointer (0);
        const float* sR = src.getReadPointer (std::min (1, src.getNumChannels() - 1));
        float* outL = buffer.getWritePointer (0);
        float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

        const float g = juce::Decibels::decibelsToGain (gain->get());
        const float pn = pan->get();
        const float gl = g * std::min (1.0f, 1.0f - pn), gr = g * std::min (1.0f, 1.0f + pn);
        const float atkInc = attack->get() <= 0.0005f ? 1.0f : (float) (1.0 / (attack->get() * outRate));
        const float relDec = (float) (1.0 / (release->get() * outRate));
        const bool rev = reverse->get();

        auto it = midi.begin();
        for (int i = 0; i < n; ++i)
        {
            while (it != midi.end() && (*it).samplePosition <= i)
            {
                const auto m = (*it).getMessage();
                if (m.isNoteOn())
                {
                    startVoice (m.getNoteNumber(), m.getFloatVelocity());
                }
                else if (m.isNoteOff())
                {
                    if (! oneShot->get())
                        for (auto& v : voices)
                            if (v.active && v.key == m.getNoteNumber()) v.releasing = true;
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    for (auto& v : voices) v.releasing = true;
                }
                ++it;
            }

            float l = 0, r = 0;
            for (auto& v : voices)
            {
                if (! v.active) continue;
                const int p0 = (int) v.pos;
                if (p0 < 0 || p0 >= len - 1) { v.active = false; continue; }
                if (v.end >= 0 && ! v.releasing && (rev ? v.pos <= v.end : v.pos >= v.end)) v.releasing = true;   // fin de slice : fondu court
                const float fr = (float) (v.pos - p0);
                const float a = sL[p0] + fr * (sL[p0 + 1] - sL[p0]);
                const float b = sR[p0] + fr * (sR[p0 + 1] - sR[p0]);
                if (v.releasing) { v.env -= relDec; if (v.env <= 0) { v.active = false; continue; } }
                else if (v.env < 1.0f) v.env = std::min (1.0f, v.env + atkInc);
                const float amp = v.env * v.gain;
                l += a * amp; r += b * amp;
                v.pos += rev ? -v.inc : v.inc;
            }
            outL[i] = l * gl;
            if (outR) outR[i] = r * gr;
        }
    }

    void SamplerProcessor::getStateInformation (juce::MemoryBlock& mb)
    {
        juce::XmlElement xml ("STATE");
        for (auto* prm : getParameters())
            if (auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
                xml.setAttribute (wid->paramID, (double) prm->getValue());
        if (sample != nullptr)
            xml.setAttribute ("sample", sample->builtinId.isNotEmpty() ? sample->builtinId
                                                                        : sample->file.getFullPathName());
        xml.setAttribute ("loopBpm", loopBpm.load());
        xml.setAttribute ("loopBeats", loopBeats.load());
        xml.setAttribute ("loopKey", loopKey.load());
        copyXmlToBinary (xml, mb);
    }

    void SamplerProcessor::setStateInformation (const void* data, int size)
    {
        BuiltinProcessor::setStateInformation (data, size);
        if (auto xml = getXmlFromBinary (data, size))
            if (xml->hasAttribute ("sample") && sampleResolver)
                if (auto s = sampleResolver (xml->getStringAttribute ("sample")))
                    setSample (s);
        if (auto xml = getXmlFromBinary (data, size))
            if (xml->getDoubleAttribute ("loopBpm") > 0)
                setLoopInfo (xml->getDoubleAttribute ("loopBpm"), xml->getIntAttribute ("loopBeats"), xml->getIntAttribute ("loopKey", -1));
    }

    //==============================================================================
    // SYNTH
    //==============================================================================
    SynthProcessor::SynthProcessor() : BuiltinProcessor ("pushdj.synth", "PushDJ Synth", true)
    {
        wave    = addChoice ("wave", "Wave", { "Saw", "Square", "Triangle", "Sine", "SuperSaw" }, 0);
        octave  = addFloat ("octave", "Octave", -3.0f, 3.0f, 0.0f);
        detune  = addFloat ("detune", "Detune", 0.0f, 50.0f, 12.0f, 1.0f, "ct");
        cutoff  = addFloat ("cutoff", "Cutoff", 30.0f, 18000.0f, 2400.0f, 0.3f, "Hz");
        reso    = addFloat ("reso", "Resonance", 0.0f, 0.98f, 0.25f);
        envAmt  = addFloat ("envamt", "Filter Env", 0.0f, 1.0f, 0.35f);
        fAttack = addFloat ("fattack", "Filt Attack", 0.0f, 3.0f, 0.0f, 0.4f, "s");
        fDecay  = addFloat ("fdecay", "Filt Decay", 0.01f, 4.0f, 0.35f, 0.4f, "s");
        attack  = addFloat ("attack", "Attack", 0.001f, 4.0f, 0.004f, 0.4f, "s");
        decay   = addFloat ("decay", "Decay", 0.01f, 4.0f, 0.3f, 0.4f, "s");
        sustain = addFloat ("sustain", "Sustain", 0.0f, 1.0f, 0.7f);
        release = addFloat ("release", "Release", 0.005f, 6.0f, 0.25f, 0.4f, "s");
        glide   = addFloat ("glide", "Glide", 0.0f, 1.0f, 0.0f, 0.5f, "s");
        gain    = addFloat ("gain", "Volume", -48.0f, 6.0f, -8.0f, 1.0f, "dB");
        mono    = addBool ("mono", "Mono", false);
    }

    void SynthProcessor::prepareToPlay (double sr, int)
    {
        rate = sr;
        for (auto& v : voices) { v.active = false; v.amp.setSampleRate (sr); v.filt.setSampleRate (sr); }
    }

    void SynthProcessor::noteOn (int key, float vel)
    {
        juce::ADSR::Parameters ap { attack->get(), decay->get(), sustain->get(), release->get() };
        juce::ADSR::Parameters fp { fAttack->get(), fDecay->get(), 0.0f, release->get() };
        const double prevFreq = juce::MidiMessage::getMidiNoteInHertz (lastKey);
        lastKey = key;

        Voice* v = nullptr;
        if (mono->get())
        {
            v = &voices[0];
            const bool legato = v->active && v->amp.isActive();
            v->active = true; v->key = key; v->vel = vel;
            v->amp.setParameters (ap); v->filt.setParameters (fp);
            if (! legato) { v->amp.noteOn(); v->filt.noteOn(); v->glideFreq = prevFreq; }
            return;
        }
        for (auto& x : voices) if (! x.active) { v = &x; break; }
        if (v == nullptr) v = &voices[(size_t) (key % (int) voices.size())];
        v->active = true; v->key = key; v->vel = vel;
        v->ic1L = v->ic2L = v->ic1R = v->ic2R = 0;
        v->glideFreq = glide->get() > 0.001f ? prevFreq : juce::MidiMessage::getMidiNoteInHertz (key);
        v->amp.setParameters (ap); v->filt.setParameters (fp);
        v->amp.noteOn(); v->filt.noteOn();
    }

    void SynthProcessor::noteOff (int key)
    {
        for (auto& v : voices)
            if (v.active && v.key == key) { v.amp.noteOff(); v.filt.noteOff(); }
    }

    static inline double polyBlep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }

    void SynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        buffer.clear();
        const int n = buffer.getNumSamples();
        float* outL = buffer.getWritePointer (0);
        float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : outL;

        const int w = wave->getIndex();
        const double det = detune->get() / 1200.0;
        const float baseCut = cutoff->get(), res = reso->get(), ea = envAmt->get();
        const float g = juce::Decibels::decibelsToGain (gain->get());
        const double oct = std::round (octave->get());
        const double glideCoef = glide->get() > 0.001f ? 1.0 - std::exp (-1.0 / (glide->get() * rate * 0.25)) : 1.0;

        auto it = midi.begin();
        for (int i = 0; i < n; ++i)
        {
            while (it != midi.end() && (*it).samplePosition <= i)
            {
                const auto m = (*it).getMessage();
                if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getFloatVelocity());
                else if (m.isNoteOff()) noteOff (m.getNoteNumber());
                else if (m.isPitchWheel()) pitchBend = (m.getPitchWheelValue() - 8192) / 8192.0f;
                else if (m.isControllerOfType (1)) modWheel = m.getControllerValue() / 127.0f;
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) { v.amp.noteOff(); v.filt.noteOff(); }
                ++it;
            }

            float l = 0, r = 0;
            for (auto& v : voices)
            {
                if (! v.active) continue;
                const float ae = v.amp.getNextSample();
                const float fe = v.filt.getNextSample();
                if (! v.amp.isActive()) { v.active = false; continue; }

                const double target = juce::MidiMessage::getMidiNoteInHertz (v.key) * std::pow (2.0, oct + pitchBend * 2.0 / 12.0);
                v.glideFreq += (target - v.glideFreq) * glideCoef;
                const double f = v.glideFreq;

                double sl = 0, sr = 0;
                auto osc = [&] (int idx, double freq) -> double
                {
                    const double dt = freq / rate;
                    double& ph = v.phase[(size_t) idx];
                    double s = 0;
                    switch (w)
                    {
                        case 1:  s = (ph < 0.5 ? 1.0 : -1.0) + polyBlep (ph, dt) - polyBlep (std::fmod (ph + 0.5, 1.0), dt); break;
                        case 2:  s = 4.0 * std::abs (ph - 0.5) - 1.0; break;
                        case 3:  s = std::sin (ph * juce::MathConstants<double>::twoPi); break;
                        default: s = 2.0 * ph - 1.0 - polyBlep (ph, dt); break;
                    }
                    ph += dt; if (ph >= 1.0) ph -= 1.0;
                    return s;
                };

                if (w == 4)
                {
                    static const double off[7] = { 0, -1, 1, -0.6, 0.6, -0.25, 0.25 };
                    for (int k = 0; k < 7; ++k)
                    {
                        const double s = [&] { const double fr = f * std::pow (2.0, off[k] * det * 3.0);
                                               const double dt = fr / rate; double& ph = v.phase[(size_t) k];
                                               double o = 2.0 * ph - 1.0 - polyBlep (ph, dt);
                                               ph += dt; if (ph >= 1.0) ph -= 1.0; return o; }();
                        if (k == 0) { sl += s; sr += s; }
                        else if (k % 2) sl += s * 0.8; else sr += s * 0.8;
                    }
                    sl *= 0.3; sr *= 0.3;
                }
                else
                {
                    const double a = osc (0, f * std::pow (2.0, det));
                    const double b = osc (1, f * std::pow (2.0, -det));
                    sl = a * 0.6 + b * 0.4; sr = a * 0.4 + b * 0.6;
                }

                // Filtre TPT SVF (passe-bas)
                const float fc = juce::jlimit (20.0f, (float) (rate * 0.45),
                                               baseCut * std::pow (2.0f, ea * fe * 6.0f + modWheel * 2.0f));
                const float gg = std::tan (juce::MathConstants<float>::pi * fc / (float) rate);
                const float k = 2.0f - 2.0f * res;
                const float a1 = 1.0f / (1.0f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
                auto svf = [&] (float x, float& ic1, float& ic2)
                {
                    const float v3 = x - ic2;
                    const float v1 = a1 * ic1 + a2 * v3;
                    const float v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                    return v2;
                };
                const float amp = ae * (0.3f + 0.7f * v.vel);
                l += svf ((float) sl, v.ic1L, v.ic2L) * amp;
                r += svf ((float) sr, v.ic1R, v.ic2R) * amp;
            }
            outL[i] = std::tanh (l * g);
            outR[i] = std::tanh (r * g);
        }
    }

    //==============================================================================
    // EFFETS
    //==============================================================================
    FxProcessor::FxProcessor (const juce::String& id, const juce::String& name) : BuiltinProcessor (id, name, false)
    {
        if (id == "pushdj.fx.eq")
        {
            p.push_back (addFloat ("low", "Low", -18, 18, 0, 1, "dB"));
            p.push_back (addFloat ("mid", "Mid", -18, 18, 0, 1, "dB"));
            p.push_back (addFloat ("high", "High", -18, 18, 0, 1, "dB"));
            p.push_back (addFloat ("midfreq", "Mid Freq", 200, 6000, 1000, 0.4f, "Hz"));
        }
        else if (id == "pushdj.fx.filter")
        {
            choice = addChoice ("mode", "Mode", { "Low pass", "High pass", "Band pass" }, 0);
            p.push_back (addFloat ("cutoff", "Cutoff", 20, 20000, 20000, 0.25f, "Hz"));
            p.push_back (addFloat ("reso", "Resonance", 0, 0.97f, 0.2f));
        }
        else if (id == "pushdj.fx.delay")
        {
            choice = addChoice ("time", "Time", { "1/16", "1/8", "1/8 D", "1/4", "1/4 D", "1/2" }, 2);
            p.push_back (addFloat ("feedback", "Feedback", 0, 0.95f, 0.4f));
            p.push_back (addFloat ("mix", "Mix", 0, 1, 0.3f));
            p.push_back (addFloat ("tone", "Tone", 500, 18000, 6000, 0.4f, "Hz"));
            p.push_back (addFloat ("pingpong", "Ping-pong", 0, 1, 0.5f));
        }
        else if (id == "pushdj.fx.reverb")
        {
            p.push_back (addFloat ("size", "Size", 0, 1, 0.6f));
            p.push_back (addFloat ("damp", "Damping", 0, 1, 0.4f));
            p.push_back (addFloat ("width", "Width", 0, 1, 1.0f));
            p.push_back (addFloat ("mix", "Mix", 0, 1, 0.25f));
        }
        else if (id == "pushdj.fx.comp")
        {
            p.push_back (addFloat ("thresh", "Threshold", -60, 0, -18, 1, "dB"));
            p.push_back (addFloat ("ratio", "Ratio", 1, 20, 4, 0.5f));
            p.push_back (addFloat ("attack", "Attack", 0.1f, 200, 10, 0.4f, "ms"));
            p.push_back (addFloat ("release", "Release", 5, 1000, 120, 0.4f, "ms"));
            p.push_back (addFloat ("makeup", "Makeup", 0, 24, 3, 1, "dB"));
        }
        else if (id == "pushdj.fx.dist")
        {
            p.push_back (addFloat ("drive", "Drive", 0, 1, 0.3f));
            p.push_back (addFloat ("tone", "Tone", 500, 18000, 9000, 0.4f, "Hz"));
            p.push_back (addFloat ("mix", "Mix", 0, 1, 1.0f));
            p.push_back (addFloat ("out", "Output", -24, 6, -3, 1, "dB"));
        }
        else if (id == "pushdj.fx.chorus")
        {
            p.push_back (addFloat ("rate", "Rate", 0.05f, 5, 0.6f, 0.5f, "Hz"));
            p.push_back (addFloat ("depth", "Depth", 0, 1, 0.35f));
            p.push_back (addFloat ("mix", "Mix", 0, 1, 0.5f));
        }
        else if (id == "pushdj.fx.limiter")
        {
            p.push_back (addFloat ("thresh", "Threshold", -24, 0, -1, 1, "dB"));
            p.push_back (addFloat ("release", "Release", 1, 500, 60, 0.5f, "ms"));
        }
    }

    double FxProcessor::bpmForDelay() const
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) return *b;
        return 120.0;
    }

    void FxProcessor::prepareToPlay (double sr, int bs)
    {
        rate = sr;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) std::max (bs, 16), 2 };
        comp.prepare (spec); limiter.prepare (spec); chorus.prepare (spec);
        reverb.setSampleRate (sr); reverb.reset();
        delayBuf.setSize (2, (int) (sr * 4.0) + 1); delayBuf.clear(); delayWrite = 0;
        for (auto& b : eq) for (auto& f : b) f.reset();
        for (auto& lv : lastEq) lv = -999;
        std::memset (svf, 0, sizeof (svf));
    }

    void FxProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
    {
        const int n = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        float* L = buffer.getWritePointer (0);
        float* R = buffer.getWritePointer (1);

        if (builtinId == "pushdj.fx.eq")
        {
            const float vals[3] = { p[0]->get(), p[1]->get() + p[3]->get() * 0.0001f, p[2]->get() };
            for (int b = 0; b < 3; ++b)
                if (vals[b] != lastEq[b])
                {
                    lastEq[b] = vals[b];
                    const float gf = juce::Decibels::decibelsToGain (b == 1 ? p[1]->get() : vals[b]);
                    auto c = b == 0 ? juce::dsp::IIR::Coefficients<float>::makeLowShelf (rate, 180.0, 0.7, gf)
                           : b == 1 ? juce::dsp::IIR::Coefficients<float>::makePeakFilter (rate, p[3]->get(), 0.8, gf)
                                    : juce::dsp::IIR::Coefficients<float>::makeHighShelf (rate, 6000.0, 0.7, gf);
                    eq[b][0].coefficients = c; eq[b][1].coefficients = c;
                }
            for (int i = 0; i < n; ++i)
                for (int b = 0; b < 3; ++b) { L[i] = eq[b][0].processSample (L[i]); R[i] = eq[b][1].processSample (R[i]); }
        }
        else if (builtinId == "pushdj.fx.filter")
        {
            const float fc = juce::jlimit (20.0f, (float) rate * 0.45f, p[0]->get());
            const float gg = std::tan (juce::MathConstants<float>::pi * fc / (float) rate);
            const float k = 2.0f - 2.0f * p[1]->get();
            const float a1 = 1.0f / (1.0f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
            const int mode = choice->getIndex();
            for (int ch = 0; ch < 2; ++ch)
            {
                float* d = ch == 0 ? L : R;
                float& ic1 = svf[ch][0]; float& ic2 = svf[ch][1];
                for (int i = 0; i < n; ++i)
                {
                    const float v3 = d[i] - ic2;
                    const float v1 = a1 * ic1 + a2 * v3;
                    const float v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                    d[i] = mode == 0 ? v2 : mode == 1 ? d[i] - k * v1 - v2 : v1;
                }
            }
        }
        else if (builtinId == "pushdj.fx.delay")
        {
            static const double beats[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
            const int dlen = delayBuf.getNumSamples();
            const int dsamp = juce::jlimit (1, dlen - 1, (int) (60.0 / bpmForDelay() * beats[choice->getIndex()] * rate));
            const float fb = p[0]->get(), mix = p[1]->get(), pp = p[3]->get();
            const float toneCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * p[2]->get() / (float) rate);
            float* dl = delayBuf.getWritePointer (0);
            float* dr = delayBuf.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                const int rp = (delayWrite - dsamp + dlen) % dlen;
                const float yl = dl[rp], yr = dr[rp];
                const float inL = L[i], inR = R[i];
                float wl = inL + (yl * (1 - pp) + yr * pp) * fb;
                float wr = inR + (yr * (1 - pp) + yl * pp) * fb;
                svf[0][0] += (wl - svf[0][0]) * toneCoef; svf[1][0] += (wr - svf[1][0]) * toneCoef;
                dl[delayWrite] = svf[0][0]; dr[delayWrite] = svf[1][0];
                delayWrite = (delayWrite + 1) % dlen;
                L[i] = inL + yl * mix; R[i] = inR + yr * mix;
            }
        }
        else if (builtinId == "pushdj.fx.reverb")
        {
            juce::Reverb::Parameters rp;
            rp.roomSize = p[0]->get(); rp.damping = p[1]->get(); rp.width = p[2]->get();
            rp.wetLevel = p[3]->get(); rp.dryLevel = 1.0f - p[3]->get() * 0.5f; rp.freezeMode = 0;
            reverb.setParameters (rp);
            reverb.processStereo (L, R, n);
        }
        else if (builtinId == "pushdj.fx.comp")
        {
            comp.setThreshold (p[0]->get()); comp.setRatio (p[1]->get());
            comp.setAttack (p[2]->get()); comp.setRelease (p[3]->get());
            juce::dsp::AudioBlock<float> blk (buffer);
            auto sub = blk.getSubsetChannelBlock (0, 2);
            comp.process (juce::dsp::ProcessContextReplacing<float> (sub));
            buffer.applyGain (0, 0, n, juce::Decibels::decibelsToGain (p[4]->get()));
            buffer.applyGain (1, 0, n, juce::Decibels::decibelsToGain (p[4]->get()));
        }
        else if (builtinId == "pushdj.fx.dist")
        {
            const float drive = 1.0f + p[0]->get() * 40.0f, mix = p[2]->get();
            const float out = juce::Decibels::decibelsToGain (p[3]->get());
            const float tc = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * p[1]->get() / (float) rate);
            for (int i = 0; i < n; ++i)
            {
                const float a = std::tanh (L[i] * drive) / std::tanh (drive) ;
                const float b = std::tanh (R[i] * drive) / std::tanh (drive);
                svf[0][0] += (a - svf[0][0]) * tc; svf[1][0] += (b - svf[1][0]) * tc;
                L[i] = (L[i] * (1 - mix) + svf[0][0] * mix) * out;
                R[i] = (R[i] * (1 - mix) + svf[1][0] * mix) * out;
            }
        }
        else if (builtinId == "pushdj.fx.chorus")
        {
            chorus.setRate (p[0]->get()); chorus.setDepth (p[1]->get()); chorus.setMix (p[2]->get());
            chorus.setCentreDelay (8.0f); chorus.setFeedback (0.1f);
            juce::dsp::AudioBlock<float> blk (buffer);
            auto sub = blk.getSubsetChannelBlock (0, 2);
            chorus.process (juce::dsp::ProcessContextReplacing<float> (sub));
        }
        else if (builtinId == "pushdj.fx.limiter")
        {
            limiter.setThreshold (p[0]->get()); limiter.setRelease (p[1]->get());
            juce::dsp::AudioBlock<float> blk (buffer);
            auto sub = blk.getSubsetChannelBlock (0, 2);
            limiter.process (juce::dsp::ProcessContextReplacing<float> (sub));
        }
    }

    //==============================================================================
    const std::vector<BuiltinInfo>& builtinList()
    {
        static const std::vector<BuiltinInfo> list {
            { "pushdj.synth",      "PushDJ Synth",      true },
            { "pushdj.sampler",    "PushDJ Sampler",    true },
            { "pushdj.fx.eq",      "PushDJ EQ",         false },
            { "pushdj.fx.filter",  "PushDJ Filter",     false },
            { "pushdj.fx.delay",   "PushDJ Delay",      false },
            { "pushdj.fx.reverb",  "PushDJ Reverb",     false },
            { "pushdj.fx.comp",    "PushDJ Compressor", false },
            { "pushdj.fx.dist",    "PushDJ Drive",      false },
            { "pushdj.fx.chorus",  "PushDJ Chorus",     false },
            { "pushdj.fx.limiter", "PushDJ Limiter",    false },
        };
        return list;
    }

    std::unique_ptr<juce::AudioProcessor> createBuiltin (const juce::String& id)
    {
        if (id == "pushdj.synth") return std::make_unique<SynthProcessor>();
        if (id == "pushdj.sampler") return std::make_unique<SamplerProcessor>();
        for (auto& b : builtinList())
            if (b.id == id && ! b.instrument) return std::make_unique<FxProcessor> (b.id, b.name);
        return nullptr;
    }

    //==============================================================================
    // Kit de batterie synthétisé
    //==============================================================================
    juce::StringArray builtinDrumIds()
    {
        return { "builtin:kick", "builtin:clap", "builtin:hat", "builtin:snare",
                 "builtin:openhat", "builtin:808", "builtin:tom", "builtin:rim", "builtin:perc" };
    }

    SampleData::Ptr makeBuiltinDrum (const juce::String& id)
    {
        const double sr = 44100.0;
        juce::Random rnd (0x7041 + id.hashCode());
        auto noise = [&] { return rnd.nextFloat() * 2.0f - 1.0f; };

        double len = 0.5;
        if (id.endsWith ("hat")) len = 0.12;
        if (id.endsWith ("openhat")) len = 0.6;
        if (id.endsWith ("808")) len = 1.4;
        if (id.endsWith ("rim")) len = 0.08;

        SampleData::Ptr s = new SampleData();
        s->builtinId = id;
        s->name = id.fromFirstOccurrenceOf (":", false, false);
        s->name = s->name.substring (0, 1).toUpperCase() + s->name.substring (1);
        s->sampleRate = sr;
        const int n = (int) (len * sr);
        s->buffer.setSize (2, n);
        float* d = s->buffer.getWritePointer (0);

        double ph = 0;
        float hp = 0, lpState = 0, bp1 = 0, bp2 = 0;
        auto bandpass = [&] (float x, float f, float q)   // SVF band-pass simple
        {
            const float g = std::tan (juce::MathConstants<float>::pi * f / (float) sr);
            const float k = 1.0f / q;
            const float a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - bp2, v1 = a1 * bp1 + a2 * v3, v2 = bp2 + a2 * bp1 + a3 * v3;
            bp1 = 2 * v1 - bp1; bp2 = 2 * v2 - bp2;
            return v1;
        };

        for (int i = 0; i < n; ++i)
        {
            const float t = (float) (i / sr);
            float y = 0;
            if (id == "builtin:kick")
            {
                const double f = 48.0 + 120.0 * std::exp (-t * 28.0);
                ph += f / sr;
                y = (float) std::sin (ph * juce::MathConstants<double>::twoPi) * std::exp (-t * 6.5f);
                y += noise() * std::exp (-t * 300.0f) * 0.3f;
                y = std::tanh (y * 1.6f);
            }
            else if (id == "builtin:808")
            {
                const double f = 46.0 + 60.0 * std::exp (-t * 18.0);
                ph += f / sr;
                y = std::tanh ((float) std::sin (ph * juce::MathConstants<double>::twoPi) * 2.2f) * std::exp (-t * 2.2f);
            }
            else if (id == "builtin:snare")
            {
                ph += 185.0 / sr;
                const float tone = (float) std::sin (ph * juce::MathConstants<double>::twoPi) * std::exp (-t * 22.0f);
                const float nz = noise(); hp = nz - lpState; lpState += (nz - lpState) * 0.15f;
                y = tone * 0.55f + hp * std::exp (-t * 14.0f) * 0.7f;
            }
            else if (id == "builtin:clap")
            {
                float env = 0;
                for (int b = 0; b < 3; ++b) { const float tb = t - b * 0.011f; if (tb >= 0 && tb < 0.011f) env = std::max (env, std::exp (-tb * 250.0f)); }
                if (t > 0.022f) env = std::max (env, std::exp (-(t - 0.022f) * 13.0f));
                y = bandpass (noise(), 1300.0f, 1.2f) * env * 1.8f;
            }
            else if (id == "builtin:hat" || id == "builtin:openhat")
            {
                const float nz = noise(); hp = nz - lpState; lpState += (nz - lpState) * 0.55f;
                y = hp * std::exp (-t * (id == "builtin:hat" ? 55.0f : 7.0f)) * 0.6f;
            }
            else if (id == "builtin:tom")
            {
                const double f = 95.0 + 60.0 * std::exp (-t * 15.0);
                ph += f / sr;
                y = (float) std::sin (ph * juce::MathConstants<double>::twoPi) * std::exp (-t * 9.0f);
            }
            else if (id == "builtin:rim")
            {
                y = bandpass (noise() * 0.5f + (float) std::sin (t * 1700.0f * juce::MathConstants<float>::twoPi), 1700.0f, 4.0f)
                    * std::exp (-t * 70.0f) * 1.5f;
            }
            else // perc : cloche type cowbell
            {
                const float a = std::fmod (t * 540.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
                const float b = std::fmod (t * 800.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
                y = bandpass ((a + b) * 0.5f, 900.0f, 2.0f) * std::exp (-t * 12.0f) * 1.2f;
            }
            // fondu de fin
            const float fade = std::min (1.0f, (float) (n - i) / 200.0f);
            d[i] = juce::jlimit (-1.0f, 1.0f, y * 0.9f * fade);
        }
        s->buffer.copyFrom (1, 0, s->buffer, 0, 0, n);
        s->computePeaks();
        return s;
    }
}

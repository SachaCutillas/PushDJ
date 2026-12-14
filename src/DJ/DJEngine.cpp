#include "DJEngine.h"
#include "BeatGrid.h"
#include <signalsmith-stretch/signalsmith-stretch.h>
#include "../Live/LiveEngine.h"

namespace pushdj
{
    //==============================================================================
    // Analyse
    //==============================================================================
    BpmResult detectBpm (const float* mono, int numSamples, double sr)
    {
        BpmResult res;
        const int hopN = 512;
        const int frames = numSamples / hopN;
        if (frames < 200) return res;
        const double hopSec = hopN / sr;

        // Enveloppe d'attaques : flux d'énergie (graves renforcés)
        std::vector<float> env ((size_t) frames, 0.0f);
        float lp = 0, prevE = 0;
        const float lpc = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 150.0f / (float) sr);
        for (int f = 0; f < frames; ++f)
        {
            double eLow = 0, eAll = 0;
            for (int i = 0; i < hopN; ++i)
            {
                const float x = mono[f * hopN + i];
                lp += (x - lp) * lpc;
                eLow += lp * lp; eAll += x * x;
            }
            const float e = std::log1p (100.0f * (float) (eLow * 3.0 + eAll) / hopN);
            env[(size_t) f] = std::max (0.0f, e - prevE);
            prevE = e;
        }
        // Normalisation (retire la moyenne locale)
        {
            std::vector<float> tmp (env);
            const int w = 8;
            for (int f = 0; f < frames; ++f)
            {
                float m = 0; int c = 0;
                for (int k = std::max (0, f - w); k < std::min (frames, f + w); ++k) { m += tmp[(size_t) k]; ++c; }
                env[(size_t) f] = std::max (0.0f, tmp[(size_t) f] - m / (float) c);
            }
        }

        auto sample = [&] (double idx) -> float
        {
            const int i0 = (int) idx;
            if (i0 < 0 || i0 >= frames - 1) return 0.0f;
            const float fr = (float) (idx - i0);
            return env[(size_t) i0] * (1 - fr) + env[(size_t) i0 + 1] * fr;
        };

        auto comb = [&] (double bpm, double& bestPhase) -> double
        {
            const double period = 60.0 / bpm / hopSec;
            double best = -1;
            const int phases = 24;
            for (int ph = 0; ph < phases; ++ph)
            {
                const double off = period * ph / phases;
                double sum = 0; int cnt = 0;
                for (double x = off; x < frames - 1; x += period) { sum += sample (x) + 0.5 * sample (x + period * 0.5); ++cnt; }
                const double sc = cnt ? sum / cnt : 0;
                if (sc > best) { best = sc; bestPhase = off; }
            }
            return best;
        };

        double bestBpm = 120, bestScore = -1, bestPh = 0;
        for (double b = 78.0; b <= 180.0; b += 0.25)
        {
            double ph = 0;
            const double s = comb (b, ph);
            if (s > bestScore) { bestScore = s; bestBpm = b; bestPh = ph; }
        }
        for (double b = bestBpm - 0.3; b <= bestBpm + 0.3; b += 0.01)
        {
            double ph = 0;
            const double s = comb (b, ph);
            if (s > bestScore) { bestScore = s; bestBpm = b; bestPh = ph; }
        }
        if (std::abs (bestBpm - std::round (bestBpm)) < 0.08) bestBpm = std::round (bestBpm);
        res.bpm = std::round (bestBpm * 100.0) / 100.0;
        res.firstBeat = bestPh * hopSec;
        return res;
    }

    void parseTitleArtist (const juce::File& f, const juce::StringPairArray& meta, juce::String& title, juce::String& artist)
    {
        for (auto& k : meta.getAllKeys())
        {
            const auto lk = k.toLowerCase();
            if (title.isEmpty() && (lk == "title" || lk == "tit2" || lk.endsWith ("title"))) title = meta[k];
            if (artist.isEmpty() && (lk == "artist" || lk == "tpe1" || lk.endsWith ("artist"))) artist = meta[k];
        }
        if (title.isEmpty())
        {
            const auto name = f.getFileNameWithoutExtension();
            if (name.contains (" - "))
            {
                artist = name.upToFirstOccurrenceOf (" - ", false, false).trim();
                title = name.fromFirstOccurrenceOf (" - ", false, false).trim();
            }
            else title = name;
        }
    }

    Track::Ptr loadTrack (const juce::File& f, juce::AudioFormatManager& fm, double knownBpm)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        if (reader == nullptr || reader->lengthInSamples <= 0) return nullptr;

        Track::Ptr t = new Track();
        t->file = f;
        t->sampleRate = reader->sampleRate;
        const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60 * 30));
        t->audio.setSize (2, len);
        reader->read (&t->audio, 0, len, 0, true, true);
        parseTitleArtist (f, reader->metadataValues, t->title, t->artist);

        // Mono + forme d'onde 3 bandes
        std::vector<float> mono ((size_t) len);
        const float* l = t->audio.getReadPointer (0);
        const float* r = t->audio.getReadPointer (1);
        for (int i = 0; i < len; ++i) mono[(size_t) i] = 0.5f * (l[i] + r[i]);

        const int pts = len / Track::hop + 1;
        t->wLow.assign ((size_t) pts, 0); t->wMid.assign ((size_t) pts, 0); t->wHigh.assign ((size_t) pts, 0);
        {
            // Séparation 3 bandes (filtres 2x2 pôles) : graves < 200 Hz < médiums < 3,5 kHz < aigus
            using Coefs = juce::dsp::IIR::Coefficients<float>;
            const double sr = t->sampleRate;
            juce::dsp::IIR::Filter<float> lo1 (Coefs::makeLowPass (sr, 200.0)), lo2 (Coefs::makeLowPass (sr, 200.0)),
                                          hp1 (Coefs::makeHighPass (sr, 200.0)), hp2 (Coefs::makeHighPass (sr, 200.0)),
                                          ml1 (Coefs::makeLowPass (sr, 3500.0)), ml2 (Coefs::makeLowPass (sr, 3500.0)),
                                          hi1 (Coefs::makeHighPass (sr, 3500.0)), hi2 (Coefs::makeHighPass (sr, 3500.0));
            std::vector<float> rl ((size_t) pts), rm ((size_t) pts), rh ((size_t) pts);
            double sL = 0, sM = 0, sH = 0;
            int cnt = 0;
            for (int i = 0; i < len; ++i)
            {
                const float x = mono[(size_t) i];
                const float lo = lo2.processSample (lo1.processSample (x));
                const float md = ml2.processSample (ml1.processSample (hp2.processSample (hp1.processSample (x))));
                const float hi = hi2.processSample (hi1.processSample (x));
                sL += lo * lo; sM += md * md; sH += hi * hi; ++cnt;
                if ((i + 1) % Track::hop == 0 || i == len - 1)
                {
                    const size_t k = (size_t) (i / Track::hop);
                    rl[k] = (float) std::sqrt (sL / cnt); rm[k] = (float) std::sqrt (sM / cnt); rh[k] = (float) std::sqrt (sH / cnt);
                    sL = sM = sH = 0; cnt = 0;
                }
            }
            // Normalisation par bande (98e centile) avec les proportions de Rekordbox
            auto pack = [] (const std::vector<float>& v, std::vector<juce::uint8>& out, float target)
            {
                std::vector<float> sorted (v);
                const size_t q = std::min (sorted.size() - 1, (size_t) (sorted.size() * 0.98));
                std::nth_element (sorted.begin(), sorted.begin() + (std::ptrdiff_t) q, sorted.end());
                const float ref = std::max (1.0e-5f, sorted[q]);
                for (size_t k = 0; k < v.size(); ++k)
                    out[k] = (juce::uint8) juce::jlimit (0.0f, 255.0f, std::pow (v[k] / ref, 0.85f) * target * 255.0f);
            };
            if (pts > 0) { pack (rl, t->wLow, 0.95f); pack (rm, t->wMid, 0.68f); pack (rh, t->wHigh, 0.42f); }
        }

        // Grille : en principe déjà analysée dans la collection ; sinon analyse complète (tout le morceau)
        if (knownBpm >= 0.0) t->bpm = knownBpm;
        else
        {
            const auto g = analyseGrid (mono.data(), len, t->sampleRate);
            t->bpm = g.bpm;
            if (g.bpm > 0)
            {
                const double bar = 4.0 * 60.0 / g.bpm;
                t->firstBeat = std::fmod (g.firstBeat, bar);
                if (t->firstBeat < 0) t->firstBeat += bar;
            }
        }
        // Tonalité, loudness, énergie, phrases
        t->key = detectKey (mono.data(), len, t->sampleRate);
        t->lufs = measureLoudness (l, r, len, t->sampleRate);
        t->peak = std::max (t->audio.getMagnitude (0, 0, len), t->audio.getMagnitude (1, 0, len));
        t->energy = measureEnergy (mono.data(), len, t->sampleRate, t->lufs, t->bpm);
        t->computePhrases();
        return t;
    }

    TrackAnalysis analyseTrackRange (const Track& t, int len)
    {
        TrackAnalysis a;
        len = std::min (len, t.audio.getNumSamples());
        if (len <= 0) return a;
        const float* l = t.audio.getReadPointer (0);
        const float* r = t.audio.getReadPointer (1);
        std::vector<float> mono ((size_t) len);
        for (int i = 0; i < len; ++i) mono[(size_t) i] = 0.5f * (l[i] + r[i]);

        // Comme loadTrack : on saute l'intro (au plus 20 s) si on a assez d'audio, fenêtre de 2 min max
        const int start = len > (int) (t.sampleRate * 40) ? std::min (len / 4, (int) (t.sampleRate * 20)) : 0;
        const int count = std::min (len - start, (int) (t.sampleRate * 120));
        const auto bp = detectBpm (mono.data() + start, count, t.sampleRate);
        a.bpm = bp.bpm;
        if (a.bpm > 0) a.firstBeat = std::fmod (start / t.sampleRate + bp.firstBeat, 60.0 / a.bpm);
        a.key = detectKey (mono.data(), len, t.sampleRate);
        a.lufs = measureLoudness (l, r, len, t.sampleRate);
        a.peak = std::max (t.audio.getMagnitude (0, 0, len), t.audio.getMagnitude (1, 0, len));
        a.energy = measureEnergy (mono.data(), len, t.sampleRate, a.lufs, a.bpm);
        return a;
    }

    float Track::autoGainDb() const
    {
        if (lufs <= -70.0f) return 0.0f;
        const float headroom = -juce::Decibels::gainToDecibels (std::max (peak, 0.001f)) + 3.0f;  // on laisse le limiteur gérer +3 dB max
        return juce::jlimit (-12.0f, 12.0f, std::min (autoGainTarget - lufs, headroom));
    }

    void Track::computePhrases()
    {
        phrases.clear();
        if (bpm <= 0 || wLow.empty()) return;
        const double bs = beatSeconds();
        const double hopsPerSec = sampleRate / hop;
        std::vector<float> lowB, totB;
        for (double s = firstBeat; s + bs <= lengthSeconds(); s += bs)
        {
            const size_t a = (size_t) (s * hopsPerSec), b = std::min (wLow.size(), (size_t) ((s + bs) * hopsPerSec));
            double lo = 0, tot = 0; int c = 0;
            for (size_t k = a; k < b; ++k) { lo += wLow[k]; tot += wLow[k] + wMid[k] + wHigh[k]; ++c; }
            lowB.push_back ((float) (lo / std::max (1, c)));
            totB.push_back ((float) (tot / std::max (1, c)));
        }
        phrases = detectPhrases (lowB, totB, firstBeat, bs, lengthSeconds());
    }

    juce::String padModeName (PadMode m)
    {
        static const char* n[] = { "HOT CUE", "KEYBOARD", "BEAT LOOP", "PAD FX1", "BEAT JUMP", "PAD FX2", "SAMPLER", "KEY SHIFT" };
        return n[juce::jlimit (0, 7, (int) m)];
    }

    //==============================================================================
    // DECK
    //==============================================================================
    Deck::Deck (int idx) : index (idx)
    {
        for (auto& h : hotCues) h = -1.0;
        for (auto& o : stemOn) o = true;
        for (auto& l : stemLevel) l = 1.0f;
        for (auto& c : stemCutShown) c = 0.0f;
    }

    Deck::~Deck() = default;

    bool Deck::setStems (const Track::Ptr& forTrack, Stems::Ptr s)
    {
        Stems::Ptr old;
        {
            const juce::SpinLock::ScopedLockType sl (trackLock);
            if (track != forTrack) return false;
            if (stems == s) return true;
            old = stems;
            stems = s;
            retiredStemsOld = retiredStems;   // le thread audio peut encore tenir les avant-derniers
            retiredStems = old;
        }
        return true;
    }

    // Soustrait les stems coupés (stemFrom -> stemTo sur le bloc, k = 0..1 dans le bloc) d'un échantillon du morceau
    void Deck::subStems (double fp, double step, float k, float& a, float& b) const
    {
        const auto& sinc = djdsp::SincReader::get();
        const Stems* st = renderStems.get();
        for (int s = 0; s < Stems::count; ++s)
        {
            const float c = stemFrom[s] + (stemTo[s] - stemFrom[s]) * k;
            if (c <= 1.0e-5f) continue;
            const auto& buf = st->audio[(size_t) s];
            const int sl = buf.getNumSamples();
            if (sl < 8 || fp >= sl - 3 || buf.getNumChannels() == 0) continue;
            const float* cL = buf.getReadPointer (0);
            const float* cR = buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0);
            a -= c * sinc.read (cL, sl, fp, step);
            b -= c * sinc.read (cR, sl, fp, step);
        }
    }

    void Deck::setTrack (Track::Ptr t)
    {
        Track::Ptr old;
        {
            const juce::SpinLock::ScopedLockType sl (trackLock);
            old = track;
            track = t;
            retiredOld = retired;   // le thread audio peut encore tenir l'avant-dernier morceau
            retired = old;          // libéré deux chargements plus tard (jamais dans le thread audio)
            if (stems != nullptr) { retiredStemsOld = retiredStems; retiredStems = stems; stems = nullptr; }
        }
        for (auto& o : stemOn) o = true;
        for (auto& l : stemLevel) l = 1.0f;
        playing = false;
        previewing = false;
        loopActive = false;
        loopStart = -1.0; loopEnd = -1.0;
        for (auto& h : hotCues) h = -1.0;
        memoryCues.clear();
        keyShift = 0;
        padFx = 0;
        reverse = false;
        cuePoint = t != nullptr ? t->firstBeat : 0.0;
        seekTo = cuePoint.load();
    }

    double Deck::positionSeconds() const
    {
        auto t = getTrack();
        return t != nullptr ? pos.load() / t->sampleRate : 0.0;
    }

    double Deck::liveMarginSeconds() const
    {
        auto t = getTrack();
        if (t == nullptr || ! t->isLive()) return -1.0;
        return std::max (0.0, (t->frames() - pos.load()) / t->sampleRate);
    }

    double Deck::tempoFactor (double dawBpm) const
    {
        auto t = getTrack();
        if (syncOn && ! isMaster && t != nullptr && t->bpm > 0) return dawBpm / t->bpm;
        return std::max (0.25, 1.0 + tempoSlider.load() * tempoRange.load());
    }

    double Deck::effectiveBpm (double dawBpm) const
    {
        auto t = getTrack();
        return t != nullptr ? t->bpm * tempoFactor (dawBpm) : 0.0;
    }

    double Deck::beatPosition() const
    {
        auto t = getTrack();
        if (t == nullptr || t->bpm <= 0) return 0.0;
        return (pos.load() / t->sampleRate - t->firstBeat) / t->beatSeconds();
    }

    double Deck::beatPhase() const
    {
        const double b = beatPosition();
        return b - std::floor (b);
    }

    int Deck::effectiveKey (double dawBpm) const
    {
        auto t = getTrack();
        if (t == nullptr || t->key < 0) return -1;
        const int tempoSemis = keyLock ? 0 : (int) std::round (12.0 * std::log2 (std::max (0.1, tempoFactor (dawBpm))));
        return Keys::transpose (t->key, keyShift.load() + tempoSemis);
    }

    void Deck::keySyncTo (int target, double dawBpm)
    {
        auto t = getTrack();
        if (t == nullptr || t->key < 0 || target < 0) return;
        const int tempoSemis = keyLock ? 0 : (int) std::round (12.0 * std::log2 (std::max (0.1, tempoFactor (dawBpm))));
        keyShift = Keys::syncShift (Keys::transpose (t->key, tempoSemis), target);
    }

    void Deck::keyboardPlay (int semis)
    {
        auto t = getTrack();
        if (t == nullptr) return;
        keyShift = semis;
        const double hc = hotCues[(size_t) juce::jlimit (0, 7, keyboardCue.load())].load();
        seekTo = hc >= 0 ? hc : cuePoint.load();
        playing = true;
        if (syncOn) phaseSnap = true;
    }

    void Deck::setReverse (bool on)
    {
        reverse = on;
        if (! on && slip) returnToShadow = true;
    }

    void Deck::padFxDown (PadFxType type, double beats)
    {
        padFxBeats = beats;
        padFx = (int) type;
    }

    void Deck::padFxUp()
    {
        if (padFxIsPositional ((PadFxType) padFx.load())) returnToShadow = true;
        padFx = 0;
    }

    // Backspin : 1) la main attrape le disque (arrêt en ~35 ms), 2) le lance en arrière (~100 ms),
    // 3) le disque tourne seul en arrière et ralentit par frottement (sec + visqueux) jusqu'à l'arrêt.
    double Deck::spinSpeedAt (double t) const
    {
        constexpr double grab = 0.035, kick = 0.10;
        const double v0 = spinV0, vp = backspinPeak * v0;
        if (t < grab) return v0 * 0.5 * (1.0 + std::cos (juce::MathConstants<double>::pi * t / grab));
        if (t < grab + kick) { const double u = (t - grab) / kick; return -vp * u * u * (3.0 - 2.0 * u); }
        // v(t) = (vp + c/k) e^(-k t) - c/k ; arrêt à T : ln(1 + k vp / c) / k = T
        const double T = std::max (0.3, spinLen - grab - kick);
        constexpr double r = 5.0;                        // part visqueuse : décroissance rapide puis longue fin
        const double k = std::log (1.0 + r) / T, c = k * vp / r;
        const double u = t - grab - kick;
        if (u >= T) return 0.0;
        return -std::max (0.0, (vp + c / k) * std::exp (-k * u) - c / k);
    }

    void Deck::gridNudge (double s)
    {
        if (auto t = getTrack()) t->firstBeat += s;
    }

    void Deck::gridSetDownbeatHere()
    {
        if (auto t = getTrack(); t != nullptr && t->bpm > 0)
        {
            t->firstBeat = std::fmod (pos.load() / t->sampleRate, t->beatSeconds() * 4.0);
            t->computePhrases();
        }
    }

    void Deck::gridScaleBpm (double f)
    {
        if (auto t = getTrack(); t != nullptr && t->bpm > 0) { t->bpm = juce::jlimit (40.0, 300.0, t->bpm * f); t->computePhrases(); }
    }

    void Deck::gridSetBpm (double b)
    {
        if (auto t = getTrack(); t != nullptr && b > 20) { t->bpm = b; t->computePhrases(); }
    }

    double Deck::beatLenSamples() const
    {
        auto t = getTrack();
        return t != nullptr ? t->beatSeconds() * t->sampleRate : 22050.0;
    }

    double Deck::snapToBeat (double p) const
    {
        auto t = getTrack();
        if (t == nullptr || t->bpm <= 0 || ! quantize) return p;
        const double bl = beatLenSamples();
        const double fb = t->firstBeat * t->sampleRate;
        return fb + std::round ((p - fb) / bl) * bl;
    }

    void Deck::seekSeconds (double s)
    {
        if (auto t = getTrack())
            seekTo = juce::jlimit (0.0, t->lengthSeconds(), s);
    }

    void Deck::jumpToStart() { seekSeconds (0.0); }

    void Deck::playPause()
    {
        if (! hasTrack()) return;
        if (previewing || hotPreview >= 0) { previewing = false; hotPreview = -1; return; }   // PLAY pendant l'aperçu : on continue
        playing = ! playing;
        if (playing && syncOn) { phaseSnap = true; launchMs = juce::Time::getMillisecondCounterHiRes(); }
    }

    void Deck::cueDown()
    {
        auto t = getTrack();
        if (t == nullptr) return;
        const double cur = pos.load() / t->sampleRate;
        if (playing && ! previewing)
        {
            playing = false;
            seekTo = cuePoint.load();
            return;
        }
        if (std::abs (cur - cuePoint.load()) > 0.01)
        {
            // À l'arrêt hors du point de cue : on pose le cue ici (calé sur le temps)
            cuePoint = snapToBeat (pos.load()) / t->sampleRate;
            seekTo = cuePoint.load();
        }
        previewing = true;
        playing = true;
        if (syncOn) { phaseSnap = true; launchMs = juce::Time::getMillisecondCounterHiRes(); }     // en SYNC, la pré-écoute depuis le cue se cale sur le temps le plus proche (comme PLAY)
    }

    void Deck::cueUp()
    {
        if (previewing)
        {
            previewing = false;
            playing = false;
            seekTo = cuePoint.load();
        }
    }

    void Deck::hotCue (int i, bool shift)
    {
        auto t = getTrack();
        if (t == nullptr || ! juce::isPositiveAndBelow (i, 8)) return;
        if (shift) { hotCues[(size_t) i] = -1.0; return; }
        keyboardCue = i;
        if (hotCues[(size_t) i] < 0)
            hotCues[(size_t) i] = snapToBeat (pos.load()) / t->sampleRate;
        else
        {
            seekTo = hotCues[(size_t) i].load();
            if (! playing) { playing = true; hotPreview = i; }   // à l'arrêt : joue tant que le pad est tenu
            else hotPreview = -1;
            if (syncOn) phaseSnap = true;
        }
    }

    void Deck::hotCueUp (int i)
    {
        if (hotPreview != i) return;
        hotPreview = -1;
        playing = false;
        const double h = hotCues[(size_t) i].load();
        if (h >= 0) seekTo = h;
    }

    void Deck::addMemoryCue()
    {
        auto t = getTrack();
        if (t == nullptr) return;
        const double c = snapToBeat (pos.load()) / t->sampleRate;
        for (auto m : memoryCues) if (std::abs (m - c) < 0.05) return;
        memoryCues.push_back (c);
        std::sort (memoryCues.begin(), memoryCues.end());
    }

    void Deck::deleteMemoryCue()
    {
        if (memoryCues.empty()) return;
        const double p = positionSeconds();
        auto best = std::min_element (memoryCues.begin(), memoryCues.end(),
                                      [p] (double a, double b) { return std::abs (a - p) < std::abs (b - p); });
        memoryCues.erase (best);
    }

    void Deck::callCue (bool fwd)
    {
        if (loopActive) { scaleLoop (fwd ? 2.0 : 0.5); return; }
        const double p = positionSeconds();
        double best = -1;
        auto consider = [&] (double c)
        {
            if (c < 0) return;
            if (fwd && c > p + 0.05 && (best < 0 || c < best)) best = c;
            if (! fwd && c < p - 0.3 && (best < 0 || c > best)) best = c;
        };
        for (auto m : memoryCues) consider (m);
        for (auto& h : hotCues) consider (h.load());
        if (best >= 0)
        {
            seekTo = best;
            if (! playing) cuePoint = best;
        }
    }

    juce::String Deck::cueSignature() const
    {
        juce::String s (cuePoint.load(), 3);
        for (auto& h : hotCues) s << "," << juce::String (h.load(), 3);
        for (auto m : memoryCues) s << ";" << juce::String (m, 3);
        if (auto t = getTrack()) s << "|" << juce::String (t->bpm, 3) << "|" << juce::String (t->firstBeat, 4);
        return s;
    }

    void Deck::beatLoop (double beats)
    {
        auto t = getTrack();
        if (t == nullptr) return;
        const double len = beats * t->beatSeconds();
        if (loopActive && std::abs ((loopEnd - loopStart) - len) < 0.001)
        {
            loopActive = false;
            if (slip) returnToShadow = true;
            return;
        }
        double st = pos.load() / t->sampleRate;
        if (t->bpm > 0)      // boucles toujours sur la grille (même sans QUANTIZE)
        {
            const double bl = t->beatSeconds() * std::min (1.0, beats);
            st = t->firstBeat + std::floor ((st - t->firstBeat) / bl) * bl;
        }
        loopStart = st;
        loopEnd = st + len;
        loopActive = true;
    }

    void Deck::beatJump (double beats)
    {
        auto t = getTrack();
        if (t == nullptr) return;
        seekTo = juce::jlimit (0.0, t->lengthSeconds(), pos.load() / t->sampleRate + beats * t->beatSeconds());
        if (loopActive) { loopStart = loopStart + beats * t->beatSeconds(); loopEnd = loopEnd + beats * t->beatSeconds(); }
    }

    double Deck::gridSnap (double sec, double resBeats) const
    {
        auto t = getTrack();
        if (t == nullptr || t->bpm <= 0 || resBeats <= 0) return sec;
        const double r = resBeats * t->beatSeconds();
        return t->firstBeat + std::round ((sec - t->firstBeat) / r) * r;
    }

    void Deck::loopIn()
    {
        auto t = getTrack();
        if (t == nullptr) return;
        loopStart = std::max (0.0, gridSnap (pos.load() / t->sampleRate, 1.0));   // toujours sur la grille
        if (loopEnd <= loopStart) { loopEnd = loopStart + 4 * t->beatSeconds(); }
    }

    void Deck::loopOut()
    {
        auto t = getTrack();
        if (t == nullptr || loopStart < 0) return;
        double e = gridSnap (pos.load() / t->sampleRate, 1.0);                   // toujours sur la grille
        if (t->bpm > 0 && e <= loopStart + 0.01) e = loopStart + t->beatSeconds(); // OUT trop près du IN : 1 temps
        if (e > loopStart + 0.01) { loopEnd = e; loopActive = true; }
    }

    void Deck::reloopExit()
    {
        if (loopStart < 0 || loopEnd <= loopStart) return;
        if (loopActive) { loopActive = false; if (slip) returnToShadow = true; }
        else { loopActive = true; seekTo = loopStart.load(); }
    }

    void Deck::scaleLoop (double factor)
    {
        if (! loopActive || loopEnd <= loopStart) return;
        const double len = (loopEnd - loopStart) * factor;
        if (len > 0.005) loopEnd = loopStart + len;
    }

    double Deck::loopBeats() const
    {
        auto t = getTrack();
        if (t == nullptr || t->bpm <= 0 || loopStart.load() < 0 || loopEnd.load() <= loopStart.load()) return 0.0;
        return (loopEnd.load() - loopStart.load()) / t->beatSeconds();
    }

    void Deck::moveLoopIn (double beats)
    {
        auto t = getTrack();
        if (t == nullptr || loopStart.load() < 0 || loopEnd.load() <= loopStart.load()) return;
        // toujours sur la grille : pas = |beats| (1 temps, 1/4 de temps...)
        const double res = std::min (1.0, std::abs (beats)), minLen = res * t->beatSeconds();
        double v = gridSnap (loopStart.load() + beats * t->beatSeconds(), res);
        if (v < 0) v += minLen;
        if (v > loopEnd.load() - minLen + 1.0e-6) return;
        loopStart = v;
    }

    void Deck::moveLoopOut (double beats)
    {
        auto t = getTrack();
        if (t == nullptr || loopStart.load() < 0 || loopEnd.load() <= loopStart.load()) return;
        const double res = std::min (1.0, std::abs (beats)), minLen = res * t->beatSeconds();
        const double v = gridSnap (loopEnd.load() + beats * t->beatSeconds(), res);
        if (v < loopStart.load() + minLen - 1.0e-6 || v > t->lengthSeconds()) return;
        loopEnd = v;
    }

    void Deck::moveLoop (double beats)
    {
        auto t = getTrack();
        if (t == nullptr || loopStart.load() < 0 || loopEnd.load() <= loopStart.load()) return;
        // le bloc se déplace sur la grille (début recalé au pas, longueur conservée)
        const double res = std::min (1.0, std::abs (beats)), r = res * t->beatSeconds();
        const double len = std::max (r, std::round ((loopEnd.load() - loopStart.load()) / r) * r);
        const double d = gridSnap (loopStart.load() + beats * t->beatSeconds(), res) - loopStart.load();
        if (std::abs (d) < 1.0e-6 || loopStart.load() + d < 0 || loopStart.load() + d + len > t->lengthSeconds()) return;
        if (loopActive) beatJump (d / t->beatSeconds());     // la lecture suit : on reste au même endroit dans la boucle
        else loopStart = loopStart.load() + d;
        loopEnd = loopStart.load() + len;                     // fin aussi sur la grille
    }

    void Deck::setLoopBeats (double beats)
    {
        auto t = getTrack();
        if (t == nullptr || t->bpm <= 0) return;
        beats = juce::jlimit (1.0 / 32.0, 512.0, beats);
        if (! loopActive || loopStart.load() < 0)
        {
            // pas de boucle : on en crée une sur le temps en cours (calée sur la grille)
            double st = pos.load() / t->sampleRate;
            const double bl = t->beatSeconds() * std::min (1.0, beats);
            st = t->firstBeat + std::floor ((st - t->firstBeat) / bl) * bl;
            loopStart = std::max (0.0, st);
            loopEnd = loopStart.load() + beats * t->beatSeconds();
            loopActive = true;
            return;
        }
        loopEnd = std::min (t->lengthSeconds(), loopStart.load() + beats * t->beatSeconds());
    }

    void Deck::loopSyncTo (const Deck& other)
    {
        auto t = getTrack();
        if (t == nullptr || t->bpm <= 0) return;
        double L = other.loopActive.load() ? other.loopBeats() : 0.0;
        if (L <= 0.0) L = 4.0;                                        // l'autre ne boucle pas : une mesure
        // phase de l'autre deck dans sa boucle (ou dans sa mesure)
        double otherPhase = 0.0;
        if (auto ot = other.getTrack(); ot != nullptr && ot->bpm > 0)
        {
            const double ob = other.beatPosition();
            const double base = other.loopActive.load() && other.loopBeats() > 0
                                  ? (other.loopStart.load() - ot->firstBeat) / ot->beatSeconds() : 0.0;
            otherPhase = std::fmod (ob - base, L);
            if (otherPhase < 0) otherPhase += L;
        }
        // ce deck : même place dans la boucle ; début arrondi au temps (les deux decks sont calés en SYNC)
        const double myBeat = beatPosition();
        const double startBeat = std::round (myBeat - otherPhase);
        const double st = t->firstBeat + startBeat * t->beatSeconds();
        if (st < 0) return;
        loopStart = st;
        loopEnd = std::min (t->lengthSeconds(), st + L * t->beatSeconds());
        loopActive = true;
        if (! syncOn.load() && ! isMaster.load()) { syncOn = true; phaseSnap = true; }   // sans SYNC, la boucle dériverait
    }

    void Deck::holdSyncedTempo()
    {
        // Un deck en SYNC (non master) joue au BPM du DAW, pas à la position de son fader de tempo.
        // Avant qu'il ne suive plus le DAW (SYNC coupé, ou deck devenu MASTER), on recale le fader
        // sur le BPM entendu : sinon il sauterait au BPM de son fader (souvent le BPM d'origine du morceau).
        if (! syncOn.load() || isMaster.load()) return;
        auto t = getTrack();
        const double daw = lastDawBpm.load();
        if (t == nullptr || t->bpm <= 0 || daw <= 0) return;
        const double f = daw / t->bpm;
        static const float ranges[] = { 0.06f, 0.08f, 0.10f, 0.16f, 0.25f, 0.5f, 1.0f };
        const double need = std::abs (f - 1.0);
        if (need > tempoRange.load() + 1e-6)
            for (float r : ranges) if (r + 1e-6 >= need) { tempoRange = r; break; }
        tempoSlider = juce::jlimit (-1.0f, 1.0f, (float) ((f - 1.0) / tempoRange.load()));
    }

    bool Deck::syncSnapPending() const { return syncOn.load() && phaseSnap.load() && ! jogTouched.load(); }

    void Deck::setSync (bool on, double)
    {
        // comme sur une platine Pioneer : couper SYNC garde le BPM entendu (pas de saut vers la position du fader de tempo)
        if (! on) holdSyncedTempo();
        syncOn = on;
        if (on) phaseSnap = true;
    }

    void Deck::jogTurn (int ticks, bool touchedPlatter)
    {
        if (touchedPlatter && jogTouched && vinylMode) scratchTicks += ticks;
        else bendTicks += ticks;
    }

    void Deck::prepare (double sampleRate, int block)
    {
        outRate = sampleRate;
        maxBlock = std::max (64, block);
        eq3.prepare (sampleRate);
        sweep.prepare (sampleRate);
        mixSweep.prepare (sampleRate);
        trimRamp = {};
        fx.prepare (sampleRate);
        stretch = std::make_unique<Stretch>();
        stretch->presetDefault (2, (float) sampleRate);
        inBuf.setSize (2, maxBlock * 4 + stretch->outputSeekLength (4.0f) + 64);
        tailBuf.setSize (2, maxBlock);
        stretching = false;
        lastTranspose = 0.0f;
        xfLen = std::max (32, (int) std::round (0.0045 * sampleRate));     // fondus de ~4,5 ms
        env = 0.0f; xfLeft = wrapLeft = feedWrapLeft = 0;
    }

    void Deck::readSource (const Track& t, double& fp, float* l, float* r, int m, double step, bool loopOn, double ls, double le)
    {
        const auto& sinc = djdsp::SincReader::get();
        const float* sL = t.audio.getReadPointer (0);
        const float* sR = t.audio.getReadPointer (1);
        const int len = t.frames();
        for (int i = 0; i < m; ++i)
        {
            if (fp >= len - 3) { l[i] = r[i] = 0; continue; }   // (deck LIVE : on attend que l'audio arrive)
            float a = sinc.read (sL, len, fp, step), b = sinc.read (sR, len, fp, step);
            const float k = stemsMix ? (float) (i + 1) / (float) m : 0.0f;
            if (stemsMix) subStems (fp, step, k, a, b);
            if (feedWrapLeft > 0)
            {
                // retour de boucle : la fin de la boucle s'efface sous son début
                const float w = (float) feedWrapLeft / (float) xfLen;
                float wa = sinc.read (sL, len, feedWrapPos, step), wb = sinc.read (sR, len, feedWrapPos, step);
                if (stemsMix) subStems (feedWrapPos, step, k, wa, wb);
                a += w * (wa - a);
                b += w * (wb - b);
                feedWrapPos += step; --feedWrapLeft;
            }
            l[i] = a; r[i] = b;
            fp += step;
            if (loopOn && fp >= le) { feedWrapPos = fp; feedWrapLeft = xfLen; fp -= (le - ls); }
        }
    }

    void Deck::render (float* L, float* R, int n, double dawBpm, double masterPhase, ColorFxType cfx, double snapBar)
    {
        lastDawBpm.store (dawBpm, std::memory_order_relaxed);
        // Le morceau : jamais de blocage ni de silence si l'interface lit le morceau au même moment
        {
            const juce::SpinLock::ScopedTryLockType sl (trackLock);
            if (sl.isLocked() && renderTrack != track)
            {
                renderTrack = track;
                env = 0.0f; xfLeft = wrapLeft = feedWrapLeft = 0; stretching = false;
                eq3.reset(); sweep.reset(); mixSweep.reset();
                for (int s = 0; s < Stems::count; ++s) stemCut[s] = 0.0f;
            }
            if (sl.isLocked() && renderStems != stems) renderStems = stems;
        }
        Track* t = renderTrack.get();
        if (t == nullptr) { juce::FloatVectorOperations::clear (L, n); juce::FloatVectorOperations::clear (R, n); meter = 0; stretching = false; starved = false; return; }

        // ---- stems coupés : rampe de ~12 ms vers la consigne (0 = entendu, 1 = retiré) ----
        stemsMix = false;
        {
            const float maxStep = (float) n / (float) std::max (1.0, 0.012 * outRate);
            for (int s = 0; s < Stems::count; ++s)
            {
                const float target = renderStems == nullptr ? 0.0f
                                   : 1.0f - (stemOn[(size_t) s].load() ? juce::jlimit (0.0f, 1.0f, stemLevel[(size_t) s].load()) : 0.0f);
                stemFrom[s] = stemCut[s];
                stemTo[s] = target > stemCut[s] ? std::min (target, stemCut[s] + maxStep) : std::max (target, stemCut[s] - maxStep);
                stemCut[s] = stemTo[s];
                stemCutShown[(size_t) s].store (stemTo[s], std::memory_order_relaxed);
                if (renderStems != nullptr && (stemFrom[s] > 1.0e-5f || stemTo[s] > 1.0e-5f)) stemsMix = true;
            }
        }

        const auto& sinc = djdsp::SincReader::get();
        const double sr = t->sampleRate;
        const int len = t->frames();
        // Deck LIVE en cours de capture : arrivé au bout de ce qui est enregistré, on attend (silence)
        // au lieu de s'arrêter ; la lecture reprend dès que l'audio arrive.
        const bool waitForLive = t->liveRecording.load();
        bool starvedNow = false;
        const double ratio = sr / outRate;
        double p = pos.load();
        const double pBefore = p, speedBefore = speed;
        bool jumped = false;

        if (const double sk = seekTo.exchange (-1.0); sk >= 0) { p = sk * sr; jumped = true; }
        if (const int st = searchTicks.exchange (0)) { p += st * 0.06 * sr; jumped = true; }
        p = juce::jlimit (0.0, std::max (0.0, len - 3.0), p);          // jog / recherche / saut : bloqué au début et à la fin du morceau
        if (returnToShadow.exchange (false) && shadowPos.load() >= 0) { p = shadowPos.load(); jumped = true; }
        const bool touched = jogTouched.load();
        if (wasTouched && ! touched && slip && shadowPos.load() >= 0) { p = shadowPos.load(); jumped = true; }
        wasTouched = touched;

        double tempo = tempoFactor (dawBpm);
        if (syncOn && t->bpm > 0 && playing && ! touched)
        {
            const double bl = t->beatSeconds() * sr;
            const double beats = (p / sr - t->firstBeat) / t->beatSeconds();
            auto wrapped = [] (double d, double period)
            {
                d = std::fmod (d, period);
                if (d >= period * 0.5) d -= period;
                if (d < -period * 0.5) d += period;
                return d;
            };
            if (phaseSnap.exchange (false))
            {
                // Calage au lancement (PLAY, hot cue, SYNC activé) sur la référence (le deck qui joue, sinon
                // l'horloge), que ce deck soit master ou non : au TEMPS ; en boucle, à la MESURE (ou à la
                // longueur de la boucle si elle ne fait pas un nombre entier de mesures).
                const bool legacy = snapBar < -1.5;
                const double ref = legacy ? (isMaster ? -1.0 : masterPhase) : snapBar;
                double period = 1.0;
                const double lb = loopActive ? (loopEnd.load() - loopStart.load()) / t->beatSeconds() : 0.0;
                if (! legacy && lb > 0.01)
                {
                    const double bars = lb / 4.0;
                    period = std::abs (bars - std::round (bars)) < 1e-3 && bars >= 0.999 ? 4.0 : lb;
                }
                if (ref >= 0)
                {
                    const double ls = loopStart.load() * sr, le = loopEnd.load() * sr;
                    const bool inLoop = lb > 0.01 && p >= ls - 1.0 && p < le;
                    double d = wrapped (ref - beats, period);
                    // LANCEMENT (deck à l'arrêt : PLAY, CUE tenu, hot cue) : on ne joue jamais ce qui précède le cue.
                    //  - appui un peu APRÈS un temps (jusqu'à 1/4 de temps) : le deck entre dans ce temps ;
                    //  - sinon (appui AVANT le temps, même de loin) : il attend en silence et part pile du cue
                    //    sur le temps SUIVANT (en boucle : la mesure / la boucle suivante).
                    // Pendant la lecture (hot cue, SYNC activé) : saut calé au plus proche, sans trou.
                    const bool launch = env <= 0.0f;
                    launchHold = 0; launchMuteLeft = 0; launchFadeLeft = 0;
                    if (launch && d > launchLateBeats) d -= period;
                    snapWaitMs = 0.0;
                    if (launch && d < 0)
                    {
                        launchHold = (int) std::round (-d * bl / std::max (1.0e-6, tempo * ratio));   // échantillons de sortie
                        snapWaitMs = launchHold * 1000.0 / outRate;
                        holdFresh = true;
                    }
                    snapRef = ref; snapBefore = beats; snapShift = d; snapPeriod = period;
                    snapMs = juce::Time::getMillisecondCounterHiRes(); ++snapSeq;
                    if (launchHold == 0)
                    {
                        if (p + d * bl < 0) d += period;              // avant le début : temps / mesure suivante
                        p += d * bl;
                        if (inLoop)                                   // reste dans la boucle (décalage d'une boucle entière)
                        {
                            while (p >= le) p -= le - ls;
                            while (p < ls) p += le - ls;
                        }
                        jumped = true;
                    }
                }
            }
            else if (! isMaster && masterPhase >= 0)
                tempo *= 1.0 + juce::jlimit (-0.03, 0.03, wrapped (masterPhase - beats, 1.0) * 0.15);   // boucle à verrouillage de phase
        }
        if (jumped && std::abs (p - pBefore) < 0.5) jumped = false;      // même position : rien à fondre

        // ---- Lancement en SYNC en attente du temps : silence, position figée sur le cue ----
        if (launchHold > 0)
        {
            const bool fresh = std::exchange (holdFresh, false);
            if (! playing || (jumped && ! fresh)) launchHold = 0;           // pause / saut pendant l'attente : annulé
            else if (launchHold >= n)
            {
                launchHold -= n;
                juce::FloatVectorOperations::clear (L, n); juce::FloatVectorOperations::clear (R, n);
                pos = p; starved = false; meter = meter.load() * 0.85f;
                return;
            }
            else
            {
                // le temps tombe dans ce bloc : on part un peu avant le cue, en silence jusqu'au temps exact
                const double sp = std::max (1.0e-6, tempo * ratio);
                const double back = std::min (p, launchHold * sp);
                p -= back;
                launchMuteLeft = (int) std::round (back / sp);
                launchFadeLeft = 24;
                env = 1.0f; speed = sp;                       // départ franc, à la bonne vitesse (pas de mise en route)
                launchHold = 0;
            }
        }

        // ---- Pad FX positionnels (roll, brake, backspin) ----
        const auto pfx = (PadFxType) padFx.load();
        const double pbeats = padFxBeats.load();
        const bool positional = padFxIsPositional (pfx) && playing;
        if ((int) pfx != lastPfx)
        {
            lastPfx = (int) pfx;
            rollStart = -1;
            if (positional)
            {
                shadowPos = p;
                if (pfx == PadFxType::Roll && t->bpm > 0)
                {
                    const double bl = t->beatSeconds() * sr * pbeats;
                    const double fb = t->firstBeat * sr;
                    rollStart = fb + std::floor ((p - fb) / bl) * bl;
                    rollLen = bl;
                }
                if (pfx == PadFxType::Brake) brakeSpeed = tempo * ratio;
                if (pfx == PadFxType::Backspin)
                {
                    spinT = 0; spinV0 = std::max (1.0e-3, tempo * ratio);
                    spinLen = std::max (0.5, pbeats * t->beatSeconds() / std::max (0.1, tempo));
                }
            }
        }
        const bool braking = positional && (pfx == PadFxType::Brake || pfx == PadFxType::Backspin);
        const bool spinning = positional && pfx == PadFxType::Backspin;
        double speedRamp = 0.0;                           // variation de vitesse par échantillon (backspin)
        const bool rolling = positional && pfx == PadFxType::Roll && rollStart >= 0;

        const bool scratching = touched && vinylMode;
        const bool special = loopActive || scratching || reverse || positional;
        if (slip && playing && (! special || shadowPos.load() < 0)) shadowPos = p;   // le fantôme part d'ici
        else if (! slip && ! positional) shadowPos = -1.0;

        // ---- vitesse ----
        const bool active = playing || scratching || positional;
        if (scratching)
        {
            const int ticks = scratchTicks.exchange (0);
            const double deltaSrc = ticks * (1.8 / 720.0) * sr;      // 720 pas/tour, 33 1/3 tours/min
            speed += (deltaSrc / n - speed) * 0.45;
        }
        else if (spinning)
        {
            // vitesse suivie échantillon par échantillon : glissement continu, pas d'escalier
            speed = spinSpeedAt (spinT);
            spinT += n / outRate;
            speedRamp = (spinSpeedAt (spinT) - speed) / n;
        }
        else if (braking)
        {
            const double beatOut = t->beatSeconds() / std::max (0.1, tempo) * outRate;
            const double step = (pfx == PadFxType::Brake ? tempo * ratio : 3.0 * tempo * ratio) * n / std::max (1.0, pbeats * beatOut * (pfx == PadFxType::Brake ? 1.0 : 2.0));
            brakeSpeed = brakeSpeed > 0 ? std::max (0.0, brakeSpeed - step) : std::min (0.0, brakeSpeed + step);
            speed = brakeSpeed;
        }
        else
        {
            scratchTicks = 0;
            bend = bend * 0.85 + bendTicks.exchange (0) * 0.012;
            double target = playing ? tempo * ratio * (1.0 + bend) : 0.0;
            if (reverse) target = -target;
            if (playing && env == 0.0f) speed = target;              // départ franc (le fondu évite le clic)
            else speed += (target - speed) * (playing ? 0.7 : 0.9);
            if (std::abs (speed) < 1e-4 && ! playing) speed = 0;
        }

        const bool loopOn = rolling || (loopActive && loopEnd > loopStart);
        const double ls = rolling ? rollStart : loopStart * sr;
        const double le = rolling ? rollStart + rollLen : loopEnd * sr;

        // ---- Master Tempo / Key Shift : time-stretch ----
        const double rateNow = tempo * (1.0 + bend);
        const int ks = keyShift.load();
        const double dev = std::abs (rateNow - 1.0);
        const bool canStretch = stretch != nullptr && playing && ! scratching && ! reverse && ! braking && rateNow > 0.2 && rateNow < 4.0;
        const bool wantStretch = canStretch && (ks != 0 || (keyLock && (stretching ? dev > 0.0003 : dev > 0.001)));

        float* inL = inBuf.getWritePointer (0); float* inR = inBuf.getWritePointer (1);
        float* ins[2] = { inL, inR };
        // fait avancer le time-stretch d'un bloc (rate = vitesse de lecture du morceau)
        auto runStretch = [&] (float* oL, float* oR, double rate)
        {
            const double want = n * rate + feedFrac;
            const int m = juce::jlimit (0, inBuf.getNumSamples(), (int) want);
            feedFrac = want - m;
            readSource (*t, feedPos, inL, inR, m, ratio, loopOn, ls, le);
            float* outs[2] = { oL, oR };
            stretch->process (ins, m, outs, n);
        };

        // Fin du son time-stretché (saut, ou passage en lecture directe) : un bloc de plus du time-stretch,
        // fondu sous le nouveau son
        int tailLeft = 0;
        if (stretching && (jumped || ! wantStretch) && env > 0.0f && n <= tailBuf.getNumSamples())
        {
            runStretch (tailBuf.getWritePointer (0), tailBuf.getWritePointer (1), lastStretchRate);
            tailLeft = std::min (n, xfLen);
            xfLeft = 0;
        }
        else if (jumped && env > 0.0f)
        {
            // saut en lecture directe : l'ancienne position continue quelques ms en s'effaçant
            xfPos = pBefore; xfStep = speedBefore != 0.0 ? speedBefore : tempo * ratio; xfLeft = xfLen;
        }

        if (wantStretch)
        {
            if (! stretching || jumped)
            {
                const int seekLen = std::min (inBuf.getNumSamples(), stretch->outputSeekLength ((float) rateNow));
                feedPos = p;
                feedWrapLeft = 0;
                readSource (*t, feedPos, inL, inR, seekLen, ratio, loopOn, ls, le);
                stretch->outputSeek (ins, seekLen);
                if (! stretching && env > 0.0f && xfLeft == 0) { xfPos = p; xfStep = speed != 0.0 ? speed : rateNow * ratio; xfLeft = xfLen; }
                stretching = true;
                feedFrac = 0;
            }
            const float transpose = (float) ks + (keyLock ? 0.0f : (float) (12.0 * std::log2 (rateNow)));
            if (std::abs (transpose - lastTranspose) > 0.001f) { stretch->setTransposeSemitones (transpose); lastTranspose = transpose; }
            runStretch (L, R, rateNow);
            lastStretchRate = rateNow;
            p += n * rateNow * ratio;
            if (loopOn && p >= le) p -= (le - ls);
            if (p >= len - 3)
            {
                p = std::max (0.0, len - 3.0);
                if (waitForLive) { starvedNow = true; feedPos = std::min (feedPos, p); }
                else playing = false;
            }
            speed = rateNow * ratio;
            // ancienne position (saut / sortie de lecture directe) qui s'efface
            if (xfLeft > 0)
            {
                const float* sL = t->audio.getReadPointer (0);
                const float* sR = t->audio.getReadPointer (1);
                for (int i = 0; i < n && xfLeft > 0; ++i, --xfLeft)
                {
                    const float w = (float) xfLeft / (float) xfLen;
                    float xa = sinc.read (sL, len, xfPos, xfStep), xb = sinc.read (sR, len, xfPos, xfStep);
                    if (stemsMix) subStems (xfPos, xfStep, (float) (i + 1) / (float) n, xa, xb);
                    L[i] += w * (xa - L[i]);
                    R[i] += w * (xb - R[i]);
                    xfPos += xfStep;
                }
            }
        }
        else
        {
            stretching = false;
            if (std::abs (lastTranspose) > 0.001f && stretch != nullptr) { stretch->setTransposeSemitones (0); lastTranspose = 0; }
            const float* sL = t->audio.getReadPointer (0);
            const float* sR = t->audio.getReadPointer (1);
            for (int i = 0; i < n; ++i)
            {
                if (speed == 0.0 && xfLeft == 0) { L[i] = R[i] = 0; speed += speedRamp; continue; }
                if (waitForLive && p >= len - 3) { L[i] = R[i] = 0; starvedNow = true; p = std::max (0.0, len - 3.0); continue; }
                float l = sinc.read (sL, len, p, speed), r = sinc.read (sR, len, p, speed);
                const float k = stemsMix ? (float) (i + 1) / (float) n : 0.0f;
                if (stemsMix) subStems (p, speed, k, l, r);
                if (wrapLeft > 0)
                {
                    const float w = (float) wrapLeft / (float) xfLen;
                    float wl = sinc.read (sL, len, wrapPos, speed), wr = sinc.read (sR, len, wrapPos, speed);
                    if (stemsMix) subStems (wrapPos, speed, k, wl, wr);
                    l += w * (wl - l);
                    r += w * (wr - r);
                    wrapPos += speed; --wrapLeft;
                }
                if (xfLeft > 0)
                {
                    const float w = (float) xfLeft / (float) xfLen;
                    float xl = sinc.read (sL, len, xfPos, xfStep), xr = sinc.read (sR, len, xfPos, xfStep);
                    if (stemsMix) subStems (xfPos, xfStep, k, xl, xr);
                    l += w * (xl - l);
                    r += w * (xr - r);
                    xfPos += xfStep; --xfLeft;
                }
                if (spinning)
                {
                    // vinyle au ralenti : le son s'éteint en douceur quand le disque s'arrête
                    const double a = std::min (1.0, std::abs (speed) / (0.3 * spinV0));
                    const float g = (float) (a * a * (3.0 - 2.0 * a));
                    l *= g; r *= g;
                    if (p <= 0.0 && speed < 0) { l = r = 0.0f; }   // début du morceau atteint : plus rien à lire
                }
                L[i] = l; R[i] = r;
                p += speed;
                speed += speedRamp;
                if (loopOn && speed > 0 && p >= le)
                {
                    if (wrapLeft == 0) { wrapPos = p; wrapLeft = xfLen; }
                    p -= (le - ls);
                }
                if (p >= len - 3) { p = std::max (0.0, len - 3.0); if (! waitForLive) playing = false; }
                if (p < 0) p = 0;
            }
        }
        // fin du time-stretch qui s'efface
        if (tailLeft > 0)
        {
            const float* tl = tailBuf.getReadPointer (0);
            const float* tr = tailBuf.getReadPointer (1);
            for (int i = 0; i < tailLeft; ++i)
            {
                const float w = (float) (tailLeft - i) / (float) (tailLeft + 1);
                L[i] += w * (tl[i] - L[i]);
                R[i] += w * (tr[i] - R[i]);
            }
        }
        // enveloppe de lecture : fondu au départ et à l'arrêt (plus de clic sur PLAY / PAUSE / fin de CUE)
        {
            const float envTarget = active ? 1.0f : 0.0f;
            if (env != envTarget || envTarget < 1.0f)
            {
                const float step = 1.0f / (float) xfLen;
                for (int i = 0; i < n; ++i)
                {
                    env = envTarget > env ? std::min (envTarget, env + step) : std::max (envTarget, env - step);
                    L[i] *= env; R[i] *= env;
                }
            }
        }
        // lancement en attente du temps : silence, puis fondu très court (~0,5 ms) au départ du cue
        if (! playing) launchMuteLeft = launchFadeLeft = 0;
        if (launchMuteLeft > 0 || launchFadeLeft > 0)
        {
            int i = 0;
            for (; i < n && launchMuteLeft > 0; ++i, --launchMuteLeft) { L[i] = 0.0f; R[i] = 0.0f; }
            for (; i < n && launchFadeLeft > 0; ++i, --launchFadeLeft) { const float w = 1.0f - launchFadeLeft / 25.0f; L[i] *= w; R[i] *= w; }
        }
        starved = starvedNow;
        pos = p;
        if (shadowPos.load() >= 0 && (playing || positional) && (special || ! slip))
            shadowPos = std::min ((double) len - 3, shadowPos.load() + tempo * ratio * n);

        // ---- Gain / EQ / CFX (réglages lissés : aucun escalier quand on tourne un bouton) ----
        {
            float gStep = 0.0f;
            float gg = trimRamp.begin (juce::Decibels::decibelsToGain (trim.load() + autoGain.load()), n, gStep);
            for (int i = 0; i < n; ++i) { gg += gStep; L[i] *= gg; R[i] *= gg; }
        }
        // bande OFF = coupée (-70 dB), sinon le gain du bouton (butée basse = -50 dB)
        auto eqDb = [] (bool kill, float v) { return kill ? djdsp::Eq3::killDb : v <= DJEngine::eqMinDb + 0.05f ? -50.0f : v; };
        const float eqv[3] = { eqDb (killLow.load(), eqLow.load()), eqDb (killMid.load(), eqMid.load()), eqDb (killHi.load(), eqHi.load()) };
        eq3.process (L, R, n, eqv);

        const float fv = filterOn.load() ? filter.load() : 0.0f;
        sweep.process (L, R, n, cfx == ColorFxType::Filter && std::abs (fv) > 0.03f ? fv : 0.0f);
        mixSweep.process (L, R, n, juce::jlimit (-1.0f, 1.0f, mixFilter.load()));   // FILTRE de la page PILOTAGE (gauche LPF, droite HPF)

        const double beatSecHeard = t->beatSeconds() / std::max (0.1, tempo);
        if (cfx != ColorFxType::Filter) fx.processColorFx (L, R, n, cfx, fv, beatSecHeard);
        fx.processPadFx (L, R, n, positional ? PadFxType::None : pfx, pbeats, pfx != PadFxType::None && ! padFxIsPositional (pfx),
                         beatSecHeard, (p / sr - t->firstBeat) / t->beatSeconds());

        float pk = 0;
        for (int i = 0; i < n; ++i) pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i])));
        meter = std::max (pk, meter.load() * 0.85f);
    }

    //==============================================================================
    juce::String beatFxName (BeatFxType t)
    {
        static const char* n[] = { "DELAY", "ECHO", "PING PONG", "SPIRAL", "REVERB", "TRANS", "FILTER", "FLANGER", "PHASER", "ROLL", "CRUSH" };
        const int i = (int) t;
        return juce::isPositiveAndBelow (i, (int) BeatFxType::NumTypes) ? juce::String (n[i]) : juce::String();
    }

    DJEngine::DJEngine() : live (std::make_unique<LiveEngine>()) {}
    DJEngine::~DJEngine() = default;

    void DJEngine::setMaster (int d)
    {
        // le nouveau master garde le BPM qu'il jouait en SYNC (sinon saut vers la position de son fader)
        if (d == 0 && ! deckA.isMaster.load()) deckA.holdSyncedTempo();
        if (d == 1 && ! deckB.isMaster.load()) deckB.holdSyncedTempo();
        masterDeck = d;
        deckA.isMaster = d == 0;
        deckB.isMaster = d == 1;
    }

    void DJEngine::prepare (double sampleRate, int maxBlock)
    {
        rate = sampleRate;
        bufA.setSize (2, maxBlock); bufB.setSize (2, maxBlock); bufP.setSize (2, maxBlock); bufAux.setSize (2, maxBlock); fxTmp.setSize (2, maxBlock);
        fxBuf.setSize (2, (int) (sampleRate * 10)); fxBuf.clear();
        fxWrite = 0;
        reverb.setSampleRate (sampleRate);
        deckA.prepare (sampleRate, maxBlock); deckB.prepare (sampleRate, maxBlock); deckP.prepare (sampleRate, maxBlock);
        live->prepare (sampleRate, maxBlock);
        rampLive = {}; cueLive = {};
        mEq3.prepare (sampleRate);
        mSweep.prepare (sampleRate);
        auxSweep.prepare (sampleRate);
        for (auto* r : { &rampA, &rampB, &rampD, &rampX, &rampAux, &cueA, &cueB, &cueX, &cueD, &rampHl, &rampHm }) *r = {};
    }

    void DJEngine::processMasterEq (float* L, float* R, int n)
    {
        auto eqDb = [] (bool kill, float v) { return kill ? djdsp::Eq3::killDb : v <= eqMinDb + 0.05f ? -50.0f : v; };
        const float eqv[3] = { eqDb (mKillLow.load(), mEqLow.load()), eqDb (mKillMid.load(), mEqMid.load()), eqDb (mKillHi.load(), mEqHi.load()) };
        mEq3.process (L, R, n, eqv);
        // un seul bouton : gauche = passe-bas, droite = passe-haut (comme le FILTER d'un DJM)
        const float fv = mFilterOn.load() ? mFilter.load() : 0.0f;
        mSweep.process (L, R, n, std::abs (fv) > 0.03f ? fv : 0.0f);
    }

    void DJEngine::applyBeatFx (float* L, float* R, int n, double bpm, double clockBeats)
    {
        const bool on = fxOn.load();
        const auto type = (BeatFxType) fxType.load();
        const float lvl = fxLevel.load();
        const double beats = fxBeats[juce::jlimit (0, numFxBeats - 1, fxBeatIndex.load())];
        const double beatSamples = 60.0 / bpm * rate;
        const int blen = fxBuf.getNumSamples();
        float* bl = fxBuf.getWritePointer (0);
        float* br = fxBuf.getWritePointer (1);
        if (! on) rollCaptured = false;
        const int d = juce::jlimit (1, blen - 1, (int) (beats * beatSamples));

        auto lfoAt = [&] (int i, double cycleBeats)
        {
            const double b = clockBeats + i / beatSamples;
            return 0.5 + 0.5 * std::sin (b / cycleBeats * juce::MathConstants<double>::twoPi);
        };
        auto svfLP = [this] (float& x, int ch, float fc, float k, int mode)
        {
            const float gg = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, (float) rate * 0.45f, fc) / (float) rate);
            const float a1 = 1 / (1 + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
            float& ic1 = fxSvf[ch][0]; float& ic2 = fxSvf[ch][1];
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
            x = mode == 0 ? v2 : x - k * v1 - v2;
        };

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            float outL = inL, outR = inR;
            const int rp = (fxWrite - d + blen) % blen;
            switch (type)
            {
                case BeatFxType::Delay:
                case BeatFxType::Echo:
                case BeatFxType::Spiral:
                {
                    const float fb = type == BeatFxType::Delay ? 0.25f : type == BeatFxType::Echo ? 0.55f : 0.72f;
                    float yl = bl[rp], yr = br[rp];
                    if (type == BeatFxType::Spiral) { svfLP (yl, 0, 500.0f, 0.9f, 1); svfLP (yr, 1, 500.0f, 0.9f, 1); }
                    bl[fxWrite] = (on ? inL : 0.0f) + yl * fb;
                    br[fxWrite] = (on ? inR : 0.0f) + yr * fb;
                    outL = inL + yl * lvl; outR = inR + yr * lvl;
                    break;
                }
                case BeatFxType::PingPong:
                {
                    const float yl = bl[rp], yr = br[rp];
                    bl[fxWrite] = (on ? (inL + inR) * 0.5f : 0.0f) + yr * 0.6f;
                    br[fxWrite] = yl * 0.6f;
                    outL = inL + yl * lvl; outR = inR + yr * lvl;
                    break;
                }
                case BeatFxType::Roll:
                {
                    bl[fxWrite] = inL; br[fxWrite] = inR;
                    if (on)
                    {
                        if (! rollCaptured) { rollCaptured = true; rollPos = fxWrite; rollLen = std::max (64, (int) (beats * beatSamples)); }
                        const int idx = (rollPos + ((fxWrite - rollPos + blen) % blen) % rollLen) % blen;
                        outL = inL * (1 - lvl) + bl[idx] * lvl;
                        outR = inR * (1 - lvl) + br[idx] * lvl;
                    }
                    break;
                }
                case BeatFxType::Trans:
                    if (on)
                    {
                        const double ph = std::fmod ((clockBeats + i / beatSamples) / beats, 1.0);
                        const float gate = ph < 0.5 ? 1.0f : 1.0f - lvl;
                        outL = inL * gate; outR = inR * gate;
                    }
                    break;
                case BeatFxType::Flanger:
                {
                    bl[fxWrite] = inL; br[fxWrite] = inR;
                    if (on)
                    {
                        const double dd = (0.0008 + lfoAt (i, beats * 4.0) * 0.005) * rate;
                        const double rr = fxWrite - dd + blen;
                        const int r0 = (int) rr % blen, r1 = (r0 + 1) % blen;
                        const float fr = (float) (rr - std::floor (rr));
                        const float yl = bl[r0] * (1 - fr) + bl[r1] * fr, yr = br[r0] * (1 - fr) + br[r1] * fr;
                        bl[fxWrite] = inL + yl * 0.6f; br[fxWrite] = inR + yr * 0.6f;
                        outL = inL + yl * lvl; outR = inR + yr * lvl;
                    }
                    break;
                }
                case BeatFxType::Phaser:
                    if (on)
                    {
                        const float lfo = (float) lfoAt (i, beats * 4.0);
                        const float fc = 300.0f * std::pow (2.0f, lfo * 4.0f);
                        const float a = (std::tan (juce::MathConstants<float>::pi * fc / (float) rate) - 1) / (std::tan (juce::MathConstants<float>::pi * fc / (float) rate) + 1);
                        float* xs[2] = { &outL, &outR };
                        for (int ch = 0; ch < 2; ++ch)
                        {
                            float x = *xs[ch] + phaserState[ch][5] * 0.5f;
                            for (int s = 0; s < 5; ++s)
                            {
                                const float y = a * x + phaserState[ch][s];
                                phaserState[ch][s] = x - a * y;
                                x = y;
                            }
                            phaserState[ch][5] = x;
                            *xs[ch] = *xs[ch] * (1 - lvl * 0.5f) + x * lvl * 0.5f;
                        }
                    }
                    break;
                case BeatFxType::Filter:
                    if (on)
                    {
                        const float fc = 200.0f * std::pow (2.0f, (float) lfoAt (i, beats * 4.0) * 6.5f * lvl + (1 - lvl) * 6.5f);
                        svfLP (outL, 0, fc, 0.6f, 0); svfLP (outR, 1, fc, 0.6f, 0);
                    }
                    break;
                case BeatFxType::Crush:
                    if (on)
                    {
                        const int hold = 1 + (int) (lvl * 16);
                        if (crushCount++ % hold == 0) { crushHold[0] = std::round (inL * 16.0f) / 16.0f; crushHold[1] = std::round (inR * 16.0f) / 16.0f; }
                        outL = inL * (1 - lvl) + crushHold[0] * lvl; outR = inR * (1 - lvl) + crushHold[1] * lvl;
                    }
                    break;
                default: break;
            }
            L[i] = outL; R[i] = outR;
            fxWrite = (fxWrite + 1) % blen;
        }

        if (type == BeatFxType::Reverb && n <= fxTmp.getNumSamples())
        {
            juce::Reverb::Parameters p;
            p.roomSize = 0.85f; p.damping = 0.35f; p.wetLevel = 1.0f; p.dryLevel = 0.0f; p.width = 1.0f;
            reverb.setParameters (p);
            // Entrée coupée quand l'effet est désactivé : la queue de réverbe continue
            float* tl = fxTmp.getWritePointer (0); float* tr = fxTmp.getWritePointer (1);
            for (int i = 0; i < n; ++i) { tl[i] = on ? L[i] : 0.0f; tr[i] = on ? R[i] : 0.0f; }
            reverb.processStereo (tl, tr, n);
            for (int i = 0; i < n; ++i) { L[i] += tl[i] * lvl; R[i] += tr[i] * lvl; }
        }
    }

    void DJEngine::process (float* masterL, float* masterR, float* cueL, float* cueR,
                            const float* dawL, const float* dawR, const float* inL, const float* inR,
                            int n, double bpm, double clockBeats)
    {
        const double masterPhase = clockBeats - std::floor (clockBeats);
        const auto cfx = (ColorFxType) juce::jlimit (0, (int) ColorFxType::NumTypes - 1, colorFx.load());
        float* aL = bufA.getWritePointer (0); float* aR = bufA.getWritePointer (1);
        float* bL = bufB.getWritePointer (0); float* bR = bufB.getWritePointer (1);
        // Référence de calage SYNC (en temps dans la mesure, 0..4) : la mesure du deck qui joue ;
        // sinon celle de l'horloge (sauf pour le master, que l'horloge suit : rien à caler)
        const double clockBar = clockBeats - 4.0 * std::floor (clockBeats / 4.0);
        auto barOf = [] (const Deck& d)
        {
            auto t = d.getTrack();
            if (! d.playing.load() || t == nullptr || t->bpm <= 0) return -1.0;
            const double b = d.beatPosition();
            return b - 4.0 * std::floor (b / 4.0);
        };
        auto snapRef = [&] (const Deck& me, const Deck& other)
        {
            if (const double ob = barOf (other); ob >= 0) return ob;
            return me.isMaster.load() ? -1.0 : clockBar;
        };
        const double refA = snapRef (deckA, deckB), refB = snapRef (deckB, deckA);
        deckA.render (aL, aR, n, bpm, masterPhase, cfx, refA);
        deckB.render (bL, bR, n, bpm, masterPhase, cfx, refB);
        // deck de préparation : rendu à part (casque), seulement s'il a un morceau
        deckP.render (bufP.getWritePointer (0), bufP.getWritePointer (1), n, bpm, -1.0, ColorFxType::Filter);
        prepActive = deckP.audioHasTrack();

        // Entrée ligne (OP-1...)
        float* xL = bufAux.getWritePointer (0); float* xR = bufAux.getWritePointer (1);
        const bool auxOn = aux.enabled && inL != nullptr && inR != nullptr;
        if (auxOn)
        {
            float gs = 0.0f;
            float g = rampAux.begin (aux.gain.load(), n, gs);
            for (int i = 0; i < n; ++i) { g += gs; xL[i] = inL[i] * g; xR[i] = inR[i] * g; }
            const float fv = aux.filter.load();
            auxSweep.process (xL, xR, n, std::abs (fv) > 0.03f ? fv : 0.0f);
            float pk = 0;
            for (int i = 0; i < n; ++i) pk = std::max (pk, std::max (std::abs (xL[i]), std::abs (xR[i])));
            aux.meter = std::max (pk, aux.meter.load() * 0.85f);
        }
        else { juce::FloatVectorOperations::clear (xL, n); juce::FloatVectorOperations::clear (xR, n); aux.meter = 0; auxSweep.reset(); rampAux = {}; }

        const int target = fxTarget.load();
        // Le Beat FX par voie est appliqué avant le fader (comme sur un DJM)
        if (target == 0) applyBeatFx (aL, aR, n, bpm, clockBeats);
        if (target == 1) applyBeatFx (bL, bR, n, bpm, clockBeats);

        const float t = (crossfader.load() + 1.0f) * 0.5f;
        const float gA = std::min (1.0f, 2.0f * (1.0f - t));
        const float gB = std::min (1.0f, 2.0f * t);
        const float fA = deckA.fader.load(), fB = deckB.fader.load();
        const float vA = gA * fA * fA, vB = gB * fB * fB;
        auto sideGain = [&] (int side) { return side == 1 ? gA : side == 2 ? gB : 1.0f; };
        const float vD = dawOnMaster.load() ? sideGain (dawCrossfaderSide.load()) : 0.0f;
        const bool pD = dawPfl.load();
        const float fx = aux.fader.load();
        const float vX = auxOn ? sideGain (aux.side.load()) * fx * fx : 0.0f;
        const bool pA = deckA.pfl, pB = deckB.pfl, pX = auxOn && aux.pfl;
        const float hl = headphoneLevel.load(), hm = headphoneMix.load();

        // Gains des voies, du crossfader et du CASQUE SEUL : ils glissent sur le bloc (aucun escalier, aucun clic)
        float sA, sB, sD, sX;
        float ga = rampA.begin (vA * (deckA.cueOnly.load() ? 0.0f : 1.0f), n, sA);
        float gb = rampB.begin (vB * (deckB.cueOnly.load() ? 0.0f : 1.0f), n, sB);
        float gd = rampD.begin (vD, n, sD);
        float gx = rampX.begin (vX, n, sX);
        for (int i = 0; i < n; ++i)
        {
            ga += sA; gb += sB;
            masterL[i] = aL[i] * ga + bL[i] * gb;
            masterR[i] = aR[i] * ga + bR[i] * gb;
        }
        if (target == 3) applyBeatFx (masterL, masterR, n, bpm, clockBeats);   // les deux decks, sans le DAW
        for (int i = 0; i < n; ++i)
        {
            gd += sD; gx += sX;
            masterL[i] += dawL[i] * gd + xL[i] * gx;
            masterR[i] += dawR[i] * gd + xR[i] * gx;
        }
        // Voie LIVE (stems aux pads du Push) : volume, côté du crossfader, CASQUE SEUL
        live->render (n, bpm, clockBeats);
        const float* lvL = live->left(); const float* lvR = live->right();
        {
            const float lf = live->fader.load();
            float sL;
            float gl = rampLive.begin (live->cueOnly.load() ? 0.0f : sideGain (live->side.load()) * lf * lf, n, sL);
            for (int i = 0; i < n; ++i) { gl += sL; masterL[i] += lvL[i] * gl; masterR[i] += lvR[i] * gl; }
        }
        if (target == 2) applyBeatFx (masterL, masterR, n, bpm, clockBeats);
        processMasterEq (masterL, masterR, n);       // EQ + filtre du master

        // Limiteur de sortie (protège la sono quand l'auto-gain / les FX poussent trop)
        if (limiterOn.load())
        {
            const float ceiling = 0.966f;                                       // -0.3 dBFS
            const float rel = (float) std::exp (-1.0 / (0.15 * rate));
            const float att = (float) std::exp (-1.0 / (0.0008 * rate));
            float minG = 1.0f;
            for (int i = 0; i < n; ++i)
            {
                const float pk = std::max (std::abs (masterL[i]), std::abs (masterR[i]));
                const float want = pk > ceiling ? ceiling / pk : 1.0f;
                limGain = want < limGain ? want + (limGain - want) * att : want + (limGain - want) * rel;
                float l = masterL[i] * limGain, r = masterR[i] * limGain;
                // écrêtage doux final pour l'attaque résiduelle
                if (std::abs (l) > ceiling) l = std::copysign (ceiling + (1.0f - ceiling) * std::tanh ((std::abs (l) - ceiling) / (1.0f - ceiling)), l);
                if (std::abs (r) > ceiling) r = std::copysign (ceiling + (1.0f - ceiling) * std::tanh ((std::abs (r) - ceiling) / (1.0f - ceiling)), r);
                masterL[i] = l; masterR[i] = r;
                minG = std::min (minG, limGain);
            }
            limiterReduction = std::max (-juce::Decibels::gainToDecibels (minG, -40.0f), limiterReduction.load() * 0.9f);
        }

        if (cueL != nullptr && cueR != nullptr)
        {
            // casque : envois CUE, mélange CUE/MASTER et volume lissés (pas de clic en appuyant sur CUE)
            float s1, s2, s3, s4, s5, s6;
            float ca = cueA.begin (pA ? 1.0f : 0.0f, n, s1), cb = cueB.begin (pB ? 1.0f : 0.0f, n, s2);
            float cx = cueX.begin (pX ? 1.0f : 0.0f, n, s3), cd = cueD.begin (pD ? 1.0f : 0.0f, n, s4);
            float h = rampHl.begin (hl, n, s5), m = rampHm.begin (hm, n, s6);
            for (int i = 0; i < n; ++i)
            {
                ca += s1; cb += s2; cx += s3; cd += s4; h += s5; m += s6;
                const float cl = aL[i] * ca + bL[i] * cb + xL[i] * cx + dawL[i] * cd;
                const float cr = aR[i] * ca + bR[i] * cb + xR[i] * cx + dawR[i] * cd;
                cueL[i] = (cl * (1 - m) + masterL[i] * m) * h;
                cueR[i] = (cr * (1 - m) + masterR[i] * m) * h;
            }
            // voie LIVE au casque
            float sLc;
            float cl2 = cueLive.begin (live->pfl.load() ? 1.0f : 0.0f, n, sLc);
            if (cl2 > 0.0f || sLc != 0.0f)
                for (int i = 0; i < n; ++i)
                {
                    cl2 += sLc;
                    const float k = cl2 * (1 - hm) * hl;
                    cueL[i] += lvL[i] * k; cueR[i] += lvR[i] * k;
                }
        }
    }
}

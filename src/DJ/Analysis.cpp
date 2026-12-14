#include "Analysis.h"

namespace pushdj
{
    //==============================================================================
    namespace Keys
    {
        static const char* pcNames[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

        bool isMinor (int key) { return key >= 12; }

        juce::String name (int key)
        {
            if (key < 0 || key > 23) return "-";
            return juce::String (pcNames[key % 12]) + (isMinor (key) ? "m" : "");
        }

        int camelotNumber (int key)
        {
            if (key < 0) return 0;
            const int pc = isMinor (key) ? (key % 12 + 3) % 12 : key % 12;   // mineur -> relatif majeur
            return (pc * 7 % 12 + 7) % 12 + 1;
        }

        juce::String camelot (int key)
        {
            if (key < 0 || key > 23) return "-";
            return juce::String (camelotNumber (key)) + (isMinor (key) ? "A" : "B");
        }

        int fromCamelot (const juce::String& s)
        {
            const int n = s.getIntValue();
            const bool minor = s.endsWithIgnoreCase ("A");
            for (int k = 0; k < 24; ++k)
                if (camelotNumber (k) == n && isMinor (k) == minor) return k;
            return -1;
        }

        juce::Colour colour (int key)
        {
            if (key < 0) return juce::Colour (0xff7a828b);
            const float hue = std::fmod ((camelotNumber (key) - 1) / 12.0f + 0.0f, 1.0f);
            return juce::Colour::fromHSV (hue, isMinor (key) ? 0.55f : 0.42f, isMinor (key) ? 0.95f : 1.0f, 1.0f);
        }

        int transpose (int key, int semis)
        {
            if (key < 0) return key;
            const int pc = ((key % 12 + semis) % 12 + 12) % 12;
            return (isMinor (key) ? 12 : 0) + pc;
        }

        int compatibility (int a, int b)
        {
            if (a < 0 || b < 0) return 3;
            const int na = camelotNumber (a), nb = camelotNumber (b);
            int d = std::abs (na - nb); d = std::min (d, 12 - d);
            const bool sameMode = isMinor (a) == isMinor (b);
            if (d == 0 && sameMode) return 0;
            if ((d == 1 && sameMode) || (d == 0 && ! sameMode)) return 1;
            if ((d == 2 && sameMode) || (d == 1 && ! sameMode)) return 2;
            return 3;
        }

        int semitoneDiff (int key, int target)
        {
            if (key < 0 || target < 0) return 0;
            for (int s : { 0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6 })
                if (camelotNumber (transpose (key, s)) == camelotNumber (target)) return s;
            return 0;
        }

        int syncShift (int key, int target)
        {
            if (key < 0 || target < 0) return 0;
            int best = 0, bestScore = 99;
            for (int s = -6; s <= 6; ++s)
            {
                const int c = compatibility (transpose (key, s), target);
                const int score = c * 10 + std::abs (s);
                if (c <= 1 && score < bestScore) { bestScore = score; best = s; }
            }
            return best;
        }
    }

    //==============================================================================
    // Détection de tonalité : chromagramme (FFT sur signal sous-échantillonné) + profils de Krumhansl
    int detectKey (const float* mono, int n, double sr)
    {
        if (n < sr * 4) return -1;
        // sous-échantillonnage ~11 kHz (passe-bas avant décimation)
        const int dec = std::max (1, (int) std::round (sr / 11025.0));
        const double dsr = sr / dec;
        using Coefs = juce::dsp::IIR::Coefficients<float>;
        juce::dsp::IIR::Filter<float> lp1 (Coefs::makeLowPass (sr, 2400.0)), lp2 (Coefs::makeLowPass (sr, 2400.0));
        std::vector<float> x;
        x.reserve ((size_t) (n / dec + 1));
        for (int i = 0; i < n; ++i)
        {
            const float v = lp2.processSample (lp1.processSample (mono[i]));
            if (i % dec == 0) x.push_back (v);
        }

        constexpr int order = 13, N = 1 << order;   // 8192 points -> ~1,35 Hz par bin
        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) N), buf ((size_t) N * 2);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (N - 1));

        // table bin -> classe de hauteur (55 Hz .. 2 kHz)
        std::vector<int> binPc ((size_t) N / 2, -1);
        std::vector<float> binW ((size_t) N / 2, 0.0f);
        for (int b = 1; b < N / 2; ++b)
        {
            const double f = b * dsr / N;
            if (f < 55.0 || f > 2000.0) continue;
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            const double nearest = std::round (midi);
            const double dev = std::abs (midi - nearest);          // 0..0,5
            binPc[(size_t) b] = ((int) nearest % 12 + 12) % 12;
            binW[(size_t) b] = (float) std::pow (std::cos (dev * juce::MathConstants<double>::pi), 2.0);
        }

        std::array<double, 12> chroma {};
        const int hop = N / 2;
        for (int start = 0; start + N <= (int) x.size(); start += hop)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i) buf[(size_t) i] = x[(size_t) (start + i)] * win[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            std::array<double, 12> c {};
            double tot = 0;
            for (int b = 1; b < N / 2; ++b)
                if (binPc[(size_t) b] >= 0)
                {
                    const double m = std::sqrt (buf[(size_t) b]) * binW[(size_t) b];
                    c[(size_t) binPc[(size_t) b]] += m; tot += m;
                }
            if (tot < 1e-6) continue;
            for (int k = 0; k < 12; ++k) chroma[(size_t) k] += c[(size_t) k] / tot;   // normalisé par trame
        }

        static const double maj[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double mnr[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        auto corr = [&] (const double* prof, int tonic)
        {
            double mx = 0, mp = 0;
            for (int i = 0; i < 12; ++i) { mx += chroma[(size_t) ((i + tonic) % 12)]; mp += prof[i]; }
            mx /= 12; mp /= 12;
            double num = 0, dx = 0, dp = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double a = chroma[(size_t) ((i + tonic) % 12)] - mx, b = prof[i] - mp;
                num += a * b; dx += a * a; dp += b * b;
            }
            return dx > 0 && dp > 0 ? num / std::sqrt (dx * dp) : -1.0;
        };
        int best = -1; double bestR = -2;
        for (int t = 0; t < 12; ++t)
        {
            if (const double r = corr (maj, t); r > bestR) { bestR = r; best = t; }
            if (const double r = corr (mnr, t); r > bestR) { bestR = r; best = 12 + t; }
        }
        return bestR > 0.2 ? best : -1;
    }

    //==============================================================================
    float measureLoudness (const float* L, const float* R, int n, double sr)
    {
        using Coefs = juce::dsp::IIR::Coefficients<float>;
        juce::dsp::IIR::Filter<float> shelf[2], hp[2];
        for (int c = 0; c < 2; ++c)
        {
            shelf[c].coefficients = Coefs::makeHighShelf (sr, 1681.0, 0.71, juce::Decibels::decibelsToGain (4.0f));
            hp[c].coefficients = Coefs::makeHighPass (sr, 38.0, 0.5);
        }
        const int block = (int) (sr * 0.4), step = (int) (sr * 0.1);   // fenêtres de 400 ms, 75 % de recouvrement
        if (n < block) return -100.0f;
        std::vector<double> sq ((size_t) n / (size_t) step + 1, 0.0);
        // énergie par tranche de 100 ms
        for (int i = 0; i < n; ++i)
        {
            const float l = hp[0].processSample (shelf[0].processSample (L[i]));
            const float r = hp[1].processSample (shelf[1].processSample (R[i]));
            sq[(size_t) (i / step)] += (double) l * l + (double) r * r;
        }
        std::vector<double> blocks;
        for (size_t k = 0; k + 4 <= sq.size(); ++k)
            blocks.push_back ((sq[k] + sq[k + 1] + sq[k + 2] + sq[k + 3]) / block);
        auto lufsOf = [] (double ms) { return -0.691 + 10.0 * std::log10 (std::max (1e-12, ms)); };
        double sum = 0; int cnt = 0;
        for (auto b : blocks) if (lufsOf (b) > -70.0) { sum += b; ++cnt; }
        if (cnt == 0) return -100.0f;
        const double rel = lufsOf (sum / cnt) - 10.0;
        sum = 0; cnt = 0;
        for (auto b : blocks) if (lufsOf (b) > rel) { sum += b; ++cnt; }
        return cnt > 0 ? (float) lufsOf (sum / cnt) : -100.0f;
    }

    //==============================================================================
    int measureEnergy (const float* mono, int n, double sr, float lufs, double bpm)
    {
        // densité d'attaques (flux d'énergie positif par seconde)
        const int hop = 512;
        double prev = 0, onsets = 0;
        for (int i = 0; i + hop <= n; i += hop)
        {
            double e = 0;
            for (int k = 0; k < hop; ++k) e += mono[i + k] * mono[i + k];
            e = std::sqrt (e / hop);
            if (e > prev * 1.6 && e > 0.02) onsets += 1;
            prev = e * 0.6 + prev * 0.4;
        }
        const double seconds = std::max (1.0, n / sr);
        const double density = onsets / seconds;                  // ~0..8 /s
        auto norm = [] (double v, double lo, double hi) { return juce::jlimit (0.0, 1.0, (v - lo) / (hi - lo)); };
        const double score = 0.5 * norm (lufs, -18.0, -6.0) + 0.3 * norm (density, 0.5, 6.0) + 0.2 * norm (bpm, 85.0, 145.0);
        return juce::jlimit (1, 10, (int) std::round (1.0 + score * 9.0));
    }

    //==============================================================================
    juce::String phraseName (PhraseType t)
    {
        switch (t)
        {
            case PhraseType::Intro:  return "Intro";
            case PhraseType::Up:     return L ("Montee", "Build");
            case PhraseType::Chorus: return "Drop";
            case PhraseType::Down:   return "Break";
            case PhraseType::Outro:  return "Outro";
        }
        return {};
    }

    juce::Colour phraseColour (PhraseType t)
    {
        switch (t)
        {
            case PhraseType::Intro:  return juce::Colour (0xff4f7cff);
            case PhraseType::Up:     return juce::Colour (0xffe8c23a);
            case PhraseType::Chorus: return juce::Colour (0xffe8455a);
            case PhraseType::Down:   return juce::Colour (0xff3fc98b);
            case PhraseType::Outro:  return juce::Colour (0xff9a6cf0);
        }
        return juce::Colours::grey;
    }

    std::vector<Phrase> detectPhrases (const std::vector<float>& low, const std::vector<float>& total,
                                       double firstBeat, double beatSec, double lengthSec)
    {
        std::vector<Phrase> out;
        const int beats = (int) std::min (low.size(), total.size());
        if (beats < 32 || beatSec <= 0) return out;

        // blocs de 8 mesures (32 temps)
        constexpr int blockBeats = 32;
        const int nb = (beats + blockBeats - 1) / blockBeats;
        std::vector<float> bl ((size_t) nb), bt ((size_t) nb);
        float maxT = 1e-6f, maxL = 1e-6f;
        for (int b = 0; b < nb; ++b)
        {
            double sl = 0, st = 0; int c = 0;
            for (int k = b * blockBeats; k < std::min (beats, (b + 1) * blockBeats); ++k) { sl += low[(size_t) k]; st += total[(size_t) k]; ++c; }
            bl[(size_t) b] = (float) (sl / std::max (1, c));
            bt[(size_t) b] = (float) (st / std::max (1, c));
            maxT = std::max (maxT, bt[(size_t) b]); maxL = std::max (maxL, bl[(size_t) b]);
        }
        std::vector<PhraseType> types ((size_t) nb);
        for (int b = 0; b < nb; ++b)
        {
            const float e = bt[(size_t) b] / maxT, kick = bl[(size_t) b] / maxL;
            const bool high = e > 0.72f && kick > 0.6f;
            PhraseType t = high ? PhraseType::Chorus : (kick < 0.45f ? PhraseType::Down : PhraseType::Up);
            types[(size_t) b] = t;
        }
        // montée = bloc non-drop juste avant un drop ; intro / outro aux extrémités
        for (int b = 0; b < nb; ++b)
            if (types[(size_t) b] != PhraseType::Chorus && b + 1 < nb && types[(size_t) b + 1] == PhraseType::Chorus)
                types[(size_t) b] = PhraseType::Up;
            else if (types[(size_t) b] == PhraseType::Up) types[(size_t) b] = PhraseType::Down;
        for (int b = 0; b < nb && types[(size_t) b] != PhraseType::Chorus; ++b)
            if (types[(size_t) b] != PhraseType::Up || b == 0) types[(size_t) b] = PhraseType::Intro;
        for (int b = nb; --b > 0 && types[(size_t) b] != PhraseType::Chorus;)
            types[(size_t) b] = PhraseType::Outro;
        if (nb > 0 && types[0] != PhraseType::Intro && types[0] != PhraseType::Chorus) types[0] = PhraseType::Intro;

        for (int b = 0; b < nb; ++b)
        {
            const double s = std::max (0.0, firstBeat + b * blockBeats * beatSec);
            if (! out.empty() && out.back().type == types[(size_t) b]) { out.back().end = std::min (lengthSec, s + blockBeats * beatSec); continue; }
            if (! out.empty()) out.back().end = s;
            out.push_back ({ b == 0 ? 0.0 : s, std::min (lengthSec, s + blockBeats * beatSec), types[(size_t) b] });
        }
        if (! out.empty()) out.back().end = lengthSec;
        return out;
    }
}

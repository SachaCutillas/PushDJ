#pragma once
#include "../Core/Common.h"
#include <array>
#include <cmath>

// Briques DSP du mix DJ, écrites pour ne jamais produire de clic :
//  - lecture interpolée par sinc fenêtré (rééchantillonnage de qualité studio),
//  - EQ 3 bandes et filtre dont les réglages glissent au lieu de sauter,
//  - rampes de gain.
// Aucune allocation : tout peut tourner dans le thread audio.
namespace pushdj::djdsp
{
    //==============================================================================
    // Interpolation par sinc fenêtré (Kaiser, 48 points) : bande passante plate jusqu'à ~19 kHz à 44,1 kHz,
    // images et repliements sous -80 dB. step = avance par échantillon de sortie (> 1 : filtre anti-repliement
    // élargi en conséquence).
    class SincReader
    {
    public:
        static constexpr int halfTaps = 24;
        static constexpr int res = 512;             // points de table par échantillon

        static const SincReader& get() { static const SincReader r; return r; }

        // d = signal (len échantillons), p = position (en échantillons)
        float read (const float* d, int len, double p, double step) const noexcept
        {
            const double ip = std::floor (p);
            const int i = (int) ip;
            const double fr = p - ip;
            const double as = std::abs (step);
            if (as <= 1.0)
            {
                if (fr == 0.0) return (i >= 0 && i < len) ? d[i] : 0.0f;     // position entière : l'échantillon exact
                // noyau de largeur fixe : 2 x halfTaps points
                const int i0 = i - halfTaps + 1, i1 = i + halfTaps;
                const double fpos = fr * res;
                const int fi = (int) fpos;
                const float ff = (float) (fpos - fi);
                double acc = 0;
                if (i0 >= 0 && i1 < len)
                {
                    // à gauche de p : distances fr, fr+1, ... ; à droite : 1-fr, 2-fr, ...
                    for (int k = 0; k < halfTaps; ++k)
                    {
                        const int tl = k * res + fi;                    // distance (k + fr)
                        acc += d[i - k] * lerp (tl, ff);
                        const int tr = (k + 1) * res - fi;              // distance (k + 1 - fr)
                        acc += d[i + 1 + k] * lerpRev (tr, ff);
                    }
                }
                else
                {
                    for (int k = 0; k < halfTaps; ++k)
                    {
                        const int a = i - k, b = i + 1 + k;
                        if (a >= 0 && a < len) acc += d[a] * lerp (k * res + fi, ff);
                        if (b >= 0 && b < len) acc += d[b] * lerpRev ((k + 1) * res - fi, ff);
                    }
                }
                return (float) acc;
            }
            // lecture accélérée : coupure abaissée à 1/step (pas de repliement), noyau élargi d'autant
            const double c = 1.0 / std::min (as, 3.0);
            const int h = (int) std::ceil (halfTaps / c);
            double acc = 0, norm = 0;
            for (int k = -h + 1; k <= h; ++k)
            {
                const int idx = i + k;
                const double x = std::abs ((double) k - fr) * c;      // distance mise à l'échelle
                if (x >= halfTaps) continue;
                const double w = kernelAt (x);
                norm += w;
                if (idx >= 0 && idx < len) acc += d[idx] * w;
            }
            return norm > 0 ? (float) (acc / norm) : 0.0f;
        }

    private:
        std::array<float, (size_t) (halfTaps * res + 2)> table {};

        SincReader()
        {
            const double beta = 8.6;               // ~86 dB d'atténuation
            const double cutoff = 0.97;            // marge sous Nyquist
            auto bessel0 = [] (double x)
            {
                double sum = 1, term = 1;
                for (int k = 1; k < 40; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
                return sum;
            };
            const double i0b = bessel0 (beta);
            for (size_t j = 0; j < table.size(); ++j)
            {
                const double x = (double) j / res;
                if (x >= halfTaps) { table[j] = 0; continue; }
                const double t = x / halfTaps;
                const double win = bessel0 (beta * std::sqrt (std::max (0.0, 1 - t * t))) / i0b;
                const double px = juce::MathConstants<double>::pi * x * cutoff;
                const double s = x == 0 ? 1.0 : std::sin (px) / px;
                table[j] = (float) (cutoff * s * win);
            }
        }
        float lerp (int idx, float f) const noexcept { return table[(size_t) idx] + f * (table[(size_t) idx + 1] - table[(size_t) idx]); }
        // table lue "à reculons" : la fraction s'applique vers l'indice inférieur
        float lerpRev (int idx, float f) const noexcept { return idx <= 0 ? table[0] : table[(size_t) idx] + f * (table[(size_t) idx - 1] - table[(size_t) idx]); }
        double kernelAt (double x) const noexcept
        {
            const double fp = x * res;
            const int j = (int) fp;
            if (j >= halfTaps * res) return 0;
            return table[(size_t) j] + (fp - j) * (table[(size_t) j + 1] - table[(size_t) j]);
        }
    };

    //==============================================================================
    // EQ 3 bandes (grave 250 Hz / médium 1,1 kHz / aigu 3,8 kHz, comme un DJM) : les gains glissent (~4 ms),
    // une bande OFF descend à -70 dB sans clic. Toujours actif (transparent à 0 dB) : pas d'état périmé.
    class Eq3
    {
    public:
        static constexpr float killDb = -70.0f;

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            smooth = 1.0 - std::exp (-(double) sub / (0.004 * sr));
            for (int b = 0; b < 3; ++b) { cur[b] = 0; setCoefs (b, 0.0); }
            reset();
        }
        void reset() { for (auto& s : st) for (auto& c : s) c = {}; }

        // targetDb : gains voulus (dB) ; <= killDb : bande coupée
        void process (float* L, float* R, int n, const float* targetDb)
        {
            for (int start = 0; start < n; start += sub)
            {
                for (int b = 0; b < 3; ++b)
                {
                    const double t = std::max ((double) killDb, (double) targetDb[b]);
                    if (std::abs (t - cur[b]) > 1e-4) { cur[b] += (t - cur[b]) * smooth; if (std::abs (t - cur[b]) < 1e-3) cur[b] = t; setCoefs (b, cur[b]); }
                }
                const int end = std::min (n, start + sub);
                for (int b = 0; b < 3; ++b)
                {
                    if (cur[b] == 0.0 && flat[b])
                    {
                        // bande à 0 dB : on garde l'historique à jour (sortie = entrée)
                        for (int ch = 0; ch < 2; ++ch)
                        {
                            float* x = ch == 0 ? L : R;
                            auto& s = st[b][ch];
                            if (end - start >= 2) { s.x1 = s.y1 = x[end - 1]; s.x2 = s.y2 = x[end - 2]; }
                            else if (end > start) { s.x2 = s.x1; s.y2 = s.y1; s.x1 = s.y1 = x[start]; }
                        }
                        continue;
                    }
                    const auto& c = co[b];
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        float* x = ch == 0 ? L : R;
                        auto& s = st[b][ch];
                        for (int i = start; i < end; ++i)
                        {
                            const double in = x[i];
                            const double y = c.b0 * in + c.b1 * s.x1 + c.b2 * s.x2 - c.a1 * s.y1 - c.a2 * s.y2;
                            s.x2 = s.x1; s.x1 = in; s.y2 = s.y1; s.y1 = y;
                            x[i] = (float) y;
                        }
                    }
                }
            }
            // anti-dénormaux
            for (auto& s : st) for (auto& c : s) if (std::abs (c.y1) < 1e-20) { c.y1 = c.y2 = 0; }
        }

    private:
        static constexpr int sub = 16;
        struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
        struct State { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
        double sr = 44100, smooth = 0.1;
        double cur[3] {};
        bool flat[3] { true, true, true };
        Coefs co[3];
        State st[3][2];

        void setCoefs (int b, double db)
        {
            flat[b] = db == 0.0;
            const double A = std::pow (10.0, db / 40.0);
            const double f = b == 0 ? 250.0 : b == 1 ? 1100.0 : 3800.0;
            const double Q = b == 1 ? 0.7 : 0.6;
            const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w), sw = std::sin (w);
            double b0, b1, b2, a0, a1, a2;
            if (b == 1)
            {
                const double alpha = sw / (2 * Q);
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
            }
            else
            {
                const double beta = sw * std::sqrt (A) / Q, am = A - 1, ap = A + 1;
                if (b == 0)
                {
                    b0 = A * (ap - am * cw + beta); b1 = 2 * A * (am - ap * cw); b2 = A * (ap - am * cw - beta);
                    a0 = ap + am * cw + beta;       a1 = -2 * (am + ap * cw);    a2 = ap + am * cw - beta;
                }
                else
                {
                    b0 = A * (ap + am * cw + beta); b1 = -2 * A * (am + ap * cw); b2 = A * (ap + am * cw - beta);
                    a0 = ap - am * cw + beta;       a1 = 2 * (am - ap * cw);      a2 = ap - am * cw - beta;
                }
            }
            co[b] = { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
        }
    };

    //==============================================================================
    // Filtre d'un seul bouton (gauche = passe-bas, droite = passe-haut) : la fréquence glisse, le filtre
    // s'efface en fondu près du centre au lieu de basculer.
    class SweepFilter
    {
    public:
        void prepare (double sampleRate) { sr = sampleRate; smooth = 1.0f - (float) std::exp (-(double) sub / (0.006 * sr)); reset(); }
        void reset() { cur = 0; for (auto& c : s) c[0] = c[1] = 0; }
        bool idle() const { return cur == 0.0f; }

        // target : -1 .. +1 (0 = neutre)
        void process (float* L, float* R, int n, float target)
        {
            if (cur == 0.0f && target == 0.0f) return;
            for (int start = 0; start < n; start += sub)
            {
                const float prev = cur;
                cur += (target - cur) * smooth;
                if (std::abs (target - cur) < 1e-4f) cur = target;
                // changement de côté (passe-bas <-> passe-haut) : on repart d'un état propre
                if ((prev < 0) != (cur < 0) && prev != 0.0f)
                    for (int ch = 0; ch < 2; ++ch) { s[ch][0] = 0; s[ch][1] = cur < 0 ? (ch == 0 ? L[start] : R[start]) : 0.0f; }
                if (prev == 0.0f && cur != 0.0f)
                    for (int ch = 0; ch < 2; ++ch) { s[ch][0] = 0; s[ch][1] = cur < 0 ? (ch == 0 ? L[start] : R[start]) : 0.0f; }
                const float fv = cur;
                const float fc = fv < 0 ? 20000.0f * std::pow (2.0f, fv * 9.5f) : 20.0f * std::pow (2.0f, fv * 9.5f);
                const float g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, (float) sr * 0.45f, fc) / (float) sr);
                const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                const float wet = std::min (1.0f, std::abs (fv) / 0.03f);       // fondu près du centre
                const int end = std::min (n, start + sub);
                for (int ch = 0; ch < 2; ++ch)
                {
                    float* x = ch == 0 ? L : R;
                    float& ic1 = s[ch][0]; float& ic2 = s[ch][1];
                    for (int i = start; i < end; ++i)
                    {
                        const float in = x[i];
                        const float v3 = in - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                        const float y = fv < 0 ? v2 : in - k * v1 - v2;
                        x[i] = in + wet * (y - in);
                    }
                    if (std::abs (ic1) < 1e-20f) ic1 = 0;
                    if (std::abs (ic2) < 1e-20f) ic2 = 0;
                }
            }
        }

    private:
        static constexpr int sub = 16;
        static constexpr float k = 1.3f;
        double sr = 44100;
        float smooth = 0.1f, cur = 0;
        float s[2][2] {};
    };

    //==============================================================================
    // Gain qui glisse linéairement sur le bloc depuis sa valeur précédente (pas d'escalier entre blocs)
    struct GainRamp
    {
        float cur = -1.0f;              // < 0 : pas encore initialisé
        // renvoie le gain de départ ; `step` = incrément par échantillon pour atteindre target en fin de bloc
        float begin (float target, int n, float& step)
        {
            if (cur < 0.0f) cur = target;
            const float g0 = cur;
            step = n > 0 ? (target - g0) / (float) n : 0.0f;
            cur = target;
            return g0;
        }
    };
}

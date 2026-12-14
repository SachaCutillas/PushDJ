#include "BeatGrid.h"
#include <complex>

namespace pushdj
{
    namespace
    {
        // Retard de détection : une attaque est vue dans la trame où son énergie entre (+ retard des filtres).
        // Mesuré sur des grosses caisses synthétiques placées à un instant connu.
        constexpr double onsetLatencySec = 0.0030 + 0.0147;   // + convention Rekordbox : la ligne au début de l'attaque

        using cd = std::complex<double>;
        constexpr double twoPi = juce::MathConstants<double>::twoPi;
        // pente maximale du profil des graves -> début du coup (filtres + trames), calé sur des coups synthétiques
        constexpr double kickAttackLead = -0.0087;

        float percentile (std::vector<float> v, double q)
        {
            if (v.empty()) return 0.0f;
            const size_t k = std::min (v.size() - 1, (size_t) (q * (double) v.size()));
            std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
            return v[k];
        }

        // flux d'attaque d'une bande : hausse du log de l'énergie sur une fenêtre glissante de 4 trames (~12 ms)
        void flux (const std::vector<float>& e, std::vector<float>& out)
        {
            const size_t n = e.size();
            out.assign (n, 0.0f);
            if (n < 8) return;
            std::vector<float> w (n, 0.0f);
            double acc = 0;
            for (size_t i = 0; i < n; ++i)
            {
                acc += e[i];
                if (i >= 4) acc -= e[i - 4];
                w[i] = (float) std::max (0.0, acc);
            }
            const float ref = std::max (1.0e-9f, percentile (w, 0.9));
            float prev = 0;
            for (size_t i = 0; i < n; ++i)
            {
                const float l = std::log1p (100.0f * w[i] / ref);
                out[i] = std::max (0.0f, l - prev);
                prev = l;
            }
        }

        //==============================================================================
        // Attaques : instant précis (interpolation entre trames) et force
        struct Onset { double t = 0, w = 0; };

        std::vector<Onset> onsetPeaks (const OnsetEnvelope& env)
        {
            const int n = env.size();
            std::vector<float> o ((size_t) n);
            double sl = 0, sa = 0;
            for (int i = 0; i < n; ++i) { sl += env.fLow[(size_t) i]; sa += env.fAll[(size_t) i]; }
            // la grosse caisse donne le temps ; sans grosse caisse, tout le spectre
            const bool kick = sl >= 0.15 * sa;
            for (int i = 0; i < n; ++i) o[(size_t) i] = kick ? env.fLow[(size_t) i] + 0.5f * env.fAll[(size_t) i] : env.fAll[(size_t) i];
            // on ne garde que ce qui dépasse la moyenne locale (~0,2 s)
            const int w = std::max (4, (int) (0.1 * env.fps()));
            std::vector<double> cs ((size_t) n + 1, 0.0);
            for (int i = 0; i < n; ++i) cs[(size_t) i + 1] = cs[(size_t) i] + o[(size_t) i];
            std::vector<float> r ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const int a = std::max (0, i - w), b = std::min (n, i + w + 1);
                r[(size_t) i] = (float) std::max (0.0, o[(size_t) i] - 1.5 * (cs[(size_t) b] - cs[(size_t) a]) / (b - a));
            }
            // pics : maximum local sur ±40 ms
            std::vector<Onset> pk;
            const int rad = std::max (2, (int) (0.04 * env.fps()));
            for (int i = 1; i + 1 < n; ++i)
            {
                const float v = r[(size_t) i];
                if (v <= 0.0f) continue;
                bool isMax = true;
                for (int k = std::max (0, i - rad); k <= std::min (n - 1, i + rad) && isMax; ++k)
                    if (r[(size_t) k] > v || (r[(size_t) k] == v && k < i)) isMax = false;
                if (! isMax) continue;
                const double a = r[(size_t) i - 1], b = v, c = r[(size_t) i + 1];
                const double den = a - 2 * b + c;
                const double d = std::abs (den) > 1e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0;
                pk.push_back ({ env.frameTime (i + 0.5 + d) - onsetLatencySec, v });
            }
            // les attaques faibles (bruit) ne comptent pas
            if (! pk.empty())
            {
                std::vector<float> ws;
                for (auto& p : pk) ws.push_back ((float) p.w);
                const float thr = 0.25f * percentile (ws, 0.9);
                pk.erase (std::remove_if (pk.begin(), pk.end(), [thr] (const Onset& p) { return p.w < thr; }), pk.end());
            }
            return pk;
        }

        // Accord des attaques avec une grille de période P (s) : 1 = toutes pile sur les temps
        cd phasor (const std::vector<Onset>& pk, double P, double ref = 0.0)
        {
            const double w = twoPi / P;
            cd z;
            for (auto& p : pk) { const double a = w * (p.t - ref); z += p.w * cd (std::cos (a), -std::sin (a)); }
            return z;
        }

        double weightSum (const std::vector<Onset>& pk) { double s = 0; for (auto& p : pk) s += p.w; return s; }

        // Accord sur plusieurs harmoniques (plus net que la seule fondamentale, encore lisse pour la recherche)
        double harmonicScore (const std::vector<Onset>& pk, double P, double ws)
        {
            const double w = twoPi / P;
            cd z[4];
            for (auto& p : pk)
            {
                const double a = w * p.t;
                const cd e (std::cos (a), -std::sin (a));
                cd ek = e;
                for (int k = 0; k < 4; ++k) { z[k] += p.w * ek; ek *= e; }
            }
            return (std::abs (z[0]) + 0.7 * std::abs (z[1]) + 0.5 * std::abs (z[2]) + 0.5 * std::abs (z[3])) / (2.7 * ws);
        }

        // Où tombent les attaques dans le temps : histogramme fin (1 ms) de leur position, lissé (~4 ms).
        // Le pic = l'attaque de la grosse caisse (la moyenne serait tirée par les basses qui "gonflent").
        struct Mode { double offset = 0; double sharp = 0; };

        Mode modePhase (const std::vector<Onset>& pk, double P, double ref, double ws, double around = 0.0, double halfWidth = -1.0)
        {
            Mode m;
            const int nb = std::max (32, (int) std::round (P * 1000.0));
            std::vector<double> h ((size_t) nb, 0.0);
            for (auto& p : pk)
            {
                double ph = std::fmod ((p.t - ref) / P, 1.0);
                if (ph < 0) ph += 1.0;
                h[(size_t) std::min (nb - 1, (int) (ph * nb))] += p.w;
            }
            // lissage gaussien circulaire (sigma 4 ms)
            const int rad = 12;
            std::vector<double> k ((size_t) (2 * rad + 1));
            for (int i = -rad; i <= rad; ++i) k[(size_t) (i + rad)] = std::exp (-0.5 * (i / 4.0) * (i / 4.0));
            std::vector<double> sm ((size_t) nb, 0.0);
            for (int i = 0; i < nb; ++i)
            {
                double s = 0;
                for (int j = -rad; j <= rad; ++j) s += h[(size_t) ((i + j + nb) % nb)] * k[(size_t) (j + rad)];
                sm[(size_t) i] = s;
            }
            int best = -1;
            for (int i = 0; i < nb; ++i)
            {
                if (halfWidth > 0)
                {
                    // pic cherché seulement autour d'une position donnée
                    const double pos = (i + 0.5) / nb * P;
                    if (std::abs (std::remainder (pos - around, P)) > halfWidth) continue;
                }
                if (best < 0 || sm[(size_t) i] > sm[(size_t) best]) best = i;
            }
            if (best < 0) best = 0;
            // centre du pic (±6 ms)
            double sw = 0, sx = 0;
            for (int j = -6; j <= 6; ++j) { const double v = sm[(size_t) ((best + j + nb) % nb)]; sw += v; sx += v * j; }
            double pos = (best + (sw > 0 ? sx / sw : 0.0) + 0.5) / nb * P;
            if (pos > P * 0.5) pos -= P;
            m.offset = pos;
            m.sharp = sm[(size_t) best] / std::max (1e-12, ws);
            return m;
        }

        //==============================================================================
        // Phase fenêtre par fenêtre (6 s, pas de 3 s) : écart et dérive par rapport à une grille
        struct PhaseFit { double slope = 0, phase = 0, resid = 0; bool ok = false; };

        PhaseFit fitPhase (const std::vector<Onset>& pk, double P, double ref, double length)
        {
            PhaseFit r;
            const double w = twoPi / P;
            struct Win { double t, ph, wt; };
            std::vector<Win> ws;
            const cd global = phasor (pk, P, ref);
            const double g = std::arg (global);
            size_t lo = 0;
            for (double a = 0; a < length; a += 3.0)
            {
                cd z; double s = 0;
                while (lo < pk.size() && pk[lo].t < a) ++lo;
                for (size_t i = lo; i < pk.size() && pk[i].t < a + 6.0; ++i)
                {
                    const double x = w * (pk[i].t - ref);
                    z += pk[i].w * cd (std::cos (x), -std::sin (x)); s += pk[i].w;
                }
                if (s <= 0 || std::abs (z) / s < 0.2) continue;              // pas de pulsation nette (break)
                ws.push_back ({ a + 3.0, g + std::remainder (std::arg (z) - g, twoPi), std::abs (z) });
            }
            if (ws.size() < 3) return r;
            std::vector<bool> use (ws.size(), true);
            for (int it = 0; it < 4; ++it)
            {
                double sw = 0, st = 0, sp = 0, stt = 0, stp = 0;
                for (size_t i = 0; i < ws.size(); ++i)
                    if (use[i]) { auto& x = ws[i]; sw += x.wt; st += x.wt * x.t; sp += x.wt * x.ph; stt += x.wt * x.t * x.t; stp += x.wt * x.t * x.ph; }
                if (sw <= 0) return r;
                const double mt = st / sw, mp = sp / sw, var = stt / sw - mt * mt;
                r.slope = var > 1e-9 ? (stp / sw - mt * mp) / var : 0.0;
                r.phase = mp - r.slope * mt;
                double se = 0;
                for (size_t i = 0; i < ws.size(); ++i)
                    if (use[i]) { const double e = ws[i].ph - (r.phase + r.slope * ws[i].t); se += ws[i].wt * e * e; }
                r.resid = std::sqrt (se / sw);
                const double lim = std::max (0.3, 2.5 * r.resid);   // fenêtres aberrantes (contretemps, autre pattern)
                bool changed = false;
                for (size_t i = 0; i < ws.size(); ++i)
                {
                    const bool u = std::abs (ws[i].ph - (r.phase + r.slope * ws[i].t)) < lim;
                    if (u != use[i]) { use[i] = u; changed = true; }
                }
                if (! changed && it > 0) break;
            }
            r.ok = true;
            return r;
        }
    }

    //==============================================================================
    void OnsetEnvelope::prepare (double sampleRate)
    {
        sr = sampleRate > 0 ? sampleRate : 44100.0;
        hop = std::max (32, (int) std::round (sr / 344.53));     // ~2,9 ms
        inHop = 0; aLow = aMid = aHigh = 0;
        using C = juce::dsp::IIR::Coefficients<float>;
        lp1.coefficients = C::makeLowPass (sr, 150.0); lp2.coefficients = C::makeLowPass (sr, 150.0);
        hp1.coefficients = C::makeHighPass (sr, 3500.0); hp2.coefficients = C::makeHighPass (sr, 3500.0);
        lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset();
        eLow.clear(); eMid.clear(); eHigh.clear(); fLow.clear(); fAll.clear(); fHigh.clear();
    }

    void OnsetEnvelope::push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float s = x[i];
            const float l = lp2.processSample (lp1.processSample (s));
            const float h = hp2.processSample (hp1.processSample (s));
            aLow += l * l; aMid += s * s; aHigh += h * h;
            if (++inHop >= hop)
            {
                eLow.push_back ((float) (aLow / hop)); eMid.push_back ((float) (aMid / hop)); eHigh.push_back ((float) (aHigh / hop));
                aLow = aMid = aHigh = 0; inHop = 0;
            }
        }
    }

    void OnsetEnvelope::finish()
    {
        flux (eLow, fLow); flux (eMid, fAll); flux (eHigh, fHigh);
    }

    namespace
    {
        // Énergie moyenne d'une bande sur le premier tiers de chaque temps (grille de phase ph, période P)
        double bandAfter (const OnsetEnvelope& env, const std::vector<float>& v, double ph, double P)
        {
            const double fps = env.fps(), length = env.frameTime (env.size());
            const int n = env.size();
            double s = 0; int c = 0;
            for (double t = ph; t < length; t += P)
                for (int f = std::max (0, (int) (t * fps)); f < std::min (n, (int) ((t + 0.35 * P) * fps)); ++f) { s += v[(size_t) f]; ++c; }
            return c > 0 ? s / c : 0.0;
        }

        // Début de l'attaque de la grosse caisse, mesuré sur le morceau entier : l'énergie des graves est
        // repliée sur un temps (cases de 1 ms, des centaines de temps moyennés), et l'attaque est là où ce
        // profil moyen monte le plus vite (en log : le départ du coup, pas son sommet). Indépendant des pics
        // d'attaques (charleys, basse "pompée" par le sidechain) et des décalages de décodage.
        // Renvoie -1 si les graves ne marquent pas assez le temps (pas de grosse caisse nette).
        double kickAttack (const OnsetEnvelope& env, const std::vector<float>& band, double P, double around, double halfWidth, double* contrastOut = nullptr)
        {
            const int n = env.size();
            const int nb = std::max (64, (int) std::round (P * 1000.0));
            std::vector<double> sum ((size_t) nb, 0.0), cnt ((size_t) nb, 0.0);
            for (int f = 0; f < n; ++f)
            {
                double ph = std::fmod (env.frameTime (f + 0.5) / P, 1.0);
                if (ph < 0) ph += 1.0;
                const size_t b = (size_t) std::min (nb - 1, (int) (ph * nb));
                sum[b] += band[(size_t) f]; cnt[b] += 1.0;
            }
            // lissage circulaire (sigma 6 ms : un cycle de basse, sinon l'onde elle-même - identique à chaque
            // temps dans un morceau produit dans un DAW - reste dans la moyenne) des sommes et des comptes
            const int rad = 18;
            std::vector<double> L ((size_t) nb);
            for (int i = 0; i < nb; ++i)
            {
                double s2 = 0, c2 = 0;
                for (int j = -rad; j <= rad; ++j)
                {
                    const double w = std::exp (-0.5 * (j / 6.0) * (j / 6.0));
                    const size_t k = (size_t) ((i + j + nb) % nb);
                    s2 += w * sum[k]; c2 += w * cnt[k];
                }
                L[(size_t) i] = std::log (1e-12 + (c2 > 0 ? s2 / c2 : 0.0));
            }
            double lo = 1e30, hi = -1e30;
            for (auto v : L) { lo = std::min (lo, v); hi = std::max (hi, v); }
            if (contrastOut != nullptr) *contrastOut = hi - lo;
            if (hi - lo < 1.0) return -1.0;      // < ~4 dB entre le coup et le creux : pas de grosse caisse nette
            // amplitude moyenne : la montée la plus forte = le corps du coup (le log réagirait aux miettes d'avant)
            std::vector<double> A ((size_t) nb);
            for (int i = 0; i < nb; ++i) A[(size_t) i] = std::exp (0.5 * L[(size_t) i]);
            auto at = [&] (int i) { return A[(size_t) (((i % nb) + nb) % nb)]; };
            int best = -1; double bd = -1e30;
            for (int i = 0; i < nb; ++i)
            {
                const double pos = (i + 0.5) / nb * P;
                if (std::abs (std::remainder (pos - around, P)) > halfWidth) continue;
                const double d = at (i + 2) - at (i - 2);
                if (d > bd) { bd = d; best = i; }
            }
            if (best < 0 || bd <= 0) return -1.0;
            // pied de la montée : creux juste avant (40 ms), sommet juste après (40 ms) ; début = 15 % de la montée
            double base = 1e30, peak = -1e30; int baseAt = best;
            for (int j = 0; j <= 40; ++j) if (at (best - j) < base) { base = at (best - j); baseAt = best - j; }
            for (int j = 0; j <= 40; ++j) peak = std::max (peak, at (best + j));
            if (peak <= base * 1.4) return -1.0;    // montée trop faible : pas une attaque
            const double thr = base + 0.15 * (peak - base);
            int start = best;
            while (start > baseAt && at (start - 1) > thr) --start;
            double t = (start + 0.5) / nb * P - kickAttackLead;
            t = std::fmod (t, P);
            if (t < 0) t += P;
            return t;
        }

        // Début visible du coup : attaque des graves, puis, juste avant (≤ 30 ms), le départ du transitoire
        // sur tout le spectre (le "clic" de la grosse caisse précède son corps)
        double kickStart (const OnsetEnvelope& env, double P, double around, double halfWidth)
        {
            const double ka = kickAttack (env, env.eLow, P, around, halfWidth);
            if (ka < 0) return ka;
            const double kb = kickAttack (env, env.eMid, P, ka - 0.012, 0.018);
            if (kb >= 0 && std::remainder (kb - ka, P) <= 0.002) return kb;
            return ka;
        }

        // "Poids" d'une position de temps : graves et médiums (grosse caisse) juste après
        double beatScore (const OnsetEnvelope& env, double ph, double P)
        {
            return std::log (1e-12 + bandAfter (env, env.eLow, ph, P)) + std::log (1e-12 + bandAfter (env, env.eMid, ph, P))
                 + 0.5 * std::log (1e-12 + bandAfter (env, env.eHigh, ph, P));
        }

        // Temps, contretemps ou double-croche ? Les attaques les plus nettes ne sont pas toujours sur le temps
        // (charley ouvert, basse "rebond" sur le contretemps). Sur le temps, la grosse caisse fait peser
        // les graves et les médiums juste après l'attaque : on garde, parmi les pics d'attaques nets
        // aux 4 quarts du temps, celui qui a le plus d'énergie derrière lui.
        double beatOrOffbeat (const OnsetEnvelope& env, const std::vector<Onset>& pk, double P, double wsum, double t0, double sharp0)
        {
            auto score = [&] (double ph) { return beatScore (env, ph, P); };
            double bestT = t0, bestS = score (t0);
            for (int q = 1; q < 4; ++q)
            {
                const auto mq = modePhase (pk, P, 0.0, wsum, t0 + q * 0.25 * P, 0.12 * P);
                if (mq.sharp < 0.3 * sharp0) continue;
                double tq = std::fmod (mq.offset, P);
                if (tq < 0) tq += P;
                const double v = score (tq);
                if (v > bestS + 0.2) { bestS = v; bestT = tq; }
            }
            return bestT;
        }
    }

    //==============================================================================
    GridResult analyseGrid (const OnsetEnvelope& env)
    {
        GridResult res;
        const int n = env.size();
        const double fps = env.fps();
        if (n < (int) (fps * 10)) return res;
        const double length = env.frameTime (n);

        // ---- 1. tempos candidats : autocorrélation de l'enveloppe (décimée par 2, ~5,8 ms) ----
        const int n2 = n / 2;
        const double fps2 = fps / 2.0;
        std::vector<float> o ((size_t) n2);
        for (int i = 0; i < n2; ++i)
        {
            const size_t a = (size_t) (2 * i), b = a + 1;
            o[(size_t) i] = env.fLow[a] + env.fLow[b] + env.fAll[a] + env.fAll[b] + 0.5f * (env.fHigh[a] + env.fHigh[b]);
        }
        {
            // retire la moyenne locale (1 s)
            std::vector<double> cs ((size_t) n2 + 1, 0.0);
            for (int i = 0; i < n2; ++i) cs[(size_t) i + 1] = cs[(size_t) i] + o[(size_t) i];
            const int w = (int) fps2;
            for (int i = 0; i < n2; ++i)
            {
                const int a = std::max (0, i - w), b = std::min (n2, i + w + 1);
                o[(size_t) i] -= (float) ((cs[(size_t) b] - cs[(size_t) a]) / (b - a));
            }
        }
        const int maxLag = std::min (n2 - 1, (int) (8.0 * 60.0 / 55.0 * fps2) + 2);
        std::vector<double> ac ((size_t) maxLag + 1, 0.0);
        for (int L = 0; L <= maxLag; ++L)
        {
            double s = 0;
            const float* a = o.data();
            const float* b = o.data() + L;
            const int cnt = n2 - L;
            for (int i = 0; i < cnt; ++i) s += (double) a[i] * b[i];
            ac[(size_t) L] = s / std::max (1, cnt);
        }
        if (ac[0] <= 0) return res;
        auto aci = [&] (double lag) -> double
        {
            const int i0 = (int) lag;
            if (i0 < 0 || i0 + 1 > maxLag) return 0.0;
            const double fr = lag - i0;
            return (ac[(size_t) i0] * (1 - fr) + ac[(size_t) i0 + 1] * fr) / ac[0];
        };
        auto comb = [&] (double bpm)
        {
            const double L = 60.0 / bpm * fps2;
            return aci (L) + 0.5 * aci (2 * L) + 0.25 * aci (4 * L) + 0.15 * aci (8 * L);
        };
        // préférence d'octave : comme Rekordbox, entre deux octaves possibles on garde la plus lente si elles se valent
        auto prior = [] (double bpm) { const double x = std::log2 (bpm / 118.0) / 0.7; return std::exp (-0.5 * x * x); };
        std::vector<std::pair<double, double>> peaks;   // (score, bpm)
        {
            std::vector<double> sc;
            for (double b = 60.0; b <= 200.0; b += 0.05) sc.push_back (std::max (0.0, comb (b)) * prior (b));
            for (size_t i = 1; i + 1 < sc.size(); ++i)
                if (sc[i] > 0 && sc[i] >= sc[i - 1] && sc[i] > sc[i + 1]) peaks.push_back ({ sc[i], 60.0 + 0.05 * (double) i });
            std::sort (peaks.begin(), peaks.end(), [] (auto& a, auto& b) { return a.first > b.first; });
            if (peaks.size() > 5) peaks.resize (5);
        }
        if (peaks.empty()) return res;
        std::vector<double> cands;
        auto addCand = [&] (double b)
        {
            while (b < 75.0) b *= 2.0;
            while (b > 176.0) b *= 0.5;
            for (auto c : cands) if (std::abs (c / b - 1.0) < 0.003) return;
            cands.push_back (b);
        };
        for (auto& pk : peaks) for (double m : { 1.0, 2.0, 0.5, 1.5, 2.0 / 3.0 }) addCand (pk.second * m);

        // ---- 2. tempo précis : la grille qui tombe sur le plus d'attaques sur TOUT le morceau ----
        const auto pk = onsetPeaks (env);
        const double wsum = weightSum (pk);
        if (pk.size() < 16 || wsum <= 0) return res;
        auto score = [&] (double bpm) { return harmonicScore (pk, 60.0 / bpm, wsum); };
        auto sharp = [&] (double bpm) { return modePhase (pk, 60.0 / bpm, 0.0, wsum).sharp; };
        auto refine = [&] (double b0)
        {
            // 1) recherche large (±0,5 BPM) sur l'accord des harmoniques ; 2) finition sur la netteté du pic
            double best = b0, bc = -1;
            for (double b = b0 - 0.5; b <= b0 + 0.5; b += 0.01) { const double c = score (b); if (c > bc) { bc = c; best = b; } }
            double fine = best, fc = -1;
            for (double b = best - 0.015; b <= best + 0.015; b += 0.0005) { const double c = sharp (b); if (c > fc) { fc = c; fine = b; } }
            return std::make_pair (fine, bc);
        };
        double bpm = 0, bestQ = -1;
        for (auto b : cands)
        {
            const auto [bb, c] = refine (b);
            if (bb < 74.0 || bb > 177.0) continue;
            const double q = c * std::sqrt (prior (bb));
            if (q > bestQ) { bestQ = q; bpm = bb; }
        }
        if (bpm <= 0) return res;
        // tempo rond (128.00, 124.50) s'il colle aussi bien au morceau
        {
            // (morceaux produits dans un DAW : tempo rond ; ±0,1 BPM d'écart = 0,1 temps de dérive en 2 min)
            constexpr double rTol = 0.1, rRatio = 0.95;
            const double sb = sharp (bpm);
            double rb = 0, rs = -1;
            for (double r : { std::round (bpm), std::round (bpm * 2.0) / 2.0 })
                if (std::abs (r - bpm) < rTol) { const double v = sharp (r); if (v > rs) { rs = v; rb = r; } }
            if (rb > 0 && rs >= sb * rRatio) bpm = rb;
        }
        const double P = 60.0 / bpm;

        // ---- 3. phase : le pic des attaques (grosse caisse) ----
        const auto md = modePhase (pk, P, 0.0, wsum);
        double t0 = std::fmod (md.offset, P);
        if (t0 < 0) t0 += P;
        t0 = beatOrOffbeat (env, pk, P, wsum, t0, md.sharp);
        // position exacte : début de la grosse caisse (profil moyen des graves), à ±60 ms du temps trouvé
        if (const double ka = kickStart (env, P, t0, 0.060); ka >= 0) t0 = ka;
        const double bestC = std::abs (phasor (pk, P)) / wsum;
        res.confidence = (float) juce::jlimit (0.0, 1.0, bestC * 1.6);
        if (const auto f = fitPhase (pk, P, t0, length); f.ok) res.jitterMs = (float) (f.resid * P / twoPi * 1000.0);

        // ---- 4. temps 1 de la mesure ----
        const int nb = (int) ((length - t0) / P);
        int bar = 0;
        if (nb >= 16)
        {
            std::vector<std::array<double, 3>> be ((size_t) nb);
            for (int i = 0; i < nb; ++i)
            {
                const int a = (int) ((t0 + i * P) * fps), b = std::min (n, (int) ((t0 + (i + 1) * P) * fps));
                double s0 = 0, s1 = 0, s2 = 0; int c = 0;
                for (int f = std::max (0, a); f < b; ++f) { s0 += env.eLow[(size_t) f]; s1 += env.eMid[(size_t) f]; s2 += env.eHigh[(size_t) f]; ++c; }
                c = std::max (1, c);
                be[(size_t) i] = { std::log (1e-9 + s0 / c), std::log (1e-9 + s1 / c), std::log (1e-9 + s2 / c) };
            }
            // nouveauté : changement par rapport à la mesure précédente (élément qui arrive ou qui part)
            std::array<double, 4> sc {};
            for (int i = 4; i < nb; ++i)
            {
                double nov = 0;
                for (int k = 0; k < 3; ++k)
                {
                    double prev = 0;
                    for (int j = 1; j <= 4; ++j) prev += be[(size_t) (i - j)][(size_t) k];
                    nov += std::abs (be[(size_t) i][(size_t) k] - prev / 4.0);
                }
                sc[(size_t) (i % 4)] += nov * nov;
            }
            // le premier temps vraiment joué commence presque toujours une mesure
            {
                std::vector<double> tot ((size_t) nb);
                for (int i = 0; i < nb; ++i) tot[(size_t) i] = be[(size_t) i][1];
                std::vector<double> s (tot);
                std::nth_element (s.begin(), s.begin() + (std::ptrdiff_t) (s.size() / 2), s.end());
                const double medE = s[s.size() / 2];
                int first = -1;
                for (int i = 0; i < nb; ++i) if (tot[(size_t) i] > medE - 2.3) { first = i; break; }   // > ~10 % de l'énergie médiane
                const double sum = sc[0] + sc[1] + sc[2] + sc[3];
                if (first >= 0 && sum > 0) sc[(size_t) (first % 4)] += 0.2 * sum;
            }
            for (int k = 1; k < 4; ++k) if (sc[(size_t) k] > sc[(size_t) bar]) bar = k;
        }
        res.bpm = bpm;
        res.firstBeat = t0 + bar * P;
        return res;
    }

    GridResult mergeGrid (const OnsetEnvelope& env, const GridResult& ours, double importedBpm, double importedFirst)
    {
        if (importedBpm <= 0) return ours;
        GridResult r;
        r.bpm = importedBpm; r.firstBeat = importedFirst;
        r.confidence = ours.confidence; r.jitterMs = ours.jitterMs;
        const auto pk = onsetPeaks (env);
        const double wsum = weightSum (pk);
        if (pk.size() < 16 || wsum <= 0) return r;

        // tempo : Rekordbox, sauf tempo voisin nettement moins net que le nôtre
        if (ours.bpm > 0)
        {
            const double q = ours.bpm / importedBpm;
            bool related = false;
            for (double m : { 2.0, 0.5, 1.5, 2.0 / 3.0, 4.0 / 3.0, 0.75 }) if (std::abs (q / m - 1.0) < 0.01) related = true;
            if (! related && std::abs (ours.bpm - importedBpm) > 0.005)
            {
                const double so = modePhase (pk, 60.0 / ours.bpm, 0.0, wsum).sharp;
                const double si = modePhase (pk, 60.0 / importedBpm, 0.0, wsum).sharp;
                if (so > 1.15 * si)
                {
                    r.bpm = ours.bpm;
                    const double P = 60.0 / r.bpm;
                    const double d = std::remainder (ours.firstBeat - importedFirst, P);
                    if (std::abs (d) < 0.25 * P)
                    {
                        // notre grille, temps 1 au plus près de celui de Rekordbox
                        r.firstBeat = importedFirst + d;
                        return r;
                    }
                    // nos temps tombent entre ceux de Rekordbox : on garde ses temps, au nouveau tempo
                }
            }
        }
        // temps : le début de la grosse caisse le plus proche de la grille importée (à ±75 ms au plus : le décalage
        // de Rekordbox varie d'un MP3 à l'autre, de 0 à 50 ms et plus)
        const double P = 60.0 / r.bpm;
        {
            const double win = std::min (0.25 * P, 0.075);
            const bool sameTempo = ours.bpm > 0 && std::abs (ours.bpm - r.bpm) < 0.005;
            const double ka = kickStart (env, P, importedFirst, win);
            const double ref = ka >= 0 ? ka : importedFirst;
            double ph = ka;
            // pas d'attaque nette mais notre analyse tombe au même endroit : on la prend
            if (ph < 0 && sameTempo && std::abs (std::remainder (ours.firstBeat - importedFirst, P)) <= 0.050)
                ph = ours.firstBeat;
            // Rekordbox sur le contretemps (notre grille à un demi-temps de la sienne) : on garde la position où
            // la grosse caisse pèse le plus, celle de Rekordbox sauf écart net. Les écarts d'un quart de temps
            // (rythmes syncopés) ne sont pas tranchables ainsi : on garde Rekordbox.
            if (sameTempo && std::abs (std::remainder (ours.firstBeat - ref, P)) > 0.36 * P
                && beatScore (env, ours.firstBeat, P) > beatScore (env, ref, P) + 0.2)
                ph = ours.firstBeat;
            if (ph >= 0)
            {
                r.firstBeat = importedFirst + std::remainder (ph - importedFirst, P);
                return r;
            }
        }
        // sans grosse caisse nette : l'attaque la plus proche (±30 ms)
        const auto all = modePhase (pk, P, 0.0, wsum);
        const auto m = modePhase (pk, P, 0.0, wsum, importedFirst, 0.030);
        const double d = std::remainder (m.offset - importedFirst, P);
        if (std::abs (d) <= 0.030 && m.sharp >= 0.4 * all.sharp) r.firstBeat = importedFirst + d;
        return r;
    }

    double decoderOffsetSec (const juce::File& f, double sampleRate)
    {
        // constant à 44,1 et 48 kHz (médianes 26,6 / 26,2 ms sur la collection) : retard du décodeur de Rekordbox
        juce::ignoreUnused (sampleRate);
        return f.hasFileExtension ("mp3") ? 0.0261 : 0.0;
    }

    GridResult analyseGrid (const float* mono, int numSamples, double sampleRate, OnsetEnvelope* envOut)
    {
        OnsetEnvelope local;
        auto& env = envOut != nullptr ? *envOut : local;
        env.prepare (sampleRate);
        env.push (mono, numSamples);
        env.finish();
        return analyseGrid (env);
    }

    double kickAttackTime (const OnsetEnvelope& env, double bpm, double around, double halfWidth)
    {
        return bpm > 0 && env.size() > 100 ? kickStart (env, 60.0 / bpm, around, halfWidth) : -1.0;
    }

    std::vector<SegmentCheck> checkGridSegments (const OnsetEnvelope& env, double bpm, double firstBeat, double segSeconds)
    {
        std::vector<SegmentCheck> out;
        if (bpm <= 0 || env.size() < 100) return out;
        const double P = 60.0 / bpm;
        const auto pk = onsetPeaks (env);
        const double length = env.frameTime (env.size());
        for (double a = 0; a + 0.5 * segSeconds < length; a += segSeconds)
        {
            std::vector<Onset> part;
            for (auto& p : pk) if (p.t >= a && p.t < a + segSeconds) part.push_back (p);
            const double ws = weightSum (part);
            SegmentCheck sc; sc.start = a;
            if (part.size() >= 8 && ws > 0)
            {
                const auto m = modePhase (part, P, firstBeat, ws);
                sc.offsetMs = m.offset * 1000.0;
                sc.strength = (float) m.sharp;
            }
            out.push_back (sc);
        }
        return out;
    }

    GridCheck checkGrid (const OnsetEnvelope& env, double bpm, double firstBeat)
    {
        GridCheck c;
        if (bpm <= 0 || env.size() < 100) return c;
        const double P = 60.0 / bpm;
        const auto pk = onsetPeaks (env);
        const double ws = weightSum (pk);
        if (pk.size() < 16 || ws <= 0) return c;
        const double length = env.frameTime (env.size());
        const double toMs = P / twoPi * 1000.0;
        const auto f = fitPhase (pk, P, firstBeat, length);
        const cd z = phasor (pk, P, firstBeat);
        c.offsetMs = modePhase (pk, P, firstBeat, ws).offset * 1000.0;   // > 0 : la grosse caisse arrive après la grille
        c.strength = (float) (std::abs (z) / ws);
        if (f.ok) { c.spreadMs = f.resid * toMs; c.driftMs = -f.slope * length * toMs; }
        return c;
    }
}

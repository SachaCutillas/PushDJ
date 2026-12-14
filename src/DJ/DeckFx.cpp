#include "DeckFx.h"

namespace pushdj
{
    const std::array<PadFxSlot, 8>& padFxBank (int bank)
    {
        static const std::array<PadFxSlot, 8> fx1 { {
            { PadFxType::Roll, 1.0 / 16, "ROLL 1/16" }, { PadFxType::Roll, 1.0 / 8, "ROLL 1/8" },
            { PadFxType::Roll, 1.0 / 4, "ROLL 1/4" },   { PadFxType::Roll, 1.0 / 2, "ROLL 1/2" },
            { PadFxType::Echo, 0.5, "ECHO 1/2" },       { PadFxType::Echo, 0.75, "ECHO 3/4" },
            { PadFxType::Echo, 1.0, "ECHO 1" },         { PadFxType::Reverb, 1.0, "REVERB" } } };
        static const std::array<PadFxSlot, 8> fx2 { {
            { PadFxType::Trans, 1.0 / 8, "TRANS 1/8" }, { PadFxType::Trans, 1.0 / 4, "TRANS 1/4" },
            { PadFxType::LowPass, 2.0, "LPF" },         { PadFxType::HighPass, 2.0, "HPF" },
            { PadFxType::Crush, 1.0, "CRUSH" },         { PadFxType::Noise, 4.0, "NOISE" },
            { PadFxType::Brake, 1.0, "BRAKE" },         { PadFxType::Backspin, 4.0, "BACKSPIN" } } };
        return bank == 0 ? fx1 : fx2;
    }

    juce::String colorFxName (ColorFxType t)
    {
        switch (t)
        {
            case ColorFxType::Filter:  return "FILTER";
            case ColorFxType::Space:   return "SPACE";
            case ColorFxType::DubEcho: return "DUB ECHO";
            case ColorFxType::Sweep:   return "SWEEP";
            case ColorFxType::Noise:   return "NOISE";
            case ColorFxType::Crush:   return "CRUSH";
            default: break;
        }
        return {};
    }

    void DeckEffects::prepare (double sr)
    {
        rate = sr;
        padDelay.setSize (2, (int) (sr * 4.5)); dubDelay.setSize (2, (int) (sr * 4.5));
        tmp.setSize (2, 8192);
        padVerb.setSampleRate (sr); spaceVerb.setSampleRate (sr);
        reset();
    }

    void DeckEffects::reset()
    {
        padDelay.clear(); dubDelay.clear();
        padW = dubW = 0;
        padVerb.reset(); spaceVerb.reset();
        std::memset (svfP, 0, sizeof (svfP)); std::memset (svfC, 0, sizeof (svfC)); std::memset (svfD, 0, sizeof (svfD));
        heldTime = 0; padTail = false; gateEnv = 1.0f;
    }

    void DeckEffects::svf (float& x, float (&s)[2], float fc, float k, double rate, int mode)
    {
        const float g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, (float) rate * 0.45f, fc) / (float) rate);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - s[1], v1 = a1 * s[0] + a2 * v3, v2 = s[1] + a2 * s[0] + a3 * v3;
        s[0] = 2 * v1 - s[0]; s[1] = 2 * v2 - s[1];
        x = mode == 0 ? v2 : mode == 1 ? x - k * v1 - v2 : v1;
    }

    void DeckEffects::processPadFx (float* L, float* R, int n, PadFxType type, double beats, bool held, double beatSec, double beatPos)
    {
        if (held) { if (type != lastType) { heldTime = 0; lastType = type; } heldTime += n / rate; }
        else heldTime = 0;
        if (held && (type == PadFxType::Echo || type == PadFxType::Reverb)) padTail = true;

        // ---- écho : la queue continue après relâchement ----
        const bool echo = (held && type == PadFxType::Echo) || (padTail && lastType == PadFxType::Echo);
        if (echo)
        {
            const int len = padDelay.getNumSamples();
            const int d = juce::jlimit (1, len - 1, (int) (beats * beatSec * rate));
            float* dl = padDelay.getWritePointer (0); float* dr = padDelay.getWritePointer (1);
            float tailE = 0;
            for (int i = 0; i < n; ++i)
            {
                const int rp = (padW - d + len) % len;
                const float yl = dl[rp], yr = dr[rp];
                dl[padW] = (held ? L[i] : 0.0f) + yl * 0.6f;
                dr[padW] = (held ? R[i] : 0.0f) + yr * 0.6f;
                L[i] += yl * 0.85f; R[i] += yr * 0.85f;
                tailE = std::max (tailE, std::abs (yl));
                padW = (padW + 1) % len;
            }
            if (! held && tailE < 1e-4f) { padTail = false; padDelay.clear(); }
        }

        // ---- réverbe ----
        const bool verb = (held && type == PadFxType::Reverb) || (padTail && lastType == PadFxType::Reverb);
        if (verb && n <= tmp.getNumSamples())
        {
            juce::Reverb::Parameters p;
            p.roomSize = 0.9f; p.damping = 0.3f; p.wetLevel = 1.0f; p.dryLevel = 0.0f; p.width = 1.0f;
            padVerb.setParameters (p);
            float* tl = tmp.getWritePointer (0); float* tr = tmp.getWritePointer (1);
            float e = 0;
            for (int i = 0; i < n; ++i) { tl[i] = held ? L[i] : 0.0f; tr[i] = held ? R[i] : 0.0f; }
            padVerb.processStereo (tl, tr, n);
            for (int i = 0; i < n; ++i) { L[i] = L[i] * (held ? 0.7f : 1.0f) + tl[i] * 0.8f; R[i] = R[i] * (held ? 0.7f : 1.0f) + tr[i] * 0.8f; e = std::max (e, std::abs (tl[i])); }
            if (! held && e < 1e-4f) padTail = false;
        }

        if (! held) return;
        switch (type)
        {
            case PadFxType::Trans:
                for (int i = 0; i < n; ++i)
                {
                    const double ph = std::fmod (std::max (0.0, beatPos + i / (beatSec * rate)) / beats, 1.0);
                    const float target = ph < 0.5 ? 1.0f : 0.0f;
                    gateEnv += (target - gateEnv) * 0.08f;
                    L[i] *= gateEnv; R[i] *= gateEnv;
                }
                break;
            case PadFxType::LowPass:
            case PadFxType::HighPass:
            {
                // balayage sur `beats` temps
                const float prog = (float) juce::jlimit (0.0, 1.0, heldTime / std::max (0.05, beats * beatSec));
                const bool lp = type == PadFxType::LowPass;
                const float fc = lp ? 18000.0f * std::pow (2.0f, -prog * 6.0f) : 30.0f * std::pow (2.0f, prog * 6.5f);
                for (int i = 0; i < n; ++i) { svf (L[i], svfP[0], fc, 0.5f, rate, lp ? 0 : 1); svf (R[i], svfP[1], fc, 0.5f, rate, lp ? 0 : 1); }
                break;
            }
            case PadFxType::Crush:
                for (int i = 0; i < n; ++i)
                {
                    if (crushCount++ % 8 == 0) { crushHold[0] = std::round (L[i] * 24.0f) / 24.0f; crushHold[1] = std::round (R[i] * 24.0f) / 24.0f; }
                    L[i] = crushHold[0]; R[i] = crushHold[1];
                }
                break;
            case PadFxType::Noise:
            {
                const float prog = (float) juce::jlimit (0.0, 1.0, heldTime / std::max (0.05, beats * beatSec));
                const float fc = 400.0f * std::pow (2.0f, prog * 5.0f);
                for (int i = 0; i < n; ++i)
                {
                    float nz = rng.nextFloat() * 2.0f - 1.0f;
                    float s[2] = { svfN[0], svfN[1] };
                    svf (nz, s, fc, 0.7f, rate, 1);
                    svfN[0] = s[0]; svfN[1] = s[1];
                    L[i] += nz * 0.25f * (0.3f + prog); R[i] += nz * 0.25f * (0.3f + prog);
                }
                break;
            }
            default: break;
        }
    }

    void DeckEffects::processColorFx (float* L, float* R, int n, ColorFxType type, float amt, double beatSec)
    {
        const float a = std::abs (amt);
        const bool active = a > 0.03f;
        switch (type)
        {
            case ColorFxType::Space:
            {
                if (n > tmp.getNumSamples()) return;
                juce::Reverb::Parameters p;
                p.roomSize = 0.92f; p.damping = 0.25f; p.wetLevel = 1.0f; p.dryLevel = 0.0f; p.width = 1.0f;
                spaceVerb.setParameters (p);
                float* tl = tmp.getWritePointer (0); float* tr = tmp.getWritePointer (1);
                for (int i = 0; i < n; ++i)
                {
                    float l = active ? L[i] * a : 0.0f, r = active ? R[i] * a : 0.0f;
                    // gauche : réverbe sombre, droite : réverbe aérienne
                    svf (l, svfC[0], amt < 0 ? 1500.0f : 900.0f, 0.7f, rate, amt < 0 ? 0 : 1);
                    svf (r, svfC[1], amt < 0 ? 1500.0f : 900.0f, 0.7f, rate, amt < 0 ? 0 : 1);
                    tl[i] = l; tr[i] = r;
                }
                spaceVerb.processStereo (tl, tr, n);
                for (int i = 0; i < n; ++i) { L[i] += tl[i] * 1.2f; R[i] += tr[i] * 1.2f; }
                break;
            }
            case ColorFxType::DubEcho:
            {
                const int len = dubDelay.getNumSamples();
                const int d = juce::jlimit (1, len - 1, (int) (0.75 * beatSec * rate));
                float* dl = dubDelay.getWritePointer (0); float* dr = dubDelay.getWritePointer (1);
                for (int i = 0; i < n; ++i)
                {
                    const int rp = (dubW - d + len) % len;
                    float yl = dl[rp], yr = dr[rp];
                    // retour filtré (passe-bas à gauche, passe-haut à droite du bouton)
                    svf (yl, svfD[0], amt < 0 ? 1200.0f : 700.0f, 0.8f, rate, amt < 0 ? 0 : 1);
                    svf (yr, svfD[1], amt < 0 ? 1200.0f : 700.0f, 0.8f, rate, amt < 0 ? 0 : 1);
                    dl[dubW] = (active ? L[i] * a : 0.0f) + yl * 0.68f;
                    dr[dubW] = (active ? R[i] * a : 0.0f) + yr * 0.68f;
                    L[i] += yl; R[i] += yr;
                    dubW = (dubW + 1) % len;
                }
                break;
            }
            case ColorFxType::Sweep:
            {
                if (! active) return;
                if (amt < 0)
                {
                    // gate rythmique (1/16) de plus en plus serré
                    const double period = beatSec * rate / 4.0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double ph = std::fmod ((double) (crushCount++), period) / period;
                        const float g = ph < 1.0 - a * 0.85 ? 1.0f : 0.0f;
                        gateEnv += (g - gateEnv) * 0.1f;
                        L[i] *= gateEnv; R[i] *= gateEnv;
                    }
                }
                else
                {
                    const float fc = 300.0f * std::pow (2.0f, a * 5.0f);
                    for (int i = 0; i < n; ++i)
                    {
                        float l = L[i], r = R[i];
                        svf (l, svfC[0], fc, 0.35f, rate, 2); svf (r, svfC[1], fc, 0.35f, rate, 2);
                        L[i] = L[i] * (1 - a) + l * a * 1.6f; R[i] = R[i] * (1 - a) + r * a * 1.6f;
                    }
                }
                break;
            }
            case ColorFxType::Noise:
            {
                if (! active) return;
                const float fc = amt < 0 ? 8000.0f * std::pow (2.0f, -a * 5.0f) : 200.0f * std::pow (2.0f, a * 6.0f);
                for (int i = 0; i < n; ++i)
                {
                    float nz = rng.nextFloat() * 2.0f - 1.0f;
                    float s[2] = { svfN[0], svfN[1] };
                    svf (nz, s, fc, 0.8f, rate, amt < 0 ? 0 : 1);
                    svfN[0] = s[0]; svfN[1] = s[1];
                    float l = L[i], r = R[i];
                    svf (l, svfC[0], fc, 0.7f, rate, amt < 0 ? 0 : 1); svf (r, svfC[1], fc, 0.7f, rate, amt < 0 ? 0 : 1);
                    L[i] = l + nz * a * 0.3f; R[i] = r + nz * a * 0.3f;
                }
                break;
            }
            case ColorFxType::Crush:
            {
                if (! active) return;
                const float levels = std::pow (2.0f, 12.0f - a * 9.0f);
                const int hold = 1 + (int) (a * (amt < 0 ? 24 : 6));
                for (int i = 0; i < n; ++i)
                {
                    if (crushCount++ % hold == 0) { crushHold[0] = std::round (L[i] * levels) / levels; crushHold[1] = std::round (R[i] * levels) / levels; }
                    L[i] = L[i] * (1 - a) + crushHold[0] * a; R[i] = R[i] * (1 - a) + crushHold[1] * a;
                }
                break;
            }
            default: break;
        }
    }
}

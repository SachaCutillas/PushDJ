#pragma once
#include "../Core/Common.h"

namespace pushdj
{
    //==============================================================================
    // PAD FX (maintenus sous le doigt, comme les modes PAD FX1 / PAD FX2 du DDJ-400 dans Rekordbox)
    enum class PadFxType { None = 0, Roll, Echo, Reverb, Trans, LowPass, HighPass, Crush, Noise, Brake, Backspin };
    struct PadFxSlot { PadFxType type; double beats; const char* name; };
    // Banques de 8 pads
    const std::array<PadFxSlot, 8>& padFxBank (int bank);   // 0 = PAD FX1, 1 = PAD FX2
    inline bool padFxIsPositional (PadFxType t) { return t == PadFxType::Roll || t == PadFxType::Brake || t == PadFxType::Backspin; }

    //==============================================================================
    // SOUND COLOR FX (bouton CFX de chaque voie)
    enum class ColorFxType { Filter = 0, Space, DubEcho, Sweep, Noise, Crush, NumTypes };
    juce::String colorFxName (ColorFxType);

    //==============================================================================
    // Effets d'une voie (thread audio)
    class DeckEffects
    {
    public:
        void prepare (double sampleRate);
        // beatSec : durée d'un temps entendu ; beatPos : position en temps (pour TRANS synchronisé)
        void processPadFx (float* L, float* R, int n, PadFxType type, double beats, bool held, double beatSec, double beatPos);
        // amount -1..1 (0 = neutre). Le type Filter est traité par la voie elle-même.
        void processColorFx (float* L, float* R, int n, ColorFxType type, float amount, double beatSec);
        void reset();

    private:
        double rate = 44100.0;
        // délai stéréo (écho pad) + délai dub (CFX)
        juce::AudioBuffer<float> padDelay, dubDelay;
        int padW = 0, dubW = 0;
        juce::Reverb padVerb, spaceVerb;
        juce::AudioBuffer<float> tmp;
        float svfP[2][2] {}, svfC[2][2] {}, svfN[2] {}, svfD[2][2] {};
        float crushHold[2] {}; int crushCount = 0;
        double heldTime = 0;               // secondes depuis l'appui (balayages)
        PadFxType lastType = PadFxType::None;
        bool padTail = false;
        juce::Random rng;
        float gateEnv = 1.0f;
        static void svf (float& x, float (&s)[2], float fc, float k, double rate, int mode);   // 0 LP, 1 HP, 2 BP
    };
}

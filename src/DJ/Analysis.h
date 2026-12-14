#pragma once
#include "../Core/Common.h"

namespace pushdj
{
    //==============================================================================
    // Tonalités : 0..11 = majeur (C..B), 12..23 = mineur (Cm..Bm), -1 = inconnue
    namespace Keys
    {
        juce::String name (int key);              // "Am", "F#", "C#m"
        juce::String camelot (int key);           // "8A", "11B"
        int camelotNumber (int key);              // 1..12
        bool isMinor (int key);
        juce::Colour colour (int key);            // roue Camelot (comme Mixed In Key / Rekordbox)
        int transpose (int key, int semitones);
        // 0 = même tonalité, 1 = voisine (±1 ou relative), 2 = ±2 / diagonale (énergie), 3 = incompatible
        int compatibility (int a, int b);
        // Décalage en demi-tons (-6..+6) à appliquer à `key` pour tomber sur une tonalité compatible avec `target`
        int syncShift (int key, int target);
        // Écart en demi-tons (-5..+6, octaves repliées) à appliquer à `key` pour être dans la même tonalité que
        // `target` (ou sa relative : même numéro Camelot)
        int semitoneDiff (int key, int target);
        int fromCamelot (const juce::String& s);
    }

    //==============================================================================
    int detectKey (const float* mono, int numSamples, double sampleRate);

    // Loudness intégrée (approximation EBU R128 / LUFS, pondération K, double fenêtrage)
    float measureLoudness (const float* L, const float* R, int numSamples, double sampleRate);

    // Énergie perçue 1..10 (loudness, densité d'attaques, tempo, part de graves)
    int measureEnergy (const float* mono, int numSamples, double sampleRate, float lufs, double bpm);

    //==============================================================================
    // Analyse de phrases (comme le "Phrase analysis" de Rekordbox)
    enum class PhraseType { Intro, Up, Chorus, Down, Outro };
    struct Phrase { double start = 0; double end = 0; PhraseType type = PhraseType::Intro; };
    juce::String phraseName (PhraseType);
    juce::Colour phraseColour (PhraseType);

    // À partir de l'énergie par temps (graves / total), du BPM et du premier temps
    std::vector<Phrase> detectPhrases (const std::vector<float>& lowPerBeat, const std::vector<float>& totalPerBeat,
                                       double firstBeat, double beatSeconds, double lengthSeconds);

    // Cible de l'auto-gain (LUFS)
    constexpr float autoGainTarget = -10.0f;
}

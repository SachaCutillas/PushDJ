#pragma once
#include "../Core/Common.h"

namespace pushdj
{
    //==============================================================================
    // Analyse de grille rythmique (BPM + position des temps + temps 1 de la mesure)
    //
    // 1. Enveloppe d'attaques à haute résolution (~2,9 ms), en 3 bandes : graves (grosse caisse),
    //    tout le spectre, aigus (charleys).
    // 2. Tempo approché : autocorrélation de l'enveloppe sur tout le morceau, peigne de multiples
    //    (1, 2, 4, 8 temps) et préférence pour la plage DJ (octave la plus probable).
    // 3. Tempo précis + phase : suivi de phase fenêtre par fenêtre sur la grosse caisse et
    //    régression linéaire sur tout le morceau -> BPM au millième et temps calés à ~1 ms.
    // 4. Temps 1 : là où le morceau change (nouvel élément, break, retour du kick) + début du morceau.
    //==============================================================================
    class OnsetEnvelope
    {
    public:
        void prepare (double sampleRate);
        void push (const float* mono, int n);       // en continu (lecture par blocs)
        void finish();                              // calcule les flux d'attaques

        double fps() const          { return sr / hop; }
        double frameTime (double f) const { return f * hop / sr; }
        int size() const            { return (int) fLow.size(); }

        std::vector<float> eLow, eMid, eHigh;       // énergie par trame (graves / médiums / aigus)
        std::vector<float> fLow, fAll, fHigh;       // flux d'attaques (> 0)

    private:
        double sr = 44100.0;
        int hop = 128, inHop = 0;
        double aLow = 0, aMid = 0, aHigh = 0;
        juce::dsp::IIR::Filter<float> lp1, lp2, hp1, hp2;
    };

    struct GridResult
    {
        double bpm = 0;
        double firstBeat = 0;       // premier temps 1 (début de mesure), dans la première mesure
        float confidence = 0;       // 0..1 : régularité de la grosse caisse sur la grille
        float jitterMs = 0;         // écart type des temps mesurés autour de la grille
    };

    GridResult analyseGrid (const OnsetEnvelope& env);

    // Décalage moyen (ms) des attaques mesurées par rapport à une grille donnée (> 0 : la musique est en retard
    // sur la grille), avec la dispersion d'une fenêtre à l'autre. Sert à vérifier une grille importée.
    struct GridCheck { double offsetMs = 0, spreadMs = 0, driftMs = 0; float strength = 0; };
    GridCheck checkGrid (const OnsetEnvelope& env, double bpm, double firstBeat);
    // Début de la grosse caisse (s, modulo le temps) le plus proche de `around` (à ±halfWidth), mesuré sur le
    // profil moyen des graves ; -1 si le morceau n'a pas de grosse caisse nette
    double kickAttackTime (const OnsetEnvelope& env, double bpm, double around, double halfWidth);

    // Même contrôle tranche par tranche (secondes) : où la grille décroche-t-elle ?
    struct SegmentCheck { double start = 0, offsetMs = 0; float strength = 0; };
    std::vector<SegmentCheck> checkGridSegments (const OnsetEnvelope& env, double bpm, double firstBeat, double segSeconds);

    // Grille importée (Rekordbox) + notre analyse -> grille finale.
    //  - BPM : celui de Rekordbox (octave choisie par le DJ), sauf s'il colle nettement moins bien au morceau
    //    que le nôtre (tempo voisin mais faux) ;
    //  - temps : calés sur l'attaque de la grosse caisse mesurée la plus proche (à ±30 ms) de la grille
    //    importée ; au-delà (contretemps, morceau ambigu) on garde la grille importée ;
    //  - temps 1 : celui de Rekordbox.
    // importedFirst doit déjà être recalé sur notre décodage (voir decoderOffsetSec).
    GridResult mergeGrid (const OnsetEnvelope& env, const GridResult& ours, double importedBpm, double importedFirst);

    // Décalage entre la ligne de temps de Rekordbox et notre décodage : dans les MP3, la grille et les cues
    // de Rekordbox tombent 26 ms plus tard que l'audio décodé par macOS (mesuré sur 300 morceaux, 44,1 et 48 kHz).
    double decoderOffsetSec (const juce::File& f, double sampleRate);

    // Analyse complète d'un signal mono en mémoire
    GridResult analyseGrid (const float* mono, int numSamples, double sampleRate, OnsetEnvelope* envOut = nullptr);

    // Version de l'algorithme : une grille analysée avec une version plus ancienne est recalculée.
    constexpr int gridAnalysisVersion = 5;
}

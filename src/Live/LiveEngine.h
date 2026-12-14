#pragma once
#include "../DJ/DJEngine.h"

namespace pushdj
{
    //==============================================================================
    // Voie LIVE du mixer DJ : 4 decks de stems (drums, basse, voix, synthés) en SYNC sur l'horloge maître.
    // Un pad lance une section d'un stem à la mesure suivante : le stem saute au début de la section et y boucle,
    // au tempo du set (Master Tempo) et dans sa tonalité (keyShift). Les sauts, départs et arrêts sont fondus
    // comme sur les decks (aucun clic).
    class LiveEngine
    {
    public:
        static constexpr int numStems = 4;
        LiveEngine();
        ~LiveEngine();

        Deck& stem (int s) { return *decks[(size_t) juce::jlimit (0, numStems - 1, s)]; }

        // ---- thread UI / MIDI ----
        void setTracks (const std::array<Track::Ptr, numStems>& tracks, float autoGainDb);
        // lance la section (clip = index de colonne pour l'affichage) ; now = tout de suite (calé dans la mesure)
        void launch (int stem, int clip, double startSec, double lenSec, bool now);
        void stop (int stem, bool now);
        void stopAll (bool now);
        int playingClip (int s) const { return playing[(size_t) s].load(); }
        int queuedClip (int s) const { return queued[(size_t) s].load(); }     // -1 rien, -2 arrêt demandé
        bool anyPlaying() const;
        double loopProgress (int s) const;                                     // 0..1 dans la boucle en cours

        // ---- mode VOIX : chops de la voix (2 voix qui se relaient : un nouveau chop coupe le précédent en fondu) ----
        // quantBeats : départ sur la grille de l'horloge (0.25 = double-croche ; 0 = tout de suite).
        // pitch : demi-tons en plus du suivi de tonalité (chop au clavier). gate : s'arrête au relâchement.
        void voxTrigger (int id, double startSec, double lenSec, double quantBeats, int pitch, bool gate);
        void voxRelease (int id);
        void voxStop();
        int voxPlaying() const { return voxPlayingId.load(); }                 // id du chop en cours (-1 : aucun)
        int voxQueued() const { return voxQueuedId.load(); }                   // id du chop qui attend la grille

        std::atomic<float> fader { 0.8f };          // volume de la voie LIVE
        std::atomic<float> filter { 0.0f };         // -1 passe-bas .. +1 passe-haut
        std::atomic<int> side { 0 };                // crossfader : 0 thru, 1 A, 2 B
        std::atomic<bool> pfl { false };            // au casque
        std::atomic<bool> cueOnly { false };        // au casque SEULEMENT (hors salle)
        std::atomic<int> keyShift { 0 };            // demi-tons (suivre la tonalité du set)
        std::atomic<float> meter { 0.0f };

        // ---- thread audio ----
        void prepare (double sampleRate, int maxBlock);
        void render (int n, double bpm, double clockBeats);
        const float* left() const { return out.getReadPointer (0); }
        const float* right() const { return out.getReadPointer (1); }

    private:
        std::array<std::unique_ptr<Deck>, numStems> decks;
        std::array<std::atomic<int>, numStems> playing, queued;
        struct Cmd { int type = 0; int clip = -1; double start = 0, len = 0; bool now = false; };   // type : 1 lancer, 2 arrêter
        std::array<Cmd, numStems> cmds;
        std::array<double, numStems> targetBeat {};            // mesure de départ (thread audio)
        std::array<bool, numStems> waiting {};
        std::array<Cmd, numStems> active;                       // commande en attente de sa mesure (thread audio)
        juce::SpinLock cmdLock;
        juce::AudioBuffer<float> out, tmp;
        std::array<djdsp::GainRamp, numStems> ramps;
        // voix de chops (thread audio, sauf la file de commandes)
        static constexpr int numVox = 2;
        struct VoxCmd { int type = 0; int id = -1; double start = 0, len = 0, quant = 0; int pitch = 0; bool gate = false; };   // 1 jouer, 2 relâcher, 3 stop
        std::array<VoxCmd, 32> voxFifoBuf;
        juce::AbstractFifo voxFifo { 32 };
        juce::SpinLock voxLock;
        std::array<std::unique_ptr<Deck>, numVox> vox;
        struct VoxVoice { int id = -1; double end = 0, phaseOff = 0; float gain = 0, target = 0; bool releasing = false, gate = false; };
        std::array<VoxVoice, numVox> voice;
        VoxCmd voxPending;                  // déclenchement qui attend la grille
        bool voxWaiting = false, voxReleasedEarly = false;
        double voxTarget = 0;
        int voxNext = 0;
        std::array<int, numVox> voxPitch {};
        std::atomic<int> voxPlayingId { -1 }, voxQueuedId { -1 };
        void voxPush (const VoxCmd& c);
        void voxStart (const VoxCmd& c, double clockBeats, double bpm);
        void voxRenderAll (int n, double bpm, double clockBeats, double masterPhase, int ks, float* oL, float* oR);
        djdsp::SweepFilter sweep;
        double rate = 44100.0;
    };
}

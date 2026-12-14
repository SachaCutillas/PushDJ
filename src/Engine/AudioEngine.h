#pragma once
#include "../Core/Project.h"
#include "../DJ/DJEngine.h"

namespace pushdj
{
    // Événement de note enregistré (thread audio -> thread UI)
    struct RecordedEvent
    {
        int channelId = 0, patternId = 0, key = 0;
        int tick = 0;              // position dans le pattern
        float velocity = 0;
        bool noteOn = true;
        juce::int64 sessionTick = 0;
    };

    class AudioEngine : public juce::AudioIODeviceCallback,
                        public juce::AudioPlayHead
    {
    public:
        AudioEngine (Project& p, DJEngine& dj);
        ~AudioEngine() override;

        // ---- transport (thread-safe) ----
        void play();
        void stop();
        void togglePlay() { isPlaying() ? stop() : play(); }
        bool isPlaying() const { return playing.load(); }
        void setPosition (double tick) { pendingSeek = tick; }
        double getTransportTick() const { return transportTick.load(); }
        juce::int64 getSessionTick() const { return (juce::int64) sessionTick.load(); }
        double getClockBeats() const { return clockBeats.load(); }
        void shiftClockPhase (double beats) { clockShift = clockShift.load() + beats; }

        std::atomic<bool> recording { false }, metronome { false }, countIn { false };
        std::atomic<bool> recordQuantize { true };
        std::atomic<PlayMode> playMode { PlayMode::Pattern };
        std::atomic<int> launchQuantizeTicks { TICKS_PER_BAR };
        std::atomic<float> metronomeLevel { 0.5f };

        // Note repeat (Push 2)
        std::atomic<bool> repeatOn { false };
        std::atomic<int> repeatTicks { TICKS_PER_STEP };

        // ---- session ----
        // Les clips se lancent sur la grille de l'horloge maître : quand un deck DJ joue, les mesures
        // de la session tombent sur les mesures du morceau MASTER.
        // quantTicks : -1 = quantification globale, 0 = immédiat.
        void launchClip (int channelId, int scene, int quantTicks = -1);
        void stopClip (int channelId, int quantTicks = -1);
        // true : transport lancé depuis la matrice -> seuls les clips de session jouent (pas le pattern courant)
        std::atomic<bool> sessionOnly { false };
        bool isClipActive (const Channel& c, int scene) const;   // joue ou va jouer (et pas d'arrêt demandé)
        void launchScene (int scene);
        void stopAllClips();
        double clipProgress (const Channel& c) const;   // 0..1 dans le clip en cours

        // ---- jeu live (pads, claviers MIDI) : thread-safe, appelable depuis le thread MIDI ----
        void sendLiveMidi (int channelId, const juce::MidiMessage& m);
        void previewSample (SampleData::Ptr s);
        void stopPreview() { previewSample (nullptr); }
        std::atomic<double> previewSeek { -1.0 };        // demande de saut dans l'aperçu (0..1)
        std::atomic<float> previewProgress { -1.0f };    // position de l'aperçu (0..1), -1 = aucun
        std::atomic<float> previewSeconds { 0.0f };

        // Notes enregistrées à récupérer côté UI
        int popRecorded (RecordedEvent* dest, int max);

        // ---- enregistrement du mix (sortie master) ----
        bool startMixRecording (const juce::File& f);
        void stopMixRecording();
        bool isMixRecording() const { return mixRecording.load(); }
        double mixRecordedSeconds() const { return (double) mixSamples.load() / sampleRate; }

        // ---- capture de l'entrée ligne (OP-1...) : tampon circulaire permanent des 60 dernières secondes ----
        // Copie les `beats` derniers temps, calés sur la dernière barre de mesure. Thread UI.
        bool captureInput (double beats, juce::AudioBuffer<float>& dest, double& srOut);
        std::atomic<float> inputLatencyMs { 0.0f };    // compensation (aller-retour OP-1)

        // Horloge : valeurs du dernier bloc (pour l'horloge MIDI)
        void getClockSnapshot (double& beats, double& bpmOut, double& msTime) const;

        // ---- réglages de sortie ----
        std::atomic<int> mainOutPair { 0 };    // 0 = sorties 1/2
        // Retard du casque (ms) : compense la latence d'une enceinte Bluetooth pour que casque et salle restent calés
        std::atomic<float> cueDelayMs { 0.0f };
        std::atomic<int> cueOutPair { 1 };     // 1 = sorties 3/4, -1 = aucun, -2 = split (G = master mono, D = casque mono)
        static juce::String cueOutName (int cp)
        {
            if (cp == -2) return "SPLIT G/D";
            if (cp < 0) return "AUCUNE";
            return juce::String (cp * 2 + 1) + "/" + juce::String (cp * 2 + 2);
        }
        std::atomic<bool> djEnabled { true };

        double getSampleRate() const { return sampleRate; }
        int getBlockSize() const { return blockSize; }
        std::atomic<float> cpuLoad { 0.0f };
        std::atomic<juce::uint32> callbackCount { 0 };    // blocs reçus de la carte son (surveillance : carte bloquée ?)
        std::atomic<float> masterPeakL { 0 }, masterPeakR { 0 };

        // Prépare un processeur pour ce moteur (taux, taille de bloc, playhead)
        void prepareProcessor (juce::AudioProcessor& p);
        void prepareChannelBuffers (Channel& c);
        void prepareAll();

        // Rendu hors temps réel (export) : le callback audio doit être détaché
        void renderOffline (juce::AudioBuffer<float>& out, int numSamples);
        void beginOffline (double sr, int bs);
        void endOffline();
        bool offline = false;

        // AudioIODeviceCallback
        void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                               int numSamples, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice*) override;
        void audioDeviceStopped() override;

        // AudioPlayHead
        juce::Optional<PositionInfo> getPosition() const override;

    private:
        Project& project;
        DJEngine& dj;
        double sampleRate = 44100.0;
        int blockSize = 512;

        std::atomic<bool> playing { false };
        std::atomic<bool> playRequested { false }, stopRequested { false };
        std::atomic<double> pendingSeek { -1.0 };
        std::atomic<double> transportTick { 0 }, sessionTick { 0 }, clockBeats { 0 }, clockShift { 0 };
        double playStartTick = 0;
        bool waitingForBeat = false;
        juce::int64 absSample = 0;
        PositionInfo posInfo;

        // FIFO MIDI live
        struct LiveEvent { int channelId; juce::uint8 data[3]; int size; };
        juce::AbstractFifo liveFifo { 1024 };
        std::array<LiveEvent, 1024> liveEvents;
        juce::SpinLock liveWriteLock;

        juce::AbstractFifo recFifo { 4096 };
        std::array<RecordedEvent, 4096> recEvents;

        // Aperçu de sample (navigateur)
        SampleData::Ptr preview, previewPending;
        juce::SpinLock previewLock;
        double previewPos = 0, previewSeekPending = -1.0;
        float previewEnv = 0.0f;
        std::atomic<bool> previewSwap { false };

        juce::AudioBuffer<float> scratch, masterBuf, djOut, cueBuf, preCueBuf;
        juce::AudioBuffer<float> cueDelayLine;  // 2 x 96000 (0,5 s à 192 kHz)
        int cueDelayWrite = 0;
        bool preCueUsed = false;
        const float* blockInL = nullptr; const float* blockInR = nullptr;   // entrée ligne du bloc courant
        juce::TimeSliceThread recThread { "Mix recorder" };
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> mixWriter;
        juce::CriticalSection mixLock;
        std::atomic<bool> mixRecording { false };
        std::atomic<juce::int64> mixSamples { 0 };
        juce::AudioBuffer<float> inRing;
        juce::int64 inRingWrite = 0;
        double inRingClock = 0, snapBpm = 120, snapMs = 0;
        mutable juce::SpinLock inRingLock;
        void writeInputRing (int n, double clockAtEnd, double bpm);
        void followMasterDeck();
        juce::MidiBuffer emptyMidi;
        double lastMetroBeat = -1;
        double schedFloor = 0;          // fin de la dernière plage de session déjà jouée (évite les doublons de notes)
        int metroSamplesLeft = 0; double metroPhase = 0; bool metroAccent = false;
        double repeatLastTick = -1;

        void renderBlock (float* const* out, int numOut, int n);
        void processSequencer (int n);
        void scheduleChannel (Channel& c, double s0, double s1, double samplesPerTick, double t0, double loopStart, double loopEnd);
        void emitNotes (Channel& c, const Pattern& p, const std::vector<Note>& notes, double localFrom, double localTo,
                        double sessionAtLocalFrom, double s0, double samplesPerTick, int loopLen);
        void noteOn (Channel& c, int key, float vel, int offset, juce::int64 lengthSamples);
        void flushNotes (Channel& c, int offset);
        void renderAudioClips (Channel& c, int n, double t0, double samplesPerTick);
        void processFxChain (MixerInsert& ins, int n);
        void runProcessor (juce::AudioProcessor& p, juce::AudioBuffer<float>& io, int n, juce::MidiBuffer& midi);
        void handleLiveEvents (double samplesPerTick);
        void pushRecorded (const RecordedEvent& e);
        void renderMetronome (float* L, float* R, int n, double t0, double samplesPerTick);
        void renderPreview (float* L, float* R, int n);
    };
}

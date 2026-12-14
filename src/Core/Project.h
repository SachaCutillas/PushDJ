#pragma once
#include "Common.h"

namespace pushdj
{
    //==============================================================================
    // Échantillon audio partagé (samples de drums, clips audio, fichiers importés)
    struct SampleData : public juce::ReferenceCountedObject
    {
        using Ptr = juce::ReferenceCountedObjectPtr<SampleData>;
        juce::File file;              // vide si son généré (kit intégré)
        juce::String name;
        juce::String builtinId;       // "builtin:kick"…
        juce::AudioBuffer<float> buffer;  // toujours stéréo
        double sampleRate = 44100.0;
        std::vector<float> peaks;     // aperçu (max abs par bloc de 256)

        // Analyse (à l'import) : boucle calée sur des mesures entières, tempo, tonalité
        bool isLoop = false;
        double loopBpm = 0.0;         // tempo d'origine (la boucle dure loopBeats temps à ce tempo)
        int loopBeats = 0;
        int key = -1;                 // voir Keys (-1 = inconnue / percussif)
        bool percussive = false;

        double lengthSeconds() const { return buffer.getNumSamples() / sampleRate; }
        void computePeaks();
    };

    //==============================================================================
    struct Note
    {
        int key = 60;
        int start = 0;     // ticks
        int length = TICKS_PER_STEP;
        float velocity = 0.78f;
    };

    struct Pattern
    {
        int id = 0;
        juce::String name;
        juce::Colour colour;
        int lengthTicks = TICKS_PER_BAR;
        std::map<int, std::vector<Note>> notes;   // id de canal -> notes

        std::vector<Note>& notesFor (int channelId) { return notes[channelId]; }
        bool hasNotesFor (int channelId) const
        {
            auto it = notes.find (channelId);
            return it != notes.end() && ! it->second.empty();
        }
        bool isEmpty() const
        {
            for (auto& [k, v] : notes) if (! v.empty()) return false;
            return true;
        }
        int stepIndexOf (const Note& n) const { return n.start / TICKS_PER_STEP; }
    };

    //==============================================================================
    enum class ChannelKind { Sampler, Synth, Plugin };

    struct Channel
    {
        int id = 0;
        juce::String name;
        juce::Colour colour;
        ChannelKind kind = ChannelKind::Synth;

        // Instrument (intégré ou plugin VST3/AU)
        std::unique_ptr<juce::AudioProcessor> processor;
        juce::String builtinId;                        // "pushdj.sampler", "pushdj.synth"
        std::unique_ptr<juce::PluginDescription> pluginDesc;

        int insert = 0;          // insert du mixer (0 = master)
        float volume = 0.78f;    // fader 0..1
        float pan = 0.0f;
        bool mute = false;
        bool solo = false;

        // ---- état temps réel (thread audio uniquement) ----
        juce::AudioBuffer<float> buffer;
        juce::MidiBuffer midi;
        struct PendingOff { int key; juce::int64 samplePos; };
        std::vector<PendingOff> pendingOffs;
        std::array<juce::uint8, 128> liveHeld {};      // notes tenues jouées en live
        float lastGl = -1.0f, lastGr = -1.0f;          // gains du bloc précédent (rampes anti-clic)

        // ---- session (clip launcher) ----
        // Lancement : 0 = BASCULE (appui = lance à la mesure, nouvel appui = stop), 1 = MAINTIEN (joue tant que le pad est tenu)
        std::atomic<int> launchMode { 0 };
        // CASQUE : le canal ne part qu'au casque (pré-écoute d'un clip avant de l'envoyer en façade)
        std::atomic<bool> preCue { false };
        std::atomic<int> queuedQuant { -1 };          // quantification de la prochaine action (-1 = globale), en ticks
        std::atomic<int> playingScene { -1 };
        std::atomic<int> queuedScene { -1 };           // -1 rien, -2 = stop demandé
        std::atomic<juce::int64> clipStartTick { 0 };

        std::atomic<float> peak { 0.0f };
        std::atomic<int> noteFlash { 0 };              // compteur d'activité (UI)

        bool isDrumLike() const { return kind == ChannelKind::Sampler; }
    };

    //==============================================================================
    struct FxSlot
    {
        std::unique_ptr<juce::AudioProcessor> processor;
        juce::String builtinId;
        std::unique_ptr<juce::PluginDescription> pluginDesc;
        juce::String name;
        bool bypass = false;
    };

    struct MixerInsert
    {
        juce::String name;
        juce::Colour colour { 0xff5a6470 };
        float volume = 0.8f;
        float pan = 0.0f;
        bool mute = false;
        bool solo = false;
        std::array<std::unique_ptr<FxSlot>, FX_SLOTS> fx;

        juce::AudioBuffer<float> buffer;
        std::atomic<float> peakL { 0 }, peakR { 0 };
        bool usedThisBlock = false;
        float lastGl = -1.0f, lastGr = -1.0f;          // gains du bloc précédent (thread audio, rampes anti-clic)
    };

    //==============================================================================
    struct PlaylistClip
    {
        int track = 0;
        int start = 0;          // ticks
        int length = TICKS_PER_BAR;
        int patternId = -1;     // clip de pattern
        int channelId = -1;     // clip audio : canal sampler qui porte le son
        int offset = 0;         // décalage dans la source (ticks)
        bool muted = false;

        bool isAudio() const { return channelId >= 0; }
        int end() const { return start + length; }
    };

    struct PlaylistTrack
    {
        juce::String name;
        juce::Colour colour { 0xff4a5560 };
        bool mute = false;
    };

    //==============================================================================
    enum class PlayMode { Pattern, Song };

    class Project
    {
    public:
        Project();

        // Verrou partagé thread UI / thread audio. Ne jamais le garder pendant une
        // opération longue (chargement de plugin, de fichier…).
        juce::CriticalSection lock;

        std::atomic<double> bpm { 128.0 };
        int beatsPerBar = 4;
        std::atomic<float> swing { 0.0f };     // 0..1

        std::vector<std::unique_ptr<Channel>> channels;
        std::vector<std::unique_ptr<Pattern>> patterns;
        std::vector<PlaylistTrack> tracks;
        std::vector<PlaylistClip> clips;
        std::vector<std::unique_ptr<MixerInsert>> inserts;   // [0] = master

        // Session : id de canal -> pattern par scène (-1 = vide)
        std::map<int, std::vector<int>> session;
        int numScenes = 8;
        juce::StringArray sceneNames;

        // ---- sélection / état d'édition (thread UI) ----
        int selectedChannel = 0;      // index dans channels
        int currentPatternId = 1;
        juce::File file;
        bool dirty = false;

        int nextId = 1;
        int newId() { return nextId++; }

        Channel* channelById (int id) const;
        int indexOfChannel (int id) const;
        Channel* selected() const;
        Pattern* patternById (int id) const;
        Pattern* currentPattern() const { return patternById (currentPatternId); }
        Pattern& addPattern (const juce::String& name = {});
        int patternIndex (int id) const;

        int sessionSlot (int channelId, int scene) const;
        void setSessionSlot (int channelId, int scene, int patternId);
        void ensureScenes (int n);

        int songLengthTicks() const;
        int firstFreeInsert() const;

        // Données "musicales" (sans les instruments) : sert à l'annuler/rétablir
        std::unique_ptr<juce::XmlElement> musicalState() const;
        void restoreMusicalState (const juce::XmlElement&);

        void clearAll();
    };

    //==============================================================================
    // Historique d'annulation par instantanés (patterns, playlist, session, mixer)
    class UndoHistory
    {
    public:
        explicit UndoHistory (Project& p) : project (p) {}
        void snapshot();             // à appeler AVANT une modification
        bool undo();
        bool redo();
        void clear() { undoStack.clear(); redoStack.clear(); }
        bool canUndo() const { return ! undoStack.empty(); }
        bool canRedo() const { return ! redoStack.empty(); }
    private:
        Project& project;
        std::vector<std::unique_ptr<juce::XmlElement>> undoStack, redoStack;
    };
}

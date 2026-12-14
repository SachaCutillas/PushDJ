#pragma once
#include "LiveKit.h"
#include "LiveEngine.h"

namespace pushdj
{
    class Studio;

    //==============================================================================
    // Pilotage du mode LIVE (thread de messages, sauf mention) : préparation et chargement des kits,
    // lancement des sections, suivi de la tonalité du set, canaux de surcouche (synthé) et de chops (voix).
    class LiveSet : public juce::ChangeBroadcaster, private juce::Timer
    {
    public:
        explicit LiveSet (Studio& s);
        ~LiveSet() override;

        LiveKitBuilder builder;

        // ---- kits ----
        void prepare (const juce::File& f);                  // pré-traitement en tâche de fond
        void load (const juce::File& f);                     // charge le kit (le prépare d'abord si besoin)
        const LiveKit* kit() const { return current.get(); }
        LiveKit* editableKit() { return current.get(); }
        void kitEdited();                                    // après une modification à la main : enregistre
        bool isLoading() const { return loading; }
        juce::File pendingFile() const { return pending; }  // morceau en attente (préparation puis chargement)
        juce::String stateText() const;                      // "LIVE : séparation des stems 42 %"...

        // ---- jeu (thread de messages ou thread MIDI) ----
        bool launch (int stem, int section, bool now);       // false = pad vide
        void launchSection (int section, bool now);          // tous les stems de la colonne
        void stop (int stem, bool now);
        void stopAll (bool now);
        int playingSection (int stem) const;
        int queuedSection (int stem) const;                  // -1 rien, -2 arrêt demandé
        LiveEngine& engine();

        // ---- mode VOIX : chops de la voix (thread de messages ou thread MIDI) ----
        // case 0..31 = phrases, 32..63 = mots. Les chops partent sur la grille (voxQuant) ; TENU = s'arrêtent au relâché.
        std::atomic<int> voxQuant { 1 };                     // 0 libre, 1 = 1/16, 2 = 1/8, 3 = 1 temps
        std::atomic<bool> voxGate { true };                  // TENU (sinon ENTIER : le chop va au bout)
        std::atomic<int> voxSelected { -1 };                 // dernier chop joué : celui du CHOP AU CLAVIER
        static double voxQuantBeats (int q) { static const double b[] = { 0.0, 0.25, 0.5, 1.0 }; return b[juce::jlimit (0, 3, q)]; }
        static juce::String voxQuantName (int q) { static const char* n[] = { "LIBRE", "1/16", "1/8", "1 TEMPS" }, * e[] = { "FREE", "1/16", "1/8", "1 BEAT" }; return (english() ? e : n)[juce::jlimit (0, 3, q)]; }
        bool voxPlay (int slot, bool now);                   // false = case vide
        bool voxPlayPitched (int padId, int semitones, bool now);   // chop choisi, transposé (clavier) ; padId : 1000 + pad
        void voxRelease (int id);                            // id = case ou 1000 + pad
        void voxStopAll();
        int voxPlayingSlot() const;                          // case qui joue (le chop choisi si c'est le clavier), -1 sinon
        int voxQueuedSlot() const;
        bool voxHas (int slot) const;

        // ---- STEMS sur les decks A / B (page STEMS du Push) : thread de messages ----
        // Un morceau qui a un kit LIVE et qu'on charge sur un deck y reçoit ses 4 stems : le morceau joue normalement
        // (cues, boucles, SYNC...) et chaque stem se coupe / se remet en direct (Deck::stemOn).
        struct DeckStems
        {
            Track::Ptr track;                                  // morceau du deck suivi
            std::shared_ptr<const LiveKit> kit;                // son kit (grille, sections) ; nullptr = pas de kit
            std::vector<std::array<float, live::numStems>> barDb;   // niveau de chaque stem, mesure par mesure (dB)
            std::vector<LiveBlock> blocks;                     // le morceau en blocs (~8 mesures)
            bool loading = false, ready = false;               // stems en cours de chargement / rattachés au deck
            juce::String error;
            double barSeconds() const { return kit != nullptr ? kit->barSeconds() : 2.0; }
            int barAt (double seconds) const { return kit != nullptr ? (int) std::floor ((seconds - kit->firstBeat) / kit->barSeconds()) : 0; }
            int blockAt (double seconds) const;                // -1 si aucun
            double blockStart (int b) const { return kit != nullptr && juce::isPositiveAndBelow (b, (int) blocks.size()) ? kit->barStart (blocks[(size_t) b].startBar) : 0.0; }
            float level (int stem, int b) const;               // niveau moyen d'un stem sur un bloc (dB)
        };
        const DeckStems& deckStems (int d) const { return deckSt[(size_t) juce::jlimit (0, 1, d)]; }
        // va au bloc b du morceau du deck d : même place dans la mesure (saut de mesures entières) si le deck joue
        void deckJumpToBlock (int d, int b);
        void setDeckStem (int d, int stem, bool on);
        void soloDeckStem (int d, int stem);                   // seul ce stem ; s'il était déjà seul : tous
        void allDeckStems (int d);                             // tous les stems
        juce::String deckStemsState (int d) const;             // "stems prêts (RoFormer)"...

        // ---- tonalité ----
        std::atomic<bool> keyFollow { true };                // les stems suivent la tonalité du set (deck MASTER)
        int heardKey() const;                                // tonalité entendue du kit (KEY SHIFT compris), -1 sinon
        int currentChord() const;                            // accord joué en ce moment par les stems (transposé), -1 sinon
        int shift() const;

        // ---- canaux du DAW : synthé de surcouche et chops de la voix ----
        int synthChannelId() const { return synthId.load(); }
        int chopsChannelId() const { return chopsId.load(); }
        void setSynth (int instrumentIndex);                 // index dans Studio::instrumentItems()
        juce::String synthName() const;

    private:
        Studio& studio;
        std::unique_ptr<LiveKit> current;
        juce::File pending;
        bool loading = false;
        std::atomic<int> synthId { -1 }, chopsId { -1 };
        std::atomic<int> kitKey { -1 }, kitNumBars { 0 };
        juce::ThreadPool loader { 1 };
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
        int lastShift = 0;
        // copie de la grille pour le thread MIDI (lancement des pads)
        struct ClipPos { double start = 0, len = 0; };
        std::array<std::array<ClipPos, live::numSections>, live::numStems> clipPos {};
        std::vector<int> chordsCopy;
        struct VoxPos { double start = 0, len = 0; };
        std::array<VoxPos, 2 * live::numVoxPerKind> voxPos {};
        juce::SpinLock copyLock;
        double kitBpm = 0, kitFirst = 0;

        std::array<DeckStems, 2> deckSt;
        juce::ThreadPool stemLoader { 1 };
        void watchDecks();
        void loadDeckStems (int d);

        void refreshCopies();
        void installChannels (const juce::File& chops);
        void flash (const juce::String& s);
        void timerCallback() override;
    };
}

#pragma once
#include "../Core/Project.h"
#include "Analysis.h"
#include "DeckFx.h"
#include "DJDsp.h"

namespace signalsmith { namespace stretch { template<typename, class> struct SignalsmithStretch; } }

namespace pushdj
{
    //==============================================================================
    // Morceau chargé + analyse (BPM, grille, tonalité, loudness, phrases, forme d'onde 3 bandes)
    struct Track : public juce::ReferenceCountedObject
    {
        using Ptr = juce::ReferenceCountedObjectPtr<Track>;
        juce::File file;
        juce::String title, artist;
        double sampleRate = 44100.0;
        juce::AudioBuffer<float> audio;   // stéréo, en mémoire
        double bpm = 0.0;
        double firstBeat = 0.0;           // secondes
        int key = -1;                     // voir Keys
        float lufs = -100.0f;
        float peak = 1.0f;
        int energy = 0;
        std::vector<Phrase> phrases;
        static constexpr int hop = 256;   // échantillons par point de forme d'onde
        std::vector<juce::uint8> wLow, wMid, wHigh;

        // ---- morceau LIVE (capturé en direct depuis Spotify, un navigateur...) ----
        // audio et wLow/wMid/wHigh sont alloués d'avance ; seuls les liveFrames premiers échantillons sont valides.
        // Le thread de capture écrit puis publie liveFrames (release) ; les lecteurs le lisent (acquire).
        std::atomic<int> liveFrames { -1 };        // -1 = morceau ordinaire (fichier)
        std::atomic<bool> liveRecording { false }; // la capture est en cours
        double expectedSeconds = 0.0;              // durée annoncée par la source (Spotify), 0 = inconnue
        juce::String liveSource;                   // "Spotify", "Google Chrome"...
        bool isLive() const { return liveFrames.load (std::memory_order_relaxed) >= 0; }
        int frames() const { const int f = liveFrames.load (std::memory_order_acquire); return f >= 0 ? f : audio.getNumSamples(); }
        int wavePoints() const { return isLive() ? std::min ((int) wLow.size(), frames() / hop) : (int) wLow.size(); }
        // durée à afficher sur la vue d'ensemble (un morceau live montre aussi ce qui reste à capturer)
        double displaySeconds() const { return isLive() && liveRecording.load() ? std::max (expectedSeconds, lengthSeconds() + 20.0) : lengthSeconds(); }

        double lengthSeconds() const { return frames() / sampleRate; }
        double beatSeconds() const { return bpm > 0 ? 60.0 / bpm : 0.5; }
        void computePhrases();            // à partir de la forme d'onde et de la grille
        float autoGainDb() const;         // gain pour amener le morceau à la loudness cible
    };

    struct BpmResult { double bpm = 0, firstBeat = 0; };
    BpmResult detectBpm (const float* mono, int numSamples, double sampleRate);
    void parseTitleArtist (const juce::File& f, const juce::StringPairArray& meta, juce::String& title, juce::String& artist);
    // knownBpm >= 0 : grille déjà connue (analysée au préalable dans la collection) -> pas de détection ici
    Track::Ptr loadTrack (const juce::File& f, juce::AudioFormatManager& fm, double knownBpm = -1.0);

    // Analyse des `len` premiers échantillons d'un morceau (deck LIVE : appelée pendant la capture)
    struct TrackAnalysis { double bpm = 0, firstBeat = 0; int key = -1; float lufs = -100.0f, peak = 1.0f; int energy = 0; };
    TrackAnalysis analyseTrackRange (const Track& t, int len);

    // Modes de pads (ordre des boutons du DDJ-400 : mode / SHIFT + mode)
    enum class PadMode { HotCue = 0, Keyboard, BeatLoop, PadFx1, BeatJump, PadFx2, Sampler, KeyShift };
    juce::String padModeName (PadMode);

    //==============================================================================
    class Deck
    {
    public:
        explicit Deck (int index);
        ~Deck();
        const int index;

        // --- thread UI / MIDI ---
        void setTrack (Track::Ptr t);
        Track::Ptr getTrack() const { const juce::SpinLock::ScopedLockType sl (trackLock); return track; }
        bool audioHasTrack() const { return renderTrack != nullptr; }          // thread audio seulement
        bool hasTrack() const { return getTrack() != nullptr; }

        // --- STEMS (mode LIVE, page STEMS) : les 4 stems du kit LIVE du morceau, rattachés au deck ---
        // Tous actifs = le morceau d'origine intact ; couper un stem le soustrait du morceau (fondu de ~12 ms).
        struct Stems : public juce::ReferenceCountedObject
        {
            using Ptr = juce::ReferenceCountedObjectPtr<Stems>;
            static constexpr int count = 4;              // 0 drums, 1 basse, 2 voix, 3 synthés (comme live::numStems)
            std::array<juce::AudioBuffer<float>, count> audio;   // même cadence et même décodage que le morceau
            juce::String engine;                         // "roformer" / "demucs"
        };
        // Rattache des stems au morceau `forTrack` (ignoré si le deck a changé de morceau entre-temps). nullptr = détache.
        bool setStems (const Track::Ptr& forTrack, Stems::Ptr s);
        Stems::Ptr getStems() const { const juce::SpinLock::ScopedLockType sl (trackLock); return stems; }
        bool hasStems() const { return getStems() != nullptr; }
        std::array<std::atomic<bool>, Stems::count> stemOn;      // ON / OFF de chaque stem
        std::array<std::atomic<float>, Stems::count> stemLevel;  // 0..1 (1 = niveau d'origine)
        float stemHeard (int s) const { return 1.0f - stemCutShown[(size_t) juce::jlimit (0, 3, s)].load (std::memory_order_relaxed); }

        void playPause();
        void cueDown();
        void cueUp();
        void hotCue (int i, bool shift);
        void hotCueUp (int i);                       // relâché : fin de l'aperçu si le deck était à l'arrêt
        void beatLoop (double beats);
        void beatJump (double beats);
        void loopIn();
        void loopOut();
        void reloopExit();
        void scaleLoop (double factor);
        // Réglage de la boucle (en temps de la grille du morceau)
        double gridSnap (double seconds, double resBeats) const;   // cale sur la grille du morceau
        void moveLoopIn (double beats);              // déplace le début (la fin reste)
        void moveLoopOut (double beats);             // déplace la fin (le début reste)
        void moveLoop (double beats);                // déplace toute la boucle (et la lecture avec)
        void setLoopBeats (double beats);            // longueur ; active une boucle sur le temps en cours si besoin
        double loopBeats() const;                    // longueur en temps (0 = pas de boucle)
        // LOOP SYNC : même longueur que la boucle de l'autre deck (ou 4 temps), calée sur sa phase
        void loopSyncTo (const Deck& other);
        void setSync (bool on, double masterPhase);
        void holdSyncedTempo();                      // fader de tempo recalé sur le BPM joué en SYNC
        bool syncSnapPending() const;                // lancé en SYNC, calage à la mesure pas encore fait
        void jumpToStart();
        void seekSeconds (double s);
        double positionSeconds() const;
        double effectiveBpm (double dawBpm) const;
        double tempoFactor (double dawBpm) const;
        double beatPhase() const;   // 0..1 sur le morceau
        double beatPosition() const; // en temps depuis le premier temps

        // jog wheel
        void jogTouch (bool touched) { jogTouched = touched; }
        void jogTurn (int ticks, bool touchedPlatter);
        void jogSearch (int ticks) { searchTicks += ticks; }

        // --- tonalité / Master Tempo ---
        std::atomic<bool> keyLock { true };        // MASTER TEMPO : le tempo change sans changer la tonalité
        std::atomic<int> keyShift { 0 };           // demi-tons
        int effectiveKey (double dawBpm) const;    // tonalité entendue
        void keySyncTo (int targetKey, double dawBpm);
        void keyboardPlay (int semitones);         // mode KEYBOARD : rejoue le hot cue choisi à une autre hauteur
        std::atomic<int> keyboardCue { 0 };

        // --- performance ---
        std::atomic<bool> slip { false }, reverse { false };
        void setReverse (bool on);
        void padFxDown (PadFxType type, double beats);
        static constexpr double backspinPeak = 3.5;      // vitesse max en arrière (x la vitesse de lecture)
        void padFxUp();
        std::atomic<int> padFx { 0 };              // PadFxType en cours
        std::atomic<double> padFxBeats { 0.25 };
        std::atomic<int> padMode { 0 };            // PadMode affiché (DDJ / interface / Push)
        std::atomic<int> jumpMultiplier { 1 };
        std::atomic<bool> isMaster { false };
        std::atomic<bool> starved { false };       // deck LIVE : la lecture a rattrapé l'enregistrement
        // deck LIVE : secondes d'audio déjà capturées devant la tête de lecture (-1 si pas live)
        double liveMarginSeconds() const;

        // --- grille (édition comme le mode GRID de Rekordbox) ---
        void gridNudge (double seconds);
        void gridSetDownbeatHere();
        void gridScaleBpm (double factor);
        void gridSetBpm (double bpm);

        // état partagé
        std::atomic<bool> playing { false }, syncOn { false }, vinylMode { true }, quantize { true };
        // journal du calage SYNC (écrit par le thread audio au calage, lu par Studio -> sync.log)
        std::atomic<int> snapSeq { 0 };
        std::atomic<double> snapRef { 0.0 }, snapBefore { 0.0 }, snapShift { 0.0 }, snapPeriod { 1.0 }, snapMs { 0.0 }, launchMs { 0.0 }, snapWaitMs { 0.0 };
        std::atomic<float> tempoSlider { 0.0f };   // -1..1
        std::atomic<float> tempoRange { 0.08f };
        std::atomic<double> lastDawBpm { 0.0 };    // BPM du DAW vu au dernier bloc audio (couper SYNC garde le BPM entendu)
        std::atomic<double> cuePoint { 0.0 };      // secondes
        std::array<std::atomic<double>, 8> hotCues;
        std::vector<double> memoryCues;              // thread UI uniquement (comme Rekordbox)
        void addMemoryCue();
        void deleteMemoryCue();
        void callCue (bool forward);                 // CUE/LOOP CALL ◀ ▶
        juce::String cueSignature() const;            // pour détecter les changements à sauvegarder
        std::atomic<double> loopStart { -1.0 }, loopEnd { -1.0 };
        std::atomic<bool> loopActive { false };

        // mixer de la voie
        std::atomic<float> trim { 0.0f }, eqHi { 0.0f }, eqMid { 0.0f }, eqLow { 0.0f };  // dB (eqMinDb .. eqMaxDb)
        std::atomic<bool> killLow { false }, killMid { false }, killHi { false };      // bande OFF (coupée, comme un isolateur)
        std::atomic<bool> filterOn { true };       // FILTRE OFF : le bouton CFX est ignoré (sa valeur est gardée)
        std::atomic<float> filter { 0.0f };        // bouton CFX : -1 .. 0 .. +1
        std::atomic<float> mixFilter { 0.0f };     // FILTRE de la page PILOTAGE : -1 = passe-bas .. 0 = aucun .. +1 = passe-haut (indépendant du COLOR FX)
        std::atomic<float> fader { 1.0f };
        std::atomic<float> autoGain { 0.0f };      // dB (auto-gain d'après la loudness)
        std::atomic<bool> pfl { false };
        std::atomic<bool> cueOnly { false };       // CASQUE SEUL : le deck quitte la salle (n'est plus que dans le casque)
        std::atomic<float> meter { 0.0f };

        // --- thread audio ---
        void prepare (double sampleRate, int maxBlock);
        // Position à afficher : celle demandée (clic, glisser) si le thread audio ne l'a pas encore prise
        double targetSeconds() const { const double s = seekTo.load(); return s >= 0 ? s : positionSeconds(); }

        // Rend le deck (post-EQ/filtre/FX, pré-fader). masterPhase < 0 si aucune référence.
        // snapBar : position dans la mesure (0..4 temps) sur laquelle caler un lancement en SYNC (-1 = rien ;
        // non fourni = ancien calage au temps sur l'horloge, decks non master seulement).
        void render (float* L, float* R, int n, double dawBpm, double masterPhase, ColorFxType cfx, double snapBar = -2.0);

    private:
        using Stretch = signalsmith::stretch::SignalsmithStretch<float, void>;
        Track::Ptr track, retired, retiredOld;     // anciens morceaux : libérés hors du thread audio
        Track::Ptr renderTrack;                    // morceau joué par le thread audio (sans attente de verrou)
        mutable juce::SpinLock trackLock;
        Stems::Ptr stems, retiredStems, retiredStemsOld;   // même principe que track / retired
        Stems::Ptr renderStems;
        float stemCut[Stems::count] {}, stemFrom[Stems::count] {}, stemTo[Stems::count] {};   // 0 = entendu, 1 = retiré
        std::array<std::atomic<float>, Stems::count> stemCutShown;
        bool stemsMix = false;                           // ce bloc : au moins un stem à soustraire
        void subStems (double fp, double step, float k, float& a, float& b) const;
        double outRate = 44100.0;
        std::atomic<double> pos { 0.0 };           // position entendue, en échantillons du morceau
        std::atomic<double> seekTo { -1.0 };
        bool previewing = false;
        int hotPreview = -1;
        std::atomic<bool> jogTouched { false };
        std::atomic<int> scratchTicks { 0 }, bendTicks { 0 }, searchTicks { 0 };
        std::atomic<bool> phaseSnap { false };

        double speed = 0.0, bend = 0.0;
        djdsp::Eq3 eq3;
        djdsp::SweepFilter sweep, mixSweep;
        djdsp::GainRamp trimRamp;

        // anti-clics : fondus de quelques ms sur les sauts (cue, hot cue, boucle, saut de temps), au départ et à
        // l'arrêt, et au passage time-stretch <-> lecture directe
        int xfLen = 192;
        float env = 0.0f;                          // enveloppe de lecture (0 = muet, 1 = joue)
        double xfPos = 0.0, xfStep = 0.0; int xfLeft = 0;          // ancienne position qui s'efface (saut)
        double wrapPos = 0.0; int wrapLeft = 0;                    // fin de boucle qui s'efface (lecture directe)
        double feedWrapPos = 0.0; int feedWrapLeft = 0;            // idem, côté time-stretch
        double lastStretchRate = 1.0;
        int launchMuteLeft = 0, launchFadeLeft = 0, launchHold = 0;   // lancement en SYNC avant le temps : attente en silence, puis départ pile du cue
        bool holdFresh = false;
    public:
        static constexpr double launchLateBeats = 0.25;   // appui jusqu'à 1/4 de temps APRÈS un temps : on entre dans ce temps
    private:
        juce::AudioBuffer<float> tailBuf;          // fin du son time-stretché, pour le fondu de sortie

        // time-stretch (Master Tempo / Key Shift)
        std::unique_ptr<Stretch> stretch;
        juce::AudioBuffer<float> inBuf;
        bool stretching = false;
        double feedPos = 0.0, feedFrac = 0.0;
        float lastTranspose = 0.0f;
        int maxBlock = 512;

        // slip / roll / brake : position "fantôme" qui continue d'avancer
        std::atomic<double> shadowPos { -1.0 };
        std::atomic<bool> returnToShadow { false };
        double rollStart = -1, rollLen = 0;
        double brakeSpeed = 0;
        // backspin façon platine : la main attrape le disque, le lance en arrière, le frottement le freine
        double spinT = 0, spinV0 = 1, spinLen = 1;  // temps écoulé (s), vitesse de départ, durée totale (s)
        double spinSpeedAt (double t) const;        // vitesse de lecture à l'instant t du backspin
        bool wasTouched = false;
        int lastPfx = 0;
        DeckEffects fx;

        double beatLenSamples() const;
        double snapToBeat (double samplePos) const;
        void readSource (const Track& t, double& p, float* l, float* r, int m, double step, bool loopOn, double ls, double le);
    };

    //==============================================================================
    enum class BeatFxType { Delay = 0, Echo, PingPong, Spiral, Reverb, Trans, Filter, Flanger, Phaser, Roll, Crush, NumTypes };
    juce::String beatFxName (BeatFxType);

    class LiveEngine;   // mode LIVE (src/Live/LiveEngine.h)

    class DJEngine
    {
    public:
        DJEngine();
        ~DJEngine();
        Deck deckA { 0 }, deckB { 1 };
        // Voie LIVE : 4 stems d'un morceau joués aux pads du Push (src/Live)
        std::unique_ptr<LiveEngine> live;
        // Deck de PRÉPARATION (onglet Préparation) : écoute au casque seulement, hors mix, hors sync
        static constexpr int prepDeck = 2;
        Deck deckP { prepDeck };
        Deck& deck (int i) { return i == 0 ? deckA : i == 1 ? deckB : deckP; }
        // sortie du deck de préparation (rendue par process) : à mixer au casque par le moteur audio
        const juce::AudioBuffer<float>& prepOutput() const { return bufP; }
        std::atomic<bool> prepActive { false };

        std::atomic<float> crossfader { 0.0f };     // -1 (A) .. +1 (B)
        std::atomic<int> dawCrossfaderSide { 0 };   // 0 = thru, 1 = A, 2 = B
        std::atomic<float> headphoneLevel { 0.8f };
        std::atomic<float> headphoneMix { 0.0f };   // 0 = cue seulement, 1 = master
        // Sortie du DAW (session, patterns) : au casque (pré-écoute) et/ou aux enceintes
        std::atomic<bool> dawPfl { false }, dawOnMaster { true };
        std::atomic<bool> enabled { true };
        std::atomic<int> colorFx { 0 };             // ColorFxType du bouton CFX
        std::atomic<bool> autoGainOn { true };
        std::atomic<bool> limiterOn { true };
        std::atomic<float> limiterReduction { 0.0f }; // dB (affichage)

        // Deck master (référence de tempo). Le DAW (et donc les decks synchronisés) le suit.
        std::atomic<int> masterDeck { -1 };
        std::atomic<bool> dawFollowsMaster { true };
        void setMaster (int d);

        // Entrée ligne (OP-1, synthé, micro...) : une voie du mixer DJ
        struct Aux
        {
            std::atomic<bool> enabled { false };
            std::atomic<int> inputPair { 0 };       // entrées 1/2, 3/4...
            std::atomic<float> gain { 1.0f }, fader { 0.8f }, filter { 0.0f };
            std::atomic<int> side { 0 };            // 0 thru, 1 A, 2 B
            std::atomic<bool> pfl { false };
            std::atomic<float> meter { 0.0f };
            float svf[2][2] {};
        } aux;

        // Beat FX (comme la section BEAT FX du DDJ-400)
        std::atomic<int> fxType { 1 };
        std::atomic<int> fxTarget { 2 };            // 0 = deck A, 1 = deck B, 2 = master (tout), 3 = decks A + B (pas le DAW)
        static juce::String fxTargetName (int t) { return t == 0 ? "DECK A" : t == 1 ? "DECK B" : t == 3 ? "A + B" : "MASTER"; }
        std::atomic<int> fxBeatIndex { 3 };         // index dans fxBeats
        std::atomic<float> fxLevel { 0.5f };

        // EQ + filtre du MASTER (tout ce que la salle entend : decks, DAW, OP-1)
        std::atomic<float> mEqLow { 0.0f }, mEqMid { 0.0f }, mEqHi { 0.0f }, mFilter { 0.0f };
        std::atomic<bool> mKillLow { false }, mKillMid { false }, mKillHi { false }, mFilterOn { true };
        static constexpr float eqMinDb = -40.0f, eqMaxDb = 12.0f;   // plage des EQ (decks et master)
        std::atomic<bool> fxOn { false };
        static constexpr double fxBeats[] = { 0.125, 0.25, 0.5, 0.75, 1.0, 2.0, 4.0 };
        static constexpr int numFxBeats = 7;

        void prepare (double sampleRate, int maxBlock);
        // Mixe les decks dans master (stéréo) + bus casque. dawL/R = sortie du DAW (pour le crossfader).
        // inL/inR = entrée ligne (peut être nul). clockBeats = horloge maître partagée avec le DAW.
        void process (float* masterL, float* masterR, float* cueL, float* cueR,
                      const float* dawL, const float* dawR, const float* inL, const float* inR,
                      int n, double bpm, double clockBeats);

    private:
        double rate = 44100.0;
        juce::AudioBuffer<float> bufA, bufB, bufP, bufAux, fxBuf, fxTmp;
        juce::Reverb reverb;
        float fxSvf[2][2] {}, phaserState[2][6] {};
        int fxWrite = 0, rollPos = 0, rollLen = 0, crushCount = 0;
        float crushHold[2] {};
        float limGain = 1.0f;
        djdsp::Eq3 mEq3;
        djdsp::SweepFilter mSweep, auxSweep;
        djdsp::GainRamp rampA, rampB, rampD, rampX, rampAux, cueA, cueB, cueX, cueD, rampHl, rampHm;
        djdsp::GainRamp rampLive, cueLive;
        void processMasterEq (float* L, float* R, int n);          // gain "en salle" lissé (CASQUE SEUL sans clic)
        bool rollCaptured = false;
        void applyBeatFx (float* L, float* R, int n, double bpm, double clockBeats);
    };
}

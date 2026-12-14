#pragma once
#include "Project.h"
#include "../Engine/AudioEngine.h"
#include "../Engine/BuiltinProcessors.h"
#include "../DJ/DJEngine.h"
#include "../DJ/Library.h"
#include "../DJ/LiveCapture.h"
#include "../DJ/StreamFetch.h"
#include "../Controllers/Push2Map.h"

namespace pushdj
{
    class Push2Controller;
    class DDJ400Controller;
    class LiveSet;
    class MidiClockSender;

    // Élément "chargeable" (navigateur, Push 2 Browse)
    struct LoadableItem
    {
        enum Kind { BuiltinInstrument, BuiltinEffect, PluginInstrument, PluginEffect, Sample, Project, Midi } kind;
        juce::String name, id;
        juce::PluginDescription desc;
        juce::File file;
    };

    //==============================================================================
    // Hub de l'application : projet, moteur audio, plugins, DJ, contrôleurs
    class Studio : public juce::ChangeBroadcaster,
                   private juce::Timer,
                   private juce::MidiInputCallback
    {
    public:
        Studio();
        ~Studio() override;

        Project project;
        DJEngine dj;
        AudioEngine engine { project, dj };
        UndoHistory history { project };
        juce::AudioDeviceManager deviceManager;
        juce::AudioFormatManager formats;
        juce::AudioPluginFormatManager pluginFormats;
        juce::KnownPluginList knownPlugins;
        std::unique_ptr<Library> library;
        std::unique_ptr<juce::PropertiesFile> settings;

        std::unique_ptr<Push2Controller> push;
        Push2Map push2Map;                                  // commandes du Push 2 en mode DJ (éditeur : onglet Push 2)
        void savePush2Map();
        std::unique_ptr<DDJ400Controller> ddj;
        std::unique_ptr<LiveSet> liveSet;                   // mode LIVE : stems d'un morceau aux pads du Push (src/Live)

        // Copie atomique de l'id du canal sélectionné (lu par les threads MIDI)
        std::atomic<int> selectedChannelId { -1 };

        // ---- notifications ----
        void changed (bool undoable = false) { if (undoable) project.dirty = true; sendChangeMessage(); }
        std::function<void (const juce::String&)> onStatus;
        std::function<void (int)> onRequestView;               // le Push demande une vue (2 = DJ, 1 = Session)
        std::atomic<int> appView { -1 };                       // onglet affiché sur l'ordinateur (2 = DJ)    // barre d'info (comme le "hint bar" de FL)
        void status (const juce::String& s) { if (onStatus) onStatus (s); }

        // ---- canaux ----
        Channel& addChannel (const juce::String& name, ChannelKind kind, std::unique_ptr<juce::AudioProcessor> proc,
                             const juce::String& builtinId, const juce::PluginDescription* desc = nullptr, int forcedId = -1);
        Channel* addSamplerChannel (SampleData::Ptr s, const juce::String& name = {});
        void addSynthChannel();
        void addPluginChannel (const juce::PluginDescription& desc, std::function<void (Channel*)> done = {});
        void replaceInstrument (int channelIndex, const LoadableItem& item);
        void deleteChannel (int index);
        void cloneChannel (int index);
        void moveChannel (int index, int delta);
        void selectChannel (int index);
        void setChannelSample (int index, SampleData::Ptr s);

        // ---- effets ----
        void setInsertFx (int insert, int slot, const LoadableItem& item);
        void removeInsertFx (int insert, int slot);
        int firstFreeFxSlot (int insert) const;

        // ---- samples ----
        SampleData::Ptr loadSample (const juce::File& f);
        static void analyseSample (SampleData& s);                 // boucle ? BPM, nombre de temps, tonalité
        SampleData::Ptr resolveSample (const juce::String& ref);
        void previewFile (const juce::File& f);
        void stopPreview();
        void previewData (const juce::File& f, SampleData::Ptr data, const juce::String& info = {});   // écoute d'un son déjà préparé (boucle étirée au BPM)
        void togglePreview (const juce::File& f) { if (previewActive() && previewing == f) stopPreview(); else previewFile (f); }
        juce::File previewing;                                  // fichier en écoute (ECOUTER), vide sinon
        bool previewActive() const { return previewing != juce::File() && engine.previewProgress.load() >= 0.0f; }
        bool hasHeadphoneOutput() const;                        // sortie casque séparée (3/4 ou split) disponible

        // ---- patterns ----
        int newPattern();
        void clonePattern (int patternId);
        void deletePattern (int patternId);
        void selectPattern (int patternId);
        void toggleStep (int channelIndex, int step);
        void setPatternLength (int patternId, int ticks);
        void quantizePattern (int patternId, int channelId, int grid);
        void doublePattern (int patternId);
        void importMidi (const juce::File& f, int channelIndex);
        void exportPatternMidi (int patternId, const juce::File& f);

        // ---- session / live ----
        void sessionSlotPressed (int channelIndex, int scene);     // lancer / enregistrer
        // Pad de la matrice (Push, souris) : BASCULE = lance à la mesure / arrête ; MAINTIEN = joue tant que tenu
        void sessionPad (int channelIndex, int scene, bool down);
        void toggleLaunchMode (int channelIndex);
        // Ajoute un son à la session : une boucle devient un clip calé sur le tempo et la tonalité du set,
        // un one-shot de batterie reçoit un rythme de départ (kick 4/4, snare 2 et 4, hats à contretemps)
        void addSoundToSession (const juce::File& f, int channelIndex, int scene);
        int firstEmptyScene (int channelId) const;
        // Tonalité du set : celle qu'on entend sur le deck MASTER (tonalité analysée + KEY SHIFT), -1 sinon
        int setKey() const;
        int setKeyDeck() const;                                     // deck qui donne la tonalité (-1 = aucun)
        void deleteSessionSlot (int channelIndex, int scene);
        void duplicateSessionSlot (int channelIndex, int scene);
        void sceneToPlaylist (int scene);
        void captureMidi();
        std::atomic<int> fixedLengthBars { 0 };                   // 0 = libre
        struct SessionRec { int channelId = -1, scene = -1, patternId = -1; juce::int64 startTick = 0; } sessionRec;

        // Jeu live (pads Push, claviers MIDI, pads DDJ) -> moteur + capture MIDI. Thread-safe.
        void playLive (int channelId, const juce::MidiMessage& m);

        // ---- transport / undo ----
        void undo();
        void redo();
        void setBpm (double bpm);
        void tapTempo();

        // ---- plugins ----
        std::vector<LoadableItem> instrumentItems() const;
        std::vector<LoadableItem> effectItems() const;
        void savePluginList();
        void openEditor (juce::AudioProcessor* p, const juce::String& title);
        void closeEditorFor (juce::AudioProcessor* p);

        // ---- fichiers ----
        void newProject (bool withTemplate = true);
        bool saveProject (const juce::File& f);
        bool loadProject (const juce::File& f);
        void exportWav (const juce::File& f);
        juce::File projectsDir() const;

        // ---- DJ ----
        void loadDeck (int deck, const juce::File& f, std::function<void()> onLoaded = {});
        // À SUIVRE : liste des prochains morceaux (préparés depuis la bibliothèque)
        juce::Array<juce::File> upNext;
        bool toggleUpNext (const juce::File& f);           // ajoute / retire ; true = ajouté
        void moveUpNext (int index, int delta);
        // PRÉPARER : charge le prochain (À SUIVRE, sinon le morceau sous le curseur) sur le deck libre,
        // volume à 0, au casque, SYNC sur le master, calé sur son point de cue. Prêt à être écouté et lancé.
        void prepareNext (int deck = -1);
        int freeDeck() const;                               // deck qui n'est pas à l'antenne
        std::function<void (int, const juce::String&)> onDeckPrepared;   // ex. message sur l'écran du Push
        void loadSelectedToDeck (int deck);                 // morceau sous le curseur de la bibliothèque
        juce::String toggleDeckCue (int deck);              // CASQUE : deck au casque seulement / retour en salle
        bool deckOnAir (int deck) const;                    // joue et s'entend en salle (volume + crossfader)
        // MASTER automatique : le deck à l'antenne devient master dès qu'il est le seul à s'entendre (l'autre arrêté,
        // fader ou crossfader fermé). SYNC est alors coupé sur les deux decks, sans changer leur BPM : on resynchronise
        // à la main le deck suivant (jamais de changement de tempo surprise en plein live).
        std::atomic<bool> autoMasterOnAir { true };
        void autoMasterTick();
        void logSyncSnaps();                 // sync.log : chaque calage SYNC au lancement (diagnostic)
        int loggedSnap[2] { 0, 0 };
        int autoMasterTicks = 0;

        // DECK LIVE : capture le son d'une autre application (Spotify, navigateur...) dans un deck.
        // Le deck est chargé avec un morceau qui grandit ; il démarre à l'arrêt, au casque, volume 0.
        // restartSpotify : remet le morceau Spotify au début et le lance (titre, artiste et durée repris).
        juce::String startLiveCapture (int deck, const LiveSource& src, bool restartSpotify);   // message d'erreur, vide si OK
        void stopLiveCapture (const juce::String& why = {});
        bool isLiveCapturing() const { return live != nullptr && live->isRunning(); }
        int liveCaptureDeck() const { return isLiveCapturing() ? liveDeck : -1; }
        double liveRecordedSeconds() const { return live != nullptr ? live->recordedSeconds() : 0.0; }
        float liveLevel() const { return live != nullptr ? live->level() : 0.0f; }
        std::unique_ptr<LiveCapture> live;

        // MORCEAU À LA DEMANDE : recherche YouTube / SoundCloud, téléchargement (yt-dlp) puis chargement dans un deck
        StreamFetcher fetcher;
        void deckToMaster (int deck);                       // deck MASTER : le DAW suit son tempo + sa phase

        // Pads de performance (DDJ-400, Push 2, souris) : mode = PadMode, pad 0..7
        void djPad (int deck, int mode, int pad, bool down, bool shift);
        void setPadMode (int deck, int mode);
        juce::String padLabel (int deck, int mode, int pad) const;
        juce::Colour padColour (int deck, int mode, int pad) const;   // transparent = éteint
        bool padActive (int deck, int mode, int pad) const;           // allumé fort (en cours)
        void deckKeySync (int deck);                        // KEY SYNC : tonalité compatible avec l'autre deck
        // SYNC + TON (comme Rekordbox) : le deck prend le tempo (et la phase) de l'autre deck et sa tonalité
        // (Master Tempo : le tempo change sans toucher à la hauteur). Renvoie le message affiché.
        juce::String deckSyncAll (int deck);
        // la position de la tête de lecture devient le temps 1 d'une mesure ; la grille garde son BPM et est
        // enregistrée comme corrigée à la main (l'analyse ne la remplace plus)
        juce::String deckSetDownbeatHere (int deck);
        // Calage du BPM à la main, à partir du TEMPS 1 posé avec deckSetDownbeatHere (le repère) :
        //  - deckSetBarEndHere : curseur sur le temps 1 de la mesure SUIVANTE -> BPM = 4 temps entre les deux ;
        //  - deckRefineBpmHere : curseur sur un temps 1 bien plus loin -> BPM affiné sur toutes ces mesures.
        // La grille est étirée autour du repère, qui reste un temps 1.
        juce::String deckSetBarEndHere (int deck);
        juce::String deckRefineBpmHere (int deck);
        // BPM saisi à la main (collection + decks où le morceau est chargé) ; le temps 1 ne bouge pas
        juce::String setTrackBpm (const juce::File& f, double bpm);
        // BPM DE JEU (Préparation) : le morceau se chargera à ce tempo (0 = BPM d'origine), hauteur inchangée.
        // Appliqué tout de suite au lecteur de préparation et aux decks où il est chargé sans jouer.
        juce::String setTrackPlayBpm (const juce::File& f, double bpm);
        bool applyPlayBpm (int deck);        // au chargement : tempo du deck = BPM de jeu du morceau (s'il en a un)
        // ---- Boucles du sampler DJ (scènes 1-8 de la Session, lancées canal par canal : superposables) ----
        // état : 0 vide, 1 prête, 2 joue, 3 en attente (lancement ou arrêt à la prochaine mesure)
        int samplerLoopState (int loop, juce::String* name = nullptr) const;
        void toggleSamplerLoop (int loop);
        void playSamplerShot (int pad, bool down);          // pad one-shot = canal pad (note 60)
        // APRES A / B : le morceau du deck `deck` peut suivre celui de l'autre deck (enchaînement prévu)
        bool isFollowing (int deck) const;
        void toggleFollow (int deck);

        // Deck A / B touché en dernier (souris, potard, pad, PLAY, effet...) : la touch strip et l'encodeur TEMPO du Push règlent son tempo
        std::atomic<int> tempoDeck { 0 };
        void touchDeck (int d) { if (d == 0 || d == 1) tempoDeck.store (d); }

        // Potard "vers l'autre deck" : 0 = BPM d'origine du morceau, 1 = BPM de l'autre deck (Push page TEMPO + vue DJ)
        struct TempoGlide { bool ok = false, same = false; double from = 0, to = 0, now = 0, amount = 0; juce::String why; };
        TempoGlide tempoGlide (int deck);
        void setTempoGlide (int deck, double amount);
        void setDeckBpm (int deck, double targetBpm);   // élargit la plage de tempo si besoin

        // Enchaînements prévus en préparation après ce morceau : "Titre 1  /  Titre 2 ..." (vide si aucun)
        juce::String plannedNextText (const juce::File& f, int maxItems = 4) const;
        void saveDeckCues (int deck);      // cues et grille du deck -> collection (si quelque chose a changé)
        // Ne jamais ouvrir le micro d'un appareil Bluetooth (AirPods...) : il passerait en mode "appel" (16-24 kHz)
        void avoidBluetoothMic();
        void checkAudioAlive();
        juce::uint32 lastCallbackCount = 0; int audioStallChecks = 0;
        // Lecteur de l'onglet Préparation (deck de préparation, au casque) : charge le morceau et le lance ;
        // même morceau déjà chargé = lecture / pause
        void prepListen (const juce::File& f);
        static juce::String deckName (int d) { return d == 0 ? "A" : d == 1 ? "B" : "PREPA"; }
        void deckCensor (int deck, bool down);              // SHIFT + PLAY : lecture inversée en slip
        std::atomic<int> padThreshold { 70 };               // pads du Push en mode DJ : vélocité minimale (1-127) pour déclencher
        bool autoHotCues = true;                            // pose des hot cues sur les phrases si aucun cue

        void instantDouble (int fromDeck);                  // INSTANT DOUBLES : même morceau, même position sur l'autre deck
        void captureDeckLoop (int deck);                    // boucle en cours (ou 4 temps) -> nouveau canal Slicer
        void captureInputLoop (int bars);                   // entrée ligne (OP-1) : N dernières mesures -> canal Slicer

        // Horloge MIDI de sortie (OP-1, synthés, boîtes à rythmes) : suit le tempo du set
        std::atomic<bool> midiClockOn { true };
        void midiClockStart();                              // START calé sur la prochaine mesure
        void midiClockStop();
        bool midiClockRunning() const;
        juce::StringArray midiClockOutputs() const;          // sorties actives
        juce::StringArray midiClockExtraTargets() const;     // sorties ajoutées à la main (en plus des OP-1/OP-Z détectés)
        void setMidiClockTarget (const juce::String& outputName, bool on);
        bool routeOP1Input();                                // entrée audio = OP-1 (USB), voie AUX activée
        bool op1Connected() const { return op1Seen; }

        // Enregistrement du mix (WAV 24 bits + liste des morceaux .cue / .txt)
        void toggleMixRecording();
        bool isRecordingMix() const;
        double mixRecordSeconds() const;
        juce::File recordingsDir() const;
        juce::String deckStatus[3];
        void routeAudioToDDJ (bool force = false);          // master -> 1/2, casque -> 3/4
        // Pré-écoute au casque : enceintes sur une carte, casque sur une autre (carte agrégée macOS),
        // ou une seule carte à 4 sorties (1/2 enceintes, 3/4 casque). Renvoie un message pour l'utilisateur.
        juce::String setupHeadphones (const juce::String& speakersUid, const juce::String& headphonesUid);
        juce::String autoHeadphones();                       // ex. Scarlett -> enceintes, prise casque du Mac -> casque
        // Comme une DDJ-400 : Scarlett + casque branché sur le Mac -> enceintes sur la Scarlett, pré-écoute au casque,
        // sans rien régler. Casque débranché -> enceintes seules sur la Scarlett (le son ne coupe pas).
        bool autoDJRouting = true;
        juce::String speakersUid;                            // enceintes choisies (Scarlett, enceinte Bluetooth, haut-parleurs du Mac) ; vide = Scarlett
        juce::String headphonesUid;                          // carte du casque choisie (prise du Mac, Scarlett...) ; vide = prise casque du Mac
        void checkDJRouting();
        // Test sans Scarlett : haut-parleurs du Mac = enceintes (public), casque sur la prise du Mac = pré-écoute
        juce::String macSpeakersAndHeadphones();
        bool autoDDJAudio = true;
        int waveColourMode = 0;                              // 0 = 3 bandes (Rekordbox), 1 = RGB, 2 = bleu
        juce::File lastSampleDir, lastBrowseDir;

        // Capture MIDI (garde les dernières notes jouées même sans enregistrer)
        struct Captured { int channelId, key; float vel; double tick; double length; };

    private:
        juce::OwnedArray<juce::DocumentWindow> editorWindows;
        std::map<juce::String, SampleData::Ptr> sampleCache;
        juce::StringArray openMidiInputs;
        std::vector<std::unique_ptr<juce::MidiInput>> midiInputs;
        std::map<std::pair<int, int>, RecordedEvent> pendingRec;
        std::vector<Captured> captureBuf;
        std::map<std::pair<int, int>, Captured> captureOpen;
        juce::Array<double> tapTimes;
        juce::ThreadPool loaderPool { 2 };
        int midiScanCounter = 0;
        std::unique_ptr<MidiClockSender> midiClock;
        bool op1Shift = false, op1Seen = false, op1Routed = false;
        void handleOP1 (const juce::MidiMessage& m);
        juce::File saveCapture (const juce::AudioBuffer<float>& b, double sr, const juce::String& name);
        struct MixTrack { double seconds; juce::String title, artist; };
        std::vector<MixTrack> mixTracklist;
        juce::File mixFile;
        juce::String cueSig[3];
        double gridAnchor[3] { -1.0, -1.0, -1.0 };          // TEMPS 1 posé à la main (s), par deck
        const void* gridAnchorTrack[3] { nullptr, nullptr, nullptr };
        double gridAnchorFor (int deck) const;
        void applyManualGrid (int deck, double bpm, double anchor);
        double audibleSecs[3] {};
        bool countedPlay[3] {};
        int refTick = 0;
        void applyAutoCues (int deck);
        void updateLibraryReference();
        void trackPlayCounts();
        bool ddjAudioDone = false;
        juce::String routedPair;                             // "enceintes|casque" configurés automatiquement
        void restoreDeckCues (int deck);

        // deck LIVE
        int liveDeck = -1;
        Track::Ptr liveTrack;
        juce::String liveSpotifyId;
        double liveNextAnalysis = 0, liveNextSpotifyCheck = 0;
        double liveAppliedBpm = -1, liveAppliedFirst = 0;
        bool liveAnalysing = false, liveCueSet = false;
        void liveTick();
        void analyseLive (bool final);

        void timerCallback() override;
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
        void scanMidiDevices();
        void drainRecorded();
        void buildTemplate();
        std::unique_ptr<juce::XmlElement> processorToXml (const char* tag, juce::AudioProcessor* p,
                                                          const juce::String& builtinId, const juce::PluginDescription* desc);
        std::unique_ptr<juce::AudioProcessor> processorFromXml (const juce::XmlElement& e, juce::String& builtinId,
                                                                std::unique_ptr<juce::PluginDescription>& desc);
        void createProcessorAsync (const LoadableItem& item, std::function<void (std::unique_ptr<juce::AudioProcessor>, juce::String)> done);
        juce::SpinLock captureLock;
    };
}

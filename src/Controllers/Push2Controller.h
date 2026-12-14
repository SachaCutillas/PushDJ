#pragma once
#include "../Core/Studio.h"
#include "Push2Display.h"

namespace pushdj
{
    // Contrôle complet de PushDJ depuis l'Ableton Push 2 (sans Ableton Live)
    class Push2Controller : private juce::MidiInputCallback, private juce::Timer
    {
    public:
        explicit Push2Controller (Studio& s);
        ~Push2Controller() override;

        void checkDevices();
        bool isConnected() const { return out != nullptr; }
        bool isDisplayConnected() const { return display.isConnected(); }
        juce::Image getFrame() const { return frame; }   // aperçu à l'écran de l'ordinateur
        void enterDJMode() { setDJMode (true); }
        // Mode DJ du Push ; fromApp = demandé par l'ordinateur (onglet DJ), sans renvoyer la demande
        void setDJMode (bool on, bool fromApp = false);
        bool isDJMode() const { return padMode == PadMode::DJ; }
        bool isLiveMode() const { return liveMode.load(); }       // mode LIVE (dans le mode DJ)
        bool isLiveVox() const { return liveMode.load() && liveVox.load(); }   // page VOIX du LIVE
        bool isLiveStems() const { return liveMode.load() && liveStems.load(); } // page STEMS du LIVE (morceau du deck + stems)
        int liveStemsDeck() const { return liveDeck.load(); }
        // Vue LIVE de l'onglet Push 2 : ce que fait chaque commande en mode LIVE (id : cc, 1000 + pad, 2000 + encodeur)
        struct LiveControlView { juce::String label, value; juce::Colour colour; int anim = 0; bool lit = false; };   // anim : 1 pulse, 2 clignote
        LiveControlView liveControlView (int id);
        juce::String liveControlHelp (int id);
        void toggleLiveFromApp();                                 // bouton de l'onglet Push 2 : entrer / sortir du LIVE
        void openStemsFromApp();                                  // bouton de l'onglet Push 2 : page STEMS (entre en LIVE si besoin)
        void liveSync() { liveUpdateMapping(); }                  // recalcule les notes des rangées du bas (vue LIVE)
        void flashMessage (const juce::String& s) { flash (s); }
        void clearFlash() { flashUntil = 0; }          // captures d'écran : sans message par-dessus
        bool forceHelp = false;            // capture d'écran de l'aide (tests)
        juce::Image renderNow() { render(); return frame; }
        void setDJPage (int p) { djPage = juce::jlimit (0, 12, p); }
        int getDJPage() const { return djPage; }
        bool outputsPage() const { return djPage == 4 && djOutputs; }          // page MIXER en mode SORTIES (2e appui)
        void simulateMidi (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }   // tests
        // tests : messages de LED qui partiraient vers le Push pendant n rafraîchissements (sans Push branché)
        // Test du chien de garde "Push muet" sur une sortie MIDI virtuelle (jamais le vrai Push) : 0 = tout bon
        int watchdogSelfTest();
        int countLedTraffic (int frames) { ledDryRun = true; ledMsgs = 0; if (frames > 3) ledHits.fill (0); for (int i = 0; i < frames; ++i) updateLeds(); ledDryRun = false; return ledMsgs; }
        std::array<int, 128> ledPads() const { return padLed; }
        float ledPower() const;
        int limitedBrightness() const;  // luminosité globale des LED après le limiteur d'alimentation (0..127)        // charge lumineuse estimée (1 = une LED d'une couleur à fond)
        juce::String ledHotspots() const { juce::String s; for (int i = 0; i < 256; ++i) if (ledHits[(size_t) i] > 5) s << (i < 128 ? "pad" : "cc") << (i & 127) << "=" << ledHits[(size_t) i] << " "; return s; }
        // Dernière commande touchée sur le Push (éditeur : "appuyez sur une commande pour la choisir")
        // cc = bouton, 1000 + pad (0 = bas gauche), 2000 + encodeur ; seq change à chaque contact
        std::atomic<int> lastControl { -1 }, lastControlSeq { 0 };
        // Éditeur visuel : nom du réglage (page, encodeur) du mode DJ
        juce::String djParamName (int page, int index);

        enum class PadMode { Session, Note, DJ };
        enum class Screen { Device, Mix, Clip, Browse, Scale, Setup, DJ };

        // CC des boutons (carte officielle Ableton)
        enum CC
        {
            TapTempo = 3, Metronome = 9, TempoEnc = 14, SwingEnc = 15,
            LowerRow = 20, Master = 28, StopClip = 29, Setup = 30, Layout = 31, Convert = 35,
            Scene1 = 36, Left = 44, Right = 45, Up = 46, Down = 47, Select = 48, Shift = 49,
            Note = 50, Session = 51, AddDevice = 52, AddTrack = 53, OctaveDown = 54, OctaveUp = 55,
            Repeat = 56, Accent = 57, Scale = 58, User = 59, Mute = 60, Solo = 61, PageLeft = 62, PageRight = 63,
            TrackEnc1 = 71, MasterEnc = 79, Play = 85, Record = 86, New = 87, Duplicate = 88, Automate = 89,
            FixedLength = 90, UpperRow = 102, Device = 110, Browse = 111, Mix = 112, Clip = 113,
            Quantize = 116, DoubleLoop = 117, Delete = 118, Undo = 119
        };

    private:
        // Cran logiciel : en passant par la valeur par défaut, l'encodeur s'y arrête et y reste
        // quelques crans (remise à 0 facile). slot = encodeur (une case par page / écran).
        float detent (int slot, float cur, float next, float def, float eps = 1.0e-4f);
        std::array<int, 192> detentHold {};
        Studio& studio;
        Project& project;
        std::unique_ptr<juce::MidiInput> in;
        std::unique_ptr<juce::MidiOutput> out;
        Push2Display display;
        juce::Image frame { juce::Image::ARGB, Push2Display::width, Push2Display::height, true };

        PadMode padMode = PadMode::Session;
        Screen screen = Screen::Device, screenBeforeBrowse = Screen::Device;
        bool shift = false, selectHeld = false, deleteHeld = false, duplicateHeld = false,
             muteHeld = false, soloHeld = false, stopHeld = false, accent = false;
        int trackOffset = 0, sceneOffset = 0;
        int octave = 3, scaleRoot = 0, scaleIndex = 0;
        bool autoScale = true;             // la gamme des pads suit la tonalité du set (deck MASTER)
        int autoKeyApplied = -2;
        void applySetKey (int key);
        bool isSliceLayout() const;        // canal sélectionné = sampler en mode slices : 64 pads de slices
        bool inKey = true;
        bool layoutAlt = false;            // Layout : variante de disposition des pads
        juce::File djPreviewFile;          // morceau en écoute au casque (bouton ECOUTER)
        int stepPage = 0, drumOffset = 0;
        int selectedStepNote = 60;
        int deviceIndex = 0, paramBank = 0;
        bool masterFocus = false;
        int mixPage = 0;
        int fixedIdx = 2;
        int ledBrightness = 127, displayBrightness = 255;
        float velocityCurve = 1.0f;
        std::array<int, 11> touchedEncoders {};
        juce::String flashText; juce::uint32 flashUntil = 0;
        const void* plannedSeen[2] { nullptr, nullptr };     // dernier morceau dont on a annoncé les enchaînements prévus
        double lastClockSent = -1;
        bool djShift = false;
        std::atomic<bool> shiftAtomic { false };

        // ---- Mode DJ (Push2DJ.cpp) ----
        int djPage = 0;                        // page des encodeurs (boutons du haut) ; 8 = GRILLE (SHIFT + LOOP)
        // Deck réglé par le touch strip et l'encodeur TEMPO : studio.tempoDeck (deck touché en dernier ; MUTE = A, SOLO = B)
        std::atomic<int> stripSent { -1 };     // dernière position affichée sur le touch strip
        std::atomic<bool> stripTouched { false };   // doigt sur le touch strip (note 12) : seules ces valeurs comptent
        std::atomic<int> stripStartVal { -1 };       // position du doigt au toucher (le tempo bouge en relatif, sans saut)
        float stripStartSlider = 0.0f;               // fader de tempo du deck au toucher
        void djStripTempo (int value14);
        void toggleStemsView();
        bool stemPadRow (int r, int c) const;
        // sensibilité des encodeurs : réglages continus 3 fois plus fins (on tourne plus, on gagne en précision) ;
        // les sélecteurs à crans et les JOG gardent leur vitesse
        static constexpr float knobFine = 0.33f;
        static float fine (int d) { return (float) d * knobFine; }
        bool djOutputs = false;                     // page 5 du haut : MIXER, 2e appui = SORTIES (casque, salle, DAW, OP-1)
        void openMixerPage();             // touch strip = tempo du deck touché en dernier (Push2DJ.cpp)
        // Réglage de boucle par deck : 0 = aucun, 1 = LOOP IN, 2 = LOOP OUT (flèches ◀ ▶ ▲ ▼)
        std::array<int, 2> loopAdjust { 0, 0 };
        std::array<juce::uint32, 2> loopAdjustMs {};
        bool loopInPending[2] { false, false };   // LOOP IN posé, en attente de LOOP OUT (le pad OUT clignote)
        bool djSamplesAlt = false;
        // Correspondance éditable (Studio::push2Map) : action d'un bouton, LEDs traduites
        bool remapping = false, ledCapture = false, ledDryRun = false;
        int ledMsgs = 0;
        // ---- alimentation du Push : limiteur de luminosité des LED + détection de redémarrage ----
        float ledBudget = 110.0f;              // charge lumineuse max (voir ledPower) avant de baisser la luminosité globale
        int sentBrightness = -1;               // luminosité globale réellement envoyée (0x06)
        int pushReboots = 0;
        bool runIdArmed = false;
        juce::uint32 lastStatsMs = 0, runIdSetMs = 0, lastReplyMs = 0, connectedMs = 0;
        int silentRetries = 0;
        std::atomic<int> statsSeq { 0 }, statsRun { -1 }, statsPower { -1 };
        std::atomic<int> midiInSeq { 0 };          // tout message reçu du Push (preuve de vie, en plus des réponses 0x1A)
        std::atomic<bool> sensingSeen { false };   // le Push envoie l'Active Sensing : on peut détecter son silence
        int midiInSeen = 0, brightnessSends = 0;
        bool silentReported = false;
        juce::uint32 lastGuardMs = 0, lastBrightMs = 0;
        int statsSeen = 0;
        void powerGuard();
        void reinitAfterReboot();
        std::array<int, 256> ledHits {};
        std::array<int, 128> capCc {}, capCcAnim {};
        std::array<bool, 128> capCcSet {};
        std::array<int, 64> capPad {}, capPadAnim {};
        void djRunAction (const juce::String& id, bool down);
        int djActionLed (const juce::String& id, int& anim);
        juce::String djUpperLabel (int i, const juce::String& def);             // LAYOUT : rangées du bas = slices / canaux 17-32
        std::array<std::atomic<int>, 64> djPressMode;   // mode de pad au moment de l'appui (relâché cohérent)
        bool djFastPad (int pad, int velocity);         // thread MIDI : pads de performance (latence minimale)
        void djOnPad (int pad, bool down);
        bool djOnButton (int cc, bool down);            // true si géré
        void djOnScene (int i);
        void djOnUpper (int i);
        void djOnLower (int i, bool down);
        void djLoopPad (int deck, int action);       // 0 IN, 1 OUT, 2 RELOOP/EXIT, 3 AUTO 4, 4 LOOP SYNC
        bool djLoopArrow (int cc);                   // flèches en réglage de boucle ; false = pas de réglage en cours
        void djOnEncoder (int index, int delta);
        void djLeds();
        void djRender (juce::Graphics& g);
        void djPadMapping (int pad, int& note, int& channel);
        // index : 0..7 encodeur de la page courante ; delta != 0 -> applique ; renvoie le libellé, la valeur, la position 0..1
        void djParam (int page, int index, int delta, juce::String* label, juce::String* value, float* norm, bool* bipolar);

        // ---- Mode LIVE (Push2Live.cpp) : pads LIVE dans le mode DJ (bouton SESSION), page d'encodeurs 13 ----
        std::atomic<bool> liveMode { false };
        std::atomic<int> liveBottom { 0 };               // rangées 5-8 : 0 CLAVIER, 1 MOTS, 2 CHOP AU CLAVIER, 3 ACCORDS
        std::atomic<bool> liveVox { false };             // page VOIX : les 64 pads = chops de la voix (32 phrases + 32 mots)
        std::atomic<bool> liveStems { false };           // page STEMS : le morceau d'un deck du début à la fin, stems ON / OFF
        std::atomic<int> liveDeck { 0 };                 // deck de la page STEMS (0 = A, 1 = B)
        std::array<int, 8> stemsAccum {};                // encodeurs à crans (saut) de la page STEMS
        void setStemsPage();                             // entre dans la page STEMS (deck MASTER ou celui qui a des stems)
        int stemsFirstBlock() const;                     // premier bloc de la page de pads (suit la lecture)
        void stemsPad (int pad, bool down);              // pads de la page STEMS (thread de messages)
        void stemsLeds();
        void stemsSceneLeds();
        int stemsLowerLed (int i);
        void stemsParam (int index, int delta, juce::String* label, juce::String* value, float* norm, bool* bipolar);
        void stemsRender (juce::Graphics&);
        LiveControlView stemsControlView (int id);
        juce::String stemsControlHelp (int id);
        int livePrevPage = 0, liveSynthAccum = 0;
        std::array<std::atomic<int>, 256> livePadNotes;  // 4 notes par pad (thread MIDI), -1 = aucune
        std::array<std::atomic<int>, 64> livePadCh;      // canal joué par le pad
        std::array<std::atomic<bool>, 64> liveDown;      // pad enfoncé (LEDs)
        std::array<std::array<int, 4>, 64> liveHeld;     // notes tenues par pad (thread MIDI)
        std::array<int, 64> liveHeldCh {};
        void setLiveMode (bool on);
        void liveUpdateMapping();
        bool liveFastPad (int pad, int velocity);        // thread MIDI
        bool liveOnButton (int cc, bool down);           // true si géré
        bool liveOnScene (int i);
        void liveOnLower (int i, bool down);
        void liveParam (int index, int delta, juce::String* label, juce::String* value, float* norm, bool* bipolar);
        void liveLeds();
        int liveLowerLed (int i);
        void liveSceneLeds();
        void liveRender (juce::Graphics& g);
        void voxRender (juce::Graphics&);
        void liveHelp (juce::Graphics& g);

        // Navigateur
        int browseCategory = 0, browseCursor = 0;
        bool browseNewChannel = false, browseForFx = false;
        juce::File browseDir;
        std::vector<LoadableItem> browseItems;
        void refreshBrowse();
        void browseAction (int button);

        // Pads (thread MIDI : notes à faible latence)
        std::array<std::atomic<int>, 64> padNote, padChannel;
        std::array<int, 64> padHeldNote {}, padHeldChannel {};
        std::array<bool, 64> padIgnored {};          // thread MIDI : appui sous le seuil (mode DJ) -> son relâchement est ignoré aussi
    public:
        std::atomic<int> lastPadVelocity { 0 };      // dernière vélocité d'un pad en mode DJ (affichée pour régler le seuil)
    private:
        std::array<bool, 128> notePressed {};

        // Cache des LEDs
        std::array<int, 128> padLed {}, ccLed {};
        std::array<int, 128> padAnim {}, ccAnim {};

        // MIDI
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
        void onMessage (const juce::MidiMessage& m);
        void onButton (int cc, bool down);
        void onEncoder (int index, int delta);
        void onEncoderTouch (int index, bool touched);
        void onPad (int pad, int velocity);
        void onSceneButton (int i);
        void onLowerButton (int i);
        void onUpperButton (int i);
        void onTouchStrip (int value14);
        void sendSysex (std::initializer_list<juce::uint8> data);
        void uploadPalette();
        void setPadLed (int pad, int color, int anim = 0);
        void setCcLed (int cc, int color, int anim = 0);
        void setTouchStripMode (bool djMode);

        // Logique
        void timerCallback() override;
        void updatePadMapping();
        void updateLeds();
        void render();
        void flash (const juce::String& s) { flashText = s; flashUntil = juce::Time::getMillisecondCounter() + (juce::uint32) juce::jlimit (1200, 4500, 600 + s.length() * 45); }
        // Aide : SHIFT maintenu seul (sans autre commande) affiche toutes les commandes du mode courant
        juce::uint32 shiftDownMs = 0; bool shiftUsed = false;
        bool helpVisible() const { return forceHelp || (shift && ! shiftUsed && juce::Time::getMillisecondCounter() - shiftDownMs > 350); }
        void paintHelp (juce::Graphics& g);
        Channel* channelAt (int column) const;
        int scaleNoteForPad (int row, int col) const;
        bool isInScale (int note) const;
        bool isRoot (int note) const { return ((note - scaleRoot) % 12 + 12) % 12 == 0; }
        juce::AudioProcessor* currentDevice (juce::String* name = nullptr);
        std::vector<std::pair<juce::String, juce::AudioProcessor*>> deviceChain();
        void tweakParam (juce::AudioProcessorParameter* p, int delta, int slot = -1);
        bool isDrumLayout() const;
        int colourIndex (juce::Colour c, int level = 0) const;

        void paintHeader (juce::Graphics& g, const juce::StringArray& labels, int y, int activeIndex);
        void paintKnob (juce::Graphics& g, juce::Rectangle<float> r, float v, juce::Colour c, bool bipolar = false);
    };
}

#pragma once
#include "../DJ/Library.h"

// MODE LIVE : un morceau découpé en 4 stems (demucs) x 8 sections, joué aux pads du Push par-dessus le set DJ.
//
//  Pré-traitement (LiveKitBuilder, en tâche de fond) :
//   1. le morceau est décodé par PushDJ (même décodage que les decks : la grille tombe juste) ;
//   2. demucs le sépare en drums / basse / voix / autres (synthés) ;
//   3. analyse : sections de 8 mesures (les répétitions fusionnées), tonalité et gamme sans la batterie,
//      accords mesure par mesure, chops de la voix ;
//   4. tout est rangé dans ~/Library/Application Support/PushDJ/Live/<id>/ (stems FLAC + kit.xml).
namespace pushdj
{
    namespace live
    {
        constexpr int numStems = 4;      // 0 drums, 1 basse, 2 voix, 3 synthés (autres)
        constexpr int numSections = 8;
        constexpr int numChops = 32;
        constexpr int numVoxPerKind = 32;   // mode VOIX : 32 phrases (rangées 1-4) + 32 mots (rangées 5-8)
        juce::String stemName (int s);                 // "DRUMS", "BASSE", "VOIX", "SYNTHES"
        juce::String sectionDisplayName (const juce::String& name);   // nom de section enregistré (français) -> langue de l'interface
        juce::String stemFileName (int s);             // "drums", "bass", "vocals", "other" (noms demucs)
        juce::Colour stemColour (int s);
    }

    // Un chop de la voix (mode VOIX) : une phrase (1 temps à 2 mesures) ou un mot / une syllabe (au plus 1 temps)
    struct LiveVox
    {
        double start = 0.0, len = 0.0;     // secondes dans le stem de voix (début = juste avant l'attaque)
        int kind = 0;                      // 0 phrase, 1 mot
        float db = -100.0f;                // niveau
        int section = -1;                  // colonne de la section d'où il vient (-1 : aucune)
    };

    // Un bloc du morceau (phrase de ~8 mesures, dans l'ordre du morceau) : la page STEMS suit la lecture bloc par bloc
    struct LiveBlock
    {
        int startBar = 0, endBar = 8;      // [startBar, endBar)
        int section = -1;                  // colonne de la section (-1 : bloc sans section, ex. silence)
    };

    // Un pad : une section d'un stem (boucle de `bars` mesures à partir de la mesure `startBar`)
    struct LiveClip
    {
        int startBar = -1;             // -1 = vide (le stem ne joue pas dans cette section)
        int bars = 8;
        bool isEmpty() const { return startBar < 0 || bars <= 0; }
    };

    struct LiveKit
    {
        juce::File source;             // le morceau d'origine
        juce::String title, artist;
        double bpm = 0.0;
        double firstBeat = 0.0;        // secondes : temps 1 de la première mesure (grille de la collection)
        double sampleRate = 44100.0;
        double duration = 0.0;
        int numBars = 0;
        int key = -1;                  // voir Keys (mesurée sans la batterie)
        int scale = 1;                 // gamme conseillée : index de la liste du Push (0 Major, 1 Minor, 2 Dorian...)
        float gainDb = 0.0f;           // auto-gain du morceau (même loudness que les decks)
        float stemGain = 1.0f;         // gain à réappliquer (stems normalisés à l'écriture si > 0 dBFS)
        std::array<juce::String, live::numSections> sectionNames;
        std::array<std::array<LiveClip, live::numSections>, live::numStems> clips;
        std::vector<int> chords;       // par mesure : accord (Keys : 0..11 majeur, 12..23 mineur), -1 = aucun
        int numChops = 0;              // chops de la voix (chops.flac : 32 cases égales, une par chop)
        juce::String synth;            // instrument de surcouche : "pushdj.synth" ou identifiant de plugin
        juce::String engine;           // séparation : "roformer" (BS-Roformer-SW) ou "demucs"
        std::vector<LiveBlock> blocks; // le morceau en blocs (de l'analyse) ; vide pour un ancien kit
        std::vector<LiveVox> vox;      // chops de la voix : phrases (kind 0) puis mots (kind 1), chacun dans l'ordre du morceau
        int voxCount (int kind) const { int c = 0; for (auto& v : vox) c += v.kind == kind ? 1 : 0; return c; }
        // case 0..31 = phrases, 32..63 = mots ; nullptr si vide
        const LiveVox* voxSlot (int slot) const
        {
            const int kind = slot / live::numVoxPerKind, idx = slot % live::numVoxPerKind;
            int c = 0;
            for (auto& v : vox) if (v.kind == kind && c++ == idx) return &v;
            return nullptr;
        }
        int version = 1;

        double barSeconds() const { return bpm > 0 ? 240.0 / bpm : 2.0; }
        double barStart (int bar) const { return firstBeat + bar * barSeconds(); }
        int chordAtBar (int bar) const { return juce::isPositiveAndBelow (bar, (int) chords.size()) ? chords[(size_t) bar] : -1; }

        juce::File dir() const { return dirFor (source); }
        juce::File stemFile (int s) const { return dir().getChildFile (live::stemFileName (s) + ".flac"); }
        juce::File chopsFile() const { return dir().getChildFile ("chops.flac"); }

        bool save() const;
        static std::unique_ptr<LiveKit> load (const juce::File& source);
        static juce::File rootDir();                        // ~/Library/Application Support/PushDJ/Live
        static juce::File dirFor (const juce::File& source);
        static bool exists (const juce::File& source);      // kit prêt (stems + analyse)
    };

    //==============================================================================
    // Préparation des kits en tâche de fond (une file : un morceau à la fois)
    class LiveKitBuilder : private juce::Thread
    {
    public:
        explicit LiveKitBuilder (Library& lib);
        ~LiveKitBuilder() override;

        static juce::File findDemucs();                     // ~/.local/bin/demucs (uv tool install demucs)
        static juce::File findSeparator();                  // ~/.local/bin/audio-separator (modèles RoFormer, bien meilleurs)
        static juce::File modelsDir();                      // ~/Library/Application Support/PushDJ/Models
        static bool hasSeparator() { return findSeparator().existsAsFile(); }
        static bool hasDemucs() { return findDemucs().existsAsFile() || hasSeparator(); }   // un moteur de séparation au moins
        static juce::String installHint();

        void enqueue (const juce::File& f);                 // sans effet si déjà en file ou prêt
        void reanalyse (const juce::File& f);               // refait l'analyse (sans refaire les stems)
        bool isQueued (const juce::File& f) const;
        juce::File current() const;                         // morceau en cours (vide si rien)
        float progress() const { return prog.load(); }      // 0..1 du morceau en cours
        juce::String stage() const;                         // "séparation des stems", "analyse"...
        int queueSize() const;

        // sur le thread de messages : kit prêt (ou erreur non vide)
        std::function<void (const juce::File&, const juce::String& error)> onDone;

        // Analyse seule (stems déjà présents) : construit le kit (utilisé aussi par les tests)
        static std::unique_ptr<LiveKit> analyse (const juce::File& source, const LibraryEntry& info,
                                                 const std::array<juce::AudioBuffer<float>, live::numStems>& stems,
                                                 double stemRate, juce::AudioBuffer<float>* chopsOut, juce::String& error);

    private:
        Library& library;
        juce::AudioFormatManager formats;
        mutable juce::CriticalSection lock;
        juce::Array<juce::File> queue, reanalyseOnly;
        juce::File working;
        juce::String stageText;
        std::atomic<float> prog { 0.0f };
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

        void run() override;
        juce::String build (const juce::File& f, bool analyseOnly);
    public:
        // Tout le pré-traitement d'un morceau (stems demucs ou existants si analyseOnly, analyse, kit.xml) ; erreur ou vide
        static juce::String makeKit (juce::AudioFormatManager& fm, const juce::File& f, const LibraryEntry& info, bool analyseOnly,
                                     std::function<void (const juce::String&, float)> setStage,
                                     std::function<void (float)> setProgress, std::function<bool()> cancelled);
    private:
        void setStage (const juce::String& s, float p);
    };

    // Charge un stem en mémoire comme un morceau de deck (grille du kit, sans forme d'onde)
    Track::Ptr loadStemTrack (const LiveKit& kit, int stem, juce::AudioFormatManager& fm);
}

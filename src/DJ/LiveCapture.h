#pragma once
#include "DJEngine.h"

namespace torna
{
    //==============================================================================
    // DECK LIVE : capture le son d'une autre application (Spotify, navigateur...) dans un deck.
    //
    // macOS 14.2+ (Core Audio process taps). Pendant la capture, l'application est coupée sur les
    // enceintes : on ne l'entend plus qu'à travers TornaDAW (deck, casque). Le morceau grandit au fil
    // de l'enregistrement et la tête de lecture du deck reste derrière : on peut pré-écouter, caler
    // (SYNC dès que le BPM est détecté), poser des cues et boucler sur ce qui est déjà capturé.
    struct LiveSource
    {
        juce::String key;                     // identifiant stable (chemin de l'application)
        juce::String name;                    // "Spotify", "Google Chrome"...
        bool playing = false;                 // produit du son en ce moment
        bool isSpotify = false;
        std::vector<juce::uint32> processObjects;   // objets "process" Core Audio (l'app + ses processus auxiliaires)
    };

    class LiveCapture
    {
    public:
        LiveCapture();
        ~LiveCapture();

        static bool isSupported();                        // macOS 14.2 ou plus récent
        static std::vector<LiveSource> listSources();     // applications qui utilisent l'audio (celles qui jouent d'abord)

        // Crée un morceau vide (capacité maxSeconds), lance la capture et renvoie le morceau ; nullptr + error en cas d'échec.
        Track::Ptr start (const LiveSource& src, double maxSeconds, juce::String& error);
        // Arrête l'enregistrement (le morceau garde ce qui a été capturé). La source RESTE COUPÉE sur les
        // enceintes : sinon la suite de Spotify / du navigateur partirait d'un coup sur la sortie par défaut du Mac.
        void stop();
        void release();                                   // rend le son à l'application (supprime le tap)
        bool isRunning() const;                           // enregistrement en cours
        bool isHolding() const;                           // la source est encore coupée par TornaDAW
        juce::String sourceName() const;
        bool heldSourcePlaying() const;                   // la source coupée produit encore du son (la libérer = sono !)
        Track::Ptr getTrack() const;
        double recordedSeconds() const;
        bool isFull() const;
        float level() const;                              // crête récente 0..1 (vu-mètre)
        double secondsSinceSignal() const;                // silence en cours (source en pause ?)

        // Recalcule l'échelle de la forme d'onde (centile 98 par bande, comme l'analyse des fichiers)
        void normaliseWaveform();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    //==============================================================================
    // Spotify (AppleScript, thread de messages uniquement). N'ouvre jamais Spotify s'il est fermé.
    namespace spotify
    {
        struct Info
        {
            bool ok = false;
            juce::String id, title, artist, state;        // state : "playing", "paused", "stopped"
            double duration = 0, position = 0;            // secondes
        };
        bool isRunning();
        Info current();
        Info restartAndPlay();                            // remet le morceau au début et lance la lecture
        void pause();
    }
}

#pragma once
#include "../Core/Common.h"
#include <unistd.h>

namespace torna
{
    // Écran couleur du Push 2 (960x160) via USB bulk (protocole Ableton documenté)
    // instance de test lancée à côté de l'application : elle ne touche jamais au vrai Push (LED, écran),
    // sinon deux TornaDAW le piloteraient en même temps
    inline bool isTestProcessForPush()
    {
        for (auto* v : { "TORNA_DJ_TEST", "TORNA_CLICK_TEST", "TORNA_SESSION_TEST", "TORNA_IMPORT", "TORNA_AUDIO_TEST", "TORNA_SNAPSHOT_DIR",
                         "TORNA_LIVE_TEST", "TORNA_LIVEKIT_TEST", "TORNA_LIVEKIT_BATCH", "TORNA_LIVEPANEL_TEST", "TORNA_PREP_TEST", "TORNA_GRID_TEST",
                         "TORNA_SAMPLER_TEST", "TORNA_SPLICE_TEST", "TORNA_PUSHMAP_TEST", "TORNA_GLIDE_TEST", "TORNA_LEDTRAFFIC_TEST", "TORNA_PLUGINSCAN_TEST", "TORNA_PUSHGUARD_TEST", "TORNA_AUTOMASTER_TEST", "TORNA_SNAPLIVE_TEST" })
            if (juce::SystemStats::getEnvironmentVariable (v, {}).isNotEmpty()) return true;
        return false;
    }

    // Journal du Push (connexions MIDI / écran, silences) : ~/Library/Logs/TornaDAW/push.log, pour comprendre un blocage après coup.
    // Appelable depuis n'importe quel fil ; jamais dans une instance de test ; le fichier repart à zéro au-delà de 512 Ko.
    inline void pushLog (const juce::String& what)
    {
        if (isTestProcessForPush()) return;
        static juce::CriticalSection lock;
        const juce::ScopedLock sl (lock);
        const auto f = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Logs/TornaDAW/push.log");
        f.getParentDirectory().createDirectory();
        if (f.getSize() > 512 * 1024) f.deleteFile();
        f.appendText (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S") + "  [pid " + juce::String ((int) ::getpid()) + "]  " + what + "\n");
    }

    class Push2Display : private juce::Thread
    {
    public:
        static constexpr int width = 960, height = 160;

        Push2Display();
        ~Push2Display() override;

        bool isConnected() const { return connected.load(); }
        void submit (const juce::Image& img);     // image ARGB 960x160 (thread UI)
        void blank();

    private:
        static constexpr int lineBytes = 2048;
        std::vector<juce::uint8> pending, sending;
        juce::CriticalSection frameLock;
        std::atomic<bool> connected { false }, hasFrame { false };
        void* ctx = nullptr;      // libusb_context*
        void* handle = nullptr;   // libusb_device_handle*
        int lastOpenError = 0;    // pour le journal : 1 = introuvable, 2 = interface occupée (une ligne par changement)

        void run() override;
        bool open();
        void close();
    };
}

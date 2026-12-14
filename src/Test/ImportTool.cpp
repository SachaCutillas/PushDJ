// Import d'un dossier de morceaux sans interface (développement / première installation) :
// PUSHDJ_IMPORT=<dossier> : ajoute à la collection, reprend les données Rekordbox trouvées, analyse tout, enregistre.
#include "../Core/Studio.h"

namespace pushdj
{
    int runImportTool (Studio& studio)
    {
        const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_IMPORT", {});
        if (dir.isEmpty()) return -1;
        auto& lib = *studio.library;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        lib.importFiles ({ juce::File (dir) });
        std::printf ("Collection : %d morceaux\nRekordbox : %s\n", lib.collectionSize(), lib.lastRekordboxReport.summary().toRawUTF8());
        std::fflush (stdout);
        int last = -1;
        for (;;)
        {
            juce::Thread::sleep (2000);
            lib.setSource ({ SourceKind::Collection, "Collection" });   // recalcule le nombre en attente
            const int p = lib.pendingAnalysis.load();
            if (p != last) { std::printf ("analyse : %d en attente (%s)\n", p, lib.analysingName().toRawUTF8()); std::fflush (stdout); last = p; }
            if (p == 0) break;
        }
        lib.saveNow();
        // résumé : tonalités, tempos
        std::map<juce::String, int> keys; int withBpm = 0, withKey = 0, n = 0;
        for (auto& e : lib.getEntries())
        {
            ++n;
            if (e.bpm > 0) ++withBpm;
            if (e.key >= 0) { ++withKey; ++keys[Keys::camelot (e.key)]; }
        }
        std::printf ("Termine en %.0f s : %d morceaux, %d avec BPM, %d avec tonalite\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, n, withBpm, withKey);
        for (auto& s : lib.getSources()) if (s.kind == SourceKind::Smart) std::printf ("  %s\n", s.name.toRawUTF8());
        return 0;
    }
}

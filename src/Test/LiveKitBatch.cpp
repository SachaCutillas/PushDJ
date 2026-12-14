// Préparation LIVE en lot (sans interface) : PUSHDJ_LIVEKIT_BATCH=<dossier>
//  Prépare le kit LIVE (stems RoFormer + analyse) de chaque morceau du dossier (sous-dossiers compris), un par un.
//  Les kits vont dans ~/Library/PushDJ/Live (hors projet : ils servent à tous les projets, après redémarrage).
//  Reprenable : un morceau déjà prêt est sauté ; un morceau interrompu est refait. La grille (BPM, premier temps)
//  vient de la collection (lue sans y toucher), sinon d'une analyse du morceau.
//  PUSHDJ_LIVEKIT_BATCH_REDO=1 : refait aussi les kits existants faits avec demucs (stems de moindre qualité).
#include "../Live/LiveKit.h"

namespace pushdj
{
    int runLiveKitBatch()
    {
        const auto path = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEKIT_BATCH", {});
        if (path.isEmpty()) return -1;
        const juce::File folder (path);
        const bool redoDemucs = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEKIT_BATCH_REDO", {}).isNotEmpty();
        auto log = [] (const juce::String& s)
        {
            std::printf ("[%s] %s\n", juce::Time::getCurrentTime().formatted ("%H:%M:%S").toRawUTF8(), s.toRawUTF8());
            std::fflush (stdout);
        };
        if (! folder.isDirectory()) { log ("dossier introuvable : " + path); return 1; }
        if (! LiveKitBuilder::hasDemucs()) { log (LiveKitBuilder::installHint()); return 1; }

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        // grille de la collection (lecture seule : l'application peut tourner en même temps)
        std::map<juce::String, LibraryEntry> known;
        if (auto x = juce::XmlDocument::parse (appDataDir().getChildFile ("collection.xml")))
            if (auto* col = x->getChildByName ("COLLECTION"))
                for (auto* t : col->getChildWithTagNameIterator ("T"))
                {
                    LibraryEntry e;
                    e.file = juce::File (t->getStringAttribute ("path"));
                    e.title = t->getStringAttribute ("title");
                    e.artist = t->getStringAttribute ("artist");
                    e.bpm = t->getDoubleAttribute ("bpm");
                    e.firstBeat = t->getDoubleAttribute ("first");
                    e.key = t->getIntAttribute ("key", -1);
                    e.lufs = (float) t->getDoubleAttribute ("lufs", -100.0);
                    e.peak = (float) t->getDoubleAttribute ("peak", 1.0);
                    e.analysed = t->getBoolAttribute ("analysed");
                    known[e.file.getFullPathName()] = e;
                }

        juce::Array<juce::File> files;
        for (const auto& f : folder.findChildFiles (juce::File::findFiles, true))
            if (fm.findFormatForFileExtension (f.getFileExtension()) != nullptr && ! f.getFileName().startsWithChar ('.'))
                files.add (f);
        struct ByName { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFullPathName().compareNatural (b.getFullPathName()); } };
        ByName cmp;
        files.sort (cmp);
        log (juce::String (files.size()) + " morceau(x) dans " + folder.getFullPathName() + "  ->  kits dans " + LiveKit::rootDir().getFullPathName()
             + "  (moteur : " + (LiveKitBuilder::hasSeparator() ? "RoFormer" : "demucs") + ")");

        int done = 0, skipped = 0, failed = 0;
        juce::StringArray errors;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < files.size(); ++i)
        {
            const auto& f = files.getReference (i);
            const juce::String head = "[" + juce::String (i + 1) + "/" + juce::String (files.size()) + "] " + f.getFileNameWithoutExtension();
            if (LiveKit::exists (f))
            {
                auto old = LiveKit::load (f);
                if (old != nullptr && ! (redoDemucs && old->engine == "demucs")) { log (head + " : deja pret"); ++skipped; continue; }
            }
            LibraryEntry info;
            if (auto it = known.find (f.getFullPathName()); it != known.end()) info = it->second;
            info.file = f;
            if (info.bpm <= 0 || ! info.analysed)
            {
                if (auto t = loadTrack (f, fm))
                {
                    info.bpm = t->bpm; info.firstBeat = t->firstBeat;
                    if (info.key < 0) info.key = t->key;
                    info.lufs = t->lufs; info.peak = t->peak;
                    if (info.title.isEmpty()) { info.title = t->title; info.artist = t->artist; }
                    info.analysed = true;
                }
            }
            if (info.bpm <= 0) { log (head + " : ECHEC tempo introuvable"); errors.add (f.getFileName() + " : tempo introuvable"); ++failed; continue; }
            log (head + "  (" + juce::String (info.bpm, 2) + " BPM" + (known.count (f.getFullPathName()) ? ", grille de la collection)" : ", grille analysee)"));
            const auto ts = juce::Time::getMillisecondCounterHiRes();
            juce::String lastStage;
            const auto err = LiveKitBuilder::makeKit (fm, f, info, false,
                                                      [&] (const juce::String& st, float) { if (st != lastStage) { lastStage = st; log ("      " + st); } },
                                                      [] (float) {}, [] { return false; });
            const double secs = (juce::Time::getMillisecondCounterHiRes() - ts) / 1000.0;
            if (err.isEmpty())
            {
                ++done;
                auto k = LiveKit::load (f);
                log ("      OK en " + juce::String (secs, 0) + " s"
                     + (k != nullptr ? "  -  " + Keys::name (k->key) + ", " + juce::String ((int) k->blocks.size()) + " blocs, "
                                       + juce::String (k->voxCount (0)) + " phrases / " + juce::String (k->voxCount (1)) + " mots, stems " + k->engine
                                     : juce::String()));
            }
            else { ++failed; errors.add (f.getFileName() + " : " + err); log ("      ECHEC : " + err); }
            const int left = files.size() - i - 1;
            if (done > 0 && left > 0)
            {
                const double per = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 / (done + failed);
                log ("      reste environ " + juce::String (juce::roundToInt (per * left / 60.0)) + " min");
            }
        }
        log ("FINI : " + juce::String (done) + " prepare(s), " + juce::String (skipped) + " deja pret(s), " + juce::String (failed) + " echec(s)  en "
             + juce::String (juce::roundToInt ((juce::Time::getMillisecondCounterHiRes() - t0) / 60000.0)) + " min");
        for (auto& e : errors) log ("  " + e);
        return failed == 0 ? 0 : 1;
    }
}

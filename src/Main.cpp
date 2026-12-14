#include "DJ/SpliceLibrary.h"
#include "Core/PluginScan.h"
#include "Core/LegacyMigration.h"
#include "UI/MainComponent.h"
#include "Controllers/Push2Controller.h"
#include "Live/LiveSet.h"
#include "UI/PrepView.h"
#include "Engine/MacAudioDevices.h"

namespace pushdj { int runGridTest(); int runLiveSelfTest(); int runDJSelfTest(); int runSessionSelfTest (Studio&); int runImportTool (Studio&); int runLiveKitTest(); int runLiveKitBatch(); }

namespace pushdj
{
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (Studio& s)
            : DocumentWindow ("PushDJ", Theme::bg, juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            content = new MainComponent (s);
            setContentOwned (content, false);
            setResizable (true, false);
            setResizeLimits (1100, 680, 16000, 16000);
            auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            setBounds (area.reduced (std::max (0, (area.getWidth() - 1800) / 2), std::max (0, (area.getHeight() - 1120) / 2)).reduced (10));
            setVisible (true);
            content->grabKeyboardFocus();
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        MainComponent* content = nullptr;
    };
}

class PushDJApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "PushDJ"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return pushdj::isPluginScanChild() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_GLIDE_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LEDTRAFFIC_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PUSHGUARD_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_AUTOMASTER_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPLIVE_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PLUGINSCAN_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_DJ_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_CLICK_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_GRID_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVE_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEKIT_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEKIT_BATCH", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEPANEL_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SESSION_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_IMPORT", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_AUDIO_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PREP_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SPLICE_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SAMPLER_TEST", {}).isNotEmpty() || juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PUSHMAP_TEST", {}).isNotEmpty(); }

    void initialise (const juce::String& commandLine) override
    {
        pushdj::migrateFromTornaDAW();   // ancien nom du logiciel : données déplacées une fois pour toutes
        if (const int r = pushdj::runPluginScanChild(); r >= 0) { setApplicationReturnValue (r); quit(); return; }   // copie qui scanne un plugin
        if (const int r = pushdj::runGridTest(); r >= 0) { setApplicationReturnValue (r); quit(); return; }
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PLUGINSCAN_TEST", {}).isNotEmpty())
        {
            // test (développement) : scan hors processus de tous les VST3, sans toucher aux réglages
            juce::AudioPluginFormatManager fm; fm.addDefaultFormats();
            juce::KnownPluginList list; list.setCustomScanner (std::make_unique<pushdj::OutOfProcessPluginScanner>());
            for (auto* f : fm.getFormats())
            {
                if (f->getName() != juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PLUGINSCAN_TEST", "VST3")) continue;
                juce::PluginDirectoryScanner sc (list, *f, f->getDefaultLocationsToSearch(), true, juce::File(), false);
                juce::String name; const auto t0 = juce::Time::getMillisecondCounter();
                while (sc.scanNextFile (true, name)) std::printf ("  %s\n", name.toRawUTF8());
                std::printf ("%s : %d plugin(s) trouve(s), %d fichier(s) sans plugin en %.0f s\n", f->getName().toRawUTF8(), list.getNumTypes(),
                             sc.getFailedFiles().size(), (juce::Time::getMillisecondCounter() - t0) / 1000.0);
                for (auto& x : sc.getFailedFiles()) std::printf ("  aucun plugin utilisable (Intel seul ?) : %s\n", x.toRawUTF8());
            }
            quit(); return;
        }
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SPLICE_TEST", {}).isNotEmpty())
        {
            // test (développement) : bibliothèque Splice locale
            const auto all = pushdj::SpliceLibrary::scan();
            std::printf ("Splice : %s, %d son(s)\n", pushdj::SpliceLibrary::isInstalled() ? "installe" : "absent", (int) all.size());
            for (auto& x : all)
                std::printf ("%-5s %-6s %5.0f %-4s %-28.28s %s\n", x.isLoop ? "LOOP" : "SHOT", x.category.toRawUTF8(), x.bpm,
                             x.key >= 0 ? pushdj::Keys::camelot (x.key).toRawUTF8() : "-", x.pack.toRawUTF8(), x.name.toRawUTF8());
            quit(); return;
        }
        if (const int r = pushdj::runDJSelfTest(); r >= 0) { setApplicationReturnValue (r); quit(); return; }
        if (const int r = pushdj::runLiveSelfTest(); r >= 0) { setApplicationReturnValue (r); quit(); return; }
        if (const int r = pushdj::runLiveKitTest(); r >= 0) { setApplicationReturnValue (r); quit(); return; }
        if (const int r = pushdj::runLiveKitBatch(); r >= 0) { setApplicationReturnValue (r); quit(); return; }   // préparation LIVE en lot
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_AUDIO_TEST", {}).isNotEmpty())
        {
            // test (développement) : cartes son et création de la carte agrégée DJ
            const pushdj::macaudio::OutputDevice* spk = nullptr; const pushdj::macaudio::OutputDevice* hp = nullptr;
            const auto devs = pushdj::macaudio::outputDevices();
            for (auto& d : devs)
            {
                std::printf ("%-32s %-40s out %d in %d%s\n", d.name.toRawUTF8(), d.uid.toRawUTF8(), d.outputs, d.inputs, d.isAggregate ? " (agregat)" : "");
                if (d.name.containsIgnoreCase ("Scarlett")) spk = &d;
                if (d.uid.startsWith ("BuiltIn")) hp = &d;
            }
            if (spk != nullptr && hp != nullptr)
            {
                juce::String name; int mainOuts = 0;
                const auto err = pushdj::macaudio::createDJAggregate (spk->uid, hp->uid, name, mainOuts);
                std::printf ("agregat : %s (%s), sorties enceintes %d\n", err.isEmpty() ? "OK" : err.toRawUTF8(), name.toRawUTF8(), mainOuts);
                juce::AudioDeviceManager dm;
                dm.initialise (0, 4, nullptr, false);
                for (auto* t : dm.getAvailableDeviceTypes()) { t->scanForDevices(); for (auto& n : t->getDeviceNames (false)) std::printf ("  JUCE %s : %s\n", t->getTypeName().toRawUTF8(), n.toRawUTF8()); }
            }
            quit(); return;
        }
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        studio = std::make_unique<pushdj::Studio>();
        if (const int r = pushdj::runSessionSelfTest (*studio); r >= 0) { setApplicationReturnValue (r); quit(); return; }
        if (const int r = pushdj::runImportTool (*studio); r >= 0) { setApplicationReturnValue (r); quit(); return; }
        window = std::make_unique<pushdj::MainWindow> (*studio);
        const auto f = juce::File (commandLine.unquoted().trim());
        if (commandLine.isNotEmpty() && f.hasFileExtension ("pushdj;tdaw") && f.existsAsFile()) studio->loadProject (f);
        runSelfTest();
    }

    // Mode test (développement) : PUSHDJ_SNAPSHOT_DIR=<dossier> exporte une image de chaque vue puis quitte.
    // PUSHDJ_TEST_TRACK_A / _B : morceaux à charger sur les decks.
    // Mode test (développement) : PUSHDJ_PREP_TEST=<morceau> ouvre le lecteur de l'onglet Préparation (muet) et
    // y envoie de vrais clics souris (PLAY, glisser sur la forme d'onde), puis affiche l'état du deck et quitte.
    template <typename T> static T* findChildOfType (juce::Component* c)
    {
        if (auto* t = dynamic_cast<T*> (c)) return t;
        for (auto* ch : c->getChildren()) if (auto* r = findChildOfType<T> (ch)) return r;
        return nullptr;
    }
    static juce::Button* findButton (juce::Component* c, const juce::String& text)
    {
        if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText() == text) return b;
        for (auto* ch : c->getChildren()) if (auto* r = findButton (ch, text)) return r;
        return nullptr;
    }
    void mouse (juce::Component& target, juce::Point<int> local, bool down)
    {
        auto* peer = window->getPeer();
        const auto pt = peer->getComponent().getLocalPoint (&target, local).toFloat();
        peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, pt,
                                down ? juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier) : juce::ModifierKeys(),
                                juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, juce::Time::currentTimeMillis());
    }
    void runPrepTest (const juce::String& track)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        auto& k = studio->dj.deckP;
        auto state = [this, &k, log] (const juce::String& what)
        {
            log (what + " : piste " + juce::String (k.hasTrack() ? 1 : 0) + "  playing " + juce::String (k.playing.load() ? 1 : 0)
                 + "  pos " + juce::String (k.positionSeconds(), 3) + " blocs audio " + juce::String ((int) studio->engine.callbackCount.load()) + "  carte " + (studio->deviceManager.getCurrentAudioDevice() ? studio->deviceManager.getCurrentAudioDevice()->getName() + " outs " + juce::String (studio->deviceManager.getCurrentAudioDevice()->getActiveOutputChannels().countNumberOfSetBits()) : juce::String ("-"))
                 + "  audio " + juce::String (studio->deviceManager.getCurrentAudioDevice() != nullptr && studio->deviceManager.getCurrentAudioDevice()->isPlaying() ? 1 : 0));
        };
        k.trim = -100.0f;      // muet
        {
            auto prev = studio->onStatus;
            studio->onStatus = [prev, log] (const juce::String& m) { log ("[status] " + m); if (prev) prev (m); };
        }
        window->content->showView (8);
        studio->prepListen (juce::File (track));
        juce::Timer::callAfterDelay (3000, [this, state, log]
        {
            state ("apres Ecouter (3 s)");
            auto* player = findChildOfType<pushdj::PrepPlayer> (window->content);
            if (player == nullptr || ! player->isShowing()) { log ("lecteur introuvable / cache"); quit(); return; }
            log ("lecteur " + player->getScreenBounds().toString());
            auto* play = findButton (player, "PAUSE");
            if (play == nullptr) play = findButton (player, "PLAY");
            if (play == nullptr) { log ("bouton PLAY introuvable"); quit(); return; }
            auto* hit = window->content->getComponentAt (window->content->getLocalPoint (play, play->getLocalBounds().getCentre()));
            log ("sous le bouton PLAY : " + (hit != nullptr ? juce::String (typeid (*hit).name()) + " '" + hit->getName() + "'" : juce::String ("rien")));
            mouse (*play, play->getLocalBounds().getCentre(), true);
            mouse (*play, play->getLocalBounds().getCentre(), false);
            juce::Timer::callAfterDelay (1000, [this, state, log, player]
            {
                state ("apres clic PLAY (1 s)");
                auto* zoom = findChildOfType<pushdj::WaveformZoom> (player);
                auto* hit = window->content->getComponentAt (window->content->getLocalPoint (zoom, zoom->getLocalBounds().getCentre()));
                log ("sous la forme d'onde : " + (hit != nullptr ? juce::String (typeid (*hit).name()) : juce::String ("rien")));
                const auto c = zoom->getLocalBounds().getCentre();
                mouse (*zoom, c, true);
                for (int i = 1; i <= 10; ++i) { mouse (*zoom, c.translated (-i * 30, 0), true); juce::Thread::sleep (15); }
                mouse (*zoom, c.translated (-300, 0), false);
                juce::Timer::callAfterDelay (500, [this, state, log, player]
                {
                    state ("apres glisser de 300 px vers la gauche");
                    auto* ov = findChildOfType<pushdj::WaveformOverview> (player);
                    auto& k = studio->dj.deckP;
                    mouse (*ov, { ov->getWidth() / 2, ov->getHeight() / 2 }, true);
                    mouse (*ov, { ov->getWidth() / 2, ov->getHeight() / 2 }, false);
                    log ("clic au milieu de la mini forme d'onde : curseur affiche a " + juce::String (k.targetSeconds(), 1) + " s (morceau "
                         + juce::String (k.getTrack()->lengthSeconds(), 1) + " s)");
                    juce::Timer::callAfterDelay (200, [this, state, player] { state ("200 ms apres"); runPrepBpmTest (player); });
                });
            });
        });
    }

    // Suite du test Préparation : BPM corrigé à la main (TEMPS 1 ICI, FIN MESURE ICI, AFFINER ICI) par de vrais clics.
    // Le "vrai" BPM simulé = 2/3 de la grille actuelle (morceau ternaire compté trop vite). Collection : PUSHDJ_LIBRARY_DIR.
    void runPrepBpmTest (pushdj::PrepPlayer* player)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        auto& k = studio->dj.deckP;
        auto t = k.getTrack();
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIBRARY_DIR", {}).isEmpty() || t == nullptr || t->bpm <= 0)
        { log ("BPM manuel : saute (PUSHDJ_LIBRARY_DIR manquant ou pas de grille)"); quit(); return; }
        if (k.playing.load()) k.playPause();
        auto click = [this] (juce::Component* p, const juce::String& text)
        {
            if (auto* b = findButton (p, text)) { mouse (*b, b->getLocalBounds().getCentre(), true); mouse (*b, b->getLocalBounds().getCentre(), false); return true; }
            return false;
        };
        const double bpmTrue = t->bpm * 2.0 / 3.0, bar = 240.0 / bpmTrue;
        const double anchor = t->firstBeat + 240.0 / t->bpm * 8.0 + 0.0123;     // pas sur la grille actuelle
        auto fails = std::make_shared<int> (0);
        auto check = [log, fails] (const juce::String& what, bool ok) { log ("  " + what + "  " + (ok ? "ok" : "ECHEC")); if (! ok) ++*fails; };
        log ("BPM manuel : grille " + juce::String (t->bpm, 3) + " BPM, vrai BPM simule " + juce::String (bpmTrue, 3));
        k.seekSeconds (anchor);
        juce::Timer::callAfterDelay (250, [=, &k]
        {
            check ("bouton TEMPS 1 ICI", click (player, "TEMPS 1 ICI"));
            k.seekSeconds (anchor + bar + 0.008);           // fin de la 1re mesure, placée 8 ms trop tard
            juce::Timer::callAfterDelay (250, [=, &k]
            {
                check ("bouton FIN MESURE ICI", click (player, "FIN MESURE ICI"));
                auto t1 = k.getTrack();
                const double b1 = t1->bpm;
                log ("  apres FIN MESURE : " + juce::String (b1, 3) + " BPM (attendu ~" + juce::String (240.0 / (bar + 0.008), 3) + ")");
                check ("BPM d'une mesure a 1 % pres", std::abs (b1 / bpmTrue - 1.0) < 0.01);
                k.seekSeconds (anchor + 32.0 * bar + 0.004);    // 32 mesures plus loin, placé 4 ms trop tard
                juce::Timer::callAfterDelay (250, [=, &k]
                {
                    check ("bouton AFFINER ICI", click (player, "AFFINER ICI"));
                    auto t2 = k.getTrack();
                    const double b2 = t2->bpm;
                    log ("  apres AFFINER : " + juce::String (b2, 4) + " BPM (vrai " + juce::String (bpmTrue, 4) + ")");
                    check ("BPM affine a 0,01 pres", std::abs (b2 - bpmTrue) < 0.01);
                    const double nb = (anchor - t2->firstBeat) / (240.0 / b2);
                    check ("le TEMPS 1 pose reste un temps 1 de la grille", std::abs (nb - std::round (nb)) < 0.001);
                    const auto e = studio->library->info (t2->file);
                    check ("collection : BPM enregistre et grille marquee corrigee", std::abs (e.bpm - b2) < 1e-6 && e.gridEdited);
                    // saisie manuelle (menu clic droit de la liste)
                    studio->setTrackBpm (t2->file, 97.0);
                    check ("Saisir le BPM : deck et collection a 97", std::abs (k.getTrack()->bpm - 97.0) < 1e-9
                                                                     && std::abs (studio->library->info (t2->file).bpm - 97.0) < 1e-9);
                    // ---- BPM DE JEU (fiche du morceau) : 97 -> 90, chargé à 90 sur un deck, hauteur inchangée ----
                    const auto f = t2->file;
                    auto* insp = findChildOfType<pushdj::TrackInspector> (window->content);
                    if (insp != nullptr) insp->show (studio->library->info (f));
                    k.keyLock = false;
                    studio->setTrackPlayBpm (f, 91.0);
                    const auto bpmNow = [this] (pushdj::Deck& d) { return d.effectiveBpm (studio->project.bpm.load()); };
                    check ("BPM DE JEU 91 : collection (BPM d'origine 97 garde)", std::abs (studio->library->info (f).playBpm - 91.0) < 1e-9
                                                                                && std::abs (studio->library->info (f).bpm - 97.0) < 1e-9);
                    check ("lecteur de preparation a 91 BPM, Master Tempo (hauteur inchangee)", std::abs (bpmNow (k) - 91.0) < 0.01 && k.keyLock.load());
                    if (insp != nullptr) insp->show (studio->library->info (f));
                    auto press = [] (juce::Component* p, const juce::String& text)     // action du bouton (sans passer par la souris)
                    {
                        if (auto* b = p != nullptr ? findButton (p, text) : nullptr) if (b->onClick) { b->onClick(); return true; }
                        return false;
                    };
                    check ("bouton - 1 de la fiche", press (insp, "- 1"));
                    check ("BPM DE JEU : 91 -> 90", std::abs (studio->library->info (f).playBpm - 90.0) < 1e-9 && std::abs (bpmNow (k) - 90.0) < 0.01);
                    check ("liste / filtres : BPM de reference 90", std::abs (studio->library->info (f).refBpm() - 90.0) < 1e-9);
                    auto& A = studio->dj.deckA;
                    A.fader = 0.0f; A.keyLock = false; A.tempoSlider = 0.0f;
                    studio->loadDeck (0, f);
                    juce::Timer::callAfterDelay (3000, [=, &k, &A]
                    {
                        log ("  deck A charge : " + juce::String (bpmNow (A), 3) + " BPM (origine " + juce::String (A.getTrack() != nullptr ? A.getTrack()->bpm : 0.0, 2) + ")");
                        check ("charge sur le deck A : directement a 90 BPM, Master Tempo", A.getTrack() != nullptr && std::abs (bpmNow (A) - 90.0) < 0.01 && A.keyLock.load());
                        auto* insp2 = findChildOfType<pushdj::TrackInspector> (window->content);
                        if (insp2 != nullptr) insp2->show (studio->library->info (f));
                        auto* bo = insp2 != nullptr ? findButton (insp2, "ORIGINE") : nullptr;
                        if (bo != nullptr && bo->onClick) bo->onClick();
                        check ("bouton ORIGINE de la fiche", bo != nullptr);
                        check ("ORIGINE : plus de BPM de jeu, lecteur et deck A (a l'arret) reviennent a 97",
                               studio->library->info (f).playBpm == 0.0 && std::abs (bpmNow (k) - 97.0) < 0.01 && std::abs (bpmNow (A) - 97.0) < 0.01);
                        log (juce::String ("BPM MANUEL + BPM DE JEU : ") + (*fails == 0 ? "TOUT OK" : juce::String (*fails) + " ECHEC(S)"));
                        quit();
                    });
                });
            });
        });
    }

    // suite de PUSHDJ_SAMPLER_TEST : KSHMR Vol. 4 (FL Studio) dans l'arborescence, boucle au tempo du MASTER sans changer la hauteur
    void runSamplerTreeTest (pushdj::DJSamplerPanel& sp, std::function<void (const juce::String&)> log)
    {
        int bad = 0;
        auto check = [&] (bool ok, const juce::String& what) { if (! ok) ++bad; log ("  " + what + (ok ? "  ok" : "  ECHEC")); };
        const auto packs = pushdj::SpliceLibrary::bundledPacks();
        check (! packs.isEmpty(), "KSHMR Vol. 4 trouve : " + (packs.isEmpty() ? juce::String ("non") : packs[0].getFullPathName()));
        if (packs.isEmpty()) { log ("ARBORESCENCE : " + juce::String (bad) + " ECHEC(S)"); return; }
        const auto k = packs[0];
        int n = 0, loops = 0, withBpm = 0, withKey = 0;
        const pushdj::LoopSample* bassLoop = nullptr;
        for (auto& x : sp.sounds())
            if (x.file.isAChildOf (k))
            {
                ++n; loops += x.isLoop; withBpm += x.bpm > 0; withKey += x.key >= 0;
                if (bassLoop == nullptr && x.isLoop && x.key >= 0 && x.name.contains ("Bass Loop")) bassLoop = &x;
            }
        check (n > 6000, "sons KSHMR : " + juce::String (n) + " (" + juce::String (loops) + " boucles, " + juce::String (withBpm) + " avec BPM, " + juce::String (withKey) + " avec tonalite)");
        sp.openFolder ({});
        int kr = -1;
        for (int r = 0; r < sp.numRows(); ++r) { log ("  racine : " + sp.rowText (r)); if (sp.rowText (r).startsWith ("[KSHMR Vol. 4]")) kr = r; }
        check (kr >= 0, "KSHMR Vol. 4 = un dossier a la racine");
        sp.clickRow (kr);
        check (sp.currentFolder() == k, "clic : dans KSHMR Vol. 4");
        juce::StringArray sub;
        for (int r = 0; r < sp.numRows(); ++r) sub.add (sp.rowText (r));
        log ("  " + sub.joinIntoString (" | "));
        check (sub[0] == ".." && sub.joinIntoString ("|").contains ("[Drum Loops]") && sub.joinIntoString ("|").contains ("[Synths]"), "sous-dossiers (Drum Loops, Synths...) + retour");
        sp.openFolder (k.getChildFile ("Synths/BASS - Loops"));
        juce::StringArray snd;
        for (int r = 0; r < std::min (5, sp.numRows()); ++r) snd.add (sp.rowText (r));
        log ("  BASS - Loops : " + juce::String (sp.numRows() - 1) + " sons : " + snd.joinIntoString (" | "));
        check (sp.numRows() > 10 && sp.rowText (1).contains ("LOOP"), "sons du dossier BASS - Loops (boucles avec BPM)");
        sp.clickRow (0);
        check (sp.currentFolder() == k.getChildFile ("Synths"), "retour : dossier parent (Synths)");
        sp.clickRow (0); sp.clickRow (0);
        check (sp.currentFolder() == juce::File(), "retour x2 : racine");
        if (bassLoop != nullptr)
        {
            sp.setLoopSound (2, bassLoop->file);
            bool found = false;
            for (auto& c : studio->project.channels)
                if (studio->project.sessionSlot (c->id, 2) >= 0)
                    if (auto* s = dynamic_cast<pushdj::SamplerProcessor*> (c->processor.get()))
                    {
                        found = true;
                        check (s->isWarp() && ! s->isKeyFollow() && s->keyTranspose() == 0,
                               "boucle 3 <- " + bassLoop->name + " : etiree au tempo (warp " + juce::String ((int) s->isWarp()) + "), hauteur d'origine (transpo " + juce::String (s->keyTranspose()) + ")");
                    }
            check (found, "boucle 3 posee");
            if (auto smp = studio->loadSample (bassLoop->file); smp != nullptr && smp->loopBpm > 0)
            {
                const double rate = studio->project.bpm.load() / smp->loopBpm;
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                auto st = pushdj::stretchedCopy (*smp, rate);
                const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                const double want = smp->buffer.getNumSamples() / rate;
                check (st != nullptr && std::abs (st->buffer.getNumSamples() - want) < 2.0 && st->buffer.getMagnitude (0, st->buffer.getNumSamples()) > 0.01f,
                       "ecoute au tempo : " + juce::String (smp->loopBpm, 0) + " -> " + juce::String (studio->project.bpm.load(), 2) + " BPM, "
                       + juce::String (smp->lengthSeconds(), 2) + " s -> " + (st != nullptr ? juce::String (st->lengthSeconds(), 2) : juce::String ("?")) + " s en " + juce::String (ms, 0) + " ms");
            }
        }
        else check (false, "boucle de basse KSHMR avec tonalite");
        log (bad == 0 ? "ARBORESCENCE + BOUCLES KSHMR : TOUT OK" : "ARBORESCENCE + BOUCLES KSHMR : " + juce::String (bad) + " ECHEC(S)");
    }

    // Mode test (développement) : PUSHDJ_SAMPLER_TEST=<morceau> : deck A MASTER (muet), boucle Splice + pattern du DAW
    // lancés depuis l'onglet SAMPLER & BOUCLES, puis vérifie qu'elles jouent au tempo du deck. PUSHDJ_SNAPSHOT_DIR : image.
    void runSamplerTest (const juce::String& track)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        {
            auto prev = studio->onStatus;
            studio->onStatus = [prev, log] (const juce::String& m) { log ("[status] " + m); if (prev) prev (m); };
        }
        studio->dj.dawOnMaster = false;          // muet : le DAW ne sort pas
        studio->dj.deckA.trim = -100.0f;
        window->content->showView (2);
        auto* dj = findChildOfType<pushdj::DJView> (window->content);
        dj->showSampler (true);
        auto& sp = dj->samplerPanel();
        studio->loadDeck (0, juce::File (track), [this] { studio->deckToMaster (0); studio->dj.deckA.playPause(); });
        // noms de fichiers (KSHMR, Splice...) -> BPM, tonalité, boucle / one-shot
        {
            int bad = 0;
            auto chk = [&] (const juce::String& name, int bpm, int key, bool loop)
            {
                const auto x = pushdj::SpliceLibrary::fromFileName (juce::File ("/tmp/x/" + name + ".wav"));
                const bool ok = (int) x.bpm == bpm && (key < -1 || x.key == key) && x.isLoop == loop;
                if (! ok) ++bad;
                log ("  nom \"" + name + "\" -> " + (x.isLoop ? "LOOP " : "SHOT ") + juce::String ((int) x.bpm) + " BPM, ton " + juce::String (x.key) + (ok ? "  ok" : "  ECHEC"));
            };
            chk ("KSHMR Synth Bass Loop 35 (130, E)", 130, 4, true);
            chk ("KSHMR Acoustic Drum Loop 01 - 80BPM", 80, -2, true);
            chk ("KSHMR Chest Kick 82", 0, -2, false);
            chk ("KSHMR Lyric Hook Loop 07 - Damn You're Cold (Em, 120)", 120, 16, true);
            chk ("KSHMR Friends - Zedd - 093 BPM - Good Thing - Chime Noise Riser", 93, -2, true);
            chk ("KSHMR Friends - Marnik - DR - 'Bella Ciao' Fill 145 Bpm", 145, -2, true);
            chk ("KSHMR Flute One Shot 17 (E)", 0, 4, false);
            chk ("KSHMR Pop SS - Guitar Boys (90, C) - Full", 90, 0, true);
            chk ("house_drum_loop_127_Am", 127, 21, true);
            log (bad == 0 ? "NOMS DE FICHIERS : TOUT OK" : "NOMS DE FICHIERS : " + juce::String (bad) + " ECHEC(S)");
        }
        juce::Timer::callAfterDelay (12000, [this, log, &sp]      // lecture de Splice + KSHMR Vol. 4 (7000 sons)
        {
            log ("sons trouves : " + juce::String ((int) sp.sounds().size()) + (sp.isScanning() ? " (lecture en cours)" : ""));
            runSamplerTreeTest (sp, log);
            // boucle Splice au tempo le plus éloigné du deck
            const pushdj::LoopSample* pick = nullptr;
            for (auto& x : sp.sounds()) if (x.isLoop && x.category == "drums" && (pick == nullptr || std::abs (x.bpm - 126) < std::abs (pick->bpm - 126))) pick = &x;
            if (pick != nullptr) { log ("boucle 1 <- " + pick->name + " (" + juce::String (pick->bpm) + " BPM)"); sp.setLoopSound (0, pick->file); }
            int pid = -1;
            for (auto& p : studio->project.patterns) { int n = 0; for (auto& [c, v] : p->notes) n += (int) v.size(); if (n > 0) { pid = p->id; break; } }
            if (pid >= 0) sp.setLoopPattern (1, pid);
            sp.toggleLoop (0);
            sp.toggleLoop (1);
            juce::Timer::callAfterDelay (3500, [this, log, &sp]
            {
                for (int l = 0; l < 2; ++l) { int st = 0; const auto n = sp.loopLabel (l, st); log ("boucle " + juce::String (l + 1) + " : " + n + "  etat " + juce::String (st) + (st == 2 ? " (joue)" : "")); }
                log ("deck A " + juce::String (studio->dj.deckA.effectiveBpm (studio->project.bpm.load()), 2) + " BPM, DAW " + juce::String (studio->project.bpm.load(), 2)
                     + " BPM, crete DAW " + juce::String (studio->project.inserts[0]->peakL.load(), 3));
                for (auto& c : studio->project.channels)
                    if (c->playingScene.load() >= 0)
                        if (auto* s = dynamic_cast<pushdj::SamplerProcessor*> (c->processor.get()))
                            if (auto smp = s->getSample(); smp != nullptr && smp->isLoop)
                                log ("  canal " + c->name + " : boucle " + juce::String (smp->loopBpm, 1) + " BPM x " + juce::String (studio->project.bpm.load() / smp->loopBpm, 3)
                                     + " -> " + juce::String (studio->project.bpm.load(), 2) + " BPM, " + juce::String (smp->loopBeats) + " temps");
                const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {});
                if (dir.isNotEmpty())
                {
                    auto img = window->content->createComponentSnapshot (window->content->getLocalBounds(), true, 1.0f);
                    juce::File out (dir + "/sampler.png"); out.deleteFile();
                    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
                }
                quit();
            });
        });
    }

    // suite de PUSHDJ_GLIDE_TEST : deck touché en dernier (souris, encodeur) et TOUCH STRIP = tempo de ce deck
    template <typename T> void collectOfType (juce::Component* c, std::vector<T*>& out)
    {
        if (auto* t = dynamic_cast<T*> (c)) out.push_back (t);
        for (auto* ch : c->getChildren()) collectOfType (ch, out);
    }
    void runStripTest (std::function<void (const juce::String&)> log)
    {
        auto& A = studio->dj.deckA;
        log ("deck de la strip avant : " + juce::String (studio->tempoDeck.load() == 0 ? "A" : "B"));
        std::vector<pushdj::DeckPanel*> decks;
        collectOfType (window->content, decks);
        if (decks.size() >= 2)
        {
            mouse (*decks[0], { 20, 30 }, true); mouse (*decks[0], { 20, 30 }, false);
        }
        log ("clic souris sur le deck A : strip -> " + juce::String (studio->tempoDeck.load() == 0 ? "A  ok" : "B  ECHEC"));
        const float s0 = A.tempoSlider.load();
        const double b0 = A.effectiveBpm (studio->project.bpm.load());
        auto midi = [this] (const juce::MidiMessage& m) { studio->push->simulateMidi (m); };
        midi (juce::MidiMessage::noteOn (1, 12, (juce::uint8) 127));
        midi (juce::MidiMessage::pitchWheel (1, 8000));
        juce::Timer::callAfterDelay (200, [this, log, midi, s0, b0, &A]
        {
            log ("doigt pose : fader " + juce::String (A.tempoSlider.load(), 3) + (std::abs (A.tempoSlider.load() - s0) < 1e-4f ? "  (pas de saut)  ok" : "  SAUT  ECHEC"));
            midi (juce::MidiMessage::pitchWheel (1, 8000 + 2048));
            juce::Timer::callAfterDelay (200, [this, log, midi, s0, b0, &A]
            {
                const double b1 = A.effectiveBpm (studio->project.bpm.load());
                log ("1/8 de strip vers le haut : A " + juce::String (b0, 2) + " -> " + juce::String (b1, 2) + " BPM" + (b1 > b0 + 0.1 && std::abs ((A.tempoSlider.load() - s0) - 0.125f) < 0.01f ? "  ok" : "  ECHEC"));
                midi (juce::MidiMessage::noteOff (1, 12));
                const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {});
                if (dir.isNotEmpty())
                {
                    juce::File pf (dir + "/push_strip.png"); pf.deleteFile();
                    juce::FileOutputStream ps (pf); juce::PNGImageFormat().writeImageToStream (studio->push->renderNow(), ps);
                }
                // encodeur de la page MIXER côté B (B MID) : la strip passe sur B
                studio->push->setDJPage (0);
                midi (juce::MidiMessage::controllerEvent (1, 76, 1));
                juce::Timer::callAfterDelay (300, [this, log]
                {
                    log ("encodeur B MID : strip -> " + juce::String (studio->tempoDeck.load() == 1 ? "B  ok" : "A  ECHEC"));
                    quit();
                });
            });
        });
    }

    // Mode test (développement) : PUSHDJ_SNAPLIVE_TEST=<morceau A> + PUSHDJ_TEST_TRACK_B (+ PUSHDJ_LIBRARY_DIR = copie) :
    // calage SYNC dans l'app réelle (moteur audio, PLAY depuis le fil de l'interface) : A joue (MASTER), B en SYNC
    // est lancé depuis son cue à différents moments du temps de A ; le cue de B doit tomber sur le temps le plus proche.
    struct PollTimer : juce::Timer { std::function<void()> f; void timerCallback() override { f(); } };
    std::unique_ptr<PollTimer> poll;
    void runSnapLiveTest (const juce::String& trackA)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIBRARY_DIR", {}).isEmpty()) { log ("PUSHDJ_LIBRARY_DIR manquant"); quit(); return; }
        auto& dj = studio->dj; auto& A = dj.deckA; auto& B = dj.deckB;
        dj.dawOnMaster = false;
        A.trim = -100.0f; B.trim = -100.0f;
        studio->loadDeck (0, juce::File (trackA));
        studio->loadDeck (1, juce::File (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_B", {})));
        juce::Timer::callAfterDelay (6000, [this, log, &A, &B]
        {
            A.tempoSlider = 0.0f; A.playPause(); studio->deckToMaster (0);
            const double cue = B.cuePoint.load();
            const double cueBeat = (cue - B.getTrack()->firstBeat) / B.getTrack()->beatSeconds();
            log ("A " + juce::String (A.getTrack()->bpm, 2) + " BPM, B " + juce::String (B.getTrack()->bpm, 2) + " BPM, cue B " + juce::String (cue, 3) + " s = temps " + juce::String (cueBeat, 3)
                 + " | bloc " + juce::String (studio->deviceManager.getCurrentAudioDevice() != nullptr ? studio->deviceManager.getCurrentAudioDevice()->getCurrentBufferSizeSamples() : -1)
                 + " | latence sortie " + juce::String (studio->deviceManager.getCurrentAudioDevice() != nullptr ? studio->deviceManager.getCurrentAudioDevice()->getOutputLatencyInSamples() : -1) + " ech.");
            auto st = std::make_shared<int> (0);          // essai n (phase 0.05 + 0.1 n), étape
            auto phase = std::make_shared<int> (0);        // 0 : prépare, 1 : attend la phase, 2 : mesure
            auto press = std::make_shared<double> (0.0);
            auto t0 = std::make_shared<double> (0.0);
            auto fails = std::make_shared<int> (0);
            poll = std::make_unique<PollTimer>();
            poll->f = [this, log, &A, &B, st, phase, press, t0, fails, cue, cueBeat]
            {
                const double now = juce::Time::getMillisecondCounterHiRes();
                if (*st >= 10)
                {
                    poll->stopTimer();
                    log (*fails == 0 ? "CALAGE SYNC (app) : TOUT OK" : "CALAGE SYNC (app) : " + juce::String (*fails) + " ECHEC(S)");
                    quit(); return;
                }
                static const double phis[] = { 0.05, 0.12, 0.18, 0.35, 0.45, 0.55, 0.65, 0.75, 0.85, 0.95 };
                const double target = phis[*st];
                if (*phase == 0)
                {
                    if (B.playing.load()) B.playPause();
                    B.seekSeconds (cue);
                    if (! B.syncOn.load()) B.setSync (true, 0.0);     // SYNC reste allumé d'un essai à l'autre (comme en vrai)
                    *phase = 1; *t0 = now; return;
                }
                if (*phase == 1)
                {
                    if (now - *t0 < 600) return;
                    const double a = A.beatPosition(), f = a - std::floor (a);
                    if (std::abs (f - target) > 0.012) return;
                    *press = a;
                    if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPLIVE_MODE", {}) == "cue")
                    {
                        B.cueDown();                         // CUE tenu (pré-écoute depuis le cue)...
                        juce::Timer::callAfterDelay (150, [&B] { B.playPause(); B.cueUp(); });   // ... PLAY puis on lâche CUE
                    }
                    else B.playPause();                     // comme le bouton PLAY du Push (fil de l'interface)
                    *phase = 2; *t0 = now; return;
                }
                if (now - *t0 < 400) return;
                const double cueOnA = A.beatPosition() - (B.beatPosition() - cueBeat);
                // un peu après un temps (<= 1/4) : ce temps ; sinon (avant le temps) : le temps suivant, après une attente
                const double frac = *press - std::floor (*press);
                const double want = frac <= pushdj::Deck::launchLateBeats ? std::floor (*press) : std::ceil (*press);
                const bool ok = std::abs (cueOnA - want) < 0.05;
                if (! ok) ++*fails;
                log ("  appui phase " + juce::String (*press - std::floor (*press), 2) + " (temps A " + juce::String (*press, 2) + ") : cue de B sur le temps A "
                     + juce::String (cueOnA, 3) + "  (vise " + juce::String (want, 0) + ", attente " + juce::String (B.snapWaitMs.load(), 0) + " ms)  " + (ok ? "ok" : "ECHEC"));
                ++*st; *phase = 0;
            };
            poll->startTimer (1);
        });
    }

    // Mode test (développement) : PUSHDJ_AUTOMASTER_TEST=<morceau A> + PUSHDJ_TEST_TRACK_B (+ PUSHDJ_LIBRARY_DIR = copie) :
    // enchaînement A -> B ; le master passe au deck à l'antenne et SYNC est coupé, sans changement de BPM.
    void runAutoMasterTest (const juce::String& trackA)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIBRARY_DIR", {}).isEmpty()) { log ("PUSHDJ_LIBRARY_DIR manquant"); quit(); return; }
        auto fails = std::make_shared<int> (0);
        auto chk = [log, fails] (bool c, const juce::String& w) { log (juce::String (c ? "OK    " : "ECHEC ") + w); if (! c) ++*fails; };
        {
            auto prev = studio->onStatus;
            studio->onStatus = [prev, log] (const juce::String& m) { log ("[status] " + m); if (prev) prev (m); };
        }
        auto& dj = studio->dj; auto& A = dj.deckA; auto& B = dj.deckB;
        dj.dawOnMaster = false;
        A.trim = -100.0f; B.trim = -100.0f;                // muet (le fader, lui, compte pour "a l'antenne")
        A.fader = 1.0f; B.fader = 1.0f; dj.crossfader = -1.0f;
        studio->loadDeck (0, juce::File (trackA));
        studio->loadDeck (1, juce::File (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_B", {})));
        auto steps = std::make_shared<std::vector<std::pair<int, std::function<void()>>>>();
        auto bpmB = std::make_shared<double> (0.0), bpmA = std::make_shared<double> (0.0);
        auto daw = [this] { return studio->project.bpm.load(); };
        steps->push_back ({ 6000, [&, log]
        {
            A.tempoSlider = 0.0f; B.tempoSlider = 0.0f;
            A.playPause(); studio->deckToMaster (0);
            B.setSync (true, 0.0); B.playPause();          // B prépare au casque, calé sur A (crossfader tout à gauche)
            log ("A " + juce::String (A.getTrack()->bpm, 2) + " BPM (master), B " + juce::String (B.getTrack()->bpm, 2) + " BPM en SYNC");
        } });
        steps->push_back ({ 1500, [=, &dj, &B]
        {
            chk (dj.masterDeck.load() == 0, "B en preparation (crossfader a gauche) : A reste master");
            chk (B.syncOn.load(), "B reste en SYNC pendant la preparation");
            *bpmB = B.effectiveBpm (daw());
            dj.crossfader = 0.0f;                          // les deux decks s'entendent : le mix
        } });
        steps->push_back ({ 1500, [=, &dj, &B]
        {
            chk (dj.masterDeck.load() == 0, "pendant le mix (les deux s'entendent) : A reste master");
            chk (B.syncOn.load(), "pendant le mix : B toujours en SYNC");
            dj.crossfader = 0.3f;
            dj.deckA.fader = 0.0f;                         // fin de l'enchaînement : A coupé
            *bpmA = dj.deckA.effectiveBpm (daw());
        } });
        steps->push_back ({ 1500, [=, &dj, &A, &B]
        {
            chk (dj.masterDeck.load() == 1, "A coupe : B (seul a l'antenne) devient master");
            chk (! B.syncOn.load() && ! A.syncOn.load(), "SYNC coupe sur les deux decks");
            const double nb = B.effectiveBpm (daw());
            log ("  BPM de B : " + juce::String (*bpmB, 3) + " -> " + juce::String (nb, 3) + " (DAW " + juce::String (daw(), 3) + ")");
            chk (std::abs (nb - *bpmB) < 0.02, "B garde exactement son BPM");
            chk (std::abs (A.effectiveBpm (daw()) - *bpmA) < 0.02, "A garde son BPM");
            // nouveau morceau sur A, qu'on prépare : sans SYNC manuel, il ne suit pas B
            A.fader = 1.0f; dj.crossfader = 1.0f;          // A au casque seulement (crossfader tout à droite)
        } });
        steps->push_back ({ 1200, [=, &dj, &A, &B]
        {
            chk (dj.masterDeck.load() == 1, "A au casque : B reste master");
            A.setSync (true, 0.0);                          // SYNC manuel sur le deck suivant
        } });
        steps->push_back ({ 800, [=, &dj, &A, &B]
        {
            chk (std::abs (A.effectiveBpm (daw()) - B.effectiveBpm (daw())) < 0.02, "SYNC manuel : A cale sur le BPM de B");
            B.playPause();                                  // B s'arrête, A seul joue... mais au casque : pas master
        } });
        steps->push_back ({ 1200, [=, &dj]
        {
            chk (dj.masterDeck.load() == 1, "B arrete, A seulement au casque : pas de bascule");
            dj.crossfader = 0.0f;                           // A à l'antenne
        } });
        steps->push_back ({ 1200, [=, &dj, &A, &B]
        {
            chk (dj.masterDeck.load() == 0 && ! A.syncOn.load(), "A seul a l'antenne : A master, SYNC coupe");
            // ---- charger un morceau coupe le SYNC du deck ----
            B.setSync (true, 0.0);
            studio->loadDeck (1, juce::File (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_B", {})));
        } });
        steps->push_back ({ 3000, [=, &dj, &A, &B]
        {
            chk (! B.syncOn.load() && B.tempoSlider.load() == 0.0f, "nouveau morceau sur B : SYNC B coupe, tempo B a 0 %");
            chk (dj.masterDeck.load() == 0, "charger B (pas master) ne change pas le MASTER");
            // ---- charger sur le deck MASTER pendant que l'autre joue en SYNC : le deck qui joue ne change pas de BPM ----
            studio->autoMasterOnAir = false;               // B MASTER a l'arret, A joue en SYNC (cas a eviter)
            dj.setMaster (1);
            A.setSync (true, 0.0);
            *bpmA = A.effectiveBpm (daw());
            log ("  A joue en SYNC a " + juce::String (*bpmA, 3) + " BPM, B MASTER a l'arret ; on charge un morceau a " + juce::String (B.getTrack()->bpm, 2) + " BPM sur B");
            studio->loadDeck (1, juce::File (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_B", {})));
        } });
        steps->push_back ({ 3000, [=, &dj, &A, &B]
        {
            chk (dj.masterDeck.load() == 0, "chargement sur le MASTER B pendant que A joue : MASTER -> A");
            chk (! A.syncOn.load() && ! B.syncOn.load(), "SYNC coupe (A garde son tempo, B nouveau morceau)");
            chk (std::abs (A.effectiveBpm (daw()) - *bpmA) < 0.02, "A garde son BPM au chargement (" + juce::String (A.effectiveBpm (daw()), 3) + ")");
            B.playPause();                                  // le nouveau morceau part sur B
        } });
        steps->push_back ({ 1500, [=, &dj, &A, &B]
        {
            log ("  B joue a " + juce::String (B.effectiveBpm (daw()), 3) + " BPM ; A " + juce::String (A.effectiveBpm (daw()), 3) + " BPM ; DAW " + juce::String (daw(), 3));
            chk (std::abs (A.effectiveBpm (daw()) - *bpmA) < 0.02, "B lance : A ne change PAS de BPM");
            chk (dj.masterDeck.load() == 0 && std::abs (daw() - *bpmA) < 0.02, "le set reste au BPM de A (MASTER)");
            // ---- CASQUE SEUL ne touche jamais au volume du deck ----
            B.pfl = false; B.cueOnly = false;
            B.fader = 0.37f;
            studio->toggleDeckCue (1);
            chk (B.pfl.load() && B.cueOnly.load() && std::abs (B.fader.load() - 0.37f) < 1e-6, "CASQUE SEUL : volume de B garde (37 %)");
            B.fader = 0.0f;                                 // volume baissé pendant le CASQUE SEUL (PILOTAGE)
            studio->toggleDeckCue (1);
            chk (! B.cueOnly.load() && B.fader.load() == 0.0f, "retour en salle : volume a 0 garde (plus de remontee a 80 %)");
            studio->toggleDeckCue (1);
            B.fader = 0.55f;
            studio->toggleDeckCue (1);
            chk (! B.cueOnly.load() && std::abs (B.fader.load() - 0.55f) < 1e-6, "retour en salle : volume regle pendant le CASQUE SEUL garde (55 %)");
            studio->autoMasterOnAir = true;
            log (juce::String ("AUTOMASTER : ") + (*fails == 0 ? "TOUT OK" : juce::String (*fails) + " ECHEC(S)"));
            quit();
        } });
        auto run = std::make_shared<std::function<void (size_t)>>();
        *run = [steps, run] (size_t i)
        {
            if (i >= steps->size()) return;
            juce::Timer::callAfterDelay ((*steps)[i].first, [steps, run, i] { (*steps)[i].second(); (*run) (i + 1); });
        };
        (*run) (0);
    }

    // Mode test (développement) : PUSHDJ_PUSHGUARD_TEST=1 : chien de garde "Push muet" (ports MIDI fermés pendant le
    // rafraîchissement du Push) sur une sortie MIDI virtuelle ; le vrai Push n'est jamais ouvert.
    void runPushGuardTest()
    {
        juce::Timer::callAfterDelay (2500, [this]
        {
            std::printf ("CHIEN DE GARDE PUSH :\n");
            const int f = studio->push != nullptr ? studio->push->watchdogSelfTest() : 1;
            std::printf ("CHIEN DE GARDE PUSH : %s\n", f == 0 ? "TOUT OK" : (juce::String (f) + " ECHEC(S)").toRawUTF8());
            std::fflush (stdout);
            quit();
        });
    }

    // Mode test (développement) : PUSHDJ_LEDTRAFFIC_TEST=<morceau A avec stems> (+ PUSHDJ_TEST_TRACK_B) : messages de LED envoyés
    // au Push par seconde (page DJ, vue STEMS via ADD DEVICE), puis la page MIXER (LPF, JOG bloqué aux bouts, TEMPO)
    void runLedTrafficTest (const juce::String& trackA)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        auto fails = std::make_shared<int> (0);
        auto chk = [log, fails] (bool c, const juce::String& w) { log (juce::String (c ? "OK    " : "ECHEC ") + w); if (! c) ++*fails; };
        const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {});
        auto shot = [this, dir] (const juce::String& name)
        {
            if (dir.isEmpty()) return;
            juce::File pf (dir + "/" + name); pf.deleteFile();
            juce::FileOutputStream ps (pf); juce::PNGImageFormat().writeImageToStream (studio->push->renderNow(), ps);
        };
        studio->dj.dawOnMaster = false;
        studio->push->enterDJMode();
        window->content->showView (2);
        studio->dj.deckA.fader = 0.0f; studio->dj.deckB.fader = 0.0f;   // muet
        studio->loadDeck (0, juce::File (trackA));
        studio->loadDeck (1, juce::File (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_B", {})));

        // étapes espacées de 150 ms (les commandes du Push sont traitées en asynchrone)
        auto steps = std::make_shared<std::vector<std::function<void()>>>();
        auto& push = *studio->push;
        auto& A = studio->dj.deckA;
        auto btn = [&push] (int cc) { push.simulateMidi (juce::MidiMessage::controllerEvent (1, cc, 127)); push.simulateMidi (juce::MidiMessage::controllerEvent (1, cc, 0)); };
        auto enc = [&push] (int i, int v, int times) { for (int k = 0; k < times; ++k) push.simulateMidi (juce::MidiMessage::controllerEvent (1, 71 + i, v)); };
        auto traffic = [this, log] (const juce::String& what)
        {
            studio->push->countLedTraffic (4);
            int total = 0;
            for (int f = 0; f < 60; ++f) { total += studio->push->countLedTraffic (1); juce::Thread::sleep (16); }
            log ("      " + what + " : " + juce::String (total) + " messages LED / s   puissance LED " + juce::String (studio->push->ledPower(), 1) + " -> luminosite " + juce::String (studio->push->limitedBrightness()) + "/127   " + studio->push->ledHotspots());
            return total;
        };
        auto& S = *steps;
        S.push_back ([&A] { A.playPause(); });
        S.push_back ([&push, chk, traffic] { push.setDJPage (0); const int t = traffic ("page PILOTAGE (deck A joue)"); chk (t < 30, "page DJ : trafic LED raisonnable (" + juce::String (t) + " / s)"); });
        S.push_back ([btn] { btn (pushdj::Push2Controller::AddDevice); });
        S.push_back ([this, chk, traffic, shot]
        {
            chk (studio->push->isLiveStems(), "ADD DEVICE : vue STEMS (" + studio->liveSet->deckStemsState (0) + ")");
            shot ("push_stems.png");
            const int t = traffic ("vue STEMS");
            chk (t < 30, "vue STEMS : trafic LED raisonnable (" + juce::String (t) + " / s)");
        });
        S.push_back ([btn] { btn (pushdj::Push2Controller::AddDevice); });
        S.push_back ([this, chk] { chk (! studio->push->isLiveStems() && studio->push->getDJPage() == 0, "ADD DEVICE : retour aux pads DJ (page " + juce::String (studio->push->getDJPage()) + ")"); });
        // ---- PILOTAGE : LPF / JOG / TEMPO / VOLUME ----
        S.push_back ([&push, chk, shot]
        {
            chk (push.djParamName (0, 0) == "A FILTRE" && push.djParamName (0, 1) == "A JOG" && push.djParamName (0, 2) == "A TEMPO" && push.djParamName (0, 3) == "A VOLUME"
                 && push.djParamName (0, 4) == "B FILTRE", "PILOTAGE : FILTRE  JOG  TEMPO  VOLUME");
            chk (push.djParamName (4, 0) == "A LOW" && push.djParamName (4, 1) == "A MID" && push.djParamName (4, 2) == "A HIGH" && push.djParamName (4, 3) == "A VOLUME"
                 && push.djParamName (4, 7) == "B VOLUME", "MIXER (page 5) : LOW  MID  HIGH  VOLUME (" + push.djParamName (4, 0) + ")");
            shot ("push_pilotage.png");
        });
        // ---- PILOTAGE, boutons du bas : A CASQUE  RESET A  COMPAT  BPM | B CASQUE  RESET B  DOUBLE  +A SUIVRE ----
        S.push_back ([this, btn, shot]
        {
            auto& dj = studio->dj;
            dj.deckA.mixFilter = 0.5f; dj.deckA.filter = -0.3f; dj.deckB.mixFilter = -0.4f; dj.deckB.filter = 0.2f;
            dj.deckA.eqLow = -20.0f; dj.deckA.eqHi = 4.0f; dj.deckA.killMid = true; dj.deckA.filterOn = false;
            dj.deckB.eqLow = -40.0f; dj.deckB.eqMid = -6.0f; dj.deckB.killHi = true;
            shot ("push_pilotage_filtres.png");
            btn (pushdj::Push2Controller::LowerRow + 1);                       // RESET FILTRE A
        });
        S.push_back ([this, chk, btn]
        {
            auto& dj = studio->dj;
            chk (dj.deckA.mixFilter.load() == 0.0f && dj.deckA.filter.load() == 0.0f && dj.deckA.filterOn.load()
                 && dj.deckA.eqLow.load() == 0.0f && dj.deckA.eqMid.load() == 0.0f && dj.deckA.eqHi.load() == 0.0f
                 && ! dj.deckA.killLow.load() && ! dj.deckA.killMid.load() && ! dj.deckA.killHi.load(),
                 "PILOTAGE bas 2 = RESET FILTRE A (PILOTAGE, COLOR FX, EQ LOW MID HIGH du MIXER, coupures)");
            chk (dj.deckB.mixFilter.load() < -0.3f && dj.deckB.filter.load() > 0.1f && dj.deckB.eqLow.load() < -30.0f && dj.deckB.killHi.load(), "RESET A ne touche pas B");
            btn (pushdj::Push2Controller::LowerRow + 5);                       // RESET FILTRE B
        });
        S.push_back ([this, chk, btn]
        {
            auto& dj = studio->dj;
            chk (dj.deckB.mixFilter.load() == 0.0f && dj.deckB.filter.load() == 0.0f && dj.deckB.eqLow.load() == 0.0f && dj.deckB.eqMid.load() == 0.0f
                 && ! dj.deckB.killHi.load(), "PILOTAGE bas 6 = RESET FILTRE B (filtres + EQ)");
            dj.deckB.pfl = false;
            btn (pushdj::Push2Controller::LowerRow + 4);                       // B CASQUE
        });
        S.push_back ([this, chk, btn]
        {
            chk (studio->dj.deckB.pfl.load(), "PILOTAGE bas 5 = B CASQUE");
            btn (pushdj::Push2Controller::LowerRow + 4);                       // retour en salle
        });
        auto upN = std::make_shared<int> (0);
        S.push_back ([this, btn, upN] { *upN = studio->upNext.size(); btn (pushdj::Push2Controller::LowerRow + 7); });   // + A SUIVRE
        S.push_back ([this, chk, btn, upN]
        {
            chk (studio->upNext.size() != *upN && ! studio->dj.deckB.pfl.load(), "PILOTAGE bas 8 = + A SUIVRE (et plus B CASQUE)");
            btn (pushdj::Push2Controller::LowerRow + 7);                       // retire
        });
        // ---- SAMPLES (ex-page TEMPO) : volume des boucles / samples, salle / casque, filtre master ; bas = 8 boucles ----
        auto vol0 = std::make_shared<float> (0.0f);
        S.push_back ([this, &push, chk, enc, vol0]
        {
            push.setDJPage (2);
            chk (push.djParamName (2, 0) == "SAMPLES VOL" && push.djParamName (2, 1) == "SAMPLES SALLE" && push.djParamName (2, 2) == "SAMPLES CASQUE"
                 && push.djParamName (2, 3) == "SAMPLES X-FADER" && push.djParamName (2, 4) == "FILTRE MASTER" && push.djParamName (2, 5) == "CASQUE CUE/MST"
                 && push.djParamName (2, 6) == "CASQUE VOL" && push.djParamName (2, 7) == "TEMPO BOUCLES", "page SAMPLES : 8 reglages (" + push.djParamName (2, 0) + " ...)");
            studio->project.inserts[0]->volume = 0.5f;
            *vol0 = 0.5f;
            enc (0, 1, 40);
        });
        S.push_back ([this, chk, vol0]
        {
            const float v = studio->project.inserts[0]->volume;
            chk (v > *vol0 + 0.05f, "SAMPLES VOL : monte (" + juce::String (*vol0, 2) + " -> " + juce::String (v, 2) + ")");
            studio->project.inserts[0]->volume = 0.8f;
            auto* djv = findChildOfType<pushdj::DJView> (window->content);
            int pid = -1;
            for (auto& p : studio->project.patterns) { int n = 0; for (auto& [c, v2] : p->notes) n += (int) v2.size(); if (n > 0) { pid = p->id; break; } }
            if (djv != nullptr && pid >= 0) djv->samplerPanel().setLoopPattern (0, pid);
            chk (studio->samplerLoopState (0) == 1, "boucle 1 prete (pattern du DAW)");
        });
        S.push_back ([btn, shot] { shot ("push_samples.png"); btn (pushdj::Push2Controller::LowerRow + 0); });     // BOUCLE 1
        S.push_back ([] {});
        S.push_back ([this, chk, &push, btn]
        {
            const int st = studio->samplerLoopState (0);
            chk (st == 2 || st == 3, "SAMPLES bas 1 = lance la boucle 1 (etat " + juce::String (st) + ")");
            push.simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Shift, 127));
            btn (pushdj::Push2Controller::LowerRow + 5);                       // SHIFT + bas = STOP TOUT
            push.simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Shift, 0));
        });
        S.push_back ([] {});
        S.push_back ([this, chk, &push, shot]
        {
            const int st = studio->samplerLoopState (0);
            chk (st == 1 || st == 3, "SHIFT + bas = STOP des boucles (etat " + juce::String (st) + ")");
            shot ("push_samples_stop.png");
            push.setDJPage (0);
        });
        S.push_back ([enc] { enc (0, 127, 5); });
        S.push_back ([&A, chk, enc] { chk (A.mixFilter.load() == 0.0f, "FILTRE : 5 crans = encore a 0 (resistance)"); enc (0, 127, 80); });
        S.push_back ([&A, chk, enc, shot] { chk (A.mixFilter.load() < -0.1f, "FILTRE : passe-bas a gauche (" + juce::String (A.mixFilter.load(), 3) + ")"); shot ("push_pilotage_lpf.png"); enc (0, 1, 80); });
        S.push_back ([&A, chk, enc] { chk (A.mixFilter.load() == 0.0f, "FILTRE : on s'arrete sur 0 en revenant (cran)"); enc (0, 1, 90); });
        S.push_back ([&A, chk, enc, shot] { chk (A.mixFilter.load() > 0.1f, "FILTRE : passe-haut a droite (" + juce::String (A.mixFilter.load(), 3) + ")"); shot ("push_pilotage_hpf.png");
                                            A.mixFilter = 0.0f; A.tempoSlider = 0.0f; enc (2, 1, 5); });
        S.push_back ([&A, chk, enc] { chk (A.tempoSlider.load() == 0.0f, "TEMPO : 5 crans = encore a 0 % (resistance)"); enc (2, 1, 20); });
        S.push_back ([&A, chk, enc] { chk (A.tempoSlider.load() > 0.0f, "TEMPO : accelere (" + juce::String (A.tempoSlider.load(), 4) + ")"); enc (2, 127, 25); });
        S.push_back ([&A, chk] { chk (A.tempoSlider.load() == 0.0f, "TEMPO : on s'arrete sur 0 % en redescendant (cran)"); if (A.playing.load()) A.playPause(); A.seekSeconds (2.0); });
        // main posée sur le JOG (encodeur touché) : en pause, VINYL = on fait tourner le disque
        S.push_back ([&push, enc] { push.simulateMidi (juce::MidiMessage::noteOn (1, 1, (juce::uint8) 127)); enc (1, 64, 40); });     // grand coup vers la gauche
        S.push_back ([] {});
        S.push_back ([&A, chk] { chk (A.positionSeconds() >= 0.0 && A.positionSeconds() < 0.01, "JOG : bloque au debut (" + juce::String (A.positionSeconds(), 3) + " s)");
                                 A.seekSeconds (A.getTrack()->lengthSeconds() - 1.0); });
        S.push_back ([enc] { enc (1, 63, 40); });     // grand coup vers la droite
        S.push_back ([] {});
        S.push_back ([&A, &push, chk] { const double len = A.getTrack()->lengthSeconds();
                                 chk (A.positionSeconds() <= len && A.positionSeconds() > len - 0.2, "JOG : bloque a la fin (" + juce::String (A.positionSeconds(), 3) + " / " + juce::String (len, 3) + " s)");
                                 push.simulateMidi (juce::MidiMessage::noteOn (1, 1, (juce::uint8) 0)); A.jogSearch (-100000); });
        S.push_back ([&A, chk] { chk (A.positionSeconds() >= 0.0, "RECHERCHE : jamais avant le debut (" + juce::String (A.positionSeconds(), 3) + " s)"); });
        // ---- MIX : page MIXER, 2e appui = SORTIES ----
        S.push_back ([btn] { btn (pushdj::Push2Controller::Mix); });
        S.push_back ([this, chk, shot, btn] { chk (studio->push->getDJPage() == 4 && ! studio->push->outputsPage(), "MIX : page MIXER"); shot ("push_mixer.png"); btn (pushdj::Push2Controller::Mix); });
        S.push_back ([this, chk, shot] { chk (studio->push->outputsPage(), "MIX 2e appui : SORTIES (" + studio->push->djParamName (4, 0) + ")"); shot ("push_sorties.png"); });
        // ---- BIBLIO : BPM et tonalité actuels ----
        S.push_back ([this, btn] { studio->deckToMaster (0); btn (pushdj::Push2Controller::Browse); });
        S.push_back ([this, chk, shot] { chk (studio->push->getDJPage() == 6, "BROWSE : page BIBLIO"); shot ("push_biblio.png"); });
        // ---- rangée du bas des pads DJ : stems du deck (A en a, B non) ----
        auto pad = [&push] (int p) { push.simulateMidi (juce::MidiMessage::noteOn (1, 36 + p, (juce::uint8) 100)); push.simulateMidi (juce::MidiMessage::noteOff (1, 36 + p)); };
        S.push_back ([this, pad] { for (auto& o : studio->dj.deckA.stemOn) o = true; pad (0); });
        S.push_back ([this, chk, pad]
        {
            auto& A = studio->dj.deckA;
            chk (A.hasStems() && ! A.stemOn[0].load() && A.stemOn[1].load(), "pad bas 1 : DRUMS de A coupe");
            studio->push->countLedTraffic (1);
            chk (studio->push->ledPads()[0] == 68, "pad bas 1 : LED rouge sombre (coupe)");
            pad (0);
        });
        S.push_back ([this, chk, pad, &push]
        {
            chk (studio->dj.deckA.stemOn[0].load(), "pad bas 1 : DRUMS de A remis");
            push.simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Shift, 127));
            pad (2);
            push.simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Shift, 0));
        });
        S.push_back ([this, chk, pad]
        {
            auto& A = studio->dj.deckA;
            chk (A.stemOn[2].load() && ! A.stemOn[0].load() && ! A.stemOn[1].load() && ! A.stemOn[3].load(), "SHIFT + pad bas 3 : VOIX de A seule");
            const bool bStems = studio->dj.deckB.hasStems();
            const bool before = studio->dj.deckB.stemOn[0].load();
            pad (4);
            chk (! bStems && studio->dj.deckB.stemOn[0].load() == before, "deck B sans stems : pad bas 5 reste un sample");
            for (auto& o : A.stemOn) o = true;
        });
        // ---- seuil de pression : main posée (vélocité 40) -> rien ; frappe franche (100) -> action ----
        S.push_back ([this, &push]
        {
            studio->padThreshold = 70;
            push.simulateMidi (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 40));
        });
        S.push_back ([this, chk, &push]
        {
            chk (studio->dj.deckA.stemOn[0].load(), "SEUIL PADS : appui leger (40 < 70) ignore");
            chk (push.lastPadVelocity.load() == 40, "SEUIL PADS : frappe affichee (" + juce::String (push.lastPadVelocity.load()) + ")");
            push.simulateMidi (juce::MidiMessage::noteOff (1, 36));
        });
        S.push_back ([this, chk, pad]
        {
            chk (studio->dj.deckA.stemOn[0].load(), "SEUIL PADS : relachement de l'appui leger ignore");
            pad (0);
        });
        S.push_back ([this, chk]
        {
            auto& A = studio->dj.deckA;
            chk (! A.stemOn[0].load(), "SEUIL PADS : frappe franche (100) -> DRUMS de A coupe");
            for (auto& o : A.stemOn) o = true;
        });
        S.push_back ([this, fails]
        {
            std::printf ("%s\n", (*fails == 0 ? juce::String ("LEDTRAFFIC : 0 ECHEC") : "LEDTRAFFIC : " + juce::String (*fails) + " ECHEC(S)").toRawUTF8());
            std::fflush (stdout);
            quit();
        });
        auto run = std::make_shared<std::function<void (size_t)>>();
        *run = [steps, run] (size_t i)
        {
            if (i >= steps->size()) return;
            (*steps)[i]();
            juce::Timer::callAfterDelay (150, [run, i] { (*run) (i + 1); });
        };
        juce::Timer::callAfterDelay (5000, [run] { (*run) (0); });
    }

    // Mode test (développement) : PUSHDJ_GLIDE_TEST=<morceau A> (+ PUSHDJ_TEST_TRACK_B) : encodeur "-> B" de la page TEMPO du Push
    // (MIDI simulé) : le deck A doit arriver exactement au BPM du deck B ; PUSHDJ_SNAPSHOT_DIR : vue DJ + écran du Push.
    void runGlideTest (const juce::String& trackA)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {});
        auto shot = [this, dir] (const juce::String& name)
        {
            if (dir.isEmpty()) return;
            auto img = window->content->createComponentSnapshot (window->content->getLocalBounds(), true, 1.0f);
            juce::File out (dir + "/" + name); out.deleteFile();
            juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
            juce::File pf (dir + "/push_" + name); pf.deleteFile();
            juce::FileOutputStream ps (pf); juce::PNGImageFormat().writeImageToStream (studio->push->renderNow(), ps);
        };
        studio->dj.dawOnMaster = false;
        studio->push->enterDJMode();
        window->content->showView (2);
        studio->loadDeck (0, juce::File (trackA));
        studio->loadDeck (1, juce::File (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_TEST_TRACK_B", {})));
        juce::Timer::callAfterDelay (3500, [this, log, shot]
        {
            // (la barre A -> B est sur l'écran des decks ; la page 3 du Push est devenue SAMPLES)
            auto state = [this] (const char* what)
            {
                const auto g = studio->tempoGlide (0);
                return juce::String (what) + " : A " + juce::String (g.now, 3) + " BPM (origine " + juce::String (g.from, 2) + ")  B " + juce::String (g.to, 3)
                       + "  avance " + juce::String (juce::roundToInt (g.amount * 100)) + " %  plage +/-" + juce::String (juce::roundToInt (studio->dj.deckA.tempoRange.load() * 100))
                       + " %" + (g.ok ? juce::String() : "  [" + g.why + "]");
            };
            log (state ("depart"));
            auto turn = [this] (int detents) { studio->setTempoGlide (0, studio->tempoGlide (0).amount + detents * 0.01); };   // 1 cran = 1 % du chemin
            turn (50);
            juce::Timer::callAfterDelay (600, [this, log, shot, state, turn]
            {
                log (state ("50 crans"));
                const auto g = studio->tempoGlide (0);
                log (std::abs (g.amount - 0.5) < 0.02 ? "moitie du chemin  ok" : "moitie du chemin  ECHEC");
                shot ("glide_half.png");
                turn (80);   // au-delà : s'arrête pile au BPM de B
                juce::Timer::callAfterDelay (600, [this, log, shot, state]
                {
                    log (state ("130 crans"));
                    const double a = studio->dj.deckA.effectiveBpm (studio->project.bpm.load()), b = studio->dj.deckB.effectiveBpm (studio->project.bpm.load());
                    log ("A = B : ecart " + juce::String (std::abs (a - b), 4) + " BPM" + (std::abs (a - b) < 0.01 ? "  ok" : "  ECHEC"));
                    shot ("glide_full.png");
                    studio->setTempoGlide (0, 0.0);
                    log (state ("retour (clic droit)"));
                    log (std::abs (studio->dj.deckA.tempoSlider.load()) < 1e-4f ? "retour au BPM d'origine  ok" : "retour au BPM d'origine  ECHEC");
                    // deck B en SYNC sur A (master) : couper SYNC garde le BPM, et la barre B -> A glisse sans saut
                    studio->dj.deckA.fader = 0.0f;                         // A MASTER qui joue (muet) : le DAW suit son tempo, comme en vrai
                    if (! studio->dj.deckA.playing.load()) studio->dj.deckA.playPause();
                    studio->deckToMaster (0);
                    studio->dj.deckB.setSync (true, 0);
                    juce::Timer::callAfterDelay (500, [this, log]
                    {
                        auto bpmB = [this] { return studio->dj.deckB.effectiveBpm (studio->project.bpm.load()); };
                        const double before = bpmB();
                        auto g = studio->tempoGlide (1);
                        log ("  [glide B] from " + juce::String (g.from, 3) + " to " + juce::String (g.to, 3) + " now " + juce::String (g.now, 3) + " daw " + juce::String (studio->project.bpm.load(), 3)
                             + " A " + juce::String (studio->dj.deckA.effectiveBpm (studio->project.bpm.load()), 3) + " Bsync " + juce::String ((int) studio->dj.deckB.syncOn.load()) + " masterA " + juce::String ((int) studio->dj.deckA.isMaster.load()));
                        log ("B en SYNC : " + juce::String (before, 3) + " BPM, barre B -> A " + (g.ok ? "active  ok" : "bloquee (" + g.why + ")  ECHEC")
                             + "  avance " + juce::String (juce::roundToInt (g.amount * 100)) + " %");
                        studio->dj.deckB.setSync (false, 0);
                        log ("SYNC coupe : B " + juce::String (bpmB(), 3) + " BPM" + (std::abs (bpmB() - before) < 0.01 ? "  (pas de saut)  ok" : "  SAUT  ECHEC"));
                        studio->dj.deckB.setSync (true, 0);
                        juce::Timer::callAfterDelay (300, [this, log, bpmB, before]
                        {
                            studio->setTempoGlide (1, studio->tempoGlide (1).amount);   // barre B -> A saisie (écran du deck) sans la déplacer
                            juce::Timer::callAfterDelay (400, [this, log, bpmB, before]
                            {
                                const auto g = studio->tempoGlide (1);
                                log ("barre B -> A saisie : SYNC " + juce::String (studio->dj.deckB.syncOn.load() ? "ON" : "OFF") + ", B " + juce::String (bpmB(), 3)
                                     + " BPM (" + juce::String (bpmB() - before, 3) + ")  avance " + juce::String (juce::roundToInt (g.amount * 100)) + " %"
                                     + (! studio->dj.deckB.syncOn.load() && std::abs (bpmB() - before) < 0.05 ? "  (SYNC coupe sans saut)  ok" : "  ECHEC"));
                                runStripTest (log);
                            });
                        });
                    });
                });
            });
        });
    }

    // Mode test (développement) : PUSHDJ_PUSHMAP_TEST=<morceau> : commandes du Push réattribuées (éditeur), messages MIDI
    // simulés, vérifie l'effet ; PUSHDJ_SNAPSHOT_DIR : images de l'éditeur et de l'écran du Push.
    void runPushMapTest (const juce::String& track)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {});
        auto shot = [this, dir] (const juce::String& name)
        {
            if (dir.isEmpty()) return;
            auto img = window->content->createComponentSnapshot (window->content->getLocalBounds(), true, 1.0f);
            juce::File out (dir + "/" + name); out.deleteFile();
            juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
        };
        studio->dj.dawOnMaster = false;
        studio->dj.deckA.trim = -100.0f;
        studio->push->enterDJMode();
        window->content->showView (9);
        studio->loadDeck (0, juce::File (track));
        juce::Timer::callAfterDelay (2500, [this, log, shot, dir]
        {
            shot ("pushmap0.png");
            auto& m = studio->push2Map;
            m.setButtonAction (9, "play:0");          // METRONOME -> PLAY / PAUSE deck A
            m.setButtonAction (102, "page:10");       // HAUT 1 -> page EQ DECKS
            m.setRowFunction (0, 5);                  // rangée du haut -> CUE PLAY SYNC CASQUE
            m.setEncoderTarget (0, 0, 2, 3);          // MIXER encodeur 1 -> SAMPLES encodeur 4
            auto cc = [this] (int n, int v) { studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, n, v)); };
            auto& A = studio->dj.deckA;
            cc (9, 127); cc (9, 0);
            juce::Timer::callAfterDelay (300, [this, log, shot, cc, &A, dir]
            {
                log ("METRONOME (-> PLAY A) : deck A " + juce::String (A.playing.load() ? "joue" : "a l'arret") + (A.playing.load() ? "  ok" : "  ECHEC"));
                // pad du haut, colonne 2 (fonction : PLAY du deck A)
                const int note = 36 + (7 - 0) * 8 + 1;
                studio->push->simulateMidi (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100));
                studio->push->simulateMidi (juce::MidiMessage::noteOff (1, note));
                juce::Timer::callAfterDelay (300, [this, log, shot, cc, &A, dir]
                {
                    log ("pad haut 2 (rangee -> transport : PLAY A) : deck A " + juce::String (A.playing.load() ? "joue  ECHEC" : "en pause  ok"));
                    cc (102, 127); cc (102, 0);
                    juce::Timer::callAfterDelay (300, [this, log, shot, dir]
                    {
                        log ("HAUT 1 (-> page EQ DECKS) : page " + juce::String (studio->push->getDJPage()) + (studio->push->getDJPage() == 10 ? "  ok" : "  ECHEC"));
                        studio->push->setDJPage (0);
                        log ("MIXER encodeur 1 -> " + studio->push->djParamName (2, 3));
                        if (dir.isNotEmpty())
                        {
                            juce::File pf (dir + "/push_remap.png"); pf.deleteFile();
                            juce::FileOutputStream ps (pf); juce::PNGImageFormat().writeImageToStream (studio->push->renderNow(), ps);
                        }
                        // l'éditeur suit la dernière commande touchée (pad du haut)
                        juce::Timer::callAfterDelay (400, [this, shot]
                        {
                            shot ("pushmap1.png");
                            studio->push2Map.resetAll();
                            quit();
                        });
                    });
                });
            });
        });
    }

    // Mode test (développement) : PUSHDJ_LIVEPANEL_TEST=<morceau déjà préparé en kit LIVE> : fiche de l'onglet Préparation
    // (panneau LIVE), chargement du kit, lancement d'une section depuis le Push (page LIVE). PUSHDJ_SNAPSHOT_DIR : images.
    void runLivePanelTest (const juce::String& track)
    {
        auto log = [] (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
        const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {});
        auto shot = [this, dir] (const juce::String& name)
        {
            if (dir.isEmpty()) return;
            auto img = window->content->createComponentSnapshot (window->content->getLocalBounds(), true, 1.0f);
            juce::File out (dir + "/" + name); out.deleteFile();
            juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
        };
        const juce::File f (track);
        if (! pushdj::LiveKit::exists (f)) { log ("ECHEC pas de kit LIVE pour ce morceau (PUSHDJ_LIVE_DIR ?)"); setApplicationReturnValue (1); quit(); return; }
        studio->dj.live->fader = 0.0f;                // muet pendant le test
        window->content->showView (8);
        auto e = studio->library->info (f);
        e.file = f;
        if (e.title.isEmpty()) e.title = f.getFileNameWithoutExtension();
        juce::Timer::callAfterDelay (700, [this, log, shot, f, e]
        {
            if (auto* insp = findChildOfType<pushdj::TrackInspector> (window->content)) insp->show (e);
            else log ("ECHEC fiche introuvable");
            window->content->repaint();
            shot ("livepanel0.png");
            studio->liveSet->load (f);
            juce::Timer::callAfterDelay (4000, [this, log, shot, f]
            {
                const auto* k = studio->liveSet->kit();
                log (k != nullptr ? "OK    kit charge : " + k->title + ", synthe " + studio->liveSet->synthName() : juce::String ("ECHEC kit non charge"));
                auto cc = [this] (int n, int v) { studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, n, v)); };
                studio->push->enterDJMode();
                cc (pushdj::Push2Controller::Session, 127); cc (pushdj::Push2Controller::Session, 0);   // mode LIVE (page LIVE)
                studio->liveSet->launchSection (2, true);
                juce::Timer::callAfterDelay (1500, [this, log, shot, f]
                {
                    log (juce::String (studio->push->isLiveMode() && studio->push->getDJPage() == 13 ? "OK" : "ECHEC") + "    Push : SESSION -> mode LIVE, page LIVE  (DJ " + juce::String ((int) studio->push->isDJMode()) + ", LIVE " + juce::String ((int) studio->push->isLiveMode()) + ", page " + juce::String (studio->push->getDJPage()) + ")");
                    // écran du Push (page LIVE)
                    if (const auto d = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {}); d.isNotEmpty())
                    {
                        auto img = studio->push->renderNow();
                        juce::File out (d + "/livepushscreen.png"); out.deleteFile();
                        juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
                    }
                    window->content->showView (8);
                    auto e2 = studio->library->info (f); e2.file = f;
                    if (auto* insp = findChildOfType<pushdj::TrackInspector> (window->content)) insp->show (e2);
                    int playing = 0;
                    for (int s = 0; s < pushdj::live::numStems; ++s) playing += studio->liveSet->playingSection (s) == 2 ? 1 : 0;
                    log ("stems en jeu sur la section 3 : " + juce::String (playing));
                    juce::Timer::callAfterDelay (400, [this, log, shot, playing, f]
                    {
                        shot ("livepanel1.png");
                        window->content->showView (9);      // onglet Push 2 : vue LIVE de la matrice
                    });
                    juce::Timer::callAfterDelay (1400, [this, log, shot, playing, f]
                    {
                        shot ("livepush.png");
                        // page VOIX : SESSION une 2e fois, puis un pad (phrase 1 = pad en haut à gauche)
                        studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Session, 127));
                        studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Session, 0));
                        juce::Timer::callAfterDelay (300, [this, log, shot, playing, f]
                        {
                            log (juce::String (studio->push->isLiveVox() ? "OK" : "ECHEC") + "    Push : SESSION -> page VOIX");
                            studio->liveSet->voxGate = false;                 // ENTIER : le chop continue après le relâché
                            studio->push->simulateMidi (juce::MidiMessage::noteOn (1, 36 + 56, (juce::uint8) 100));
                            studio->push->simulateMidi (juce::MidiMessage::noteOff (1, 36 + 56));
                            juce::Timer::callAfterDelay (700, [this, log, shot, playing, f]
                            {
                                const int vs = studio->liveSet->voxPlayingSlot();
                                log (juce::String (vs == 0 ? "OK" : "ECHEC") + "    VOIX : le pad joue la phrase 1 (case " + juce::String (vs) + ")");
                                shot ("livevox.png");
                                if (const auto d = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {}); d.isNotEmpty())
                                {
                                    auto img = studio->push->renderNow();
                                    juce::File out (d + "/livevoxscreen.png"); out.deleteFile();
                                    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
                                }
                                studio->liveSet->stopAll (true);
                                studio->liveSet->voxStopAll();
                                const bool ok = playing > 0 && vs == 0;
                                log (ok ? "OK    page LIVE + VOIX" : "ECHEC page LIVE + VOIX");
                                runStemsPageTest (f, ok, log, shot);
                            });
                        });
                    });
                });
            });
        });
    }

    // suite du test LIVE : page STEMS (le morceau sur le deck A avec ses stems, ON / OFF, SOLO, saut de bloc)
    void runStemsPageTest (const juce::File& f, bool okSoFar, std::function<void (const juce::String&)> log, std::function<void (const juce::String&)> shot)
    {
        auto note = [this] (int pad) { studio->push->simulateMidi (juce::MidiMessage::noteOn (1, 36 + pad, (juce::uint8) 100));
                                       studio->push->simulateMidi (juce::MidiMessage::noteOff (1, 36 + pad)); };
        auto screenShot = [] (pushdj::Studio& st, const juce::String& name)
        {
            if (const auto d = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {}); d.isNotEmpty())
            {
                auto img = st.push->renderNow();
                juce::File out (d + "/" + name); out.deleteFile();
                juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
            }
        };
        studio->dj.deckA.fader = 0.0f;                // muet pendant le test
        studio->loadDeck (0, f);
        auto waited = std::make_shared<int> (0);
        auto step = std::make_shared<std::function<void()>>();
        *step = [this, f, okSoFar, log, shot, note, screenShot, waited, step]
        {
            const auto& ds = studio->liveSet->deckStems (0);
            if (! ds.ready && ++*waited < 60) { juce::Timer::callAfterDelay (250, *step); return; }
            auto fails = std::make_shared<int> (okSoFar ? 0 : 1);
            auto chk = [log, fails] (bool c, const juce::String& w) { log (juce::String (c ? "OK    " : "ECHEC ") + w); if (! c) ++*fails; };
            chk (ds.ready && studio->dj.deckA.hasStems(), "STEMS rattaches au deck A (" + studio->liveSet->deckStemsState (0) + ", " + juce::String ((int) ds.blocks.size()) + " blocs)");
            // SESSION : VOIX -> STEMS
            studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Session, 127));
            studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Session, 0));
            juce::Timer::callAfterDelay (300, [this, log, shot, note, screenShot, fails, chk]
            {
                auto& A = studio->dj.deckA;
                chk (studio->push->isLiveStems() && studio->push->liveStemsDeck() == 0, "Push : SESSION -> page STEMS, deck A");
                note (1);                                  // PLAY (rangée du bas, 2e pad)
                note (24);                                 // DRUMS OFF (rangée 5, 1er pad)
                juce::Timer::callAfterDelay (500, [this, log, shot, note, screenShot, fails, chk, &A]
                {
                    chk (A.playing.load(), "PLAY : le deck A joue");
                    chk (! A.stemOn[0].load() && A.stemOn[1].load(), "DRUMS OFF, BASSE ON");
                    note (30);                             // SOLO VOIX (rangée 5, 7e pad)
                    juce::Timer::callAfterDelay (300, [this, log, shot, note, screenShot, fails, chk, &A]
                    {
                        chk (A.stemOn[2].load() && ! A.stemOn[0].load() && ! A.stemOn[1].load() && ! A.stemOn[3].load(), "SOLO VOIX");
                        studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Scene1 + 4, 127));
                        studio->push->simulateMidi (juce::MidiMessage::controllerEvent (1, pushdj::Push2Controller::Scene1 + 4, 0));
                        juce::Timer::callAfterDelay (300, [this, log, shot, note, screenShot, fails, chk, &A]
                        {
                            bool all = true; for (auto& o : A.stemOn) all &= o.load();
                            chk (all, "scene 5 : tous les stems");
                            const auto& ds = studio->liveSet->deckStems (0);
                            const int before = ds.blockAt (A.targetSeconds());
                            const int col = (before % 8) == 3 ? 5 : 3;
                            const int target = (before / 8) * 8 + col;
                            log ("      position " + juce::String (A.targetSeconds(), 2) + " s, bloc " + juce::String (before + 1) + " -> pad colonne " + juce::String (col + 1));
                            note (56 + col);                       // matrice : rangée du haut, colonne col
                            juce::Timer::callAfterDelay (400, [this, log, shot, note, screenShot, fails, chk, &A, before, target]
                            {
                                const auto& ds2 = studio->liveSet->deckStems (0);
                                const double pos = A.targetSeconds();
                                const int now = ds2.blockAt (pos);
                                const double inBar = std::fmod (pos - ds2.kit->firstBeat, ds2.barSeconds());
                                chk (now == target || (now == target + 1 && pos - ds2.blockStart (target + 1) < 0.5),
                                     "matrice : saut au bloc " + juce::String (target + 1) + " (bloc " + juce::String (before + 1) + " -> " + juce::String (now + 1) + ", "
                                     + juce::String (pos, 2) + " s, " + juce::String (inBar, 2) + " s dans la mesure)");
                                note (24); note (25);              // DRUMS et BASSE OFF pour les images
                                juce::Timer::callAfterDelay (600, [this, log, shot, screenShot, fails, &A]
                                {
                                    screenShot (*studio, "stemsscreen.png");
                                    window->content->showView (9);
                                    juce::Timer::callAfterDelay (900, [this, log, shot, fails, &A]
                                    {
                                        shot ("stemspush.png");
                                        window->content->showView (2);   // vue DJ : rangée STEMS du deck A
                                        juce::Timer::callAfterDelay (900, [this, log, shot, fails, &A]
                                        {
                                            shot ("stemsdj.png");
                                            A.playing = false;
                                            log (*fails == 0 ? "TOUT EST OK" : "ECHEC");
                                            setApplicationReturnValue (*fails == 0 ? 0 : 1);
                                            quit();
                                        });
                                    });
                                });
                            });
                        });
                    });
                });
            });
        };
        juce::Timer::callAfterDelay (500, *step);
    }

    void runSelfTest()
    {
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEPANEL_TEST", {}); t.isNotEmpty()) { runLivePanelTest (t); return; }
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PUSHMAP_TEST", {}); t.isNotEmpty()) { runPushMapTest (t); return; }
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_GLIDE_TEST", {}); t.isNotEmpty()) { runGlideTest (t); return; }
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LEDTRAFFIC_TEST", {}); t.isNotEmpty()) { runLedTrafficTest (t); return; }
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PUSHGUARD_TEST", {}).isNotEmpty()) { runPushGuardTest(); return; }
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_AUTOMASTER_TEST", {}); t.isNotEmpty()) { runAutoMasterTest (t); return; }
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPLIVE_TEST", {}); t.isNotEmpty()) { runSnapLiveTest (t); return; }
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SAMPLER_TEST", {}); t.isNotEmpty()) { runSamplerTest (t); return; }
        if (const auto t = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_PREP_TEST", {}); t.isNotEmpty()) { runPrepTest (t); return; }
        const auto dir = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SNAPSHOT_DIR", {});
        if (dir.isEmpty()) return;
        for (int d = 0; d < 2; ++d)
        {
            const auto t = juce::SystemStats::getEnvironmentVariable (d == 0 ? "PUSHDJ_TEST_TRACK_A" : "PUSHDJ_TEST_TRACK_B", {});
            if (t.isNotEmpty()) studio->loadDeck (d, juce::File (t));
            // lecteur de l'onglet Préparation (sans lecture : pas de son pendant le test)
            if (t.isNotEmpty() && d == 0)
                studio->loadDeck (pushdj::DJEngine::prepDeck, juce::File (t), [this] { studio->dj.deckP.seekSeconds (61.3); });
        }
        auto views = std::make_shared<std::vector<int>> (std::vector<int> { 0, 4, 5, 1, 2, 8, 9 });
        auto step = std::make_shared<std::function<void (size_t)>>();
        *step = [this, dir, views, step] (size_t i)
        {
            if (i >= views->size())
            {
                studio->engine.playMode = pushdj::PlayMode::Song;
                studio->exportWav (juce::File (dir + "/export.wav"));
                quit();
                return;
            }
            window->content->showView ((*views)[i]);
            if ((*views)[i] == 2)
            {
                studio->dj.deckA.seekSeconds (45.0); studio->dj.deckB.seekSeconds (30.0);
                juce::Timer::callAfterDelay (800, [this] { studio->dj.deckA.setLoopBeats (4); });
                studio->push->enterDJMode();
            }
            juce::Timer::callAfterDelay (1500, [this, dir, views, step, i]
            {
                if ((*views)[i] == 2)
            {
                // liste : morceau du deck A suivi de ses enchaînements prévus
                const auto es = studio->library->getEntries();
                for (size_t r = 0; r < es.size(); ++r)
                    if (auto ta = studio->dj.deckA.getTrack(); ta != nullptr && es[r].file == ta->file)
                        for (size_t q = r; q < std::min (es.size(), r + 4); ++q)
                            std::printf ("liste %d : %s%s\n", (int) q, es[q].plannedDeck >= 0 ? ("  [prevu " + juce::String (es[q].plannedRank) + " deck " + juce::String (es[q].plannedDeck) + "] ").toRawUTF8() : "",
                                         es[q].title.toRawUTF8());
                std::fflush (stdout);
            }
            auto img = window->content->createComponentSnapshot (window->content->getLocalBounds(), true, 1.0f);
                juce::File out (dir + "/view" + juce::String ((*views)[i]) + ".png");
                out.deleteFile();
                juce::FileOutputStream os (out);
                juce::PNGImageFormat().writeImageToStream (img, os);
                if ((*views)[i] == 2)
                    for (int pg : { 0, 3, 4, 5, 6, 10, 11, 12 })
                    {
                        if (pg == 10) { studio->dj.deckB.killLow = true; studio->dj.deckA.eqHi = -6.0f; studio->dj.mFilter = -0.3f; }
                        studio->push->setDJPage (pg);
                        studio->push->clearFlash();
                        juce::File pf (dir + "/push_dj" + juce::String (pg) + ".png");
                        pf.deleteFile();
                        juce::FileOutputStream ps (pf);
                        juce::PNGImageFormat().writeImageToStream (studio->push->renderNow(), ps);
                    }
                if ((*views)[i] == 2)
                {
                    studio->push->forceHelp = true;
                    studio->push->clearFlash();
                    juce::File pf (dir + "/push_help.png");
                    pf.deleteFile();
                    juce::FileOutputStream ps (pf);
                    juce::PNGImageFormat().writeImageToStream (studio->push->renderNow(), ps);
                    studio->push->forceHelp = false;
                }
                (*step) (i + 1);
            });
        };
        juce::Timer::callAfterDelay (4000, [step] { (*step) (0); });
    }

    void shutdown() override
    {
        window.reset();
        studio.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr && window->content != nullptr && ! quitting)
        {
            window->content->confirmDiscard ([this] { quitting = true; quit(); });
            return;
        }
        quit();
    }

    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        const auto f = juce::File (commandLine.unquoted().trim());
        if (studio != nullptr && f.hasFileExtension ("pushdj;tdaw") && f.existsAsFile())
            window->content->confirmDiscard ([this, f] { studio->loadProject (f); });
    }

private:
    pushdj::PushDJLookAndFeel lnf;
    std::unique_ptr<pushdj::Studio> studio;
    std::unique_ptr<pushdj::MainWindow> window;
    bool quitting = false;
};

START_JUCE_APPLICATION (PushDJApp)

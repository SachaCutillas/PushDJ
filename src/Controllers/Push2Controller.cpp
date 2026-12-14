#include "Push2Controller.h"
#include "Push2Common.h"
#include "../DJ/Analysis.h"

namespace pushdj
{
    using namespace push2;

    namespace
    {
        struct ScaleDef { const char* name; std::vector<int> steps; };
        const std::vector<ScaleDef>& scales()
        {
            static const std::vector<ScaleDef> s {
                { "Major", { 0, 2, 4, 5, 7, 9, 11 } }, { "Minor", { 0, 2, 3, 5, 7, 8, 10 } },
                { "Dorian", { 0, 2, 3, 5, 7, 9, 10 } }, { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 } },
                { "Lydian", { 0, 2, 4, 6, 7, 9, 11 } }, { "Phrygian", { 0, 1, 3, 5, 7, 8, 10 } },
                { "Locrian", { 0, 1, 3, 5, 6, 8, 10 } }, { "Harmonic Minor", { 0, 2, 3, 5, 7, 8, 11 } },
                { "Melodic Minor", { 0, 2, 3, 5, 7, 9, 11 } }, { "Minor Penta", { 0, 3, 5, 7, 10 } },
                { "Major Penta", { 0, 2, 4, 7, 9 } }, { "Blues", { 0, 3, 5, 6, 7, 10 } },
                { "Whole Tone", { 0, 2, 4, 6, 8, 10 } }, { "Phrygian Dom", { 0, 1, 4, 5, 7, 8, 10 } } };
            return s;
        }
        const char* rootNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    }

    //==============================================================================
    Push2Controller::Push2Controller (Studio& s) : studio (s), project (s.project)
    {
        pushLog ("---- PushDJ demarre");
        for (auto& p : padNote) p = -1;
        for (auto& p : padChannel) p = -1;
        for (auto& p : djPressMode) p = -1;
        for (auto& p : livePadNotes) p = -1;
        for (auto& p : livePadCh) p = -1;
        for (auto& p : liveDown) p = false;
        for (auto& h : liveHeld) h.fill (-1);
        padHeldNote.fill (-1);
        padLed.fill (-1); ccLed.fill (-1);
        browseDir = studio.lastSampleDir;
        studio.onDeckPrepared = [this] (int, const juce::String& info) { flash (info); };
        startTimerHz (30);
    }

    Push2Controller::~Push2Controller()
    {
        stopTimer();
        pushLog ("---- PushDJ se ferme" + juce::String (out != nullptr ? " (Push connecte, eteint proprement)" : " (Push non connecte)"));
        studio.onDeckPrepared = nullptr;
        if (out != nullptr)
        {
            for (int i = 0; i < 64; ++i) out->sendMessageNow (juce::MidiMessage::noteOn (1, 36 + i, (juce::uint8) 0));
            for (int cc = 0; cc < 128; ++cc) out->sendMessageNow (juce::MidiMessage::controllerEvent (1, cc, 0));
        }
        if (in != nullptr) in->stop();
    }

    void Push2Controller::checkDevices()
    {
        if (isTestProcessForPush()) return;      // tests : jamais le vrai Push
        if (in != nullptr && out != nullptr)
        {
            bool still = false;
            for (auto& d : juce::MidiInput::getAvailableDevices()) still |= d.identifier == in->getIdentifier();
            if (still) return;
            in->stop(); in.reset(); out.reset();
            pushLog ("MIDI : Push deconnecte (port disparu)");
            studio.status (L ("Push 2 deconnecte", "Push 2 disconnected"));
        }

        auto pick = [] (const juce::Array<juce::MidiDeviceInfo>& list) -> juce::MidiDeviceInfo
        {
            for (auto& d : list) if (d.name.containsIgnoreCase ("Push 2") && d.name.containsIgnoreCase ("Live")) return d;
            for (auto& d : list) if (d.name.containsIgnoreCase ("Push 2") && ! d.name.containsIgnoreCase ("User")) return d;
            return {};
        };
        const auto inInfo = pick (juce::MidiInput::getAvailableDevices());
        const auto outInfo = pick (juce::MidiOutput::getAvailableDevices());
        if (inInfo.identifier.isEmpty() || outInfo.identifier.isEmpty()) return;

        in = juce::MidiInput::openDevice (inInfo.identifier, this);
        out = juce::MidiOutput::openDevice (outInfo.identifier);
        if (in == nullptr || out == nullptr)
        {
            pushLog ("MIDI : ouverture impossible (" + juce::String (in == nullptr ? "entree" : "") + (out == nullptr ? " sortie" : "") + ") " + inInfo.name);
            in.reset(); out.reset(); return;
        }
        in->start();
        pushLog ("MIDI : connecte (" + inInfo.name + " / " + outInfo.name + "), ecran " + (display.isConnected() ? "actif" : "pas encore"));

        sendSysex ({ 0x0A, 0x00 });                         // mode MIDI "Live" (port 1)
        uploadPalette();
        sendSysex ({ 0x06, (juce::uint8) std::min (127, ledBrightness) });
        sendSysex ({ 0x08, (juce::uint8) (displayBrightness & 0x7f), (juce::uint8) (displayBrightness >> 7) });
        setTouchStripMode (padMode == PadMode::DJ);
        sentBrightness = -1; runIdArmed = false; lastStatsMs = 0; lastBrightMs = 0; silentReported = false; lastGuardMs = 0;
        connectedMs = lastReplyMs = juce::Time::getMillisecondCounter();
        out->sendMessageNow (juce::MidiMessage::midiStart());
        padLed.fill (-1); ccLed.fill (-1);
        studio.status (L ("Push 2 connecte", "Push 2 connected") + (display.isConnected() ? L (" (ecran actif)", " (display on)") : juce::String()));
        flash ("PushDJ");
        if (studio.appView.load() == 2) setDJMode (true, true);   // l'onglet DJ est déjà affiché
    }

    void Push2Controller::sendSysex (std::initializer_list<juce::uint8> data)
    {
        if (out == nullptr) return;
        std::vector<juce::uint8> v { 0x00, 0x21, 0x1D, 0x01, 0x01 };
        v.insert (v.end(), data.begin(), data.end());
        out->sendMessageNow (juce::MidiMessage::createSysExMessage (v.data(), (int) v.size()));
    }

    void Push2Controller::uploadPalette()
    {
        auto entry = [this] (int idx, juce::Colour c, int w)
        {
            const int r = c.getRed(), g = c.getGreen(), b = c.getBlue();
            sendSysex ({ 0x03, (juce::uint8) idx, (juce::uint8) (r & 0x7f), (juce::uint8) (r >> 7),
                         (juce::uint8) (g & 0x7f), (juce::uint8) (g >> 7), (juce::uint8) (b & 0x7f), (juce::uint8) (b >> 7),
                         (juce::uint8) (w & 0x7f), (juce::uint8) (w >> 7) });
        };
        for (int h = 0; h < NUM_HUES; ++h)
        {
            const float hue = h / (float) NUM_HUES;
            entry (1 + h * 3 + 0, juce::Colour::fromHSV (hue, 0.9f, 1.0f, 1.0f), 100);
            entry (1 + h * 3 + 1, juce::Colour::fromHSV (hue, 0.9f, 0.35f, 1.0f), 40);
            entry (1 + h * 3 + 2, juce::Colour::fromHSV (hue, 0.9f, 0.1f, 1.0f), 12);
        }
        entry (WHITE, juce::Colour (255, 255, 255), 128);
        entry (LGRAY, juce::Colour (90, 90, 90), 60);
        entry (DGRAY, juce::Colour (24, 24, 24), 16);
        entry (VDARK, juce::Colour (8, 8, 8), 6);
        entry (GREEN, juce::Colour (0, 255, 30), 100);
        entry (GREEN_DIM, juce::Colour (0, 60, 8), 30);
        entry (RED, juce::Colour (255, 0, 0), 100);
        entry (RED_DIM, juce::Colour (70, 0, 0), 30);
        entry (ORANGE, juce::Colour (255, 110, 0), 100);
        entry (BLUE, juce::Colour (0, 60, 255), 100);
        entry (YELLOW, juce::Colour (255, 220, 0), 100);
        entry (WDIM, juce::Colour (24, 24, 24), 20);
        entry (WON, juce::Colour (255, 255, 255), 128);
        sendSysex ({ 0x05 });
    }

    void Push2Controller::reinitAfterReboot()
    {
        // le Push a redémarré (souvent : trop de courant demandé) : il a perdu la palette, la luminosité et la touch strip
        uploadPalette();
        sendSysex ({ 0x08, (juce::uint8) (displayBrightness & 0x7f), (juce::uint8) (displayBrightness >> 7) });
        setTouchStripMode (padMode == PadMode::DJ);
        padLed.fill (-1); ccLed.fill (-1); padAnim.fill (0); ccAnim.fill (0);
        sentBrightness = -1;
    }

    void Push2Controller::powerGuard()
    {
        if (out == nullptr) return;
        const auto now = juce::Time::getMillisecondCounter();
        // Surveillance PASSIVE : aucune requête n'est envoyée au Push (les requêtes 0x1A toutes les 2 s et les changements
        // de luminosité en continu sont soupçonnés de bloquer son processeur MIDI). On écoute seulement : le Push envoie
        // de lui-même un signal de vie (Active Sensing) plusieurs fois par seconde.
        // fil principal bloqué un moment (chargement...) : les messages n'ont pas pu être lus, on ne juge pas ce silence
        if (lastGuardMs != 0 && now - lastGuardMs > 1000) lastReplyMs = now;
        lastGuardMs = now;
        if (const int s = midiInSeq.load(); s != midiInSeen)
        {
            midiInSeen = s;
            lastReplyMs = now;
            if (silentReported) { silentReported = false; studio.status (L ("Push 2 : le MIDI repond de nouveau", "Push 2: MIDI is responding again")); pushLog ("MIDI : le Push repond de nouveau"); }
        }
        // Push muet (USB et écran OK, mais plus aucun message MIDI) : signalé UNE fois, sans toucher aux ports.
        // Seulement si on a déjà reçu son signal de vie (sinon un Push qu'on ne touche pas serait pris pour muet).
        if (sensingSeen.load() && ! silentReported && now - lastReplyMs > 5000)
        {
            silentReported = true;
            const juce::String msg (L ("PUSH 2 BLOQUE (MIDI) : debranchez puis rebranchez son cable USB", "PUSH 2 STUCK (MIDI): unplug and replug its USB cable"));
            pushLog ("MIDI : silence depuis " + juce::String ((now - lastReplyMs) / 1000.0, 1) + " s (plus de signal de vie) - alerte affichee ; ecran "
                     + (display.isConnected() ? "connecte" : "deconnecte") + ", LED envoyees : " + juce::String (brightnessSends) + " changements de luminosite");
            studio.status (msg);
            flash (msg);
        }

        // limiteur : trop de LED allumées fort -> luminosité globale baissée (le Push consomme moins).
        // Rarement : au plus toutes les 3 s, et seulement pour un vrai changement (8 crans) ou le retour au maximum.
        const int target = limitedBrightness(), full = std::min (127, ledBrightness);
        if (sentBrightness < 0
            || (now - lastBrightMs >= 3000 && (std::abs (target - sentBrightness) >= 8 || (target == full && target != sentBrightness))))
        {
            if (target != sentBrightness) { sendSysex ({ 0x06, (juce::uint8) target }); ++brightnessSends; }
            sentBrightness = target; lastBrightMs = now;
        }
    }

    int Push2Controller::watchdogSelfTest()
    {
        int fails = 0;
        auto check = [&fails] (const char* what, bool ok) { std::printf ("  %-66s %s\n", what, ok ? "ok" : "ECHEC"); std::fflush (stdout); if (! ok) ++fails; };
        out = juce::MidiOutput::createNewDevice ("PushDJ test chien de garde");
        if (out == nullptr) { check ("sortie MIDI virtuelle", false); return fails; }
        auto clockBehind = [this]
        {
            // horloge MIDI en retard de 4 impulsions : le timer en enverra (là où l'ancien code plantait)
            const double clocks = std::floor (studio.engine.getClockBeats() * 24.0);
            lastClockSent = clocks - 4.0;
            return clocks >= 4.0;
        };
        auto setup = [&] (juce::uint32 silentMs, juce::uint32 stallMs, bool sensing)
        {
            clockBehind();
            const auto now = juce::Time::getMillisecondCounter();
            lastGuardMs = now - stallMs; lastReplyMs = now - silentMs; silentReported = false; sensingSeen = sensing;
        };
        std::printf ("  horloge : %.2f temps\n", studio.engine.getClockBeats());
        check ("horloge MIDI en cours (impulsions a envoyer)", clockBehind());

        setup (8000, 0, true);
        timerCallback();
        check ("Push muet 8 s : signale, ports gardes ouverts, pas de plantage", out != nullptr && silentReported);
        flashUntil = 0;
        timerCallback();
        check ("signale UNE seule fois (pas de clignotement)", flashUntil == 0);
        ++midiInSeq; timerCallback();
        check ("message recu : alerte levee", ! silentReported);

        setup (8000, 5000, true);
        timerCallback();
        check ("fil principal bloque 5 s : pas d'alerte", ! silentReported);

        setup (60000, 0, false);
        timerCallback();
        check ("signal de vie jamais recu : jamais d'alerte (Push au repos)", ! silentReported);

        // luminosité rarement changée, même si la puissance des LED oscille sans arrêt
        const int b0 = brightnessSends;
        const float budget = ledBudget;
        for (int k = 0; k < 90; ++k) { ledBudget = (k % 2) ? 5.0f : 4000.0f; powerGuard(); }
        check ("luminosite : au plus 1 changement en 90 rafraichissements", brightnessSends - b0 <= 1);
        ledBudget = budget;
        out.reset();
        return fails;
    }

    int Push2Controller::limitedBrightness() const
    {
        const float pw = ledPower();
        const int b = std::min (127, ledBrightness);
        return pw > ledBudget ? std::max (12, juce::roundToInt ((float) b * ledBudget / pw)) : b;
    }

    float Push2Controller::ledPower() const
    {
        // estimation : somme des canaux R+G+B (0..1 chacun) de chaque LED RGB allumée, et du blanc des boutons blancs
        auto rgb = [] (int idx) -> float
        {
            if (idx >= 1 && idx <= NUM_HUES * 3)
            {
                static const float v[] = { 1.0f, 0.35f, 0.1f };
                const auto c = juce::Colour::fromHSV ((idx - 1) / 3 / (float) NUM_HUES, 0.9f, v[(idx - 1) % 3], 1.0f);
                return (c.getRed() + c.getGreen() + c.getBlue()) / 255.0f;
            }
            switch (idx)
            {
                case WHITE: case WON: return 3.0f;
                case LGRAY: return 3 * 90 / 255.0f;
                case DGRAY: case WDIM: return 3 * 24 / 255.0f;
                case VDARK: return 3 * 8 / 255.0f;
                case GREEN: return (255 + 30) / 255.0f;
                case GREEN_DIM: return 68 / 255.0f;
                case RED: return 1.0f;
                case RED_DIM: return 70 / 255.0f;
                case ORANGE: return 365 / 255.0f;
                case BLUE: return 315 / 255.0f;
                case YELLOW: return 475 / 255.0f;
                default: return 0.0f;
            }
        };
        float p = 0;
        for (int i = 0; i < 64; ++i) p += rgb (padLed[(size_t) i]);
        for (int i = 0; i < 128; ++i) p += rgb (ccLed[(size_t) i]);
        return p;
    }

    void Push2Controller::setTouchStripMode (bool djMode)
    {
        // DJ : volume du deck sélectionné (LED pilotées par PushDJ pour suivre le fader du deck choisi ;
        // un point plutôt qu'une barre : 1 LED au lieu de 31, le Push alimenté par l'USB seul consomme moins)
        // ; sinon pitch bend par défaut
        sendSysex ({ 0x17, (juce::uint8) (djMode ? 0x09 : 0x68) });
        stripSent = -1;
    }

    int Push2Controller::colourIndex (juce::Colour c, int level) const
    {
        if (c.getSaturation() < 0.15f) return level == 0 ? WHITE : level == 1 ? LGRAY : DGRAY;
        const int h = (int) std::round (c.getHue() * NUM_HUES) % NUM_HUES;
        return 1 + h * 3 + juce::jlimit (0, 2, level);
    }

    void Push2Controller::setPadLed (int pad, int color, int anim)
    {
        if (ledCapture) { if (juce::isPositiveAndBelow (pad, 64)) { capPad[(size_t) pad] = color; capPadAnim[(size_t) pad] = anim; } return; }
        if ((out == nullptr && ! ledDryRun) || ! juce::isPositiveAndBelow (pad, 64)) return;
        if (padLed[(size_t) pad] == color && padAnim[(size_t) pad] == anim) return;
        padLed[(size_t) pad] = color; padAnim[(size_t) pad] = anim;
        if (ledDryRun) { ledMsgs += anim > 0 ? 2 : 1; ++ledHits[(size_t) pad]; return; }
        if (anim > 0)
        {
            out->sendMessageNow (juce::MidiMessage::noteOn (1, 36 + pad, (juce::uint8) (color == GREEN ? GREEN_DIM : color == RED ? RED_DIM : VDARK)));
            out->sendMessageNow (juce::MidiMessage::noteOn (anim + 1, 36 + pad, (juce::uint8) color));
        }
        else out->sendMessageNow (juce::MidiMessage::noteOn (1, 36 + pad, (juce::uint8) color));
    }

    void Push2Controller::setCcLed (int cc, int color, int anim)
    {
        if (ledCapture) { if (juce::isPositiveAndBelow (cc, 128)) { capCc[(size_t) cc] = color; capCcAnim[(size_t) cc] = anim; capCcSet[(size_t) cc] = true; } return; }
        if ((out == nullptr && ! ledDryRun) || ! juce::isPositiveAndBelow (cc, 128)) return;
        if (ccLed[(size_t) cc] == color && ccAnim[(size_t) cc] == anim) return;
        ccLed[(size_t) cc] = color; ccAnim[(size_t) cc] = anim;
        if (ledDryRun) { ledMsgs += anim > 0 ? 2 : 1; ++ledHits[(size_t) (128 + cc)]; return; }
        if (anim > 0)
        {
            out->sendMessageNow (juce::MidiMessage::controllerEvent (1, cc, BLACK));
            out->sendMessageNow (juce::MidiMessage::controllerEvent (anim + 1, cc, color));
        }
        else out->sendMessageNow (juce::MidiMessage::controllerEvent (1, cc, color));
    }

    //==============================================================================
    // Entrée MIDI (thread MIDI)
    //==============================================================================
    void Push2Controller::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
    {
        ++midiInSeq;     // le Push est vivant (voir powerGuard)
        if (m.isActiveSense()) { sensingSeen = true; return; }   // signal de vie : rien d'autre à faire
        if (m.isSysEx())
        {
            // réponse à "Request Statistics" : alimentation (1 = bloc secteur), identifiant de session (0 = le Push a redémarré)
            const auto* d = m.getSysExData();
            if (m.getSysExDataSize() >= 8 && d[0] == 0x00 && d[1] == 0x21 && d[2] == 0x1D && d[5] == 0x1A)
            {
                statsPower = d[6]; statsRun = d[7]; ++statsSeq;
            }
            return;
        }
        if (m.isNoteOnOrOff())
        {
            const int note = m.getNoteNumber();
            if (note == 12)
            {
                // toucher du touch strip : en mode DJ, le volume ne suit que le doigt (un retour au centre
                // après le relâchement, si le Push l'impose, est ignoré)
                stripTouched = m.isNoteOn() && m.getVelocity() > 0;
                stripStartVal = -1;                   // nouveau toucher : le tempo repart d'où il est
                if (! stripTouched) stripSent = -1;   // ré-affiche le tempo réel
                return;
            }
            if (note >= 36 && note <= 99)
            {
                const int pad = note - 36;
                const int vel = m.isNoteOn() ? m.getVelocity() : 0;
                if (padMode == PadMode::DJ)
                {
                    // seuil de pression : une main posée sur les pads (appui léger) ne déclenche rien,
                    // ni à l'appui ni au relâchement ; il faut frapper le pad franchement
                    if (vel > 0) lastPadVelocity = vel;
                    if (vel > 0 && vel < studio.padThreshold.load()) { padIgnored[(size_t) pad] = true; return; }
                    if (padIgnored[(size_t) pad]) { padIgnored[(size_t) pad] = false; if (vel == 0) return; }
                }
                if (vel > 0) { lastControl = 1000 + pad; ++lastControlSeq; }     // éditeur visuel
                // relâché : la note jouée par ce pad s'arrête toujours, même si le mode a changé entre-temps
                if (vel == 0 && padHeldNote[(size_t) pad] >= 0)
                {
                    studio.playLive (padHeldChannel[(size_t) pad], juce::MidiMessage::noteOff (1, padHeldNote[(size_t) pad]));
                    padHeldNote[(size_t) pad] = -1;
                }
                if (padMode == PadMode::DJ && liveMode.load() && liveFastPad (pad, vel)) return;      // mode LIVE (pads physiques)
                if (padMode == PadMode::DJ && djFastPad (studio.push2Map.logicalPad (pad), vel)) return;
                if (vel > 0)
                {
                    const int n = padNote[(size_t) pad].load(), ch = padChannel[(size_t) pad].load();
                    if (n >= 0 && ch >= 0)
                    {
                        const float v = accent ? 1.0f : std::pow (vel / 127.0f, velocityCurve);
                        studio.playLive (ch, juce::MidiMessage::noteOn (1, n, juce::jlimit (0.05f, 1.0f, v)));
                        padHeldNote[(size_t) pad] = n; padHeldChannel[(size_t) pad] = ch;
                    }
                }
                else if (padHeldNote[(size_t) pad] >= 0)
                {
                    studio.playLive (padHeldChannel[(size_t) pad], juce::MidiMessage::noteOff (1, padHeldNote[(size_t) pad]));
                    padHeldNote[(size_t) pad] = -1;
                }
                juce::MessageManager::callAsync ([this, pad, vel] { onPad (pad, vel); });
                return;
            }
        }
        if (m.isPitchWheel())
        {
            const int v = m.getPitchWheelValue();
            if (padMode == PadMode::DJ)
            {
                if (stripTouched.load()) juce::MessageManager::callAsync ([this, v] { djStripTempo (v); });   // tempo du deck touché en dernier
            }
            else if (padMode == PadMode::Note)
                if (const int ch = studio.selectedChannelId.load(); ch >= 0) studio.playLive (ch, m);
            return;
        }
        if (m.isChannelPressure() && padMode == PadMode::Note)
        {
            if (const int ch = studio.selectedChannelId.load(); ch >= 0) studio.playLive (ch, m);
            return;
        }
        if (m.isAftertouch() || m.isMidiClock()) return;
        juce::MessageManager::callAsync ([this, m] { onMessage (m); });
    }

    void Push2Controller::onMessage (const juce::MidiMessage& m)
    {
        if (m.isController())
        {
            const int cc = m.getControllerNumber(), v = m.getControllerValue();
            const int delta = v < 64 ? v : v - 128;
            auto touched = [this] (int id) { lastControl = id; ++lastControlSeq; };
            if (cc >= TrackEnc1 && cc <= TrackEnc1 + 7) { touched (2000 + cc - TrackEnc1); onEncoder (cc - TrackEnc1, delta); return; }
            if (cc == MasterEnc) touched (2008);
            if (cc == TempoEnc) touched (2009);
            if (cc == SwingEnc) touched (2010);
            if (v > 0 && cc != MasterEnc && cc != TempoEnc && cc != SwingEnc) touched (cc);
            if (cc == MasterEnc) { onEncoder (8, delta); return; }
            if (cc == TempoEnc)  { onEncoder (9, delta); return; }
            if (cc == SwingEnc)  { onEncoder (10, delta); return; }
            onButton (cc, v > 0);
        }
        else if (m.isNoteOnOrOff())
        {
            const int n = m.getNoteNumber();
            const bool on = m.isNoteOn() && m.getVelocity() > 0;
            if (n <= 10)
            {
                // Notes de toucher : 0-7 encodeurs, 8 master, 9 swing, 10 tempo
                const int idx = n <= 8 ? n : (n == 9 ? 10 : 9);
                onEncoderTouch (idx, on);
            }
        }
    }

    //==============================================================================
    Channel* Push2Controller::channelAt (int column) const
    {
        const int i = trackOffset + column;
        return juce::isPositiveAndBelow (i, (int) project.channels.size()) ? project.channels[(size_t) i].get() : nullptr;
    }

    bool Push2Controller::isDrumLayout() const
    {
        auto* c = project.selected();
        return c != nullptr && c->isDrumLike();
    }

    bool Push2Controller::isSliceLayout() const
    {
        auto* c = project.selected();
        auto* sp = c != nullptr ? dynamic_cast<SamplerProcessor*> (c->processor.get()) : nullptr;
        return sp != nullptr && sp->getSliceMode() != SamplerProcessor::SliceOff && sp->getNumSlices() > 0;
    }

    // Gamme des pads = tonalité du set. On garde la "famille" choisie (ex. Minor Penta reste pentatonique)
    void Push2Controller::applySetKey (int key)
    {
        if (key < 0) return;
        scaleRoot = key % 12;
        const bool minor = Keys::isMinor (key);
        static const int minorFamily[] = { 1, 2, 5, 7, 8, 9, 11 };   // Minor, Dorian, Phrygian, Harm., Mel., Minor Penta, Blues
        static const int majorFamily[] = { 0, 3, 4, 10 };            // Major, Mixolydian, Lydian, Major Penta
        bool keep = false;
        if (minor) { for (int i : minorFamily) keep |= scaleIndex == i; if (! keep) scaleIndex = scaleIndex == 10 ? 9 : 1; }
        else       { for (int i : majorFamily) keep |= scaleIndex == i; if (! keep) scaleIndex = scaleIndex == 9 ? 10 : 0; }
    }

    bool Push2Controller::isInScale (int note) const
    {
        const int rel = ((note - scaleRoot) % 12 + 12) % 12;
        for (int s : scales()[(size_t) scaleIndex].steps) if (s == rel) return true;
        return false;
    }

    int Push2Controller::scaleNoteForPad (int rowFromBottom, int col) const
    {
        const int base = 12 * (octave + 2) + scaleRoot;
        if (! inKey) return juce::jlimit (0, 127, base + col + rowFromBottom * 5);
        const auto& st = scales()[(size_t) scaleIndex].steps;
        const int n = (int) st.size();
        const int degree = col + rowFromBottom * (n >= 7 ? 3 : 2);
        return juce::jlimit (0, 127, base + 12 * (degree / n) + st[(size_t) (degree % n)]);
    }

    void Push2Controller::updatePadMapping()
    {
        auto* sel = project.selected();
        const int selId = sel != nullptr ? sel->id : -1;
        for (int pad = 0; pad < 64; ++pad)
        {
            const int r = padRowTop (pad), c = padCol (pad);
            int note = -1, ch = -1;
            if (padMode == PadMode::DJ) djPadMapping (studio.push2Map.logicalPad (pad), note, ch);
            else if (padMode == PadMode::Note && sel != nullptr)
            {
                if (isSliceLayout())
                {
                    auto* sp = dynamic_cast<SamplerProcessor*> (sel->processor.get());
                    const int idx = (7 - r) * 8 + c;          // en bas à gauche = slice 1
                    if (idx < sp->getNumSlices()) { note = 36 + idx; ch = selId; }
                }
                else if (isDrumLayout())
                {
                    int idx = -1;
                    if (layoutAlt) idx = (7 - r) * 8 + c;
                    else if (r >= 4 && c < 4) idx = drumOffset + (7 - r) * 4 + c;
                    if (idx >= 0 && juce::isPositiveAndBelow (idx, (int) project.channels.size()))
                    { note = 60; ch = project.channels[(size_t) idx]->id; }
                }
                else
                {
                    if (! layoutAlt) { note = scaleNoteForPad (7 - r, c); ch = selId; }
                    else if (r >= 4) { note = scaleNoteForPad (7 - r, c); ch = selId; }
                }
            }
            padNote[(size_t) pad] = note;
            padChannel[(size_t) pad] = ch;
        }
    }

    //==============================================================================
    void Push2Controller::onPad (int pad, int vel)
    {
        if (vel > 0) shiftUsed = true;
        const int r = padRowTop (pad), c = padCol (pad);
        const bool down = vel > 0;

        if (padMode == PadMode::Session)
        {
            const int chIndex = trackOffset + c, scene = sceneOffset + r;
            auto* ch = channelAt (c);
            if (ch == nullptr) return;
            if (! down)
            {
                if (! (deleteHeld || duplicateHeld || selectHeld || muteHeld || soloHeld || stopHeld || shift))
                    studio.sessionPad (chIndex, scene, false);   // MAINTIEN : arrêt au relâchement
                return;
            }
            if (shift)
            {
                studio.toggleLaunchMode (chIndex);
                flash (ch->name + (ch->launchMode.load() == 1 ? L (" : MAINTIEN", ": GATE") : L (" : BASCULE", ": TOGGLE")));
                return;
            }
            if (deleteHeld)      { studio.deleteSessionSlot (chIndex, scene); flash (L ("Clip supprime", "Clip deleted")); }
            else if (duplicateHeld) studio.duplicateSessionSlot (chIndex, scene);
            else if (selectHeld)
            {
                studio.selectChannel (chIndex);
                const int pid = project.sessionSlot (ch->id, scene);
                if (pid >= 0) studio.selectPattern (pid);
            }
            else if (muteHeld)   { ch->mute = ! ch->mute; studio.changed(); }
            else if (soloHeld)   { ch->solo = ! ch->solo; studio.changed(); }
            else if (stopHeld)   studio.engine.stopClip (ch->id);
            else                 studio.sessionPad (chIndex, scene, true);
            return;
        }

        if (padMode == PadMode::DJ) { djOnPad (studio.push2Map.logicalPad (pad), down); return; }

        // ---- Mode Note ----
        auto* sel = project.selected();
        if (sel == nullptr) return;
        if (isSliceLayout()) return;     // les slices sont jouées directement depuis le thread MIDI
        if (isDrumLayout())
        {
            if (layoutAlt)
            {
                const int idx = (7 - r) * 8 + c;
                if (down && juce::isPositiveAndBelow (idx, (int) project.channels.size()) && ! deleteHeld)
                    studio.selectChannel (idx);
                return;
            }
            if (! down) return;
            if (r < 4)
            {
                const int step = stepPage * 32 + r * 8 + c;
                studio.toggleStep (project.selectedChannel, step);
                return;
            }
            if (c < 4)
            {
                const int idx = drumOffset + (7 - r) * 4 + c;
                if (! juce::isPositiveAndBelow (idx, (int) project.channels.size())) return;
                auto& ch = *project.channels[(size_t) idx];
                if (deleteHeld)
                {
                    studio.history.snapshot();
                    if (auto* p = project.currentPattern()) { const juce::ScopedLock sl (project.lock); p->notes.erase (ch.id); }
                    flash (L ("Notes effacees : ", "Notes cleared: ") + ch.name);
                    studio.changed (true);
                }
                else if (muteHeld) { ch.mute = ! ch.mute; studio.changed(); }
                else if (soloHeld) { ch.solo = ! ch.solo; studio.changed(); }
                else studio.selectChannel (idx);
                return;
            }
            const int bar = (r - 4) * 4 + (c - 4);
            if (auto* p = project.currentPattern())
            {
                if (shift) { studio.setPatternLength (p->id, (bar + 1) * TICKS_PER_BAR); flash (L ("Longueur : ", "Length: ") + juce::String (bar + 1) + L (" mesure(s)", " bar(s)")); }
                else stepPage = bar / 2;
            }
            return;
        }

        // mélodique
        if (! layoutAlt || r >= 4)
        {
            const int note = scaleNoteForPad (7 - r, c);
            notePressed[(size_t) note] = down;
            if (down) selectedStepNote = note;
            return;
        }
        if (! down) return;
        auto* p = project.currentPattern();
        if (p == nullptr) return;
        const int start = (stepPage * 32 + r * 8 + c) * TICKS_PER_STEP;
        studio.history.snapshot();
        {
            const juce::ScopedLock sl (project.lock);
            auto& v = p->notesFor (sel->id);
            auto it = std::find_if (v.begin(), v.end(), [&] (const pushdj::Note& n) { return n.start == start && n.key == selectedStepNote; });
            if (it != v.end()) v.erase (it);
            else
            {
                v.push_back ({ selectedStepNote, start, TICKS_PER_STEP, accent ? 1.0f : 0.8f });
                if (start >= p->lengthTicks) p->lengthTicks = (start / TICKS_PER_BAR + 1) * TICKS_PER_BAR;
            }
        }
        studio.changed (true);
    }

    //==============================================================================
    void Push2Controller::onButton (int cc, bool down)
    {
        auto& eng = studio.engine;
        if (cc != Shift && down) shiftUsed = true;

        // Mode DJ : commande réattribuée dans l'éditeur (onglet Push 2)
        if (padMode == PadMode::DJ && ! remapping)
        {
            const auto act = studio.push2Map.buttonAction (cc);
            if (act.isNotEmpty())
            {
                if (act == "none") return;
                if (act.startsWith ("cc:"))
                {
                    const int m = act.substring (3).getIntValue();
                    if (m != cc) { remapping = true; onButton (m, down); remapping = false; return; }
                }
                else { djRunAction (act, down); return; }
            }
        }

        // Boutons modificateurs
        switch (cc)
        {
            case Shift: shift = down; shiftAtomic = down; if (down) { shiftDownMs = juce::Time::getMillisecondCounter(); shiftUsed = false; } return;
            case Select: selectHeld = down; return;
            case Delete:
                deleteHeld = down;
                if (down && padMode == PadMode::Note && shift)
                {
                    auto* p = project.currentPattern();
                    auto* ch = project.selected();
                    if (p != nullptr && ch != nullptr)
                    {
                        studio.history.snapshot();
                        { const juce::ScopedLock sl (project.lock); p->notes.erase (ch->id); }
                        flash (L ("Pattern efface pour ", "Pattern cleared for ") + ch->name);
                        studio.changed (true);
                    }
                }
                return;
            case Duplicate:
                duplicateHeld = down;
                if (down && shift) { studio.clonePattern (project.currentPatternId); flash (L ("Pattern clone", "Pattern cloned")); }
                return;
            case Mute:
                muteHeld = down;
                if (down && shift) if (auto* ch = project.selected()) { ch->mute = ! ch->mute; studio.changed(); }
                return;
            case Solo:
                soloHeld = down;
                if (down && shift) if (auto* ch = project.selected()) { ch->solo = ! ch->solo; studio.changed(); }
                return;
            case StopClip:
                stopHeld = down;
                if (down && shift) { eng.stopAllClips(); flash (L ("Stop tous les clips", "Stop all clips")); }
                return;
            default: break;
        }

        if (padMode == PadMode::DJ && cc == AddDevice) { if (down) toggleStemsView(); return; }   // ADD DEVICE : vue STEMS <-> DJ
        if (padMode == PadMode::DJ && liveOnButton (cc, down)) return;     // mode LIVE (SESSION, LAYOUT, scènes, NEW...)
        if (padMode == PadMode::DJ && djOnButton (cc, down)) return;

        if (! down) return;

        if (cc >= LowerRow && cc <= LowerRow + 7) { onLowerButton (cc - LowerRow); return; }
        if (cc >= UpperRow && cc <= UpperRow + 7) { onUpperButton (cc - UpperRow); return; }
        if (cc >= Scene1 && cc <= Scene1 + 7) { onSceneButton (cc - Scene1); return; }

        switch (cc)
        {
            case Play:
                if (shift) { eng.stop(); eng.stop(); flash (L ("Retour au debut", "Back to start")); }
                else eng.togglePlay();
                break;
            case Record:
                if (shift) { studio.captureMidi(); break; }
                if (! eng.recording) studio.history.snapshot();
                eng.recording = ! eng.recording;
                if (eng.recording && ! eng.isPlaying() && padMode != PadMode::Session) eng.play();
                flash (eng.recording ? L ("Enregistrement", "Recording") : L ("Enregistrement arrete", "Recording stopped"));
                break;
            case Automate:
                eng.playMode = eng.playMode.load() == PlayMode::Pattern ? PlayMode::Song : PlayMode::Pattern;
                flash (eng.playMode.load() == PlayMode::Song ? L ("Mode SONG (playlist)", "SONG mode (playlist)") : L ("Mode PATTERN", "PATTERN mode"));
                studio.changed();
                break;
            case FixedLength:
            {
                static const int bars[] = { 1, 2, 4, 8, 16 };
                if (shift || studio.fixedLengthBars.load() > 0)
                {
                    if (shift) { fixedIdx = (fixedIdx + 1) % 5; studio.fixedLengthBars = bars[fixedIdx]; }
                    else studio.fixedLengthBars = 0;
                }
                else studio.fixedLengthBars = bars[fixedIdx];
                flash (studio.fixedLengthBars.load() > 0 ? L ("Longueur fixe : ", "Fixed length: ") + juce::String (studio.fixedLengthBars.load()) + L (" mesure(s)", " bar(s)")
                                                         : L ("Longueur libre", "Free length"));
                break;
            }
            case New:
            {
                const int id = studio.newPattern();
                if (auto* ch = project.selected(); ch != nullptr && padMode == PadMode::Session)
                {
                    int scene = 0;
                    while (project.sessionSlot (ch->id, scene) >= 0) ++scene;
                    const juce::ScopedLock sl (project.lock);
                    project.setSessionSlot (ch->id, scene, id);
                }
                flash (L ("Nouveau pattern", "New pattern"));
                studio.changed (true);
                break;
            }
            case DoubleLoop: studio.doublePattern (project.currentPatternId); flash (L ("Boucle doublee", "Loop doubled")); break;
            case Quantize:
                if (shift) { eng.recordQuantize = ! eng.recordQuantize; flash (eng.recordQuantize ? L ("Quantification a l'enregistrement : ON", "Record quantize: ON") : L ("Quantification a l'enregistrement : OFF", "Record quantize: OFF")); }
                else if (auto* ch = project.selected()) studio.quantizePattern (project.currentPatternId, ch->id, TICKS_PER_STEP);
                break;
            case Undo: if (shift) studio.redo(); else studio.undo(); flash (shift ? L ("Retablir", "Redo") : L ("Annuler", "Undo")); break;
            case Convert:
                studio.sceneToPlaylist (sceneOffset);
                flash ("Scene " + juce::String (sceneOffset + 1) + " -> Playlist");
                break;
            case TapTempo: studio.tapTempo(); break;
            case Metronome: eng.metronome = ! eng.metronome; break;
            case Setup: screen = screen == Screen::Setup ? Screen::Device : Screen::Setup; break;
            case User: setDJMode (padMode != PadMode::DJ); break;
            case AddDevice:
                screenBeforeBrowse = screen == Screen::Browse ? screenBeforeBrowse : screen;
                screen = Screen::Browse; browseCategory = 1; browseForFx = true; browseNewChannel = false; browseCursor = 0; refreshBrowse();
                break;
            case AddTrack:
                screenBeforeBrowse = screen == Screen::Browse ? screenBeforeBrowse : screen;
                screen = Screen::Browse; browseCategory = 0; browseNewChannel = true; browseForFx = false; browseCursor = 0; refreshBrowse();
                break;
            case Device: screen = Screen::Device; masterFocus = false; break;
            case Mix: screen = Screen::Mix; break;
            case Clip: screen = Screen::Clip; break;
            case Browse:
                if (screen == Screen::Browse) { screen = screenBeforeBrowse; break; }
                screenBeforeBrowse = screen;
                screen = Screen::Browse;
                browseNewChannel = false; browseForFx = false;
                if (padMode == PadMode::DJ) browseCategory = 4;
                refreshBrowse();
                break;
            case Master:
                masterFocus = ! masterFocus; deviceIndex = 0; paramBank = 0;
                screen = Screen::Device;
                flash (masterFocus ? juce::String ("Master") : L ("Canal", "Track"));
                break;
            case Scale: screen = screen == Screen::Scale ? Screen::Device : Screen::Scale; break;
            case Layout:
                if (shift)
                {
                    // SHIFT + LAYOUT : sampler en ONE SHOT (joue jusqu'au bout) ou MAINTIEN (s'arrête au relâchement)
                    if (auto* sp = project.selected() != nullptr ? dynamic_cast<SamplerProcessor*> (project.selected()->processor.get()) : nullptr)
                    {
                        sp->setOneShot (! sp->isOneShot());
                        flash (sp->isOneShot() ? L ("Pads : ONE SHOT (le son va jusqu'au bout)", "Pads: ONE SHOT (sound plays to the end)") : L ("Pads : MAINTIEN (le son s'arrete au relachement)", "Pads: GATE (sound stops on release)"));
                    }
                    break;
                }
                layoutAlt = ! layoutAlt; flash (layoutAlt ? L ("Disposition B", "Layout B") : L ("Disposition A", "Layout A")); break;
            case Note: padMode = PadMode::Note; setTouchStripMode (false); if (screen == Screen::DJ) screen = Screen::Device; break;
            case Session:
                if (padMode == PadMode::DJ) { setDJMode (false); break; }
                padMode = PadMode::Session; setTouchStripMode (false); if (screen == Screen::DJ) screen = Screen::Mix; break;
            case Repeat: eng.repeatOn = ! eng.repeatOn; flash (eng.repeatOn ? "Note repeat ON" : "Note repeat OFF"); break;
            case Accent: accent = ! accent; flash (accent ? "Accent ON" : "Accent OFF"); break;
            case OctaveUp:
                if (isDrumLayout()) drumOffset = std::min (drumOffset + 16, std::max (0, (int) project.channels.size() - 1));
                else octave = std::min (octave + 1, 7);
                break;
            case OctaveDown:
                if (isDrumLayout()) drumOffset = std::max (0, drumOffset - 16);
                else octave = std::max (octave - 1, -2);
                break;
            case PageLeft:
                if (screen == Screen::Device) paramBank = std::max (0, paramBank - 1);
                else stepPage = std::max (0, stepPage - 1);
                break;
            case PageRight:
                if (screen == Screen::Device) ++paramBank;
                else if (auto* p = project.currentPattern()) stepPage = std::min (stepPage + 1, std::max (0, (p->lengthTicks / TICKS_PER_STEP - 1) / 32));
                break;
            case Left: case Right: case Up: case Down:
            {
                const int step = shift ? 8 : 1;
                if (screen == Screen::Browse)
                {
                    if (cc == Up) browseCursor = std::max (0, browseCursor - step);
                    else if (cc == Down) browseCursor = std::min ((int) browseItems.size() - 1, browseCursor + step);
                    else if (cc == Left) browseAction (6);
                    else browseAction (0);
                    break;
                }
                if (padMode == PadMode::Session)
                {
                    if (cc == Left) trackOffset = std::max (0, trackOffset - step);
                    if (cc == Right) trackOffset = std::min (std::max (0, (int) project.channels.size() - 1), trackOffset + step);
                    if (cc == Up) sceneOffset = std::max (0, sceneOffset - step);
                    if (cc == Down) { sceneOffset += step; const juce::ScopedLock sl (project.lock); project.ensureScenes (sceneOffset + 8); }
                }
                else if (padMode == PadMode::Note)
                {
                    if (cc == Left)  studio.selectChannel (project.selectedChannel - 1);
                    if (cc == Right) studio.selectChannel (project.selectedChannel + 1);
                    const int pi = project.patternIndex (project.currentPatternId);
                    if (cc == Up && pi > 0) studio.selectPattern (project.patterns[(size_t) pi - 1]->id);
                    if (cc == Down && pi + 1 < (int) project.patterns.size()) studio.selectPattern (project.patterns[(size_t) pi + 1]->id);
                    if (cc == Up || cc == Down) if (auto* p = project.currentPattern()) flash (p->name);
                }
                else
                {
                    // DJ : flèches = navigation dans la bibliothèque
                    if (cc == Up) studio.library->moveCursor (-step);
                    if (cc == Down) studio.library->moveCursor (step);
                    if (cc == Left) studio.loadDeck (0, studio.library->entry (studio.library->cursor).file);
                    if (cc == Right) studio.loadDeck (1, studio.library->entry (studio.library->cursor).file);
                }
                break;
            }
            default: break;
        }
    }

    void Push2Controller::onSceneButton (int i)
    {
        auto& eng = studio.engine;
        if (padMode == PadMode::Note && eng.repeatOn)
        {
            // 1/4, 1/4t, 1/8, 1/8t, 1/16, 1/16t, 1/32, 1/32t
            static const int rates[] = { PPQ, PPQ * 2 / 3, PPQ / 2, PPQ / 3, PPQ / 4, PPQ / 6, PPQ / 8, PPQ / 12 };
            static const char* names[] = { "1/4", "1/4t", "1/8", "1/8t", "1/16", "1/16t", "1/32", "1/32t" };
            eng.repeatTicks = rates[i];
            flash (juce::String ("Repeat ") + names[i]);
            return;
        }
        if (padMode == PadMode::DJ) { djOnScene (i); return; }
        const int scene = sceneOffset + i;
        if (shift) { studio.sceneToPlaylist (scene); flash ("Scene " + juce::String (scene + 1) + " -> Playlist"); return; }
        eng.launchScene (scene);
    }

    void Push2Controller::onLowerButton (int i)
    {
        if (screen == Screen::Browse) { browseAction (i); return; }
        if (screen == Screen::Device)
        {
            auto chain = deviceChain();
            if (juce::isPositiveAndBelow (i, (int) chain.size()))
            {
                if (deviceIndex == i || shift)
                {
                    juce::String name;
                    deviceIndex = i;
                    if (auto* p = currentDevice (&name)) studio.openEditor (p, name);
                }
                deviceIndex = i; paramBank = 0;
            }
            return;
        }
        if (screen == Screen::Scale)
        {
            if (i < 4) { scaleRoot = 8 + i; autoScale = false; flash (L ("Tonique ", "Root ") + rootNames[scaleRoot]); }
            else if (i == 4)
            {
                autoScale = ! autoScale; autoKeyApplied = -2;
                flash (autoScale ? L ("Gamme AUTO : suit la tonalite du deck master", "AUTO scale: follows the master deck's key") : L ("Gamme manuelle", "Manual scale"));
            }
            else if (i == 5) inKey = ! inKey;
            else if (i == 7) screen = Screen::Device;
            return;
        }
        if (screen == Screen::DJ) { djOnLower (i, true); return; }

        // Sélection de canal (+ modificateurs)
        const int idx = trackOffset + i;
        if (! juce::isPositiveAndBelow (idx, (int) project.channels.size())) return;
        auto& ch = *project.channels[(size_t) idx];
        if (muteHeld)      { ch.mute = ! ch.mute; studio.changed(); }
        else if (soloHeld) { ch.solo = ! ch.solo; studio.changed(); }
        else if (stopHeld) studio.engine.stopClip (ch.id);
        else if (deleteHeld)
        {
            studio.history.snapshot();
            if (auto* p = project.currentPattern()) { const juce::ScopedLock sl (project.lock); p->notes.erase (ch.id); }
            flash (L ("Notes effacees : ", "Notes cleared: ") + ch.name);
            studio.changed (true);
        }
        else if (duplicateHeld) studio.cloneChannel (idx);
        else if (shift && padMode == PadMode::Session)
        {
            // SHIFT + bouton du bas (Session) : CASQUE = pré-écoute du canal au casque seulement
            ch.preCue = ! ch.preCue.load();
            flash (ch.preCue.load() ? L ("CASQUE : ", "CUE: ") + ch.name + L (" au casque seulement (SHIFT + bouton = facade)", " in headphones only (SHIFT + button = main)")
                                    : L ("FACADE : ", "MAIN: ") + ch.name + L (" part aux enceintes", " goes to the speakers"));
            studio.changed();
        }
        else
        {
            if (project.selectedChannel == idx && shift) studio.openEditor (ch.processor.get(), ch.name);
            studio.selectChannel (idx);
            deviceIndex = 0; paramBank = 0;
        }
    }

    void Push2Controller::onUpperButton (int i)
    {
        switch (screen)
        {
            case Screen::Device: paramBank = (paramBank / 8) * 8 + i; break;
            case Screen::Mix: mixPage = std::min (i, 2); break;
            case Screen::Browse: browseCategory = std::min (i, 5); browseCursor = 0; refreshBrowse(); break;
            case Screen::Scale: scaleRoot = i; autoScale = false; flash (L ("Tonique ", "Root ") + rootNames[i]); break;
            case Screen::Clip:
            {
                auto* p = project.currentPattern();
                auto* ch = project.selected();
                if (p == nullptr) break;
                if (i == 0) studio.setPatternLength (p->id, std::max (TICKS_PER_BAR, p->lengthTicks - TICKS_PER_BAR));
                if (i == 1) studio.setPatternLength (p->id, p->lengthTicks + TICKS_PER_BAR);
                if (i == 2) studio.doublePattern (p->id);
                if (i == 3 && ch) studio.quantizePattern (p->id, ch->id, TICKS_PER_STEP);
                if (i == 4 && ch) { studio.history.snapshot(); { const juce::ScopedLock sl (project.lock); p->notes.erase (ch->id); } studio.changed (true); }
                if (i == 5) studio.clonePattern (p->id);
                if (i == 6) studio.newPattern();
                if (i == 7) { p->colour = channelPalette (juce::Random::getSystemRandom().nextInt (12)); studio.changed (true); }
                break;
            }
            case Screen::DJ: djOnUpper (i); break;
            default: break;
        }
    }

    //==============================================================================
    std::vector<std::pair<juce::String, juce::AudioProcessor*>> Push2Controller::deviceChain()
    {
        std::vector<std::pair<juce::String, juce::AudioProcessor*>> v;
        int insert = 0;
        if (! masterFocus)
        {
            auto* ch = project.selected();
            if (ch == nullptr) return v;
            v.push_back ({ ch->processor ? ch->processor->getName() : ch->name, ch->processor.get() });
            insert = ch->insert;
        }
        if (juce::isPositiveAndBelow (insert, (int) project.inserts.size()))
            for (auto& s : project.inserts[(size_t) insert]->fx)
                if (s != nullptr && s->processor != nullptr) v.push_back ({ s->name, s->processor.get() });
        return v;
    }

    juce::AudioProcessor* Push2Controller::currentDevice (juce::String* name)
    {
        auto chain = deviceChain();
        if (chain.empty()) return nullptr;
        deviceIndex = juce::jlimit (0, (int) chain.size() - 1, deviceIndex);
        if (name) *name = chain[(size_t) deviceIndex].first;
        return chain[(size_t) deviceIndex].second;
    }

    float Push2Controller::detent (int slot, float cur, float next, float def, float eps)
    {
        constexpr int holdTicks = 10;                 // crans d'encodeur pour sortir du cran
        if (! juce::isPositiveAndBelow (slot, (int) detentHold.size()) || next == cur) return next;
        auto& h = detentHold[(size_t) slot];
        const int dir = next > cur ? 1 : -1;
        if (std::abs (cur - def) <= eps)
        {
            // sur le cran : on y reste tant qu'on n'a pas tourné assez dans le même sens
            if (h * dir < 0) h = 0;
            h += dir;
            if (std::abs (h) < holdTicks) return def;
            h = 0;
            return next;
        }
        h = 0;
        if ((cur < def && next >= def) || (cur > def && next <= def)) return def;   // on passe par le défaut : on s'arrête dessus
        return next;
    }

    void Push2Controller::tweakParam (juce::AudioProcessorParameter* p, int delta, int slot)
    {
        if (p == nullptr) return;
        const bool stepped = p->getNumSteps() < 40 && p->getNumSteps() > 1;
        const float step = stepped ? 1.0f / (p->getNumSteps() - 1) / 6.0f : (shift ? 0.0008f : 0.005f);
        const float cur = p->getValue();
        float v = juce::jlimit (0.0f, 1.0f, cur + fine (delta) * step);
        if (! stepped) v = detent (slot, cur, v, p->getDefaultValue(), 0.0005f);   // cran sur la valeur par défaut du plug-in
        p->setValueNotifyingHost (v);
    }

    void Push2Controller::onEncoderTouch (int index, bool touched)
    {
        if (! juce::isPositiveAndBelow (index, 11)) return;
        touchedEncoders[(size_t) index] = touched ? 1 : 0;
        // JOG : toucher l'encodeur = poser la main sur le disque (pause : déplacer le curseur ; SHIFT en lecture : scratch)
        // (page JOG : encodeurs 1 et 5 ; page MIXER : encodeurs 2 et 6)
        if (padMode == PadMode::DJ && screen == Screen::DJ && index < 8)
        {
            int tp = djPage, ti = index;
            studio.push2Map.encoderTarget (djPage, index, tp, ti);
            if ((tp == 12 && ti % 4 == 0) || (tp == 0 && ti % 4 == 1))
            {
                auto& dk = studio.dj.deck (ti / 4);
                dk.jogTouch (touched && (! dk.playing.load() || shift));
            }
        }
        if (screen == Screen::Device && index < 8)
            if (auto* dev = currentDevice())
            {
                auto params = dev->getParameters();
                const int pi = paramBank * 8 + index;
                if (juce::isPositiveAndBelow (pi, params.size()))
                {
                    auto* p = params[pi];
                    if (touched)
                    {
                        if (deleteHeld) p->setValueNotifyingHost (p->getDefaultValue());
                        p->beginChangeGesture();
                    }
                    else p->endChangeGesture();
                }
            }
    }

    void Push2Controller::onEncoder (int index, int delta)
    {
        shiftUsed = true;
        static std::array<float, 11> accum {};
        auto stepped = [&] (int threshold) -> int
        {
            accum[(size_t) index] += (float) delta;
            const int s = (int) (accum[(size_t) index] / (float) threshold);
            accum[(size_t) index] -= (float) (s * threshold);
            return s;
        };

        if (padMode == PadMode::DJ && (screen == Screen::DJ || index >= 8)) { djOnEncoder (index, delta); return; }
        if (index == 9) { studio.setBpm (project.bpm.load() + delta * (shift ? 0.1 : 1.0)); flash (juce::String (project.bpm.load(), shift ? 2 : 0) + " BPM"); return; }
        if (index == 10)
        {
            project.swing = juce::jlimit (0.0f, 1.0f, project.swing.load() + delta * 0.01f);   // défaut 0 = butée
            flash ("Swing " + juce::String (juce::roundToInt (project.swing.load() * 100)) + " %");
            return;
        }
        if (index == 8)
        {
            if (padMode == PadMode::DJ)
            {
                const float c = studio.dj.crossfader.load();
                studio.dj.crossfader = detent (160, c, juce::jlimit (-1.0f, 1.0f, c + fine (delta) * 0.01f), 0.0f);
            }
            else { auto& m = *project.inserts[0]; m.volume = detent (161, m.volume, juce::jlimit (0.0f, 1.0f, m.volume + fine (delta) * 0.004f), 0.8f); }
            return;
        }

        switch (screen)
        {
            case Screen::Device:
                if (auto* dev = currentDevice())
                {
                    auto params = dev->getParameters();
                    const int pi = paramBank * 8 + index;
                    if (juce::isPositiveAndBelow (pi, params.size())) tweakParam (params[pi], delta, 120 + index);
                }
                break;
            case Screen::Mix:
                if (mixPage == 2)
                {
                    const int ins = trackOffset + index + 1;
                    if (juce::isPositiveAndBelow (ins, (int) project.inserts.size()))
                    {
                        auto& v = project.inserts[(size_t) ins]->volume;
                        v = detent (128 + index, v, juce::jlimit (0.0f, 1.0f, v + fine (delta) * 0.004f), 0.8f);
                    }
                }
                else if (auto* ch = channelAt (index))
                {
                    if (mixPage == 0) ch->volume = detent (136 + index, ch->volume, juce::jlimit (0.0f, 1.0f, ch->volume + fine (delta) * (shift ? 0.001f : 0.004f)), 0.78f);
                    else ch->pan = detent (144 + index, ch->pan, juce::jlimit (-1.0f, 1.0f, ch->pan + fine (delta) * 0.008f), 0.0f);   // cran au centre
                }
                break;
            case Screen::Clip:
            {
                auto* p = project.currentPattern();
                auto* ch = project.selected();
                if (p == nullptr) break;
                if (index == 0) if (int s = stepped (10)) studio.setPatternLength (p->id, juce::jlimit (TICKS_PER_BAR, TICKS_PER_BAR * 64, p->lengthTicks + s * TICKS_PER_BAR));
                if (index == 1 && ch != nullptr)
                    if (int s = stepped (8))
                    {
                        const juce::ScopedLock sl (project.lock);
                        for (auto& n : p->notesFor (ch->id)) n.key = juce::jlimit (0, 127, n.key + s);
                        flash (L ("Transposition ", "Transpose ") + juce::String (s > 0 ? "+" : "") + juce::String (s));
                    }
                if (index == 2 && ch != nullptr)
                {
                    const juce::ScopedLock sl (project.lock);
                    for (auto& n : p->notesFor (ch->id)) n.velocity = juce::jlimit (0.05f, 1.0f, n.velocity + fine (delta) * 0.004f);
                }
                if (index == 3) if (int s = stepped (10))
                {
                    const int pi = juce::jlimit (0, (int) project.patterns.size() - 1, project.patternIndex (p->id) + s);
                    studio.selectPattern (project.patterns[(size_t) pi]->id);
                }
                if (index == 4) project.swing = juce::jlimit (0.0f, 1.0f, project.swing.load() + delta * 0.01f);
                studio.changed();
                break;
            }
            case Screen::Browse:
                if (int s = stepped (shift ? 1 : 5))
                    browseCursor = juce::jlimit (0, std::max (0, (int) browseItems.size() - 1), browseCursor + s * (index == 1 ? 10 : 1));
                break;
            case Screen::Scale:
                if (index == 0) if (int s = stepped (10)) { scaleRoot = ((scaleRoot + s) % 12 + 12) % 12; autoScale = false; }
                if (index == 1) if (int s = stepped (10)) scaleIndex = juce::jlimit (0, (int) scales().size() - 1, scaleIndex + s);
                break;
            case Screen::Setup:
                switch (index)
                {
                    case 0: ledBrightness = juce::jlimit (0, 127, ledBrightness + delta); sendSysex ({ 0x06, (juce::uint8) ledBrightness }); sentBrightness = -1; break;
                    case 1: displayBrightness = juce::jlimit (0, 255, displayBrightness + delta * 2);
                            sendSysex ({ 0x08, (juce::uint8) (displayBrightness & 0x7f), (juce::uint8) (displayBrightness >> 7) }); break;
                    case 2: velocityCurve = detent (152, velocityCurve, juce::jlimit (0.3f, 3.0f, velocityCurve + delta * 0.01f), 1.0f); break;
                    case 3: if (int s = stepped (10))
                            {
                                static const int q[] = { 0, PPQ, TICKS_PER_BAR, TICKS_PER_BAR * 2 };
                                int cur = 0; for (int k = 0; k < 4; ++k) if (q[k] == studio.engine.launchQuantizeTicks.load()) cur = k;
                                studio.engine.launchQuantizeTicks = q[juce::jlimit (0, 3, cur + s)];
                            } break;
                    case 4: studio.engine.metronomeLevel = juce::jlimit (0.0f, 1.0f, studio.engine.metronomeLevel.load() + delta * 0.01f); break;
                    case 5: if (int s = stepped (10))
                            {
                                static const float r[] = { 0.06f, 0.10f, 0.16f, 0.25f };
                                int cur = 0; for (int k = 0; k < 4; ++k) if (std::abs (r[k] - studio.dj.deckA.tempoRange.load()) < 0.001f) cur = k;
                                const float nr = r[juce::jlimit (0, 3, cur + s)];
                                studio.dj.deckA.tempoRange = nr; studio.dj.deckB.tempoRange = nr;
                            } break;
                    case 6: if (int s = stepped (10)) studio.engine.cueOutPair = juce::jlimit (-2, 3, studio.engine.cueOutPair.load() + s); break;
                    case 7: if (int s = stepped (10)) studio.dj.dawCrossfaderSide = ((studio.dj.dawCrossfaderSide.load() + s) % 3 + 3) % 3; break;
                    default: break;
                }
                break;
            case Screen::DJ: break;
        }
    }

    void Push2Controller::onTouchStrip (int) {}

    //==============================================================================
    // NAVIGATEUR
    //==============================================================================
    void Push2Controller::refreshBrowse()
    {
        browseItems.clear();
        switch (browseCategory)
        {
            case 0: browseItems = studio.instrumentItems(); break;
            case 1: browseItems = studio.effectItems(); break;
            case 2:
            {
                if (! browseDir.isDirectory()) browseDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
                auto dirs = browseDir.findChildFiles (juce::File::findDirectories, false);
                dirs.sort();
                for (auto& d : dirs) if (! d.getFileName().startsWithChar ('.'))
                    browseItems.push_back ({ LoadableItem::Sample, "[" + d.getFileName() + "]", "dir", {}, d });
                auto files = browseDir.findChildFiles (juce::File::findFiles, false);
                files.sort();
                for (auto& f : files)
                    if (Library::isAudioFile (f)) browseItems.push_back ({ LoadableItem::Sample, f.getFileName(), {}, {}, f });
                    else if (f.hasFileExtension ("mid;midi")) browseItems.push_back ({ LoadableItem::Midi, f.getFileName(), {}, {}, f });
                break;
            }
            case 3:
                for (auto& id : builtinDrumIds())
                    browseItems.push_back ({ LoadableItem::Sample, "PushDJ " + id.fromFirstOccurrenceOf (":", false, false), id, {}, {} });
                break;
            case 4:
                for (auto& e : studio.library->getEntries())
                    browseItems.push_back ({ LoadableItem::Sample, (e.artist.isNotEmpty() ? e.artist + " - " : juce::String()) + e.title
                                                                     + (e.bpm > 0 ? "  [" + juce::String (e.bpm, 1) + "]" : juce::String()),
                                             "track", {}, e.file });
                browseCursor = studio.library->cursor;
                break;
            case 5:
                for (auto& f : studio.projectsDir().findChildFiles (juce::File::findFiles, true, "*.pushdj;*.tdaw"))
                    browseItems.push_back ({ LoadableItem::Project, f.getFileNameWithoutExtension(), {}, {}, f });
                break;
            default: break;
        }
        browseCursor = juce::jlimit (0, std::max (0, (int) browseItems.size() - 1), browseCursor);
    }

    void Push2Controller::browseAction (int button)
    {
        if (button == 7) { screen = screenBeforeBrowse; return; }
        if (button == 6 && browseCategory == 2)
        {
            browseDir = browseDir.getParentDirectory(); browseCursor = 0; refreshBrowse(); return;
        }
        if (! juce::isPositiveAndBelow (browseCursor, (int) browseItems.size())) return;
        const auto item = browseItems[(size_t) browseCursor];

        switch (browseCategory)
        {
            case 0:
                if (button == 0 && ! browseNewChannel) { studio.replaceInstrument (project.selectedChannel, item); flash (L ("Instrument : ", "Instrument: ") + item.name); }
                else if (button == 0 || button == 1)
                {
                    if (item.kind == LoadableItem::PluginInstrument) studio.addPluginChannel (item.desc);
                    else if (item.id == "pushdj.sampler") studio.addSamplerChannel (nullptr, "Sampler");
                    else studio.addSynthChannel();
                    flash (L ("Nouveau canal : ", "New track: ") + item.name);
                    screen = screenBeforeBrowse;
                }
                break;
            case 1:
                if (button == 0 || button == 1)
                {
                    const int insert = masterFocus ? 0 : (project.selected() ? project.selected()->insert : 0);
                    const int slot = studio.firstFreeFxSlot (insert);
                    if (slot >= 0) { studio.setInsertFx (insert, slot, item); flash (L ("Effet : ", "Effect: ") + item.name); screen = Screen::Device; }
                    else flash (L ("Plus de slot libre", "No free slot left"));
                }
                break;
            case 2:
                if (item.id == "dir") { if (button == 0 || button == 1) { browseDir = item.file; browseCursor = 0; refreshBrowse(); } break; }
                if (item.kind == LoadableItem::Midi) { if (button <= 1) studio.importMidi (item.file, project.selectedChannel); break; }
                if (button == 2) { studio.previewFile (item.file); break; }
                if (button == 0) { studio.setChannelSample (project.selectedChannel, studio.loadSample (item.file)); flash (L ("Sample charge", "Sample loaded")); }
                if (button == 1) { studio.addSamplerChannel (studio.loadSample (item.file)); flash (L ("Nouveau canal sampler", "New sampler track")); }
                if (button == 3)
                {
                    // vers la SESSION : boucle calée sur le tempo / la tonalité du set, ou one-shot avec un rythme de départ
                    studio.addSoundToSession (item.file, -1, -1);
                    if (auto* ch = project.selected())
                    {
                        const int idx = project.selectedChannel;
                        if (idx < trackOffset || idx >= trackOffset + 8) trackOffset = std::max (0, idx - 7);
                        flash (L ("Ajoute a la session : ", "Added to session: ") + ch->name);
                    }
                }
                break;
            case 3:
                if (button == 2) { studio.engine.previewSample (studio.resolveSample (item.id)); break; }
                if (button == 0) studio.setChannelSample (project.selectedChannel, studio.resolveSample (item.id));
                if (button == 1) studio.addSamplerChannel (studio.resolveSample (item.id));
                break;
            case 4:
                studio.library->cursor = browseCursor;
                if (button == 2) studio.previewFile (item.file);
                if (button == 4 || button == 0) studio.loadDeck (0, item.file);
                if (button == 5 || button == 1) studio.loadDeck (1, item.file);
                if (button == 3) { studio.addSoundToSession (item.file, -1, -1); flash (L ("Ajoute a la session", "Added to session")); }
                break;
            case 5:
                if (button == 0) { studio.loadProject (item.file); screen = Screen::Mix; }
                break;
            default: break;
        }
        studio.changed();
    }

    //==============================================================================
    // LEDs
    //==============================================================================
    void Push2Controller::updateLeds()
    {
        if (out == nullptr && ! ledDryRun) return;
        // correspondance éditée (mode DJ) : LEDs calculées pour les fonctions d'origine, puis posées sur les commandes choisies
        // Toujours en deux temps : on calcule l'image complète des LED, puis seule la couleur finale de chaque LED part
        // (et seulement si elle a changé). Sans ça, une LED posée deux fois dans le même rafraîchissement (réglage
        // général puis mode DJ) repartait 2 fois par image : des centaines de messages par seconde vers le Push.
        const bool remapLeds = padMode == PadMode::DJ && ! studio.push2Map.isDefault();
        ledCapture = true;
        capCc.fill (BLACK); capCcAnim.fill (0); capPad.fill (BLACK); capPadAnim.fill (0); capCcSet.fill (false);
        auto& eng = studio.engine;
        auto* sel = project.selected();

        for (int pad = 0; pad < 64; ++pad)
        {
            const int r = padRowTop (pad), c = padCol (pad);
            int col = BLACK, anim = 0;

            if (padMode == PadMode::Session)
            {
                if (auto* ch = channelAt (c))
                {
                    const int scene = sceneOffset + r;
                    const int pid = project.sessionSlot (ch->id, scene);
                    const bool isRec = studio.sessionRec.channelId == ch->id && studio.sessionRec.scene == scene;
                    if (isRec) { col = RED; anim = PULSE_4TH; }
                    else if (ch->playingScene == scene && ch->queuedScene == -2) { col = GREEN; anim = BLINK_8TH; }   // arrêt à la mesure
                    else if (ch->playingScene == scene) { col = GREEN; anim = PULSE_4TH; }
                    else if (ch->queuedScene == scene) { col = GREEN; anim = BLINK_8TH; }
                    else if (pid >= 0)
                    {
                        auto* p = project.patternById (pid);
                        col = colourIndex (p != nullptr && p->hasNotesFor (ch->id) ? ch->colour : juce::Colours::grey, 0);
                    }
                }
            }
            else if (padMode == PadMode::DJ) { continue; }
            else if (sel != nullptr && isSliceLayout())
            {
                auto* sp = dynamic_cast<SamplerProcessor*> (sel->processor.get());
                const int idx = (7 - r) * 8 + c;
                if (idx < sp->getNumSlices())
                    col = sel->liveHeld[(size_t) (36 + idx)] ? WHITE : colourIndex (sel->colour, idx % 4 == 0 ? 0 : 1);
            }
            else if (sel != nullptr)
            {
                auto* p = project.currentPattern();
                if (isDrumLayout())
                {
                    if (layoutAlt)
                    {
                        const int idx = (7 - r) * 8 + c;
                        if (juce::isPositiveAndBelow (idx, (int) project.channels.size()))
                            col = idx == project.selectedChannel ? WHITE : colourIndex (project.channels[(size_t) idx]->colour, 1);
                    }
                    else if (r < 4 && p != nullptr)
                    {
                        const int step = stepPage * 32 + r * 8 + c;
                        const int st = step * TICKS_PER_STEP;
                        const int playStep = (int) (std::fmod (eng.getTransportTick(), (double) p->lengthTicks) / TICKS_PER_STEP);
                        bool on = false;
                        if (auto it = p->notes.find (sel->id); it != p->notes.end())
                            for (auto& n : it->second) if (n.start == st) { on = true; break; }
                        if (st >= p->lengthTicks) col = BLACK;
                        else if (eng.isPlaying() && playStep == step) col = GREEN;
                        else if (on) col = colourIndex (sel->colour, 0);
                        else col = (step / 4) % 2 ? DGRAY : VDARK;
                    }
                    else if (c < 4)
                    {
                        const int idx = drumOffset + (7 - r) * 4 + c;
                        if (juce::isPositiveAndBelow (idx, (int) project.channels.size()))
                        {
                            auto& ch = *project.channels[(size_t) idx];
                            col = idx == project.selectedChannel ? WHITE : colourIndex (ch.colour, ch.mute ? 2 : 1);
                        }
                    }
                    else if (p != nullptr)
                    {
                        const int bar = (r - 4) * 4 + (c - 4);
                        const int bars = p->lengthTicks / TICKS_PER_BAR;
                        const int playBar = (int) (std::fmod (eng.getTransportTick(), (double) p->lengthTicks) / TICKS_PER_BAR);
                        if (bar >= bars) col = BLACK;
                        else if (eng.isPlaying() && playBar == bar) col = GREEN;
                        else col = bar / 2 == stepPage ? WHITE : LGRAY;
                    }
                }
                else
                {
                    auto noteCol = [&] (int note)
                    {
                        if (notePressed[(size_t) note]) return (int) GREEN;
                        if (isRoot (note)) return colourIndex (sel->colour, 0);
                        if (isInScale (note)) return (int) (inKey ? LGRAY : WHITE);
                        return (int) BLACK;
                    };
                    if (! layoutAlt || r >= 4) col = noteCol (scaleNoteForPad (7 - r, c));
                    else if (p != nullptr)
                    {
                        const int step = stepPage * 32 + r * 8 + c;
                        const int st = step * TICKS_PER_STEP;
                        bool on = false;
                        if (auto it = p->notes.find (sel->id); it != p->notes.end())
                            for (auto& n : it->second) if (n.start == st && n.key == selectedStepNote) { on = true; break; }
                        const int playStep = (int) (std::fmod (eng.getTransportTick(), (double) p->lengthTicks) / TICKS_PER_STEP);
                        if (st >= p->lengthTicks) col = BLACK;
                        else if (eng.isPlaying() && playStep == step) col = GREEN;
                        else col = on ? colourIndex (sel->colour, 0) : ((step / 4) % 2 ? DGRAY : VDARK);
                    }
                }
            }
            setPadLed (pad, col, anim);
        }

        // Boutons RGB
        setCcLed (Play, eng.isPlaying() ? GREEN : GREEN_DIM);
        if (padMode != PadMode::DJ) setCcLed (Record, eng.recording ? RED : RED_DIM);
        setCcLed (Automate, eng.playMode.load() == PlayMode::Song ? ORANGE : DGRAY);
        setCcLed (Mute, muteHeld ? YELLOW : (sel && sel->mute ? ORANGE : DGRAY));
        setCcLed (Solo, soloHeld ? BLUE : (sel && sel->solo ? BLUE : DGRAY));
        setCcLed (StopClip, stopHeld ? RED : DGRAY);

        // Boutons blancs
        auto w = [&] (int cc, bool on) { setCcLed (cc, on ? WON : WDIM); };
        w (Metronome, eng.metronome); w (TapTempo, true); w (Undo, studio.history.canUndo()); w (Delete, true);
        w (Duplicate, true); w (New, true); w (DoubleLoop, true); w (Quantize, true); w (Convert, true);
        w (FixedLength, studio.fixedLengthBars.load() > 0);
        w (Setup, screen == Screen::Setup); w (User, padMode == PadMode::DJ);
        w (AddDevice, true); w (AddTrack, true);
        w (Device, screen == Screen::Device); w (Mix, screen == Screen::Mix); w (Browse, screen == Screen::Browse);
        w (Clip, screen == Screen::Clip); w (Master, masterFocus);
        w (Up, true); w (Down, true); w (Left, true); w (Right, true);
        w (Repeat, eng.repeatOn); w (Accent, accent); w (Scale, screen == Screen::Scale); w (Layout, layoutAlt);
        w (Note, padMode == PadMode::Note); w (Session, padMode == PadMode::Session || (padMode == PadMode::DJ && liveMode.load()));
        w (OctaveUp, true); w (OctaveDown, true); w (PageLeft, true); w (PageRight, true);
        w (Shift, shift); w (Select, selectHeld);

        // Rangées sous / sur l'écran
        for (int i = 0; i < 8; ++i)
        {
            int lower = BLACK, upper = BLACK;
            switch (screen)
            {
                case Screen::Device:
                {
                    auto chain = deviceChain();
                    lower = i < (int) chain.size() ? (i == deviceIndex ? WHITE : LGRAY) : BLACK;
                    int np = 0; if (auto* d = currentDevice()) np = d->getParameters().size();
                    const int banks = (np + 7) / 8;
                    const int b = (paramBank / 8) * 8 + i;
                    upper = b < banks ? (b == paramBank ? WHITE : DGRAY) : BLACK;
                    break;
                }
                case Screen::Browse: upper = i < 6 ? (i == browseCategory ? WHITE : DGRAY) : BLACK; lower = LGRAY; break;
                case Screen::DJ: continue;          // géré par djLeds()
                case Screen::Scale: upper = i == scaleRoot ? WHITE : DGRAY; lower = (i < 4 && scaleRoot == 8 + i) ? WHITE : (i < 4 || i == 5 || i == 7) ? DGRAY : BLACK; break;
                default:
                    upper = screen == Screen::Mix ? (i < 3 ? (i == mixPage ? WHITE : DGRAY) : BLACK)
                          : screen == Screen::Clip ? DGRAY : BLACK;
                    if (auto* ch = channelAt (i))
                        lower = ch->preCue.load() ? ((juce::Time::getMillisecondCounter() / 300) % 2 ? ORANGE : DGRAY)
                              : trackOffset + i == project.selectedChannel ? WHITE : colourIndex (ch->colour, 1);
                    break;
            }
            setCcLed (LowerRow + i, lower);
            setCcLed (UpperRow + i, upper);
        }

        // Boutons de scène
        for (int i = 0; i < 8; ++i)
        {
            int col = BLACK;
            if (padMode == PadMode::Note && eng.repeatOn)
            {
                static const int rates[] = { PPQ, PPQ * 2 / 3, PPQ / 2, PPQ / 3, PPQ / 4, PPQ / 6, PPQ / 8, PPQ / 12 };
                col = rates[i] == eng.repeatTicks.load() ? WHITE : DGRAY;
            }
            else if (padMode == PadMode::DJ) continue;
            else
            {
                const int scene = sceneOffset + i;
                bool has = false, play = false;
                for (auto& ch : project.channels)
                {
                    has |= project.sessionSlot (ch->id, scene) >= 0;
                    play |= ch->playingScene == scene;
                }
                col = play ? GREEN : has ? GREEN_DIM : BLACK;
            }
            setCcLed (Scene1 + i, col);
        }
        if (padMode == PadMode::DJ) djLeds();
        ledCapture = false;
        if (! remapLeds)
        {
            for (int p = 0; p < 64; ++p) setPadLed (p, capPad[(size_t) p], capPadAnim[(size_t) p]);
            for (int cc = 0; cc < 128; ++cc)
                if (capCcSet[(size_t) cc]) setCcLed (cc, capCc[(size_t) cc], capCcAnim[(size_t) cc]);
        }
        else
        {
            for (int p = 0; p < 64; ++p)
            {
                const int lp = studio.push2Map.logicalPad (p);
                setPadLed (p, capPad[(size_t) lp], capPadAnim[(size_t) lp]);
            }
            for (auto& b : Push2Map::buttons())
            {
                const auto act = studio.push2Map.buttonAction (b.cc);
                int col = BLACK, anim = 0;
                if (act.isEmpty()) { col = capCc[(size_t) b.cc]; anim = capCcAnim[(size_t) b.cc]; }
                else if (act.startsWith ("cc:")) { const int m = juce::jlimit (0, 127, act.substring (3).getIntValue()); col = capCc[(size_t) m]; anim = capCcAnim[(size_t) m]; }
                else if (act != "none") col = djActionLed (act, anim);
                setCcLed (b.cc, col, anim);
            }
        }
    }

    //==============================================================================
    // ÉCRAN
    //==============================================================================
    void Push2Controller::paintHeader (juce::Graphics& g, const juce::StringArray& labels, int y, int active)
    {
        for (int i = 0; i < 8 && i < labels.size(); ++i)
        {
            if (labels[i].isEmpty()) continue;
            auto r = juce::Rectangle<int> (i * 120 + 4, y, 112, 20);
            if (i == active) { g.setColour (juce::Colours::white); g.fillRoundedRectangle (r.toFloat(), 3.0f); g.setColour (juce::Colours::black); }
            else g.setColour (juce::Colour (0xffc8ccd0));
            g.setFont (font (14.0f, i == active));
            g.drawFittedText (labels[i], r, juce::Justification::centred, 1);
        }
    }

    void Push2Controller::paintKnob (juce::Graphics& g, juce::Rectangle<float> r, float v, juce::Colour c, bool bipolar)
    {
        const auto ctr = r.getCentre();
        const float rad = std::min (r.getWidth(), r.getHeight()) * 0.5f - 3;
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        juce::Path bg; bg.addCentredArc (ctr.x, ctr.y, rad, rad, 0, a0, a1, true);
        g.setColour (juce::Colour (0xff3a3f45)); g.strokePath (bg, juce::PathStrokeType (4.0f));
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        const float to = a0 + (a1 - a0) * juce::jlimit (0.0f, 1.0f, v);
        juce::Path fg; fg.addCentredArc (ctr.x, ctr.y, rad, rad, 0, std::min (from, to), std::max (from, to), true);
        g.setColour (c); g.strokePath (fg, juce::PathStrokeType (4.0f));
    }

    void Push2Controller::render()
    {
        juce::Graphics g (frame);
        g.fillAll (juce::Colours::black);
        auto& eng = studio.engine;
        auto* sel = project.selected();

        auto transport = [&]
        {
            // Bandeau d'état central (tempo, position, mode)
            const bool sess = padMode == PadMode::Session || eng.sessionOnly.load();
            const double t = sess ? eng.getClockBeats() * PPQ : eng.getTransportTick();
            const int bar = (int) (t / TICKS_PER_BAR) + 1, beat = (int) std::fmod (t / PPQ, 4.0) + 1;
            g.setFont (font (12.0f));
            g.setColour (juce::Colour (0xff8a9099));
            const int k = studio.setKey();
            const juce::String keyTxt = k >= 0 ? "   SET " + Keys::camelot (k) + " " + Keys::name (k) : juce::String();
            g.drawText (juce::String (project.bpm.load(), 1) + " BPM" + keyTxt + L ("   GAMME ", "   SCALE ") + rootNames[scaleRoot] + " "
                        + scales()[(size_t) scaleIndex].name + (autoScale ? " (auto)" : "") + "   "
                        + (sess ? juce::String (beat) + "/4" : juce::String (bar) + "." + juce::String (beat))
                        + "   " + (sess ? "SESSION" : eng.playMode.load() == PlayMode::Song ? "SONG" : "PAT")
                        + (eng.recording ? "   REC" : "") + (studio.fixedLengthBars.load() > 0 ? "   FIX " + juce::String (studio.fixedLengthBars.load()) : ""),
                        juce::Rectangle<int> (0, 22, 956, 14), juce::Justification::centredRight);
        };

        switch (screen)
        {
            case Screen::Device:
            {
                juce::String devName;
                auto* dev = currentDevice (&devName);
                auto chain = deviceChain();
                juce::StringArray lower;
                for (auto& [n, p] : chain) lower.add (n);
                int np = dev ? dev->getParameters().size() : 0;
                const int banks = (np + 7) / 8;
                paramBank = juce::jlimit (0, std::max (0, banks - 1), paramBank);
                juce::StringArray upper;
                for (int i = 0; i < 8; ++i)
                {
                    const int b = (paramBank / 8) * 8 + i;
                    upper.add (b < banks ? "Params " + juce::String (b * 8 + 1) + "-" + juce::String (std::min (np, b * 8 + 8)) : juce::String());
                }
                paintHeader (g, upper, 0, paramBank % 8);
                paintHeader (g, lower, 140, deviceIndex);
                transport();
                g.setColour (juce::Colours::white); g.setFont (font (13.0f, true));
                g.drawText ((masterFocus ? juce::String ("MASTER > ") : (sel ? sel->name + " > " : juce::String())) + devName,
                            juce::Rectangle<int> (6, 22, 600, 14), juce::Justification::centredLeft);
                if (dev != nullptr)
                {
                    auto params = dev->getParameters();
                    for (int i = 0; i < 8; ++i)
                    {
                        const int pi = paramBank * 8 + i;
                        if (! juce::isPositiveAndBelow (pi, params.size())) continue;
                        auto* p = params[pi];
                        auto col = juce::Rectangle<float> ((float) i * 120, 38, 120, 100);
                        g.setColour (touchedEncoders[(size_t) i] ? juce::Colours::white : juce::Colour (0xffb0b6bd));
                        g.setFont (font (13.0f));
                        g.drawFittedText (p->getName (18), col.removeFromTop (18).toNearestInt(), juce::Justification::centred, 1);
                        paintKnob (g, col.removeFromTop (58).reduced (28, 2), p->getValue(), sel ? sel->colour : juce::Colours::orange);
                        g.setColour (juce::Colours::white);
                        g.drawFittedText (p->getCurrentValueAsText().substring (0, 14) + " " + p->getLabel(), col.toNearestInt(), juce::Justification::centredTop, 1);
                    }
                }
                else
                {
                    g.setColour (juce::Colours::grey); g.setFont (font (18.0f));
                    g.drawText (L ("Aucun device - appuyez sur ADD DEVICE", "No device - press ADD DEVICE"), juce::Rectangle<int> (0, 60, 960, 40), juce::Justification::centred);
                }
                break;
            }
            case Screen::Mix:
            {
                paintHeader (g, { "VOLUMES", "PANS", "INSERTS", "", "", "", "", "" }, 0, mixPage);
                juce::StringArray lower;
                for (int i = 0; i < 8; ++i) lower.add (channelAt (i) ? channelAt (i)->name : juce::String());
                paintHeader (g, lower, 140, project.selectedChannel - trackOffset);
                transport();
                for (int i = 0; i < 8; ++i)
                {
                    auto col = juce::Rectangle<float> ((float) i * 120, 38, 120, 100);
                    if (mixPage == 2)
                    {
                        const int ins = trackOffset + i + 1;
                        if (! juce::isPositiveAndBelow (ins, (int) project.inserts.size())) continue;
                        auto& in2 = *project.inserts[(size_t) ins];
                        g.setColour (juce::Colours::white); g.setFont (font (12.0f));
                        g.drawFittedText (in2.name, col.removeFromTop (16).toNearestInt(), juce::Justification::centred, 1);
                        paintKnob (g, col.removeFromTop (60).reduced (28, 2), in2.volume, juce::Colour (0xff6fb3ff));
                        g.drawFittedText (juce::String (gainToDb (faderToGain (in2.volume)), 1) + " dB", col.toNearestInt(), juce::Justification::centredTop, 1);
                        continue;
                    }
                    auto* ch = channelAt (i);
                    if (ch == nullptr) continue;
                    g.setColour (ch->colour); g.fillRect (col.withHeight (3.0f).reduced (6, 0));
                    col.removeFromTop (8);
                    // vumètre
                    auto meter = col.removeFromLeft (10).reduced (2, 4);
                    g.setColour (juce::Colour (0xff222629)); g.fillRect (meter);
                    const float pk = juce::jlimit (0.0f, 1.0f, ch->peak.load());
                    g.setColour (pk > 0.95f ? juce::Colours::red : juce::Colour (0xff3ddc84));
                    g.fillRect (meter.withTop (meter.getBottom() - meter.getHeight() * std::sqrt (pk)));
                    if (mixPage == 0)
                    {
                        paintKnob (g, col.removeFromTop (66).reduced (20, 2), ch->volume, ch->colour);
                        g.setColour (juce::Colours::white); g.setFont (font (13.0f));
                        g.drawText (juce::String (gainToDb (faderToGain (ch->volume)), 1) + " dB", col.toNearestInt(), juce::Justification::centredTop);
                    }
                    else
                    {
                        paintKnob (g, col.removeFromTop (66).reduced (20, 2), (ch->pan + 1) * 0.5f, ch->colour, true);
                        g.setColour (juce::Colours::white); g.setFont (font (13.0f));
                        const int pp = juce::roundToInt (ch->pan * 100);
                        g.drawText (pp == 0 ? juce::String ("C") : juce::String (std::abs (pp)) + (pp < 0 ? "L" : "R"), col.toNearestInt(), juce::Justification::centredTop);
                    }
                    if (ch->mute || ch->solo)
                    {
                        g.setColour (ch->mute ? juce::Colours::orange : juce::Colours::deepskyblue);
                        g.drawText (ch->mute ? "M" : "S", juce::Rectangle<int> (i * 120 + 100, 40, 16, 14), juce::Justification::centred);
                    }
                }
                break;
            }
            case Screen::Clip:
            {
                paintHeader (g, { L ("-1 MESURE", "-1 BAR"), L ("+1 MESURE", "+1 BAR"), L ("DOUBLER", "DOUBLE"), L ("QUANTIF.", "QUANTIZE"), L ("EFFACER", "CLEAR"), L ("CLONER", "CLONE"), L ("NOUVEAU", "NEW"), L ("COULEUR", "COLOR") }, 0, -1);
                juce::StringArray lower;
                for (int i = 0; i < 8; ++i) lower.add (channelAt (i) ? channelAt (i)->name : juce::String());
                paintHeader (g, lower, 140, project.selectedChannel - trackOffset);
                auto* p = project.currentPattern();
                if (p == nullptr || sel == nullptr) break;
                g.setColour (p->colour); g.setFont (font (15.0f, true));
                g.drawText (p->name + "  -  " + sel->name, juce::Rectangle<int> (6, 22, 500, 16), juce::Justification::centredLeft);
                g.setFont (font (12.0f)); g.setColour (juce::Colour (0xff9aa1a9));
                g.drawText (L ("Longueur ", "Length ") + juce::String (p->lengthTicks / (double) TICKS_PER_BAR, 2) + L (" mes.  |  enc1 longueur  enc2 transpo  enc3 velocite  enc4 pattern  enc5 swing", " bars  |  enc1 length  enc2 transpose  enc3 velocity  enc4 pattern  enc5 swing"),
                            juce::Rectangle<int> (330, 22, 626, 16), juce::Justification::centredRight);
                auto area = juce::Rectangle<float> (6, 42, 948, 94);
                g.setColour (juce::Colour (0xff15181b)); g.fillRect (area);
                auto it = p->notes.find (sel->id);
                if (it != p->notes.end() && ! it->second.empty())
                {
                    int lo = 127, hi = 0;
                    for (auto& n : it->second) { lo = std::min (lo, n.key); hi = std::max (hi, n.key); }
                    lo -= 1; hi += 1;
                    const float rowH = area.getHeight() / (float) std::max (1, hi - lo + 1);
                    for (auto& n : it->second)
                    {
                        const float x = area.getX() + area.getWidth() * n.start / (float) p->lengthTicks;
                        const float w2 = std::max (2.0f, area.getWidth() * n.length / (float) p->lengthTicks);
                        const float y = area.getBottom() - (n.key - lo + 1) * rowH;
                        g.setColour (sel->colour.withMultipliedBrightness (0.6f + n.velocity * 0.5f));
                        g.fillRect (x, y, w2 - 1, std::max (2.0f, rowH - 1));
                    }
                }
                for (int b = 1; b < p->lengthTicks / TICKS_PER_BAR; ++b)
                {
                    g.setColour (juce::Colour (0xff353a40));
                    const float x = area.getX() + area.getWidth() * b * TICKS_PER_BAR / (float) p->lengthTicks;
                    g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
                }
                if (eng.isPlaying())
                {
                    const double ph = sel->playingScene >= 0 ? eng.clipProgress (*sel) : std::fmod (eng.getTransportTick(), (double) p->lengthTicks) / p->lengthTicks;
                    g.setColour (juce::Colours::white);
                    g.drawVerticalLine ((int) (area.getX() + area.getWidth() * ph), area.getY(), area.getBottom());
                }
                break;
            }
            case Screen::Browse:
            {
                paintHeader (g, { "INSTRUMENTS", L ("EFFETS", "EFFECTS"), "SAMPLES", "DRUMS", L ("MORCEAUX DJ", "DJ TRACKS"), L ("PROJETS", "PROJECTS"), "", "" }, 0, browseCategory);
                juce::StringArray lower;
                switch (browseCategory)
                {
                    case 0: lower = { browseNewChannel ? L ("CREER", "CREATE") : L ("REMPLACER", "REPLACE"), L ("NOUV. CANAL", "NEW TRACK"), "", "", "", "", "", L ("FERMER", "CLOSE") }; break;
                    case 1: lower = { L ("AJOUTER", "ADD"), "", "", "", "", "", "", L ("FERMER", "CLOSE") }; break;
                    case 2: lower = { L ("CHARGER", "LOAD"), L ("NOUV. CANAL", "NEW TRACK"), L ("ECOUTER", "PREVIEW"), "-> SESSION", "", "", L ("DOSSIER ^", "FOLDER ^"), L ("FERMER", "CLOSE") }; break;
                    case 3: lower = { L ("CHARGER", "LOAD"), L ("NOUV. CANAL", "NEW TRACK"), L ("ECOUTER", "PREVIEW"), "", "", "", "", L ("FERMER", "CLOSE") }; break;
                    case 4: lower = { "DECK A", "DECK B", L ("ECOUTER", "PREVIEW"), "-> SESSION", "DECK A", "DECK B", "", L ("FERMER", "CLOSE") }; break;
                    case 5: lower = { L ("OUVRIR", "OPEN"), "", "", "", "", "", "", L ("FERMER", "CLOSE") }; break;
                    default: break;
                }
                paintHeader (g, lower, 140, -1);
                if (browseCategory == 2)
                {
                    g.setFont (font (11.0f)); g.setColour (juce::Colour (0xff7b828a));
                    g.drawText (browseDir.getFullPathName(), juce::Rectangle<int> (6, 22, 948, 13), juce::Justification::centredLeft);
                }
                const int visible = 6;
                const int first = juce::jlimit (0, std::max (0, (int) browseItems.size() - visible), browseCursor - visible / 2);
                for (int k = 0; k < visible; ++k)
                {
                    const int idx = first + k;
                    if (idx >= (int) browseItems.size()) break;
                    auto r = juce::Rectangle<int> (6, 37 + k * 17, 948, 17);
                    if (idx == browseCursor) { g.setColour (juce::Colour (0xffe8a33d)); g.fillRect (r); g.setColour (juce::Colours::black); }
                    else g.setColour (juce::Colours::white);
                    g.setFont (font (14.0f, idx == browseCursor));
                    g.drawText (browseItems[(size_t) idx].name, r.reduced (6, 0), juce::Justification::centredLeft);
                }
                if (browseItems.empty())
                {
                    g.setColour (juce::Colours::grey); g.setFont (font (16.0f));
                    g.drawText (browseCategory == 0 || browseCategory == 1 ? L ("Scannez vos plugins dans PushDJ (Options > Plugins)", "Scan your plugins in PushDJ (Options > Plugins)") : L ("Vide", "Empty"),
                                juce::Rectangle<int> (0, 60, 960, 30), juce::Justification::centred);
                }
                break;
            }
            case Screen::Scale:
            {
                paintHeader (g, { "C", "C#", "D", "D#", "E", "F", "F#", "G" }, 0, scaleRoot < 8 ? scaleRoot : -1);
                paintHeader (g, { "G#", "A", "A#", "B", autoScale ? "AUTO ON" : "AUTO OFF", inKey ? "IN KEY" : "CHROMA", "", L ("FERMER", "CLOSE") }, 140, scaleRoot >= 8 ? scaleRoot - 8 : -1);
                g.setColour (juce::Colours::white); g.setFont (font (22.0f, true));
                g.drawText (juce::String (rootNames[scaleRoot]) + " " + scales()[(size_t) scaleIndex].name, juce::Rectangle<int> (0, 40, 960, 30), juce::Justification::centred);
                g.setFont (font (13.0f)); g.setColour (juce::Colour (0xff9aa1a9));
                juce::String list;
                for (size_t i = 0; i < scales().size(); ++i) list << (i == (size_t) scaleIndex ? "[" : "") << scales()[i].name << (i == (size_t) scaleIndex ? "]" : "") << "   ";
                g.drawFittedText (list, juce::Rectangle<int> (10, 76, 940, 40), juce::Justification::centred, 2);
                {
                    const int k = studio.setKey(), d = studio.setKeyDeck();
                    g.drawText ((autoScale ? (k >= 0 ? L ("AUTO : suit le deck ", "AUTO: follows deck ") + juce::String (d == 0 ? "A" : "B") + " (" + Keys::camelot (k) + " " + Keys::name (k) + ")"
                                                     : L ("AUTO : en attente d'un morceau sur un deck", "AUTO: waiting for a track on a deck"))
                                           : L ("Manuel", "Manual"))
                                + L ("   Encodeur 1 : tonique   Encodeur 2 : gamme   Octave : ", "   Encoder 1: root   Encoder 2: scale   Octave: ") + juce::String (octave),
                                juce::Rectangle<int> (0, 118, 960, 16), juce::Justification::centred);
                }
                break;
            }
            case Screen::Setup:
            {
                paintHeader (g, { "LED", L ("ECRAN", "DISPLAY"), L ("VELOCITE", "VELOCITY"), L ("QUANTIF.", "QUANTIZE"), "METRONOME", "DJ TEMPO", L ("SORTIE CUE", "CUE OUT"), "DAW XFADER" }, 0, -1);
                const juce::String qn[] = { L ("Aucune", "None"), "1/4", L ("1 mesure", "1 bar"), L ("2 mesures", "2 bars") };
                int qi = 0; { static const int q[] = { 0, PPQ, TICKS_PER_BAR, TICKS_PER_BAR * 2 }; for (int k = 0; k < 4; ++k) if (q[k] == eng.launchQuantizeTicks.load()) qi = k; }
                const juce::String vals[] = {
                    juce::String (ledBrightness), juce::String (displayBrightness), juce::String (velocityCurve, 2),
                    qn[qi], juce::String (juce::roundToInt (eng.metronomeLevel.load() * 100)) + "%",
                    "+/-" + juce::String (juce::roundToInt (studio.dj.deckA.tempoRange.load() * 100)) + "%",
                    AudioEngine::cueOutName (eng.cueOutPair.load()),
                    studio.dj.dawCrossfaderSide.load() == 0 ? juce::String ("THRU") : studio.dj.dawCrossfaderSide.load() == 1 ? juce::String ("A") : juce::String ("B") };
                for (int i = 0; i < 8; ++i)
                {
                    g.setColour (juce::Colours::white); g.setFont (font (16.0f, true));
                    g.drawFittedText (vals[i], juce::Rectangle<int> (i * 120, 60, 120, 40), juce::Justification::centred, 2);
                }
                g.setColour (juce::Colour (0xff7b828a)); g.setFont (font (12.0f));
                g.drawText (juce::String ("Push 2 ") + (display.isConnected() ? L ("ecran USB OK", "USB display OK") : L ("ecran USB non detecte", "USB display not detected")), juce::Rectangle<int> (0, 118, 960, 16), juce::Justification::centred);
                break;
            }
            case Screen::DJ: djRender (g); break;
        }

        if (helpVisible()) { paintHelp (g); return; }
        if (juce::Time::getMillisecondCounter() < flashUntil)
        {
            const bool longText = flashText.length() > 40;
            auto r = longText ? juce::Rectangle<int> (80, 50, 800, 56) : juce::Rectangle<int> (230, 52, 500, 50);
            g.setColour (juce::Colour (0xee1d2125)); g.fillRoundedRectangle (r.toFloat(), 6.0f);
            g.setColour (juce::Colour (0xffe8a33d)); g.drawRoundedRectangle (r.toFloat(), 6.0f, 1.5f);
            g.setColour (juce::Colours::white); g.setFont (font (longText ? 16.0f : 20.0f, true));
            g.drawFittedText (flashText, r.reduced (8, 4), juce::Justification::centred, longText ? 2 : 1, 0.7f);
        }
    }

    void Push2Controller::timerCallback()
    {
        if (autoScale)
        {
            const int k = studio.setKey();
            if (k >= 0 && k != autoKeyApplied)
            {
                applySetKey (k);
                if (autoKeyApplied != -2 || padMode == PadMode::Note)
                    flash (L ("Gamme : ", "Scale: ") + juce::String (rootNames[scaleRoot]) + " " + scales()[(size_t) scaleIndex].name + " (" + Keys::camelot (k) + ")");
                autoKeyApplied = k;
            }
        }
        updatePadMapping();
        if (screen == Screen::Browse && browseCategory == 4) studio.library->cursor = browseCursor;
        render();
        if (display.isConnected()) display.submit (frame);
        if (out != nullptr)
        {
            updateLeds();
            // Horloge MIDI pour les animations de LED
            const double clocks = std::floor (studio.engine.getClockBeats() * 24.0);
            if (lastClockSent < 0 || clocks < lastClockSent) lastClockSent = clocks;
            int n = (int) std::min (8.0, clocks - lastClockSent);
            for (int i = 0; i < n && out != nullptr; ++i) out->sendMessageNow (juce::MidiMessage::midiClock());
            lastClockSent = clocks;
            // EN DERNIER : peut fermer les ports MIDI (Push muet) -> plus rien ne doit utiliser out après
            powerGuard();
        }
    }
}

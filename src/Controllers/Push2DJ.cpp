// Mode DJ du Push 2 : un contrôleur DJ complet à deux decks (sans DDJ-400)
//
//  PADS (colonnes 1-4 = deck A, 5-8 = deck B)
//   rangées 1-2 : 8 pads de performance du mode courant (HOT CUE, PAD FX, BEAT JUMP, SAMPLER...)
//   rangée 3    : choix du mode  HOT CUE|KEYBOARD  PAD FX1|FX2  BEAT JUMP|LOOP  SAMPLER|KEY SHIFT
//   rangée 4    : LOOP IN  LOOP OUT  LOOP OFF/RELOOP  AUTO 4     (SHIFT : 1/2  x2  CAPTURE  LOOP SYNC)
//                 boucle en cours : LOOP IN / LOOP OUT = réglage aux flèches (◀ ▶ 1 temps, ▲ ▼ x2 / :2, SHIFT + ◀ ▶ déplacer)
//  PAGE LOOP (bouton du haut 6 ; SHIFT = GRILLE) : longueur, déplacer, IN, OUT par deck (toujours sur la grille) + boutons du bas
//   rangée 5    : SLIP  MASTER TEMPO  SYNC+TON  MASTER       (SHIFT : VINYL  -  TON 0  QUANTIZE)
//   rangée 6    : CUE  PLAY  SYNC  CASQUE                    (SHIFT : début  censor  tempo 0  -)
//   rangées 7-8 : 16 pads de samples (canaux 1-16) ; LAYOUT : 16 slices du canal sélectionné
//  ENCODEURS : pages choisies par les boutons du haut ; master = crossfader ; tempo = BPM du deck choisi ; swing = niveau FX
//  TOUCH STRIP = tempo du deck touché en dernier (MUTE / SOLO pour forcer A / B) ; encodeur TEMPO = son BPM (sans changer la hauteur)
//  BOUTONS DE SCÈNE : section BEAT FX + capture OP-1
//  BOUTONS DU BAS : A CASQUE (SHIFT = CHARGER A) | ECOUTER (casque, re-appui = stop) | COMPATIBLES | BPM +/- |
//                   + A SUIVRE (SHIFT = vider) | PREPARER (deck libre : volume 0, casque, SYNC, sur son cue) |
//                   DOUBLE | B CASQUE (SHIFT = CHARGER B)
//  CASQUE A / B (bas 1 et 8 sur presque toutes les pages, pad CASQUE) : deck au casque SEUL / retour en salle
//  Pré-écoute d'un cue : deck à l'arrêt + CASQUE, tenir un hot cue (ou CUE) = joue tant que tenu, puis y revient
#include "Push2Controller.h"
#include "Push2Common.h"
#include "../Live/LiveSet.h"

namespace pushdj
{
    using namespace push2;

    namespace
    {
        const juce::Colour colA (0xff3d8bff), colB (0xffff8a3d);
        const char* pageNames[] = { "PILOTAGE", "FILTRE/TON", "SAMPLES", "FX", "MIXER", "LOOP", "BIBLIO", "REGLAGES", "GRILLE", "OP-1 / AUX",
                                  "EQ DECKS", "EQ MASTER", "JOG", "LIVE" };
        const char* pageNamesEn[] = { "CONTROL", "FILTER/KEY", "SAMPLES", "FX", "MIXER", "LOOP", "LIBRARY", "SETTINGS", "GRID", "OP-1 / AUX",
                                      "EQ DECKS", "EQ MASTER", "JOG", "LIVE" };
        const char* djPageLabel (int i) { return english() ? pageNamesEn[i] : pageNames[i]; }

        // longueur de boucle lisible : "4 temps", "1/2 temps", "3.5 temps"
        juce::String fmtBeats (double b)
        {
            if (b <= 0) return "OFF";
            if (b < 0.99)
            {
                const int den = juce::roundToInt (1.0 / b);
                if (std::abs (1.0 / den - b) < 0.002) return "1/" + juce::String (den) + L (" temps", " beat");
            }
            if (std::abs (b - std::round (b)) < 0.01) return juce::String ((int) std::round (b)) + (std::round (b) > 1.5 ? L (" temps", " beats") : L (" temps", " beat"));
            return juce::String (b, 2) + L (" temps", " beats");
        }

        juce::String fmtTimeMs (double s)
        {
            s = std::max (0.0, s);
            return juce::String ((int) s / 60) + ":" + juce::String (std::fmod (s, 60.0), 2).paddedLeft ('0', 5);
        }

        // paires de modes (rangée 3) : appui = mode principal, nouvel appui ou SHIFT = mode secondaire
        const int modePrimary[]   = { (int) pushdj::PadMode::HotCue, (int) pushdj::PadMode::PadFx1, (int) pushdj::PadMode::BeatJump, (int) pushdj::PadMode::Sampler };
        const int modeSecondary[] = { (int) pushdj::PadMode::Keyboard, (int) pushdj::PadMode::PadFx2, (int) pushdj::PadMode::BeatLoop, (int) pushdj::PadMode::KeyShift };
        const juce::uint32 modeColours[] = { 0xff28e214, 0xff3aa0ff, 0xff9a6cff, 0xffe05090 };

        juce::String fmtTime (double s)
        {
            s = std::max (0.0, s);
            return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2);
        }

        juce::String fmtDb (float db)
        {
            if (db <= -25.9f) return "KILL";
            return (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB";
        }
    }

    void Push2Controller::setDJMode (bool on, bool fromApp)
    {
        if (on == (padMode == PadMode::DJ)) return;
        if (on)
        {
            padMode = PadMode::DJ;
            screen = Screen::DJ;
            setTouchStripMode (true);
            flash (L ("MODE DJ  -  maintenez SHIFT pour voir toutes les commandes", "DJ MODE  -  hold SHIFT to see all controls"));
        }
        else
        {
            padMode = PadMode::Session;
            screen = Screen::Mix;
            setTouchStripMode (false);
            flash (L ("Mode Session", "Session mode"));
        }
        if (! fromApp && studio.onRequestView) studio.onRequestView (on ? 2 : 1);
    }

    //==============================================================================
    // AIDE (SHIFT maintenu)
    //==============================================================================
    void Push2Controller::paintHelp (juce::Graphics& g)
    {
        g.fillAll (juce::Colour (0xff0c0e10));
        auto line = [&] (int y, const juce::String& k, const juce::String& v, juce::Colour kc = juce::Colour (0xffe8a33d))
        {
            g.setColour (kc); g.setFont (font (10.5f, true));
            g.drawText (k, 6, y, 108, 12, juce::Justification::centredLeft);
            g.setColour (juce::Colours::white); g.setFont (font (10.5f));
            g.drawFittedText (v, 114, y, 842, 12, juce::Justification::centredLeft, 1, 0.75f);
        };
        if (padMode != PadMode::DJ)
        {
            g.setColour (juce::Colours::white); g.setFont (font (15.0f, true));
            g.drawText (L ("AIDE  -  ", "HELP  -  ") + juce::String (padMode == PadMode::Session ? "SESSION" : "NOTE"), 6, 4, 600, 18, juce::Justification::centredLeft);
            int y = 28;
            line (y, "USER", L ("MODE DJ : les 2 decks au Push (aussi : onglet DJ sur l'ordinateur)", "DJ MODE: both decks on the Push (also: DJ tab on the computer)")); y += 15;
            line (y, "SESSION", L ("pad = lance a la mesure / arrete ;  SHIFT + pad = BASCULE / MAINTIEN ;  STOP CLIP + pad = stop", "pad = launch on the bar / stop ;  SHIFT + pad = TOGGLE / GATE ;  STOP CLIP + pad = stop")); y += 15;
            line (y, L ("BAS", "LOWER"), L ("bouton = choisir le canal ;  SHIFT + bouton = CASQUE (pre-ecoute du canal) ;  MUTE / SOLO + bouton", "button = select track ;  SHIFT + button = PHONES (track pre-listen) ;  MUTE / SOLO + button")); y += 15;
            line (y, "NOTE", L ("clavier dans la gamme (SCALE : gamme AUTO = tonalite du deck master) ;  LAYOUT = slices ;  SHIFT+LAYOUT = one shot", "in-scale keyboard (SCALE: AUTO scale = master deck key) ;  LAYOUT = slices ;  SHIFT+LAYOUT = one shot")); y += 15;
            line (y, "BROWSE", L ("sons, instruments, morceaux ;  -> SESSION = ajouter le son a la session, cale sur le tempo et la tonalite", "sounds, instruments, tracks ;  -> SESSION = add the sound to the session, matched to tempo and key")); y += 15;
            line (y, "PLAY / STOP", L ("transport du DAW ;  STOP coupe toutes les notes", "DAW transport ;  STOP kills all notes")); y += 15;
            line (y, L ("ENCODEURS", "ENCODERS"), L ("parametres de l'ecran courant (DEVICE, MIX, CLIP...) ;  TEMPO = BPM ;  MASTER = volume", "current screen parameters (DEVICE, MIX, CLIP...) ;  TEMPO = BPM ;  MASTER = volume")); y += 15;
            return;
        }
        if (liveMode.load()) { liveHelp (g); return; }     // mode LIVE (Push2Live.cpp)
        g.setColour (juce::Colours::white); g.setFont (font (15.0f, true));
        g.drawText (L ("AIDE MODE DJ", "DJ MODE HELP"), 6, 1, 300, 16, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff8a9099)); g.setFont (font (11.0f));
        g.drawText (L ("Pads : colonnes 1-4 = deck A (bleu), 5-8 = deck B (orange).  Entre parentheses : avec SHIFT.", "Pads: columns 1-4 = deck A (blue), 5-8 = deck B (orange).  In brackets: with SHIFT."), 300, 4, 656, 14, juce::Justification::centredRight);
        int y = 17;
        const auto pad = juce::Colour (0xff7fd0ff);
        line (y, L ("PADS rang 1-2", "PADS row 1-2"), L ("8 pads du mode choisi : HOT CUE (vide = poser, plein = sauter ; SHIFT = effacer), FX, BEAT JUMP, LOOP, SAMPLER...", "8 pads of the selected mode: HOT CUE (empty = set, lit = jump ; SHIFT = delete), FX, BEAT JUMP, LOOP, SAMPLER..."), pad); y += 10;
        line (y, L ("PADS rang 3", "PADS row 3"), L ("MODE : HOT CUE|KEYBOARD   PAD FX1|FX2   BEAT JUMP|BEAT LOOP   SAMPLER|KEY SHIFT  (2e appui = 2e mode)", "MODE: HOT CUE|KEYBOARD   PAD FX1|FX2   BEAT JUMP|BEAT LOOP   SAMPLER|KEY SHIFT  (2nd press = 2nd mode)"), pad); y += 10;
        line (y, L ("PADS rang 4", "PADS row 4"), L ("LOOP IN  LOOP OUT  LOOP OFF (rouge ; re-appui = RELOOP)  BOUCLE 4  (1/2  x2  CAPTURE  LOOP SYNC) - boucle en cours : IN/OUT = regler", "LOOP IN  LOOP OUT  LOOP OFF (red ; press again = RELOOP)  LOOP 4  (1/2  x2  CAPTURE  LOOP SYNC) - active loop: IN/OUT = adjust"), pad); y += 10;
        line (y, L ("PADS rang 5", "PADS row 5"), L ("SLIP   MASTER TEMPO   SYNC+TON (tempo + tonalite de l'autre deck)   MASTER    (VINYL   -   TONALITE 0   QUANTIZE)", "SLIP   MASTER TEMPO   SYNC+KEY (tempo + key of the other deck)   MASTER    (VINYL   -   KEY 0   QUANTIZE)"), pad); y += 10;
        line (y, L ("PADS rang 6", "PADS row 6"), L ("CUE (tenir = ecouter)   PLAY   SYNC   CASQUE (casque seul / retour salle)    (DEBUT   CENSOR   TEMPO 0   -)", "CUE (hold = listen)   PLAY   SYNC   PHONES (phones only / back to main)    (START   CENSOR   TEMPO 0   -)"), pad); y += 10;
        line (y, L ("PADS rang 7-8", "PADS row 7-8"), L ("16 samples (canaux 1-16) ; rangee du bas = STEMS du deck s'il en a (DRUMS BASSE VOIX AUTRES ; SHIFT = solo) ; LAYOUT = slices", "16 samples (tracks 1-16) ; bottom row = deck STEMS if any (DRUMS BASS VOCALS SYNTHS ; SHIFT = solo) ; LAYOUT = slices"), pad); y += 11;
        line (y, L ("HAUT (pages)", "UPPER (pages)"), L ("PILOTAGE (LPF JOG TEMPO VOL)  FILTRE/TON  SAMPLES (vol. boucles ; bas = 8 boucles)  FX  MIXER (EQ + VOL ; 2e appui = SORTIES ; SHIFT = OP-1)  LOOP (SHIFT = GRILLE)  BIBLIO  REGLAGES", "CONTROL (LPF JOG TEMPO VOL)  FILTER/KEY  SAMPLES (loops vol. ; lower = 8 loops)  FX  MIXER (EQ + VOL ; 2nd press = OUTPUTS ; SHIFT = OP-1)  LOOP (SHIFT = GRID)  LIBRARY  SETTINGS")); y += 10;
        line (y, L ("BAS", "LOWER"), L ("A CASQUE ECOUTER COMPAT BPM+/- +A SUIVRE PREPARER DOUBLE B CASQUE ; PILOTAGE : A CASQUE RESET FILTRE A COMPAT BPM | B CASQUE RESET FILTRE B DOUBLE +SUIVRE", "A PHONES PREVIEW COMPAT BPM+/- +UP NEXT PREPARE DOUBLE B PHONES ; CONTROL: A PHONES RESET FILTER A COMPAT BPM | B PHONES RESET FILTER B DOUBLE +NEXT")); y += 10;
        line (y, L ("FLECHES", "ARROWS"), L ("biblio : ^ v parcourir, < > charger A / B.   Boucle (toujours sur la grille) : < > = IN/OUT 1 temps, ^ v = x2 / :2, SHIFT + < > = deplacer", "library: ^ v browse, < > load A / B.   Loop (always on the grid): < > = IN/OUT 1 beat, ^ v = x2 / :2, SHIFT + < > = move")); y += 10;
        line (y, L ("ENCODEURS", "ENCODERS"), L ("A = 1-4, B = 5-8 (meme ordre) ; cran au defaut = remise a 0 ;  MASTER = crossfader  TEMPO = BPM du deck choisi  SWING = niveau FX  (SHIFT = fin)", "A = 1-4, B = 5-8 (same order) ; detent at default = reset ;  MASTER = crossfader  TEMPO = selected deck BPM  SWING = FX level  (SHIFT = fine)")); y += 10;
        line (y, "TOUCH STRIP", L ("tempo du deck touche en dernier (badge STRIP TEMPO) ; MUTE / SOLO = choisir A / B ; encodeur TEMPO = son BPM", "tempo of the last touched deck (STRIP TEMPO badge) ; MUTE / SOLO = select A / B ; TEMPO encoder = its BPM")); y += 10;
        line (y, L ("RACCOURCIS", "SHORTCUTS"), L ("MIX / MASTER = MIXER (2e appui : SORTIES)  DEVICE = EQ (2e appui : MASTER)  CLIP = JOG  ADD DEVICE = STEMS  SCALE = FILTRE/TON  ACCENT = FX  REPEAT = LOOP  SETUP = REGLAGES  ADD TRACK = +A SUIVRE  NEW = PREPARER", "MIX / MASTER = MIXER (2nd press: OUTPUTS)  DEVICE = EQ (2nd press: MASTER)  CLIP = JOG  ADD DEVICE = STEMS  SCALE = FILTER/KEY  ACCENT = FX  REPEAT = LOOP  SETUP = SETTINGS  ADD TRACK = +UP NEXT  NEW = PREPARE")); y += 10;
        line (y, L ("SCENES (droite)", "SCENES (right)"), L ("FX ON   effet <  >   temps -  +   cible A/B/MST   COLOR FX   capture OP-1", "FX ON   effect <  >   beats -  +   target A/B/MST   COLOR FX   OP-1 capture")); y += 10;
        line (y, L ("AUTRES", "OTHER"), L ("PLAY (rond) = lancer le deck a l'arret (SHIFT = pause)   RECORD = REC du mix   TAP = recaler le DAW   CONVERT = horloge MIDI   USER = quitter", "PLAY (round) = start the stopped deck (SHIFT = pause)   RECORD = REC the mix   TAP = resync the DAW   CONVERT = MIDI clock   USER = exit"));
    }

    //==============================================================================
    // PADS
    //==============================================================================
    bool Push2Controller::djFastPad (int pad, int vel)
    {
        const int r = padRowTop (pad), c = padCol (pad);
        if (r > 1 || screen == Screen::Setup) return false;
        const int di = c < 4 ? 0 : 1;
        const int p = r * 4 + c % 4;
        if (vel > 0)
        {
            studio.touchDeck (di);
            const int mode = studio.dj.deck (di).padMode.load();
            djPressMode[(size_t) pad] = mode;
            studio.djPad (di, mode, p, true, shiftAtomic.load());
        }
        else
        {
            const int mode = djPressMode[(size_t) pad].exchange (-1);
            if (mode >= 0) studio.djPad (di, mode, p, false, shiftAtomic.load());
        }
        return true;
    }

    void Push2Controller::djPadMapping (int pad, int& note, int& ch)
    {
        const int r = padRowTop (pad), c = padCol (pad);
        if (r < 6) return;
        if (layoutAlt)
        {
            // 16 slices / notes du canal sélectionné (rangée du bas = 1-8)
            if (auto* sel = project.selected()) { note = 36 + (7 - r) * 8 + c; ch = sel->id; }
            return;
        }
        if (stemPadRow (r, c)) return;        // rangée du bas : stems du deck (s'il en a)
        const int idx = (r - 6) * 8 + c;
        if (juce::isPositiveAndBelow (idx, (int) project.channels.size())) { note = 60; ch = project.channels[(size_t) idx]->id; }
    }

    bool Push2Controller::stemPadRow (int r, int c) const
    {
        // rangée du bas des pads DJ : 4 stems du deck (A = colonnes 1-4, B = 5-8) quand il en a ; sinon les samples 9-16
        return r == 7 && ! layoutAlt && studio.dj.deck (c < 4 ? 0 : 1).hasStems();
    }

    void Push2Controller::djOnPad (int pad, bool down)
    {
        const int r = padRowTop (pad), c = padCol (pad);
        const int di = c < 4 ? 0 : 1, k = c % 4;
        auto& deck = studio.dj.deck (di);
        const juce::String dn = di == 0 ? "A" : "B";

        if (stemPadRow (r, c))
        {
            // STEMS : appui = ON / OFF de la couche ; SHIFT = elle seule (re-SHIFT = toutes)
            if (! down) return;
            studio.touchDeck (di);
            if (shift && studio.liveSet != nullptr) studio.liveSet->soloDeckStem (di, k);
            else deck.stemOn[(size_t) k] = ! deck.stemOn[(size_t) k].load();
            juce::String st;
            for (int s = 0; s < live::numStems; ++s)
                st << (s > 0 ? "  " : "") << live::stemName (s) << (deck.stemOn[(size_t) s].load() ? " ON" : " off");
            flash ("Deck " + dn + L (" STEMS : ", " STEMS: ") + st + "   (SHIFT = solo)");
            return;
        }
        if (r >= 6)
        {
            if (down && (shift || selectHeld) && ! layoutAlt)
            {
                const int idx = (r - 6) * 8 + c;
                if (juce::isPositiveAndBelow (idx, (int) project.channels.size()))
                {
                    studio.selectChannel (idx);
                    flash (L ("Canal : ", "Track: ") + project.channels[(size_t) idx]->name);
                }
            }
            return;
        }
        if (r <= 1) return;   // pads de performance : thread MIDI (djFastPad)
        if (down) studio.touchDeck (di);

        // CUE et PLAY+SHIFT (censor) réagissent aussi au relâchement
        if (r == 5 && k == 0 && ! shift) { if (down) deck.cueDown(); else deck.cueUp(); return; }
        if (r == 5 && k == 1 && shift) { studio.deckCensor (di, down); return; }
        if (! down) return;

        switch (r)
        {
            case 2:
            {
                const int cur = deck.padMode.load();
                const int m = (shift || cur == modePrimary[k]) ? modeSecondary[k] : modePrimary[k];
                studio.setPadMode (di, m);
                flash ("Deck " + dn + " : " + padModeName ((pushdj::PadMode) m));
                break;
            }
            case 3:
                if (! shift) djLoopPad (di, k);
                else
                {
                    if (k == 0) { deck.scaleLoop (0.5); flash ("LOOP " + dn + " : " + fmtBeats (deck.loopBeats())); }
                    else if (k == 1) { deck.scaleLoop (2.0); flash ("LOOP " + dn + " : " + fmtBeats (deck.loopBeats())); }
                    else if (k == 2) studio.captureDeckLoop (di);
                    else djLoopPad (di, 4);
                }
                break;
            case 4:
                if (! shift)
                {
                    if (k == 0) { deck.slip = ! deck.slip.load(); flash ("SLIP " + dn + (deck.slip ? " ON" : " OFF")); }
                    else if (k == 1) { deck.keyLock = ! deck.keyLock.load(); flash ("MASTER TEMPO " + dn + (deck.keyLock ? " ON" : " OFF")); }
                    else if (k == 2) flash (studio.deckSyncAll (di));
                    else studio.deckToMaster (di);
                }
                else
                {
                    if (k == 2) { deck.keyShift = 0; flash (L ("Tonalite d'origine ", "Original key ") + dn); }
                    else if (k == 3) { deck.quantize = ! deck.quantize.load(); flash ("QUANTIZE " + dn + (deck.quantize ? " ON" : " OFF")); }
                    else if (k == 0) { deck.vinylMode = ! deck.vinylMode.load(); }
                }
                break;
            case 5:
                if (k == 0 && shift) deck.jumpToStart();
                else if (k == 1) deck.playPause();
                else if (k == 2)
                {
                    if (shift) { deck.setSync (false, 0); deck.tempoSlider = 0.0f; flash ("Tempo " + dn + L (" a 0", " reset to 0")); }
                    else
                    {
                        const double cb = studio.engine.getClockBeats();
                        deck.setSync (! deck.syncOn.load(), cb - std::floor (cb));
                        if (deck.syncOn && studio.dj.masterDeck.load() < 0) studio.deckToMaster (1 - di);
                    }
                }
                else if (k == 3) flash (studio.toggleDeckCue (di));
                break;
            default: break;
        }
        studio.changed();
    }

    //==============================================================================
    // BOUTONS
    //==============================================================================
    bool Push2Controller::djOnButton (int cc, bool down)
    {
        if (cc >= LowerRow && cc <= LowerRow + 7 && screen == Screen::DJ) { djOnLower (cc - LowerRow, down); return true; }
        if (! down) return false;
        auto& lib = *studio.library;
        switch (cc)
        {
            case Record: studio.toggleMixRecording(); flash (studio.isRecordingMix() ? L ("REC du mix", "Mix REC") : L ("Mix enregistre", "Mix recorded")); return true;
            case Play:
            {
                // PLAY (bouton rond) : lance le deck à l'arrêt. Un deck joue déjà -> on lance l'autre (calé s'il est en SYNC).
                // SHIFT + PLAY : met en pause le deck qui n'est pas à l'antenne (volume le plus bas).
                auto& dj = studio.dj;
                const bool pa = dj.deckA.playing.load(), pb = dj.deckB.playing.load();
                const bool ha = dj.deckA.hasTrack(), hb = dj.deckB.hasTrack();
                if (shift)
                {
                    if (! pa && ! pb) return true;
                    const int d = (pa && pb) ? (dj.deckA.fader.load() <= dj.deckB.fader.load() ? 0 : 1) : (pa ? 0 : 1);
                    dj.deck (d).playPause();
                    flash (juce::String ("Pause deck ") + (d == 0 ? "A" : "B"));
                    return true;
                }
                int d = -1;
                if (pa && ! pb && hb) d = 1;
                else if (pb && ! pa && ha) d = 0;
                else if (! pa && ! pb) d = ha ? 0 : (hb ? 1 : -1);
                if (d < 0)
                {
                    flash (pa && pb ? L ("Les 2 decks jouent  (SHIFT + PLAY = pause du deck le plus bas)", "Both decks playing  (SHIFT + PLAY = pause the quieter deck)") : L ("Aucun morceau charge : BROWSE puis < ou >", "No track loaded: BROWSE then < or >"));
                    return true;
                }
                dj.deck (d).playPause();
                flash (juce::String ("PLAY deck ") + (d == 0 ? "A" : "B") + (dj.deck (d).syncOn.load() ? "  (SYNC)" : ""));
                return true;
            }
            case Browse:
                screen = Screen::DJ;
                djPage = djPage == 6 ? 0 : 6;
                return true;
            case Mix: openMixerPage(); return true;
            // ---- raccourcis : un bouton = une page ----
            case Device:      // EQ / FILTRES : DECKS <-> MASTER
                screen = Screen::DJ;
                djPage = djPage == 10 ? 11 : 10;
                flash (djPage == 10 ? L ("EQ DECKS : LOW MID HIGH FILTRE (A = 1-4, B = 5-8), bas = ON / OFF.  DEVICE = EQ MASTER", "EQ DECKS: LOW MID HIGH FILTER (A = 1-4, B = 5-8), lower = ON / OFF.  DEVICE = EQ MASTER")
                                    : L ("EQ MASTER : LOW MID HIGH FILTRE de la salle, bas = ON / OFF.  DEVICE = EQ DECKS", "EQ MASTER: LOW MID HIGH FILTER of the main out, lower = ON / OFF.  DEVICE = EQ DECKS"));
                return true;
            case Clip:
                screen = Screen::DJ; djPage = 12;
                flash (L ("JOG : touchez + tournez = disque (pause : placer le curseur ; SHIFT = scratch), RECHERCHE, POSITION, SAUT", "JOG: touch + turn = platter (paused: move the playhead ; SHIFT = scratch), SEARCH, POSITION, JUMP"));
                return true;
            case Scale: screen = Screen::DJ; djPage = 1; flash (L ("FILTRE / TON", "FILTER / KEY")); return true;
            case Accent: screen = Screen::DJ; djPage = 3; flash ("FX"); return true;
            case Master:
                if (shift) { screen = Screen::DJ; djPage = 9; flash (L ("OP-1 / ENTREE", "OP-1 / INPUT")); }
                else openMixerPage();
                return true;
            case Repeat: screen = Screen::DJ; djPage = shift ? 8 : 5; flash (shift ? L ("GRILLE", "GRID") : juce::String ("LOOP")); return true;
            case Setup:
                if (shift) return false;                       // SHIFT + SETUP : réglages du Push (luminosité...)
                screen = Screen::DJ; djPage = 7; flash (L ("REGLAGES  (SHIFT + SETUP = reglages du Push)", "SETTINGS  (SHIFT + SETUP = Push settings)")); return true;
            case AddTrack:
            {
                const auto e = lib.entry (lib.cursor.load());
                if (! e.file.existsAsFile()) return true;
                const bool added = studio.toggleUpNext (e.file);
                flash ((added ? L ("A SUIVRE #", "UP NEXT #") + juce::String (studio.upNext.size()) + " : " : L ("Retire : ", "Removed: ")) + e.title);
                return true;
            }
            case New: studio.prepareNext (shift ? 1 - studio.freeDeck() : -1); return true;
            case Up: case Down:
                if (screen != Screen::DJ) return false;
                if (djLoopArrow (cc)) return true;
                lib.moveCursor ((cc == Up ? -1 : 1) * (shift ? 8 : 1));
                return true;
            case Left: case Right:
                if (screen != Screen::DJ) return false;
                if (djLoopArrow (cc)) return true;
                if (shift) studio.instantDouble (cc == Left ? 1 : 0);
                else studio.loadSelectedToDeck (cc == Left ? 0 : 1);
                return true;
            case PageLeft: djPage = djPage >= 10 ? 0 : (djPage + 9) % 10; screen = Screen::DJ; return true;
            case PageRight: djPage = djPage >= 10 ? 0 : (djPage + 1) % 10; screen = Screen::DJ; return true;
            case OctaveUp: case OctaveDown:
                for (int d = 0; d < 2; ++d)
                {
                    auto& m = studio.dj.deck (d).jumpMultiplier;
                    m = juce::jlimit (1, 16, cc == OctaveUp ? m.load() * 2 : m.load() / 2);
                }
                flash (L ("Saut x", "Jump x") + juce::String (studio.dj.deckA.jumpMultiplier.load()));
                return true;
            case Mute: case Solo:
                studio.touchDeck (cc == Mute ? 0 : 1);
                stripSent = -1;
                flash (juce::String ("Deck ") + (cc == Mute ? "A" : "B") + L (" choisi : TOUCH STRIP = son tempo, encodeur TEMPO = son BPM", " selected: TOUCH STRIP = its tempo, TEMPO encoder = its BPM"));
                return true;
            case Quantize:
            {
                const bool q = ! studio.dj.deckA.quantize.load();
                studio.dj.deckA.quantize = q; studio.dj.deckB.quantize = q;
                flash (q ? "QUANTIZE ON" : "QUANTIZE OFF");
                return true;
            }
            case TapTempo:
                // TAP : le DAW suit à nouveau le deck master (re-synchronisation)
                if (const int m = studio.dj.masterDeck.load(); m >= 0) { studio.deckToMaster (m); return true; }
                return false;
            case Convert:
                studio.midiClockRunning() ? studio.midiClockStop() : studio.midiClockStart();
                flash (studio.midiClockRunning() ? L ("Horloge MIDI : START a la mesure", "MIDI clock: START on the bar") : L ("Horloge MIDI : STOP", "MIDI clock: STOP"));
                return true;
            default: return false;
        }
    }

    void Push2Controller::djOnScene (int i)
    {
        auto& dj = studio.dj;
        const int nfx = (int) BeatFxType::NumTypes;
        switch (i)
        {
            case 0: dj.fxOn = ! dj.fxOn.load(); break;
            case 1: dj.fxType = (dj.fxType.load() + nfx - 1) % nfx; break;
            case 2: dj.fxType = (dj.fxType.load() + 1) % nfx; break;
            case 3: dj.fxBeatIndex = std::max (0, dj.fxBeatIndex.load() - 1); break;
            case 4: dj.fxBeatIndex = std::min (DJEngine::numFxBeats - 1, dj.fxBeatIndex.load() + 1); break;
            case 5: { static const int nx[] = { 1, 3, 0, 2 }; dj.fxTarget = nx[juce::jlimit (0, 3, dj.fxTarget.load())]; break; }   // A > B > A+B > MASTER
            case 6:
            {
                const int n = (int) ColorFxType::NumTypes;
                dj.colorFx = (dj.colorFx.load() + (shift ? n - 1 : 1)) % n;
                flash ("COLOR FX : " + colorFxName ((ColorFxType) dj.colorFx.load()));
                return;
            }
            case 7: studio.captureInputLoop (shift ? 8 : 4); return;
            default: break;
        }
        flash (beatFxName ((BeatFxType) dj.fxType.load()) + "  " + juce::String (DJEngine::fxBeats[dj.fxBeatIndex.load()], 3)
               + L (" t > ", " b > ") + DJEngine::fxTargetName (dj.fxTarget.load()) + (dj.fxOn ? "  ON" : ""));
    }

    void Push2Controller::openMixerPage()
    {
        // MIXER (LOW MID HIGH VOLUME de A et B) ; 2e appui = SORTIES (casque, salle, DAW, OP-1, crossfader)
        djOutputs = screen == Screen::DJ && djPage == 4 ? ! djOutputs : false;
        screen = Screen::DJ; djPage = 4;
        flash (djOutputs ? L ("SORTIES : qui part aux ENCEINTES, qui part au CASQUE   (2e appui = MIXER)", "OUTPUTS: what goes to the SPEAKERS, what goes to the PHONES   (2nd press = MIXER)")
                         : L ("MIXER : LOW  MID  HIGH  VOLUME de A (1-4) et B (5-8)   (2e appui = SORTIES)", "MIXER: LOW  MID  HIGH  VOLUME for A (1-4) and B (5-8)   (2nd press = OUTPUTS)"));
    }

    void Push2Controller::djOnUpper (int i)
    {
        const int prevPage = djPage;
        djPage = juce::jlimit (0, 7, i);
        if (djPage == 5 && shift) { djPage = 8; flash (L ("GRILLE (SHIFT + LOOP)", "GRID (SHIFT + LOOP)")); }
        else if (djPage == 4 && shift) { djPage = 9; flash (L ("OP-1 / ENTREE LIGNE (SHIFT + MIXER)", "OP-1 / LINE IN (SHIFT + MIXER)")); }
        else if (djPage == 4) { djPage = prevPage; openMixerPage(); }
        else if (djPage == 3) flash (L ("FX : boutons du bas = ON, cible A / B / A+B / MASTER, FX tenu", "FX: lower buttons = ON, target A / B / A+B / MASTER, FX hold"));
        else if (djPage == 5) flash (L ("LOOP : 4 encodeurs par deck, boutons du bas = IN / OUT / ON-OFF / SYNC", "LOOP: 4 encoders per deck, lower buttons = IN / OUT / ON-OFF / SYNC"));
        if (djPage == 6) flash (L ("BIBLIO : ", "LIBRARY: ") + studio.library->getSource().name);
    }

    void Push2Controller::djLoopPad (int di, int action)
    {
        auto& deck = studio.dj.deck (di);
        const juce::String dn = di == 0 ? "A" : "B";
        const auto now = juce::Time::getMillisecondCounter();
        const bool active = deck.loopActive.load() && deck.loopBeats() > 0;
        switch (action)
        {
            case 0:   // LOOP IN : pose le début ; boucle en cours -> réglage du début aux flèches
            case 1:   // LOOP OUT : pose la fin (la boucle démarre) ; boucle en cours -> réglage de la fin
            {
                const int mode = action + 1;
                if (active)
                {
                    loopAdjust[(size_t) di] = loopAdjust[(size_t) di] == mode ? 0 : mode;
                    loopAdjustMs[(size_t) di] = now;
                    if (loopAdjust[(size_t) di] != 0)
                        flash ("LOOP " + dn + L (" : reglage ", ": adjust ") + (mode == 1 ? "IN" : "OUT") + L ("   < > = 1 temps   ^ v = x2 / :2   SHIFT + < > = deplacer", "   < > = 1 beat   ^ v = x2 / :2   SHIFT + < > = move"));
                    else flash ("LOOP " + dn + L (" : reglage termine", ": adjust done"));
                }
                else if (action == 0) { deck.loopIn(); loopInPending[(size_t) di] = true; flash ("LOOP " + dn + L (" : IN pose (sur la grille), appuyez sur OUT pour boucler", ": IN set (on the grid), press OUT to loop")); }
                else
                {
                    deck.loopOut();
                    loopInPending[(size_t) di] = false;
                    if (deck.loopActive.load()) flash ("LOOP " + dn + " : " + fmtBeats (deck.loopBeats()) + L ("   (OUT ou IN = regler aux fleches)", "   (OUT or IN = adjust with arrows)"));
                    else flash ("LOOP " + dn + L (" : posez d'abord LOOP IN", ": set LOOP IN first"));
                }
                break;
            }
            case 2:   // LOOP OFF (boucle en cours) / RELOOP (revenir dans la dernière boucle)
                loopAdjust[(size_t) di] = 0;
                loopInPending[(size_t) di] = false;
                deck.reloopExit();
                flash ("LOOP " + dn + (deck.loopActive.load() ? " ON : " + fmtBeats (deck.loopBeats()) : juce::String (" OFF")));
                break;
            case 3:
                deck.beatLoop (4);
                flash ("LOOP " + dn + (deck.loopActive.load() ? L (" : 4 temps", ": 4 beats") : juce::String (" OFF")));
                break;
            case 4:
            {
                deck.loopSyncTo (studio.dj.deck (1 - di));
                const auto& o = studio.dj.deck (1 - di);
                flash ("LOOP SYNC " + dn + " : " + fmtBeats (deck.loopBeats()) + L (", calee sur ", ", synced to ")
                       + (o.loopActive.load() ? L ("la boucle", "the loop") : L ("la mesure", "the bar")) + L (" du deck ", " of deck ") + (di == 0 ? "B" : "A"));
                break;
            }
            default: break;
        }
        studio.changed();
    }

    bool Push2Controller::djLoopArrow (int cc)
    {
        const auto now = juce::Time::getMillisecondCounter();
        bool any = false;
        juce::String info;
        for (int di = 0; di < 2; ++di)
        {
            auto& deck = studio.dj.deck (di);
            int& mode = loopAdjust[(size_t) di];
            if (mode != 0 && (! deck.loopActive.load() || now - loopAdjustMs[(size_t) di] > 15000)) mode = 0;   // fin du réglage
            if (mode == 0) continue;
            any = true;
            loopAdjustMs[(size_t) di] = now;
            // pas sur la grille : 1 temps (ou 1/2, 1/4... si la boucle est plus courte)
            const double step = std::pow (2.0, std::floor (std::log2 (juce::jlimit (1.0 / 16.0, 1.0, deck.loopBeats()))));
            if (cc == Up) deck.scaleLoop (2.0);
            else if (cc == Down) deck.scaleLoop (0.5);
            else
            {
                const double dir = cc == Right ? 1.0 : -1.0;
                if (shift) deck.moveLoop (dir * step);
                else if (mode == 1) deck.moveLoopIn (dir * step);
                else deck.moveLoopOut (dir * step);
            }
            auto t = deck.getTrack();
            info << (info.isEmpty() ? "" : "   |   ") << (di == 0 ? "A " : "B ") << (mode == 1 ? "IN " : "OUT ")
                 << fmtTimeMs (mode == 1 ? deck.loopStart.load() : deck.loopEnd.load()) << "  " << fmtBeats (deck.loopBeats());
            juce::ignoreUnused (t);
        }
        if (any) { flash ("LOOP " + info); studio.changed(); }
        return any;
    }

    void Push2Controller::djOnLower (int i, bool down)
    {
        auto& dj = studio.dj;
        if (djPage == 3 && i == 6)
        {
            // FX TENU : l'effet joue tant que le bouton est maintenu
            dj.fxOn = down;
            if (down) flash ("FX " + beatFxName ((BeatFxType) dj.fxType.load()) + " > " + DJEngine::fxTargetName (dj.fxTarget.load()) + L ("  (tenu)", "  (hold)"));
            return;
        }
        if (djPage == 12 && i % 4 == 1)
        {
            // JOG : CUE (tenir = écouter depuis le cue, comme le gros bouton CUE)
            auto& dk = dj.deck (i / 4);
            if (down) dk.cueDown(); else dk.cueUp();
            return;
        }
        if (! down) return;
        if (djPage == 10 || djPage == 11)
        {
            // EQ : bas = ON / OFF de chaque bande et du filtre (OFF = coupé)
            auto onOff = [&] (std::atomic<bool>& kill, const juce::String& n) { kill = ! kill.load(); flash (n + (kill ? L (" OFF (coupe)", " OFF (kill)") : juce::String (" ON"))); };
            auto onOffF = [&] (std::atomic<bool>& on, const juce::String& n) { on = ! on.load(); flash (n + (on ? " ON" : " OFF")); };
            if (djPage == 10)
            {
                studio.touchDeck (i / 4);
                auto& dk = dj.deck (i / 4);
                const juce::String n = i < 4 ? "A " : "B ";
                switch (i % 4)
                {
                    case 0: onOff (dk.killLow, n + "LOW"); break;
                    case 1: onOff (dk.killMid, n + "MID"); break;
                    case 2: onOff (dk.killHi, n + "HIGH"); break;
                    default: onOffF (dk.filterOn, n + L ("FILTRE", "FILTER")); break;
                }
            }
            else
            {
                auto resetDeck = [&] (Deck& dk) { dk.eqLow = 0; dk.eqMid = 0; dk.eqHi = 0; dk.killLow = false; dk.killMid = false; dk.killHi = false; dk.filter = 0; dk.filterOn = true; dk.mixFilter = 0; };
                switch (i)
                {
                    case 0: onOff (dj.mKillLow, "MASTER LOW"); break;
                    case 1: onOff (dj.mKillMid, "MASTER MID"); break;
                    case 2: onOff (dj.mKillHi, "MASTER HIGH"); break;
                    case 3: onOffF (dj.mFilterOn, L ("MASTER FILTRE", "MASTER FILTER")); break;
                    case 4: resetDeck (dj.deckA); flash (L ("EQ A a zero", "EQ A reset")); break;
                    case 5: resetDeck (dj.deckB); flash (L ("EQ B a zero", "EQ B reset")); break;
                    case 6: dj.mEqLow = 0; dj.mEqMid = 0; dj.mEqHi = 0; dj.mKillLow = false; dj.mKillMid = false; dj.mKillHi = false;
                            dj.mFilter = 0; dj.mFilterOn = true; flash (L ("EQ MASTER a zero", "EQ MASTER reset")); break;
                    default: djPage = 10; flash ("EQ DECKS"); break;
                }
            }
            studio.changed();
            return;
        }
        if (djPage == 12)
        {
            studio.touchDeck (i / 4);
            auto& dk = dj.deck (i / 4);
            const juce::String n = i < 4 ? "A" : "B";
            switch (i % 4)
            {
                case 0: flash (studio.toggleDeckCue (i / 4)); break;
                case 2: dk.playPause(); break;
                default: dk.vinylMode = ! dk.vinylMode.load(); flash ("VINYL " + n + (dk.vinylMode ? L (" ON (scratch au JOG)", " ON (scratch on JOG)") : juce::String (" OFF"))); break;
            }
            studio.changed();
            return;
        }
        if (djPage == 3)
        {
            // A CASQUE | FX ON | > A | > B | > A+B | > MASTER | FX TENU | B CASQUE
            static const int tg[] = { -1, -1, 0, 1, 3, 2 };
            if (i == 0 || i == 7) { flash (studio.toggleDeckCue (i == 0 ? 0 : 1)); studio.changed(); return; }
            if (i == 1) dj.fxOn = ! dj.fxOn.load();
            else if (i <= 5) dj.fxTarget = tg[i];
            flash ("FX " + beatFxName ((BeatFxType) dj.fxType.load()) + "  " + juce::String (DJEngine::fxBeats[dj.fxBeatIndex.load()], 3)
                   + L (" temps > ", " beats > ") + DJEngine::fxTargetName (dj.fxTarget.load()) + (dj.fxOn ? "   ON" : "   OFF"));
            return;
        }
        if (outputsPage())
        {
            juce::String m;
            switch (i)
            {
                case 0: m = studio.toggleDeckCue (0); break;
                case 7: m = studio.toggleDeckCue (1); break;
                case 1: dj.dawPfl = ! dj.dawPfl.load(); m = L ("DAW / session au casque : ", "DAW / session in phones: ") + (dj.dawPfl ? L ("OUI", "YES") : L ("NON", "NO")); break;
                case 2: dj.dawOnMaster = ! dj.dawOnMaster.load(); m = L ("DAW / session aux enceintes : ", "DAW / session on speakers: ") + (dj.dawOnMaster ? L ("OUI", "YES") : L ("NON (casque seulement)", "NO (phones only)")); break;
                case 3: dj.aux.pfl = ! dj.aux.pfl.load(); if (dj.aux.pfl) dj.aux.enabled = true; m = L ("OP-1 au casque : ", "OP-1 in phones: ") + (dj.aux.pfl ? L ("OUI", "YES") : L ("NON", "NO")); break;
                case 4: dj.aux.enabled = ! dj.aux.enabled.load(); m = juce::String ("OP-1 : ") + (dj.aux.enabled ? L ("ENTREE ACTIVE", "INPUT ON") : L ("COUPE", "MUTED")); break;
                case 5: for (int d = 0; d < 2; ++d) if (dj.deck (d).pfl.load()) studio.toggleDeckCue (d);   // les decks reviennent en salle
                        dj.dawPfl = false; dj.aux.pfl = false;
                        for (auto& c : project.channels) c->preCue = false;
                        m = L ("Plus rien au casque : tout revient en salle", "Phones cleared: everything back to main"); break;
                case 6: dj.headphoneMix = dj.headphoneMix.load() > 0.5f ? 0.0f : 1.0f;
                        m = dj.headphoneMix.load() > 0.5f ? L ("Casque = MASTER (ce que la salle entend)", "Phones = MASTER (what the room hears)") : L ("Casque = CUE (pre-ecoute seulement)", "Phones = CUE (pre-listen only)"); break;
                default: break;
            }
            flash (m);
            studio.changed();
            return;
        }
        if (djPage == 5)
        {
            // page LOOP : sous les encodeurs de chaque deck, même ordre pour A et B
            static const int act[] = { 2, 4, 0, 1, 2, 4, 0, 1 };
            djLoopPad (i < 4 ? 0 : 1, act[i]);
            return;
        }
        if (djPage == 2)
        {
            // SAMPLES : les 8 boucles de l'onglet SAMPLER & BOUCLES (lancées / arrêtées à la mesure, au tempo du MASTER)
            // SHIFT = arrêter toutes les boucles qui jouent
            if (shift)
            {
                int n = 0;
                for (int l = 0; l < 8; ++l)
                {
                    // joue -> arrêt à la mesure ; lancement en attente -> annulé (un arrêt déjà en attente reste tel quel)
                    const int st = studio.samplerLoopState (l);
                    bool launching = false;
                    if (st == 3)
                    {
                        const juce::ScopedLock sl (project.lock);
                        for (auto& c : project.channels)
                            if (c->queuedScene.load() == l && c->playingScene.load() != l && project.sessionSlot (c->id, l) >= 0) launching = true;
                    }
                    if (st == 2 || launching) { studio.toggleSamplerLoop (l); ++n; }
                }
                flash (n > 0 ? L ("STOP des ", "STOP ") + juce::String (n) + L (" boucle(s) (a la mesure)", " loop(s) (on the bar)") : L ("Aucune boucle ne joue", "No loop playing"));
                return;
            }
            studio.toggleSamplerLoop (i);
            juce::String name;
            const int st = studio.samplerLoopState (i, &name);
            flash (L ("BOUCLE ", "LOOP ") + juce::String (i + 1) + (st == 0 ? L (" vide : onglet SAMPLER & BOUCLES (vue DJ)", " empty: SAMPLER & LOOPS tab (DJ view)")
                                                     : (st == 3 ? L (" (a la mesure) : ", " (on the bar): ") : st == 2 ? L (" JOUE : ", " PLAYING: ") : L (" arretee : ", " stopped: ")) + name));
            return;
        }
        if (djPage == 0)
        {
            // PILOTAGE : même disposition pour A (1-4) et B (5-8) : CASQUE, RESET FILTRES, puis
            // COMPATIBLES / BPM +/- côté A, DOUBLE / + A SUIVRE côté B
            if (i == 1 || i == 5)
            {
                const int d = i / 4;
                auto& dk = dj.deck (d);
                // tous les filtres du deck : FILTRE PILOTAGE, FILTER / COLOR FX, EQ LOW MID HIGH du MIXER (et bandes coupées)
                dk.mixFilter = 0.0f; dk.filter = 0.0f; dk.filterOn = true;
                dk.eqLow = 0.0f; dk.eqMid = 0.0f; dk.eqHi = 0.0f;
                dk.killLow = false; dk.killMid = false; dk.killHi = false;
                studio.touchDeck (d);
                studio.changed();
                flash (juce::String (d == 0 ? "A" : "B") + L (" : TOUS LES FILTRES A ZERO (PILOTAGE, COLOR FX, EQ LOW MID HIGH)", ": ALL FILTERS RESET (CONTROL, COLOR FX, EQ LOW MID HIGH)"));
                return;
            }
            static const int from[] = { 0, 1, 2, 3, 7, 5, 6, 4 };
            i = from[i];
        }
        auto& lib = *studio.library;
        switch (i)
        {
            case 0: case 7:
                // A / B CASQUE (deck au casque seulement ; re-appui = retour en salle) ; SHIFT = CHARGER
                if (shift) studio.loadSelectedToDeck (i == 0 ? 0 : 1);
                else flash (studio.toggleDeckCue (i == 0 ? 0 : 1));
                break;
            case 1:
            {
                // ECOUTER : aperçu au casque du morceau sous le curseur ; re-appui (ou SHIFT) = stop
                const auto f = lib.entry (lib.cursor.load()).file;
                if (shift || (f == studio.previewing && studio.previewActive())) { studio.stopPreview(); flash (L ("ECOUTE arretee", "PREVIEW stopped")); }
                else if (f.existsAsFile())
                {
                    studio.previewFile (f);
                    flash (studio.hasHeadphoneOutput() ? L ("ECOUTE au casque  (encodeur ECOUTE = avancer, re-appui = stop)", "PREVIEW in phones  (PREVIEW encoder = seek, press again = stop)")
                                                       : L ("ECOUTE sur les ENCEINTES : pas de sortie casque  (re-appui = stop)", "PREVIEW on SPEAKERS: no phones output  (press again = stop)"));
                }
                break;
            }
            case 2:
                // COMPATIBLES -> +/-1 TON -> +/-2 TONS -> toutes (morceaux qu'un décalage de tonalité met dans celle du MASTER)
                if (lib.harmonicFilter()) { lib.setKeyShiftFilter (2); flash (L ("Harmoniques (H) + transposables a +/-1 ton (+1/-2 = demi-tons a appliquer)", "Harmonic (H) + key-shiftable by +/-1 tone (+1/-2 = semitones to apply)")); }
                else if (lib.keyShiftFilter() == 2) { lib.setKeyShiftFilter (4); flash (L ("Harmoniques (H) + transposables a +/-2 tons", "Harmonic (H) + key-shiftable by +/-2 tones")); }
                else if (lib.keyShiftFilter() > 0) { lib.setKeyShiftFilter (0); flash (L ("Toutes tonalites", "All keys")); }
                else { lib.setHarmonicFilter (true); flash (L ("Tonalites compatibles", "Compatible keys")); }
                break;
            case 3: lib.setBpmFilter (! lib.bpmFilter()); flash (lib.bpmFilter() ? juce::String ("BPM +/-6 %") : L ("Tous BPM", "All BPM")); break;
            case 4:
            {
                // + A SUIVRE : ajoute / retire le morceau sous le curseur ; SHIFT = vider la liste
                if (shift) { studio.upNext.clear(); studio.changed(); flash (L ("A SUIVRE : liste videe", "UP NEXT: list cleared")); break; }
                const auto e = lib.entry (lib.cursor.load());
                if (! e.file.existsAsFile()) break;
                const bool added = studio.toggleUpNext (e.file);
                flash ((added ? L ("A SUIVRE #", "UP NEXT #") + juce::String (studio.upNext.size()) + " : " : L ("Retire : ", "Removed: ")) + e.title);
                break;
            }
            case 5:
                // PREPARER : prochain morceau sur le deck libre (volume 0, casque, SYNC, sur son cue) ; SHIFT = sur l'autre deck
                studio.prepareNext (shift ? 1 - studio.freeDeck() : -1);
                break;
            case 6: studio.instantDouble (shift ? 1 : 0); break;
            default: break;
        }
    }

    //==============================================================================
    // ENCODEURS
    //==============================================================================
    void Push2Controller::djOnEncoder (int index, int delta)
    {
        auto& dj = studio.dj;
        if (index == 8)
        {
            const float c = dj.crossfader.load();
            dj.crossfader = detent (80, c, juce::jlimit (-1.0f, 1.0f, c + fine (delta) * (shift ? 0.004f : 0.015f)), 0.0f);   // cran au centre
            return;
        }
        if (index == 9)
        {
            // BPM du deck choisi (MUTE / SOLO) sur toute la plage, au centième ; Master Tempo : la hauteur ne change pas.
            // Deck synchronisé sur l'autre : c'est le deck master qui bouge (les deux suivent).
            int m = studio.tempoDeck.load();
            if (dj.deck (m).syncOn.load() && ! dj.deck (m).isMaster.load() && dj.masterDeck.load() >= 0) m = dj.masterDeck.load();
            auto t = dj.deck (m).getTrack();
            // fin : 0,05 BPM par cran (SHIFT : 0,01) ; en tournant vite, 0,2 par cran pour balayer
            const double step = shift ? 0.01 : (std::abs (delta) >= 3 ? 0.2 : 0.05);
            if (t != nullptr && t->bpm > 0)
            {
                auto& d = dj.deck (m);
                const double cur = d.effectiveBpm (project.bpm.load());
                const double target = juce::jlimit (t->bpm * 0.3, t->bpm * 2.0, cur + fine (delta) * step);
                // plage élargie automatiquement si besoin (comme passer le slider de ±8 % à ±16 %, ±50 %, ±100 %)
                static const float ranges[] = { 0.06f, 0.10f, 0.16f, 0.25f, 0.5f, 1.0f };
                const double need = std::abs (target / t->bpm - 1.0);
                if (need > d.tempoRange.load() + 1e-6)
                    for (float r : ranges) if (r + 1e-6 >= need) { d.tempoRange = r; break; }
                const float range = d.tempoRange.load();
                const float sl = (float) ((target / t->bpm - 1.0) / range);
                d.tempoSlider = detent (81, d.tempoSlider.load(), juce::jlimit (-1.0f, 1.0f, sl), 0.0f);   // cran sur le BPM d'origine
                const double now = d.effectiveBpm (project.bpm.load());
                const double pct = (now / t->bpm - 1.0) * 100.0;
                flash (juce::String ("Deck ") + (m == 0 ? "A" : "B") + " : " + juce::String (now, 2) + " BPM  (" + (pct >= 0 ? "+" : "") + juce::String (pct, 1) + " %)"
                       + (d.keyLock.load() ? juce::String() : L ("  MASTER TEMPO OFF : la hauteur change", "  MASTER TEMPO OFF: pitch changes")));
            }
            else { studio.setBpm (project.bpm.load() + fine (delta) * step); flash (juce::String (project.bpm.load(), 2) + " BPM"); }
            return;
        }
        if (index == 10)
        {
            const float v = dj.fxLevel.load();
            dj.fxLevel = detent (82, v, juce::jlimit (0.0f, 1.0f, v + fine (delta) * 0.01f), 0.5f);
            flash (L ("NIVEAU FX ", "FX LEVEL ") + juce::String (juce::roundToInt (dj.fxLevel.load() * 100)) + " %");
            return;
        }
        if (index < 8)
        {
            int tp = djPage, ti = index;
            studio.push2Map.encoderTarget (djPage, index, tp, ti);      // réglage choisi dans l'éditeur
            // pages propres à un deck (encodeurs 1-4 = A, 5-8 = B) : ce deck devient celui de la touch strip
            const bool deckPage = tp == 0 || (tp == 4 && ! djOutputs) || tp == 5 || tp == 8 || tp == 10 || tp == 12 || (tp == 1 && ti != 3 && ti != 7);
            if (deckPage) studio.touchDeck (ti < 4 ? 0 : 1);
            else if (tp == 3 && studio.dj.fxTarget.load() < 2) studio.touchDeck (studio.dj.fxTarget.load());   // effet sur A ou B
            djParam (tp, ti, delta, nullptr, nullptr, nullptr, nullptr);
        }
    }

    juce::String Push2Controller::djParamName (int page, int index)
    {
        juce::String L, V; float N = 0; bool B = false;
        djParam (juce::jlimit (0, 12, page), juce::jlimit (0, 7, index), 0, &L, &V, &N, &B);
        return L;
    }

    juce::String Push2Controller::djUpperLabel (int i, const juce::String& def)
    {
        const auto act = studio.push2Map.buttonAction (102 + i);
        if (act.isEmpty()) return def;
        if (act == "none") return {};
        if (act.startsWith ("page:")) return Push2Map::pageName (act.substring (5).getIntValue());
        if (act.startsWith ("cc:")) { auto* b = Push2Map::buttonInfo (act.substring (3).getIntValue()); return b != nullptr ? juce::String (b->name).toUpperCase() : def; }
        return Push2Map::actionName (act).toUpperCase().substring (0, 14);
    }

    int Push2Controller::djActionLed (const juce::String& id, int& anim)
    {
        anim = 0;
        const auto kind = id.upToFirstOccurrenceOf (":", false, false);
        const int n = id.fromFirstOccurrenceOf (":", false, false).getIntValue();
        auto& dj = studio.dj;
        if (kind == "play") return dj.deck (n).playing.load() ? GREEN : WDIM;
        if (kind == "cue") return dj.deck (n).hasTrack() ? ORANGE : WDIM;
        if (kind == "sync") return dj.deck (n).syncOn.load() ? BLUE : WDIM;
        if (kind == "master") return dj.deck (n).isMaster.load() ? ORANGE : WDIM;
        if (kind == "load") return WDIM;
        if (kind == "follow") return studio.isFollowing (n) ? GREEN : WDIM;
        if (kind == "page") return djPage == n && screen == Screen::DJ ? WHITE : WDIM;
        if (kind == "stems") return isLiveStems() ? WHITE : WDIM;
        if (kind == "shot") return juce::isPositiveAndBelow (n, (int) project.channels.size()) ? WDIM : BLACK;
        if (kind == "loop")
        {
            const int st = studio.samplerLoopState (n);
            if (st == 3) { anim = PULSE_8TH; return GREEN; }
            return st == 2 ? GREEN : st == 1 ? GREEN_DIM : BLACK;
        }
        return WDIM;
    }

    void Push2Controller::djStripTempo (int v)
    {
        // TOUCH STRIP = fader de tempo du deck touché en dernier, en relatif : poser le doigt ne change rien,
        // le glisser vers le haut accélère (toute la longueur = la moitié de la plage, on relance le doigt pour aller plus loin ; SHIFT = 4 fois plus fin)
        if (! stripTouched.load()) return;
        const int d = studio.tempoDeck.load();
        auto& deck = studio.dj.deck (d);
        auto t = deck.getTrack();
        if (t == nullptr || t->bpm <= 0) return;
        if (stripStartVal.load() < 0)
        {
            if (deck.syncOn.load() && ! deck.isMaster.load()) deck.setSync (false, 0);   // SYNC coupé sans saut de tempo
            stripStartVal = v;
            stripStartSlider = deck.tempoSlider.load();
        }
        const float k = shiftAtomic.load() ? 0.25f : 1.0f;
        deck.tempoSlider = juce::jlimit (-1.0f, 1.0f, stripStartSlider + (float) (v - stripStartVal.load()) / 16383.0f * k);
        const double bpm = project.bpm.load();
        const double now = deck.effectiveBpm (bpm), pct = (deck.tempoFactor (bpm) - 1.0) * 100.0;
        const bool atEdge = std::abs (deck.tempoSlider.load()) >= 0.999f;
        flash (juce::String ("STRIP > Deck ") + (d == 0 ? "A" : "B") + " : " + juce::String (now, 2) + " BPM  (" + (pct >= 0 ? "+" : "") + juce::String (pct, 1) + " %)"
               + (atEdge ? L ("  BOUT DE PLAGE (encodeur TEMPO : plage elargie)", "  END OF RANGE (TEMPO encoder: wider range)") : juce::String()));
    }

    void Push2Controller::toggleStemsView()
    {
        // ADD DEVICE (mode DJ) : vue STEMS du deck (stems ON / OFF, matrice des blocs) ; 2e appui = retour aux pads DJ
        if (isLiveStems() && screen == Screen::DJ && djPage == 13) { setLiveMode (false); flash (L ("Pads DJ   (ADD DEVICE = vue STEMS)", "DJ pads   (ADD DEVICE = STEMS view)")); return; }
        openStemsFromApp();
    }

    void Push2Controller::djRunAction (const juce::String& id, bool down)
    {
        const auto kind = id.upToFirstOccurrenceOf (":", false, false);
        const int n = id.fromFirstOccurrenceOf (":", false, false).getIntValue();
        auto& dj = studio.dj;
        const juce::String dn = n == 0 ? "A" : "B";
        if (kind == "shot") { studio.playSamplerShot (n, down); return; }
        if (down && (kind == "play" || kind == "cue" || kind == "sync" || kind == "master" || kind == "load" || kind == "follow")) studio.touchDeck (n);
        if (kind == "cue") { if (down) dj.deck (n).cueDown(); else dj.deck (n).cueUp(); return; }
        if (! down) return;
        if (kind == "play") { dj.deck (n).playPause(); flash ((dj.deck (n).playing.load() ? "PLAY deck " : "Pause deck ") + dn); }
        else if (kind == "sync")
        {
            auto& d = dj.deck (n);
            const double cb = studio.engine.getClockBeats();
            d.setSync (! d.syncOn.load(), cb - std::floor (cb));
            flash ("SYNC " + dn + (d.syncOn.load() ? " ON" : " OFF"));
        }
        else if (kind == "master") studio.deckToMaster (n);
        else if (kind == "load") studio.loadSelectedToDeck (n);
        else if (kind == "follow")
        {
            studio.toggleFollow (n);
            flash (studio.isFollowing (n) ? L ("Enchainement prevu : ", "Transition planned: ") + dn + L (" peut suivre ", " can follow ") + (n == 0 ? "B" : "A") : L ("Enchainement retire", "Transition removed"));
        }
        else if (kind == "loop")
        {
            studio.toggleSamplerLoop (n);
            juce::String name;
            const int st = studio.samplerLoopState (n, &name);
            flash (L ("BOUCLE ", "LOOP ") + juce::String (n + 1) + (st == 0 ? L (" vide (onglet SAMPLER & BOUCLES)", " empty (SAMPLER & LOOPS tab)") : " : " + name));
        }
        else if (kind == "page") { screen = Screen::DJ; djPage = juce::jlimit (0, 12, n); djOutputs = false; flash (Push2Map::pageName (djPage)); }
        else if (kind == "stems") toggleStemsView();
    }

    void Push2Controller::djParam (int page, int index, int delta, juce::String* label, juce::String* value, float* norm, bool* bipolar)
    {
        auto& dj = studio.dj;
        auto& lib = *studio.library;
        static std::array<float, 128> accum {};
        auto stepped = [&] (int threshold) -> int
        {
            if (delta == 0) return 0;
            auto& a = accum[(size_t) (page * 8 + index)];
            a += (float) delta;
            const int s = (int) (a / (float) threshold);
            a -= (float) (s * threshold);
            return s;
        };
        if (page == 13) { liveParam (index, delta, label, value, norm, bipolar); return; }   // page LIVE (Push2Live.cpp)
        juce::String L, V; float N = 0; bool B = false;
        const double bpm = project.bpm.load();
        const int di = index < 4 ? 0 : 1;
        auto& deck = dj.deck (di);
        const juce::String dn = di == 0 ? "A " : "B ";

        // cran logiciel sur la valeur par défaut (une case par page et par encodeur)
        const int slot = page * 8 + index;
        auto fader = [&] (std::atomic<float>& v, const juce::String& name, float def = -1.0f)
        {
            if (delta)
            {
                const float x = juce::jlimit (0.0f, 1.0f, v.load() + fine (delta) * (shift ? 0.002f : 0.008f));
                v = def >= 0.0f ? detent (slot, v.load(), x, def) : x;
            }
            L = name; N = v.load(); V = juce::String (juce::roundToInt (N * 100)) + " %";
        };
        auto eq = [&] (std::atomic<float>& v, const juce::String& name, const std::atomic<bool>* kill = nullptr)
        {
            constexpr float lo = DJEngine::eqMinDb, hi = DJEngine::eqMaxDb;
            if (delta) v = detent (slot, v.load(), juce::jlimit (lo, hi, v.load() + fine (delta) * (shift ? 0.1f : 0.5f)), 0.0f);   // cran au centre
            L = name; B = true;
            V = kill != nullptr && kill->load() ? pushdj::L ("OFF (coupe)", "OFF (kill)") : v.load() <= lo + 0.05f ? juce::String ("-inf") : fmtDb (v.load());
            N = v.load() < 0 ? 0.5f - 0.5f * v.load() / lo : 0.5f + 0.5f * v.load() / hi;
        };
        auto bip = [&] (std::atomic<float>& v, float lo, float hi, float speed, const juce::String& name)
        {
            if (delta) v = detent (slot, v.load(), juce::jlimit (lo, hi, v.load() + fine (delta) * speed * (shift ? 0.25f : 1.0f)), 0.0f);
            L = name; B = true; N = (v.load() - lo) / (hi - lo);
        };

        // TEMPO du deck (cran à 0 %) ; un deck suiveur en SYNC est libéré sans saut de tempo
        auto tempoKnob = [&]
        {
            if (delta)
            {
                if (deck.syncOn.load() && ! deck.isMaster.load() && deck.getTrack() != nullptr) deck.setSync (false, 0);
                deck.tempoSlider = detent (slot, deck.tempoSlider.load(),
                                           juce::jlimit (-1.0f, 1.0f, deck.tempoSlider.load() + fine (delta) * (shift ? 0.0005f : 0.003f)), 0.0f);
            }
            const double pct = (deck.tempoFactor (bpm) - 1.0) * 100.0;
            L = dn + "TEMPO"; B = true; N = (deck.tempoSlider.load() + 1.0f) * 0.5f;
            V = juce::String (deck.effectiveBpm (bpm), 2) + " (" + (pct >= 0 ? "+" : "") + juce::String (pct, 1) + "%)";
            if (deck.syncOn && ! deck.isMaster) V = juce::String (deck.effectiveBpm (bpm), 2) + " SYNC";
        };
        // JOG : en pause = déplace le curseur (bloqué au début et à la fin) ; en lecture = accélère / freine
        // (SHIFT + encodeur touché en lecture = scratch, main sur le disque)
        auto jogKnob = [&]
        {
            auto t = deck.getTrack();
            const double len = t != nullptr ? t->lengthSeconds() : 0.0;
            if (delta && t != nullptr)
            {
                if (! deck.playing.load() && ! deck.vinylMode.load())
                    deck.seekSeconds (juce::jlimit (0.0, std::max (0.0, len - 0.05), deck.targetSeconds() + delta * (shift ? 0.005 : 0.03)));
                else deck.jogTurn (delta * 3, true);
            }
            const double ps = std::min (deck.targetSeconds(), len);
            L = dn + "JOG";
            V = t == nullptr ? juce::String ("--") : fmtTime (ps) + (deck.playing.load() ? (shift ? "  SCRATCH" : "  NUDGE") : pushdj::L ("  CURSEUR", "  CURSOR"));
            if (t != nullptr && ! deck.playing.load() && (ps <= 0.001 || ps >= len - 0.06)) V = fmtTime (ps) + (ps <= 0.001 ? pushdj::L ("  DEBUT", "  START") : pushdj::L ("  FIN", "  END"));
            N = len > 0 ? (float) (ps / len) : 0.0f;
        };

        switch (page)
        {
            case 0:   // PILOTAGE : même ordre pour A et B, de gauche à droite : FILTRE (LPF / HPF)  JOG  TEMPO  VOLUME
                switch (index % 4)
                {
                    case 0:
                    {
                        // FILTRE (indépendant du COLOR FX) : centre = aucun filtre (cran), gauche = passe-bas, droite = passe-haut
                        bip (deck.mixFilter, -1.0f, 1.0f, 0.006f, dn + pushdj::L ("FILTRE", "FILTER"));
                        const float c = deck.mixFilter.load();
                        const float fc = c < 0 ? 20000.0f * std::pow (2.0f, c * 9.5f) : 20.0f * std::pow (2.0f, c * 9.5f);   // comme djdsp::SweepFilter
                        const juce::String hz = fc >= 1000.0f ? juce::String (fc / 1000.0f, fc >= 10000.0f ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (fc)) + " Hz";
                        V = std::abs (c) < 0.002f ? pushdj::L ("0  (aucun)", "0  (none)") : (c < 0 ? "LPF " : "HPF ") + hz;
                        break;
                    }
                    case 1: jogKnob(); break;
                    case 2: tempoKnob(); break;
                    default: fader (deck.fader, dn + "VOLUME"); break;
                }
                break;

            case 1:   // FILTRE / GAIN / TONALITÉ : même ordre pour A (1-3) et B (5-7) ; 4 = NIVEAU FX, 8 = COLOR FX
                if (index % 4 == 0)
                {
                    bip (deck.filter, -1.0f, 1.0f, 0.012f, dn + pushdj::L ("FILTRE", "FILTER"));
                    const float f = deck.filter.load();
                    V = std::abs (f) < 0.01f ? juce::String ("--") : (f < 0 ? "LPF " : "HPF ") + juce::String (juce::roundToInt (std::abs (f) * 100));
                }
                else if (index % 4 == 1)
                {
                    bip (deck.trim, -12.0f, 12.0f, 0.15f, dn + "GAIN");
                    V = fmtDb (deck.trim.load()) + (std::abs (deck.autoGain.load()) > 0.05f ? " (auto " + juce::String (deck.autoGain.load(), 1) + ")" : juce::String());
                }
                else if (index % 4 == 2)
                {
                    if (int s = stepped (deck.keyShift.load() == 0 ? 30 : 12)) deck.keyShift = juce::jlimit (-12, 12, deck.keyShift.load() + s);
                    L = dn + pushdj::L ("TONALITE", "KEY"); B = true;
                    N = (deck.keyShift.load() + 12) / 24.0f;
                    const int ek = deck.effectiveKey (bpm);
                    V = (ek >= 0 ? Keys::camelot (ek) + " " : juce::String()) + "(" + (deck.keyShift.load() > 0 ? "+" : "") + juce::String (deck.keyShift.load()) + ")";
                }
                else if (index == 7)
                {
                    const int n = (int) ColorFxType::NumTypes;
                    if (int s = stepped (12)) dj.colorFx = ((dj.colorFx.load() + s) % n + n) % n;
                    L = "COLOR FX"; V = colorFxName ((ColorFxType) dj.colorFx.load()); N = dj.colorFx.load() / (float) (n - 1);
                }
                else
                {
                    // NIVEAU FX : dosage du Beat FX (dry / wet) directement à côté des filtres
                    fader (dj.fxLevel, pushdj::L ("NIVEAU FX", "FX LEVEL"), 0.5f);
                    V << (dj.fxOn.load() ? "  ON" : "  (OFF)");
                }
                break;

            case 2:   // SAMPLES : les boucles / samples du DAW (onglet SAMPLER & BOUCLES) et les réglages de mix qui vont avec
                switch (index)
                {
                    case 0:
                    {
                        // volume du bus DAW = boucles, pads one-shot, patterns (cran à 80 %)
                        auto& m = *project.inserts[0];
                        if (delta) m.volume = detent (slot, m.volume, juce::jlimit (0.0f, 1.0f, m.volume + fine (delta) * (shift ? 0.002f : 0.008f)), 0.8f);
                        L = "SAMPLES VOL"; N = m.volume; V = juce::String (juce::roundToInt (N * 100)) + " %";
                        if (! dj.dawOnMaster.load()) V << pushdj::L (" (pas en salle)", " (not on main)");
                        break;
                    }
                    case 1:
                    {
                        if (int s = stepped (12)) dj.dawOnMaster = s > 0;
                        L = pushdj::L ("SAMPLES SALLE", "SAMPLES MAIN"); V = dj.dawOnMaster.load() ? juce::String ("ON") : pushdj::L ("OFF (casque)", "OFF (phones)"); N = dj.dawOnMaster.load() ? 1.0f : 0.0f;
                        break;
                    }
                    case 2:
                    {
                        if (int s = stepped (12)) dj.dawPfl = s > 0;
                        L = pushdj::L ("SAMPLES CASQUE", "SAMPLES PHONES"); V = dj.dawPfl.load() ? "ON" : "OFF"; N = dj.dawPfl.load() ? 1.0f : 0.0f;
                        break;
                    }
                    case 3:
                    {
                        if (int s = stepped (12)) dj.dawCrossfaderSide = juce::jlimit (0, 2, dj.dawCrossfaderSide.load() + s);
                        const char* sd[] = { "THRU", Lc ("COTE A", "SIDE A"), Lc ("COTE B", "SIDE B") };
                        L = "SAMPLES X-FADER"; V = sd[dj.dawCrossfaderSide.load()]; N = dj.dawCrossfaderSide.load() / 2.0f;
                        break;
                    }
                    case 4:
                    {
                        // FILTRE MASTER (tout ce que la salle entend) : montées / retombées
                        bip (dj.mFilter, -1.0f, 1.0f, 0.008f, pushdj::L ("FILTRE MASTER", "MASTER FILTER"));
                        const float fv = dj.mFilter.load();
                        V = ! dj.mFilterOn.load() ? juce::String ("OFF") : std::abs (fv) < 0.01f ? pushdj::L ("0  (aucun)", "0  (none)")
                                 : (fv < 0 ? "LPF " : "HPF ") + juce::String (juce::roundToInt (std::abs (fv) * 100));
                        break;
                    }
                    case 5:
                        if (delta) dj.headphoneMix = juce::jlimit (0.0f, 1.0f, dj.headphoneMix.load() + fine (delta) * 0.01f);
                        L = pushdj::L ("CASQUE CUE/MST", "PHONES CUE/MST"); N = dj.headphoneMix.load();
                        V = N < 0.02f ? juce::String ("CUE") : N > 0.98f ? juce::String ("MASTER") : juce::String (juce::roundToInt (N * 100)) + "% MST";
                        break;
                    case 6: fader (dj.headphoneLevel, pushdj::L ("CASQUE VOL", "PHONES VOL"), 0.8f); break;
                    default:
                    {
                        // BPM du set : les boucles suivent le deck MASTER (rappel, et réglage si aucun deck n'est MASTER)
                        const int m = dj.masterDeck.load();
                        if (delta && (m < 0 || ! dj.dawFollowsMaster.load()))
                            project.bpm = juce::jlimit (40.0, 240.0, project.bpm.load() + fine (delta) * (shift ? 0.01 : 0.1));
                        L = pushdj::L ("TEMPO BOUCLES", "LOOPS TEMPO");
                        V = juce::String (project.bpm.load(), 1) + (m >= 0 && dj.dawFollowsMaster.load() ? juce::String (" = ") + (m == 0 ? "A" : "B") : pushdj::L (" (libre)", " (free)"));
                        N = (float) juce::jlimit (0.0, 1.0, (project.bpm.load() - 60.0) / 140.0);
                        break;
                    }
                }
                break;

            case 3:   // FX : effet, temps, niveau, cible ; COLOR FX de chaque deck
                switch (index)
                {
                    case 0:
                    {
                        const int n = (int) BeatFxType::NumTypes;
                        if (int s = stepped (12)) dj.fxType = ((dj.fxType.load() + s) % n + n) % n;
                        L = "BEAT FX"; V = beatFxName ((BeatFxType) dj.fxType.load()) + (dj.fxOn ? " ON" : ""); N = dj.fxType.load() / (float) (n - 1);
                        break;
                    }
                    case 1:
                        if (int s = stepped (12)) dj.fxBeatIndex = juce::jlimit (0, DJEngine::numFxBeats - 1, dj.fxBeatIndex.load() + s);
                        L = pushdj::L ("TEMPS", "BEATS"); V = juce::String (DJEngine::fxBeats[dj.fxBeatIndex.load()], 3); N = dj.fxBeatIndex.load() / (float) (DJEngine::numFxBeats - 1);
                        break;
                    case 2: fader (dj.fxLevel, pushdj::L ("NIVEAU FX", "FX LEVEL"), 0.5f); break;
                    case 3:
                    {
                        static const int order[] = { 0, 1, 3, 2 };           // A, B, A+B, MASTER
                        int oi = 0;
                        for (int k = 0; k < 4; ++k) if (order[k] == dj.fxTarget.load()) oi = k;
                        if (int s = stepped (12)) dj.fxTarget = order[juce::jlimit (0, 3, oi + s)];
                        L = pushdj::L ("FX SUR", "FX TARGET"); V = DJEngine::fxTargetName (dj.fxTarget.load()); N = oi / 3.0f;
                        break;
                    }
                    case 4:
                    {
                        const int n = (int) ColorFxType::NumTypes;
                        if (int s = stepped (12)) dj.colorFx = ((dj.colorFx.load() + s) % n + n) % n;
                        L = "COLOR FX"; V = colorFxName ((ColorFxType) dj.colorFx.load()); N = dj.colorFx.load() / (float) (n - 1);
                        break;
                    }
                    case 5: case 6:
                    {
                        auto& dk = dj.deck (index == 5 ? 0 : 1);
                        bip (dk.filter, -1.0f, 1.0f, 0.012f, juce::String (index == 5 ? "A " : "B ") + "COLOR");
                        const float f = dk.filter.load();
                        V = std::abs (f) < 0.01f ? juce::String ("--") : (f < 0 ? "- " : "+ ") + juce::String (juce::roundToInt (std::abs (f) * 100));
                        break;
                    }
                    case 7:
                        if (delta) djOnEncoder (9, delta);
                        L = pushdj::L ("BPM DU SET", "SET BPM"); V = juce::String (project.bpm.load(), 2); N = 0.5f;
                        break;
                    default: break;
                }
                break;

            case 4:   // MIXER : même ordre pour A et B : LOW  MID  HIGH  VOLUME ; 2e appui = SORTIES
                if (! djOutputs)
                {
                    switch (index % 4)
                    {
                        case 0: eq (deck.eqLow, dn + "LOW", &deck.killLow); break;
                        case 1: eq (deck.eqMid, dn + "MID", &deck.killMid); break;
                        case 2: eq (deck.eqHi, dn + "HIGH", &deck.killHi); break;
                        default: fader (deck.fader, dn + "VOLUME"); break;
                    }
                    break;
                }
                // SORTIES : qui part au casque, qui part aux enceintes
                switch (index)
                {
                    case 0:
                        if (delta) dj.headphoneMix = juce::jlimit (0.0f, 1.0f, dj.headphoneMix.load() + fine (delta) * 0.01f);
                        L = pushdj::L ("CASQUE CUE/MST", "PHONES CUE/MST"); N = dj.headphoneMix.load();
                        V = N < 0.02f ? juce::String ("CUE") : N > 0.98f ? juce::String ("MASTER") : juce::String (juce::roundToInt (N * 100)) + "% MST";
                        break;
                    case 1: fader (dj.headphoneLevel, pushdj::L ("CASQUE VOL", "PHONES VOL"), 0.8f); break;
                    case 2:
                    {
                        auto& m = *project.inserts[0];
                        if (delta) m.volume = detent (slot, m.volume, juce::jlimit (0.0f, 1.0f, m.volume + fine (delta) * 0.006f), 0.8f);
                        L = "DAW VOLUME"; N = m.volume; V = juce::String (juce::roundToInt (N * 100)) + " %";
                        break;
                    }
                    case 3:
                    {
                        if (int s = stepped (12)) dj.dawCrossfaderSide = juce::jlimit (0, 2, dj.dawCrossfaderSide.load() + s);
                        const char* sd[] = { "THRU", Lc ("COTE A", "SIDE A"), Lc ("COTE B", "SIDE B") };
                        L = "DAW X-FADER"; V = sd[dj.dawCrossfaderSide.load()]; N = dj.dawCrossfaderSide.load() / 2.0f;
                        break;
                    }
                    case 4: fader (dj.aux.fader, "OP-1 VOLUME", 0.8f); break;
                    case 5:
                    {
                        if (int s = stepped (12)) studio.engine.cueOutPair = juce::jlimit (-2, 3, studio.engine.cueOutPair.load() + s);
                        L = pushdj::L ("SORTIE CASQUE", "PHONES OUT"); V = AudioEngine::cueOutName (studio.engine.cueOutPair.load()); N = (studio.engine.cueOutPair.load() + 2) / 5.0f;
                        break;
                    }
                    case 6:
                        if (delta) dj.crossfader = detent (slot, dj.crossfader.load(), juce::jlimit (-1.0f, 1.0f, dj.crossfader.load() + fine (delta) * 0.015f), 0.0f);
                        L = "CROSSFADER"; B = true; N = (dj.crossfader.load() + 1.0f) * 0.5f;
                        V = std::abs (dj.crossfader.load()) < 0.02f ? pushdj::L ("CENTRE", "CENTER") : dj.crossfader.load() < 0 ? pushdj::L ("vers A", "to A") : pushdj::L ("vers B", "to B");
                        break;
                    case 7:
                    {
                        // DÉCALAGE CASQUE : retarde le casque pour qu'il reste calé sur une enceinte Bluetooth (en retard)
                        auto& cd = studio.engine.cueDelayMs;
                        if (delta) cd = juce::jlimit (0.0f, 400.0f, cd.load() + fine (delta) * (shift ? 1.0f : 5.0f));
                        L = pushdj::L ("DECALAGE CASQUE", "PHONES DELAY"); V = cd.load() < 0.5f ? juce::String ("0 ms") : juce::String (juce::roundToInt (cd.load())) + " ms";
                        N = cd.load() / 400.0f;
                        break;
                    }
                    default: break;
                }
                break;

            case 9:   // OP-1 / ENTRÉE LIGNE (SHIFT + SORTIES)
            {
                auto& aux = dj.aux;
                switch (index)
                {
                    case 0:
                    {
                        int st = ! aux.enabled ? 0 : aux.pfl ? 2 : 1;
                        if (int s = stepped (12)) { st = juce::jlimit (0, 2, st + s); aux.enabled = st > 0; aux.pfl = st == 2; }
                        const char* nm[] = { "OFF", "ON", Lc ("ON + CASQUE", "ON + PHONES") };
                        L = pushdj::L ("ENTREE", "INPUT"); V = nm[st]; N = st / 2.0f;
                        break;
                    }
                    case 1:
                        if (int s = stepped (12)) aux.inputPair = juce::jlimit (0, 7, aux.inputPair.load() + s);
                        L = pushdj::L ("ENTREES", "INPUTS"); V = juce::String (aux.inputPair.load() * 2 + 1) + "/" + juce::String (aux.inputPair.load() * 2 + 2); N = aux.inputPair.load() / 7.0f;
                        break;
                    case 2:
                        if (delta) aux.gain = detent (slot, aux.gain.load(), juce::jlimit (0.0f, 4.0f, aux.gain.load() * std::pow (1.01f, (float) delta)), 1.0f);   // cran à 0 dB
                        L = "GAIN"; V = fmtDb (juce::Decibels::gainToDecibels (aux.gain.load())); N = aux.gain.load() / 4.0f;
                        break;
                    case 3:
                        bip (aux.filter, -1.0f, 1.0f, 0.012f, pushdj::L ("FILTRE", "FILTER"));
                        V = std::abs (aux.filter.load()) < 0.01f ? juce::String ("--") : (aux.filter.load() < 0 ? "LPF " : "HPF ") + juce::String (juce::roundToInt (std::abs (aux.filter.load()) * 100));
                        break;
                    case 4: fader (aux.fader, "VOLUME", 0.8f); break;
                    case 5:
                    {
                        if (int s = stepped (12)) aux.side = juce::jlimit (0, 2, aux.side.load() + s);
                        const char* sd[] = { "THRU", Lc ("COTE A", "SIDE A"), Lc ("COTE B", "SIDE B") };
                        L = "X-FADER"; V = sd[aux.side.load()]; N = aux.side.load() / 2.0f;
                        break;
                    }
                    case 6:
                        if (delta) studio.engine.inputLatencyMs = juce::jlimit (0.0f, 250.0f, studio.engine.inputLatencyMs.load() + fine (delta) * 0.5f);
                        L = pushdj::L ("LATENCE CAPT.", "REC LATENCY"); V = juce::String (studio.engine.inputLatencyMs.load(), 1) + " ms"; N = studio.engine.inputLatencyMs.load() / 250.0f;
                        break;
                    case 7:
                        if (int s = stepped (12)) studio.midiClockOn = s > 0;
                        L = pushdj::L ("HORLOGE MIDI", "MIDI CLOCK");
                        V = ! studio.midiClockOn ? juce::String ("OFF") : studio.midiClockRunning() ? juce::String ("PLAY") : juce::String ("ON");
                        N = studio.midiClockOn ? 1.0f : 0.0f;
                        break;
                    default: break;
                }
                break;
            }

            case 5:   // LOOP : longueur, déplacement, début et fin ; même ordre pour A et B
            {
                const int k = index % 4;
                const bool active = deck.loopActive.load() && deck.loopBeats() > 0;
                if (k == 0)
                {
                    if (int s = stepped (10))
                    {
                        const double base = active ? deck.loopBeats() : 4.0;
                        deck.setLoopBeats (active ? base * std::pow (2.0, s) : base);
                    }
                    L = dn + pushdj::L ("LONGUEUR", "LENGTH"); V = active ? fmtBeats (deck.loopBeats()) : pushdj::L ("OFF (tourner)", "OFF (turn)");
                    N = active ? (float) ((std::log2 (deck.loopBeats()) + 5.0) / 14.0) : 0.0f;
                }
                else if (k == 1)
                {
                    if (int s = stepped (10)) deck.moveLoop (s * (shift ? 0.25 : 1.0));
                    L = dn + pushdj::L ("DEPLACER", "MOVE"); V = active ? "< " + fmtTimeMs (deck.loopStart.load()) + " >" : juce::String ("--"); N = 0.5f; B = true;
                }
                else if (k == 2)
                {
                    if (int s = stepped (6)) deck.moveLoopIn (s * (shift ? 0.25 : 1.0));    // toujours sur la grille
                    L = dn + "IN"; V = deck.loopStart.load() >= 0 ? fmtTimeMs (deck.loopStart.load()) : juce::String ("--"); N = 0.5f; B = true;
                }
                else
                {
                    if (int s = stepped (6)) deck.moveLoopOut (s * (shift ? 0.25 : 1.0));
                    L = dn + "OUT"; V = active ? fmtTimeMs (deck.loopEnd.load()) : juce::String ("--"); N = 0.5f; B = true;
                }
                break;
            }

            case 8:   // GRILLE (comme le mode GRID de Rekordbox) : SHIFT + bouton LOOP
            {
                const int k = index % 4;
                auto t = deck.getTrack();
                if (k == 0)
                {
                    if (delta && t != nullptr) deck.gridNudge (fine (delta) * (shift ? 0.0005 : 0.002));
                    L = dn + pushdj::L ("GRILLE", "GRID"); V = t != nullptr ? juce::String (t->firstBeat * 1000.0, 1) + " ms" : "--"; N = 0.5f; B = true;
                }
                else if (k == 1)
                {
                    if (delta && t != nullptr) deck.gridSetBpm (t->bpm + fine (delta) * (shift ? 0.001 : 0.01));
                    L = dn + pushdj::L ("BPM GRILLE", "GRID BPM"); V = t != nullptr ? juce::String (t->bpm, 3) : "--"; N = 0.5f; B = true;
                }
                else if (k == 2)
                {
                    if (int s = stepped (12)) deck.jumpMultiplier = juce::jlimit (1, 16, s > 0 ? deck.jumpMultiplier.load() * 2 : deck.jumpMultiplier.load() / 2);
                    L = dn + pushdj::L ("SAUT x", "JUMP x"); V = juce::String (deck.jumpMultiplier.load()); N = std::log2 ((float) deck.jumpMultiplier.load()) / 4.0f;
                }
                else
                {
                    if (int s = stepped (12)) deck.quantize = s > 0;
                    L = dn + "QUANTIZE"; V = deck.quantize ? "ON" : "OFF"; N = deck.quantize ? 1.0f : 0.0f;
                }
                break;
            }

            case 10:  // EQ DECKS : même ordre pour A (1-4) et B (5-8)
            case 11:  // EQ MASTER : 1-4
            {
                const bool master = page == 11;
                if (master && index >= 4) break;
                auto& lo = master ? dj.mEqLow : deck.eqLow;
                auto& mi = master ? dj.mEqMid : deck.eqMid;
                auto& hi = master ? dj.mEqHi : deck.eqHi;
                const juce::String n = master ? "MASTER " : dn;
                switch (index % 4)
                {
                    case 0: eq (lo, n + "LOW", master ? &dj.mKillLow : &deck.killLow); break;
                    case 1: eq (mi, n + "MID", master ? &dj.mKillMid : &deck.killMid); break;
                    case 2: eq (hi, n + "HIGH", master ? &dj.mKillHi : &deck.killHi); break;
                    default:
                    {
                        auto& f = master ? dj.mFilter : deck.filter;
                        bip (f, -1.0f, 1.0f, 0.008f, n + pushdj::L ("FILTRE", "FILTER"));
                        const bool on = master ? dj.mFilterOn.load() : deck.filterOn.load();
                        const float fv = f.load();
                        V = ! on ? juce::String ("OFF") : std::abs (fv) < 0.01f ? juce::String ("--")
                                 : (fv < 0 ? "LPF " : "HPF ") + juce::String (juce::roundToInt (std::abs (fv) * 100));
                        break;
                    }
                }
                break;
            }

            case 12:  // JOG : les deux disques ; même ordre pour A (1-4) et B (5-8)
            {
                auto t = deck.getTrack();
                const double len = t != nullptr ? t->lengthSeconds() : 0.0;
                switch (index % 4)
                {
                    case 0: jogKnob(); break;   // disque (même réglage que le JOG de la page MIXER)
                    case 1:
                        if (delta) deck.jogSearch (delta * (shift ? 1 : 4));
                        L = dn + pushdj::L ("RECHERCHE", "SEARCH"); V = fmtTime (deck.positionSeconds()) + " >>";
                        N = len > 0 ? (float) (deck.positionSeconds() / len) : 0.0f;
                        break;
                    case 2:
                    {
                        // POSITION : se placer n'importe où dans le morceau (1 % par cran, SHIFT = 0.1 %)
                        if (int s = stepped (shift ? 2 : 4); s != 0 && len > 0)
                            deck.seekSeconds (juce::jlimit (0.0, len - 0.05, deck.positionSeconds() + s * len * (shift ? 0.001 : 0.01)));
                        L = dn + "POSITION";
                        V = len > 0 ? juce::String (juce::roundToInt (100.0 * deck.positionSeconds() / len)) + " %  " + fmtTime (deck.positionSeconds()) : juce::String ("--");
                        N = len > 0 ? (float) (deck.positionSeconds() / len) : 0.0f;
                        break;
                    }
                    default:
                    {
                        // SAUT : par temps sur la grille (x multiplicateur de saut)
                        if (int s = stepped (10)) deck.beatJump (s * (shift ? 4.0 : 1.0) * deck.jumpMultiplier.load());
                        L = dn + pushdj::L ("SAUT", "JUMP"); V = juce::String (deck.jumpMultiplier.load() * (shift ? 4 : 1)) + pushdj::L (" temps", " beats"); N = 0.5f; B = true;
                        break;
                    }
                }
                break;
            }

            case 6:   // BIBLIO
            {
                const auto cur = lib.entry (lib.cursor.load());
                switch (index)
                {
                    case 0:
                        if (int s = stepped (shift ? 2 : 6)) lib.moveCursor (s);
                        L = pushdj::L ("DEFILER", "SCROLL"); V = juce::String (lib.cursor.load() + 1) + "/" + juce::String (lib.size());
                        N = lib.size() > 1 ? lib.cursor.load() / (float) (lib.size() - 1) : 0.0f;
                        break;
                    case 1:
                    {
                        const auto src = lib.getSources();
                        int idx = 0;
                        for (int k = 0; k < (int) src.size(); ++k) if (src[(size_t) k] == lib.getSource()) idx = k;
                        if (int s = stepped (14)) { idx = juce::jlimit (0, (int) src.size() - 1, idx + s); lib.setSource (src[(size_t) idx]); }
                        L = "SOURCE"; V = lib.getSource().name; N = src.size() > 1 ? idx / (float) (src.size() - 1) : 0.0f;
                        break;
                    }
                    case 2:
                    {
                        static const int cols[] = { Library::colTitle, Library::colArtist, Library::colBpm, Library::colKey, Library::colEnergy,
                                                    Library::colRating, Library::colAdded, Library::colPlays, Library::colMatch };
                        const char* nm[] = { Lc ("TITRE", "TITLE"), Lc ("ARTISTE", "ARTIST"), "BPM", Lc ("TONALITE", "KEY"), Lc ("ENERGIE", "ENERGY"), Lc ("NOTE", "RATING"), Lc ("AJOUT", "ADDED"), Lc ("LECTURES", "PLAYS"), Lc ("AFFINITE", "MATCH") };
                        // 18 crans : chaque colonne en croissant puis en décroissant (BPM ↑, BPM ↓, TONALITE ↑…)
                        int ci = 0;
                        for (int k = 0; k < 9; ++k) if (cols[k] == lib.getSortColumn()) ci = k;
                        int pos = ci * 2 + (lib.getSortForwards() ? 0 : 1);
                        if (int s = stepped (10))
                        {
                            pos = juce::jlimit (0, 17, pos + s);
                            ci = pos / 2;
                            lib.sortBy (cols[ci], pos % 2 == 0);
                        }
                        const bool fwd = pos % 2 == 0;
                        L = pushdj::L ("TRI", "SORT"); V = juce::String (nm[ci]) + (fwd ? " ^" : " v"); N = pos / 17.0f;
                        if (lib.getSortColumn() < 0) V = pushdj::L ("ORDRE PLAYLIST", "PLAYLIST ORDER");
                        break;
                    }
                    case 3:
                        if (int s = stepped (14); s != 0 && cur.file.existsAsFile()) lib.setRating (cur.file, cur.rating + s);
                        L = pushdj::L ("NOTE", "RATING"); V = juce::String::repeatedString ("*", cur.rating) + juce::String::repeatedString (".", 5 - cur.rating); N = cur.rating / 5.0f;
                        break;
                    case 4:
                        if (int s = stepped (14); s != 0 && cur.file.existsAsFile()) lib.setColour (cur.file, juce::jlimit (0, 8, cur.colour + s));
                        L = pushdj::L ("COULEUR", "COLOR"); V = tagColourName (cur.colour); N = cur.colour / 8.0f;
                        break;
                    case 5:
                        if (int s = stepped (14)) lib.setColourFilter (juce::jlimit (0, 8, lib.colourFilter() + s));
                        L = pushdj::L ("FILTRE COUL.", "COLOR FILTER"); V = lib.colourFilter() == 0 ? pushdj::L ("TOUTES", "ALL") : tagColourName (lib.colourFilter()); N = lib.colourFilter() / 8.0f;
                        break;
                    case 6:
                        if (delta) lib.bpmRange = juce::jlimit (1.0f, 20.0f, lib.bpmRange + fine (delta) * 0.1f);
                        L = pushdj::L ("PLAGE BPM", "BPM RANGE"); V = "+/-" + juce::String (lib.bpmRange, 1) + " %"; N = lib.bpmRange / 20.0f;
                        if (delta && lib.bpmFilter()) lib.setBpmFilter (true);
                        break;
                    case 7:
                    {
                        // ECOUTE : avance / recule dans l'aperçu au casque (par 1 % ; SHIFT = fin)
                        const float pr = studio.engine.previewProgress.load();
                        if (delta && pr >= 0.0f) studio.engine.previewSeek = juce::jlimit (0.0, 0.999, (double) pr + fine (delta) * (shift ? 0.002 : 0.01));
                        L = pushdj::L ("ECOUTE", "PREVIEW");
                        if (pr >= 0.0f) { V = fmtTime (studio.engine.previewSeconds.load()) + "  " + juce::String (juce::roundToInt (pr * 100)) + "%"; N = pr; }
                        else { V = lib.pendingAnalysis.load() > 0 ? juce::String (lib.pendingAnalysis.load()) + pushdj::L (" a analyser", " to analyze") : pushdj::L ("(ECOUTER)", "(PREVIEW)"); N = 0.0f; }
                        break;
                    }
                    default: break;
                }
                break;
            }

            case 7:   // RÉGLAGES
            {
                auto toggle = [&] (bool cur, std::function<void (bool)> set, const juce::String& name)
                {
                    if (int s = stepped (12)) { cur = s > 0; set (cur); }
                    L = name; V = cur ? "ON" : "OFF"; N = cur ? 1.0f : 0.0f;
                };
                switch (index)
                {
                    case 0: toggle (dj.autoGainOn.load(), [&] (bool v)
                            {
                                dj.autoGainOn = v;
                                for (int d = 0; d < 2; ++d) if (auto t = dj.deck (d).getTrack()) dj.deck (d).autoGain = v ? t->autoGainDb() : 0.0f;
                            }, "AUTO-GAIN"); break;
                    case 1: toggle (dj.limiterOn.load(), [&] (bool v) { dj.limiterOn = v; }, pushdj::L ("LIMITEUR", "LIMITER"));
                            if (dj.limiterOn && dj.limiterReduction.load() > 0.1f) V = "-" + juce::String (dj.limiterReduction.load(), 1) + " dB";
                            break;
                    case 2: toggle (dj.dawFollowsMaster.load(), [&] (bool v) { dj.dawFollowsMaster = v; }, pushdj::L ("DAW SUIT MASTER", "DAW FOLLOWS MST")); break;
                    case 3: toggle (studio.autoHotCues, [&] (bool v) { studio.autoHotCues = v; }, pushdj::L ("HOT CUES AUTO", "AUTO HOT CUES")); break;
                    case 4: toggle (dj.deckA.keyLock.load(), [&] (bool v) { dj.deckA.keyLock = v; }, "A MASTER TEMPO"); break;
                    case 5: toggle (dj.deckB.keyLock.load(), [&] (bool v) { dj.deckB.keyLock = v; }, "B MASTER TEMPO"); break;
                    case 6:
                        if (shift) { toggle (studio.engine.metronome.load(), [&] (bool v) { studio.engine.metronome = v; }, "METRONOME"); break; }
                        {
                            // SEUIL PADS : force de frappe minimale (vélocité 1-127) pour qu'un pad déclenche ; SHIFT = METRONOME
                            if (int s = stepped (3)) studio.padThreshold = juce::jlimit (1, 127, studio.padThreshold.load() + s);
                            const int th = studio.padThreshold.load(), lv = lastPadVelocity.load();
                            L = pushdj::L ("SEUIL PADS", "PAD THRESHOLD"); V = juce::String (th) + (lv > 0 ? pushdj::L ("  (frappe ", "  (hit ") + juce::String (lv) + ")" : juce::String());
                            N = th / 127.0f;
                        }
                        break;
                    case 7:
                    {
                        if (int s = stepped (12)) studio.engine.cueOutPair = juce::jlimit (-2, 3, studio.engine.cueOutPair.load() + s);
                        const int cp = studio.engine.cueOutPair.load();
                        L = pushdj::L ("SORTIE CASQUE", "PHONES OUT"); V = AudioEngine::cueOutName (cp);
                        N = (cp + 2) / 5.0f;
                        break;
                    }
                    default: break;
                }
                break;
            }
            default: break;
        }
        if (label) *label = L;
        if (value) *value = V;
        if (norm) *norm = juce::jlimit (0.0f, 1.0f, N);
        if (bipolar) *bipolar = B;
    }

    //==============================================================================
    // LEDS
    //==============================================================================
    void Push2Controller::djLeds()
    {
        auto& dj = studio.dj;
        const bool blink = (juce::Time::getMillisecondCounter() / 300) % 2 == 0;
        {
            // raccourcis de pages : allumé = page ouverte
            const bool djs = screen == Screen::DJ;
            auto nav = [&] (int cc, bool on) { setCcLed (cc, on ? WON : WDIM); };
            nav (Mix, djs && djPage == 4); nav (Device, djs && (djPage == 10 || djPage == 11)); nav (Clip, djs && djPage == 12);
            nav (Browse, djs && djPage == 6); nav (Scale, djs && djPage == 1); nav (Accent, djs && djPage == 3);
            nav (Master, djs && (djPage == 4 || djPage == 9)); nav (Repeat, djs && (djPage == 5 || djPage == 8));
            nav (Setup, djs && djPage == 7); nav (AddTrack, true); nav (New, true);
            // deck réglé par le touch strip / l'encodeur TEMPO (touché en dernier)
            const int td = studio.tempoDeck.load();
            setCcLed (Mute, td == 0 ? WON : WDIM);
            setCcLed (Solo, td == 1 ? WON : WDIM);
            // touch strip : affiche la position du tempo de ce deck (milieu = BPM d'origine, haut = plus rapide)
            auto& sd = dj.deck (td);
            const float sp = juce::jlimit (-1.0f, 1.0f, (float) ((sd.tempoFactor (project.bpm.load()) - 1.0) / std::max (0.01f, sd.tempoRange.load())));
            const int lv = juce::roundToInt ((sp + 1.0f) * 0.5f * 16383.0f);
            if ((out != nullptr || ledDryRun) && std::abs (lv - stripSent.load()) > 60)
            {
                stripSent = lv;
                if (ledDryRun) ++ledMsgs;
                else out->sendMessageNow (juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, lv)));
            }
        }
        if (liveMode.load()) liveLeds();          // pads LIVE (Push2Live.cpp)
        else for (int pad = 0; pad < 64; ++pad)
        {
            const int r = padRowTop (pad), c = padCol (pad);
            const int di = c < 4 ? 0 : 1, k = c % 4;
            auto& deck = dj.deck (di);
            const bool has = deck.hasTrack();
            const auto dc = di == 0 ? colA : colB;
            int col = BLACK, anim = 0;
            if (screen == Screen::Setup) { setPadLed (pad, BLACK); continue; }
            switch (r)
            {
                case 0: case 1:
                {
                    const int mode = deck.padMode.load(), p = r * 4 + k;
                    if (! has && mode != (int) pushdj::PadMode::Sampler) { col = BLACK; break; }
                    const auto pc = studio.padColour (di, mode, p);
                    if (pc.isTransparent()) col = mode == (int) pushdj::PadMode::HotCue ? VDARK : BLACK;
                    else col = colourIndex (pc, studio.padActive (di, mode, p) ? 0 : (mode == (int) pushdj::PadMode::HotCue ? 0 : 1));
                    if (studio.padActive (di, mode, p)) { col = WHITE; anim = 0; }
                    break;
                }
                case 2:
                {
                    const int mode = deck.padMode.load();
                    const bool on = mode == modePrimary[k] || mode == modeSecondary[k];
                    col = colourIndex (juce::Colour (modeColours[k]), on ? 0 : 2);
                    if (on && mode == modeSecondary[k]) anim = PULSE_4TH;
                    break;
                }
                case 3:
                    if (! has) break;
                {
                    // LOOP IN | LOOP OUT | LOOP OFF | BOUCLE 4
                    const bool act = deck.loopActive.load();
                    const bool exists = deck.loopStart.load() >= 0 && deck.loopEnd.load() > deck.loopStart.load();
                    if (k == 0) col = act ? GREEN : GREEN_DIM;
                    else if (k == 1) { col = act ? GREEN : GREEN_DIM; if (loopInPending[(size_t) di] && ! act) { col = GREEN; anim = BLINK_8TH; } }
                    else if (k == 2) col = act ? RED : (exists ? RED_DIM : DGRAY);
                    else col = colourIndex (juce::Colour (0xffe0a020), act && std::abs (deck.loopBeats() - 4.0) < 0.01 ? 0 : 1);
                    if (k < 2 && loopAdjust[(size_t) di] == k + 1) { col = WHITE; anim = BLINK_8TH; }   // réglage aux flèches
                }
                    break;
                case 4:
                    if (k == 0) col = deck.slip ? ORANGE : DGRAY;
                    else if (k == 1) col = deck.keyLock ? BLUE : DGRAY;
                    else if (k == 2) col = deck.keyShift.load() != 0 ? GREEN : DGRAY;
                    else col = deck.isMaster ? colourIndex (dc, 0) : DGRAY;
                    break;
                case 5:
                    if (k == 0) col = ! has ? DGRAY : ORANGE;
                    else if (k == 1) { col = deck.playing ? GREEN : (has ? GREEN_DIM : DGRAY); if (has && ! deck.playing && blink) col = GREEN; }
                    else if (k == 2) col = deck.syncOn ? colourIndex (dc, 0) : DGRAY;
                    else col = deck.pfl ? YELLOW : DGRAY;
                    break;
                default:
                {
                    if (stemPadRow (r, c))
                        col = deck.stemOn[(size_t) k].load() ? colourIndex (live::stemColour (k), 0) : RED_DIM;   // couleur du stem, rouge sombre = coupé
                    else if (layoutAlt)
                    {
                        auto* sel = project.selected();
                        col = sel != nullptr ? colourIndex (sel->colour, (7 - r) * 8 + c < 16 ? 1 : 2) : BLACK;
                        if (sel != nullptr && c == 0) col = colourIndex (sel->colour, 0);
                    }
                    else
                    {
                        const int idx = (r - 6) * 8 + c;
                        if (juce::isPositiveAndBelow (idx, (int) project.channels.size()))
                            col = idx == project.selectedChannel ? WHITE : colourIndex (project.channels[(size_t) idx]->colour, 1);
                    }
                    break;
                }
            }
            setPadLed (pad, col, anim);
        }

        if (screen == Screen::DJ)
        {
            auto& lib = *studio.library;
            for (int i = 0; i < 8; ++i)
            {
                setCcLed (UpperRow + i, i == (djPage == 8 ? 5 : djPage == 9 ? 4 : djPage) ? WHITE : DGRAY);
                int lower = LGRAY;
                // A / B CASQUE : jaune = au casque (clignote = casque SEUL, hors salle)
                auto cueLed = [&] (int d) { auto& k = dj.deck (d);
                                            return k.pfl.load() ? (k.cueOnly.load() && ! blink ? WDIM : YELLOW) : colourIndex (d == 0 ? colA : colB, 1); };
                if (i == 0) lower = cueLed (0);
                if (i == 7) lower = cueLed (1);
                if (i == 2) lower = lib.harmonicFilter() || lib.keyShiftFilter() > 0 ? GREEN : DGRAY;
                if (i == 3) lower = lib.bpmFilter() ? GREEN : DGRAY;
                if (i == 1) lower = studio.engine.previewProgress.load() >= 0.0f ? YELLOW : LGRAY;
                if (i == 4) lower = studio.upNext.contains (lib.entry (lib.cursor.load()).file) ? WHITE : (studio.upNext.isEmpty() ? LGRAY : WDIM);
                if (i == 5) lower = colourIndex (studio.freeDeck() == 0 ? colA : colB, blink && ! studio.dj.deck (studio.freeDeck()).hasTrack() ? 0 : 1);
                if (djPage == 0)
                {
                    // PILOTAGE : A CASQUE, RESET A, COMPATIBLES, BPM +/- | B CASQUE, RESET B, DOUBLE, + A SUIVRE
                    auto filtersOn = [&] (int d) { auto& k = dj.deck (d); return std::abs (k.mixFilter.load()) > 0.01f || std::abs (k.filter.load()) > 0.01f || ! k.filterOn.load()
                                                                  || std::abs (k.eqLow.load()) > 0.05f || std::abs (k.eqMid.load()) > 0.05f || std::abs (k.eqHi.load()) > 0.05f
                                                                  || k.killLow.load() || k.killMid.load() || k.killHi.load(); };
                    if (i == 4) lower = cueLed (1);
                    if (i == 1 || i == 5) lower = filtersOn (i / 4) ? ORANGE : DGRAY;
                    if (i == 6) lower = LGRAY;
                    if (i == 7) lower = studio.upNext.contains (lib.entry (lib.cursor.load()).file) ? WHITE : (studio.upNext.isEmpty() ? LGRAY : WDIM);
                }
                if (djPage == 2)
                {
                    // SAMPLES : vert = joue, clignote = part / s'arrête à la mesure, vert pâle = prête, éteint = vide
                    const int st = studio.samplerLoopState (i);
                    lower = st == 2 ? GREEN : st == 3 ? (blink ? GREEN : DGRAY) : st == 1 ? GREEN_DIM : BLACK;
                }
                if (djPage == 3)
                {
                    static const int fxTg[] = { -9, -1, 0, 1, 3, 2, -9, -9 };
                    if (i == 1 || i == 6) lower = dj.fxOn ? RED : RED_DIM;
                    else if (i >= 2 && i <= 5) lower = fxTg[i] == dj.fxTarget.load() ? WHITE : DGRAY;
                }
                if (outputsPage())
                {
                    const bool on = i == 1 ? dj.dawPfl.load() : i == 2 ? dj.dawOnMaster.load() : i == 3 ? dj.aux.pfl.load()
                                  : i == 4 ? dj.aux.enabled.load() : i == 6 ? dj.headphoneMix.load() > 0.5f : false;
                    const bool salle = i == 2 || i == 4;
                    if (i >= 1 && i <= 6) lower = i == 5 ? LGRAY : on ? (salle ? GREEN : YELLOW) : DGRAY;
                }
                if (djPage == 5)
                {
                    static const int act[] = { 2, 4, 0, 1, 2, 4, 0, 1 };
                    const int d = i < 4 ? 0 : 1;
                    auto& dk = dj.deck (d);
                    const int a = act[i];
                    lower = colourIndex (d == 0 ? colA : colB, 1);
                    if (a == 2 && dk.loopActive.load()) lower = GREEN;
                    if ((a == 0 || a == 1) && loopAdjust[(size_t) d] == a + 1) lower = blink ? WHITE : DGRAY;
                }
                if (djPage == 10 || djPage == 11)
                {
                    // vert = bande ON, rouge = coupée
                    auto& dk = dj.deck (i / 4);
                    const bool master = djPage == 11;
                    if (master && i >= 4) lower = i == 7 ? WHITE : LGRAY;
                    else
                    {
                        const int k = i % 4;
                        const bool on = k == 0 ? ! (master ? dj.mKillLow : dk.killLow).load() : k == 1 ? ! (master ? dj.mKillMid : dk.killMid).load()
                                      : k == 2 ? ! (master ? dj.mKillHi : dk.killHi).load() : (master ? dj.mFilterOn : dk.filterOn).load();
                        lower = on ? GREEN : RED;
                    }
                }
                if (djPage == 12)
                {
                    auto& dk = dj.deck (i / 4);
                    const int k = i % 4;
                    lower = k == 0 ? cueLed (i / 4) : k == 1 ? ORANGE : k == 2 ? (dk.playing ? GREEN : GREEN_DIM) : (dk.vinylMode ? WHITE : DGRAY);
                }
                setCcLed (LowerRow + i, djPage == 13 ? liveLowerLed (i) : lower);
            }
        }
        // section BEAT FX (mode LIVE : stop des stems, casque, FX, tonalité)
        if (liveMode.load()) liveSceneLeds();
        else
        {
        setCcLed (Scene1 + 0, dj.fxOn ? RED : RED_DIM);
        setCcLed (Scene1 + 1, LGRAY); setCcLed (Scene1 + 2, LGRAY);
        setCcLed (Scene1 + 3, DGRAY); setCcLed (Scene1 + 4, DGRAY);
        setCcLed (Scene1 + 5, dj.fxTarget.load() == 0 ? colourIndex (colA, 0) : dj.fxTarget.load() == 1 ? colourIndex (colB, 0)
                              : dj.fxTarget.load() == 3 ? colourIndex (juce::Colour (0xffb070ff), 0) : WHITE);
        setCcLed (Scene1 + 6, colourIndex (juce::Colour::fromHSV (dj.colorFx.load() / 6.0f, 0.8f, 1.0f, 1.0f), 0));
        setCcLed (Scene1 + 7, dj.aux.enabled ? ORANGE : DGRAY);
        }
        setCcLed (Record, studio.isRecordingMix() ? RED : RED_DIM, studio.isRecordingMix() ? PULSE_4TH : 0);
        {
            // PLAY : vert fixe si un deck joue, clignote si un deck chargé attend d'être lancé
            const bool anyPlaying = dj.deckA.playing.load() || dj.deckB.playing.load();
            const bool waiting = (dj.deckA.hasTrack() && ! dj.deckA.playing.load()) || (dj.deckB.hasTrack() && ! dj.deckB.playing.load());
            setCcLed (Play, waiting && blink ? GREEN : (anyPlaying ? GREEN : GREEN_DIM));
        }
    }

    //==============================================================================
    // ÉCRAN
    //==============================================================================
    void Push2Controller::djRender (juce::Graphics& g)
    {
        auto& dj = studio.dj;
        auto& lib = *studio.library;
        const double bpm = project.bpm.load();

        // pages
        paintHeader (g, { djUpperLabel (0, djPageLabel (0)), djUpperLabel (1, djPageLabel (1)), djUpperLabel (2, djPageLabel (2)), djUpperLabel (3, djPageLabel (3)),
                          djUpperLabel (4, djPage == 9 ? juce::String (djPageLabel (9)) : outputsPage() ? L ("SORTIES", "OUTPUTS") : juce::String (djPageLabel (4))), djUpperLabel (5, djPage == 8 ? djPageLabel (8) : djPageLabel (5)),
                          djUpperLabel (6, djPageLabel (6)), djUpperLabel (7, djPageLabel (7)) }, 0, djPage == 8 ? 5 : djPage == 9 ? 4 : djPage >= 10 ? -1 : djPage);
        if (djPage >= 10)
        {
            // page ouverte par un bouton (DEVICE = EQ, CLIP = JOG) : son nom bien visible
            g.setColour (juce::Colours::white); g.fillRoundedRectangle (836.0f, 1.0f, 120.0f, 18.0f, 3.0f);
            g.setColour (juce::Colours::black); g.setFont (font (13.0f, true));
            g.drawFittedText (outputsPage() ? L ("SORTIES", "OUTPUTS") : juce::String (djPageLabel (djPage)), 836, 1, 120, 18, juce::Justification::centred, 1);
        }

        // encodeurs
        const bool split = djPage == 0 || djPage == 1 || (djPage == 4 && ! djOutputs) || djPage == 5 || djPage == 8 || djPage == 10 || djPage == 12;
        const bool routingPage = outputsPage();
        for (int i = 0; i < 8; ++i)
        {
            juce::String L, V; float N = 0; bool B = false;
            {
                int tp = djPage, ti = i;
                studio.push2Map.encoderTarget (djPage, i, tp, ti);      // réglage choisi dans l'éditeur
                djParam (tp, ti, 0, &L, &V, &N, &B);
            }
            if (L.isEmpty()) continue;
            const int x = i * 120 + 6;
            const auto acc = split ? (i < 4 ? colA : colB) : juce::Colour (0xffe8a33d);
            const bool touched = touchedEncoders[(size_t) i] != 0;
            g.setColour (touched ? juce::Colours::white : juce::Colour (0xff8a9099)); g.setFont (font (10.5f, touched));
            g.drawText (L, x, 22, 108, 12, juce::Justification::centredLeft);
            g.setColour (juce::Colours::white); g.setFont (font (13.0f, true));
            g.drawFittedText (V, x, 34, 108, 14, juce::Justification::centredLeft, 1);
            g.setColour (juce::Colour (0xff2a2e33)); g.fillRect (x, 50, 106, 3);
            g.setColour (acc);
            if (B) { const int cx = x + 53, px = x + (int) (N * 106); g.fillRect (std::min (cx, px), 50, std::max (2, std::abs (px - cx)), 3); }
            else g.fillRect (x, 50, (int) (N * 106), 3);
        }

        if (djPage == 13) { liveRender (g); return; }      // page LIVE (Push2Live.cpp)
        auto deckColour = [&] (int d) { return d == 0 ? colA : colB; };

        if (routingPage)
        {
            // ---- SORTIES : qui part aux enceintes (salle), qui part au casque ----
            auto* dev = studio.deviceManager.getCurrentAudioDevice();
            const bool hpOut = studio.hasHeadphoneOutput();
            g.setFont (font (11.0f, true));
            g.setColour (juce::Colour (0xff40e070));
            g.drawText (L ("ENCEINTES (SALLE) : ", "SPEAKERS (MAIN): ") + (dev != nullptr ? dev->getName() : L ("aucune carte", "no audio device")) + L ("  sorties 1/2", "  outputs 1/2"), 6, 55, 470, 13, juce::Justification::centredLeft);
            g.setColour (hpOut ? juce::Colours::yellow : juce::Colour (0xffff6060));
            g.drawText (hpOut ? L ("CASQUE : ", "PHONES: ") + AudioEngine::cueOutName (studio.engine.cueOutPair.load())
                                  + (studio.engine.cueDelayMs.load() >= 1.0f ? L ("  retard ", "  delay ") + juce::String (juce::roundToInt (studio.engine.cueDelayMs.load())) + " ms" : juce::String())
                                  + (dj.headphoneMix.load() > 0.02f ? "   (+" + juce::String (juce::roundToInt (dj.headphoneMix.load() * 100)) + L ("% du master)", "% of master)") : juce::String())
                              : L ("CASQUE : aucune sortie separee -> Reglages > DJ", "PHONES: no separate output -> Settings > DJ"),
                        480, 55, 476, 13, juce::Justification::centredLeft);

            struct Row { juce::String name; bool salle, casque; float level; juce::String why; juce::Colour c; };
            std::vector<Row> rows;
            for (int d = 0; d < 2; ++d)
            {
                auto& k = dj.deck (d);
                const bool onAir = studio.deckOnAir (d);
                juce::String why = k.cueOnly.load() ? L ("CASQUE SEUL : hors salle (bouton CASQUE = retour)", "PHONES ONLY: off main (PHONES button = back)")
                                 : ! k.hasTrack() ? L ("vide", "empty") : ! k.playing.load() ? L ("a l'arret", "stopped")
                                 : k.fader.load() <= 0.05f ? L ("volume a 0", "volume at 0")
                                 : ! onAir ? L ("crossfader de l'autre cote", "crossfader on the other side") : "volume " + juce::String (juce::roundToInt (k.fader.load() * 100)) + " %";
                rows.push_back ({ d == 0 ? "DECK A" : "DECK B", onAir, k.pfl.load(), k.meter.load(), why, deckColour (d) });
            }
            {
                int pc = 0;
                for (auto& c : project.channels) pc += c->preCue.load() ? 1 : 0;
                auto& m = *project.inserts[0];
                const bool salle = dj.dawOnMaster.load() && m.volume > 0.01f && ! m.mute;
                juce::String why = ! dj.dawOnMaster.load() ? L ("coupe des enceintes", "off the speakers") : m.volume <= 0.01f ? L ("volume a 0", "volume at 0") : juce::String ("session, patterns");
                if (pc > 0) why << "  |  " << pc << L (" canal(aux) au casque seulement", " track(s) in phones only");
                rows.push_back ({ "DAW / SESSION", salle, dj.dawPfl.load() || pc > 0, std::max (m.peakL, m.peakR), why, juce::Colour (0xffe8a33d) });
            }
            rows.push_back ({ L ("OP-1 / ENTREE", "OP-1 / INPUT"), dj.aux.enabled.load() && dj.aux.fader.load() > 0.02f, dj.aux.enabled.load() && dj.aux.pfl.load(),
                              dj.aux.meter.load(), dj.aux.enabled.load() ? L ("entree active", "input on") : L ("entree coupee", "input muted"), juce::Colours::orange });
            {
                const bool act = studio.previewActive();
                rows.push_back ({ L ("ECOUTE", "PREVIEW"), act && ! hpOut, act && hpOut, 0.0f,
                                  act ? studio.previewing.getFileNameWithoutExtension() : L ("bouton ECOUTER (bibliotheque)", "PREVIEW button (library)"), juce::Colours::yellow });
            }
            int y = 70;
            for (auto& r : rows)
            {
                g.setColour (r.c); g.setFont (font (11.0f, true));
                g.drawText (r.name, 6, y, 112, 11, juce::Justification::centredLeft);
                auto pill = [&] (int x, int w, bool on, const juce::String& txt, juce::Colour c)
                {
                    if (on) { g.setColour (c); g.fillRoundedRectangle ((float) x, (float) y, (float) w, 10.0f, 2.0f); g.setColour (juce::Colours::black); }
                    else { g.setColour (juce::Colour (0xff3a3f45)); g.drawRoundedRectangle ((float) x, (float) y, (float) w, 10.0f, 2.0f, 1.0f); g.setColour (juce::Colour (0xff5a6068)); }
                    g.setFont (font (9.5f, true)); g.drawText (txt, x, y, w, 10, juce::Justification::centred);
                };
                pill (122, 96, r.salle, r.salle ? L ("SALLE", "MAIN") : L ("pas en salle", "not on main"), juce::Colour (0xff40e070));
                pill (224, 90, r.casque, r.casque ? L ("CASQUE", "PHONES") : L ("pas au casque", "not in phones"), juce::Colours::yellow);
                g.setColour (juce::Colour (0xff2a2e33)); g.fillRect (322, y + 3, 80, 4);
                g.setColour (r.level > 0.9f ? juce::Colours::red : juce::Colour (0xff40e070));
                g.fillRect (322, y + 3, (int) (juce::jlimit (0.0f, 1.0f, r.level) * 80), 4);
                g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (10.5f));
                g.drawFittedText (r.why, 410, y, 546, 11, juce::Justification::centredLeft, 1, 0.8f);
                y += 11;
            }
        }
        else if (djPage == 10 || djPage == 11)
        {
            // ---- EQ / FILTRES : MASTER, DECK A, DECK B ; LOW MID HIGH FILTRE ; ON / OFF ----
            struct Src { juce::String name; juce::Colour c; std::atomic<float>* v[4]; std::atomic<bool>* kill[3]; std::atomic<bool>* fOn; bool focus; };
            Src rows[3] = {
                { "MASTER", juce::Colour (0xffe8a33d), { &dj.mEqLow, &dj.mEqMid, &dj.mEqHi, &dj.mFilter }, { &dj.mKillLow, &dj.mKillMid, &dj.mKillHi }, &dj.mFilterOn, djPage == 11 },
                { "DECK A", colA, { &dj.deckA.eqLow, &dj.deckA.eqMid, &dj.deckA.eqHi, &dj.deckA.filter }, { &dj.deckA.killLow, &dj.deckA.killMid, &dj.deckA.killHi }, &dj.deckA.filterOn, djPage == 10 },
                { "DECK B", colB, { &dj.deckB.eqLow, &dj.deckB.eqMid, &dj.deckB.eqHi, &dj.deckB.filter }, { &dj.deckB.killLow, &dj.deckB.killMid, &dj.deckB.killHi }, &dj.deckB.filterOn, djPage == 10 } };
            const char* cols[] = { "LOW", "MID", "HIGH", Lc ("FILTRE", "FILTER") };
            g.setFont (font (10.0f, true)); g.setColour (juce::Colour (0xff8a9099));
            for (int c = 0; c < 4; ++c) g.drawText (cols[c], 130 + c * 206, 53, 196, 10, juce::Justification::centred);
            for (int r = 0; r < 3; ++r)
            {
                const int y = 63 + r * 20;
                auto& src = rows[r];
                g.setColour (src.focus ? src.c : src.c.withAlpha (0.45f)); g.setFont (font (13.0f, true));
                g.drawText (src.name + (src.focus ? "  <" : ""), 6, y, 120, 18, juce::Justification::centredLeft);
                for (int c = 0; c < 4; ++c)
                {
                    const int x = 130 + c * 206;
                    const bool on = c < 3 ? ! src.kill[c]->load() : src.fOn->load();
                    const float v = src.v[c]->load();
                    juce::String txt;
                    float norm; bool bip = true;
                    if (c < 3) { txt = ! on ? juce::String ("OFF") : v <= DJEngine::eqMinDb + 0.05f ? juce::String ("-inf") : fmtDb (v);
                                 norm = v < 0 ? 0.5f - 0.5f * v / DJEngine::eqMinDb : 0.5f + 0.5f * v / DJEngine::eqMaxDb; }
                    else { txt = ! on ? juce::String ("OFF") : std::abs (v) < 0.01f ? juce::String ("--") : (v < 0 ? "LPF " : "HPF ") + juce::String (juce::roundToInt (std::abs (v) * 100));
                           norm = (v + 1.0f) * 0.5f; }
                    // pastille ON / OFF
                    g.setColour (on ? juce::Colour (0xff40e070) : juce::Colour (0xffe04040));
                    g.fillRoundedRectangle ((float) x, (float) y + 2, 34.0f, 14.0f, 3.0f);
                    g.setColour (juce::Colours::black); g.setFont (font (9.5f, true));
                    g.drawText (on ? "ON" : "OFF", x, y + 2, 34, 14, juce::Justification::centred);
                    g.setColour (on ? juce::Colours::white : juce::Colour (0xff70757c)); g.setFont (font (12.0f, true));
                    g.drawText (txt, x + 40, y, 80, 18, juce::Justification::centredLeft);
                    // barre (centre = 0)
                    const int bx = x + 120, bw = 72;
                    g.setColour (juce::Colour (0xff2a2e33)); g.fillRect (bx, y + 7, bw, 4);
                    g.setColour (on ? src.c : src.c.withAlpha (0.3f));
                    const int cx = bx + bw / 2, px = bx + (int) (juce::jlimit (0.0f, 1.0f, norm) * bw);
                    if (bip) g.fillRect (std::min (cx, px), y + 6, std::max (2, std::abs (px - cx)), 6);
                }
            }
        }
        else if (djPage == 6)
        {
            // liste de la bibliothèque
            g.setColour (juce::Colour (0xff8a9099)); g.setFont (font (10.5f));
            juce::String hdr = lib.getSource().name;
            if (lib.harmonicFilter()) hdr << L ("   [tonalites compatibles]", "   [compatible keys]");
            if (lib.keyShiftFilter() > 0) hdr << L ("   [harmoniques H + transposables a +/-", "   [harmonic H + key-shiftable by +/-") << (lib.keyShiftFilter() / 2) << (lib.keyShiftFilter() > 2 ? L (" tons]", " tones]") : L (" ton]   = meme ton  H harmonique  +n/-n demi-tons", " tone]   = same key  H harmonic  +n/-n semitones"));
            if (lib.bpmFilter()) hdr << "   [BPM +/-" << juce::String (lib.bpmRange, 0) << "%]";
            if (lib.getSearch().isNotEmpty()) hdr << "   [" << lib.getSearch() << "]";
            const auto an = lib.analysingName();
            if (an.isNotEmpty()) hdr << L ("   analyse : ", "   analyzing: ") << an;
            // à droite : BPM et tonalité qu'on entend en ce moment sur chaque deck (MASTER en clair), pour comparer à la liste
            int rx = 956;
            {
                const double pbpm = project.bpm.load();
                for (int d = 1; d >= 0; --d)
                {
                    auto& k = dj.deck (d);
                    if (! k.hasTrack()) continue;
                    const bool mst = k.isMaster.load();
                    const int ek = k.effectiveKey (pbpm);
                    if (ek >= 0)
                    {
                        rx -= 30;
                        g.setColour (Keys::colour (ek)); g.fillRoundedRectangle ((float) rx, 56.0f, 28.0f, 12.0f, 2.0f);
                        g.setColour (juce::Colours::black); g.setFont (font (10.0f, true));
                        g.drawText (Keys::camelot (ek), rx, 56, 28, 12, juce::Justification::centred);
                    }
                    const juce::String t = juce::String (d == 0 ? "A " : "B ") + juce::String (k.effectiveBpm (pbpm), 2) + " BPM";
                    g.setFont (font (11.0f, mst));
                    const int tw = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t)) + 4;
                    rx -= tw + 2;
                    g.setColour (mst ? juce::Colours::white : (d == 0 ? colA : colB));
                    g.drawText (t, rx, 56, tw, 12, juce::Justification::centredRight);
                    if (mst)
                    {
                        rx -= 30;
                        g.setColour (juce::Colour (0xffe8a33d)); g.setFont (font (9.0f, true));
                        g.drawText ("MASTER", rx, 56, 30, 12, juce::Justification::centredRight);
                    }
                    rx -= 14;
                }
            }
            g.setColour (juce::Colour (0xff8a9099)); g.setFont (font (10.5f));
            g.drawText (hdr, 6, 56, rx - 10, 12, juce::Justification::centredLeft);
            const auto entries = lib.getEntries();
            const auto planned = lib.nextOf (lib.getReferenceFile());     // enchaînements prévus après le deck MASTER
            const int cur = lib.cursor.load();
            const int visible = 4;
            const int first = juce::jlimit (0, std::max (0, (int) entries.size() - visible), cur - 1);
            for (int k = 0; k < visible; ++k)
            {
                const int idx = first + k;
                if (idx >= (int) entries.size()) break;
                const auto& e = entries[(size_t) idx];
                auto r = juce::Rectangle<int> (4, 69 + k * 14, 952, 14);
                const bool sel = idx == cur;
                if (sel) { g.setColour (juce::Colour (0xff3a3f45)); g.fillRect (r); }
                if (e.colour > 0) { g.setColour (tagColour (e.colour)); g.fillRect (r.getX(), r.getY() + 2, 3, r.getHeight() - 4); }
                g.setColour (sel ? juce::Colours::white : juce::Colour (0xffc8ccd0)); g.setFont (font (12.0f, sel));
                int tx = r.getX() + 6;
                if (const int rank = planned.indexOf (e.path()) + 1; rank > 0)
                {
                    g.setColour (juce::Colour (0xff35d0a0)); g.fillRoundedRectangle ((float) tx, r.getY() + 1.0f, 26.0f, 12.0f, 2.0f);
                    g.setColour (juce::Colours::black); g.setFont (font (10.0f, true));
                    g.drawText (">" + juce::String (rank), tx, r.getY() + 1, 26, 12, juce::Justification::centred);
                    g.setColour (sel ? juce::Colours::white : juce::Colour (0xffc8ccd0)); g.setFont (font (12.0f, sel));
                    tx += 30;
                }
                // titre d'abord (en clair), puis l'artiste (plus discret)
                {
                    const auto title = e.title.isNotEmpty() ? e.title : e.file.getFileNameWithoutExtension();
                    const int room = 566 - tx;
                    const int tw = std::min (room, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), title) + 2);
                    g.drawText (title, tx, r.getY(), tw, 14, juce::Justification::centredLeft, true);
                    if (e.artist.isNotEmpty() && room - tw > 40)
                    {
                        g.setColour (sel ? juce::Colour (0xffa8aeb5) : juce::Colour (0xff7c8288)); g.setFont (font (11.5f));
                        g.drawText ("  " + e.artist, tx + tw, r.getY(), room - tw, 14, juce::Justification::centredLeft, true);
                    }
                    g.setColour (sel ? juce::Colours::white : juce::Colour (0xffc8ccd0)); g.setFont (font (12.0f, sel));
                }
                g.drawText (e.refBpm() > 0 ? juce::String (e.refBpm(), 1) + (e.playBpm > 0 ? "*" : "") : juce::String ("..."), 580, r.getY(), 60, 14, juce::Justification::centredRight);
                if (e.key >= 0)
                {
                    g.setColour (Keys::colour (e.key)); g.fillRoundedRectangle (650.0f, r.getY() + 1.0f, 34.0f, 12.0f, 2.0f);
                    g.setColour (juce::Colours::black); g.setFont (font (10.5f, true));
                    g.drawText (Keys::camelot (e.key), 650, r.getY() + 1, 34, 12, juce::Justification::centred);
                }
                {
                    // accord avec le deck MASTER : = même tonalité, H harmonique, +n / -n demi-tons à transposer
                    int kind = 4;
                    const auto code = lib.keyMatchCode (e, kind);
                    g.setColour (kind == 0 ? juce::Colour (0xff40e070) : kind == 1 ? juce::Colour (0xff4fc3ff) : kind == 2 ? juce::Colour (0xffd8e060)
                                 : kind == 3 ? juce::Colour (0xffe8a040) : juce::Colour (0xff6a7078));
                    g.setFont (font (10.5f, kind <= 2));
                    g.drawText (code, 686, r.getY(), 20, 14, juce::Justification::centred);
                }
                g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (11.0f));
                g.drawText (e.energy > 0 ? "E" + juce::String (e.energy) : juce::String(), 704, r.getY(), 22, 14, juce::Justification::centred);
                g.drawText (fmtTime (e.duration), 722, r.getY(), 44, 14, juce::Justification::centredRight);
                g.drawText (juce::String::repeatedString ("*", e.rating), 772, r.getY(), 50, 14, juce::Justification::centredLeft);
                if (lib.referenceBpm() > 0 && e.bpm > 0)
                {
                    const int sc = lib.matchScore (e);
                    g.setColour (juce::Colour::fromHSV (0.33f * sc / 100.0f, 0.8f, 0.9f, 1.0f));
                    g.fillRect (830, r.getY() + 4, (int) (sc * 0.8f), 6);
                }
                if (const int qi = studio.upNext.indexOf (e.file); qi >= 0)
                {
                    g.setColour (juce::Colours::white); g.fillRoundedRectangle (918.0f, r.getY() + 1.0f, 34.0f, 12.0f, 2.0f);
                    g.setColour (juce::Colours::black); g.setFont (font (10.0f, true));
                    g.drawText ("#" + juce::String (qi + 1), 918, r.getY() + 1, 34, 12, juce::Justification::centred);
                }
                else if (e.playedThisRun()) { g.setColour (juce::Colour (0xff6a7078)); g.drawText (L ("joue", "played"), 916, r.getY(), 36, 14, juce::Justification::centredRight); }
            }
            if (entries.empty())
            {
                g.setColour (juce::Colours::grey); g.setFont (font (14.0f));
                g.drawText (L ("Aucun morceau - importez un dossier dans l'onglet Preparation", "No tracks - import a folder in the Prep tab"), 0, 80, 960, 20, juce::Justification::centred);
            }
        }
        else
        {
            for (int d = 0; d < 2; ++d)
            {
                auto& deck = dj.deck (d);
                auto t = deck.getTrack();
                const int x0 = d * 480 + 4, w = 472;
                const auto acc = deckColour (d);
                g.setColour (acc); g.fillRoundedRectangle ((float) x0, 58.0f, 14.0f, 14.0f, 2.0f);
                g.setColour (juce::Colours::black); g.setFont (font (11.0f, true));
                g.drawText (d == 0 ? "A" : "B", x0, 58, 14, 14, juce::Justification::centred);
                if (studio.tempoDeck.load() == d)
                {
                    // deck réglé par la touch strip et l'encodeur TEMPO (touché en dernier)
                    g.setColour (juce::Colours::white); g.drawRoundedRectangle ((float) x0 - 1.5f, 56.5f, 17.0f, 17.0f, 3.0f, 1.5f);
                }
                if (t == nullptr)
                {
                    g.setColour (juce::Colours::grey); g.setFont (font (13.0f));
                    g.drawText (studio.deckStatus[d].isNotEmpty() ? studio.deckStatus[d] : L ("Vide : BROWSE puis < ou > pour charger", "Empty: BROWSE then < or > to load"),
                                x0 + 20, 58, w - 20, 60, juce::Justification::centred);
                    continue;
                }
                if (plannedSeen[d] != t.get())
                {
                    // nouveau morceau : on annonce les enchaînements prévus en préparation
                    plannedSeen[d] = t.get();
                    if (const auto nx = studio.plannedNextText (t->file, 3); nx.isNotEmpty())
                        flash (L ("ENSUITE ", "NEXT ") + (d == 0 ? "A" : "B") + " : " + nx);
                }
                // ligne 1 : titre + BPM
                g.setColour (juce::Colours::white); g.setFont (font (13.0f, true));
                g.drawText ((t->artist.isNotEmpty() ? t->artist + " - " : juce::String()) + t->title, x0 + 18, 58, w - 120, 14, juce::Justification::centredLeft);
                g.setColour (deck.isMaster ? acc : deck.syncOn ? juce::Colour (0xff7fd0ff) : juce::Colours::white);
                g.setFont (font (15.0f, true));
                g.drawText (juce::String (deck.effectiveBpm (bpm), 2), x0 + w - 100, 57, 100, 16, juce::Justification::centredRight);

                // ligne 2 : tonalité, temps, badges
                int x = x0;
                const int ek = deck.effectiveKey (bpm);
                if (ek >= 0)
                {
                    g.setColour (Keys::colour (ek)); g.fillRoundedRectangle ((float) x, 74.0f, 32.0f, 12.0f, 2.0f);
                    g.setColour (juce::Colours::black); g.setFont (font (10.5f, true));
                    g.drawText (Keys::camelot (ek), x, 74, 32, 12, juce::Justification::centred);
                    x += 36;
                    const int other = dj.deck (1 - d).effectiveKey (bpm);
                    if (other >= 0)
                    {
                        const int cmp = Keys::compatibility (ek, other);
                        g.setColour (cmp <= 1 ? juce::Colour (0xff40e070) : cmp == 2 ? juce::Colour (0xffe8c040) : juce::Colour (0xffe05050));
                        g.fillEllipse ((float) x, 77.0f, 6.0f, 6.0f);
                        x += 9;
                        // écart avec l'autre deck en demi-tons (ce qu'il faut pour être dans la même tonalité)
                        const int gap = Keys::semitoneDiff (ek, other);
                        g.setFont (font (10.5f, true));
                        g.drawText (gap == 0 ? juce::String ("=") : (gap > 0 ? "+" : "") + juce::String (gap), x, 74, 18, 12, juce::Justification::centredLeft);
                        x += 20;
                    }
                }
                const double pos = deck.positionSeconds();
                g.setColour (juce::Colours::white); g.setFont (font (11.5f));
                if (t->liveRecording.load())
                {
                    // deck LIVE : avance sur l'enregistrement
                    const double margin = deck.liveMarginSeconds();
                    g.setColour (deck.starved.load() ? juce::Colour (0xffe05050) : margin < 8.0 ? juce::Colour (0xffe8c040) : juce::Colour (0xff40e070));
                    g.drawText (deck.starved.load() ? L ("ATTENTE", "WAITING") : "+" + juce::String (margin, 1) + " s", x, 73, 90, 14, juce::Justification::centredLeft);
                }
                else
                    g.drawText (fmtTime (pos) + "  -" + fmtTime (t->lengthSeconds() - pos), x, 73, 90, 14, juce::Justification::centredLeft);
                x += 92;
                auto badge = [&] (const juce::String& s, bool on, juce::Colour c)
                {
                    if (! on) return;
                    const int bw = (int) (s.length() * 6.5f) + 6;
                    g.setColour (c); g.drawRoundedRectangle ((float) x, 74.0f, (float) bw, 12.0f, 2.0f, 1.0f);
                    g.setFont (font (9.5f, true)); g.drawText (s, x, 74, bw, 12, juce::Justification::centred);
                    x += bw + 3;
                };
                if (studio.tempoDeck.load() == d)
                {
                    // ce deck est réglé par la touch strip et l'encodeur TEMPO (deck touché en dernier)
                    const juce::String st ("STRIP TEMPO");
                    const int bw = (int) (st.length() * 6.5f) + 6;
                    g.setColour (acc); g.fillRoundedRectangle ((float) x, 74.0f, (float) bw, 12.0f, 2.0f);
                    g.setColour (juce::Colours::black); g.setFont (font (9.5f, true)); g.drawText (st, x, 74, bw, 12, juce::Justification::centred);
                    x += bw + 3;
                }
                badge ("LIVE", t->liveRecording.load(), juce::Colour (0xffe05050));
                badge ("MASTER", deck.isMaster, acc);
                badge ("SYNC", deck.syncOn && ! deck.isMaster, juce::Colour (0xff7fd0ff));
                badge ("MT", deck.keyLock, juce::Colour (0xff5c9dff));
                badge ("SLIP", deck.slip, juce::Colours::orange);
                badge ("LOOP " + fmtBeats (deck.loopBeats()).upToFirstOccurrenceOf (" ", false, false), deck.loopActive, juce::Colour (0xff40e070));
                if (loopAdjust[(size_t) d] != 0) badge (loopAdjust[(size_t) d] == 1 ? L ("REGLAGE IN", "ADJUST IN") : L ("REGLAGE OUT", "ADJUST OUT"), true, juce::Colours::white);
                badge (deck.cueOnly.load() ? L ("CASQUE SEUL", "PHONES ONLY") : L ("CASQUE", "PHONES"), deck.pfl, juce::Colours::yellow);
                badge (L ("EN SALLE", "ON AIR"), studio.deckOnAir (d), juce::Colour (0xffff4040));
                badge ("FX", dj.fxOn.load() && (dj.fxTarget.load() == d || dj.fxTarget.load() >= 2), juce::Colours::red);
                const double pct = (deck.tempoFactor (bpm) - 1.0) * 100.0;
                g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (11.0f));
                g.drawText ((pct >= 0 ? "+" : "") + juce::String (pct, 2) + "%", x0 + w - 60, 73, 60, 14, juce::Justification::centredRight);

                // forme d'onde défilante (±3 s)
                auto wave = juce::Rectangle<int> (x0, 89, w, 26);
                g.setColour (juce::Colour (0xff0c0e10)); g.fillRect (wave);
                const double span = 6.0;
                const int npts = t->wavePoints();
                const float cy = (float) wave.getCentreY(), hh = wave.getHeight() * 0.5f;
                if (deck.loopActive && deck.loopEnd.load() > deck.loopStart.load())
                {
                    const int lx0 = wave.getX() + (int) ((deck.loopStart.load() - pos) / span * w + w / 2);
                    const int lx1 = wave.getX() + (int) ((deck.loopEnd.load() - pos) / span * w + w / 2);
                    g.setColour (juce::Colour (0x3340e070)); g.fillRect (juce::Rectangle<int> (lx0, wave.getY(), lx1 - lx0, wave.getHeight()).getIntersection (wave));
                }
                for (int px = 0; px < w; ++px)
                {
                    const double sec = pos + (px - w / 2) * span / w;
                    const int k = (int) (sec * t->sampleRate / Track::hop);
                    if (k < 0 || k >= npts) continue;
                    const float lo = t->wLow[(size_t) k] / 255.0f, mi = t->wMid[(size_t) k] / 255.0f, hi = t->wHigh[(size_t) k] / 255.0f;
                    const float dim = px < w / 2 ? 0.55f : 1.0f;
                    g.setColour (juce::Colour (0xff1f5fd6).withMultipliedBrightness (dim)); g.drawVerticalLine (wave.getX() + px, cy - lo * hh, cy + lo * hh);
                    g.setColour (juce::Colour (0xffe8963a).withMultipliedBrightness (dim)); g.drawVerticalLine (wave.getX() + px, cy - mi * hh * 0.75f, cy + mi * hh * 0.75f);
                    g.setColour (juce::Colour (0xfff2f2f2).withMultipliedBrightness (dim)); g.drawVerticalLine (wave.getX() + px, cy - hi * hh * 0.45f, cy + hi * hh * 0.45f);
                }
                if (t->bpm > 0)
                {
                    const double beat = t->beatSeconds();
                    for (double b = std::ceil ((pos - span / 2 - t->firstBeat) / beat); ; b += 1)
                    {
                        const double sec = t->firstBeat + b * beat;
                        if (sec > pos + span / 2) break;
                        const int bx = wave.getX() + (int) ((sec - pos) / span * w + w / 2);
                        const bool bar = ((juce::int64) b % 4 + 4) % 4 == 0;
                        g.setColour (bar ? juce::Colour (0xddff3030) : juce::Colour (0x66ffffff));
                        g.drawVerticalLine (bx, (float) wave.getY(), (float) wave.getY() + (bar ? 6.0f : 3.0f));
                    }
                }
                for (int h = 0; h < 8; ++h)
                {
                    const double hc = deck.hotCues[(size_t) h].load();
                    if (hc < 0 || std::abs (hc - pos) > span / 2) continue;
                    const int hx = wave.getX() + (int) ((hc - pos) / span * w + w / 2);
                    g.setColour (studio.padColour (d, 0, h)); g.fillRect (hx - 1, wave.getY(), 3, wave.getHeight());
                }
                g.setColour (juce::Colours::white); g.drawVerticalLine (wave.getCentreX(), (float) wave.getY(), (float) wave.getBottom());

                // vue d'ensemble + phrases
                auto ov = juce::Rectangle<int> (x0, 117, w, 9);
                const double len = std::max (0.001, t->displaySeconds());
                const int nptsAll = t->isLive() ? (int) (len * t->sampleRate / Track::hop) : npts;
                for (int px = 0; px < w; ++px)
                {
                    const int k0 = (int) ((double) px / w * nptsAll), k1 = std::max (k0 + 1, (int) ((double) (px + 1) / w * nptsAll));
                    int m = 0;
                    for (int k = k0; k < k1 && k < npts; ++k) m = std::max (m, (int) t->wLow[(size_t) k] + t->wMid[(size_t) k] / 2);
                    const float v = std::min (1.0f, m / 300.0f);
                    const bool played = px < (int) (pos / len * w);
                    g.setColour ((played ? juce::Colour (0xff59606a) : acc.withMultipliedBrightness (0.9f)));
                    g.drawVerticalLine (ov.getX() + px, ov.getBottom() - 2 - v * (ov.getHeight() - 2), (float) ov.getBottom() - 2);
                }
                for (auto& ph : t->phrases)
                {
                    g.setColour (phraseColour (ph.type));
                    g.fillRect (ov.getX() + (int) (ph.start / len * w), ov.getBottom() - 2, std::max (1, (int) ((ph.end - ph.start) / len * w) - 1), 2);
                }
                // boucle sur la vue d'ensemble
                if (deck.loopStart.load() >= 0 && deck.loopEnd.load() > deck.loopStart.load() && len > 0)
                {
                    const int lx0 = ov.getX() + (int) (deck.loopStart.load() / len * w), lx1 = ov.getX() + (int) (deck.loopEnd.load() / len * w);
                    g.setColour (deck.loopActive.load() ? juce::Colour (0x8840e070) : juce::Colour (0x44ffffff));
                    g.fillRect (lx0, ov.getY(), std::max (2, lx1 - lx0), ov.getHeight());
                }
                // cues sur toute la longueur : hot cues (couleur du pad) + memory cues (rouge) + point de CUE (orange)
                for (int h = 0; h < 8; ++h)
                    if (const double hc = deck.hotCues[(size_t) h].load(); hc >= 0 && len > 0)
                    {
                        g.setColour (studio.padColour (d, 0, h));
                        g.fillRect (ov.getX() + (int) (hc / len * w) - 1, ov.getY(), 3, 4);
                    }
                for (auto mc : deck.memoryCues)
                    if (len > 0) { g.setColour (juce::Colour (0xffff3030)); g.fillRect (ov.getX() + (int) (mc / len * w), ov.getY(), 1, ov.getHeight() - 2); }
                if (len > 0) { g.setColour (juce::Colours::orange); g.fillRect (ov.getX() + (int) (deck.cuePoint.load() / len * w), ov.getY(), 1, ov.getHeight()); }
                g.setColour (juce::Colours::white);
                g.fillRect (ov.getX() + (int) (pos / len * w), ov.getY(), 2, ov.getHeight());
            }
        }

        // barre d'état : modes de pads, phase, crossfader, FX, REC
        for (int d = 0; d < 2; ++d)
        {
            auto& deck = dj.deck (d);
            const int x0 = d == 0 ? 6 : 640;
            g.setColour (deckColour (d)); g.setFont (font (11.0f, true));
            g.drawText (padModeName ((pushdj::PadMode) deck.padMode.load()), x0, 128, 90, 12, juce::Justification::centredLeft);
            // phase dans la mesure (4 cases)
            if (auto t = deck.getTrack(); t != nullptr && t->bpm > 0 && deck.playing)
            {
                const int beatInBar = (int) (((juce::int64) std::floor (deck.beatPosition()) % 4 + 4) % 4);
                for (int b = 0; b < 4; ++b)
                {
                    g.setColour (b == beatInBar ? deckColour (d) : juce::Colour (0xff2a2e33));
                    g.fillRect (x0 + 94 + b * 13, 131, 11, 6);
                }
            }
        }
        {
            const float xf = dj.crossfader.load();
            g.setColour (juce::Colour (0xff2a2e33)); g.fillRect (420, 131, 120, 5);
            g.setColour (juce::Colours::white); g.fillRect (480 + (int) (xf * 56) - 3, 128, 6, 11);
            g.setFont (font (11.0f, true));
            g.setColour (juce::Colour (0xffc8ccd0));
            g.drawText (juce::String (bpm, 2), 330, 128, 80, 12, juce::Justification::centredRight);
            {
                // FX : toujours visible (gris = prêt, rouge = actif) avec sa cible
                g.setColour (dj.fxOn ? juce::Colours::red : juce::Colour (0xff6a7078));
                g.drawFittedText ("FX " + beatFxName ((BeatFxType) dj.fxType.load()) + " > " + DJEngine::fxTargetName (dj.fxTarget.load()),
                                  546, 128, 92, 12, juce::Justification::centredLeft, 1, 0.7f);
            }
            if (studio.isRecordingMix())
            {
                g.setColour (juce::Colours::red); g.fillEllipse (220.0f, 130.0f, 8.0f, 8.0f);
                g.drawText ("REC " + fmtTime (studio.mixRecordSeconds()), 232, 128, 80, 12, juce::Justification::centredLeft);
            }
            else if (dj.aux.enabled)
            {
                g.setColour (juce::Colours::orange);
                g.drawText ("OP-1 " + juce::String (juce::roundToInt (std::sqrt (dj.aux.meter.load()) * 100)) + "%", 232, 128, 80, 12, juce::Justification::centredLeft);
            }
        }

        // boutons du bas
        {
            const bool prevOn = studio.engine.previewProgress.load() >= 0.0f;
            const juce::String nextLbl = shift ? L ("VIDER LISTE", "CLEAR LIST")
                                       : L ("+ A SUIVRE", "+ UP NEXT") + (studio.upNext.isEmpty() ? juce::String() : " (" + juce::String (studio.upNext.size()) + ")");
            const juce::String prepLbl = L ("PREPARER ", "PREPARE ") + ((shift ? 1 - studio.freeDeck() : studio.freeDeck()) == 0 ? "A" : "B");
            auto cueLbl = [&] (int d) { auto& k = dj.deck (d); const juce::String n = d == 0 ? "A" : "B";
                                        return shift ? L ("CHARGER ", "LOAD ") + n : ! k.pfl.load() ? n + L (" CASQUE", " PHONES") : k.cueOnly.load() ? n + L (" CASQUE SEUL", " PHONES ONLY") : n + L (" CASQUE+SALLE", " PHONES+MAIN"); };
            juce::StringArray lower { cueLbl (0), prevOn ? L ("STOP ECOUTE", "STOP PREVIEW") : L ("ECOUTER", "PREVIEW"), lib.keyShiftFilter() == 2 ? L ("H + 1 TON", "H + 1 TONE") : lib.keyShiftFilter() == 4 ? L ("H + 2 TONS", "H + 2 TONES") : L ("COMPATIBLES", "COMPATIBLE"), "BPM +/-", nextLbl, prepLbl,
                                      shift ? "DOUBLE B>A" : "DOUBLE A>B", cueLbl (1) };
            if (djPage == 0)
                lower = { lower[0], L ("RESET FILTRE A", "RESET FILTER A"), lower[2], lower[3], lower[7], L ("RESET FILTRE B", "RESET FILTER B"), lower[6], lower[4] };
            auto filtersOn = [&] (int d) { auto& k = dj.deck (d); return std::abs (k.mixFilter.load()) > 0.01f || std::abs (k.filter.load()) > 0.01f || ! k.filterOn.load()
                                                                  || std::abs (k.eqLow.load()) > 0.05f || std::abs (k.eqMid.load()) > 0.05f || std::abs (k.eqHi.load()) > 0.05f
                                                                  || k.killLow.load() || k.killMid.load() || k.killHi.load(); };
            if (djPage == 5)
                lower = { dj.deckA.loopActive.load() ? "A LOOP OFF" : "A RELOOP", "A LOOP SYNC", "A LOOP IN", "A LOOP OUT",
                          dj.deckB.loopActive.load() ? "B LOOP OFF" : "B RELOOP", "B LOOP SYNC", "B LOOP IN", "B LOOP OUT" };
            std::array<int, 8> loopSt {};
            if (djPage == 2)
                for (int l = 0; l < 8; ++l)
                {
                    juce::String nm;
                    loopSt[(size_t) l] = studio.samplerLoopState (l, &nm);
                    nm = nm.replace ("KSHMR ", "").toUpperCase();
                    lower.set (l, shift ? L ("STOP TOUT", "STOP ALL") : loopSt[(size_t) l] == 0 ? juce::String (l + 1) + "  -" : juce::String (l + 1) + " " + nm);
                }
            if (djPage == 3)
                lower = { cueLbl (0), dj.fxOn ? "FX ON" : "FX OFF", "FX > A", "FX > B", "FX > A+B", "FX > MASTER", L ("FX TENU", "FX HOLD"), cueLbl (1) };
            if (djPage == 10)
            {
                auto kl = [&] (const std::atomic<bool>& k, const juce::String& n) { return n + (k.load() ? " OFF" : " ON"); };
                lower = { kl (dj.deckA.killLow, "A LOW"), kl (dj.deckA.killMid, "A MID"), kl (dj.deckA.killHi, "A HIGH"),
                          L ("A FILTRE", "A FILTER") + (dj.deckA.filterOn ? " ON" : " OFF"),
                          kl (dj.deckB.killLow, "B LOW"), kl (dj.deckB.killMid, "B MID"), kl (dj.deckB.killHi, "B HIGH"),
                          L ("B FILTRE", "B FILTER") + (dj.deckB.filterOn ? " ON" : " OFF") };
            }
            if (djPage == 11)
                lower = { juce::String ("LOW") + (dj.mKillLow ? " OFF" : " ON"), juce::String ("MID") + (dj.mKillMid ? " OFF" : " ON"),
                          juce::String ("HIGH") + (dj.mKillHi ? " OFF" : " ON"), L ("FILTRE", "FILTER") + (dj.mFilterOn ? " ON" : " OFF"),
                          L ("EQ A A ZERO", "EQ A RESET"), L ("EQ B A ZERO", "EQ B RESET"), L ("MASTER A ZERO", "MASTER RESET"), "EQ DECKS" };
            if (djPage == 12)
                lower = { cueLbl (0), "A CUE", dj.deckA.playing ? "A PAUSE" : "A PLAY", dj.deckA.vinylMode ? "A VINYL ON" : "A VINYL OFF",
                          cueLbl (1), "B CUE", dj.deckB.playing ? "B PAUSE" : "B PLAY", dj.deckB.vinylMode ? "B VINYL ON" : "B VINYL OFF" };
            if (outputsPage())
                lower = { cueLbl (0), L ("DAW CASQUE", "DAW PHONES"), L ("DAW SALLE", "DAW MAIN"), L ("OP-1 CASQUE", "OP-1 PHONES"), "OP-1 ON", L ("CASQUE OFF", "PHONES OFF"), dj.headphoneMix.load() > 0.5f ? L ("CASQUE=MST", "PHONES=MST") : L ("CASQUE=CUE", "PHONES=CUE"), cueLbl (1) };
            for (int i = 0; i < 8; ++i)
            {
                auto r = juce::Rectangle<int> (i * 120 + 4, 142, 112, 17);
                static const int fxTg[] = { -9, -1, 0, 1, 3, 2, -9, -9 };
                const bool eqPage = djPage == 10 || (djPage == 11 && i < 4);
                const int cueB = djPage == 0 ? 4 : 7;      // PILOTAGE : B CASQUE en 5e position (même ordre que A)
                const bool cueBtn = djPage == 12 ? i % 4 == 0 : (djPage != 2 && djPage != 5 && djPage != 10 && djPage != 11 && (i == 0 || i == cueB));
                const int cueDeck = djPage == 12 ? i / 4 : (i == 0 ? 0 : 1);
                const bool cueOn = cueBtn && dj.deck (cueDeck).pfl.load() && ! shift;
                const bool off = eqPage && lower[i].endsWith ("OFF");
                const bool on = cueBtn ? false : eqPage ? ! off : djPage == 11 ? false
                              : djPage == 12 ? (i % 4 == 2 ? dj.deck (i / 4).playing.load() : i % 4 == 3 && dj.deck (i / 4).vinylMode.load())
                              : djPage == 2 ? (loopSt[(size_t) i] == 2 || (loopSt[(size_t) i] == 3 && (juce::Time::getMillisecondCounter() / 300) % 2 == 0))
                              : djPage == 5 ? (loopAdjust[(size_t) (i < 4 ? 0 : 1)] == (i % 4 == 2 ? 1 : i % 4 == 3 ? 2 : -1))
                              : djPage == 3 ? ((i == 1 || i == 6) ? dj.fxOn.load() : fxTg[i] == dj.fxTarget.load())
                              : outputsPage() ? (i == 1 ? dj.dawPfl.load() : i == 2 ? dj.dawOnMaster.load() : i == 3 ? dj.aux.pfl.load()
                                               : i == 4 ? dj.aux.enabled.load() : i == 6 ? dj.headphoneMix.load() > 0.5f : false)
                              : djPage == 0 ? ((i == 2 && (lib.harmonicFilter() || lib.keyShiftFilter() > 0)) || (i == 3 && lib.bpmFilter())
                                               || ((i == 1 || i == 5) && filtersOn (i / 4)))
                              : (i == 2 && (lib.harmonicFilter() || lib.keyShiftFilter() > 0)) || (i == 3 && lib.bpmFilter()) || (i == 1 && prevOn);
                if (cueOn) { g.setColour (juce::Colours::yellow); g.fillRoundedRectangle (r.toFloat(), 3.0f); g.setColour (juce::Colours::black); }
                else if (on) { g.setColour (juce::Colour (0xff40e070)); g.fillRoundedRectangle (r.toFloat(), 3.0f); g.setColour (juce::Colours::black); }
                else if (off) { g.setColour (juce::Colour (0xffe04040)); g.fillRoundedRectangle (r.toFloat(), 3.0f); g.setColour (juce::Colours::white); }
                else if (djPage == 12 || djPage == 10) g.setColour (i < 4 ? colA : colB);
                else if (djPage == 2) g.setColour (loopSt[(size_t) i] == 0 ? juce::Colour (0xff6a7078) : juce::Colour (0xffc8ccd0));
                else g.setColour (i == 0 ? colA : i == cueB ? colB : juce::Colour (0xffc8ccd0));
                g.setFont (font (lower[i].length() > 12 ? 11.0f : 12.5f, on || cueOn || (djPage != 2 && (i == 0 || i == cueB))));
                g.drawFittedText (lower[i], r, juce::Justification::centred, 1);
            }
        }
        // ECOUTE en cours : bien visible (le son ne vient d'aucun deck)
        if (studio.previewActive())
        {
            g.setColour (juce::Colours::yellow); g.fillRoundedRectangle (150.0f, 128.0f, 176.0f, 12.0f, 2.0f);
            g.setColour (juce::Colours::black); g.setFont (font (10.0f, true));
            g.drawFittedText (L ("ECOUTE ", "PREVIEW ") + fmtTime (studio.engine.previewSeconds.load()) + "  " + studio.previewing.getFileNameWithoutExtension(),
                              154, 128, 170, 12, juce::Justification::centredLeft, 1, 0.8f);
        }
        // SUIVANT : premier de la liste A SUIVRE (sinon le morceau sous le curseur), avec sa compatibilité avec le master
        else if (djPage != 6 && ! studio.isRecordingMix())
        {
            const bool queued = ! studio.upNext.isEmpty();
            const auto e = queued ? lib.info (studio.upNext.getFirst()) : lib.entry (lib.cursor.load());
            if (e.file != juce::File())
            {
                int x = 150;
                g.setFont (font (10.0f, true));
                g.setColour (queued ? juce::Colours::white : juce::Colour (0xff6a7078));
                g.drawText (queued ? L ("SUIVANT", "NEXT") : juce::String (">"), x, 128, queued ? 46 : 10, 12, juce::Justification::centredLeft);
                x += queued ? 48 : 12;
                const int mk = studio.setKey();
                if (e.key >= 0)
                {
                    g.setColour (Keys::colour (e.key)); g.fillRoundedRectangle ((float) x, 129.0f, 26.0f, 10.0f, 2.0f);
                    g.setColour (juce::Colours::black); g.setFont (font (9.0f, true));
                    g.drawText (Keys::camelot (e.key), x, 129, 26, 10, juce::Justification::centred);
                    x += 28;
                    if (mk >= 0)
                    {
                        const int cmp = Keys::compatibility (e.key, mk);
                        g.setColour (cmp <= 1 ? juce::Colour (0xff40e070) : cmp == 2 ? juce::Colour (0xffe8c040) : juce::Colour (0xffe05050));
                        g.fillEllipse ((float) x, 131.0f, 6.0f, 6.0f);
                        x += 9;
                    }
                }
                g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (10.0f));
                juce::String s;
                if (e.refBpm() > 0) s << juce::String (e.refBpm(), 1) << "  ";
                s << e.title;
                g.drawText (s, x, 128, 326 - x, 12, juce::Justification::centredLeft);
            }
        }
    }
}

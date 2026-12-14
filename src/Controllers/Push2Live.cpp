// Mode LIVE du Push 2 (dans le mode DJ, bouton SESSION) : remixer un morceau découpé en stems, à la Fred again / Madeon.
//
//  PADS
//   rangées 1-4 : DRUMS, BASSE, VOIX, SYNTHES  x  8 sections du morceau (Intro, Couplet, Montee, Drop...)
//                 appui = la section part à la mesure (SHIFT = tout de suite) ; même pad = arrêt à la mesure
//   rangées 5-8 : CLAVIER dans la gamme du morceau (synthé de surcouche)  |  LAYOUT : MOTS de la voix  |  CHOP AU CLAVIER
//                 (le dernier chop joué, transposé dans la gamme)  |  ACCORDS
//  PAGE STEMS (SESSION une 3e fois) : le morceau d'un deck (A / B) joue du début à la fin, comme en DJ ; ses 4 stems
//                 (kit LIVE du morceau) se coupent / se remettent en direct. Haut = matrice stems x blocs qui suit la lecture
//                 (appui = aller à ce bloc, en gardant la place dans la mesure), rangée 5 = ON/OFF + SOLO, 6 = hot cues,
//                 7 = boucle + sauts, 8 = CUE PLAY SYNC CASQUE DEBUT MASTER QUANTIZE SLIP. Scènes 1-4 = couper tant que tenu.
//  PAGE VOIX (SESSION une 2e fois) : les 64 pads = chops de la voix : rangées 1-4 = 32 phrases, 5-8 = 32 mots, calés sur
//                 la grille (1/16 par défaut), une seule voix (un chop coupe le précédent). Scènes 1-3 : grille, TENU / ENTIER, stop.
//  BOUTONS DE SCÈNE : 1-4 = stop du stem de la rangée (SHIFT = tout de suite), 5 = stop LIVE, 6 = LIVE au casque,
//                     7 = Beat FX ON, 8 = suivre la tonalité du set
//  PAGE LIVE (encodeurs) : volume des 4 stems, volume et filtre de la voie LIVE, volume du synthé, choix du synthé
//  BOUTONS DU BAS (page LIVE) : lancer toute la section (tous les stems de la colonne)
//  NEW : charger en LIVE le morceau sous le curseur de la bibliothèque (préparation automatique) ; SHIFT = celui du deck MASTER
//  Tout le reste (encodeurs des autres pages, crossfader, tempo, bibliothèque, decks) reste en mode DJ.
#include "Push2Controller.h"
#include "Push2Common.h"
#include "../Live/LiveSet.h"

namespace pushdj
{
    using namespace push2;

    namespace
    {
        juce::String bottomName (int m)
        {
            switch (m)
            {
                case 0:  return L ("CLAVIER", "KEYS");
                case 1:  return L ("MOTS", "WORDS");
                case 2:  return L ("CHOP AU CLAVIER", "KEYS CHOP");
                default: return L ("ACCORDS", "CHORDS");
            }
        }

        // notes d'une gamme naturelle (majeure / mineure) au degré d (peut dépasser 7)
        int degreeNote (int base, bool minor, int d)
        {
            static const int maj[] = { 0, 2, 4, 5, 7, 9, 11 }, mnr[] = { 0, 2, 3, 5, 7, 8, 10 };
            const int o = d / 7, k = d % 7;
            return base + 12 * o + (minor ? mnr[k] : maj[k]);
        }

        juce::String chordName (int k)
        {
            if (k < 0) return "-";
            static const char* n[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            return juce::String (n[k % 12]) + (k >= 12 ? "m" : "");
        }
    }

    //==============================================================================
    void Push2Controller::setLiveMode (bool on)
    {
        if (on == liveMode.load()) return;
        liveMode = on;
        liveVox = false;
        liveStems = false;
        if (auto* ls = studio.liveSet.get(); ls != nullptr && ! on) ls->voxStopAll();
        // notes encore tenues : relâchées
        for (int pad = 0; pad < 64; ++pad)
            for (auto& nt : liveHeld[(size_t) pad])
                if (nt >= 0) { studio.playLive (liveHeldCh[(size_t) pad], juce::MidiMessage::noteOff (1, nt)); nt = -1; }
        if (on)
        {
            screen = Screen::DJ;
            if (djPage != 13) livePrevPage = djPage;
            djPage = 13;
            auto* ls = studio.liveSet.get();
            if (ls == nullptr || ls->kit() == nullptr)
                flash (L ("MODE LIVE : aucun kit.  BROWSE + fleches = choisir un morceau, puis NEW = le charger en LIVE", "LIVE MODE: no kit.  BROWSE + arrows = pick a track, then NEW = load it in LIVE"));
            else
                flash (L ("MODE LIVE : ", "LIVE MODE: ") + ls->kit()->title + L ("   haut = sections des stems, bas = ", "   top = stem sections, bottom = ") + bottomName (liveBottom.load()) + L ("   (SESSION = retour DJ)", "   (SESSION = back to DJ)"));
        }
        else
        {
            if (djPage == 13) djPage = livePrevPage;
            flash (L ("Pads DJ", "DJ pads"));
        }
    }

    //==============================================================================
    // Notes des rangées du bas (calculées sur le thread de messages, lues par le thread MIDI)
    void Push2Controller::liveUpdateMapping()
    {
        auto* ls = studio.liveSet.get();
        const int mode = liveBottom.load();
        const int synth = ls != nullptr ? ls->synthChannelId() : -1;
        const int chops = ls != nullptr ? ls->chopsChannelId() : -1;
        const int nChops = ls != nullptr && ls->kit() != nullptr ? ls->kit()->numChops : 0;
        const int key = ls != nullptr && ls->heardKey() >= 0 ? ls->heardKey() : studio.setKey();
        const int root = key >= 0 ? key % 12 : scaleRoot;
        const bool minor = key >= 0 ? Keys::isMinor (key) : false;
        const int base = 12 * (octave + 2) + root;
        for (int pad = 0; pad < 64; ++pad)
        {
            const int r = padRowTop (pad), c = padCol (pad), rb = 7 - r;
            std::array<int, 4> notes { -1, -1, -1, -1 };
            int ch = -1;
            if (r >= 4)
            {
                if (mode == 0) { notes[0] = scaleNoteForPad (rb, c); ch = synth; }
                else if (mode == 1) { juce::ignoreUnused (chops, nChops); }     // MOTS : chops de la voix (pas de notes)
                else if (mode == 2) notes[0] = scaleNoteForPad (rb, c);         // CHOP AU CLAVIER : hauteur seulement
                else
                {
                    ch = synth;
                    const int d = c;     // I..VII, puis I à l'octave
                    switch (rb)
                    {
                        case 0: notes = { degreeNote (base, minor, d), degreeNote (base, minor, d + 2), degreeNote (base, minor, d + 4), -1 }; break;
                        case 1: notes = { degreeNote (base, minor, d), degreeNote (base, minor, d + 2), degreeNote (base, minor, d + 4), degreeNote (base, minor, d + 6) }; break;
                        case 2: notes = { degreeNote (base, minor, d) + 12, degreeNote (base, minor, d + 2) + 12, degreeNote (base, minor, d + 4) + 12, -1 }; break;
                        default: notes = { degreeNote (base, minor, d) - 12, degreeNote (base, minor, d + 4) - 12, degreeNote (base, minor, d), -1 }; break;
                    }
                }
            }
            for (int k = 0; k < 4; ++k) livePadNotes[(size_t) (pad * 4 + k)] = notes[(size_t) k] >= 0 ? juce::jlimit (0, 127, notes[(size_t) k]) : -1;
            livePadCh[(size_t) pad] = ch;
        }
    }

    //==============================================================================
    // PADS (thread MIDI : latence minimale)
    bool Push2Controller::liveFastPad (int pad, int vel)
    {
        auto* ls = studio.liveSet.get();
        if (ls == nullptr) return true;
        const int r = padRowTop (pad), c = padCol (pad);
        const bool down = vel > 0;
        liveDown[(size_t) pad] = down;
        // page STEMS : hot cues et ON / OFF des stems tout de suite (thread MIDI), le reste sur le thread de messages
        if (liveStems.load())
        {
            studio.touchDeck (liveDeck.load());          // touch strip = tempo de ce deck
            auto& deck = studio.dj.deck (liveDeck.load());
            if (r == 5)
            {
                if (down) deck.hotCue (c, shiftAtomic.load());
                else deck.hotCueUp (c);
            }
            else if (r == 4 && c < 4 && ! shiftAtomic.load())
            {
                if (down) deck.stemOn[(size_t) c] = ! deck.stemOn[(size_t) c].load();
            }
            else juce::MessageManager::callAsync ([this, pad, down] { stemsPad (pad, down); });
            return true;
        }
        // page VOIX : chaque pad = un chop (rangées 1-4 phrases, 5-8 mots) ; relâché = fin (mode TENU)
        if (liveVox.load())
        {
            const int slot = r * 8 + c;
            if (down)
            {
                if (! ls->voxPlay (slot, shiftAtomic.load()))
                    juce::MessageManager::callAsync ([this] { flash (L ("VOIX : pas de chop ici", "VOCALS: no chop here")); });
            }
            else ls->voxRelease (slot);
            return true;
        }
        if (r >= 4 && (liveBottom.load() == 1 || liveBottom.load() == 2))
        {
            if (liveBottom.load() == 1)
            {
                const int slot = live::numVoxPerKind + (r - 4) * 8 + c;
                if (down) ls->voxPlay (slot, shiftAtomic.load());
                else ls->voxRelease (slot);
            }
            else
            {
                // CHOP AU CLAVIER : le dernier chop joué, transposé (fondamentale du kit en bas à gauche = hauteur d'origine)
                const int nt = livePadNotes[(size_t) (pad * 4)].load();
                const auto* kit = ls->kit();
                const int key = ls->heardKey() >= 0 ? ls->heardKey() : studio.setKey();
                const int root = key >= 0 ? key % 12 : scaleRoot;
                const int semis = nt >= 0 ? nt - (12 * (octave + 2) + root) : 0;
                juce::ignoreUnused (kit);
                if (down)
                {
                    if (! ls->voxPlayPitched (1000 + pad, juce::jlimit (-24, 24, semis), shiftAtomic.load()))
                        juce::MessageManager::callAsync ([this] { flash (L ("CHOP AU CLAVIER : jouez d'abord un chop (page VOIX ou MOTS)", "KEYS CHOP: play a chop first (VOCALS or WORDS page)")); });
                }
                else ls->voxRelease (1000 + pad);
            }
            return true;
        }
        if (r < 4)
        {
            if (! down) return true;
            const bool now = shiftAtomic.load();
            if (! now && ls->playingSection (r) == c && ls->queuedSection (r) == -1) ls->stop (r, false);   // même pad : arrêt à la mesure
            else if (! ls->launch (r, c, now))
                juce::MessageManager::callAsync ([this, r] { flash (live::stemName (r) + L (" : rien dans cette section", ": nothing in this section")); });
            return true;
        }
        // rangées du bas : notes (clavier, chops, accords)
        auto& held = liveHeld[(size_t) pad];
        if (down)
        {
            const int ch = livePadCh[(size_t) pad].load();
            if (ch < 0) return true;
            const float v = accent ? 1.0f : std::pow (vel / 127.0f, velocityCurve);
            for (int k = 0; k < 4; ++k)
            {
                const int nt = livePadNotes[(size_t) (pad * 4 + k)].load();
                if (nt < 0) continue;
                studio.playLive (ch, juce::MidiMessage::noteOn (1, nt, juce::jlimit (0.05f, 1.0f, v * (k == 0 ? 1.0f : 0.85f))));
                held[(size_t) k] = nt;
            }
            liveHeldCh[(size_t) pad] = ch;
        }
        else
        {
            for (auto& nt : held)
                if (nt >= 0) { studio.playLive (liveHeldCh[(size_t) pad], juce::MidiMessage::noteOff (1, nt)); nt = -1; }
        }
        return true;
    }

    //==============================================================================
    // BOUTONS
    bool Push2Controller::liveOnButton (int cc, bool down)
    {
        if (cc == Session)
        {
            if (! down) return true;
            // DJ -> LIVE (sections) -> VOIX (chops) -> STEMS (morceau du deck) -> DJ ; SHIFT + SESSION = retour direct au DJ
            if (! liveMode.load()) setLiveMode (true);
            else if (shift) setLiveMode (false);
            else if (screen != Screen::DJ || djPage != 13) { screen = Screen::DJ; djPage = 13; flash (liveStems.load() ? L ("Page STEMS", "STEMS page") : liveVox.load() ? L ("Page VOIX", "VOCALS page") : L ("Page LIVE", "LIVE page")); }
            else if (liveVox.load()) { liveVox = false; setStemsPage(); }
            else if (! liveStems.load())
            {
                auto* lsv = studio.liveSet.get();
                const auto* k = lsv != nullptr ? lsv->kit() : nullptr;
                liveVox = true;
                flash (k == nullptr || k->vox.empty() ? L ("VOIX : aucun chop (chargez un kit LIVE)", "VOCALS: no chops (load a LIVE kit)")
                                                       : L ("VOIX : ", "VOCALS: ") + juce::String (k->voxCount (0)) + L (" phrases (haut), ", " phrases (top), ") + juce::String (k->voxCount (1))
                                                         + L (" mots (bas)   grille ", " words (bottom)   grid ") + LiveSet::voxQuantName (lsv->voxQuant.load())
                                                         + (lsv->voxGate.load() ? L (", TENU", ", GATE") : L (", ENTIER", ", FULL")) + L ("   (SESSION = page STEMS)", "   (SESSION = STEMS page)"));
            }
            else setLiveMode (false);
            return true;
        }
        if (! liveMode.load()) return false;
        auto* ls = studio.liveSet.get();
        if (cc >= LowerRow && cc <= LowerRow + 7 && screen == Screen::DJ && djPage == 13) { if (down) liveOnLower (cc - LowerRow, true); return true; }
        if (cc >= Scene1 && cc <= Scene1 + 3 && liveStems.load())
        {
            // page STEMS : scènes 1-4 = le stem de la rangée coupé tant que le bouton est tenu
            studio.touchDeck (liveDeck.load());
            studio.dj.deck (liveDeck.load()).stemOn[(size_t) (cc - Scene1)] = ! down;
            return true;
        }
        if (cc >= Scene1 && cc <= Scene1 + 7) { if (down) liveOnScene (cc - Scene1); return true; }
        if (! down) return false;
        if (cc == New && liveStems.load())
        {
            // page STEMS : prépare les stems du morceau du deck
            if (ls == nullptr) return true;
            auto t = studio.dj.deck (liveDeck.load()).getTrack();
            if (t == nullptr || ! t->file.existsAsFile()) { flash (L ("STEMS : chargez d'abord un morceau sur le deck", "STEMS: load a track on the deck first")); return true; }
            if (LiveKit::exists (t->file)) { flash (L ("STEMS : ", "STEMS: ") + ls->deckStemsState (liveDeck.load())); return true; }
            ls->prepare (t->file);
            return true;
        }
        switch (cc)
        {
            case Layout:
            {
                const bool hasChops = ls != nullptr && ls->kit() != nullptr && ! ls->kit()->vox.empty();
                int m = (liveBottom.load() + 1) % 4;
                if ((m == 1 || m == 2) && ! hasChops) m = 3;
                liveBottom = m;
                liveUpdateMapping();
                flash (L ("Rangees du bas : ", "Bottom rows: ") + bottomName (m)
                       + (m == 0 ? L ("  (dans la gamme ; OCTAVE = hauteur)", "  (in scale; OCTAVE = pitch)") : m == 1 ? L ("  (32 mots de la voix, cales sur la grille)", "  (32 vocal words, on the grid)")
                          : m == 2 ? L ("  (le dernier chop joue, transpose dans la gamme)", "  (last chop played, transposed in scale)") : L ("  (I a VII : triades, 7e, octave, basse+quinte)", "  (I to VII: triads, 7th, octave, bass+fifth)")));
                return true;
            }
            case OctaveUp: case OctaveDown:
                octave = juce::jlimit (0, 7, octave + (cc == OctaveUp ? 1 : -1));
                liveUpdateMapping();
                flash ("Octave " + juce::String (octave - 1));
                return true;
            case New:
            {
                if (ls == nullptr) return true;
                juce::File f;
                if (shift)
                {
                    const int m = studio.dj.masterDeck.load();
                    if (m >= 0) if (auto t = studio.dj.deck (m).getTrack()) f = t->file;
                    if (f == juce::File()) { flash (L ("Aucun deck MASTER", "No MASTER deck")); return true; }
                }
                else f = studio.library->entry (studio.library->cursor.load()).file;
                if (! f.existsAsFile()) { flash (L ("Choisissez un morceau (BROWSE + fleches)", "Pick a track (BROWSE + arrows)")); return true; }
                if (LiveKit::exists (f)) flash (L ("LIVE : chargement de ", "LIVE: loading ") + f.getFileNameWithoutExtension() + "...");
                ls->load (f);
                return true;
            }
            default: return false;
        }
    }

    bool Push2Controller::liveOnScene (int i)
    {
        auto* ls = studio.liveSet.get();
        if (ls == nullptr) return true;
        auto& le = ls->engine();
        if (liveStems.load() && i >= 4)
        {
            const int d = liveDeck.load();
            if (i == 4) { ls->allDeckStems (d); flash (L ("STEMS : tous les stems", "STEMS: all stems")); }
            else if (i == 5 || i == 6)
            {
                liveDeck = i - 5;
                studio.touchDeck (i - 5);
                flash (L ("STEMS : deck ", "STEMS: deck ") + juce::String (i == 5 ? "A" : "B") + "  -  " + ls->deckStemsState (i - 5));
            }
            else
            {
                studio.dj.fxOn = ! studio.dj.fxOn.load();
                flash ("FX " + beatFxName ((BeatFxType) studio.dj.fxType.load()) + " > " + DJEngine::fxTargetName (studio.dj.fxTarget.load()) + (studio.dj.fxOn ? "  ON" : "  OFF"));
            }
            return true;
        }
        if (liveVox.load() && i < 3)
        {
            if (i == 0)
            {
                ls->voxQuant = (ls->voxQuant.load() + 1) % 4;
                flash (L ("VOIX : grille ", "VOCALS: grid ") + LiveSet::voxQuantName (ls->voxQuant.load()) + (ls->voxQuant.load() == 0 ? L ("  (le chop part tout de suite)", "  (chop starts right away)") : juce::String()));
            }
            else if (i == 1)
            {
                ls->voxGate = ! ls->voxGate.load();
                flash (ls->voxGate.load() ? L ("VOIX : TENU (le chop s'arrete quand on lache le pad)", "VOCALS: GATE (chop stops when you release the pad)") : L ("VOIX : ENTIER (le chop va jusqu'au bout)", "VOCALS: FULL (chop plays to the end)"));
            }
            else { ls->voxStopAll(); flash (L ("VOIX : stop des chops", "VOCALS: chops stopped")); }
            return true;
        }
        switch (i)
        {
            case 0: case 1: case 2: case 3:
                ls->stop (i, shift);
                flash ("Stop " + live::stemName (i) + (shift ? juce::String() : L (" a la mesure", " on the bar")));
                break;
            case 4: ls->stopAll (shift); flash (shift ? L ("LIVE : tout s'arrete", "LIVE: all stopped") : L ("LIVE : tout s'arrete a la mesure", "LIVE: all stop on the bar")); break;
            case 5:
                if (shift) { le.pfl = ! le.pfl.load(); le.cueOnly = false; }
                else { const bool on = ! (le.pfl.load() && le.cueOnly.load()); le.pfl = on; le.cueOnly = on; }
                flash (le.cueOnly.load() ? L ("LIVE au CASQUE SEUL (hors salle)  -  re-appui = retour en salle", "LIVE in PHONES ONLY (off the main)  -  press again = back to main")
                                         : le.pfl.load() ? L ("LIVE au casque + en salle", "LIVE in phones + main") : L ("LIVE en salle", "LIVE on main"));
                break;
            case 6:
                studio.dj.fxOn = ! studio.dj.fxOn.load();
                flash ("FX " + beatFxName ((BeatFxType) studio.dj.fxType.load()) + " > " + DJEngine::fxTargetName (studio.dj.fxTarget.load()) + (studio.dj.fxOn ? "  ON" : "  OFF"));
                break;
            default:
                ls->keyFollow = ! ls->keyFollow.load();
                flash (ls->keyFollow ? L ("LIVE suit la tonalite du deck MASTER", "LIVE follows the MASTER deck's key") : L ("LIVE dans sa tonalite d'origine", "LIVE in its original key"));
                break;
        }
        return true;
    }

    void Push2Controller::liveOnLower (int i, bool down)
    {
        auto* ls = studio.liveSet.get();
        if (down && ls != nullptr && liveStems.load())
        {
            const int b = stemsFirstBlock() + i;
            studio.touchDeck (liveDeck.load());
            ls->deckJumpToBlock (liveDeck.load(), b);
            return;
        }
        if (! down || ls == nullptr || ls->kit() == nullptr) return;
        const auto& name = ls->kit()->sectionNames[(size_t) i];
        if (name.isEmpty()) return;
        ls->launchSection (i, shift);
        flash ("Section " + live::sectionDisplayName (name) + (shift ? L (" : tout de suite", ": right away") : L (" : a la mesure", ": on the bar")));
    }

    //==============================================================================
    // ENCODEURS (page LIVE)
    void Push2Controller::liveParam (int index, int delta, juce::String* label, juce::String* value, float* norm, bool* bipolar)
    {
        if (liveStems.load()) { stemsParam (index, delta, label, value, norm, bipolar); return; }
        auto* ls = studio.liveSet.get();
        juce::String L, V; float N = 0; bool B = false;
        const int slot = 13 * 8 + index;
        if (ls != nullptr)
        {
            auto& le = ls->engine();
            auto fader = [&] (std::atomic<float>& v, const juce::String& name, float def)
            {
                if (delta) v = detent (slot, v.load(), juce::jlimit (0.0f, 1.0f, v.load() + fine (delta) * (shift ? 0.002f : 0.008f)), def);
                L = name; N = v.load(); V = juce::String (juce::roundToInt (N * 100)) + " %";
            };
            if (index < 4) fader (le.stem (index).fader, live::stemName (index), 0.8f);
            else if (index == 4) fader (le.fader, pushdj::L ("VOLUME LIVE", "LIVE VOLUME"), 0.8f);
            else if (index == 5)
            {
                if (delta) le.filter = detent (slot, le.filter.load(), juce::jlimit (-1.0f, 1.0f, le.filter.load() + fine (delta) * (shift ? 0.003f : 0.012f)), 0.0f);
                const float f = le.filter.load();
                L = pushdj::L ("FILTRE LIVE", "LIVE FILTER"); B = true; N = (f + 1.0f) * 0.5f;
                V = std::abs (f) < 0.01f ? juce::String ("--") : (f < 0 ? "LPF " : "HPF ") + juce::String (juce::roundToInt (std::abs (f) * 100));
            }
            else if (index == 6)
            {
                L = pushdj::L ("SYNTHE VOL", "SYNTH VOL");
                if (auto* ch = project.channelById (ls->synthChannelId()))
                {
                    if (delta) ch->volume = detent (slot, ch->volume, juce::jlimit (0.0f, 1.0f, ch->volume + fine (delta) * (shift ? 0.002f : 0.008f)), 0.78f);
                    N = ch->volume; V = juce::String (juce::roundToInt (N * 100)) + " %";
                }
                else V = "-";
            }
            else
            {
                L = pushdj::L ("SYNTHE", "SYNTH");
                if (delta)
                {
                    liveSynthAccum += delta;
                    if (std::abs (liveSynthAccum) >= 6)
                    {
                        const auto items = studio.instrumentItems();
                        int idx = -1;
                        for (int k = 0; k < (int) items.size(); ++k) if (items[(size_t) k].name == ls->synthName() || items[(size_t) k].desc.name == ls->synthName()) idx = k;
                        // le Sampler n'a pas sa place ici : on le saute
                        const int n = (int) items.size();
                        int next = idx;
                        for (int tries = 0; tries < n; ++tries)
                        {
                            next = ((next < 0 ? 0 : next) + (liveSynthAccum > 0 ? 1 : n - 1)) % n;
                            if (items[(size_t) next].id != "pushdj.sampler") break;
                        }
                        liveSynthAccum = 0;
                        if (juce::isPositiveAndBelow (next, n)) { ls->setSynth (next); flash (pushdj::L ("SYNTHE de surcouche : ", "Layer SYNTH: ") + items[(size_t) next].name); }
                    }
                }
                V = ls->synthName();
                N = 0.0f;
            }
        }
        if (label != nullptr) *label = L;
        if (value != nullptr) *value = V;
        if (norm != nullptr) *norm = N;
        if (bipolar != nullptr) *bipolar = B;
    }

    //==============================================================================
    // LEDS
    void Push2Controller::liveLeds()
    {
        if (liveStems.load()) { stemsLeds(); return; }
        liveUpdateMapping();
        auto* ls = studio.liveSet.get();
        const LiveKit* kit = ls != nullptr ? ls->kit() : nullptr;
        const int mode = liveBottom.load();
        const int chord = ls != nullptr ? ls->currentChord() : -1;
        std::array<bool, 12> chordPc {};
        if (chord >= 0)
        {
            const int r = chord % 12;
            chordPc[(size_t) r] = chordPc[(size_t) ((r + (chord >= 12 ? 3 : 4)) % 12)] = chordPc[(size_t) ((r + 7) % 12)] = true;
        }
        const int key = ls != nullptr && ls->heardKey() >= 0 ? ls->heardKey() : studio.setKey();
        const auto keyCol = Keys::colour (key);
        const int vPlay = ls != nullptr ? ls->voxPlayingSlot() : -1, vQueue = ls != nullptr ? ls->voxQueuedSlot() : -1;
        // couleur d'un chop : phrases jaunes, mots orange ; une section sur deux plus sombre (repère)
        auto voxLed = [&] (int slot, int& col, int& anim)
        {
            const auto* v = kit != nullptr ? kit->voxSlot (slot) : nullptr;
            if (v == nullptr) { col = BLACK; return; }
            const auto base = slot < live::numVoxPerKind ? live::stemColour (2) : juce::Colour (0xffff8a2a);
            col = colourIndex (base, v->section >= 0 && v->section % 2 == 1 ? 1 : 0);
            if (slot == vQueue) { col = colourIndex (base, 0); anim = PULSE_8TH; }
            if (slot == vPlay) col = WHITE;
        };
        for (int pad = 0; pad < 64; ++pad)
        {
            const int r = padRowTop (pad), c = padCol (pad);
            int col = BLACK, anim = 0;
            if (liveVox.load()) { voxLed (r * 8 + c, col, anim); setPadLed (pad, col, anim); continue; }
            if (r >= 4 && mode == 1) { voxLed (live::numVoxPerKind + (r - 4) * 8 + c, col, anim); setPadLed (pad, col, anim); continue; }
            if (r < 4)
            {
                if (kit != nullptr && ! kit->clips[(size_t) r][(size_t) c].isEmpty())
                {
                    const auto sc = live::stemColour (r);
                    const int pl = ls->playingSection (r), q = ls->queuedSection (r);
                    if (q == c) { col = colourIndex (sc, 0); anim = PULSE_8TH; }                     // part à la mesure
                    else if (pl == c && q == -2) { col = colourIndex (sc, 0); anim = BLINK_8TH; }    // s'arrête à la mesure
                    else if (pl == c) col = liveDown[(size_t) pad].load() ? WHITE : colourIndex (sc, 0);
                    else col = colourIndex (sc, 1);
                }
            }
            else
            {
                const int nt = livePadNotes[(size_t) (pad * 4)].load();
                const bool pressed = liveDown[(size_t) pad].load();
                if (nt >= 0 && (livePadCh[(size_t) pad].load() >= 0 || mode == 2))
                {
                    if (pressed) col = GREEN;
                    else if (mode == 0)
                        col = isRoot (nt) || (key >= 0 && nt % 12 == key % 12) ? colourIndex (keyCol, 0)
                            : chordPc[(size_t) (nt % 12)] ? WHITE : WDIM;
                    else if (mode == 2)
                        col = isRoot (nt) || (key >= 0 && nt % 12 == key % 12) ? colourIndex (live::stemColour (2), 0)
                            : chordPc[(size_t) (nt % 12)] ? WHITE : WDIM;
                    else col = (c == 0 || c == 7) ? colourIndex (keyCol, 0) : (c == 3 || c == 4) ? colourIndex (live::stemColour (3), 0) : colourIndex (live::stemColour (3), 1);
                }
            }
            setPadLed (pad, col, anim);
        }
    }

    int Push2Controller::liveLowerLed (int i)
    {
        if (liveStems.load()) return stemsLowerLed (i);
        auto* ls = studio.liveSet.get();
        const LiveKit* kit = ls != nullptr ? ls->kit() : nullptr;
        if (kit == nullptr || kit->sectionNames[(size_t) i].isEmpty()) return BLACK;
        for (int s = 0; s < live::numStems; ++s) if (ls->playingSection (s) == i) return WHITE;
        return LGRAY;
    }

    void Push2Controller::liveSceneLeds()
    {
        auto* ls = studio.liveSet.get();
        if (ls == nullptr) return;
        if (liveStems.load()) { stemsSceneLeds(); return; }
        auto& le = ls->engine();
        const bool blink = (juce::Time::getMillisecondCounter() / 300) % 2 == 0;
        bool any = false;
        for (int s = 0; s < live::numStems; ++s)
        {
            const bool pl = ls->playingSection (s) >= 0;
            any |= pl;
            setCcLed (Scene1 + s, colourIndex (live::stemColour (s), pl ? 0 : 1));
        }
        if (liveVox.load())
        {
            setCcLed (Scene1 + 0, ls->voxQuant.load() == 0 ? DGRAY : WHITE);
            setCcLed (Scene1 + 1, ls->voxGate.load() ? GREEN : YELLOW);
            setCcLed (Scene1 + 2, ls->voxPlayingSlot() >= 0 ? RED : RED_DIM);
        }
        setCcLed (Scene1 + 4, any ? RED : RED_DIM);
        setCcLed (Scene1 + 5, le.pfl.load() ? (le.cueOnly.load() && ! blink ? WDIM : YELLOW) : DGRAY);
        setCcLed (Scene1 + 6, studio.dj.fxOn ? RED : RED_DIM);
        setCcLed (Scene1 + 7, ls->keyFollow.load() ? GREEN : DGRAY);
    }

    //==============================================================================
    // ÉCRAN (page LIVE) : grille 4 stems x 8 sections, alignée sur les boutons du bas
    void Push2Controller::liveRender (juce::Graphics& g)
    {
        if (liveStems.load()) { stemsRender (g); return; }
        auto* ls = studio.liveSet.get();
        const LiveKit* kit = ls != nullptr ? ls->kit() : nullptr;
        const juce::String state = ls != nullptr ? ls->stateText() : juce::String();
        if (kit == nullptr)
        {
            g.setColour (juce::Colours::white); g.setFont (font (17.0f, true));
            g.drawText (L ("MODE LIVE", "LIVE MODE"), 0, 60, 960, 22, juce::Justification::centred);
            g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (13.0f));
            g.drawFittedText (state.isNotEmpty() ? state
                              : L ("BROWSE + fleches : choisir un morceau, puis NEW = le charger en LIVE (stems + sections, ~20 s la 1re fois).  SHIFT + NEW = le morceau du deck MASTER", "BROWSE + arrows: pick a track, then NEW = load it in LIVE (stems + sections, ~20 s the 1st time).  SHIFT + NEW = the MASTER deck's track"),
                              20, 86, 920, 36, juce::Justification::centred, 2);
            return;
        }
        if (liveVox.load()) { voxRender (g); return; }
        // grille
        for (int s = 0; s < live::numStems; ++s)
        {
            const int y = 57 + s * 16;
            const auto sc = live::stemColour (s);
            const int pl = ls->playingSection (s), q = ls->queuedSection (s);
            for (int c = 0; c < live::numSections; ++c)
            {
                const auto& clip = kit->clips[(size_t) s][(size_t) c];
                const juce::Rectangle<float> r ((float) (c * 120 + 4), (float) y, 112.0f, 14.0f);
                if (clip.isEmpty()) { g.setColour (juce::Colour (0xff1a1d21)); g.fillRoundedRectangle (r, 2.0f); continue; }
                const bool playing = pl == c;
                g.setColour (playing ? sc : sc.withAlpha (0.22f));
                g.fillRoundedRectangle (r, 2.0f);
                if (playing)
                {
                    const float p = (float) ls->engine().loopProgress (s);
                    g.setColour (juce::Colours::black.withAlpha (0.35f));
                    g.fillRect (r.getX() + r.getWidth() * p, r.getY(), 2.0f, r.getHeight());
                }
                if (q == c || (playing && q == -2))
                {
                    g.setColour (juce::Colours::white);
                    g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.5f);
                }
                g.setColour (playing ? juce::Colours::black : sc.brighter (0.4f));
                g.setFont (font (10.0f, playing));
                g.drawText ((c == 0 ? live::stemName (s) + "  " : juce::String()) + juce::String (clip.bars) + L (" mes.", " bars"),
                            r.toNearestInt().reduced (4, 0), juce::Justification::centredLeft);
            }
        }
        // barre d'état
        {
            const int hk = ls->heardKey();
            const int sh = ls->shift();
            juce::String info;
            info << "LIVE  " << kit->title << (kit->artist.isNotEmpty() ? " - " + kit->artist : juce::String())
                 << "   |   " << Keys::name (hk) << " (" << Keys::camelot (hk) << ")"
                 << (sh != 0 ? "  " + juce::String (sh > 0 ? "+" : "") + juce::String (sh) + L (" dt", " st") : juce::String())
                 << (ls->keyFollow.load() ? juce::String() : L ("  ton fixe", "  key locked"))
                 << L ("   |   accord ", "   |   chord ") << chordName (ls->currentChord())
                 << L ("   |   bas : ", "   |   bottom: ") << bottomName (liveBottom.load()) << "  oct " << (octave - 1)
                 << L ("   |   synthe : ", "   |   synth: ") << ls->synthName();
            auto& le = ls->engine();
            if (le.pfl.load()) info << (le.cueOnly.load() ? L ("   |   CASQUE SEUL", "   |   PHONES ONLY") : L ("   |   CASQUE", "   |   PHONES"));
            if (state.isNotEmpty()) info = state;
            g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (11.0f, true));
            g.drawFittedText (info, 6, 124, 948, 14, juce::Justification::centredLeft, 1, 0.7f);
        }
        // boutons du bas : les sections
        for (int c = 0; c < live::numSections; ++c)
        {
            const auto& name = kit->sectionNames[(size_t) c];
            if (name.isEmpty()) continue;
            bool on = false;
            for (int s = 0; s < live::numStems; ++s) on |= ls->playingSection (s) == c;
            auto r = juce::Rectangle<int> (c * 120 + 4, 142, 112, 17);
            if (on) { g.setColour (juce::Colours::white); g.fillRoundedRectangle (r.toFloat(), 3.0f); g.setColour (juce::Colours::black); }
            else g.setColour (juce::Colour (0xffc8ccd0));
            g.setFont (font (12.5f, true));
            g.drawFittedText (live::sectionDisplayName (name).toUpperCase(), r, juce::Justification::centred, 1);
        }
    }

    // ÉCRAN (page VOIX) : le morceau en frise, chaque chop à sa place (phrases en haut, mots en bas), celui qui joue en blanc
    void Push2Controller::voxRender (juce::Graphics& g)
    {
        auto* ls = studio.liveSet.get();
        const LiveKit* kit = ls->kit();
        const double dur = std::max (1.0, kit->duration);
        const int vPlay = ls->voxPlayingSlot(), vSel = ls->voxSelected.load();
        for (int kind = 0; kind < 2; ++kind)
        {
            const int y = 60 + kind * 30;
            g.setColour (juce::Colour (0xff15181c)); g.fillRect (90, y, 864, 24);
            g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (11.0f, true));
            g.drawText (kind == 0 ? juce::String ("PHRASES  1-4") : L ("MOTS  5-8", "WORDS  5-8"), 4, y, 84, 24, juce::Justification::centredLeft);
            const auto base = kind == 0 ? live::stemColour (2) : juce::Colour (0xffff8a2a);
            for (int k = 0; k < live::numVoxPerKind; ++k)
            {
                const int slot = kind * live::numVoxPerKind + k;
                const auto* v = kit->voxSlot (slot);
                if (v == nullptr) continue;
                const float x0 = 90.0f + 864.0f * (float) (v->start / dur), w = std::max (2.0f, 864.0f * (float) (v->len / dur));
                g.setColour (slot == vPlay ? juce::Colours::white : base.withAlpha (slot == vSel ? 0.95f : 0.55f));
                g.fillRect (x0, (float) y + 2, w, 20.0f);
            }
        }
        // sections en repère
        for (int c = 0; c < live::numSections; ++c)
        {
            const auto& cl = kit->clips[2][(size_t) c];
            if (cl.isEmpty()) continue;
            const float x0 = 90.0f + 864.0f * (float) (kit->barStart (cl.startBar) / dur);
            g.setColour (juce::Colour (0x55ffffff)); g.fillRect (x0, 56.0f, 1.0f, 60.0f);
        }
        juce::String info;
        info << L ("VOIX  ", "VOCALS  ") << kit->title << L ("   |   grille ", "   |   grid ") << LiveSet::voxQuantName (ls->voxQuant.load())
             << (ls->voxGate.load() ? L ("  TENU", "  GATE") : L ("  ENTIER", "  FULL"))
             << "   |   " << kit->voxCount (0) << " phrases, " << kit->voxCount (1) << L (" mots", " words")
             << L ("   |   chop au clavier : ", "   |   keys chop: ") << (vSel >= 0 ? (vSel < live::numVoxPerKind ? "phrase " + juce::String (vSel + 1) : L ("mot ", "word ") + juce::String (vSel - live::numVoxPerKind + 1)) : juce::String ("-"))
             << L ("   |   SCENES 1 grille  2 tenu/entier  3 stop", "   |   SCENES 1 grid  2 gate/full  3 stop");
        g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (11.0f, true));
        g.drawFittedText (info, 6, 124, 948, 14, juce::Justification::centredLeft, 1, 0.7f);
        for (int c = 0; c < live::numSections; ++c)
        {
            const auto& name = kit->sectionNames[(size_t) c];
            if (name.isEmpty()) continue;
            g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (12.5f, true));
            g.drawFittedText (live::sectionDisplayName (name).toUpperCase(), juce::Rectangle<int> (c * 120 + 4, 142, 112, 17), juce::Justification::centred, 1);
        }
    }

    void Push2Controller::liveHelp (juce::Graphics& g)
    {
        g.fillAll (juce::Colour (0xff0c0e10));
        auto line = [&] (int y, const juce::String& k, const juce::String& v)
        {
            g.setColour (juce::Colour (0xffe8a33d)); g.setFont (font (11.0f, true));
            g.drawText (k, 6, y, 120, 13, juce::Justification::centredLeft);
            g.setColour (juce::Colours::white); g.setFont (font (11.0f));
            g.drawFittedText (v, 126, y, 830, 13, juce::Justification::centredLeft, 1, 0.75f);
        };
        g.setColour (juce::Colours::white); g.setFont (font (15.0f, true));
        g.drawText (L ("AIDE MODE LIVE", "LIVE MODE HELP"), 6, 2, 400, 18, juce::Justification::centredLeft);
        int y = 24;
        line (y, L ("PADS rang 1-4", "PADS rows 1-4"), L ("DRUMS / BASSE / VOIX / SYNTHES x 8 sections : appui = part a la mesure (SHIFT = tout de suite), re-appui = stop a la mesure", "DRUMS / BASS / VOCALS / SYNTHS x 8 sections: press = starts on the bar (SHIFT = right away), press again = stop on the bar")); y += 14;
        line (y, L ("PADS rang 5-8", "PADS rows 5-8"), L ("CLAVIER dans la gamme (blanc = accord joue)  |  LAYOUT : MOTS de la voix  |  CHOP AU CLAVIER (dernier chop, transpose)  |  ACCORDS", "KEYS in scale (white = chord playing)  |  LAYOUT: vocal WORDS  |  KEYS CHOP (last chop, transposed)  |  CHORDS")); y += 14;
        line (y, L ("PAGE STEMS", "STEMS PAGE"), L ("SESSION une 3e fois : morceau du deck + stems ON/OFF ; haut = matrice qui suit (appui = y aller), 5 = ON/OFF SOLO, 6 cues, 7 boucle/sauts, 8 transport", "SESSION a 3rd time: deck track + stems ON/OFF; top = following matrix (press = go there), 5 = ON/OFF SOLO, 6 cues, 7 loop/jumps, 8 transport")); y += 14;
        line (y, L ("PAGE VOIX", "VOCALS PAGE"), L ("SESSION une 2e fois : 64 chops (haut = phrases, bas = mots), cales sur la grille ; scenes 1 grille, 2 tenu/entier, 3 stop", "SESSION a 2nd time: 64 chops (top = phrases, bottom = words), on the grid; scenes 1 grid, 2 gate/full, 3 stop")); y += 14;
        line (y, "SCENES", L ("1-4 = stop du stem (SHIFT = tout de suite)   5 = stop LIVE   6 = LIVE au casque   7 = Beat FX ON   8 = suivre la tonalite", "1-4 = stop the stem (SHIFT = right away)   5 = stop LIVE   6 = LIVE in phones   7 = Beat FX ON   8 = follow the key")); y += 14;
        line (y, L ("BAS", "BOTTOM"), L ("page LIVE : lancer toute la section (SHIFT = tout de suite)", "LIVE page: launch the whole section (SHIFT = right away)")); y += 14;
        line (y, L ("ENCODEURS", "ENCODERS"), L ("page LIVE : volume DRUMS BASSE VOIX SYNTHES, volume et filtre LIVE, volume et choix du SYNTHE ; autres pages = DJ", "LIVE page: DRUMS BASS VOCALS SYNTHS volume, LIVE volume and filter, SYNTH volume and choice; other pages = DJ")); y += 14;
        line (y, "NEW", L ("charger en LIVE le morceau sous le curseur (prepare automatiquement) ;  SHIFT + NEW = le morceau du deck MASTER", "load the track under the cursor in LIVE (prepared automatically);  SHIFT + NEW = the MASTER deck's track")); y += 14;
        line (y, "OCTAVE", L ("hauteur du clavier et des accords", "pitch of the keys and chords")); y += 14;
        line (y, "SESSION", L ("DJ -> LIVE -> VOIX -> STEMS -> DJ (SHIFT + SESSION = retour direct au DJ)   USER = quitter le mode DJ", "DJ -> LIVE -> VOCALS -> STEMS -> DJ (SHIFT + SESSION = straight back to DJ)   USER = leave DJ mode")); y += 14;
    }

    //==============================================================================
    // VUE LIVE DE L'ONGLET PUSH 2 (thread de messages) : la matrice du Push telle qu'elle est en mode LIVE
    void Push2Controller::toggleLiveFromApp()
    {
        if (padMode != PadMode::DJ) setDJMode (true, true);
        if (liveMode.load()) setLiveMode (false);
        else setLiveMode (true);
        liveUpdateMapping();
    }

    void Push2Controller::openStemsFromApp()
    {
        if (padMode != PadMode::DJ) setDJMode (true, true);
        if (! liveMode.load()) setLiveMode (true);
        screen = Screen::DJ;
        djPage = 13;
        liveVox = false;
        setStemsPage();
    }

    Push2Controller::LiveControlView Push2Controller::liveControlView (int id)
    {
        if (liveStems.load()) return stemsControlView (id);
        LiveControlView v;
        auto* ls = studio.liveSet.get();
        const LiveKit* kit = ls != nullptr ? ls->kit() : nullptr;
        const juce::Colour off (0xff2a2d31), dimGrey (0xff4a4f56);
        v.colour = off;
        if (ls == nullptr) return v;
        const int key = ls->heardKey() >= 0 ? ls->heardKey() : studio.setKey();
        const auto keyCol = Keys::colour (key);

        // un chop de la voix (page VOIX, ou MOTS en bas)
        auto voxView = [&] (int slot)
        {
            const auto* x = kit != nullptr ? kit->voxSlot (slot) : nullptr;
            if (x == nullptr) return;
            const bool phrase = slot < live::numVoxPerKind;
            const auto base = phrase ? live::stemColour (2) : juce::Colour (0xffff8a2a);
            const int idx = slot % live::numVoxPerKind + 1;
            v.label = (phrase ? juce::String ("PHRASE ") : L ("MOT ", "WORD ")) + juce::String (idx);
            const double beats = x->len * kit->bpm / 60.0;
            v.value = (x->section >= 0 ? live::sectionDisplayName (kit->sectionNames[(size_t) x->section]) + "  " : juce::String()) + juce::String (beats, beats < 1.0 ? 2 : 1) + L (" t", " beats");
            const int pl = ls->voxPlayingSlot(), q = ls->voxQueuedSlot();
            v.lit = pl == slot;
            v.colour = pl == slot ? juce::Colours::white : x->section >= 0 && x->section % 2 == 1 ? base.darker (0.9f) : base.darker (0.3f);
            if (q == slot && pl != slot) v.anim = 1;
        };
        if (id >= 1000 && id < 1064 && liveVox.load())
        {
            const int pad = id - 1000;
            voxView (padRowTop (pad) * 8 + padCol (pad));
            return v;
        }
        if (id >= 1000 && id < 1064)
        {
            const int pad = id - 1000, r = padRowTop (pad), c = padCol (pad);
            if (r >= 4 && liveBottom.load() == 1) { voxView (live::numVoxPerKind + (r - 4) * 8 + c); return v; }
            if (r < 4)
            {
                if (kit == nullptr) return v;
                const auto& clip = kit->clips[(size_t) r][(size_t) c];
                const auto sc = live::stemColour (r);
                v.label = live::stemName (r);
                v.value = live::sectionDisplayName (kit->sectionNames[(size_t) c]);
                if (clip.isEmpty()) { v.label = {}; v.value = {}; return v; }
                v.value << "  m" << (clip.startBar + 1) << " x" << clip.bars;
                const int pl = ls->playingSection (r), q = ls->queuedSection (r);
                v.lit = pl == c;
                v.colour = pl == c || q == c ? sc : sc.withMultipliedSaturation (0.75f).darker (1.1f);
                if (q == c) v.anim = 1;
                else if (pl == c && q == -2) v.anim = 2;
                if (liveDown[(size_t) pad].load() && pl == c) v.colour = juce::Colours::white;
                return v;
            }
            // rangées du bas
            const int mode = liveBottom.load(), rb = 7 - r;
            const int nt = livePadNotes[(size_t) (pad * 4)].load();
            if (nt < 0 || (livePadCh[(size_t) pad].load() < 0 && mode != 2)) return v;
            const bool pressed = liveDown[(size_t) pad].load();
            const int chord = ls->currentChord();
            std::array<bool, 12> chordPc {};
            if (chord >= 0)
            {
                const int cr = chord % 12;
                chordPc[(size_t) cr] = chordPc[(size_t) ((cr + (chord >= 12 ? 3 : 4)) % 12)] = chordPc[(size_t) ((cr + 7) % 12)] = true;
            }
            if (mode == 0 || mode == 2)
            {
                const bool root = key >= 0 && nt % 12 == key % 12;
                // bémols dans les tonalités à bémols (F, Bb, Eb... / Dm, Gm, Cm...)
                const int kp = key >= 0 ? key % 12 : 0;
                const bool flats = key >= 0 && (key >= 12 ? (kp == 2 || kp == 7 || kp == 0 || kp == 5 || kp == 10 || kp == 3)
                                                          : (kp == 5 || kp == 10 || kp == 3 || kp == 8 || kp == 1 || kp == 6));
                v.label = juce::MidiMessage::getMidiNoteName (nt, ! flats, true, 3);
                v.value = root ? L ("tonique", "root") : chordPc[(size_t) (nt % 12)] ? L ("accord", "chord") : juce::String();
                v.colour = root ? (mode == 2 ? live::stemColour (2) : keyCol) : chordPc[(size_t) (nt % 12)] ? juce::Colour (0xffe8e8e8) : dimGrey;
                if (mode == 2)
                {
                    const int semis = nt - (12 * (octave + 2) + (key >= 0 ? key % 12 : scaleRoot));
                    v.value = "chop " + juce::String (semis > 0 ? "+" : "") + juce::String (semis);
                }
                v.lit = root || chordPc[(size_t) (nt % 12)];
            }
            else
            {
                // accord : nom d'après les notes (tierce et quinte)
                int n[4] = { livePadNotes[(size_t) (pad * 4)].load(), livePadNotes[(size_t) (pad * 4 + 1)].load(),
                             livePadNotes[(size_t) (pad * 4 + 2)].load(), livePadNotes[(size_t) (pad * 4 + 3)].load() };
                static const char* roman[] = { "I", "II", "III", "IV", "V", "VI", "VII", "I" };
                static const char* pcs[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
                if (rb == 3)
                {
                    v.label = juce::String (pcs[n[2] % 12]) + L (" basse", " bass");
                    v.value = juce::String (roman[c]) + L (" basse + 5te", " bass + 5th");
                }
                else
                {
                    const int third = (n[1] - n[0] + 24) % 12, fifth = (n[2] - n[0] + 24) % 12;
                    juce::String q = third == 3 ? (fifth == 6 ? "dim" : "m") : "";
                    juce::String nm = juce::String (pcs[n[0] % 12]) + q;
                    if (rb == 1 && n[3] >= 0) nm << ((n[3] - n[0] + 24) % 12 == 11 ? "maj7" : "7");
                    v.label = nm;
                    v.value = juce::String (roman[c]) + (rb == 1 ? L (" 7e", " 7th") : rb == 2 ? L (" aigu", " high") : juce::String());
                }
                v.colour = (c == 0 || c == 7) ? keyCol : (c == 3 || c == 4) ? live::stemColour (3) : live::stemColour (3).darker (0.9f);
            }
            if (pressed) v.colour = juce::Colour (0xff5fd35a);
            return v;
        }
        if (id >= 2000 && id < 2008)
        {
            liveParam (id - 2000, 0, &v.label, &v.value, nullptr, nullptr);
            v.colour = id - 2000 < 4 ? live::stemColour (id - 2000) : juce::Colour (0xffc8ccd0);
            return v;
        }
        auto& le = ls->engine();
        if (id >= Scene1 && id < Scene1 + 3 && liveVox.load())
        {
            const int i = id - Scene1;
            if (i == 0) { v.label = L ("Grille", "Grid"); v.value = LiveSet::voxQuantName (ls->voxQuant.load()); v.lit = ls->voxQuant.load() != 0; v.colour = juce::Colour (v.lit ? 0xffe8e8e8 : 0xff3a3d41); }
            else if (i == 1) { v.label = ls->voxGate.load() ? L ("TENU", "GATE") : L ("ENTIER", "FULL"); v.lit = true; v.colour = juce::Colour (ls->voxGate.load() ? 0xff5fd35a : 0xffe8c040); }
            else { v.label = "Stop chops"; v.lit = ls->voxPlayingSlot() >= 0; v.colour = juce::Colour (v.lit ? 0xffe5484d : 0xff5a2a2c); }
            return v;
        }
        if (id >= Scene1 && id < Scene1 + 8)
        {
            const int i = id - Scene1;
            if (i < 4)
            {
                v.label = "Stop " + live::stemName (i);
                v.lit = ls->playingSection (i) >= 0;
                v.colour = live::stemColour (i).darker (v.lit ? 0.0f : 1.1f);
            }
            else if (i == 4) { v.label = L ("Tout stop", "Stop all"); v.lit = ls->engine().anyPlaying(); v.colour = juce::Colour (v.lit ? 0xffe5484d : 0xff5a2a2c); }
            else if (i == 5) { v.label = le.cueOnly.load() ? L ("Casque seul", "Phones only") : le.pfl.load() ? L ("Casque+salle", "Phones+main") : L ("LIVE casque", "LIVE phones"); v.lit = le.pfl.load(); v.colour = juce::Colour (v.lit ? 0xffe8c040 : 0xff3a3d41); }
            else if (i == 6) { v.label = "Beat FX"; v.lit = studio.dj.fxOn.load(); v.colour = juce::Colour (v.lit ? 0xffe5484d : 0xff5a2a2c); }
            else { v.label = L ("Suivi ton", "Key follow"); v.lit = ls->keyFollow.load(); v.colour = juce::Colour (v.lit ? 0xff5fd35a : 0xff3a3d41); }
            return v;
        }
        if (id >= LowerRow && id < LowerRow + 8)
        {
            if (kit == nullptr || kit->sectionNames[(size_t) (id - LowerRow)].isEmpty()) return v;
            v.label = live::sectionDisplayName (kit->sectionNames[(size_t) (id - LowerRow)]);
            for (int st = 0; st < live::numStems; ++st) v.lit |= ls->playingSection (st) == id - LowerRow;
            v.colour = v.lit ? juce::Colour (0xffe8e8e8) : dimGrey;
            return v;
        }
        switch (id)
        {
            case Session:    v.label = "SESSION"; v.value = liveVox.load() ? juce::String ("-> STEMS") : L ("-> VOIX", "-> VOCALS"); v.lit = true; v.colour = juce::Colour (0xff35d0a0); break;
            case Layout:     v.label = L ("Bas :", "Bottom:"); v.value = bottomName (liveBottom.load()); v.lit = true; v.colour = juce::Colour (0xff6a6f76); break;
            case OctaveUp:   v.label = "Octave +"; v.value = juce::String (octave - 1); v.colour = dimGrey; break;
            case OctaveDown: v.label = "Octave -"; v.value = juce::String (octave - 1); v.colour = dimGrey; break;
            case New:        v.label = L ("Charger LIVE", "Load LIVE"); v.colour = juce::Colour (0xff6a6f76); break;
            case Shift:      v.label = "Shift"; v.value = L ("= tout de suite", "= right away"); v.colour = dimGrey; break;
            default: break;
        }
        return v;
    }

    juce::String Push2Controller::liveControlHelp (int id)
    {
        if (liveStems.load()) return stemsControlHelp (id);
        if (id >= 1000 && id < 1064 && liveVox.load())
            return L ("Page VOIX : un chop de la voix par pad. Rangees 1-4 = 32 phrases, 5-8 = 32 mots (dans l'ordre du morceau ; teinte sombre = une section sur deux).\n"
                      "Le chop part sur la grille choisie (scene 1, 1/16 par defaut) ; SHIFT + pad = tout de suite. Un seul chop a la fois : le nouveau coupe l'ancien.\n"
                      "TENU (scene 2) : il s'arrete quand on lache ; ENTIER : il va au bout. Le dernier chop joue est celui du CHOP AU CLAVIER (page LIVE, LAYOUT).",
                      "VOCALS page: one vocal chop per pad. Rows 1-4 = 32 phrases, 5-8 = 32 words (in track order; dark shade = every other section).\n"
                      "The chop starts on the chosen grid (scene 1, 1/16 by default); SHIFT + pad = right away. One chop at a time: the new one cuts the old one.\n"
                      "GATE (scene 2): it stops when you release; FULL: it plays to the end. The last chop played is the one used by KEYS CHOP (LIVE page, LAYOUT).");
        if (id >= Scene1 && id < Scene1 + 3 && liveVox.load())
        {
            const juce::String h[] = { L ("Grille des chops : 1/16, 1/8, 1 temps ou LIBRE (tout de suite).", "Chop grid: 1/16, 1/8, 1 beat or FREE (right away)."),
                                       L ("TENU : le chop s'arrete quand on lache le pad. ENTIER : il va jusqu'au bout.", "GATE: the chop stops when you release the pad. FULL: it plays to the end."),
                                       L ("Arrete le chop en cours.", "Stops the current chop.") };
            return h[id - Scene1];
        }
        if (id >= 1000 && id < 1064)
        {
            const int r = padRowTop (id - 1000);
            if (r < 4)
                return L ("Pad de section : ", "Section pad: ") + live::stemName (r)
                       + L (", une colonne par section du morceau.\n"
                            "Appui = la section part a la mesure suivante, calee sur le deck MASTER (le pad pulse en attendant).\n"
                            "Meme pad = arret a la mesure (il clignote). SHIFT + pad = tout de suite.\n"
                            "Clic ici = comme sur le Push. Les cases se reglent dans l'onglet Preparation (cadre LIVE).",
                            ", one column per section of the track.\n"
                            "Press = the section starts on the next bar, locked to the MASTER deck (the pad pulses while waiting).\n"
                            "Same pad = stop on the bar (it blinks). SHIFT + pad = right away.\n"
                            "Click here = same as on the Push. The cells are set in the Prep tab (LIVE panel).");
            const int m = liveBottom.load();
            return m == 0 ? L ("CLAVIER du synthe de surcouche : uniquement les notes de la gamme du morceau.\n"
                               "Couleur de la tonalite = tonique ; blanc = notes de l'accord joue en ce moment par les stems.\n"
                               "OCTAVE +/- change la hauteur. LAYOUT = chops de la voix, puis accords.",
                               "KEYS for the layer synth: only the notes in the track's scale.\n"
                               "Key colour = root; white = notes of the chord the stems are playing right now.\n"
                               "OCTAVE +/- changes the pitch. LAYOUT = vocal chops, then chords.")
                 : m == 1 ? L ("MOTS de la voix : 32 mots / syllabes, cales sur la grille (comme la page VOIX).\n"
                               "Ils suivent le tempo et la tonalite du set. LAYOUT = chop au clavier.",
                               "Vocal WORDS: 32 words / syllables, on the grid (like the VOCALS page).\n"
                               "They follow the set's tempo and key. LAYOUT = keys chop.")
                 : m == 2 ? L ("CHOP AU CLAVIER : le dernier chop joue, transpose dans la gamme (en bas a gauche = sa hauteur d'origine).\n"
                               "Jouez d'abord un chop (page VOIX ou mode MOTS). OCTAVE +/- change la hauteur. LAYOUT = accords.",
                               "KEYS CHOP: the last chop played, transposed in the scale (bottom left = its original pitch).\n"
                               "Play a chop first (VOCALS page or WORDS mode). OCTAVE +/- changes the pitch. LAYOUT = chords.")
                          : L ("ACCORDS sur le synthe : une colonne par degre (I a VII, puis I a l'octave).\n"
                               "Rangees : triade, accord de 7e, triade aigue, basse + quinte. LAYOUT = clavier.",
                               "CHORDS on the synth: one column per degree (I to VII, then I an octave up).\n"
                               "Rows: triad, 7th chord, high triad, bass + fifth. LAYOUT = keys.");
        }
        if (id >= 2000 && id < 2008)
            return L ("Encodeur de la page LIVE : volumes des 4 stems, volume et filtre de la voie LIVE (gauche = passe-bas, droite = passe-haut),\n"
                      "volume du synthe, choix du synthe. Molette de la souris ici = tourner l'encodeur.",
                      "LIVE page encoder: volumes of the 4 stems, LIVE channel volume and filter (left = low-pass, right = high-pass),\n"
                      "synth volume, synth choice. Mouse wheel here = turn the encoder.");
        if (id >= Scene1 && id < Scene1 + 8)
        {
            const juce::String h[] = { L ("Arrete les DRUMS a la mesure (SHIFT = tout de suite).", "Stops the DRUMS on the bar (SHIFT = right away)."),
                                       L ("Arrete la BASSE a la mesure (SHIFT = tout de suite).", "Stops the BASS on the bar (SHIFT = right away)."),
                                       L ("Arrete la VOIX a la mesure (SHIFT = tout de suite).", "Stops the VOCALS on the bar (SHIFT = right away)."),
                                       L ("Arrete les SYNTHES a la mesure (SHIFT = tout de suite).", "Stops the SYNTHS on the bar (SHIFT = right away)."),
                                       L ("Arrete tout le LIVE a la mesure (SHIFT = tout de suite).", "Stops all of LIVE on the bar (SHIFT = right away)."),
                                       L ("LIVE au casque seul (pre-ecoute, hors salle). SHIFT = casque + salle. Nouvel appui = retour en salle.", "LIVE in phones only (cue, off the main). SHIFT = phones + main. Press again = back to main."),
                                       L ("Beat FX ON / OFF (l'effet et sa cible se choisissent sur la page FX).", "Beat FX ON / OFF (the effect and its target are chosen on the FX page)."),
                                       L ("Suivi de tonalite : les stems, les chops et le clavier suivent la tonalite du deck MASTER.", "Key follow: the stems, chops and keys follow the MASTER deck's key.") };
            return h[id - Scene1];
        }
        if (id >= LowerRow && id < LowerRow + 8) return L ("Lance toute la section (tous les stems de la colonne) a la mesure. SHIFT = tout de suite.", "Launches the whole section (all stems in the column) on the bar. SHIFT = right away.");
        switch (id)
        {
            case Session:    return L ("SESSION : DJ -> LIVE (sections) -> VOIX (chops) -> STEMS (morceau du deck) -> DJ. SHIFT + SESSION = retour direct au DJ.", "SESSION: DJ -> LIVE (sections) -> VOCALS (chops) -> STEMS (deck track) -> DJ. SHIFT + SESSION = straight back to DJ.");
            case Layout:     return L ("LAYOUT : role des 4 rangees du bas : CLAVIER, MOTS, CHOP AU CLAVIER, ACCORDS.", "LAYOUT: role of the 4 bottom rows: KEYS, WORDS, KEYS CHOP, CHORDS.");
            case OctaveUp: case OctaveDown: return L ("OCTAVE : hauteur du clavier et des accords.", "OCTAVE: pitch of the keys and chords.");
            case New:        return L ("NEW : charge en LIVE le morceau sous le curseur de la bibliotheque (BROWSE + fleches) ; il est prepare automatiquement s'il ne l'est pas.\nSHIFT + NEW = le morceau du deck MASTER.", "NEW: loads the track under the library cursor in LIVE (BROWSE + arrows); it is prepared automatically if needed.\nSHIFT + NEW = the MASTER deck's track.");
            default:         return L ("En mode LIVE, cette commande garde sa fonction du mode DJ.", "In LIVE mode, this control keeps its DJ mode function.");
        }
    }
    //==============================================================================
    // PAGE STEMS : le morceau d'un deck du début à la fin, ses stems ON / OFF, une matrice qui suit la lecture
    //==============================================================================
    namespace
    {
        juce::String stemsTransport (int c)
        {
            const char* fr[] = { "CUE", "PLAY", "SYNC", "CASQUE", "DEBUT", "MASTER", "QUANTIZE", "SLIP" };
            const char* en[] = { "CUE", "PLAY", "SYNC", "PHONES", "START", "MASTER", "QUANTIZE", "SLIP" };
            return L (fr[c], en[c]);
        }
        juce::String stemsLoopRow (int c)
        {
            const char* fr[] = { "LOOP IN", "LOOP OUT", "RELOOP", "AUTO 4", "<< 8 MES", "< 1 MES", "1 MES >", "8 MES >>" };
            const char* en[] = { "LOOP IN", "LOOP OUT", "RELOOP", "AUTO 4", "<< 8 BARS", "< 1 BAR", "1 BAR >", "8 BARS >>" };
            return L (fr[c], en[c]);
        }

        juce::String fmtClock (double s)
        {
            s = std::max (0.0, s);
            return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2);
        }

        // niveau le plus fort de chaque stem sur le morceau (pour l'échelle des LEDs et de l'écran)
        std::array<float, live::numStems> stemPeaks (const LiveSet::DeckStems& ds)
        {
            std::array<float, live::numStems> m;
            m.fill (-100.0f);
            for (int b = 0; b < (int) ds.blocks.size(); ++b)
                for (int s = 0; s < live::numStems; ++s) m[(size_t) s] = std::max (m[(size_t) s], ds.level (s, b));
            return m;
        }
        bool stemPresent (float db, float peak) { return db > -55.0f && db > peak - 30.0f; }
    }

    void Push2Controller::setStemsPage()
    {
        liveStems = true;
        auto* ls = studio.liveSet.get();
        // deck : le MASTER s'il a des stems, sinon celui qui en a, sinon celui qui joue
        int d = studio.dj.masterDeck.load();
        auto has = [&] (int k) { return ls != nullptr && ls->deckStems (k).ready; };
        if (d < 0 || ! has (d)) d = has (0) ? 0 : has (1) ? 1 : (studio.dj.deckB.playing.load() && ! studio.dj.deckA.playing.load() ? 1 : (d >= 0 ? d : 0));
        liveDeck = d;
        studio.touchDeck (d);
        flash ("STEMS deck " + juce::String (d == 0 ? "A" : "B") + L (" : ", ": ") + (ls != nullptr ? ls->deckStemsState (d) : juce::String())
               + L ("   rangee 5 = ON/OFF, SOLO   (SESSION = retour DJ)", "   row 5 = ON/OFF, SOLO   (SESSION = back to DJ)"));
    }

    int Push2Controller::stemsFirstBlock() const
    {
        auto* ls = studio.liveSet.get();
        if (ls == nullptr) return 0;
        const int d = liveDeck.load();
        const auto& ds = ls->deckStems (d);
        const int cur = ds.blockAt (studio.dj.deck (d).targetSeconds());
        return cur < 0 ? 0 : (cur / 8) * 8;
    }

    void Push2Controller::stemsPad (int pad, bool down)
    {
        auto* ls = studio.liveSet.get();
        if (ls == nullptr) return;
        const int r = padRowTop (pad), c = padCol (pad), d = liveDeck.load();
        auto& deck = studio.dj.deck (d);
        const juce::String dn = d == 0 ? "A" : "B";
        if (r == 7 && c == 0 && ! shift) { if (down) deck.cueDown(); else deck.cueUp(); return; }
        if (! down) return;
        const auto& ds = ls->deckStems (d);
        if (r < 4)
        {
            if (shift) { deck.stemOn[(size_t) r] = ! deck.stemOn[(size_t) r].load(); return; }   // SHIFT + pad : ON / OFF de la rangée
            const int b = stemsFirstBlock() + c;
            if (! juce::isPositiveAndBelow (b, (int) ds.blocks.size())) return;
            ls->deckJumpToBlock (d, b);
            const int sec = ds.blocks[(size_t) b].section;
            flash ("Deck " + dn + " -> " + (sec >= 0 && ds.kit != nullptr && ds.kit->sectionNames[(size_t) sec].isNotEmpty() ? live::sectionDisplayName (ds.kit->sectionNames[(size_t) sec]) : L ("bloc ", "block ") + juce::String (b + 1))
                   + L ("  (mesure ", "  (bar ") + juce::String (ds.blocks[(size_t) b].startBar + 1) + (deck.playing.load() ? L (", calee sur la mesure)", ", locked to the bar)") : juce::String (")")));
            return;
        }
        if (r == 4)
        {
            if (c < 4) { deck.stemOn[(size_t) c] = ! deck.stemOn[(size_t) c].load(); return; }   // (SHIFT : ici)
            ls->soloDeckStem (d, c - 4);
            bool all = true;
            for (int s = 0; s < live::numStems; ++s) all &= deck.stemOn[(size_t) s].load();
            flash (all ? L ("STEMS : tous", "STEMS: all") : L ("STEMS : ", "STEMS: ") + live::stemName (c - 4) + L (" seul", " solo"));
            return;
        }
        if (r == 6)
        {
            if (c < 4) { djLoopPad (d, c); return; }
            static const double jumps[] = { -32.0, -4.0, 4.0, 32.0 };
            deck.beatJump (jumps[c - 4]);
            return;
        }
        if (r == 7)
        {
            switch (c)
            {
                case 0: deck.jumpToStart(); break;                       // SHIFT + CUE
                case 1: deck.playPause(); break;
                case 2:
                {
                    if (shift) { deck.setSync (false, 0); deck.tempoSlider = 0.0f; flash ("Tempo " + dn + L (" a 0", " to 0")); break; }
                    const double cb = studio.engine.getClockBeats();
                    deck.setSync (! deck.syncOn.load(), cb - std::floor (cb));
                    if (deck.syncOn && studio.dj.masterDeck.load() < 0) studio.deckToMaster (1 - d);
                    flash ("SYNC " + dn + (deck.syncOn.load() ? " ON" : " OFF"));
                    break;
                }
                case 3: flash (studio.toggleDeckCue (d)); break;
                case 4: deck.jumpToStart(); flash ("Deck " + dn + L (" : debut du morceau", ": track start")); break;
                case 5: studio.deckToMaster (d); break;
                case 6: deck.quantize = ! deck.quantize.load(); flash ("QUANTIZE " + dn + (deck.quantize ? " ON" : " OFF")); break;
                default: deck.slip = ! deck.slip.load(); flash ("SLIP " + dn + (deck.slip ? " ON" : " OFF")); break;
            }
            studio.changed();
        }
    }

    void Push2Controller::stemsLeds()
    {
        auto* ls = studio.liveSet.get();
        const int d = liveDeck.load();
        auto& deck = studio.dj.deck (d);
        const LiveSet::DeckStems* ds = ls != nullptr ? &ls->deckStems (d) : nullptr;
        const bool ready = ds != nullptr && ds->ready;
        const int first = stemsFirstBlock();
        const int cur = ds != nullptr ? ds->blockAt (deck.targetSeconds()) : -1;
        const auto peaks = ds != nullptr ? stemPeaks (*ds) : std::array<float, live::numStems> {};
        bool soloOf[live::numStems] {};
        int onCount = 0;
        for (int s = 0; s < live::numStems; ++s) onCount += deck.stemOn[(size_t) s].load() ? 1 : 0;
        for (int s = 0; s < live::numStems; ++s) soloOf[s] = onCount == 1 && deck.stemOn[(size_t) s].load();
        const auto deckCol = d == 0 ? juce::Colour (0xff3d8bff) : juce::Colour (0xffff8a3d);
        for (int pad = 0; pad < 64; ++pad)
        {
            const int r = padRowTop (pad), c = padCol (pad);
            int col = BLACK, anim = 0;
            if (r < 4)
            {
                const int b = first + c;
                if (ds != nullptr && juce::isPositiveAndBelow (b, (int) ds->blocks.size()))
                {
                    const bool on = deck.stemOn[(size_t) r].load();
                    const bool present = stemPresent (ds->level (r, b), peaks[(size_t) r]);
                    const auto sc = live::stemColour (r);
                    if (b == cur) col = ! present ? DGRAY : on ? colourIndex (sc, 0) : RED_DIM;
                    else col = ! present ? BLACK : on ? colourIndex (sc, 1) : VDARK;
                    if (b == cur && present && on && deck.playing.load()) anim = 0;
                }
            }
            else if (r == 4)
            {
                if (! ready) col = c < 4 ? VDARK : BLACK;
                else if (c < 4) col = deck.stemOn[(size_t) c].load() ? colourIndex (live::stemColour (c), 0) : RED_DIM;
                else col = soloOf[c - 4] ? WHITE : colourIndex (live::stemColour (c - 4), 1);
            }
            else if (r == 5)
            {
                const bool set = deck.hotCues[(size_t) c].load() >= 0;
                col = liveDown[(size_t) pad].load() ? WHITE : set ? GREEN_DIM : VDARK;   // sobre : moins de courant pour le Push
            }
            else if (r == 6)
            {
                const bool loopOn = deck.loopActive.load() && deck.loopBeats() > 0;
                if (c < 2) col = loopOn ? ORANGE : colourIndex (deckCol, 1);
                else if (c == 2) col = loopOn ? ORANGE : colourIndex (deckCol, 1);
                else if (c == 3) col = loopOn ? colourIndex (deckCol, 0) : colourIndex (deckCol, 1);
                else col = DGRAY;
            }
            else
            {
                switch (c)
                {
                    case 0: col = colourIndex (deckCol, 1); break;
                    case 1: col = deck.playing.load() ? GREEN : GREEN_DIM; if (! deck.playing.load() && deck.hasTrack()) anim = PULSE_4TH; break;
                    case 2: col = deck.syncOn.load() ? BLUE : DGRAY; break;
                    case 3: col = deck.pfl.load() ? YELLOW : DGRAY; break;
                    case 4: col = DGRAY; break;
                    case 5: col = deck.isMaster.load() ? ORANGE : DGRAY; break;
                    case 6: col = deck.quantize.load() ? WHITE : DGRAY; break;
                    default: col = deck.slip.load() ? RED : DGRAY; break;
                }
                if (c < 2 && liveDown[(size_t) pad].load()) col = WHITE;
            }
            setPadLed (pad, col, anim);
        }
    }

    void Push2Controller::stemsSceneLeds()
    {
        const int d = liveDeck.load();
        auto& deck = studio.dj.deck (d);
        for (int s = 0; s < live::numStems; ++s) setCcLed (Scene1 + s, deck.stemOn[(size_t) s].load() ? colourIndex (live::stemColour (s), 0) : RED_DIM);
        setCcLed (Scene1 + 4, WHITE);
        setCcLed (Scene1 + 5, d == 0 ? colourIndex (juce::Colour (0xff3d8bff), 0) : DGRAY);
        setCcLed (Scene1 + 6, d == 1 ? colourIndex (juce::Colour (0xffff8a3d), 0) : DGRAY);
        setCcLed (Scene1 + 7, studio.dj.fxOn ? RED : RED_DIM);
    }

    int Push2Controller::stemsLowerLed (int i)
    {
        auto* ls = studio.liveSet.get();
        if (ls == nullptr) return BLACK;
        const int d = liveDeck.load();
        const auto& ds = ls->deckStems (d);
        const int b = stemsFirstBlock() + i;
        if (! juce::isPositiveAndBelow (b, (int) ds.blocks.size())) return BLACK;
        return b == ds.blockAt (studio.dj.deck (d).targetSeconds()) ? WHITE : LGRAY;
    }

    void Push2Controller::stemsParam (int index, int delta, juce::String* label, juce::String* value, float* norm, bool* bipolar)
    {
        juce::String L, V; float N = 0; bool B = false;
        const int d = liveDeck.load();
        auto& deck = studio.dj.deck (d);
        const juce::String dn = d == 0 ? "A " : "B ";
        const int slot = 13 * 8 + index;
        if (delta) studio.touchDeck (d);
        if (index < 4)
        {
            auto& lv = deck.stemLevel[(size_t) index];
            if (delta) lv = detent (slot, lv.load(), juce::jlimit (0.0f, 1.0f, lv.load() + fine (delta) * (shift ? 0.002f : 0.01f)), 1.0f);
            L = live::stemName (index); N = lv.load();
            V = deck.stemOn[(size_t) index].load() ? juce::String (juce::roundToInt (N * 100)) + " %" : juce::String ("OFF");
        }
        else if (index == 4)
        {
            if (delta) deck.fader = detent (slot, deck.fader.load(), juce::jlimit (0.0f, 1.0f, deck.fader.load() + fine (delta) * (shift ? 0.002f : 0.008f)), 1.0f);
            L = dn + "VOLUME"; N = deck.fader.load(); V = juce::String (juce::roundToInt (N * 100)) + " %";
        }
        else if (index == 5)
        {
            if (delta) deck.filter = detent (slot, deck.filter.load(), juce::jlimit (-1.0f, 1.0f, deck.filter.load() + fine (delta) * (shift ? 0.003f : 0.012f)), 0.0f);
            const float f = deck.filter.load();
            L = dn + pushdj::L ("FILTRE", "FILTER"); B = true; N = (f + 1.0f) * 0.5f;
            V = std::abs (f) < 0.01f ? juce::String ("--") : (f < 0 ? "LPF " : "HPF ") + juce::String (juce::roundToInt (std::abs (f) * 100));
        }
        else if (index == 6)
        {
            // SAUT : une mesure par cran (SHIFT = 1 temps), calé sur la grille
            if (delta)
            {
                stemsAccum[6] += delta;
                const int step = 8;
                while (std::abs (stemsAccum[6]) >= step)
                {
                    const int s = stemsAccum[6] > 0 ? 1 : -1;
                    stemsAccum[6] -= s * step;
                    deck.beatJump (s * (shift ? 1.0 : 4.0));
                }
            }
            L = dn + pushdj::L ("SAUT", "JUMP"); V = shift ? pushdj::L ("1 temps", "1 beat") : pushdj::L ("1 mesure", "1 bar"); N = 0.5f; B = true;
        }
        else
        {
            // JOG : en pause = déplace le curseur ; en lecture = accélère / freine (recaler à l'oreille)
            auto t = deck.getTrack();
            if (delta && t != nullptr)
            {
                if (! deck.playing.load() && ! deck.vinylMode.load())
                    deck.seekSeconds (deck.positionSeconds() + delta * (shift ? 0.005 : 0.03));
                else deck.jogTurn (delta * 3, true);
            }
            const double len = t != nullptr ? t->lengthSeconds() : 0.0;
            L = dn + "JOG"; V = fmtClock (deck.positionSeconds()) + (deck.playing.load() ? juce::String ("  NUDGE") : pushdj::L ("  CURSEUR", "  CURSOR"));
            N = len > 0 ? (float) (deck.positionSeconds() / len) : 0.0f;
        }
        if (label != nullptr) *label = L;
        if (value != nullptr) *value = V;
        if (norm != nullptr) *norm = N;
        if (bipolar != nullptr) *bipolar = B;
    }

    // ÉCRAN : 8 colonnes = 8 blocs du morceau (alignées sur les pads et les boutons du bas), 4 bandes = les stems
    void Push2Controller::stemsRender (juce::Graphics& g)
    {
        auto* ls = studio.liveSet.get();
        const int d = liveDeck.load();
        auto& deck = studio.dj.deck (d);
        auto t = deck.getTrack();
        const auto deckCol = d == 0 ? juce::Colour (0xff3d8bff) : juce::Colour (0xffff8a3d);
        const juce::String dn = d == 0 ? "A" : "B";
        if (ls == nullptr || t == nullptr)
        {
            g.setColour (juce::Colours::white); g.setFont (font (17.0f, true));
            g.drawText ("STEMS  -  DECK " + dn, 0, 60, 960, 22, juce::Justification::centred);
            g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (13.0f));
            g.drawFittedText (L ("Deck vide : chargez un morceau (BROWSE puis < ou >).  Scenes 6 / 7 = deck A / B.  Un morceau prepare en LIVE arrive avec ses stems.", "Empty deck: load a track (BROWSE then < or >).  Scenes 6 / 7 = deck A / B.  A track prepared in LIVE comes with its stems."),
                              20, 86, 920, 36, juce::Justification::centred, 2);
            return;
        }
        const auto& ds = ls->deckStems (d);
        const double pos = deck.targetSeconds();
        const int cur = ds.blockAt (pos);
        const int first = stemsFirstBlock();
        const auto peaks = stemPeaks (ds);

        // la frise du morceau entier : blocs, lecture
        {
            const double len = std::max (1.0, t->lengthSeconds());
            const juce::Rectangle<float> ov (4.0f, 56.0f, 952.0f, 5.0f);
            g.setColour (juce::Colour (0xff202328)); g.fillRect (ov);
            for (int b = 0; b < (int) ds.blocks.size(); ++b)
            {
                const float x0 = ov.getX() + ov.getWidth() * (float) (ds.blockStart (b) / len);
                const float x1 = b + 1 < (int) ds.blocks.size() ? ov.getX() + ov.getWidth() * (float) (ds.blockStart (b + 1) / len) : ov.getRight();
                const bool inPage = b >= first && b < first + 8;
                g.setColour (inPage ? juce::Colour (0xff4a5058) : juce::Colour (0xff2c3036));
                g.fillRect (x0, ov.getY(), std::max (1.0f, x1 - x0 - 1.0f), ov.getHeight());
            }
            g.setColour (juce::Colours::white);
            g.fillRect (ov.getX() + ov.getWidth() * (float) (pos / len) - 1.0f, ov.getY() - 1.0f, 2.0f, ov.getHeight() + 2.0f);
        }

        if (! ds.ready)
        {
            g.setColour (juce::Colour (0xffc8ccd0)); g.setFont (font (13.0f, true));
            juce::String msg = ds.loading ? L ("Chargement des stems...", "Loading stems...") : ls->deckStemsState (d);
            if (! ds.loading && ! LiveKit::exists (t->file)) msg = L ("Ce morceau n'a pas de stems : NEW = les preparer (separation IA, ~1 min 30), il continue de jouer normalement", "This track has no stems: NEW = prepare them (AI separation, ~1 min 30), it keeps playing normally");
            g.drawFittedText ("DECK " + dn + "  " + t->title + "   -   " + msg, 10, 70, 940, 40, juce::Justification::centred, 2);
        }
        else
        {
            for (int s = 0; s < live::numStems; ++s)
            {
                const int y = 65 + s * 14;
                const bool on = deck.stemOn[(size_t) s].load();
                const float heard = deck.stemHeard (s);
                const auto sc = live::stemColour (s);
                for (int c = 0; c < 8; ++c)
                {
                    const int b = first + c;
                    const juce::Rectangle<float> cell ((float) (c * 120 + 4), (float) y, 112.0f, 12.0f);
                    if (! juce::isPositiveAndBelow (b, (int) ds.blocks.size())) continue;
                    g.setColour (b == cur ? juce::Colour (0xff22262b) : juce::Colour (0xff15181c));
                    g.fillRect (cell);
                    // niveau mesure par mesure
                    const auto& blk = ds.blocks[(size_t) b];
                    const int nbars = std::max (1, blk.endBar - blk.startBar);
                    for (int k = 0; k < nbars; ++k)
                    {
                        const int bar = blk.startBar + k;
                        if (! juce::isPositiveAndBelow (bar, (int) ds.barDb.size())) continue;
                        const float db = ds.barDb[(size_t) bar][(size_t) s];
                        const float h = juce::jlimit (0.0f, 1.0f, (db - (peaks[(size_t) s] - 36.0f)) / 36.0f);
                        if (h <= 0.02f) continue;
                        const float bw = cell.getWidth() / (float) nbars;
                        auto col = on ? sc : juce::Colour (0xff5a5f66);
                        col = col.withAlpha (b == cur ? 1.0f : 0.55f).interpolatedWith (juce::Colour (0xff3a3d42), 1.0f - juce::jlimit (0.0f, 1.0f, on ? heard : 1.0f));
                        g.setColour (col);
                        g.fillRect (cell.getX() + k * bw + 0.5f, cell.getBottom() - h * cell.getHeight(), std::max (1.0f, bw - 1.0f), h * cell.getHeight());
                    }
                    if (b == cur)
                    {
                        const double b0 = ds.blockStart (b), b1 = b + 1 < (int) ds.blocks.size() ? ds.blockStart (b + 1) : t->lengthSeconds();
                        const float px = cell.getX() + cell.getWidth() * (float) juce::jlimit (0.0, 1.0, (pos - b0) / std::max (0.01, b1 - b0));
                        g.setColour (juce::Colours::white); g.fillRect (px, cell.getY() - 1.0f, 1.5f, cell.getHeight() + 2.0f);
                    }
                    if (c == 0)
                    {
                        g.setColour (on ? juce::Colours::white : juce::Colour (0xffe5484d)); g.setFont (font (9.5f, true));
                        g.drawText (live::stemName (s) + (on ? "" : " OFF"), cell.toNearestInt().reduced (3, 0), juce::Justification::centredLeft);
                    }
                }
            }
        }
        // barre d'état
        {
            juce::String info;
            const double bpm = deck.effectiveBpm (project.bpm.load());
            info << "STEMS  DECK " << dn << "  " << t->title << (t->artist.isNotEmpty() ? " - " + t->artist : juce::String())
                 << "   |   " << fmtClock (pos) << " / " << fmtClock (t->lengthSeconds())
                 << "   |   " << juce::String (bpm, 1) << " BPM" << (deck.syncOn.load() ? " SYNC" : "") << (deck.isMaster.load() ? " MASTER" : "");
            if (ds.ready && cur >= 0)
            {
                info << L ("   |   bloc ", "   |   block ") << (cur + 1) << "/" << (int) ds.blocks.size() << "  m" << (std::max (0, ds.barAt (pos)) + 1);
                juce::String offs;
                for (int s = 0; s < live::numStems; ++s) if (! deck.stemOn[(size_t) s].load()) offs << (offs.isEmpty() ? "" : " ") << live::stemName (s);
                info << "   |   " << (offs.isEmpty() ? L ("tous les stems", "all stems") : L ("coupes : ", "muted: ") + offs);
            }
            if (deck.loopActive.load() && deck.loopBeats() > 0) info << "   |   LOOP " << juce::String (deck.loopBeats(), 0) << L (" t", " beats");
            g.setColour (deckCol.brighter (0.5f)); g.setFont (font (11.0f, true));
            g.drawFittedText (info, 6, 124, 948, 14, juce::Justification::centredLeft, 1, 0.7f);
        }
        // boutons du bas : la section de chaque bloc de la page (appui = y aller)
        if (ds.ready)
            for (int c = 0; c < 8; ++c)
            {
                const int b = first + c;
                if (! juce::isPositiveAndBelow (b, (int) ds.blocks.size())) continue;
                const int sec = ds.blocks[(size_t) b].section;
                juce::String name = sec >= 0 && ds.kit != nullptr ? live::sectionDisplayName (ds.kit->sectionNames[(size_t) sec]) : juce::String();
                if (name.isEmpty()) name = "m" + juce::String (ds.blocks[(size_t) b].startBar + 1);
                auto r = juce::Rectangle<int> (c * 120 + 4, 142, 112, 17);
                if (b == cur) { g.setColour (juce::Colours::white); g.fillRoundedRectangle (r.toFloat(), 3.0f); g.setColour (juce::Colours::black); }
                else g.setColour (juce::Colour (0xffc8ccd0));
                g.setFont (font (12.0f, true));
                g.drawFittedText (name.toUpperCase(), r, juce::Justification::centred, 1);
            }
    }

    // Vue de l'onglet Push 2 (page STEMS)
    Push2Controller::LiveControlView Push2Controller::stemsControlView (int id)
    {
        LiveControlView v;
        const juce::Colour off (0xff2a2d31), dimGrey (0xff4a4f56);
        v.colour = off;
        auto* ls = studio.liveSet.get();
        if (ls == nullptr) return v;
        const int d = liveDeck.load();
        auto& deck = studio.dj.deck (d);
        const auto& ds = ls->deckStems (d);
        const auto deckCol = d == 0 ? juce::Colour (0xff3d8bff) : juce::Colour (0xffff8a3d);
        const int cur = ds.blockAt (deck.targetSeconds());
        const int first = stemsFirstBlock();
        if (id >= 1000 && id < 1064)
        {
            const int pad = id - 1000, r = padRowTop (pad), c = padCol (pad);
            if (r < 4)
            {
                const int b = first + c;
                if (! juce::isPositiveAndBelow (b, (int) ds.blocks.size())) return v;
                const auto peaks = stemPeaks (ds);
                const bool on = deck.stemOn[(size_t) r].load();
                const bool present = stemPresent (ds.level (r, b), peaks[(size_t) r]);
                const auto sc = live::stemColour (r);
                const int sec = ds.blocks[(size_t) b].section;
                v.label = live::stemName (r);
                v.value = (sec >= 0 && ds.kit != nullptr ? live::sectionDisplayName (ds.kit->sectionNames[(size_t) sec]) + "  " : juce::String()) + "m" + juce::String (ds.blocks[(size_t) b].startBar + 1);
                if (! present) v.label = {};
                v.lit = b == cur && present && on;
                v.colour = ! present ? (b == cur ? dimGrey : off) : ! on ? juce::Colour (b == cur ? 0xff6a2a2c : 0xff3a2a2c)
                         : b == cur ? sc : sc.withMultipliedSaturation (0.75f).darker (1.1f);
                return v;
            }
            if (r == 4)
            {
                const int s = c % 4;
                const bool on = deck.stemOn[(size_t) s].load();
                if (c < 4) { v.label = live::stemName (s); v.value = on ? "ON" : "OFF"; v.lit = on; v.colour = on ? live::stemColour (s) : juce::Colour (0xff6a2a2c); }
                else
                {
                    int n = 0; for (int k = 0; k < live::numStems; ++k) n += deck.stemOn[(size_t) k].load() ? 1 : 0;
                    const bool solo = n == 1 && on;
                    v.label = "SOLO"; v.value = live::stemName (s); v.lit = solo;
                    v.colour = solo ? juce::Colours::white : live::stemColour (s).darker (1.1f);
                }
                if (! ds.ready) v.colour = off;
                return v;
            }
            if (r == 5)
            {
                const double h = deck.hotCues[(size_t) c].load();
                v.label = "CUE " + juce::String (c + 1);
                v.value = h >= 0 ? fmtClock (h) : L ("(vide)", "(empty)");
                v.lit = h >= 0;
                v.colour = h >= 0 ? juce::Colour (0xff5fd35a) : off;
                return v;
            }
            if (r == 6)
            {
                v.label = stemsLoopRow (c);
                const bool loopOn = deck.loopActive.load() && deck.loopBeats() > 0;
                v.lit = c < 4 && loopOn;
                v.colour = c < 4 ? (loopOn ? juce::Colour (0xffff9a2a) : deckCol.darker (1.0f)) : juce::Colour (0xff6a6f76);
                return v;
            }
            v.label = stemsTransport (c);
            switch (c)
            {
                case 0: v.colour = deckCol; v.lit = true; break;
                case 1: v.lit = deck.playing.load(); v.colour = juce::Colour (v.lit ? 0xff5fd35a : 0xff2d5a2a); v.value = v.lit ? L ("lecture", "playing") : juce::String ("pause"); if (! v.lit && deck.hasTrack()) v.anim = 1; break;
                case 2: v.lit = deck.syncOn.load(); v.colour = v.lit ? juce::Colour (0xff3d8bff) : dimGrey; break;
                case 3: v.lit = deck.pfl.load(); v.colour = v.lit ? juce::Colour (0xffe8c040) : dimGrey; break;
                case 4: v.colour = juce::Colour (0xff8a9099); break;
                case 5: v.lit = deck.isMaster.load(); v.colour = v.lit ? juce::Colour (0xffff9a2a) : dimGrey; break;
                case 6: v.lit = deck.quantize.load(); v.colour = v.lit ? juce::Colour (0xffe8e8e8) : dimGrey; break;
                default: v.lit = deck.slip.load(); v.colour = v.lit ? juce::Colour (0xffe5484d) : dimGrey; break;
            }
            return v;
        }
        if (id >= 2000 && id < 2008)
        {
            stemsParam (id - 2000, 0, &v.label, &v.value, nullptr, nullptr);
            v.colour = id - 2000 < 4 ? live::stemColour (id - 2000) : deckCol;
            return v;
        }
        if (id >= Scene1 && id < Scene1 + 8)
        {
            const int i = id - Scene1;
            if (i < 4) { const bool on = deck.stemOn[(size_t) i].load(); v.label = L ("Couper ", "Mute ") + live::stemName (i); v.value = L ("tant que tenu", "while held"); v.lit = on; v.colour = on ? live::stemColour (i) : juce::Colour (0xff6a2a2c); }
            else if (i == 4) { v.label = L ("Tous ON", "All ON"); v.lit = true; v.colour = juce::Colour (0xffe8e8e8); }
            else if (i == 5 || i == 6) { v.label = i == 5 ? "Deck A" : "Deck B"; v.lit = d == i - 5; v.colour = v.lit ? (i == 5 ? juce::Colour (0xff3d8bff) : juce::Colour (0xffff8a3d)) : dimGrey; }
            else { v.label = "Beat FX"; v.lit = studio.dj.fxOn.load(); v.colour = juce::Colour (v.lit ? 0xffe5484d : 0xff5a2a2c); }
            return v;
        }
        if (id >= LowerRow && id < LowerRow + 8)
        {
            const int b = first + id - LowerRow;
            if (! juce::isPositiveAndBelow (b, (int) ds.blocks.size())) return v;
            const int sec = ds.blocks[(size_t) b].section;
            v.label = sec >= 0 && ds.kit != nullptr && ds.kit->sectionNames[(size_t) sec].isNotEmpty() ? live::sectionDisplayName (ds.kit->sectionNames[(size_t) sec]) : "m" + juce::String (ds.blocks[(size_t) b].startBar + 1);
            v.lit = b == cur;
            v.colour = v.lit ? juce::Colour (0xffe8e8e8) : dimGrey;
            return v;
        }
        switch (id)
        {
            case Session:    v.label = "SESSION"; v.value = L ("retour DJ", "back to DJ"); v.lit = true; v.colour = juce::Colour (0xff35d0a0); break;
            case New:        v.label = L ("Preparer", "Prepare"); v.value = L ("stems du deck", "deck stems"); v.colour = juce::Colour (0xff6a6f76); break;
            case Shift:      v.label = "Shift"; v.colour = dimGrey; break;
            default: break;
        }
        return v;
    }

    juce::String Push2Controller::stemsControlHelp (int id)
    {
        if (id >= 1000 && id < 1064)
        {
            const int r = padRowTop (id - 1000);
            if (r < 4)
                return L ("Matrice qui suit la musique : une rangee par stem (DRUMS, BASSE, VOIX, SYNTHES), une colonne par bloc du morceau (~8 mesures).\n"
                          "Colonne claire = le bloc qui joue ; pad eteint = le stem ne joue pas dans ce bloc ; rouge = stem coupe. La page avance toute seule.\n"
                          "Appui = aller a ce bloc (en lecture : saut de mesures entieres, le mix reste cale). SHIFT + pad = couper / remettre ce stem.",
                          "Matrix that follows the music: one row per stem (DRUMS, BASS, VOCALS, SYNTHS), one column per block of the track (~8 bars).\n"
                          "Bright column = the block playing; unlit pad = the stem is silent in this block; red = stem muted. The page advances by itself.\n"
                          "Press = go to this block (while playing: jumps by whole bars, the mix stays in sync). SHIFT + pad = mute / unmute this stem.");
            if (r == 4) return L ("Rangee 5 : pads 1-4 = DRUMS, BASSE, VOIX, SYNTHES ON / OFF (fondu de 12 ms, le reste du morceau intact).\n"
                                  "Pads 5-8 = SOLO de ce stem (re-appui = tous). Tous ON = le morceau d'origine, a l'identique.",
                                  "Row 5: pads 1-4 = DRUMS, BASS, VOCALS, SYNTHS ON / OFF (12 ms fade, the rest of the track untouched).\n"
                                  "Pads 5-8 = SOLO this stem (press again = all). All ON = the original track, identical.");
            if (r == 5) return L ("Hot cues 1-8 du deck (vide = pose le cue ; SHIFT = efface), comme en mode DJ.", "Deck hot cues 1-8 (empty = set the cue; SHIFT = delete), as in DJ mode.");
            if (r == 6) return L ("LOOP IN / OUT / RELOOP / AUTO 4 temps, puis sauts de -8, -1, +1, +8 mesures (cales sur la grille).", "LOOP IN / OUT / RELOOP / AUTO 4 beats, then jumps of -8, -1, +1, +8 bars (on the grid).");
            return L ("CUE (tenu = pre-ecoute) / PLAY / SYNC / CASQUE / DEBUT / MASTER / QUANTIZE / SLIP du deck.", "Deck CUE (held = preview) / PLAY / SYNC / PHONES / START / MASTER / QUANTIZE / SLIP.");
        }
        if (id >= 2000 && id < 2008)
            return L ("Encodeurs de la page STEMS : niveau de DRUMS, BASSE, VOIX, SYNTHES (100 % = d'origine), volume et filtre du deck,\n"
                      "SAUT (1 mesure par cran, SHIFT = 1 temps) et JOG (recaler a l'oreille en lecture, deplacer le curseur a l'arret).",
                      "STEMS page encoders: DRUMS, BASS, VOCALS, SYNTHS level (100 % = original), deck volume and filter,\n"
                      "JUMP (1 bar per step, SHIFT = 1 beat) and JOG (nudge by ear while playing, move the cursor when stopped).");
        if (id >= Scene1 && id < Scene1 + 8)
        {
            const juce::String h[] = { L ("Coupe les DRUMS tant que le bouton est tenu.", "Mutes the DRUMS while the button is held."),
                                       L ("Coupe la BASSE tant que le bouton est tenu.", "Mutes the BASS while the button is held."),
                                       L ("Coupe la VOIX tant que le bouton est tenu.", "Mutes the VOCALS while the button is held."),
                                       L ("Coupe les SYNTHES tant que le bouton est tenu.", "Mutes the SYNTHS while the button is held."),
                                       L ("Remet tous les stems (le morceau d'origine).", "Brings back all stems (the original track)."),
                                       L ("Page STEMS sur le deck A.", "STEMS page on deck A."), L ("Page STEMS sur le deck B.", "STEMS page on deck B."),
                                       "Beat FX ON / OFF." };
            return h[id - Scene1];
        }
        if (id >= LowerRow && id < LowerRow + 8) return L ("Va au bloc de cette colonne (meme chose que les pads du haut).", "Goes to this column's block (same as the top pads).");
        if (id == New) return L ("NEW : prepare les stems du morceau du deck (separation IA). Il continue de jouer ; les stems arrivent tout seuls.", "NEW: prepares the stems of the deck's track (AI separation). It keeps playing; the stems arrive on their own.");
        if (id == Session) return L ("SESSION : retour au mode DJ. (DJ -> LIVE -> VOIX -> STEMS -> DJ)", "SESSION: back to DJ mode. (DJ -> LIVE -> VOCALS -> STEMS -> DJ)");
        return L ("En page STEMS, cette commande garde sa fonction du mode DJ.", "On the STEMS page, this control keeps its DJ mode function.");
    }
}

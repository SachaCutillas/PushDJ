#include "Push2Map.h"

namespace pushdj
{
    const std::vector<Push2Map::ButtonInfo>& Push2Map::buttons()
    {
        static const std::vector<ButtonInfo> b {
            // colonne de gauche
            { 3,   "Tap Tempo",   Lc ("Re-caler le DAW sur le deck MASTER", "Re-sync the DAW to the MASTER deck"), false },
            { 9,   "Metronome",   Lc ("(libre en mode DJ)", "(free in DJ mode)"), false },
            { 118, "Delete",      Lc ("Modificateur (Effacer)", "Modifier (Delete)"), false },
            { 119, "Undo",        Lc ("Annuler", "Undo"), false },
            { 60,  "Mute",        Lc ("Choisir le deck A (touch strip = volume, TEMPO = BPM)", "Select deck A (touch strip = volume, TEMPO = BPM)"), false },
            { 61,  "Solo",        Lc ("Choisir le deck B (touch strip = volume, TEMPO = BPM)", "Select deck B (touch strip = volume, TEMPO = BPM)"), false },
            { 29,  "Stop Clip",   Lc ("Modificateur (SHIFT : stop des clips)", "Modifier (SHIFT: stop clips)"), false },
            { 35,  "Convert",     Lc ("Horloge MIDI : start / stop", "MIDI clock: start / stop"), false },
            { 117, "Double Loop", Lc ("(libre en mode DJ)", "(free in DJ mode)"), false },
            { 116, "Quantize",    Lc ("QUANTIZE des decks on / off", "Deck QUANTIZE on / off"), false },
            { 88,  "Duplicate",   Lc ("Modificateur (Dupliquer)", "Modifier (Duplicate)"), false },
            { 87,  "New",         Lc ("PREPARER le morceau suivant (SHIFT : autre deck)", "PREPARE the next track (SHIFT: other deck)"), false },
            { 90,  "Fixed Length",Lc ("(libre en mode DJ)", "(free in DJ mode)"), false },
            { 89,  "Automate",    Lc ("(libre en mode DJ)", "(free in DJ mode)"), false },
            { 86,  "Record",      Lc ("REC du mix", "Record the mix (REC)"), false },
            { 85,  "Play",        Lc ("PLAY du deck arrete (SHIFT : pause du deck le plus bas)", "PLAY the stopped deck (SHIFT: pause the quieter deck)"), false },
            // au-dessus / au-dessous de l'écran
            { 102, Lc ("Haut 1", "Upper 1"), Lc ("Page PILOTAGE (LPF, JOG, TEMPO, VOLUME)", "CONTROL page (LPF, JOG, TEMPO, VOLUME)"), false },
            { 103, Lc ("Haut 2", "Upper 2"), Lc ("Page FILTRE/TON", "FILTER/KEY page"), false },
            { 104, Lc ("Haut 3", "Upper 3"), Lc ("Page SAMPLES (volume des boucles, salle / casque, filtre master ; bas = 8 boucles)", "SAMPLES page (loop volume, room / phones, master filter; lower = 8 loops)"), false },
            { 105, Lc ("Haut 4", "Upper 4"), Lc ("Page FX", "FX page"), false },
            { 106, Lc ("Haut 5", "Upper 5"), Lc ("Page MIXER (2e appui : SORTIES ; SHIFT : OP-1 / AUX)", "MIXER page (2nd press: OUTPUTS; SHIFT: OP-1 / AUX)"), false },
            { 107, Lc ("Haut 6", "Upper 6"), Lc ("Page LOOP (SHIFT : GRILLE)", "LOOP page (SHIFT: GRID)"), false },
            { 108, Lc ("Haut 7", "Upper 7"), Lc ("Page BIBLIO", "LIBRARY page"), false },
            { 109, Lc ("Haut 8", "Upper 8"), Lc ("Page REGLAGES", "SETTINGS page"), false },
            { 20,  Lc ("Bas 1", "Lower 1"), Lc ("A CASQUE (SHIFT : charger A) - selon la page", "A PHONES (SHIFT: load A) - depends on page"), false },
            { 21,  Lc ("Bas 2", "Lower 2"), Lc ("ECOUTER le morceau (casque) ; PILOTAGE : RESET FILTRE A (filtres + EQ du deck) - selon la page", "PREVIEW the track (phones); CONTROL: RESET FILTER A (deck filters + EQ) - depends on page"), false },
            { 22,  Lc ("Bas 3", "Lower 3"), Lc ("COMPATIBLES - selon la page", "MATCHING - depends on page"), false },
            { 23,  Lc ("Bas 4", "Lower 4"), Lc ("BPM +/- - selon la page", "BPM +/- - depends on page"), false },
            { 24,  Lc ("Bas 5", "Lower 5"), Lc ("+ A SUIVRE (SHIFT : vider) ; PILOTAGE : B CASQUE - selon la page", "+ UP NEXT (SHIFT: clear); CONTROL: B PHONES - depends on page"), false },
            { 25,  Lc ("Bas 6", "Lower 6"), Lc ("PREPARER ; PILOTAGE : RESET FILTRE B (filtres + EQ du deck) - selon la page", "PREPARE; CONTROL: RESET FILTER B (deck filters + EQ) - depends on page"), false },
            { 26,  Lc ("Bas 7", "Lower 7"), Lc ("DOUBLE - selon la page", "DOUBLE - depends on page"), false },
            { 27,  Lc ("Bas 8", "Lower 8"), Lc ("B CASQUE (SHIFT : charger B) ; PILOTAGE : + A SUIVRE - selon la page", "B PHONES (SHIFT: load B); CONTROL: + UP NEXT - depends on page"), false },
            // colonne de droite
            { 30,  "Setup",       Lc ("Page REGLAGES (SHIFT : reglages du Push)", "SETTINGS page (SHIFT: Push settings)"), false },
            { 59,  "User",        Lc ("Entrer / sortir du mode DJ", "Enter / exit DJ mode"), true },
            { 52,  "Add Device",  Lc ("Vue STEMS du deck (2e appui : retour aux pads DJ)", "Deck STEMS view (2nd press: back to DJ pads)"), false },
            { 53,  "Add Track",   Lc ("+ A SUIVRE (morceau sous le curseur)", "+ UP NEXT (track under the cursor)"), false },
            { 110, "Device",      Lc ("Page EQ DECKS / EQ MASTER", "EQ DECKS / EQ MASTER page"), false },
            { 112, "Mix",         Lc ("Page MIXER", "MIXER page"), false },
            { 111, "Browse",      Lc ("Page BIBLIO", "LIBRARY page"), false },
            { 113, "Clip",        Lc ("Page JOG", "JOG page"), false },
            { 28,  "Master",      Lc ("Page MIXER (2e appui : SORTIES ; SHIFT : OP-1)", "MIXER page (2nd press: OUTPUTS; SHIFT: OP-1)"), false },
            { 36,  "Scene 1",     "BEAT FX on / off", false },
            { 37,  "Scene 2",     Lc ("BEAT FX : effet precedent", "BEAT FX: previous effect"), false },
            { 38,  "Scene 3",     Lc ("BEAT FX : effet suivant", "BEAT FX: next effect"), false },
            { 39,  "Scene 4",     Lc ("BEAT FX : temps -", "BEAT FX: beats -"), false },
            { 40,  "Scene 5",     Lc ("BEAT FX : temps +", "BEAT FX: beats +"), false },
            { 41,  "Scene 6",     Lc ("BEAT FX : cible A / B / A+B / MASTER", "BEAT FX: target A / B / A+B / MASTER"), false },
            { 42,  "Scene 7",     Lc ("COLOR FX suivant (SHIFT : precedent)", "Next COLOR FX (SHIFT: previous)"), false },
            { 43,  "Scene 8",     Lc ("Capture de l'entree OP-1 en boucle (SHIFT : 8 temps)", "Capture the OP-1 input as a loop (SHIFT: 8 beats)"), false },
            { 46,  Lc ("Haut (fleche)", "Up (arrow)"),   Lc ("Curseur de la bibliotheque vers le haut (boucle : x2)", "Library cursor up (loop: x2)"), false },
            { 47,  Lc ("Bas (fleche)", "Down (arrow)"),    Lc ("Curseur de la bibliotheque vers le bas (boucle : /2)", "Library cursor down (loop: /2)"), false },
            { 44,  Lc ("Gauche (fleche)", "Left (arrow)"), Lc ("Charger sur le deck A (SHIFT : double)", "Load to deck A (SHIFT: double)"), false },
            { 45,  Lc ("Droite (fleche)", "Right (arrow)"), Lc ("Charger sur le deck B (SHIFT : double)", "Load to deck B (SHIFT: double)"), false },
            { 56,  "Repeat",      Lc ("Page LOOP (SHIFT : GRILLE)", "LOOP page (SHIFT: GRID)"), false },
            { 57,  "Accent",      Lc ("Page FX", "FX page"), false },
            { 58,  "Scale",       Lc ("Page FILTRE/TON", "FILTER/KEY page"), false },
            { 31,  "Layout",      Lc ("Rangees du bas : slices du canal choisi / canaux 17-32", "Lower rows: slices of the selected channel / channels 17-32"), false },
            { 50,  "Note",        Lc ("Sortir du mode DJ (mode Note)", "Exit DJ mode (Note mode)"), true },
            { 51,  "Session",     Lc ("Sortir du mode DJ (mode Session)", "Exit DJ mode (Session mode)"), true },
            { 55,  "Octave +",    Lc ("Saut des pads x2", "Pad jump x2"), false },
            { 54,  "Octave -",    Lc ("Saut des pads /2", "Pad jump /2"), false },
            { 62,  "Page <",      Lc ("Page d'encodeurs precedente", "Previous encoder page"), false },
            { 63,  "Page >",      Lc ("Page d'encodeurs suivante", "Next encoder page"), false },
            { 49,  "Shift",       Lc ("SHIFT (seconde fonction ; tenu seul : aide)", "SHIFT (second function; held alone: help)"), true },
            { 48,  "Select",      Lc ("Modificateur (Selection)", "Modifier (Select)"), false },
        };
        return b;
    }

    const Push2Map::ButtonInfo* Push2Map::buttonInfo (int cc)
    {
        for (auto& b : buttons()) if (b.cc == cc) return &b;
        return nullptr;
    }

    const char* Push2Map::pageName (int page)
    {
        static const char* n[] = { "PILOTAGE", "FILTRE/TON", "SAMPLES", "FX", "MIXER", "LOOP", "BIBLIO", "REGLAGES", "GRILLE", "OP-1 / AUX",
                                   "EQ DECKS", "EQ MASTER", "JOG" };
        static const char* en[] = { "CONTROL", "FILTER/KEY", "SAMPLES", "FX", "MIXER", "LOOP", "LIBRARY", "SETTINGS", "GRID", "OP-1 / AUX",
                                    "EQ DECKS", "EQ MASTER", "JOG" };
        return juce::isPositiveAndBelow (page, numPages) ? (english() ? en[page] : n[page]) : "";
    }

    const char* Push2Map::rowDefault (int row)
    {
        static const char* r[] = {
            "Pads de performance (rangee 1) : 4 pour A, 4 pour B, selon le mode (HOT CUE, FX, JUMP, SAMPLER...)",
            "Pads de performance (rangee 2)",
            "Choix du mode des pads : HOT CUE|KEYBOARD  PAD FX1|FX2  BEAT JUMP|LOOP  SAMPLER|KEY SHIFT",
            "Boucles : LOOP IN  LOOP OUT  RELOOP/EXIT  AUTO 4 (SHIFT : 1/2  x2  CAPTURE  LOOP SYNC)",
            "SLIP  MASTER TEMPO  SYNC+TON  MASTER (SHIFT : VINYL - TON 0 QUANTIZE)",
            "CUE  PLAY  SYNC  CASQUE (SHIFT : debut  censor  tempo 0)",
            "Samples one-shot 1-8 (canaux 1-8 du Channel Rack)",
            "Samples one-shot 9-16 (canaux 9-16)" };
        static const char* en[] = {
            "Performance pads (row 1): 4 for A, 4 for B, depending on the mode (HOT CUE, FX, JUMP, SAMPLER...)",
            "Performance pads (row 2)",
            "Pad mode select: HOT CUE|KEYBOARD  PAD FX1|FX2  BEAT JUMP|LOOP  SAMPLER|KEY SHIFT",
            "Loops: LOOP IN  LOOP OUT  RELOOP/EXIT  AUTO 4 (SHIFT: 1/2  x2  CAPTURE  LOOP SYNC)",
            "SLIP  MASTER TEMPO  SYNC+KEY  MASTER (SHIFT: VINYL - KEY 0 QUANTIZE)",
            "CUE  PLAY  SYNC  PHONES (SHIFT: start  censor  tempo 0)",
            "One-shot samples 1-8 (Channel Rack channels 1-8)",
            "One-shot samples 9-16 (channels 9-16)" };
        return english() ? en[juce::jlimit (0, 7, row)] : r[juce::jlimit (0, 7, row)];
    }

    const char* Push2Map::fixedEncoder (int index)
    {
        if (index == 8) return Lc ("MASTER : crossfader", "MASTER: crossfader");
        if (index == 9) return Lc ("TEMPO : BPM du deck touche en dernier (MUTE = A, SOLO = B)", "TEMPO: BPM of the last touched deck (MUTE = A, SOLO = B)");
        if (index == 10) return Lc ("SWING : niveau du BEAT FX", "SWING: BEAT FX level");
        return "";
    }

    std::vector<Push2Map::Action> Push2Map::actions()
    {
        std::vector<Action> a;
        a.push_back ({ "", L ("Fonction d'origine", "Default function"), "" });
        a.push_back ({ "none", L ("Desactive", "Disabled"), "" });
        for (int d = 0; d < 2; ++d)
        {
            const juce::String dn = d == 0 ? "A" : "B";
            a.push_back ({ "play:" + juce::String (d), "PLAY / PAUSE deck " + dn, "Decks" });
            a.push_back ({ "cue:" + juce::String (d), "CUE deck " + dn, "Decks" });
            a.push_back ({ "sync:" + juce::String (d), "SYNC deck " + dn, "Decks" });
            a.push_back ({ "master:" + juce::String (d), "MASTER deck " + dn, "Decks" });
            a.push_back ({ "load:" + juce::String (d), L ("Charger le morceau choisi sur ", "Load the selected track to ") + dn, "Decks" });
            a.push_back ({ "follow:" + juce::String (d), L ("APRES ", "AFTER ") + juce::String (d == 0 ? "B" : "A") + L (" (enchainement prevu, deck ", " (planned transition, deck ") + dn + ")", "Decks" });
        }
        for (int k = 0; k < 8; ++k) a.push_back ({ "loop:" + juce::String (k), L ("Boucle ", "Loop ") + juce::String (k + 1) + L (" (lancer / arreter)", " (start / stop)"), L ("Sampler & boucles", "Sampler & loops") });
        for (int k = 0; k < 16; ++k) a.push_back ({ "shot:" + juce::String (k), "One-shot " + juce::String (k + 1), L ("Sampler & boucles", "Sampler & loops") });
        for (int p = 0; p < numPages; ++p) a.push_back ({ "page:" + juce::String (p), "Page " + juce::String (pageName (p)), L ("Pages d'encodeurs", "Encoder pages") });
        a.push_back ({ "stems", L ("Vue STEMS du deck (aller / retour)", "Deck STEMS view (toggle)"), L ("Pages d'encodeurs", "Encoder pages") });
        for (auto& b : buttons())
            if (! b.locked) a.push_back ({ "cc:" + juce::String (b.cc), juce::String (b.name) + L (" : ", ": ") + b.djDefault, L ("Fonction d'un autre bouton", "Another button's function") });
        return a;
    }

    juce::String Push2Map::actionName (const juce::String& id)
    {
        for (auto& a : actions()) if (a.id == id) return a.name;
        return id;
    }

    juce::String Push2Map::buttonAction (int cc) const
    {
        const juce::ScopedLock sl (lock);
        auto it = buttonMap.find (cc);
        return it != buttonMap.end() ? it->second : juce::String();
    }

    void Push2Map::setButtonAction (int cc, const juce::String& id)
    {
        {
            const juce::ScopedLock sl (lock);
            if (id.isEmpty() || id == "cc:" + juce::String (cc)) buttonMap.erase (cc);
            else buttonMap[cc] = id;
        }
        ++version;
    }

    void Push2Map::encoderTarget (int page, int index, int& outPage, int& outIndex) const
    {
        outPage = page; outIndex = index;
        const juce::ScopedLock sl (lock);
        if (auto it = encoderMap.find (page * 8 + index); it != encoderMap.end()) { outPage = it->second / 8; outIndex = it->second % 8; }
    }

    void Push2Map::setEncoderTarget (int page, int index, int tp, int ti)
    {
        {
            const juce::ScopedLock sl (lock);
            if (tp == page && ti == index) encoderMap.erase (page * 8 + index);
            else encoderMap[page * 8 + index] = tp * 8 + ti;
        }
        ++version;
    }

    bool Push2Map::encoderRemapped (int page, int index) const
    {
        const juce::ScopedLock sl (lock);
        return encoderMap.count (page * 8 + index) > 0;
    }

    int Push2Map::logicalPad (int pad) const
    {
        const int rowTop = 7 - pad / 8, col = pad % 8;
        return (7 - rowFunction (rowTop)) * 8 + col;
    }

    bool Push2Map::isDefault() const
    {
        const juce::ScopedLock sl (lock);
        for (int r = 0; r < 8; ++r) if (rows[(size_t) r].load() != r) return false;
        return buttonMap.empty() && encoderMap.empty();
    }

    void Push2Map::resetAll()
    {
        {
            const juce::ScopedLock sl (lock);
            buttonMap.clear(); encoderMap.clear();
        }
        for (int r = 0; r < 8; ++r) rows[(size_t) r] = r;
        ++version;
    }

    std::unique_ptr<juce::XmlElement> Push2Map::toXml() const
    {
        auto x = std::make_unique<juce::XmlElement> ("PUSH2DJMAP");
        const juce::ScopedLock sl (lock);
        for (auto& [cc, id] : buttonMap) { auto* e = x->createNewChildElement ("BUTTON"); e->setAttribute ("cc", cc); e->setAttribute ("action", id); }
        for (auto& [k, v] : encoderMap)
        {
            auto* e = x->createNewChildElement ("ENCODER");
            e->setAttribute ("page", k / 8); e->setAttribute ("index", k % 8);
            e->setAttribute ("toPage", v / 8); e->setAttribute ("toIndex", v % 8);
        }
        juce::StringArray r;
        for (int i = 0; i < 8; ++i) r.add (juce::String (rows[(size_t) i].load()));
        x->setAttribute ("rows", r.joinIntoString (","));
        return x;
    }

    void Push2Map::fromXml (const juce::XmlElement* x)
    {
        resetAll();
        if (x == nullptr) return;
        {
            const juce::ScopedLock sl (lock);
            for (auto* e : x->getChildWithTagNameIterator ("BUTTON"))
                if (auto* bi = buttonInfo (e->getIntAttribute ("cc")); bi != nullptr && ! bi->locked)
                    buttonMap[bi->cc] = e->getStringAttribute ("action");
            for (auto* e : x->getChildWithTagNameIterator ("ENCODER"))
            {
                const int p = e->getIntAttribute ("page"), i = e->getIntAttribute ("index");
                const int tp = e->getIntAttribute ("toPage"), ti = e->getIntAttribute ("toIndex");
                if (juce::isPositiveAndBelow (p, numPages) && juce::isPositiveAndBelow (tp, numPages) && juce::isPositiveAndBelow (i, 8) && juce::isPositiveAndBelow (ti, 8))
                    encoderMap[p * 8 + i] = tp * 8 + ti;
            }
        }
        const auto r = juce::StringArray::fromTokens (x->getStringAttribute ("rows"), ",", "");
        for (int i = 0; i < 8 && i < r.size(); ++i) rows[(size_t) i] = juce::jlimit (0, 7, r[i].getIntValue());
        ++version;
    }
}

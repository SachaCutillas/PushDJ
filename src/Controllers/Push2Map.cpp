#include "Push2Map.h"

namespace pushdj
{
    const std::vector<Push2Map::ButtonInfo>& Push2Map::buttons()
    {
        static const std::vector<ButtonInfo> b {
            // colonne de gauche
            { 3,   "Tap Tempo",   "Re-caler le DAW sur le deck MASTER", false },
            { 9,   "Metronome",   "(libre en mode DJ)", false },
            { 118, "Delete",      "Modificateur (Effacer)", false },
            { 119, "Undo",        "Annuler", false },
            { 60,  "Mute",        "Choisir le deck A (touch strip = volume, TEMPO = BPM)", false },
            { 61,  "Solo",        "Choisir le deck B (touch strip = volume, TEMPO = BPM)", false },
            { 29,  "Stop Clip",   "Modificateur (SHIFT : stop des clips)", false },
            { 35,  "Convert",     "Horloge MIDI : start / stop", false },
            { 117, "Double Loop", "(libre en mode DJ)", false },
            { 116, "Quantize",    "QUANTIZE des decks on / off", false },
            { 88,  "Duplicate",   "Modificateur (Dupliquer)", false },
            { 87,  "New",         "PREPARER le morceau suivant (SHIFT : autre deck)", false },
            { 90,  "Fixed Length","(libre en mode DJ)", false },
            { 89,  "Automate",    "(libre en mode DJ)", false },
            { 86,  "Record",      "REC du mix", false },
            { 85,  "Play",        "PLAY du deck arrete (SHIFT : pause du deck le plus bas)", false },
            // au-dessus / au-dessous de l'écran
            { 102, "Haut 1", "Page PILOTAGE (LPF, JOG, TEMPO, VOLUME)", false },
            { 103, "Haut 2", "Page FILTRE/TON", false },
            { 104, "Haut 3", "Page SAMPLES (volume des boucles, salle / casque, filtre master ; bas = 8 boucles)", false },
            { 105, "Haut 4", "Page FX", false },
            { 106, "Haut 5", "Page MIXER (2e appui : SORTIES ; SHIFT : OP-1 / AUX)", false },
            { 107, "Haut 6", "Page LOOP (SHIFT : GRILLE)", false },
            { 108, "Haut 7", "Page BIBLIO", false },
            { 109, "Haut 8", "Page REGLAGES", false },
            { 20,  "Bas 1", "A CASQUE (SHIFT : charger A) - selon la page", false },
            { 21,  "Bas 2", "ECOUTER le morceau (casque) ; PILOTAGE : RESET FILTRE A (filtres + EQ du deck) - selon la page", false },
            { 22,  "Bas 3", "COMPATIBLES - selon la page", false },
            { 23,  "Bas 4", "BPM +/- - selon la page", false },
            { 24,  "Bas 5", "+ A SUIVRE (SHIFT : vider) ; PILOTAGE : B CASQUE - selon la page", false },
            { 25,  "Bas 6", "PREPARER ; PILOTAGE : RESET FILTRE B (filtres + EQ du deck) - selon la page", false },
            { 26,  "Bas 7", "DOUBLE - selon la page", false },
            { 27,  "Bas 8", "B CASQUE (SHIFT : charger B) ; PILOTAGE : + A SUIVRE - selon la page", false },
            // colonne de droite
            { 30,  "Setup",       "Page REGLAGES (SHIFT : reglages du Push)", false },
            { 59,  "User",        "Entrer / sortir du mode DJ", true },
            { 52,  "Add Device",  "Vue STEMS du deck (2e appui : retour aux pads DJ)", false },
            { 53,  "Add Track",   "+ A SUIVRE (morceau sous le curseur)", false },
            { 110, "Device",      "Page EQ DECKS / EQ MASTER", false },
            { 112, "Mix",         "Page MIXER", false },
            { 111, "Browse",      "Page BIBLIO", false },
            { 113, "Clip",        "Page JOG", false },
            { 28,  "Master",      "Page MIXER (2e appui : SORTIES ; SHIFT : OP-1)", false },
            { 36,  "Scene 1",     "BEAT FX on / off", false },
            { 37,  "Scene 2",     "BEAT FX : effet precedent", false },
            { 38,  "Scene 3",     "BEAT FX : effet suivant", false },
            { 39,  "Scene 4",     "BEAT FX : temps -", false },
            { 40,  "Scene 5",     "BEAT FX : temps +", false },
            { 41,  "Scene 6",     "BEAT FX : cible A / B / A+B / MASTER", false },
            { 42,  "Scene 7",     "COLOR FX suivant (SHIFT : precedent)", false },
            { 43,  "Scene 8",     "Capture de l'entree OP-1 en boucle (SHIFT : 8 temps)", false },
            { 46,  "Haut (fleche)",   "Curseur de la bibliotheque vers le haut (boucle : x2)", false },
            { 47,  "Bas (fleche)",    "Curseur de la bibliotheque vers le bas (boucle : /2)", false },
            { 44,  "Gauche (fleche)", "Charger sur le deck A (SHIFT : double)", false },
            { 45,  "Droite (fleche)", "Charger sur le deck B (SHIFT : double)", false },
            { 56,  "Repeat",      "Page LOOP (SHIFT : GRILLE)", false },
            { 57,  "Accent",      "Page FX", false },
            { 58,  "Scale",       "Page FILTRE/TON", false },
            { 31,  "Layout",      "Rangees du bas : slices du canal choisi / canaux 17-32", false },
            { 50,  "Note",        "Sortir du mode DJ (mode Note)", true },
            { 51,  "Session",     "Sortir du mode DJ (mode Session)", true },
            { 55,  "Octave +",    "Saut des pads x2", false },
            { 54,  "Octave -",    "Saut des pads /2", false },
            { 62,  "Page <",      "Page d'encodeurs precedente", false },
            { 63,  "Page >",      "Page d'encodeurs suivante", false },
            { 49,  "Shift",       "SHIFT (seconde fonction ; tenu seul : aide)", true },
            { 48,  "Select",      "Modificateur (Selection)", false },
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
        return juce::isPositiveAndBelow (page, numPages) ? n[page] : "";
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
        return r[juce::jlimit (0, 7, row)];
    }

    const char* Push2Map::fixedEncoder (int index)
    {
        if (index == 8) return "MASTER : crossfader";
        if (index == 9) return "TEMPO : BPM du deck touche en dernier (MUTE = A, SOLO = B)";
        if (index == 10) return "SWING : niveau du BEAT FX";
        return "";
    }

    std::vector<Push2Map::Action> Push2Map::actions()
    {
        std::vector<Action> a;
        a.push_back ({ "", "Fonction d'origine", "" });
        a.push_back ({ "none", "Desactive", "" });
        for (int d = 0; d < 2; ++d)
        {
            const juce::String dn = d == 0 ? "A" : "B";
            a.push_back ({ "play:" + juce::String (d), "PLAY / PAUSE deck " + dn, "Decks" });
            a.push_back ({ "cue:" + juce::String (d), "CUE deck " + dn, "Decks" });
            a.push_back ({ "sync:" + juce::String (d), "SYNC deck " + dn, "Decks" });
            a.push_back ({ "master:" + juce::String (d), "MASTER deck " + dn, "Decks" });
            a.push_back ({ "load:" + juce::String (d), "Charger le morceau choisi sur " + dn, "Decks" });
            a.push_back ({ "follow:" + juce::String (d), "APRES " + juce::String (d == 0 ? "B" : "A") + " (enchainement prevu, deck " + dn + ")", "Decks" });
        }
        for (int k = 0; k < 8; ++k) a.push_back ({ "loop:" + juce::String (k), "Boucle " + juce::String (k + 1) + " (lancer / arreter)", "Sampler & boucles" });
        for (int k = 0; k < 16; ++k) a.push_back ({ "shot:" + juce::String (k), "One-shot " + juce::String (k + 1), "Sampler & boucles" });
        for (int p = 0; p < numPages; ++p) a.push_back ({ "page:" + juce::String (p), "Page " + juce::String (pageName (p)), "Pages d'encodeurs" });
        a.push_back ({ "stems", "Vue STEMS du deck (aller / retour)", "Pages d'encodeurs" });
        for (auto& b : buttons())
            if (! b.locked) a.push_back ({ "cc:" + juce::String (b.cc), juce::String (b.name) + " : " + b.djDefault, "Fonction d'un autre bouton" });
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

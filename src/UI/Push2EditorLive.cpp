// Onglet Push 2, vue LIVE : quand le Push est en mode LIVE (SESSION dans le mode DJ), la matrice dessinée montre ce que
// fait chaque commande : pads de sections (stem x section, état en direct), rangées du bas (notes, chops ou accords),
// boutons de scène et du bas, encodeurs de la page LIVE, écran du Push. Un clic joue comme sur le Push.
#include "Push2EditorView.h"
#include "../Controllers/Push2Controller.h"
#include "../Live/LiveSet.h"

namespace pushdj
{
    void Push2EditorView::liveSetShown (bool on)
    {
        liveShown = on;
        for (juce::Component* c : { (juce::Component*) &pageBox, (juce::Component*) &assignBox, (juce::Component*) &resetOne,
                                    (juce::Component*) &resetAll, (juce::Component*) &followPush })
            c->setVisible (! on);
        liveToggle.setButtonText (on ? L ("Retour DJ", "Back to DJ") : L ("Passer en LIVE", "Switch to LIVE"));
        stemsBtn.setButtonText (on && studio.push != nullptr && studio.push->isLiveStems() ? L ("STEMS (actif)", "STEMS (on)") : L ("Page STEMS", "STEMS page"));
        if (on && (selected < 1000 || selected >= 1064)) selected = 1000 + 7 * 8;   // pad DRUMS de la 1re section
        refreshInspector();
        repaint();
    }

    void Push2EditorView::liveRefreshSide()
    {
        if (studio.push == nullptr) return;
        const auto v = studio.push->liveControlView (selected);
        juce::String t = v.label;
        if (v.value.isNotEmpty()) t << "  " << v.value;
        if (t.isEmpty()) if (auto* b = Push2Map::buttonInfo (selected)) t = b->name;
        if (t.isEmpty() && selected >= 1000 && selected < 1064) t = L ("Pad vide", "Empty pad");
        title.setText (t, juce::dontSendNotification);
        info.setText (studio.push->liveControlHelp (selected), juce::dontSendNotification);
    }

    void Push2EditorView::paintLive (juce::Graphics& g)
    {
        auto& push = *studio.push;
        push.liveSync();
        auto* ls = studio.liveSet.get();
        const LiveKit* kit = ls != nullptr ? ls->kit() : nullptr;

        // en-tête
        g.setColour (Theme::text); g.setFont (Theme::font (15.0f, true));
        juce::String head = push.isLiveStems() ? L ("PUSH 2  -  page STEMS", "PUSH 2  -  STEMS page") : push.isLiveVox() ? L ("PUSH 2  -  mode LIVE, page VOIX", "PUSH 2  -  LIVE mode, VOCALS page") : L ("PUSH 2  -  mode LIVE", "PUSH 2  -  LIVE mode");
        if (push.isLiveStems())
        {
            const int d = push.liveStemsDeck();
            auto t = studio.dj.deck (d).getTrack();
            head << "  -  deck " << (d == 0 ? "A" : "B") << "  -  " << (t != nullptr ? t->title : L ("deck vide", "empty deck"))
                 << "  (" << (ls != nullptr ? ls->deckStemsState (d) : juce::String()) << ")";
        }
        else if (kit != nullptr) head << "  -  " << kit->title << "  (" << (ls->heardKey() >= 0 ? Keys::name (ls->heardKey()) : juce::String ("?")) << ")";
        else head << L ("  -  aucun kit (onglet Preparation : Charger en LIVE, ou NEW sur le Push)", "  -  no kit (Prep tab: Load in LIVE, or NEW on the Push)");
        g.drawText (head, pushArea.withHeight (22).withTrimmedLeft (254), juce::Justification::centredLeft, true);
        g.setColour (Theme::textDim); g.setFont (Theme::font (12.0f));
        if (! push.isLiveStems())
            g.drawText (L ("Clic = comme sur le Push.  Molette sur un encodeur = tourner.", "Click = same as on the Push.  Mouse wheel on an encoder = turn it."), pushArea.withHeight (22), juce::Justification::centredRight);

        // corps du Push
        g.setColour (juce::Colour (0xff141518)); g.fillRoundedRectangle (canvas, 14 * scale);
        g.setColour (juce::Colour (0xff2a2d31)); g.drawRoundedRectangle (canvas, 14 * scale, 2);

        const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const float pulse = 0.55f + 0.45f * (float) std::sin (t * juce::MathConstants<double>::twoPi * 2.0);
        const bool blinkOn = std::fmod (t, 0.5) < 0.25;

        for (auto& c : ctls)
        {
            auto r = toScreen (c.r);
            const bool sel = c.id == selected, hov = c.id == hover;
            if (c.id == 3001)
            {
                // l'écran du Push, tel quel
                g.setColour (juce::Colour (0xff050607)); g.fillRoundedRectangle (r, 4);
                const auto frame = push.getFrame();
                if (frame.isValid())
                {
                    auto fr = r.reduced (3);
                    const float k = std::min (fr.getWidth() / (float) frame.getWidth(), fr.getHeight() / (float) frame.getHeight());
                    const auto dst = juce::Rectangle<float> (frame.getWidth() * k, frame.getHeight() * k).withCentre (fr.getCentre());
                    g.drawImage (frame, dst, juce::RectanglePlacement::stretchToFit);
                }
                continue;
            }
            if (c.id == 3000)
            {
                g.setColour (juce::Colour (0xff2a2d31)); g.fillRoundedRectangle (r, 4);
                continue;
            }
            const auto v = push.liveControlView (c.id);
            const bool active = v.label.isNotEmpty();
            juce::String label = v.label;
            bool dimLabel = false;
            if (! active)
            {
                // commande inchangée (fonction du mode DJ) : libellé d'origine, en gris
                if (c.id < 128) if (auto* b = Push2Map::buttonInfo (c.id)) label = b->name;
                if (c.id >= 102 && c.id <= 109) label = Push2Map::pageName (c.id - 102);
                if (c.id >= 1000 && c.id < 1064) label = {};
                dimLabel = true;
            }
            if (c.round)
            {
                g.setColour (juce::Colour (0xff2a2d31)); g.fillEllipse (r);
                g.setColour (active ? v.colour : juce::Colour (0xff4a4f56)); g.drawEllipse (r.reduced (2), active ? 3.0f : 2.0f);
                if (sel) { g.setColour (juce::Colours::white); g.drawEllipse (r.expanded (3), 2); }
                g.setColour (active ? Theme::text : Theme::textDim); g.setFont (Theme::font (10.5f * scale + 1.5f, true));
                g.drawFittedText (label + (v.value.isNotEmpty() ? "\n" + v.value : juce::String()),
                                  toScreen ({ c.r.getX() - 26, c.r.getBottom() + 2, c.r.getWidth() + 52, 30 }).toNearestInt(),
                                  juce::Justification::centredTop, 2);
                continue;
            }
            auto fill = active ? v.colour : juce::Colour (0xff24272b);
            if (v.anim == 1) fill = fill.withMultipliedBrightness (pulse);
            if (v.anim == 2 && ! blinkOn) fill = fill.darker (1.2f);
            if (hov) fill = fill.brighter (0.2f);
            g.setColour (fill); g.fillRoundedRectangle (r, 3);
            if (v.lit && c.id >= 1000 && c.id < 1064 && (7 - (c.id - 1000) / 8) < 4)
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f)); g.drawRoundedRectangle (r.reduced (1), 3, 2.0f);
            }
            if (sel) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r.expanded (2), 4, 2); }
            // texte lisible sur la couleur du pad
            const bool lightBg = fill.getPerceivedBrightness() > 0.6f;
            g.setColour (dimLabel ? Theme::textDim.withAlpha (0.6f) : lightBg ? juce::Colours::black : juce::Colours::white);
            g.setFont (Theme::font (10.0f * scale + 1.5f, true));
            if (v.value.isNotEmpty() && r.getHeight() > 26)
            {
                auto tr = r.reduced (3, 2);
                g.drawFittedText (label, tr.removeFromTop (tr.getHeight() * 0.5f).toNearestInt(), juce::Justification::centredBottom, 1);
                g.setFont (Theme::font (9.0f * scale + 1.5f));
                g.drawFittedText (v.value, tr.toNearestInt(), juce::Justification::centredTop, 1, 0.7f);
            }
            else
                g.drawFittedText (label + (v.value.isNotEmpty() ? " " + v.value : juce::String()), r.reduced (3, 1).toNearestInt(), juce::Justification::centred, 2);
        }

        // panneau de droite : la commande choisie + légende
        g.setColour (Theme::bgDarker); g.fillRoundedRectangle (sideArea.toFloat(), 6);
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
        g.drawText (L ("MODE LIVE  -  commande choisie", "LIVE MODE  -  selected control"), sideArea.reduced (8).withHeight (18), juce::Justification::centredLeft);
        auto legend = sideArea.reduced (8).removeFromBottom (150);
        g.setFont (Theme::font (11.5f));
        if (push.isLiveStems())
            g.drawFittedText (L ("Page STEMS : le morceau du deck joue du debut a la fin, comme en DJ.\n"
                                 "Rangees 1-4 : DRUMS, BASSE, VOIX, SYNTHES x blocs du morceau ; la colonne claire suit la lecture, la page avance seule ; "
                                 "clic = aller a ce bloc (cale sur la mesure).\n"
                                 "Rangee 5 : stems ON / OFF puis SOLO.  6 : hot cues.  7 : boucle et sauts.  8 : CUE PLAY SYNC CASQUE...\n"
                                 "Scenes 1-4 : couper tant que tenu ; 5 tous ON ; 6 / 7 deck A / B.  SESSION = retour DJ.",
                                 "STEMS page: the deck's track plays from start to end, as in DJ mode.\n"
                                 "Rows 1-4: DRUMS, BASS, VOCALS, SYNTHS x blocks of the track; the bright column follows playback, the page scrolls by itself; "
                                 "click = jump to that block (quantized to the bar).\n"
                                 "Row 5: stems ON / OFF then SOLO.  6: hot cues.  7: loop and jumps.  8: CUE PLAY SYNC PHONES...\n"
                                 "Scenes 1-4: mute while held; 5 all ON; 6 / 7 deck A / B.  SESSION = back to DJ."),
                              legend, juce::Justification::bottomLeft, 10);
        else if (push.isLiveVox())
            g.drawFittedText (L ("Page VOIX : rangees 1-4 = phrases, 5-8 = mots de la voix (blanc = joue ; pulse = attend la grille).\n"
                                 "Scenes 1-3 : grille, TENU / ENTIER, stop des chops ; 4-8 comme la page LIVE.\n"
                                 "SESSION = retour DJ.  En gris : commandes qui gardent leur fonction DJ.",
                                 "VOCALS page: rows 1-4 = phrases, 5-8 = words of the vocal (white = playing; pulsing = waiting for the grid).\n"
                                 "Scenes 1-3: grid, HOLD / FULL, stop chops; 4-8 as on the LIVE page.\n"
                                 "SESSION = back to DJ.  Greyed out: controls that keep their DJ function."),
                              legend, juce::Justification::bottomLeft, 10);
        else
            g.drawFittedText (L ("Rangees 1-4 : DRUMS, BASSE, VOIX, SYNTHES x sections (couleur vive = joue ; pulse = part a la mesure ; "
                                 "clignote = s'arrete a la mesure).\n"
                                 "Rangees 5-8 : ",
                                 "Rows 1-4: DRUMS, BASS, VOCALS, SYNTHS x sections (bright colour = playing; pulsing = starts at the next bar; "
                                 "blinking = stops at the next bar).\n"
                                 "Rows 5-8: ")
                              + (kit != nullptr ? L ("selon LAYOUT (clavier, mots, chop au clavier, accords).", "depends on LAYOUT (keyboard, words, keyboard chop, chords).")
                                                : L ("chargez un kit.", "load a kit.")) + "\n"
                              + L ("Scenes : stop par stem, tout stop, casque, Beat FX, suivi de tonalite.\n"
                                   "Boutons du bas : lancer une section entiere.  SESSION = page VOIX, puis STEMS.\n"
                                   "En gris : commandes qui gardent leur fonction DJ.",
                                   "Scenes: stop per stem, stop all, phones, Beat FX, key follow.\n"
                                   "Lower buttons: launch a whole section.  SESSION = VOCALS page, then STEMS.\n"
                                   "Greyed out: controls that keep their DJ function."),
                              legend, juce::Justification::bottomLeft, 10);
        if (studio.push != nullptr) liveRefreshSide();
    }
}

#include "Push2EditorView.h"
#include "../Controllers/Push2Controller.h"

namespace pushdj
{
    namespace
    {
        const juce::Colour teal (0xff35d0a0), colA (0xff3d8bff), colB (0xffff8a3d);
        constexpr float VW = 1180.0f, VH = 690.0f;      // Push dessiné (coordonnées virtuelles)

        // libellés des pads (fonction d'origine de chaque rangée, 4 colonnes par deck)
        const char* rowPads[6][4] = {
            { "PERF 1", "PERF 2", "PERF 3", "PERF 4" },
            { "PERF 5", "PERF 6", "PERF 7", "PERF 8" },
            { "HOT CUE", "PAD FX", "JUMP", "SAMPLER" },
            { "LOOP IN", "LOOP OUT", "RELOOP", "AUTO 4" },
            { "SLIP", "M.TEMPO", "SYNC+TON", "MASTER" },
            { "CUE", "PLAY", "SYNC", "CASQUE" } };
        const char* rowShortNames[8] = { "Perf. 1", "Perf. 2", "Modes", "Boucles", "Slip/MT", "Transport", "Samples 1-8", "Samples 9-16" };
        // libellés à afficher (traduits)
        juce::String rowPadLabel (int row, int col)
        {
            if (row == 4 && col == 2) return L ("SYNC+TON", "SYNC+KEY");
            if (row == 5 && col == 3) return L ("CASQUE", "PHONES");
            return rowPads[row][col];
        }
        juce::String rowShortName (int row) { return row == 3 ? L ("Boucles", "Loops") : juce::String (rowShortNames[row]); }
    }

    Push2EditorView::Push2EditorView (Studio& s) : StudioView (s)
    {
        buildLayout();
        for (int p = 0; p < Push2Map::numPages; ++p) pageBox.addItem (Push2Map::pageName (p), p + 1);
        pageBox.setSelectedId (1, juce::dontSendNotification);
        pageBox.onChange = [this] { page = pageBox.getSelectedId() - 1; refreshInspector(); repaint(); };
        addAndMakeVisible (pageBox);
        followPush.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (followPush);
        assignBox.onChange = [this] { applyAssign(); };
        addAndMakeVisible (assignBox);
        resetOne.onClick = [this]
        {
            auto& m = studio.push2Map;
            if (selected >= 2000 && selected < 2008) m.setEncoderTarget (page, selected - 2000, page, selected - 2000);
            else if (selected >= 1000 && selected < 1064) { const int row = 7 - (selected - 1000) / 8; m.setRowFunction (row, row); }
            else if (selected < 128) m.setButtonAction (selected, {});
            studio.savePush2Map();
            refreshInspector(); repaint();
        };
        resetAll.onClick = [this]
        {
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Push 2", L ("Remettre toutes les commandes du mode DJ comme a l'origine ?", "Reset all DJ mode controls to their defaults?"),
                                                L ("Tout retablir", "Reset all"), L ("Annuler", "Cancel"), nullptr,
                                                juce::ModalCallbackFunction::create ([this] (int r)
                                                {
                                                    if (r == 0) return;
                                                    studio.push2Map.resetAll(); studio.savePush2Map(); refreshInspector(); repaint();
                                                }));
        };
        addAndMakeVisible (resetOne);
        addAndMakeVisible (resetAll);
        title.setFont (Theme::font (18.0f, true));
        info.setFont (Theme::font (13.0f));
        info.setJustificationType (juce::Justification::topLeft);
        info.setColour (juce::Label::textColourId, Theme::text);
        addAndMakeVisible (title);
        addAndMakeVisible (info);
        liveToggle.onClick = [this] { if (studio.push != nullptr) studio.push->toggleLiveFromApp(); };
        addAndMakeVisible (liveToggle);
        stemsBtn.onClick = [this] { if (studio.push != nullptr) studio.push->openStemsFromApp(); };
        addAndMakeVisible (stemsBtn);
        refreshInspector();
    }

    //==============================================================================
    void Push2EditorView::buildLayout()
    {
        ctls.clear();
        auto add = [this] (int id, float x, float y, float w, float h, bool round = false) { ctls.push_back ({ id, { x, y, w, h }, round }); };
        // encodeurs
        add (2009, 30, 18, 44, 44, true);
        add (2010, 96, 18, 44, 44, true);
        for (int i = 0; i < 8; ++i) add (2000 + i, 222.0f + i * 96, 18, 44, 44, true);
        add (2008, 1100, 18, 44, 44, true);
        // colonne de gauche (2 x 8)
        const int left[8][2] = { { 3, 9 }, { 118, 119 }, { 60, 61 }, { 29, 35 }, { 117, 116 }, { 88, 87 }, { 90, 89 }, { 86, 85 } };
        for (int k = 0; k < 8; ++k)
            for (int c = 0; c < 2; ++c) add (left[k][c], 20.0f + c * 76, 96.0f + k * 40, 70, 30);
        // au-dessus / au-dessous de l'écran
        for (int i = 0; i < 8; ++i) add (102 + i, 200.0f + i * 96, 90, 88, 24);
        add (3001, 200, 120, 760, 106);
        for (int i = 0; i < 8; ++i) add (20 + i, 200.0f + i * 96, 232, 88, 24);
        // touch strip + pads + scènes
        add (3000, 174, 272, 16, 8 * 46 - 6);
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c) add (1000 + (7 - r) * 8 + c, 200.0f + c * 96, 272.0f + r * 46, 88, 40);
        for (int r = 0; r < 8; ++r) add (36 + r, 972, 272.0f + r * 46, 46, 40);
        // colonne de droite
        const int right[5][2] = { { 30, 59 }, { 52, 53 }, { 110, 112 }, { 111, 113 }, { 28, -1 } };
        for (int k = 0; k < 5; ++k)
            for (int c = 0; c < 2; ++c) if (right[k][c] >= 0) add (right[k][c], 1036.0f + c * 74, 90.0f + k * 36, 68, 28);
        add (46, 1073, 280, 68, 28); add (44, 1036, 312, 68, 28); add (45, 1110, 312, 68, 28); add (47, 1073, 344, 68, 28);
        const int right2[6][2] = { { 56, 57 }, { 58, 31 }, { 50, 51 }, { 55, 54 }, { 62, 63 }, { 49, 48 } };
        for (int k = 0; k < 6; ++k)
            for (int c = 0; c < 2; ++c) add (right2[k][c], 1036.0f + c * 74, 392.0f + k * 36, 68, 28);
    }

    juce::Rectangle<float> Push2EditorView::toScreen (juce::Rectangle<float> v) const
    {
        return { origin.x + v.getX() * scale, origin.y + v.getY() * scale, v.getWidth() * scale, v.getHeight() * scale };
    }

    int Push2EditorView::controlAt (juce::Point<float> p) const
    {
        for (auto& c : ctls) if (toScreen (c.r).contains (p)) return c.id;
        return -1;
    }

    void Push2EditorView::resized()
    {
        auto r = getLocalBounds().reduced (8);
        sideArea = r.removeFromRight (juce::jlimit (300, 420, r.getWidth() / 4));
        r.removeFromRight (8);
        pushArea = r;
        scale = std::min (pushArea.getWidth() / VW, (pushArea.getHeight() - 30) / VH);
        origin = { pushArea.getX() + (pushArea.getWidth() - VW * scale) * 0.5f, (float) pushArea.getY() + 26 };
        canvas = toScreen ({ 0, 0, VW, VH });
        liveToggle.setBounds (pushArea.getX(), pushArea.getY(), 130, 22);
        stemsBtn.setBounds (pushArea.getX() + 136, pushArea.getY(), 110, 22);

        auto s = sideArea.reduced (8);
        s.removeFromTop (20);
        pageBox.setBounds (s.removeFromTop (26));
        s.removeFromTop (4);
        followPush.setBounds (s.removeFromTop (40));
        s.removeFromTop (10);
        title.setBounds (s.removeFromTop (28));
        resetAll.setBounds (s.removeFromBottom (28));
        s.removeFromBottom (80);
        resetOne.setBounds (s.removeFromBottom (28));
        s.removeFromBottom (6);
        assignBox.setBounds (s.removeFromBottom (28));
        s.removeFromBottom (4);
        info.setBounds (s);
    }

    //==============================================================================
    juce::String Push2EditorView::rowShort (int row) const { return rowShortName (juce::jlimit (0, 7, row)); }

    bool Push2EditorView::isModified (int id) const
    {
        auto& m = studio.push2Map;
        if (id < 128) return m.buttonAction (id).isNotEmpty();
        if (id >= 1000 && id < 1064) { const int row = 7 - (id - 1000) / 8; return m.rowFunction (row) != row; }
        if (id >= 2000 && id < 2008) return m.encoderRemapped (page, id - 2000);
        return false;
    }

    juce::String Push2EditorView::shortLabel (int id) const
    {
        auto& m = studio.push2Map;
        if (id < 128)
        {
            const auto act = m.buttonAction (id);
            if (act == "none") return "-";
            if (act.startsWith ("page:")) return Push2Map::pageName (act.substring (5).getIntValue());
            if (act.startsWith ("cc:")) { if (auto* b = Push2Map::buttonInfo (act.substring (3).getIntValue())) return juce::String ("> ") + b->name; }
            else if (act.isNotEmpty())
            {
                const auto kind = act.upToFirstOccurrenceOf (":", false, false);
                const int n = act.fromFirstOccurrenceOf (":", false, false).getIntValue();
                const juce::String dn = n == 0 ? "A" : "B";
                if (kind == "loop") return L ("BOUCLE ", "LOOP ") + juce::String (n + 1);
                if (kind == "shot") return "SHOT " + juce::String (n + 1);
                if (kind == "follow") return L ("APRES ", "AFTER ") + juce::String (n == 0 ? "B" : "A");
                return kind.toUpperCase() + " " + dn;
            }
            if (id >= 102 && id <= 109) return Push2Map::pageName (id - 102);
            if (auto* b = Push2Map::buttonInfo (id)) return b->name;
            return {};
        }
        if (id >= 2000 && id < 2008)
        {
            if (studio.push == nullptr) return {};
            int tp = page, ti = id - 2000;
            m.encoderTarget (page, id - 2000, tp, ti);
            return studio.push->djParamName (tp, ti);
        }
        if (id == 2008) return "Crossfader";
        if (id == 2009) return "BPM deck";
        if (id == 2010) return L ("Niveau FX", "FX level");
        if (id >= 1000 && id < 1064)
        {
            const int pad = id - 1000, row = 7 - pad / 8, col = pad % 8;
            const int lr = m.rowFunction (row);
            if (lr >= 6)
            {
                const int ch = (lr - 6) * 8 + col;
                const juce::ScopedLock sl (studio.project.lock);
                return juce::isPositiveAndBelow (ch, (int) studio.project.channels.size()) ? studio.project.channels[(size_t) ch]->name : juce::String ("-");
            }
            return rowPadLabel (lr, col % 4);
        }
        return {};
    }

    //==============================================================================
    void Push2EditorView::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDark);
        if (liveShown) { paintLive (g); return; }
        // en-tête
        // titre après les boutons LIVE / STEMS, aide dans la place qui reste à droite
        auto head = pushArea.withHeight (22).withTrimmedLeft (254);
        const auto titleText = L ("PUSH 2  -  mode DJ  -  page d'encodeurs : ", "PUSH 2  -  DJ mode  -  encoder page: ") + juce::String (Push2Map::pageName (page));
        g.setColour (Theme::text); g.setFont (Theme::font (15.0f, true));
        const int titleW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), titleText)) + 16;
        g.drawText (titleText, head.removeFromLeft (titleW), juce::Justification::centredLeft);
        g.setColour (Theme::textDim); g.setFont (Theme::font (12.0f));
        g.drawFittedText (L ("Cliquez sur une commande (ou touchez-la sur le Push) pour choisir ce qu'elle fait.  Vert = modifie.", "Click a control (or touch it on the Push) to choose what it does.  Teal = changed."),
                          head, juce::Justification::centredRight, 1, 0.7f);

        // corps du Push
        g.setColour (juce::Colour (0xff141518)); g.fillRoundedRectangle (canvas, 14 * scale);
        g.setColour (juce::Colour (0xff2a2d31)); g.drawRoundedRectangle (canvas, 14 * scale, 2);

        auto& m = studio.push2Map;
        for (auto& c : ctls)
        {
            auto r = toScreen (c.r);
            const bool sel = c.id == selected, hov = c.id == hover, mod = isModified (c.id);
            const auto bi = c.id < 128 ? Push2Map::buttonInfo (c.id) : nullptr;
            if (c.id == 3001)
            {
                // écran : rappel de la page
                g.setColour (juce::Colour (0xff050607)); g.fillRoundedRectangle (r, 4);
                g.setColour (juce::Colour (0xff8a9099)); g.setFont (Theme::font (13.0f * scale + 2, true));
                g.drawText (L ("ECRAN  -  ", "DISPLAY  -  ") + juce::String (Push2Map::pageName (page)), r.reduced (8).withHeight (20 * scale + 6), juce::Justification::centredLeft);
                g.setFont (Theme::font (11.0f * scale + 2));
                g.drawFittedText (L ("Choisissez la page en haut a droite pour voir et modifier ses 8 encodeurs.\n"
                                     "Les boutons du haut ouvrent les pages ; ceux du bas changent selon la page.",
                                     "Choose the page at the top right to see and edit its 8 encoders.\n"
                                     "The upper buttons open the pages; the lower ones change with the page."),
                                  r.reduced (8).withTrimmedTop (24 * scale + 6).toNearestInt(), juce::Justification::topLeft, 3);
                continue;
            }
            if (c.id == 3000)
            {
                g.setColour (juce::Colour (0xff2a2d31)); g.fillRoundedRectangle (r, 4);
                if (sel) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r, 4, 2); }
                // DJ : tempo du deck touché en dernier (texte vertical)
                {
                    juce::Graphics::ScopedSaveState ss (g);
                    g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, r.getCentreX(), r.getCentreY()));
                    g.setColour (studio.tempoDeck.load() == 0 ? Theme::deckA : Theme::deckB); g.setFont (Theme::font (9.5f * scale, true));
                    g.drawText (juce::String ("TEMPO ") + (studio.tempoDeck.load() == 0 ? "A" : "B"),
                                juce::Rectangle<float> (r.getHeight(), r.getWidth()).withCentre (r.getCentre()), juce::Justification::centred);
                }
                continue;
            }
            juce::Colour fill = Theme::panel;
            if (c.id >= 1000 && c.id < 1064)
            {
                const int pad = c.id - 1000, row = 7 - pad / 8, col = pad % 8, lr = m.rowFunction (row);
                if (lr >= 6)
                {
                    const int ch = (lr - 6) * 8 + col;
                    const juce::ScopedLock sl (studio.project.lock);
                    fill = juce::isPositiveAndBelow (ch, (int) studio.project.channels.size()) ? studio.project.channels[(size_t) ch]->colour.withAlpha (0.55f) : Theme::panel;
                }
                else fill = (col < 4 ? colA : colB).withAlpha (lr <= 1 ? 0.28f : lr == 2 ? 0.5f : 0.38f);
            }
            if (c.round)
            {
                g.setColour (juce::Colour (0xff2a2d31)); g.fillEllipse (r);
                g.setColour (mod ? teal : juce::Colour (0xff4a4f56)); g.drawEllipse (r.reduced (2), mod ? 3.0f : 2.0f);
                if (sel) { g.setColour (juce::Colours::white); g.drawEllipse (r.expanded (3), 2); }
                g.setColour (mod ? teal : Theme::text); g.setFont (Theme::font (10.5f * scale + 1.5f, true));
                g.drawFittedText (shortLabel (c.id), toScreen ({ c.r.getX() - 26, c.r.getBottom() + 2, c.r.getWidth() + 52, 30 }).toNearestInt(),
                                  juce::Justification::centredTop, 2);
                continue;
            }
            g.setColour (hov ? fill.brighter (0.25f) : fill); g.fillRoundedRectangle (r, 3);
            if (mod) { g.setColour (teal); g.drawRoundedRectangle (r.reduced (1), 3, 2.5f); }
            if (sel) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r.expanded (2), 4, 2); }
            const bool locked = bi != nullptr && bi->locked;
            g.setColour (mod ? teal : locked ? Theme::textDim : Theme::text);
            g.setFont (Theme::font (10.0f * scale + 1.5f, c.id >= 102 && c.id <= 109));
            g.drawFittedText (shortLabel (c.id), r.reduced (3, 1).toNearestInt(), juce::Justification::centred, 2);
        }
        // panneau de droite
        g.setColour (Theme::bgDarker); g.fillRoundedRectangle (sideArea.toFloat(), 6);
        g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f, true));
        g.drawText (L ("PAGE DES ENCODEURS (comme sur le Push)", "ENCODER PAGE (as on the Push)"), sideArea.reduced (8).withHeight (18), juce::Justification::centredLeft);
        auto legend = sideArea.reduced (8).withTrimmedBottom (34);
        legend = legend.removeFromBottom (76);
        g.setFont (Theme::font (11.0f));
        g.drawFittedText (L ("Les reglages sont enregistres automatiquement et valent pour le mode DJ du Push.\n"
                             "Une commande reattribuee garde sa LED (couleur de sa nouvelle fonction).\n"
                             "SHIFT, USER, NOTE et SESSION restent fixes (sortie du mode DJ).",
                             "Settings are saved automatically and apply to the Push's DJ mode.\n"
                             "A reassigned control keeps its LED (colour of its new function).\n"
                             "SHIFT, USER, NOTE and SESSION stay fixed (they exit DJ mode)."),
                          legend, juce::Justification::bottomLeft, 5);
    }

    //==============================================================================
    void Push2EditorView::mouseDown (const juce::MouseEvent& e)
    {
        const int id = controlAt (e.position);
        if (liveShown && studio.push != nullptr && id >= 0)
        {
            // vue LIVE : le clic joue comme sur le Push
            livePressed = id;
            if (id >= 1000 && id < 1064) studio.push->simulateMidi (juce::MidiMessage::noteOn (1, 36 + id - 1000, (juce::uint8) 100));
            else if (id < 128) studio.push->simulateMidi (juce::MidiMessage::controllerEvent (1, id, 127));
        }
        if (id >= 0) select (id);
    }

    void Push2EditorView::mouseUp (const juce::MouseEvent&)
    {
        if (livePressed >= 0 && studio.push != nullptr)
        {
            if (livePressed >= 1000 && livePressed < 1064) studio.push->simulateMidi (juce::MidiMessage::noteOff (1, 36 + livePressed - 1000));
            else if (livePressed < 128) studio.push->simulateMidi (juce::MidiMessage::controllerEvent (1, livePressed, 0));
        }
        livePressed = -1;
    }

    void Push2EditorView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        // vue LIVE : la molette tourne l'encodeur survolé
        const int id = controlAt (e.position);
        if (! liveShown || studio.push == nullptr || id < 2000 || id > 2007) return;
        wheelAccum += w.deltaY * 40.0f;
        const int steps = (int) wheelAccum;
        if (steps == 0) return;
        wheelAccum -= (float) steps;
        studio.push->simulateMidi (juce::MidiMessage::controllerEvent (1, 71 + id - 2000, steps > 0 ? juce::jmin (steps, 20) : 128 + juce::jmax (steps, -20)));
    }

    void Push2EditorView::mouseMove (const juce::MouseEvent& e)
    {
        const int id = controlAt (e.position);
        if (id != hover) { hover = id; repaint(); }
    }

    void Push2EditorView::select (int id)
    {
        selected = id;
        refreshInspector();
        repaint();
    }

    void Push2EditorView::refreshInspector()
    {
        if (liveShown) { liveRefreshSide(); return; }
        auto& m = studio.push2Map;
        assignBox.clear (juce::dontSendNotification);
        assignIds.clear(); encoderChoices.clear();
        assignBox.setEnabled (true); resetOne.setEnabled (true);
        juce::String name, text;
        const int id = selected;
        if (id < 128)
        {
            auto* b = Push2Map::buttonInfo (id);
            name = b != nullptr ? L ("Bouton ", "Button ") + b->name : L ("Bouton ", "Button ") + juce::String (id);
            text << L ("Fonction d'origine (mode DJ) :\n", "Default function (DJ mode):\n") << (b != nullptr ? b->djDefault : "") << "\n\n";
            const auto act = m.buttonAction (id);
            text << L ("Actuellement : ", "Currently: ") << (act.isEmpty() ? L ("fonction d'origine", "default function") : Push2Map::actionName (act));
            if (b != nullptr && b->locked)
            {
                text << L ("\n\nCe bouton reste fixe (il sert a changer de mode).", "\n\nThis button stays fixed (it switches modes).");
                assignBox.setEnabled (false); resetOne.setEnabled (false);
            }
            else
            {
                juce::String group = "-";
                int sel = 1;
                for (auto& a : Push2Map::actions())
                {
                    if (a.group != group) { if (a.group.isNotEmpty()) assignBox.addSectionHeading (a.group); group = a.group; }
                    if (a.id == "cc:" + juce::String (id)) continue;
                    assignIds.push_back (a.id);
                    assignBox.addItem (a.name, (int) assignIds.size());
                    if (a.id == act) sel = (int) assignIds.size();
                }
                assignBox.setSelectedId (sel, juce::dontSendNotification);
            }
            if (id >= 20 && id <= 27) text << L ("\n\nLes boutons du bas changent selon la page : la reattribution s'applique sur toutes les pages.", "\n\nThe lower buttons change with the page: the reassignment applies to all pages.");
            if (id >= 102 && id <= 109) text << L ("\n\nAstuce : donnez-lui \"Page ...\" pour ouvrir la page de votre choix.", "\n\nTip: give it \"Page ...\" to open the page of your choice.");
        }
        else if (id >= 2000 && id < 2008)
        {
            const int idx = id - 2000;
            name = L ("Encodeur ", "Encoder ") + juce::String (idx + 1) + "  (page " + Push2Map::pageName (page) + ")";
            int tp = page, ti = idx;
            m.encoderTarget (page, idx, tp, ti);
            const auto def = studio.push != nullptr ? studio.push->djParamName (page, idx) : juce::String();
            text << L ("Reglage d'origine sur cette page :\n", "Default control on this page:\n") << (def.isNotEmpty() ? def : L ("(aucun)", "(none)")) << "\n\n"
                 << L ("Actuellement : ", "Currently: ") << Push2Map::pageName (tp) << " / " << (studio.push != nullptr ? studio.push->djParamName (tp, ti) : juce::String())
                 << L ("\n\nChoisissez n'importe quel reglage de n'importe quelle page : vous composez ainsi vos propres pages.", "\n\nPick any control from any page: this way you build your own pages.");
            int sel = 0;
            for (int p = 0; p < Push2Map::numPages; ++p)
            {
                assignBox.addSectionHeading (Push2Map::pageName (p));
                for (int i = 0; i < 8; ++i)
                {
                    const auto n = studio.push != nullptr ? studio.push->djParamName (p, i) : juce::String();
                    if (n.isEmpty()) continue;
                    encoderChoices.push_back ({ p, i });
                    assignBox.addItem (juce::String (Push2Map::pageName (p)) + " : " + n, (int) encoderChoices.size());
                    if (p == tp && i == ti) sel = (int) encoderChoices.size();
                }
            }
            assignBox.setSelectedId (sel, juce::dontSendNotification);
        }
        else if (id >= 1000 && id < 1064)
        {
            const int row = 7 - (id - 1000) / 8;
            name = L ("Pads : rangee ", "Pads: row ") + juce::String (row + 1) + L (" (en partant du haut)", " (counting from the top)");
            const int lr = m.rowFunction (row);
            text << L ("Fonction d'origine :\n", "Default function:\n") << Push2Map::rowDefault (row) << L ("\n\nActuellement :\n", "\n\nCurrently:\n") << Push2Map::rowDefault (lr)
                 << L ("\n\nLes 4 pads de gauche commandent le deck A, les 4 de droite le deck B.", "\n\nThe 4 left pads control deck A, the 4 right pads deck B.");
            for (int r = 0; r < 8; ++r) assignBox.addItem (rowShortName (r) + L (" : ", ": ") + Push2Map::rowDefault (r), r + 1);
            assignBox.setSelectedId (lr + 1, juce::dontSendNotification);
        }
        else
        {
            assignBox.setEnabled (false); resetOne.setEnabled (false);
            if (id >= 2008 && id <= 2010) { name = id == 2008 ? L ("Encodeur MASTER", "MASTER encoder") : id == 2009 ? L ("Encodeur TEMPO", "TEMPO encoder") : L ("Encodeur SWING", "SWING encoder"); text = Push2Map::fixedEncoder (id - 2000); }
            else if (id == 3000) { name = "Touch strip"; text = L ("Tempo du deck touche en dernier (souris, potard, pad, PLAY, effet ; MUTE = A, SOLO = B). Glisser vers le haut = plus rapide, en relatif (poser le doigt ne change rien). SHIFT = fin.",
                                                       "Tempo of the last touched deck (mouse, knob, pad, PLAY, effect; MUTE = A, SOLO = B). Slide up = faster, relative (touching the strip changes nothing). SHIFT = fine."); }
            else { name = L ("Ecran", "Display"); text = L ("Affiche la page d'encodeurs, les decks et la bibliotheque.", "Shows the encoder page, the decks and the library."); }
            text << L ("\n\nCommande fixe.", "\n\nFixed control.");
        }
        title.setText (name, juce::dontSendNotification);
        info.setText (text, juce::dontSendNotification);
    }

    void Push2EditorView::applyAssign()
    {
        const int v = assignBox.getSelectedId();
        if (v <= 0) return;
        auto& m = studio.push2Map;
        if (selected < 128)
        {
            if (v - 1 < (int) assignIds.size()) m.setButtonAction (selected, assignIds[(size_t) (v - 1)]);
        }
        else if (selected >= 2000 && selected < 2008)
        {
            if (v - 1 < (int) encoderChoices.size())
            {
                const auto [tp, ti] = encoderChoices[(size_t) (v - 1)];
                m.setEncoderTarget (page, selected - 2000, tp, ti);
            }
        }
        else if (selected >= 1000 && selected < 1064) m.setRowFunction (7 - (selected - 1000) / 8, v - 1);
        studio.savePush2Map();
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Push2EditorView> (this)] { if (safe != nullptr) { safe->refreshInspector(); safe->repaint(); } });
    }

    void Push2EditorView::tick()
    {
        if (studio.push != nullptr)
        {
            if (studio.push->isLiveMode() != liveShown) liveSetShown (studio.push->isLiveMode());
            if (const juce::String st = studio.push->isLiveStems() ? L ("STEMS (actif)", "STEMS (on)") : L ("Page STEMS", "STEMS page"); stemsBtn.getButtonText() != st) stemsBtn.setButtonText (st);
            // appui sur le vrai Push : la commande est sélectionnée ici
            const int seq = studio.push->lastControlSeq.load();
            if (seq != lastSeq)
            {
                const bool first = lastSeq < 0;
                lastSeq = seq;
                if (! first && followPush.getToggleState())
                {
                    const int c = studio.push->lastControl.load();
                    if (c >= 0) { if (studio.push->isDJMode() && studio.push->getDJPage() != page) { page = studio.push->getDJPage(); pageBox.setSelectedId (page + 1, juce::dontSendNotification); } select (c); }
                }
            }
        }
        repaint();
    }
}

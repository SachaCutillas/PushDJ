#pragma once
#include "StudioView.h"

namespace pushdj
{
    //==============================================================================
    // Onglet Push 2 : le Push 2 vu du dessus, en 2D. Chaque commande affiche ce qu'elle fait en mode DJ
    // (pour la page d'encodeurs choisie). Un clic sur une commande (ou un appui sur le vrai Push) la
    // sélectionne : à droite, on choisit ce qu'elle fait. Tout est enregistré (Studio::push2Map).
    class Push2EditorView : public StudioView
    {
    public:
        explicit Push2EditorView (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        // commande du dessin : cc (bouton), 1000 + pad (0 = bas gauche), 2000 + encodeur (0-7 piste, 8 master,
        // 9 tempo, 10 swing), 3000 = touch strip, 3001 = écran
        struct Ctl { int id; juce::Rectangle<float> r; bool round = false; };
        std::vector<Ctl> ctls;
        juce::Rectangle<float> canvas;                  // Push dessiné (coordonnées virtuelles -> écran)
        juce::Rectangle<int> pushArea, sideArea;
        float scale = 1.0f; juce::Point<float> origin;
        int selected = 85, hover = -1, page = 0, lastSeq = -1;
        juce::ComboBox pageBox, assignBox;
        juce::ToggleButton followPush { L ("Suivre le Push (appuyez sur une commande pour la choisir)", "Follow the Push (press a control to select it)") };
        juce::TextButton resetOne { L ("Retablir cette commande", "Reset this control") }, resetAll { L ("Tout retablir", "Reset all") };
        juce::Label title, info;
        std::vector<juce::String> assignIds;            // id d'action par entrée du menu (boutons)
        std::vector<std::pair<int, int>> encoderChoices; // (page, encodeur) par entrée (encodeurs)

        void buildLayout();
        juce::Rectangle<float> toScreen (juce::Rectangle<float> v) const;
        int controlAt (juce::Point<float> p) const;
        void select (int id);
        void refreshInspector();
        void applyAssign();
        juce::String shortLabel (int id) const;
        bool isModified (int id) const;
        juce::String rowShort (int row) const;
        void tick() override;

        // ---- vue LIVE (Push2EditorLive.cpp) : la matrice telle qu'elle est en mode LIVE ; un clic joue comme le Push ----
        juce::TextButton liveToggle { L ("Passer en LIVE", "Switch to LIVE") };
        juce::TextButton stemsBtn { L ("Page STEMS", "STEMS page") };          // morceau du deck + stems ON / OFF
        bool liveShown = false;
        int livePressed = -1;
        float wheelAccum = 0.0f;
        void paintLive (juce::Graphics&);
        void liveRefreshSide();
        void liveSetShown (bool on);
    };
}

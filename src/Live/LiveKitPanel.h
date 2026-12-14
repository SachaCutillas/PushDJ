#pragma once
#include "LiveKit.h"

namespace pushdj
{
    class Studio;

    //==============================================================================
    // Panneau LIVE de la fiche du morceau (onglet Préparation) : préparer / charger le kit, voir l'avancement,
    // et retoucher la grille 4 stems x 8 sections proposée par l'analyse (clic sur une case = menu).
    class LiveKitPanel : public juce::Component, private juce::Timer
    {
    public:
        explicit LiveKitPanel (Studio& s);
        static constexpr int minHeight = 92;      // titre, boutons, état, ligne d'aide (sans la grille)
        void setTrack (const juce::File& f);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        Studio& studio;
        juce::File file;
        std::unique_ptr<LiveKit> local;           // kit lu sur disque (quand ce n'est pas le kit chargé)
        juce::Time localStamp;
        juce::TextButton prepareB { L ("Preparer LIVE", "Prepare LIVE") }, loadB { L ("Charger en LIVE", "Load in LIVE") }, synthB { L ("Synthe...", "Synth...") };
        juce::Rectangle<int> stateR, gridR;
        juce::String lastState;

        LiveKit* kit();                           // kit affiché (celui chargé si c'est le même morceau)
        bool isLoadedKit() const;
        void edited();
        void reloadLocal();
        juce::Rectangle<int> cell (int stem, int section) const;   // stem -1 = ligne des noms
        void cellMenu (int stem, int section);
        void nameMenu (int section);
        void synthMenu();
        void timerCallback() override;
    };
}

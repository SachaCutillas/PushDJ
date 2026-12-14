#pragma once
#include "StudioView.h"
#include "../DJ/SpliceLibrary.h"

namespace pushdj
{
    //==============================================================================
    // Vue DJ, onglet SAMPLER & BOUCLES :
    //  - 16 pads one-shot (= canaux 1-16 du Channel Rack = rangées 7-8 du Push 2 en mode DJ)
    //  - 8 boucles (scènes 1-8 de la Session) : patterns du DAW ou boucles Splice / du Mac, lancées à la mesure
    //    et calées sur le deck MASTER (le DAW suit son tempo et ses mesures ; les boucles audio sont étirées)
    //  - les sons de Splice (et des dossiers choisis) : écoute, glisser sur un pad ou une boucle
    class DJSamplerPanel : public juce::Component,
                           public juce::DragAndDropTarget,
                           private juce::ListBoxModel,
                           private juce::Timer
    {
    public:
        explicit DJSamplerPanel (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void visibilityChanged() override;

        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDragMove (const SourceDetails&) override;
        void itemDragExit (const SourceDetails&) override { dropPad = dropLoop = -1; repaint(); }
        void itemDropped (const SourceDetails&) override;

        static constexpr int numPads = 16, numLoops = 8;

        // (aussi utilisées par le mode test PUSHDJ_SAMPLER_TEST)
        void setPadSound (int pad, const juce::File& f);
        void setLoopSound (int loop, const juce::File& f);
        void setLoopPattern (int loop, int patternId);
        void toggleLoop (int loop);
        juce::String loopLabel (int loop, int& state) const;      // state : 0 vide, 1 prête, 2 joue, 3 en attente
        const std::vector<LoopSample>& sounds() const { return all; }
        bool isScanning() const { return scanning; }
        void scanNow() { startScan(); }
        // arborescence des dossiers d'échantillons (aussi pour le mode test)
        void openFolder (const juce::File& d);         // juce::File() = liste des dossiers racines
        juce::File currentFolder() const { return currentDir; }
        int numRows() const { return (int) rows.size(); }
        juce::String rowText (int row) const;
        void clickRow (int row);                        // = clic sur une ligne (dossier : y entrer ; son : écouter)

    private:
        Studio& studio;
        juce::Rectangle<int> padsR, loopsR, listR, headerR;
        int heldPad = -1, selectedPad = 0, dropPad = -1, dropLoop = -1;
        std::array<juce::uint32, numPads> hitMs {};

        // ---- sons (Splice + dossiers) ----
        std::vector<LoopSample> all;
        struct Row { int kind = 2; juce::File dir; int count = 0, loops = 0; size_t sound = 0; };    // kind : 0 parent, 1 dossier, 2 son
        std::vector<Row> rows;
        std::vector<juce::File> roots;                  // dossier Splice + dossiers ajoutés + KSHMR Vol. 4
        juce::File currentDir;                          // juce::File() = racine
        std::vector<std::pair<juce::Rectangle<int>, juce::File>> crumbs;
        juce::Rectangle<int> crumbR;
        int previewToken = 0;
        juce::uint32 lastOpenMs = 0;
        juce::ListBox list { "sons", this };
        juce::TextEditor search;
        juce::TextButton fAll { L ("Tout", "All") }, fLoops { L ("Boucles", "Loops") }, fShots { "One-shots" }, rescan { L ("Rescanner", "Rescan") }, addFolder { L ("+ Dossier", "+ Folder") };
        int filter = 0;                 // 0 tout, 1 boucles, 2 one-shots
        bool scanning = false;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String sourceInfo;

        void startScan();
        void applyFilter();
        int getNumRows() override { return (int) rows.size(); }
        const LoopSample* soundAt (int row) const;
        void goUp();
        void previewSound (const LoopSample& x);
        juce::File rootOf (const juce::File& f) const;
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
        const LoopSample* infoFor (const juce::File& f) const;

        // ---- pads et boucles ----
        juce::Rectangle<int> padRect (int i) const;
        juce::Rectangle<int> loopRect (int i) const;
        int padAt (juce::Point<int> p) const;
        int loopAt (juce::Point<int> p) const;
        void padMenu (int pad);
        void loopMenu (int loop);
        void setPadBuiltin (int pad, const juce::String& id);
        void clearLoop (int loop);
        SampleData::Ptr loadWithInfo (const juce::File& f);

        void timerCallback() override;
    };
}

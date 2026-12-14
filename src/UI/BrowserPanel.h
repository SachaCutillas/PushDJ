#pragma once
#include "StudioView.h"

namespace pushdj
{
    // Navigateur à gauche (comme FL Studio) : fichiers, plugins, kit intégré
    class BrowserPanel : public juce::Component, private juce::FileBrowserListener, private juce::ChangeListener
    {
    public:
        explicit BrowserPanel (Studio& s);
        ~BrowserPanel() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        std::function<void()> onScanPlugins;
        void refreshPlugins();

    private:
        Studio& studio;
        juce::TimeSliceThread dirThread { "Browser" };
        juce::WildcardFileFilter filter { "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.pushdj;*.tdaw;*.mid;*.midi", "*", L ("Audio, MIDI, projets", "Audio, MIDI, projects") };
        juce::DirectoryContentsList contents { &filter, dirThread };
        juce::FileTreeComponent tree { contents };
        juce::ComboBox rootBox;
        juce::Array<juce::File> rootFiles;
        juce::TextButton filesTab { L ("Fichiers", "Files") }, pluginsTab { "Plugins" }, kitTab { "Kit" }, scanBtn { L ("Scanner les plugins...", "Scan plugins...") };
        int tab = 0;

        // Liste générique (plugins + kit)
        struct Row { bool header; LoadableItem item; };
        struct ItemList : public juce::ListBox, public juce::ListBoxModel
        {
            // Le modèle (ListBoxModel, 2e base) n'est construit qu'APRÈS ListBox : lui passer `this` dans le constructeur
            // de ListBox lui faisait lire l'état interne non initialisé du modèle -> plantage au démarrage (de temps en temps).
            ItemList (BrowserPanel& o) : ListBox ("items", nullptr), owner (o) { setModel (this); }
            BrowserPanel& owner;
            std::vector<Row> rows;
            int getNumRows() override { return (int) rows.size(); }
            void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
            void listBoxItemClicked (int row, const juce::MouseEvent&) override;
            void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
            juce::var getDragSourceDescription (const juce::SparseSet<int>&) override;
        };
        ItemList plugins { *this }, kit { *this };

        void setTab (int t);
        void rebuildRoots();
        void activate (const LoadableItem& it);

        void selectionChanged() override {}
        void fileClicked (const juce::File&, const juce::MouseEvent&) override;
        void fileDoubleClicked (const juce::File&) override;
        void browserRootChanged (const juce::File&) override {}
        void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshPlugins(); }
    };
}

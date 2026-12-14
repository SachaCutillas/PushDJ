#pragma once
#include "TopBar.h"
#include "BrowserPanel.h"
#include "ChannelRackView.h"
#include "PianoRollView.h"
#include "PlaylistView.h"
#include "SessionView.h"
#include "MixerView.h"
#include "DJView.h"
#include "PrepView.h"
#include "Push2EditorView.h"
#include "SettingsWindow.h"

namespace pushdj
{
    class MainComponent : public juce::Component,
                          public juce::DragAndDropContainer,
                          public juce::MenuBarModel,
                          private juce::ChangeListener
    {
    public:
        explicit MainComponent (Studio& s);
        ~MainComponent() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

        // vues : 0 Playlist, 1 Session, 2 DJ, 3 Channel Rack, 4 Piano Roll, 5 Mixer, 6 Navigateur, 7 Réglages, 8 Préparation, 9 Push 2
        void showView (int v);
        bool isViewActive (int v) const;

        // Demande d'enregistrer si nécessaire, puis exécute then()
        void confirmDiscard (std::function<void()> then);

        // MenuBarModel
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
        void menuItemSelected (int id, int) override;

    private:
        Studio& studio;
        juce::TooltipWindow tooltips { this, 600 };
        TopBar topBar;
        StatusBar statusBar;
        BrowserPanel browser;
        ChannelRackView rack;
        PianoRollView pianoRoll;
        PlaylistView playlist;
        SessionView session;
        MixerView mixer;
        DJView dj;
        PrepView prep;
        Push2EditorView pushEditor;      // onglet Push 2 : éditeur visuel des commandes (mode DJ)
        juce::TabbedComponent upper { juce::TabbedButtonBar::TabsAtTop }, lower { juce::TabbedButtonBar::TabsAtTop };
        juce::StretchableLayoutManager vLayout, hLayout;
        juce::Component mainArea;
        juce::StretchableLayoutResizerBar vBar { &vLayout, 1, false }, hBar { &hLayout, 1, true };
        bool browserVisible = true, lowerVisible = true, lowerHiddenByDJ = false;
        std::unique_ptr<SettingsWindow> settingsWindow;
        std::unique_ptr<juce::FileChooser> chooser;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void updateTitle();
        void showSettings (int tab);
        void save (bool saveAs, std::function<void()> then = {});
        void open();
        void exportWav();
        void showHelp (int which);
    };
}

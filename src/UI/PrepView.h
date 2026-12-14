#pragma once
#include "DJView.h"
#include "../Live/LiveKitPanel.h"

namespace pushdj
{
    //==============================================================================
    // Fiche du morceau sélectionné (onglet Préparation)
    class TrackInspector : public juce::Component, private juce::Timer
    {
    public:
        explicit TrackInspector (Studio& s);
        void show (const LibraryEntry& e);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        Studio& studio;
        LibraryEntry entry;
        juce::TextEditor comment;
        juce::TextButton loadA { "Charger A" }, loadB { "Charger B" }, preview { "Ecouter" }, reanalyse { "Reanalyser" },
                         reveal { "Finder" }, toPlaylist { "+ Dossier" };
        // BPM DE JEU : tempo auquel le morceau se chargera sur un deck (hauteur inchangée)
        juce::TextButton playDown { "- 1" }, playBpmBtn { "BPM DE JEU" }, playUp { "+ 1" }, playOrigin { "ORIGINE" };
        void changePlayBpm (double target);
        void askPlayBpm();
        juce::Rectangle<int> ratingR, colourR, infoR, compatR;
        LiveKitPanel livePanel { studio };      // mode LIVE : kit du morceau (stems + sections)
        void timerCallback() override;
        void refreshEntry();
    };

    //==============================================================================
    // Lecteur de préparation (bas de l'onglet) : écoute au casque, navigation, cues et grille, sans toucher
    // aux decks A / B. Tout est enregistré dans la collection.
    class PrepPlayer : public juce::Component, public juce::DragAndDropTarget, private juce::Timer
    {
    public:
        explicit PrepPlayer (Studio& s);
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override;
        void mouseDown (const juce::MouseEvent&) override;
        std::function<void()> onTrackChanged;      // le lecteur apparaît / disparaît
        std::function<juce::Array<juce::File>()> getSelection;    // morceaux sélectionnés dans la liste

        // glisser des morceaux de la liste sur le lecteur = les ajouter aux enchaînements prévus
        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDragEnter (const SourceDetails&) override { dragOver = true; repaint(); }
        void itemDragExit (const SourceDetails&) override { dragOver = false; repaint(); }
        void itemDropped (const SourceDetails&) override;

        // bouton qui signale l'appui et le relâchement (pads, CUE)
        struct HoldButton : juce::TextButton
        {
            using juce::TextButton::TextButton;
            std::function<void (const juce::ModifierKeys&)> onDown;
            std::function<void()> onUp;
            void mouseDown (const juce::MouseEvent& e) override { juce::TextButton::mouseDown (e); if (onDown) onDown (e.mods); }
            void mouseUp (const juce::MouseEvent& e) override { juce::TextButton::mouseUp (e); if (onUp) onUp(); }
        };

    private:
        Studio& studio;
        Deck& deck;
        WaveformZoom zoom;
        WaveformOverview overview;
        juce::TextButton play { "PLAY" }, back { "<< 4 T" }, fwd { "4 T >>" },
                         gridEarly { "Grille <" }, gridLate { "Grille >" }, downbeat { "TEMPS 1 ICI" },
                         barEnd { "FIN MESURE ICI" }, refine { "AFFINER ICI" },
                         toA { "-> Deck A" }, toB { "-> Deck B" }, close { "Fermer" };
        HoldButton cue { "CUE" }, memory { "MEMORY" };
        std::array<std::unique_ptr<HoldButton>, 8> pads;
        juce::TextButton addNext { "+ Enchainer la selection" };
        juce::Rectangle<int> infoR, nextR;
        // enchaînements prévus après le morceau du lecteur : étiquettes cliquables
        struct Chip { juce::File file; juce::Rectangle<int> r, x; };
        std::vector<Chip> chips;
        juce::StringArray nextShown;
        bool dragOver = false;
        const Track* lastTrack = nullptr;
        void timerCallback() override;
        juce::File currentFile() const;
        void addPlanned (const juce::Array<juce::File>& files);
    };

    //==============================================================================
    // Préparation du set : import, analyse, tri, notes, couleurs, playlists, compatibilités
    class PrepView : public StudioView
    {
    public:
        explicit PrepView (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        LibraryPanel library;
        TrackInspector inspector;
        PrepPlayer player;
        juce::Rectangle<int> helpR;
        void tick() override {}
    };
}

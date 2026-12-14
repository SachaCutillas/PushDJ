#pragma once
#include "DJSampler.h"
#include "StudioView.h"

namespace pushdj
{
    juce::Colour hotCueColour (int i);
    // Couches d'une colonne de forme d'onde selon le mode (0 = 3 bandes Rekordbox, 1 = RGB, 2 = bleu) :
    // heights[0..2] (0..1, de l'extérieur vers l'intérieur) et leurs couleurs
    void waveLayers (int mode, float lo, float mid, float hi, float* heights, juce::PixelARGB* cols);
    // Dessine une forme d'onde en pixels : column(x, lo, mid, hi) renvoie false si vide
    void renderWave (juce::Image& img, int mode, const std::function<bool (int, float&, float&, float&)>& column);

    //==============================================================================
    // Forme d'onde zoomée défilante (tête de lecture au centre, grille de temps, cues)
    class WaveformZoom : public juce::Component, private juce::Timer
    {
    public:
        WaveformZoom (Studio& s, int deck);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        static inline float zoomSeconds = 8.0f;     // partagé entre les deux decks

    private:
        Studio& studio;
        Deck& deck;
        juce::Image img;
        int lastDragX = 0;
        bool wasPlaying = false, onDownbeatBtn = false;
        juce::uint32 downbeatFlashMs = 0;
        // bouton "TEMPS 1 ICI" : la tête de lecture devient le temps 1 de la grille
        juce::Rectangle<int> downbeatButton() const { return { getWidth() - 110, 4, 104, 22 }; }
        void timerCallback() override { if (isShowing()) repaint(); }
    };

    //==============================================================================
    // Vue d'ensemble du morceau (clic = aller à la position)
    class WaveformOverview : public juce::Component, private juce::Timer
    {
    public:
        WaveformOverview (Studio& s, int deck);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;

    private:
        Studio& studio;
        Deck& deck;
        juce::Image cache;
        const Track* cachedTrack = nullptr;
        int cachedMode = -1, cachedPoints = 0;
        juce::uint32 lastRebuildMs = 0, lastPaintMs = 0;
        int lastCursorX = -1;
        void rebuild (const Track& t);
        void timerCallback() override;     // curseur à jour en direct (redessin dès qu'il change de pixel)
    };

    //==============================================================================
    // Potard "vers l'autre deck" : glisser de gauche (BPM d'origine) à droite (BPM de l'autre deck)
    class TempoGlideBar : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        TempoGlideBar (Studio& s, int deck);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    private:
        juce::Rectangle<float> track() const;
        Studio& studio;
        const int index;
        double dragStart = 0;
        bool dragging = false;
    };

    //==============================================================================
    // Un deck façon Rekordbox (mode Performance)
    class DeckPanel : public juce::Component,
                      public juce::DragAndDropTarget,
                      public juce::FileDragAndDropTarget
    {
    public:
        DeckPanel (Studio& s, int deck);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void refresh();

        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDropped (const SourceDetails&) override;
        void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
        void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& files, int, int) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }

    private:
        Studio& studio;
        const int index;
        Deck& deck;
        WaveformOverview overview;
        juce::Slider tempo;
        TempoGlideBar glide;
        bool dropHover = false;
        int jumpSize = 4;          // temps
        juce::Rectangle<int> header, jogRect;
        juce::Rectangle<int> followButtonRect() const;
        bool jogDragging = false;
        juce::Point<float> jogLast;

        struct Ctl
        {
            juce::Rectangle<int> r;
            std::function<juce::String()> label;
            std::function<bool()> lit;
            juce::Colour colour;
            std::function<void (const juce::MouseEvent&)> down;
            std::function<void()> up;
            bool round = false;
            std::function<juce::Colour()> dynColour = {};
        };
        int padPressMode[8] { -1, -1, -1, -1, -1, -1, -1, -1 };
        std::vector<Ctl> ctls;
        int pressed = -1;
        void buildControls();
    };

    //==============================================================================
    // Table de mixage centrale (DDJ-400 / Rekordbox) + Beat FX + casque
    class DJMixerPanel : public juce::Component, private juce::Timer
    {
    public:
        explicit DJMixerPanel (Studio& s);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void resized() override;
        int deckOf (const juce::Component* c) const;   // 0 / 1 : tranche du deck A / B ; -1 : partie commune

    private:
        Studio& studio;
        struct Strip
        {
            juce::Slider trim, hi, mid, low, filter, fader;
            juce::TextButton cue { L ("CASQUE", "CUE") };
        } strip[2];
        juce::Slider xfader, hpLevel, hpMix, fxLevel;
        juce::ComboBox fxType, fxTarget, dawSide, cfxType;
        juce::TextButton fxOn { "ON" }, beatDown { "<" }, beatUp { ">" }, recBtn { "REC" }, auxBtn { "OP-1" };
        juce::Slider auxLevel;
        juce::Rectangle<int> meterR[2], masterMeter, beatLabel;
        void timerCallback() override;
        void setupKnob (juce::Slider& s, double mn, double mx, double def, const juce::String& tip);
    };

    //==============================================================================
    // Bibliothèque type Rekordbox : sources (collection, suggestions, playlists, historique, dossiers)
    // à gauche, morceaux analysés à droite (BPM, tonalité Camelot, énergie, note, couleur, affinité)
    class LibraryPanel : public juce::Component,
                         public juce::DragAndDropTarget,
                         public juce::FileDragAndDropTarget,
                         private juce::TableListBoxModel,
                         private juce::ChangeListener,
                         private juce::Timer
    {
    public:
        explicit LibraryPanel (Studio& s, bool preparationMode = false);
        ~LibraryPanel() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;

        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDragMove (const SourceDetails&) override;
        void itemDragExit (const SourceDetails&) override { dropRow = -1; repaint(); }
        void itemDropped (const SourceDetails&) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void fileDragMove (const juce::StringArray&, int, int) override;
        void fileDragExit (const juce::StringArray&) override { dropRow = -1; repaint(); }
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        std::function<void (const LibraryEntry&)> onSelection;     // inspecteur (onglet Préparation)
        juce::Array<juce::File> getSelectedFiles() const { return selectedFiles(); }

    private:
        Studio& studio;
        const bool prep;
        struct SourcesModel : juce::ListBoxModel
        {
            LibraryPanel& p;
            explicit SourcesModel (LibraryPanel& o) : p (o) {}
            int getNumRows() override { return (int) p.srcs.size() + 2; }
            void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
            void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        } sourcesModel { *this };
        juce::ListBox sources { "sources", &sourcesModel };
        juce::TableListBox table { "tracks", this };
        juce::TextEditor search;
        juce::TextButton loadA { L ("Charger A", "Load A") }, loadB { L ("Charger B", "Load B") }, previewBtn { L ("Ecouter", "Listen") },
                         importBtn { L ("Importer", "Import") }, keyFilter { L ("Compatibles", "Matching") }, shiftFilter { L ("Accord", "Key Shift") }, bpmFilter { "BPM +/-" },
                         streamBtn { "STREAM" },
                         addToFolderBtn { L ("+ Dossier", "+ Playlist") }, removeFromFolderBtn { L ("Retirer du dossier", "Remove from playlist") };   // onglet Préparation
        std::unique_ptr<juce::DocumentWindow> streamWindow;     // morceau à la demande / capture live (vue DJ)
        juce::ComboBox colourFilter;
        juce::Label info;
        std::vector<LibraryEntry> entries;
        std::vector<LibrarySource> srcs;
        int lastCursor = -1, dropRow = -1;
        std::unique_ptr<juce::FileChooser> chooser;
        // Enchaînements prévus après le morceau de départ (Préparation : lecteur du bas ; DJ : deck master)
        juce::File plannedSrc;
        juce::StringArray plannedNext;
        juce::File plannedFrom() const;

        void rebuild();
        juce::File selectedFile() const;
        juce::Array<juce::File> selectedFiles() const;
        int sourceRowAt (juce::Point<int> p) const;
        void sourceMenu (int row);
        // demande un nom, crée le dossier (playlist) et y met `files` (peut être vide)
        void askBpm (const LibraryEntry& e);
        void askNewFolder (const juce::Array<juce::File>& files);
        void addSelectionToFolderMenu (juce::Component* target);
        void removeSelectionFromFolder();
        void trackMenu (int row);
        void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }
        void timerCallback() override;

        // TableListBoxModel
        int getNumRows() override;
        void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
        void paintCell (juce::Graphics&, int row, int col, int w, int h, bool selected) override;
        void cellClicked (int row, int col, const juce::MouseEvent&) override;
        void cellDoubleClicked (int row, int col, const juce::MouseEvent&) override;
        void selectedRowsChanged (int lastRow) override;
        void sortOrderChanged (int col, bool forwards) override;
        void returnKeyPressed (int row) override;
        void deleteKeyPressed (int row) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>&) override;
    };

    //==============================================================================
    class DJView : public StudioView
    {
    public:
        explicit DJView (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void showSampler (bool on);
        DJSamplerPanel& samplerPanel() { return sampler; }

    private:
        WaveformZoom zoomA, zoomB;
        DeckPanel deckA, deckB;
        DJMixerPanel mixer;
        LibraryPanel library;
        DJSamplerPanel sampler;
        juce::TextButton libTab { L ("BIBLIOTHEQUE", "LIBRARY") }, samplerTab { L ("SAMPLER & BOUCLES", "SAMPLER & LOOPS") };
        juce::Rectangle<int> phaseArea;
        // clic n'importe où sur un deck (forme d'onde, deck, tranche du mixer) : il devient le deck de la touch strip du Push
        struct DeckToucher : juce::MouseListener
        {
            DJView& v;
            explicit DeckToucher (DJView& view) : v (view) {}
            void mouseDown (const juce::MouseEvent& e) override;
        } toucher { *this };
        void tick() override;
    };
}

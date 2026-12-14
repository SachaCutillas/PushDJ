#pragma once
#include "StudioView.h"

namespace pushdj
{
    // Lanceur de clips façon Ableton : colonnes = canaux, lignes = scènes
    class SessionView : public StudioView, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget
    {
    public:
        explicit SessionView (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDropped (const SourceDetails&) override;
        void mouseUp (const juce::MouseEvent&) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        std::function<void()> onOpenPattern;

    private:
        static constexpr int colW = 112, slotH = 30, headerH = 30, sceneW = 96, stopH = 26;
        int scrollX = 0, scrollY = 0;
        juce::TextButton stopAllBtn { L ("Stop tout", "Stop all") }, captureBtn { L ("Capturer MIDI", "Capture MIDI") }, addSceneBtn { "+ Scene" };
        juce::ComboBox quantBox, fixedBox;
        juce::ToggleButton recArm { "Arm REC" };

        juce::Rectangle<int> gridArea() const;
        juce::Rectangle<int> pushArea() const;
        juce::Rectangle<int> slotRect (int col, int scene) const;
        bool hitSlot (juce::Point<int> p, int& col, int& scene) const;
        void slotMenu (int col, int scene);
        void dropSound (const juce::File& f, juce::Point<int> pos);
        int heldCol = -1, heldScene = -1;      // pad tenu à la souris (mode MAINTIEN)
    };
}

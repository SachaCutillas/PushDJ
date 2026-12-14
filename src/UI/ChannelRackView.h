#pragma once
#include "StudioView.h"

namespace pushdj
{
    class ChannelRackView : public StudioView,
                            public juce::FileDragAndDropTarget,
                            public juce::DragAndDropTarget
    {
    public:
        explicit ChannelRackView (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& files, int x, int y) override;
        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDropped (const SourceDetails&) override;

        std::function<void()> onOpenPianoRoll;

    private:
        static constexpr int rowH = 28, headerH = 30, nameX = 106, nameW = 128;
        int scrollY = 0;
        juce::TextButton addButton { "+" };
        juce::ComboBox lengthBox;

        enum class Drag { None, Volume, Pan, Insert, Steps, Swing };
        Drag drag = Drag::None;
        int dragRow = -1;
        bool paintValue = true;
        int lastPaintStep = -1;
        KnobDrag knob;

        int rowAt (int y) const { return (y - headerH + scrollY) / rowH; }
        juce::Rectangle<int> rowBounds (int row) const { return { 0, headerH + row * rowH - scrollY, getWidth(), rowH }; }
        juce::Rectangle<int> stepsArea (int row) const;
        int numSteps() const;
        float stepWidth() const;
        bool isMelodic (const Channel& c, const Pattern* p) const;
        void showChannelMenu (int row);
        void showAddMenu();
        void dropOnRow (int row, const juce::File& f);
        void setStep (int row, int step, bool on);
    };
}

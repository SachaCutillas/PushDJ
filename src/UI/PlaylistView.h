#pragma once
#include "StudioView.h"

namespace pushdj
{
    class PlaylistView : public StudioView,
                         public juce::FileDragAndDropTarget,
                         public juce::DragAndDropTarget
    {
    public:
        explicit PlaylistView (Studio& s);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& files, int x, int y) override;
        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDropped (const SourceDetails&) override;

        std::function<void()> onOpenPattern;

    private:
        static constexpr int pickerW = 150, headerW = 110, rulerH = 24;
        int trackH = 42;
        float pxPerTick = 0.15f;
        int scrollX = 0, scrollY = 0;
        // élément "pinceau" (comme le Picker de FL) : pattern ou canal audio
        int brushPattern = -1, brushChannel = -1;

        enum class Drag { None, Move, Resize, Erase, Ruler };
        Drag drag = Drag::None;
        int dragClip = -1;
        PlaylistClip dragOrig;
        juce::Point<int> dragStart;

        juce::Rectangle<int> lanes() const { return { pickerW + headerW, rulerH, getWidth() - pickerW - headerW, getHeight() - rulerH }; }
        int xToTick (int x) const { return (int) ((x - pickerW - headerW + scrollX) / pxPerTick); }
        int tickToX (double t) const { return pickerW + headerW + (int) (t * pxPerTick) - scrollX; }
        int yToTrack (int y) const { return (y - rulerH + scrollY) / trackH; }
        int trackToY (int t) const { return rulerH + t * trackH - scrollY; }
        int clipAt (juce::Point<int> p, bool& edge) const;
        int snapTicks() const { return pxPerTick < 0.08f ? TICKS_PER_BAR : PPQ; }
        void addAudioClip (const juce::File& f, int x, int y);
        struct PickItem { juce::String name; juce::Colour col; int patternId, channelId; };
        std::vector<PickItem> pickItems() const;
    };
}

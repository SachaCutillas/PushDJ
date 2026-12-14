#pragma once
#include "StudioView.h"

namespace pushdj
{
    class PianoRollView : public StudioView
    {
    public:
        explicit PianoRollView (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool keyPressed (const juce::KeyPress&) override;

    private:
        static constexpr int keysW = 64, rulerH = 22, toolbarH = 30, velH = 70;
        float pxPerTick = 0.6f;
        int noteH = 13;
        int scrollX = 0, scrollY = 0;           // pixels
        juce::ComboBox snapBox, channelBox;
        juce::TextButton quantizeBtn { L ("Quantifier", "Quantize") }, clearBtn { L ("Effacer", "Clear") };

        enum class Drag { None, Move, Resize, Create, Select, Erase, Velocity, PatternEnd, Preview };
        Drag drag = Drag::None;
        std::vector<size_t> selection;
        std::vector<Note> dragOrig;
        juce::Point<int> dragStart;
        juce::Rectangle<int> rubber;
        int lastLength = TICKS_PER_STEP;
        int previewKey = -1;
        int hoverNote = -1;
        int centredChannel = -1, centredPattern = -1;

        juce::Rectangle<int> gridArea() const { return { keysW, toolbarH + rulerH, getWidth() - keysW, getHeight() - toolbarH - rulerH - velH }; }
        juce::Rectangle<int> velArea() const { return { keysW, getHeight() - velH, getWidth() - keysW, velH }; }
        int snap() const;
        int xToTick (int x) const { return (int) ((x - keysW + scrollX) / pxPerTick); }
        int tickToX (double t) const { return keysW + (int) (t * pxPerTick) - scrollX; }
        int yToKey (int y) const { return 127 - (y - toolbarH - rulerH + scrollY) / noteH; }
        int keyToY (int key) const { return toolbarH + rulerH + (127 - key) * noteH - scrollY; }
        std::vector<Note>* notes();
        Channel* channel();
        int noteAt (juce::Point<int> p, bool& onEdge);
        void refreshChannelBox();
        void previewNote (int key, bool on);
        bool isSelected (size_t i) const { return std::find (selection.begin(), selection.end(), i) != selection.end(); }
    };
}

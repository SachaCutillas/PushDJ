#pragma once
#include "StudioView.h"

namespace pushdj
{
    // Mixer façon FL Studio : Master + 32 inserts, panneau d'effets de l'insert sélectionné
    class MixerView : public StudioView, public juce::DragAndDropTarget
    {
    public:
        explicit MixerView (Studio& s);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool isInterestedInDragSource (const SourceDetails&) override { return true; }
        void itemDropped (const SourceDetails&) override;

        int selectedInsert = 0;

    private:
        static constexpr int stripW = 58, fxPanelW = 250, fxRowH = 26;
        int scrollX = 0;
        KnobDrag knob;
        enum class Drag { None, Fader, Pan } drag = Drag::None;
        int dragInsert = -1;

        juce::Rectangle<int> stripsArea() const { return getLocalBounds().withTrimmedRight (fxPanelW); }
        juce::Rectangle<int> fxArea() const { return getLocalBounds().removeFromRight (fxPanelW); }
        juce::Rectangle<int> stripRect (int i) const;
        int stripAt (int x) const;
        // zones dans une tranche
        static juce::Rectangle<int> panRect (juce::Rectangle<int> s) { return { s.getX() + 14, s.getY() + 24, 30, 30 }; }
        static juce::Rectangle<int> muteRect (juce::Rectangle<int> s) { return { s.getX() + 6, s.getY() + 60, 20, 14 }; }
        static juce::Rectangle<int> soloRect (juce::Rectangle<int> s) { return { s.getX() + 32, s.getY() + 60, 20, 14 }; }
        static juce::Rectangle<int> faderRect (juce::Rectangle<int> s) { return { s.getX() + 8, s.getY() + 82, 24, s.getHeight() - 82 - 26 }; }
        static juce::Rectangle<int> meterRect (juce::Rectangle<int> s) { return { s.getX() + 38, s.getY() + 82, 12, s.getHeight() - 82 - 26 }; }
        int fxSlotAt (juce::Point<int> p) const;
        void fxSlotMenu (int slot);
        void insertMenu (int insert);
    };
}

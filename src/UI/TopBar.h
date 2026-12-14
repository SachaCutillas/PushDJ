#pragma once
#include "StudioView.h"

namespace pushdj
{
    // Barre de transport façon FL Studio
    class TopBar : public StudioView
    {
    public:
        explicit TopBar (Studio& s);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        // vues : 0 Playlist, 1 Session, 2 DJ, 3 Channel Rack, 4 Piano Roll, 5 Mixer, 6 Navigateur, 7 Réglages
        std::function<void (int)> onView;
        std::function<bool (int)> isViewActive;

    private:
        juce::TextButton patSong { "PAT" }, play, stop, rec, metro { "METRO" }, tap { "TAP" }, addPattern { "+" };
        juce::ComboBox patternBox;
        juce::OwnedArray<juce::TextButton> viewButtons;
        juce::Rectangle<int> tempoR, timeR, cpuR, meterR, devR;
        double dragBpm = 0;
        void projectChanged() override;
        void tick() override;
        void refreshPatterns();
    };

    // Barre d'état en bas de la fenêtre : messages d'aide, projet, carte son
    class StatusBar : public StudioView
    {
    public:
        explicit StatusBar (Studio& s) : StudioView (s) { stopTimer(); startTimerHz (4); }
        void showHint (const juce::String& s) { hint = s; hintTime = juce::Time::getMillisecondCounter(); repaint(); }
        void paint (juce::Graphics&) override;

    private:
        juce::String hint;
        juce::uint32 hintTime = 0;
    };
}

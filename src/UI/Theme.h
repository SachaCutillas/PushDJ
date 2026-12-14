#pragma once
#include "../Core/Studio.h"

namespace pushdj
{
    // Palette inspirée de FL Studio (gris ardoise, accents orange / vert)
    namespace Theme
    {
        const juce::Colour bg        { 0xff2c3137 };
        const juce::Colour bgDark    { 0xff23272c };
        const juce::Colour bgDarker  { 0xff1b1e22 };
        const juce::Colour panel     { 0xff363c43 };
        const juce::Colour panelLight{ 0xff444b53 };
        const juce::Colour outline   { 0xff1a1d20 };
        const juce::Colour text      { 0xffd6dade };
        const juce::Colour textDim   { 0xff8b939c };
        const juce::Colour accent    { 0xfff2a03d };   // orange FL
        const juce::Colour green     { 0xff7bd84c };
        const juce::Colour red       { 0xffe5484d };
        const juce::Colour blue      { 0xff4a9eff };
        const juce::Colour stepOff   { 0xff4b525a };
        const juce::Colour stepOffAlt{ 0xff5a3e3e };
        const juce::Colour deckA     { 0xff3d8bff };
        const juce::Colour deckB     { 0xffff8a3d };

        inline juce::Font font (float h, bool bold = false)
        {
            return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
        }
    }

    class PushDJLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        PushDJLookAndFeel();
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        juce::Font getTextButtonFont (juce::TextButton&, int h) override { return Theme::font (std::min (14.0f, h * 0.55f)); }
        void drawTabButton (juce::TabBarButton&, juce::Graphics&, bool over, bool down) override;
        int getTabButtonBestWidth (juce::TabBarButton&, int) override { return 118; }
        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                            int thumbStart, int thumbSize, bool over, bool down) override;
    };

    // Petit bouton "LED" vert type FL (mute de canal)
    void drawLed (juce::Graphics& g, juce::Rectangle<float> r, bool on, juce::Colour c = Theme::green);
    // Potentiomètre compact dessiné à la main (Channel Rack, Mixer)
    void drawMiniKnob (juce::Graphics& g, juce::Rectangle<float> r, float value01, bool bipolar, juce::Colour c = Theme::accent);

    // Glisser vertical générique pour un potard dessiné : renvoie la nouvelle valeur
    struct KnobDrag
    {
        float startValue = 0; int startY = 0; bool active = false;
        void begin (float v, int y) { startValue = v; startY = y; active = true; }
        float update (int y, float mn, float mx, bool fine) const
        {
            const float range = mx - mn;
            return juce::jlimit (mn, mx, startValue + (startY - y) * range / (fine ? 600.0f : 150.0f));
        }
    };
}

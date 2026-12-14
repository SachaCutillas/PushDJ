#include "Theme.h"

namespace pushdj
{
    PushDJLookAndFeel::PushDJLookAndFeel()
    {
        using namespace Theme;
        setColour (juce::ResizableWindow::backgroundColourId, bg);
        setColour (juce::DocumentWindow::backgroundColourId, bg);
        setColour (juce::TextButton::buttonColourId, panel);
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        setColour (juce::ComboBox::backgroundColourId, bgDark);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, outline);
        setColour (juce::ComboBox::arrowColourId, accent);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Slider::thumbColourId, accent);
        setColour (juce::Slider::rotarySliderFillColourId, accent);
        setColour (juce::Slider::rotarySliderOutlineColourId, bgDarker);
        setColour (juce::Slider::trackColourId, accent);
        setColour (juce::Slider::backgroundColourId, bgDarker);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxBackgroundColourId, bgDarker);
        setColour (juce::Slider::textBoxOutlineColourId, outline);
        setColour (juce::ListBox::backgroundColourId, bgDark);
        setColour (juce::ListBox::textColourId, text);
        setColour (juce::TreeView::backgroundColourId, bgDark);
        setColour (juce::TreeView::selectedItemBackgroundColourId, accent.withAlpha (0.4f));
        setColour (juce::FileTreeComponent::textColourId, text);
        setColour (juce::DirectoryContentsDisplayComponent::highlightColourId, accent.withAlpha (0.5f));
        setColour (juce::DirectoryContentsDisplayComponent::textColourId, text);
        setColour (juce::TextEditor::backgroundColourId, bgDarker);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, outline);
        setColour (juce::TabbedComponent::backgroundColourId, bg);
        setColour (juce::TabbedComponent::outlineColourId, outline);
        setColour (juce::TabbedButtonBar::tabOutlineColourId, outline);
        setColour (juce::TableHeaderComponent::backgroundColourId, panel);
        setColour (juce::TableHeaderComponent::textColourId, text);
        setColour (juce::TableHeaderComponent::outlineColourId, outline);
        setColour (juce::ScrollBar::thumbColourId, panelLight);
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, accent);
        setColour (juce::GroupComponent::textColourId, textDim);
        setColour (juce::GroupComponent::outlineColourId, panelLight);
        setColour (juce::CaretComponent::caretColourId, accent);

        auto scheme = getDarkColourScheme();
        scheme.setUIColour (ColourScheme::windowBackground, bg);
        scheme.setUIColour (ColourScheme::widgetBackground, panel);
        scheme.setUIColour (ColourScheme::menuBackground, panel);
        scheme.setUIColour (ColourScheme::outline, outline);
        scheme.setUIColour (ColourScheme::defaultText, text);
        scheme.setUIColour (ColourScheme::highlightedFill, accent);
        scheme.setUIColour (ColourScheme::highlightedText, juce::Colours::black);
        scheme.setUIColour (ColourScheme::menuText, text);
        setColourScheme (scheme);
    }

    void PushDJLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : base;
        if (down) c = c.darker (0.25f); else if (over) c = c.brighter (0.12f);
        juce::ColourGradient grad (c.brighter (0.08f), 0, r.getY(), c.darker (0.12f), 0, r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (Theme::outline);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }

    void PushDJLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2);
        const float rad = std::min (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();
        g.setColour (Theme::bgDarker);
        g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c));
        juce::Path arc;
        const bool bip = s.getMinimum() < 0 && s.getMaximum() > 0;
        const float mid = (a0 + a1) * 0.5f;
        const float ang = a0 + pos * (a1 - a0);
        arc.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, bip ? std::min (mid, ang) : a0, bip ? std::max (mid, ang) : ang, true);
        g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (arc, juce::PathStrokeType (2.5f));
        juce::Path needle;
        needle.addRectangle (-1.0f, -rad + 3, 2.0f, rad * 0.55f);
        g.setColour (Theme::text);
        g.fillPath (needle, juce::AffineTransform::rotation (ang).translated (c));
    }

    void PushDJLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                             juce::Slider::SliderStyle style, juce::Slider& s)
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const bool vert = style == juce::Slider::LinearVertical;
        g.setColour (Theme::bgDarker);
        if (vert) g.fillRoundedRectangle (r.withSizeKeepingCentre (4, r.getHeight()), 2);
        else g.fillRoundedRectangle (r.withSizeKeepingCentre (r.getWidth(), 4), 2);
        auto thumb = vert ? juce::Rectangle<float> (std::min (w - 2.0f, 26.0f), 12).withCentre ({ r.getCentreX(), pos })
                          : juce::Rectangle<float> (10, std::min (h - 2.0f, 20.0f)).withCentre ({ pos, r.getCentreY() });
        g.setColour (s.findColour (juce::Slider::thumbColourId).darker (0.2f));
        g.fillRoundedRectangle (thumb, 2);
        g.setColour (Theme::outline);
        g.drawRoundedRectangle (thumb, 2, 1);
        g.setColour (Theme::text.withAlpha (0.7f));
        if (vert) g.drawHorizontalLine ((int) thumb.getCentreY(), thumb.getX() + 2, thumb.getRight() - 2);
        else g.drawVerticalLine ((int) thumb.getCentreX(), thumb.getY() + 2, thumb.getBottom() - 2);
    }

    void PushDJLookAndFeel::drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool)
    {
        auto r = b.getLocalBounds().toFloat().reduced (1, 2);
        const bool front = b.isFrontTab();
        g.setColour (front ? Theme::panelLight : (over ? Theme::panel.brighter (0.05f) : Theme::panel));
        g.fillRoundedRectangle (r, 3);
        if (front) { g.setColour (Theme::accent); g.fillRect (r.removeFromBottom (2)); }
        g.setColour (front ? Theme::text : Theme::textDim);
        g.setFont (Theme::font (13.0f, front));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    void PushDJLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                          int thumbStart, int thumbSize, bool over, bool down)
    {
        g.setColour (Theme::bgDarker);
        g.fillRect (x, y, w, h);
        auto t = vertical ? juce::Rectangle<int> (x + 2, thumbStart, w - 4, thumbSize) : juce::Rectangle<int> (thumbStart, y + 2, thumbSize, h - 4);
        g.setColour (Theme::panelLight.brighter (over || down ? 0.2f : 0.0f));
        g.fillRoundedRectangle (t.toFloat(), 3);
    }

    void drawLed (juce::Graphics& g, juce::Rectangle<float> r, bool on, juce::Colour c)
    {
        g.setColour (on ? c : c.withSaturation (0.2f).darker (0.7f));
        g.fillEllipse (r);
        if (on) { g.setColour (c.withAlpha (0.35f)); g.fillEllipse (r.expanded (2)); }
        g.setColour (Theme::outline);
        g.drawEllipse (r, 1.0f);
    }

    void drawMiniKnob (juce::Graphics& g, juce::Rectangle<float> r, float v, bool bipolar, juce::Colour c)
    {
        const float rad = std::min (r.getWidth(), r.getHeight()) * 0.5f - 1;
        const auto ctr = r.getCentre();
        g.setColour (Theme::bgDarker);
        g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (ctr));
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float ang = a0 + juce::jlimit (0.0f, 1.0f, v) * (a1 - a0);
        const float mid = (a0 + a1) * 0.5f;
        juce::Path arc;
        arc.addCentredArc (ctr.x, ctr.y, rad - 1.5f, rad - 1.5f, 0, bipolar ? std::min (mid, ang) : a0, bipolar ? std::max (mid, ang) : ang, true);
        g.setColour (c);
        g.strokePath (arc, juce::PathStrokeType (2.0f));
        g.setColour (Theme::text);
        g.drawLine (ctr.x, ctr.y, ctr.x + std::sin (ang) * (rad - 2), ctr.y - std::cos (ang) * (rad - 2), 1.5f);
    }
}

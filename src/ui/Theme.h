#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace morphix::ui {
using juce::Colour;
namespace col
{
    const Colour bg { 0xff0b0d12 }, panel { 0xff13161d }, raised { 0xff1a1e28 }, line { 0xff272c3a },
                 text { 0xffe6eaf2 }, dim { 0xff7d869b }, blue { 0xff2f8cff }, cyan { 0xff38e1e8 },
                 violet { 0xff9b6bff }, orange { 0xffff9a3d }, pink { 0xffff5fa2 }, green { 0xff4fe0a0 };
}
inline const Colour moduleColours[] { col::blue, col::cyan, col::violet, col::orange, col::green, col::pink };

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}
inline void card (juce::Graphics& g, juce::Rectangle<float> r, float radius = 8.0f)
{
    g.setGradientFill ({ col::raised.withAlpha (0.75f), r.getX(), r.getY(), col::panel, r.getX(), r.getY() + 90.0f, false });
    g.fillRoundedRectangle (r, radius);
    g.setColour (col::line);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}
inline void glowStroke (juce::Graphics& g, const juce::Path& p, Colour c, float width)
{
    g.setColour (c.withAlpha (0.10f)); g.strokePath (p, juce::PathStrokeType (width * 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.withAlpha (0.22f)); g.strokePath (p, juce::PathStrokeType (width * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c);                   g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::ResizableWindow::backgroundColourId, col::bg);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::Slider::textBoxTextColourId, col::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::backgroundColourId, col::raised);
        setColour (juce::ComboBox::outlineColourId, col::line);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::ComboBox::arrowColourId, col::dim);
        setColour (juce::PopupMenu::backgroundColourId, col::raised);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::blue.withAlpha (0.35f));
        setColour (juce::TextButton::buttonColourId, col::raised);
        setColour (juce::TextButton::buttonOnColourId, col::blue.withAlpha (0.45f));
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::TextEditor::backgroundColourId, col::bg);
        setColour (juce::TextEditor::outlineColourId, col::line);
        setColour (juce::TextEditor::textColourId, col::text);
        setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TooltipWindow::backgroundColourId, col::raised);
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::line);
        setColour (juce::AlertWindow::backgroundColourId, col::panel);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s) override
    {
        auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4);
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
        const auto c = area.getCentre();
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.3f);
        const float angle = start + pos * (end - start);
        const bool bipolar = s.getMinimum() < 0;
        const float from = bipolar ? start + (float) s.valueToProportionOfLength (0.0) * (end - start) : start;

        juce::Path track, value;
        track.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, start, end, true);
        g.setColour (col::line);
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        value.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, juce::jmin (from, angle), juce::jmax (from, angle), true);
        glowStroke (g, value, accent, 3.0f);

        const float inner = radius - 7;
        g.setGradientFill ({ Colour (0xff2b3040), c.x, c.y - inner, Colour (0xff12151c), c.x, c.y + inner, false });
        g.fillEllipse (c.x - inner, c.y - inner, inner * 2, inner * 2);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawEllipse (c.x - inner, c.y - inner, inner * 2, inner * 2, 1.0f);
        g.setColour (s.isEnabled() ? col::text : col::dim);
        g.drawLine ({ c.getPointOnCircumference (inner * 0.45f, angle), c.getPointOnCircumference (inner - 2, angle) }, 2.0f);
    }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (12.5f, true); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
};
} // namespace morphix::ui

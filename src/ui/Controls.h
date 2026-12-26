#pragma once
#include "Theme.h"
#include "../plugin/PluginProcessor.h"

namespace morphix::ui {
using APVTS = juce::AudioProcessorValueTreeState;

struct Knob : juce::Component
{
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::String label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;

    Knob (APVTS& s, const juce::String& id, const juce::String& name, Colour accent, const juce::String& tip) : label (name)
    {
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 16);
        slider.setTooltip (tip);
        slider.setTitle (name);
        addAndMakeVisible (slider);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        slider.setDoubleClickReturnValue (true, s.getParameter (id)->convertFrom0to1 (s.getParameter (id)->getDefaultValue()));
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim); g.setFont (font (10.5f, true));
        g.drawText (label.toUpperCase(), getLocalBounds().removeFromTop (14), juce::Justification::centred);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedTop (14)); }
};

struct Choice : juce::Component
{
    juce::ComboBox box;
    juce::String label;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;

    Choice (APVTS& s, const juce::String& id, const juce::String& name, const juce::String& tip) : label (name)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id))) box.addItemList (p->choices, 1);
        box.setTooltip (tip);
        box.setTitle (name);
        addAndMakeVisible (box);
        attachment = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim); g.setFont (font (10.5f, true));
        g.drawText (label.toUpperCase(), getLocalBounds().removeFromTop (14), juce::Justification::centredLeft);
    }
    void resized() override { box.setBounds (getLocalBounds().withTrimmedTop (16).withHeight (26)); }
};

struct Toggle : juce::TextButton
{
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
    Toggle (APVTS& s, const juce::String& id, const juce::String& name, const juce::String& tip, Colour on = col::blue)
        : juce::TextButton (name)
    {
        setClickingTogglesState (true);
        setColour (juce::TextButton::buttonOnColourId, on.withAlpha (0.45f));
        setTooltip (tip);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
    }
};
} // namespace morphix::ui

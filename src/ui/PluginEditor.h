#pragma once
#include "Pages.h"
#include "PresetBrowser.h"

// Everything is laid out at a fixed design size and scaled to the window.
class MorphixView : public juce::Component
{
public:
    static constexpr int designW = 1180, designH = 760;
    explicit MorphixView (MorphixProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void showSection (int);
    bool keyPressed (const juce::KeyPress&) override;
    void showBrowser (bool b) { browser.setVisible (b); if (b) browser.filter(); }

private:
    void settingsMenu();
    MorphixProcessor& proc;
    morphix::ui::Spectrum spectrum;
    std::unique_ptr<morphix::ui::Page> pages[8];
    juce::TextButton nav[8];
    juce::TextButton prev { "<" }, next { ">" }, name, undo { "UNDO" }, redo { "REDO" }, ab { "A" }, copy { "A > B" },
                     settings { "SETTINGS" }, help { "?" };
    std::unique_ptr<morphix::ui::Toggle> bypass;
    std::unique_ptr<morphix::ui::Knob> mix, output;
    morphix::ui::PresetBrowser browser;
    int section = 0;
    float inLvl[2] {}, outLvl[2] {}, corr = 0;
};

class MorphixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MorphixEditor (MorphixProcessor&);
    ~MorphixEditor() override;
    void resized() override;
    MorphixView& getView() { return *view; }
private:
    void timerCallback() override;
    morphix::ui::Look look;
    MorphixProcessor& proc;
    std::unique_ptr<MorphixView> view;
    juce::TooltipWindow tooltips { this, 600 };
};

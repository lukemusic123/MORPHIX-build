// Renders the editor to PNG files: MorphixScreenshot <output-folder>
#include "../src/plugin/PluginProcessor.h"
#include "../src/ui/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "shots");
    dir.createDirectory();
    MorphixProcessor p;
    p.setRateAndBufferSizeDetails (48000, 512);
    p.prepareToPlay (48000, 512);
    p.loadPreset (p.presets.indexOf ("Classic Pump"));
    for (auto* id : { "flt_on", "drv_on", "wid_on" }) p.apvts.getParameter (id)->setValueNotifyingHost (1.0f);

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto& view = static_cast<MorphixEditor&> (*ed).getView();
    juce::Random r (1);
    juce::MidiBuffer midi;
    auto feed = [&]
    {
        for (int k = 0; k < 6; ++k)
        {
            juce::AudioBuffer<float> b (2, 512);
            for (int i = 0; i < 512; ++i)
            {
                const float v = 0.25f * std::sin (i * 0.0131f) + 0.08f * (r.nextFloat() - 0.5f);
                b.setSample (0, i, v); b.setSample (1, i, v * 0.8f + 0.04f * (r.nextFloat() - 0.5f));
            }
            p.processBlock (b, midi);
        }
        view.tick();
    };
    auto save = [&] (const juce::String& name)
    {
        feed();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds());
        auto f = dir.getChildFile (name + ".png"); f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
    };
    save ("effects");
    view.showSection (1); save ("modulation");
    view.showSection (7); save ("analysis");
    view.showSection (0); view.showBrowser (true); save ("browser");
    return 0;
}

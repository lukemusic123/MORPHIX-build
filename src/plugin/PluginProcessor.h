#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../dsp/Engine.h"
#include "../state/Params.h"
#include "../state/Presets.h"

class MorphixProcessor : public juce::AudioProcessor,
                         private juce::AudioProcessorParameter::Listener,
                         private juce::AsyncUpdater
{
public:
    MorphixProcessor();
    ~MorphixProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MORPHIX"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    // --- message-thread API used by the editor ---
    morphix::Snapshot capture() const;
    void apply (const morphix::Snapshot&);
    morphix::Shape getShape (int module) const;
    void setShape (int module, morphix::Shape);
    void getOrder (int (&out)[morphix::numModules]) const;
    void moveModule (int slot, int delta);
    void loadPreset (int index);
    void stepPreset (int delta);
    juce::String presetName() const;
    void setPresetName (const juce::String&);

    // Undo history works on whole snapshots. Call commitIfDirty() from a UI timer.
    void markDirty() { dirty = true; }
    void commitIfDirty();
    void undo();
    void redo();
    bool canUndo() const { return historyPos > 0; }
    bool canRedo() const { return historyPos + 1 < (int) history.size(); }

    void switchAB();
    void copyAB() { other = capture(); }
    bool isB() const { return onB; }
    double cpuLoad() const { return load.getLoadAsProportion(); }

    juce::AudioProcessorValueTreeState apvts;
    morphix::PresetManager presets;
    morphix::Meters& meters() { return engine.meters; }

private:
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { if (! starting) dirty = true; }
    void handleAsyncUpdate() override;
    void resetHistory();

    morphix::Engine engine;
    morphix::ParamCache cache;
    morphix::ShapeTable tables[morphix::numModules];

    juce::CriticalSection stateLock; // guards shapes/name; never taken on the audio thread
    morphix::Shape shapes[morphix::numModules];
    juce::String currentPreset { "Init" };
    std::atomic<juce::uint32> packedOrder { 0 };

    std::vector<morphix::Snapshot> history;
    int historyPos = 0;
    std::atomic<bool> dirty { false };
    morphix::Snapshot other;
    bool onB = false;

    juce::AudioProcessLoadMeasurer load;
    std::atomic<int> pendingLatency { 0 };
    double lastBpm = 120;
    static constexpr int maxMidi = 128;
    int midiOffsets[maxMidi] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MorphixProcessor)
};

#pragma once
#include "Effects.h"
#include "Modulation.h"

namespace morphix {

// Lock-free values for the UI to read.
struct Meters
{
    std::atomic<float> in[2] {}, out[2] {}, correlation { 0 }, lfoPhase[numModules] {}, lfoValue[numModules] {};
    std::atomic<int> triggers { 0 };
    static constexpr int fifoSize = 1 << 13;
    juce::AbstractFifo fifo { fifoSize };
    float ring[fifoSize] {};
};

// Three-band Linkwitz-Riley split whose bands sum back flat (all-pass phase).
struct ThreeBand
{
    juce::dsp::LinkwitzRileyFilter<float> lowSplit, highSplit, lowAllpass;
    void prepare (const juce::dsp::ProcessSpec& s)
    {
        lowSplit.prepare (s); highSplit.prepare (s); lowAllpass.prepare (s);
        lowAllpass.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    }
    void reset() { lowSplit.reset(); highSplit.reset(); lowAllpass.reset(); }
    void set (float lo, float hi)
    {
        lowSplit.setCutoffFrequency (lo); highSplit.setCutoffFrequency (hi); lowAllpass.setCutoffFrequency (hi);
    }
    void split (int ch, float x, float (&b)[3])
    {
        float low, rest;
        lowSplit.processSample (ch, x, low, rest);
        highSplit.processSample (ch, rest, b[1], b[2]);
        b[0] = lowAllpass.processSample (ch, low);
    }
};

class Engine
{
public:
    Meters meters;

    void prepare (double sampleRate, int numChannels, const EngineParams& initial);
    void reset();
    // Processes in place. `sidechain` may be null. `midiTriggers` are sample offsets of note-ons.
    void process (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain,
                  const int* midiTriggers, int numMidiTriggers, const EngineParams&, const Transport&,
                  const ShapeTable (&tables)[numModules]);
    int latencyFor (int oversamplingIndex) const { return drive.latency (oversamplingIndex); }

private:
    void processModule (int id, int n, const EngineParams&, const Transport&);
    void delayChannels (juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None>&,
                        juce::AudioBuffer<float>&, int n);

    using Delay = juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None>;
    double sr = 44100;
    int nc = 2, latency = 0;

    VolumeFx volume; FilterFx filter; TimeFx time; DriveFx drive; PanFx pan; WidthFx width;
    Lfo lfos[numModules];
    TriggerDetector detector;
    ThreeBand bands[numModules], dryBands[numModules];
    Smooth mixSm[numModules], splitSm[numModules], bandSm[numModules][3], globalMix, outGain, bypassSm;
    bool wasActive[numModules] {};
    Delay dryDelay { 1024 }, bypassDelay { 1024 }, driveDry { 1024 }, driveRest { 1024 };

    juce::AudioBuffer<float> work, dry, raw, sel, rest;
    float mod[numModules][chunkSize] {};
    bool audioTrig[chunkSize] {}, midiTrig[chunkSize] {};
};
} // namespace morphix

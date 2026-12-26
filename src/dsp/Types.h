#pragma once
#include <juce_dsp/juce_dsp.h>

namespace morphix {

enum ModuleId { Volume = 0, Filter, TimeWarp, Drive, Pan, Width, numModules };
enum class TrigMode { sync = 0, audio, midi };
constexpr int chunkSize = 64;

// Sync divisions, in quarter-note beats per LFO cycle.
inline const juce::StringArray divisionNames { "1/64", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D",
                                              "1/4T", "1/4", "1/4D", "1/2", "1 Bar", "2 Bars", "4 Bars" };
inline double divisionBeats (int i)
{
    static constexpr double b[] { 0.0625, 0.125, 1.0 / 6, 0.25, 0.375, 1.0 / 3, 0.5, 0.75, 2.0 / 3, 1, 1.5, 2, 4, 8, 16 };
    return b[juce::jlimit (0, 14, i)];
}

struct ModuleParams
{
    bool on = false, sync = true;
    float mix = 1, hz = 1, depth = 1, phase = 0, smoothMs = 2;
    int division = 9;
    TrigMode trigger = TrigMode::sync;
    bool band[3] { true, true, true };
};

struct EngineParams
{
    ModuleParams mod[numModules];
    int filterType = 0; float cutoff = 200, resonance = 0.2f, filterSat = 0;
    int driveType = 0; float driveDb = 12, tone = 20000, trimDb = 0;
    float widthBase = 1, monoBassHz = 0;
    float xoverLow = 200, xoverHigh = 3000;
    float mix = 1, outputDb = 0; bool bypass = false;
    int oversampling = 2;               // 0=off, 1=2x, 2=4x, 3=8x
    float sensitivity = 0.5f, retriggerMs = 80; int detector = 0; bool sidechain = false;
    int order[numModules] { 0, 1, 2, 3, 4, 5 };
};

struct Transport { double bpm = 120, ppq = 0; bool playing = false; };

inline float onePoleCoeff (double ms, double sr)
{
    return ms <= 0.0 ? 1.0f : (float) (1.0 - std::exp (-1.0 / (ms * 0.001 * sr)));
}
struct Smooth
{
    float z = 0, k = 1;
    void prepare (double sr, double ms, float v) { k = onePoleCoeff (ms, sr); z = v; }
    float next (float target) { z += k * (target - z); if (std::abs (target - z) < 1.0e-6f) z = target; return z; }
};
} // namespace morphix

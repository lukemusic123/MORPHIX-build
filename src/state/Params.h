#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../dsp/Types.h"

namespace morphix {
inline const char* const moduleKeys[numModules] { "vol", "flt", "time", "drv", "pan", "wid" };
inline const char* const moduleNames[numModules] { "Volume Morph", "Filter Morph", "Time Warp", "Drive Morph", "Pan Morph", "Width Morph" };
inline juce::String pid (int m, const char* name) { return juce::String (moduleKeys[m]) + "_" + name; }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Caches the raw parameter pointers so the audio thread never does a string lookup.
class ParamCache
{
public:
    void attach (juce::AudioProcessorValueTreeState&);
    void read (EngineParams&) const; // does not touch `order`
private:
    struct Mod { std::atomic<float> *on, *mix, *sync, *div, *hz, *depth, *trig, *phase, *smooth, *band[3]; };
    Mod mod[numModules] {};
    std::atomic<float> *ftype, *cutoff, *reso, *fsat, *dtype, *ddrive, *dtone, *dtrim, *wbase, *wmono,
                       *xlo, *xhi, *mix, *out, *byp, *os, *sens, *retrig, *det, *sc;
};
} // namespace morphix

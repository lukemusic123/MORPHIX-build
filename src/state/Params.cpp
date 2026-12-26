#include "Params.h"

namespace morphix {
using namespace juce;

AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto flt = [&] (const String& id, const String& name, NormalisableRange<float> range, float def, const String& unit)
    {
        auto text = [unit] (float v, int)
        {
            if (unit == "%") return String (roundToInt (v * 100)) + " %";
            if (unit == "Hz") return v >= 1000 ? String (v / 1000, 2) + " kHz" : String (v, v < 10 ? 2 : 0) + " Hz";
            return String (v, 1) + (unit.isEmpty() ? "" : " " + unit);
        };
        auto parse = [unit] (const String& s)
        {
            float v = s.getFloatValue();
            if (unit == "%") v /= 100.0f;
            if (unit == "Hz" && s.containsIgnoreCase ("k")) v *= 1000.0f;
            return v;
        };
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def,
                    AudioParameterFloatAttributes().withStringFromValueFunction (text).withValueFromStringFunction (parse)));
    };
    auto boolean = [&] (const String& id, const String& name, bool def)
    { layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto choice = [&] (const String& id, const String& name, const StringArray& c, int def)
    { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };

    auto logRange = [] (float lo, float hi)
    {
        return NormalisableRange<float> (lo, hi,
            [] (float a, float b, float t) { return a * std::pow (b / a, t); },
            [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
            [] (float a, float b, float v) { return jlimit (a, b, v); });
    };
    const NormalisableRange<float> unit (0.0f, 1.0f);

    for (int m = 0; m < numModules; ++m)
    {
        const String n = String (moduleNames[m]) + " ";
        boolean (pid (m, "on"), n + "On", false);
        flt (pid (m, "mix"), n + "Mix", unit, 1.0f, "%");
        boolean (pid (m, "sync"), n + "Tempo Sync", true);
        choice (pid (m, "div"), n + "Rate", divisionNames, m == TimeWarp ? 12 : 9);
        flt (pid (m, "hz"), n + "Free Rate", logRange (0.02f, 40.0f), 2.0f, "Hz");
        flt (pid (m, "depth"), n + "Depth", m == Filter ? NormalisableRange<float> (-1.0f, 1.0f) : unit,
             m == Filter ? 0.7f : (m == Width ? 0.5f : 1.0f), "%");
        choice (pid (m, "trig"), n + "Trigger", { "Sync", "Audio", "MIDI" }, 0);
        flt (pid (m, "phase"), n + "Phase", unit, 0.0f, "%");
        flt (pid (m, "smooth"), n + "Smooth", { 0.0f, 50.0f, 0.0f, 0.5f }, 2.0f, "ms");
        boolean (pid (m, "lo"), n + "Low Band", true);
        boolean (pid (m, "mid"), n + "Mid Band", true);
        boolean (pid (m, "hi"), n + "High Band", true);
    }
    choice ("flt_type", "Filter Type", { "Low-pass", "High-pass", "Band-pass", "Notch", "Comb" }, 0);
    flt ("flt_cutoff", "Filter Cutoff", logRange (20.0f, 20000.0f), 200.0f, "Hz");
    flt ("flt_reso", "Filter Resonance", unit, 0.25f, "%");
    flt ("flt_sat", "Filter Saturation", unit, 0.0f, "%");
    choice ("drv_type", "Drive Type", { "Tube", "Soft Clip", "Hard Clip", "Wavefold", "Asymmetric" }, 0);
    flt ("drv_drive", "Drive Amount", { 0.0f, 36.0f }, 12.0f, "dB");
    flt ("drv_tone", "Drive Tone", logRange (500.0f, 20000.0f), 20000.0f, "Hz");
    flt ("drv_trim", "Drive Output", { -18.0f, 18.0f }, 0.0f, "dB");
    flt ("wid_base", "Width", { 0.0f, 2.0f }, 1.0f, "%");
    flt ("wid_mono", "Mono Bass Below", { 0.0f, 500.0f, 0.0f, 0.5f }, 0.0f, "Hz");
    flt ("xover_lo", "Low Crossover", logRange (40.0f, 1000.0f), 200.0f, "Hz");
    flt ("xover_hi", "High Crossover", logRange (1000.0f, 12000.0f), 3000.0f, "Hz");
    flt ("mix", "Global Mix", unit, 1.0f, "%");
    flt ("output", "Output Gain", { -24.0f, 24.0f }, 0.0f, "dB");
    boolean ("bypass", "Bypass", false);
    choice ("oversampling", "Oversampling", { "Off", "2x", "4x", "8x" }, 2);
    flt ("trig_sens", "Trigger Sensitivity", unit, 0.5f, "%");
    flt ("trig_retrig", "Retrigger Time", { 10.0f, 500.0f, 0.0f, 0.5f }, 80.0f, "ms");
    choice ("trig_mode", "Trigger Detector", { "Drum", "General" }, 0);
    boolean ("trig_sidechain", "Trigger From Sidechain", false);
    return layout;
}

void ParamCache::attach (AudioProcessorValueTreeState& s)
{
    auto get = [&] (const String& id) { auto* p = s.getRawParameterValue (id); jassert (p != nullptr); return p; };
    for (int m = 0; m < numModules; ++m)
        mod[m] = { get (pid (m, "on")), get (pid (m, "mix")), get (pid (m, "sync")), get (pid (m, "div")), get (pid (m, "hz")),
                   get (pid (m, "depth")), get (pid (m, "trig")), get (pid (m, "phase")), get (pid (m, "smooth")),
                   { get (pid (m, "lo")), get (pid (m, "mid")), get (pid (m, "hi")) } };
    ftype = get ("flt_type"); cutoff = get ("flt_cutoff"); reso = get ("flt_reso"); fsat = get ("flt_sat");
    dtype = get ("drv_type"); ddrive = get ("drv_drive"); dtone = get ("drv_tone"); dtrim = get ("drv_trim");
    wbase = get ("wid_base"); wmono = get ("wid_mono"); xlo = get ("xover_lo"); xhi = get ("xover_hi");
    mix = get ("mix"); out = get ("output"); byp = get ("bypass"); os = get ("oversampling");
    sens = get ("trig_sens"); retrig = get ("trig_retrig"); det = get ("trig_mode"); sc = get ("trig_sidechain");
}

void ParamCache::read (EngineParams& p) const
{
    for (int m = 0; m < numModules; ++m)
    {
        auto& d = p.mod[m]; const auto& s = mod[m];
        d.on = *s.on > 0.5f; d.mix = *s.mix; d.sync = *s.sync > 0.5f; d.division = roundToInt (s.div->load());
        d.hz = *s.hz; d.depth = *s.depth; d.trigger = (TrigMode) roundToInt (s.trig->load());
        d.phase = *s.phase; d.smoothMs = *s.smooth;
        for (int b = 0; b < 3; ++b) d.band[b] = *s.band[b] > 0.5f;
    }
    p.filterType = roundToInt (ftype->load()); p.cutoff = *cutoff; p.resonance = *reso; p.filterSat = *fsat;
    p.driveType = roundToInt (dtype->load()); p.driveDb = *ddrive; p.tone = *dtone; p.trimDb = *dtrim;
    p.widthBase = *wbase; p.monoBassHz = *wmono; p.xoverLow = *xlo; p.xoverHigh = *xhi;
    p.mix = *mix; p.outputDb = *out; p.bypass = *byp > 0.5f; p.oversampling = roundToInt (os->load());
    p.sensitivity = *sens; p.retriggerMs = *retrig; p.detector = roundToInt (det->load()); p.sidechain = *sc > 0.5f;
}
} // namespace morphix

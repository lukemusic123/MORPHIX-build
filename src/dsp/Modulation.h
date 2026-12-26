#pragma once
#include "Types.h"
#include "Shape.h"

namespace morphix {

// Turns a shape table into a per-sample control signal, synced to the host,
// free-running in Hz, or restarted (one-shot) by an audio / MIDI trigger.
class Lfo
{
public:
    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() { freePhase = 0; shotPhase = 1; z = 1; started = false; }

    void render (const ShapeTable& table, const ModuleParams& p, const Transport& t,
                 int startSample, const bool* triggers, float* out, int n, bool allowSmoothing)
    {
        const double beats = divisionBeats (p.division);
        const double inc = p.sync ? (t.bpm / 60.0) / (beats * sr) : p.hz / sr;
        const float k = allowSmoothing ? onePoleCoeff (p.smoothMs, sr) : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            double phase;
            if (p.trigger == TrigMode::sync)
            {
                if (p.sync && t.playing)
                    freePhase = (t.ppq + (startSample + i) * t.bpm / (60.0 * sr)) / beats;
                freePhase -= std::floor (freePhase);
                phase = freePhase + p.phase;
                phase -= std::floor (phase);
                freePhase += inc;
            }
            else
            {
                if (triggers[i]) shotPhase = 0;
                phase = shotPhase;
                shotPhase = juce::jmin (1.0, shotPhase + inc);
            }
            const float v = table.read (phase);
            if (! started) { z = v; started = true; }
            z += k * (v - z);
            out[i] = z;
            last = (float) phase;
        }
    }
    float currentPhase() const { return last; }

private:
    double sr = 44100, freePhase = 0, shotPhase = 1;
    float z = 1, last = 0;
    bool started = false;
};

// Onset detector: a fast envelope rising well above a slow one fires a trigger.
class TriggerDetector
{
public:
    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() { fast = slow = prev = 0; hold = 0; armed = true; }

    // mode 0 = Drum (strict, very fast), 1 = General (lower ratio, slower envelope)
    bool process (float x, float sensitivity, float retriggerMs, int mode)
    {
        const float mag = std::abs (x);
        const float fa = onePoleCoeff (mode == 0 ? 0.3 : 2.0, sr);
        const float fr = onePoleCoeff (mode == 0 ? 15.0 : 40.0, sr);
        fast += (mag > fast ? fa : fr) * (mag - fast);
        slow += onePoleCoeff (mode == 0 ? 60.0 : 120.0, sr) * (fast - slow);

        const float ratio = (mode == 0 ? 2.6f : 1.8f) - sensitivity * (mode == 0 ? 1.4f : 0.7f);
        const float floor = juce::Decibels::decibelsToGain (-18.0f - sensitivity * 36.0f);
        if (hold > 0) --hold;
        const bool above = fast > floor && fast > slow * ratio;
        if (! above) armed = true;
        if (above && armed && hold <= 0)
        {
            armed = false;
            hold = (int) (retriggerMs * 0.001 * sr);
            return true;
        }
        return false;
    }
private:
    double sr = 44100;
    float fast = 0, slow = 0, prev = 0;
    int hold = 0;
    bool armed = true;
};
} // namespace morphix

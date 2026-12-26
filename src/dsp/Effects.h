// The six Phase 1 processors. Each works in place on up to `chunkSize` samples,
// with `m` holding the per-sample modulation value (0..1).
#pragma once
#include "Types.h"

namespace morphix {

struct VolumeFx
{
    void process (float* const* io, int nc, int n, const float* m, float depth)
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = 1.0f - depth * (1.0f - m[i]);
            for (int c = 0; c < nc; ++c) io[c][i] *= g;
        }
    }
};

// Topology-preserving state-variable filter (stable under fast modulation) plus comb mode.
struct FilterFx
{
    enum Type { lowPass, highPass, bandPass, notch, comb };
    double sr = 44100, s1[2] {}, s2[2] {};
    juce::AudioBuffer<float> delay;
    int write = 0;
    Smooth cut, res, sat;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        delay.setSize (2, (int) (sr / 20.0) + 8);
        cut.prepare (sr, 10, std::log2 (200.0f)); res.prepare (sr, 10, 0.2f); sat.prepare (sr, 10, 0);
        reset();
    }
    void reset() { delay.clear(); write = 0; for (int c = 0; c < 2; ++c) s1[c] = s2[c] = 0; }

    void process (float* const* io, int nc, int n, const float* m, const EngineParams& p)
    {
        const float depthOct = p.mod[Filter].depth * 7.0f;
        const float maxF = (float) juce::jmin (20000.0, sr * 0.45);
        const int len = delay.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const float base = cut.next (std::log2 (p.cutoff));
            const float f = juce::jlimit (20.0f, maxF, std::exp2 (base + depthOct * m[i]));
            const float r = res.next (p.resonance);
            const float drive = sat.next (p.filterSat);
            const double g = std::tan (juce::MathConstants<double>::pi * f / sr);
            const double k = 2.0 - 1.96 * r;
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;

            for (int c = 0; c < nc; ++c)
            {
                float x = io[c][i];
                if (drive > 0) x += drive * (std::tanh (x * 4.0f) * 0.5f - x);
                if (p.filterType == comb)
                {
                    auto* d = delay.getWritePointer (c);
                    const double rp = write - juce::jmin ((double) len - 4, sr / f) + len;
                    const int i0 = (int) rp;
                    const float frac = (float) (rp - i0);
                    const float y = d[i0 % len] + frac * (d[(i0 + 1) % len] - d[i0 % len]);
                    const float fb = r * 0.95f;
                    d[write] = x + y * fb;
                    io[c][i] = (x + y) * 0.5f * (1.0f - fb * 0.5f);
                    continue;
                }
                const double v3 = x - s2[c];
                const double v1 = a1 * s1[c] + a2 * v3;
                const double v2 = s2[c] + a2 * s1[c] + a3 * v3;
                s1[c] = 2 * v1 - s1[c];
                s2[c] = 2 * v2 - s2[c];
                switch (p.filterType)
                {
                    case highPass: io[c][i] = (float) (x - k * v1 - v2); break;
                    case bandPass: io[c][i] = (float) (k * v1); break;
                    case notch:    io[c][i] = (float) (x - k * v1); break;
                    default:       io[c][i] = (float) v2; break;
                }
            }
            write = (write + 1) % len;
        }
    }
};

// The curve sets how far back in time to read, as a fraction of one LFO cycle.
// Jumps in the read position are crossfaded to avoid clicks.
struct TimeFx
{
    juce::AudioBuffer<float> history;
    int write = 0, len = 0, fadeLeft = 0, fadeLen = 1;
    double current = 0, previous = 0;

    void prepare (double sr)
    {
        len = (int) (sr * 16.0) + 8;
        history.setSize (2, len);
        fadeLen = juce::jmax (1, (int) (sr * 0.004));
        reset();
    }
    void reset() { history.clear(); write = 0; current = previous = 0; fadeLeft = 0; }

    float read (int c, double delay) const
    {
        const auto* d = history.getReadPointer (c);
        if (delay < 1.0)
            return d[write] + (float) delay * (d[(write - 1 + len) % len] - d[write]);
        double pos = write - delay;
        if (pos < 0) pos += len;
        const int i = (int) pos;
        const float t = (float) (pos - i);
        const float a = d[(i - 1 + len) % len], b = d[i % len], cc = d[(i + 1) % len], e = d[(i + 2) % len];
        return b + 0.5f * t * (cc - a + t * (2 * a - 5 * b + 4 * cc - e + t * (3 * (b - cc) + e - a)));
    }

    // `record` is always called so history is valid the moment the module is enabled.
    void process (float* const* io, int nc, int n, const float* m, double cycleSamples, float depth, bool active)
    {
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < nc; ++c) history.setSample (c, write, io[c][i]);
            if (active)
            {
                const double target = juce::jlimit (0.0, (double) len - 8, (double) (m[i] * depth) * cycleSamples);
                if (std::abs (target - current) > 24.0 && fadeLeft == 0) { previous = current; fadeLeft = fadeLen; }
                current = target;
                const float a = fadeLeft > 0 ? (float) fadeLeft / (float) fadeLen : 0.0f;
                for (int c = 0; c < nc; ++c)
                {
                    float y = read (c, current);
                    if (a > 0) y += a * (read (c, previous) - y);
                    io[c][i] = y;
                }
                if (fadeLeft > 0) --fadeLeft;
            }
            write = (write + 1) % len;
        }
    }
};

struct DriveFx
{
    enum Type { tube, softClip, hardClip, wavefold, asymmetric };
    std::unique_ptr<juce::dsp::Oversampling<float>> os[3];
    double sr = 44100;
    float toneZ[2] {}, dcX[2] {}, dcY[2] {};
    Smooth drive, trim, tone;
    int factorIndex = -1;

    void prepare (double sampleRate, int channels)
    {
        sr = sampleRate;
        for (int i = 0; i < 3; ++i)
        {
            os[i] = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) channels, (size_t) (i + 1),
                        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
            os[i]->initProcessing (chunkSize);
        }
        drive.prepare (sr, 10, 12); trim.prepare (sr, 10, 0); tone.prepare (sr, 10, 1);
        reset();
    }
    void reset()
    {
        for (auto& o : os) if (o) o->reset();
        for (int c = 0; c < 2; ++c) toneZ[c] = dcX[c] = dcY[c] = 0;
    }
    int latency (int index) const { return index <= 0 ? 0 : juce::roundToInt (os[index - 1]->getLatencyInSamples()); }

    static float shape (int type, float x)
    {
        switch (type)
        {
            case softClip:   return std::abs (x) < 1.0f ? 1.5f * (x - x * x * x / 3.0f) : (x > 0 ? 1.0f : -1.0f);
            case hardClip:   return juce::jlimit (-1.0f, 1.0f, x);
            case wavefold:   return std::sin (x * juce::MathConstants<float>::halfPi);
            case asymmetric: return x >= 0 ? std::tanh (x) : juce::jlimit (-0.6f, 0.0f, x);
            default:         return std::tanh (x + 0.35f) - 0.33637554f; // tube: biased tanh, even harmonics
        }
    }

    void process (float* const* io, int nc, int n, const float* m, const EngineParams& p)
    {
        float gain[chunkSize], comp[chunkSize];
        const float depth = p.mod[Drive].depth;
        for (int i = 0; i < n; ++i)
        {
            const float db = drive.next (p.driveDb) * (1.0f - depth * (1.0f - m[i]));
            gain[i] = juce::Decibels::decibelsToGain (db);
            comp[i] = juce::Decibels::decibelsToGain (-db * 0.5f + trim.next (p.trimDb));
        }
        auto apply = [&] (float* d, int count, int shift)
        {
            for (int i = 0; i < count; ++i) d[i] = shape (p.driveType, d[i] * gain[i >> shift]) * comp[i >> shift];
        };
        if (factorIndex > 0)
        {
            juce::dsp::AudioBlock<float> block (io, (size_t) nc, (size_t) n);
            auto up = os[factorIndex - 1]->processSamplesUp (block);
            for (size_t c = 0; c < up.getNumChannels(); ++c)
                apply (up.getChannelPointer (c), (int) up.getNumSamples(), factorIndex);
            os[factorIndex - 1]->processSamplesDown (block);
        }
        else
            for (int c = 0; c < nc; ++c) apply (io[c], n, 0);

        const float dcR = 1.0f - (float) (juce::MathConstants<double>::twoPi * 5.0 / sr);
        for (int i = 0; i < n; ++i)
        {
            const float k = tone.next (p.tone >= 19999.0f ? 1.0f
                              : (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * p.tone / sr)));
            for (int c = 0; c < nc; ++c)
            {
                toneZ[c] += k * (io[c][i] - toneZ[c]);
                const float y = toneZ[c] - dcX[c] + dcR * dcY[c];
                dcX[c] = toneZ[c]; dcY[c] = y;
                io[c][i] = y;
            }
        }
    }
};

struct PanFx
{
    void process (float* const* io, int nc, int n, const float* m, float depth)
    {
        if (nc < 2) return;
        for (int i = 0; i < n; ++i)
        {
            const float pos = juce::jlimit (-1.0f, 1.0f, depth * (m[i] * 2.0f - 1.0f));
            const float a = (pos + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            io[0][i] *= std::cos (a) * juce::MathConstants<float>::sqrt2;
            io[1][i] *= std::sin (a) * juce::MathConstants<float>::sqrt2;
        }
    }
};

// Mid/side width. Optional one-pole high-pass on the side signal keeps the bass mono.
struct WidthFx
{
    double sr = 44100; float low = 0; Smooth base;
    void prepare (double sampleRate) { sr = sampleRate; base.prepare (sr, 10, 1); low = 0; }
    void reset() { low = 0; }
    void process (float* const* io, int nc, int n, const float* m, const EngineParams& p)
    {
        if (nc < 2) return;
        const float k = p.monoBassHz > 0 ? (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * p.monoBassHz / sr)) : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float mid = 0.5f * (io[0][i] + io[1][i]);
            float side = 0.5f * (io[0][i] - io[1][i]);
            const float w = juce::jlimit (0.0f, 2.0f, base.next (p.widthBase) + p.mod[Width].depth * (m[i] * 2.0f - 1.0f));
            side *= w;
            if (k > 0) { low += k * (side - low); side -= low; }
            io[0][i] = mid + side;
            io[1][i] = mid - side;
        }
    }
};
} // namespace morphix

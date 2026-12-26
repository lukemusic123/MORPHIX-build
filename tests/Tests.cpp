// Headless tests that drive the real AudioProcessor.
#include "../src/plugin/PluginProcessor.h"
#include "../src/ui/LfoEditor.h"
#include <cstdio>
#include <cstdlib>
#include <new>

using namespace morphix;

// Counts heap allocations made while `watching` is set (i.e. inside processBlock).
static std::atomic<bool> watching { false };
static std::atomic<int> allocations { 0 };
void* operator new (std::size_t n) { if (watching) ++allocations; if (auto* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

static int failures = 0, checks = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { ++failures; std::printf ("FAIL line %d: %s  ", __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static void set (MorphixProcessor& p, const juce::String& id, float plain)
{
    auto* r = p.apvts.getParameter (id);
    if (r == nullptr) { std::printf ("unknown parameter %s\n", id.toRawUTF8()); std::exit (2); }
    r->setValueNotifyingHost (r->convertTo0to1 (plain));
}

struct Head : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i;
    }
};

static juce::AudioBuffer<float> noise (int ch, int n, float amp = 0.3f)
{
    juce::Random r (1234);
    juce::AudioBuffer<float> b (ch, n);
    for (int c = 0; c < ch; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, amp * (r.nextFloat() * 2 - 1));
    return b;
}
static juce::AudioBuffer<float> sine (double sr, double f, int n, float amp = 0.3f)
{
    juce::AudioBuffer<float> b (2, n);
    for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, amp * (float) std::sin (juce::MathConstants<double>::twoPi * f * i / sr));
    return b;
}

static void prepare (MorphixProcessor& p, double sr, int block, int ch = 2)
{
    auto layout = p.getBusesLayout();
    const auto s = ch == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    layout.inputBuses.getReference (0) = s; layout.outputBuses.getReference (0) = s;
    CHECK (p.setBusesLayout (layout), "layout %d", ch);
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
}

static juce::AudioBuffer<float> run (MorphixProcessor& p, const juce::AudioBuffer<float>& in, double sr, int block, Head* head = nullptr)
{
    juce::AudioBuffer<float> out (in);
    juce::MidiBuffer midi;
    for (int s = 0; s < in.getNumSamples(); s += block)
    {
        const int n = juce::jmin (block, in.getNumSamples() - s);
        float* ptr[2] {};
        for (int c = 0; c < in.getNumChannels(); ++c) ptr[c] = out.getWritePointer (c, s);
        juce::AudioBuffer<float> view (ptr, in.getNumChannels(), n);
        if (head) head->ppq = s * head->bpm / (60.0 * sr);
        watching = true;
        p.processBlock (view, midi);
        watching = false;
    }
    return out;
}

static float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int delay = 0)
{
    float d = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = delay; i < a.getNumSamples(); ++i) d = juce::jmax (d, std::abs (a.getSample (c, i) - b.getSample (c, i - delay)));
    return d;
}
static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 64.0f) return false;
    return true;
}
static float rms (const juce::AudioBuffer<float>& b, int from, int n, int ch = 0) { return b.getRMSLevel (ch, from, n); }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000; const int N = 48000;
    Head head;

    { // clean path, and latency reporting matches the real delay
        for (int os = 0; os < 4; ++os)
        {
            MorphixProcessor p; set (p, "oversampling", (float) os);
            prepare (p, sr, 512);
            auto in = noise (2, N);
            auto out = run (p, in, sr, 512);
            const int L = p.getLatencySamples();
            CHECK (maxDiff (out, in, L) < 1.0e-6f, "os=%d latency=%d diff=%g", os, L, maxDiff (out, in, L));

            // Drive at 0 dB with a tiny impulse: the wet peak should land at the reported latency.
            MorphixProcessor q; set (q, "oversampling", (float) os);
            set (q, "drv_on", 1); set (q, "drv_drive", 0); set (q, "drv_depth", 0); set (q, "drv_type", 2);
            prepare (q, sr, 512);
            juce::AudioBuffer<float> imp (2, 4096); imp.clear(); imp.setSample (0, 1000, 0.5f); imp.setSample (1, 1000, 0.5f);
            auto o = run (q, imp, sr, 512);
            int peak = 0; for (int i = 0; i < 4096; ++i) if (std::abs (o.getSample (0, i)) > std::abs (o.getSample (0, peak))) peak = i;
            CHECK (std::abs (peak - 1000 - q.getLatencySamples()) <= 1, "os=%d peak at %d, reported %d", os, peak - 1000, q.getLatencySamples());
            std::printf ("oversampling index %d: latency %d samples\n", os, q.getLatencySamples());
        }
    }

    // every module changes the audio, stays finite
    for (int m = 0; m < numModules; ++m)
    {
        MorphixProcessor p; set (p, "oversampling", 0); set (p, pid (m, "on"), 1);
        p.setPlayHead (&head); prepare (p, sr, 256);
        auto in = noise (2, N);
        for (int i = 0; i < N; ++i) in.setSample (1, i, in.getSample (1, i) * 0.4f);
        auto out = run (p, in, sr, 256, &head);
        CHECK (finite (out), "%s", moduleNames[m]);
        CHECK (maxDiff (out, in) > 0.02f, "%s did nothing: %g", moduleNames[m], maxDiff (out, in));
    }

    { // volume follows the curve (square gate: first half open, second half shut)
        MorphixProcessor p; set (p, "vol_on", 1); set (p, "vol_smooth", 0); set (p, "oversampling", 0);
        p.setShape (Volume, namedShape (2)); p.setPlayHead (&head); prepare (p, sr, 480);
        auto out = run (p, sine (sr, 1000, N), sr, 480, &head);
        const int beat = 24000;
        CHECK (rms (out, 2000, 8000) > 0.2f, "open %g", rms (out, 2000, 8000));
        CHECK (rms (out, beat / 2 + 100, beat / 2 - 200) < 0.001f, "shut %g", rms (out, beat / 2 + 100, beat / 2 - 200));
    }

    { // time warp: half-speed curve plays a 1 kHz tone an octave down
        MorphixProcessor p; set (p, "time_on", 1); set (p, "oversampling", 0);
        p.setShape (TimeWarp, namedShape (9)); p.setPlayHead (&head); prepare (p, sr, 512);
        auto out = run (p, sine (sr, 1000, 96000), sr, 512, &head);
        int crossings = 0; for (int i = 10001; i < 58000; ++i) if (out.getSample (0, i - 1) < 0 && out.getSample (0, i) >= 0) ++crossings;
        CHECK (std::abs (crossings - 500) <= 3, "crossings %d (expected 500)", crossings);
    }

    { // low-pass attenuates highs
        MorphixProcessor p; set (p, "flt_on", 1); set (p, "flt_depth", 0); set (p, "flt_cutoff", 200);
        prepare (p, sr, 512);
        auto out = run (p, sine (sr, 8000, N), sr, 512);
        CHECK (rms (out, 24000, 24000) < 0.01f, "8 kHz through 200 Hz LP: %g", rms (out, 24000, 24000));
    }

    { // pan hard left, width 0 = mono
        MorphixProcessor p; set (p, "pan_on", 1); p.setShape (Pan, namedShape (13)); prepare (p, sr, 512);
        auto out = run (p, sine (sr, 440, N), sr, 512);
        CHECK (rms (out, 24000, 24000, 1) < 1.0e-4f && rms (out, 24000, 24000, 0) > 0.25f, "pan");
        MorphixProcessor q; set (q, "wid_on", 1); set (q, "wid_depth", 0); set (q, "wid_base", 0); prepare (q, sr, 512);
        auto o = run (q, noise (2, N), sr, 512);
        float d = 0; for (int i = 24000; i < N; ++i) d = juce::jmax (d, std::abs (o.getSample (0, i) - o.getSample (1, i)));
        CHECK (d < 1.0e-5f, "width 0: %g", d);
    }

    { // band split with a neutral effect keeps level flat across frequency
        for (double f : { 50.0, 200.0, 700.0, 3000.0, 9000.0 })
        {
            MorphixProcessor p; set (p, "vol_on", 1); set (p, "vol_depth", 0); set (p, "vol_mid", 0);
            prepare (p, sr, 512);
            auto out = run (p, sine (sr, f, N), sr, 512);
            const float db = juce::Decibels::gainToDecibels (rms (out, 24000, 24000) / (0.3f / std::sqrt (2.0f)));
            CHECK (std::abs (db) < 0.1f, "%g Hz: %g dB", f, db);
        }
        // and only the selected band is affected
        MorphixProcessor p; set (p, "vol_on", 1); set (p, "vol_mid", 0); set (p, "vol_hi", 0); p.setShape (Volume, namedShape (13));
        prepare (p, sr, 512);
        auto lo = run (p, sine (sr, 40, N), sr, 512);
        CHECK (rms (lo, 24000, 24000) < 0.01f, "low band muted: %g", rms (lo, 24000, 24000));
        p.reset();
        auto hi = run (p, sine (sr, 9000, N), sr, 512);
        CHECK (rms (hi, 24000, 24000) > 0.2f, "high band kept: %g", rms (hi, 24000, 24000));
    }

    { // global mix 0 returns the dry signal, even with effects and band splits on
        MorphixProcessor p; set (p, "drv_on", 1); set (p, "mix", 0); set (p, "oversampling", 2);
        prepare (p, sr, 333);
        auto in = noise (2, N); auto out = run (p, in, sr, 333);
        CHECK (maxDiff (out, in, p.getLatencySamples()) < 1.0e-5f, "mix=0 diff %g", maxDiff (out, in, p.getLatencySamples()));
        set (p, "mix", 1); set (p, "bypass", 1); p.prepareToPlay (sr, 333);
        out = run (p, in, sr, 333);
        CHECK (maxDiff (out, in, p.getLatencySamples()) < 1.0e-5f, "bypass diff %g", maxDiff (out, in, p.getLatencySamples()));
    }

    { // audio trigger counts hits
        MorphixProcessor p; prepare (p, sr, 512);
        juce::AudioBuffer<float> hits (2, N * 2); hits.clear();
        for (int h = 0; h < 4; ++h)
            for (int i = 0; i < 4000; ++i)
                for (int c = 0; c < 2; ++c) hits.setSample (c, 5000 + h * 20000 + i, 0.8f * std::exp (-i / 800.0f) * (float) std::sin (i * 0.02));
        run (p, hits, sr, 512);
        CHECK (p.meters().triggers.load() == 4, "triggers %d", p.meters().triggers.load());
    }

    { // MIDI note restarts a one-shot curve at the right sample
        MorphixProcessor p; set (p, "vol_on", 1); set (p, "vol_trig", 2); set (p, "vol_smooth", 0);
        p.setShape (Volume, namedShape (4)); // ramp down: silent at rest, loud on a note
        prepare (p, sr, 4096);
        auto b = sine (sr, 1000, 4096);
        juce::MidiBuffer midi; midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 2048);
        p.processBlock (b, midi);
        CHECK (rms (b, 500, 1400) < 0.001f, "before note %g", rms (b, 500, 1400));
        CHECK (rms (b, 2100, 1000) > 0.15f, "after note %g", rms (b, 2100, 1000));
    }

    { // sidechain feeds the trigger detector, and is not mixed into the output
        MorphixProcessor p; set (p, "trig_sidechain", 1);
        auto layout = p.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        CHECK (p.setBusesLayout (layout), "sidechain layout");
        p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (4, 512); juce::MidiBuffer midi;
        for (int k = 0; k < 40; ++k)
        {
            b.clear();
            if (k == 10 || k == 30) for (int i = 0; i < 200; ++i) { b.setSample (2, i, 0.8f); b.setSample (3, i, 0.8f); }
            watching = true; p.processBlock (b, midi); watching = false;
            CHECK (b.getMagnitude (0, 0, 512) < 1.0e-6f, "sidechain leaked");
        }
        CHECK (p.meters().triggers.load() == 2, "sidechain triggers %d", p.meters().triggers.load());
    }

    { // curve editor mouse handling: add, drag, delete
        MorphixProcessor p; ui::LfoEditor ed (p); ed.setSize (820, 420); ed.setModule (Volume);
        p.setShape (Volume, namedShape (0)); ed.refresh();
        auto event = [&] (juce::Point<float> at, juce::Point<float> down, int clicks)
        {
            const auto now = juce::Time::getCurrentTime();
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
                                     0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &ed, &ed, now, down, now, clicks, at != down);
        };
        const juce::Point<float> a (410, 210), b (410, 310); // middle of the plot, then lower
        ed.mouseDown (event (a, a, 1));
        CHECK (p.getShape (Volume).points.size() == 3, "add point");
        ed.mouseDrag (event (b, a, 1)); ed.mouseUp (event (b, a, 1));
        CHECK (std::abs (p.getShape (Volume).points[1].y - 0.25f) < 0.01f, "drag: y=%g", p.getShape (Volume).points[1].y);
        ed.mouseDoubleClick (event (b, b, 2));
        CHECK (p.getShape (Volume).points.size() == 2, "delete point");
    }

    { // state round trip, A/B, undo, presets
        MorphixProcessor a; set (a, "flt_on", 1); set (a, "flt_cutoff", 1234); a.setShape (Filter, namedShape (6)); a.moveModule (0, 1);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        MorphixProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (a.capture() == b.capture(), "state round trip");
        b.setStateInformation ("garbage", 7);
        CHECK (a.capture() == b.capture(), "garbage state ignored");

        MorphixProcessor u; const auto before = u.capture();
        u.loadPreset (u.presets.indexOf ("Acid Sweep")); const auto after = u.capture();
        CHECK (! (before == after), "preset changes state");
        u.undo(); CHECK (u.capture() == before, "undo");
        u.redo(); CHECK (u.capture() == after, "redo");
        u.switchAB(); CHECK (u.capture() == before, "B slot"); u.switchAB(); CHECK (u.capture() == after, "A slot");

        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("morphix_test", "");
        PresetManager pm (dir);
        CHECK (pm.save ("My Sound", "Bass", "desc", after).wasOk(), "save");
        PresetManager again (dir);
        const int i = again.indexOf ("My Sound");
        CHECK (i >= 0 && again.all()[(size_t) i].state == after, "user preset reload");
        CHECK (pm.save ("Init", "Bass", "", after).failed(), "factory names are protected");
        dir.deleteRecursively();
    }

    { // stress: rates, block sizes, mono/stereo, random parameters, hostile input
        juce::Random r (99);
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (int ch : { 1, 2 })
                for (int block : { 1, 17, 64, 1024, 4096 })
                {
                    MorphixProcessor p; p.setPlayHead (&head); prepare (p, rate, block, ch);
                    for (int round = 0; round < 6; ++round)
                    {
                        for (auto* param : p.getParameters()) param->setValueNotifyingHost (r.nextFloat());
                        set (p, "output", 0); // user gain is not part of the stability bound
                        auto in = noise (ch, block == 1 ? 600 : 8192, round == 4 ? 4.0f : 0.5f);
                        if (round == 5) { in.setSample (0, 10, std::numeric_limits<float>::quiet_NaN()); in.setSample (0, 11, std::numeric_limits<float>::infinity()); }
                        for (int m = 0; m < 3; ++m) p.moveModule (r.nextInt (numModules - 1), 1);
                        auto out = run (p, in, rate, block, &head);
                        CHECK (finite (out), "rate %g ch %d block %d round %d", rate, ch, block, round);
                    }
                }
    }

    CHECK (allocations.load() == 0, "heap allocations inside processBlock: %d", allocations.load());

    { // CPU: everything on, 48 kHz, 4x oversampling
        MorphixProcessor p; p.setPlayHead (&head);
        for (int m = 0; m < numModules; ++m) set (p, pid (m, "on"), 1);
        set (p, "vol_lo", 0); set (p, "drv_hi", 0);
        prepare (p, sr, 256);
        auto in = noise (2, 48000 * 10);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        run (p, in, sr, 256, &head);
        std::printf ("all modules on: %.1f%% of one core\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 100.0);
    }
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

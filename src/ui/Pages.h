#pragma once
#include "Controls.h"
#include "LfoEditor.h"

namespace morphix::ui {

struct Page : juce::Component
{
    virtual void tick() {}
};

// ---------------------------------------------------------------- module controls
class ModulePanel : public juce::Component
{
public:
    ModulePanel (MorphixProcessor& p, int m) : proc (p), module (m)
    {
        auto& s = p.apvts;
        const auto c = moduleColours[m];
        sync = std::make_unique<Toggle> (s, pid (m, "sync"), "TEMPO SYNC", "Lock the rate to the host tempo, or run freely in Hz.", c);
        rate = std::make_unique<Choice> (s, pid (m, "div"), "Rate", "Length of one curve cycle in musical time.");
        trig = std::make_unique<Choice> (s, pid (m, "trig"), "Trigger", "Sync: follows the song. Audio / MIDI: restart one cycle on each hit or note.");
        addAndMakeVisible (*sync); addAndMakeVisible (*rate); addAndMakeVisible (*trig);
        add (hz, pid (m, "hz"), "Free rate", "Curve speed when tempo sync is off.");

        static const char* depthName[] { "Depth", "Sweep", "Depth", "Mod depth", "Pan depth", "Mod depth" };
        add (knobs, pid (m, "depth"), depthName[m], "How strongly the curve drives this effect.");
        if (m == Filter)
        {
            type = std::make_unique<Choice> (s, "flt_type", "Filter type", "Response of the filter.");
            add (knobs, "flt_cutoff", "Cutoff", "Base frequency before modulation.");
            add (knobs, "flt_reso", "Resonance", "Peak at the cutoff (feedback amount in Comb mode).");
            add (knobs, "flt_sat", "Saturate", "Drive into the filter.");
        }
        if (m == Drive)
        {
            type = std::make_unique<Choice> (s, "drv_type", "Character", "Waveshaping curve.");
            add (knobs, "drv_drive", "Drive", "Input gain into the shaper.");
            add (knobs, "drv_tone", "Tone", "Low-pass after distortion.");
            add (knobs, "drv_trim", "Output", "Level after distortion.");
        }
        if (m == Width)
        {
            add (knobs, "wid_base", "Width", "0% mono, 100% unchanged, 200% extra wide. Stereo tracks only.");
            add (knobs, "wid_mono", "Mono bass", "Removes side signal below this frequency. 0 = off.");
        }
        if (type) addAndMakeVisible (*type);
        add (knobs, pid (m, "phase"), "Phase", "Offsets the curve (Sync trigger only).");
        if (m != TimeWarp) add (knobs, pid (m, "smooth"), "Smooth", "Softens steps in the curve to avoid clicks.");
        add (knobs, pid (m, "mix"), "Mix", "Dry/wet for this module.");

        static const char* bandIds[] { "lo", "mid", "hi" };
        static const char* bandNames[] { "LOW", "MID", "HIGH" };
        for (int b = 0; b < 3; ++b)
        {
            bands[b] = std::make_unique<Toggle> (s, pid (m, bandIds[b]), bandNames[b], "Apply this effect to the selected frequency bands.", c);
            addAndMakeVisible (*bands[b]);
        }
        add (xover, "xover_lo", "Low X-over", "Low/mid split, shared by all modules.");
        add (xover, "xover_hi", "High X-over", "Mid/high split, shared by all modules.");
    }

    void tick()
    {
        const bool synced = sync->getToggleState();
        rate->setEnabled (synced);
        hz[0]->setEnabled (! synced);
    }

    void paint (juce::Graphics& g) override
    {
        card (g, getLocalBounds().toFloat());
        g.setColour (col::dim); g.setFont (font (10.5f, true));
        g.drawText ("BANDS", bands[0]->getX(), bands[0]->getY() - 17, 120, 14, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto top = r.removeFromTop (48);
        sync->setBounds (top.removeFromLeft (108).withTrimmedTop (16).withHeight (26));
        top.removeFromLeft (10);
        rate->setBounds (top.removeFromLeft (100)); top.removeFromLeft (10);
        trig->setBounds (top.removeFromLeft (100)); top.removeFromLeft (10);
        if (type) type->setBounds (top.removeFromLeft (130));

        auto right = top.removeFromRight (200);
        for (int b = 0; b < 3; ++b) bands[b]->setBounds (right.removeFromLeft (64).withTrimmedTop (16).withHeight (26).reduced (2, 0));

        r.removeFromTop (6);
        auto x = r.removeFromRight (170);
        for (auto& k : xover) k->setBounds (x.removeFromLeft (85));
        const int w = juce::jmin (86, r.getWidth() / (int) (knobs.size() + 1));
        hz[0]->setBounds (r.removeFromLeft (w));
        for (auto& k : knobs) k->setBounds (r.removeFromLeft (w));
    }

private:
    void add (std::vector<std::unique_ptr<Knob>>& list, const juce::String& id, const juce::String& name, const juce::String& tip)
    {
        list.push_back (std::make_unique<Knob> (proc.apvts, id, name, moduleColours[module], tip));
        addAndMakeVisible (*list.back());
    }
    MorphixProcessor& proc;
    int module;
    std::unique_ptr<Toggle> sync, bands[3];
    std::unique_ptr<Choice> rate, trig, type;
    std::vector<std::unique_ptr<Knob>> hz, knobs, xover;
};

// ---------------------------------------------------------------- chain tile
class Tile : public juce::Component, public juce::SettableTooltipClient
{
public:
    Tile (MorphixProcessor& p) : proc (p)
    {
        setTooltip ("Click to edit. Use the arrows to change processing order.");
        for (auto* b : { &left, &right, &power }) addAndMakeVisible (*b);
        left.onClick = [this] { proc.moveModule (slot, -1); };
        right.onClick = [this] { proc.moveModule (slot, 1); };
        power.onClick = [this]
        {
            auto* param = proc.apvts.getParameter (pid (module, "on"));
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
            param->endChangeGesture();
        };
    }
    void set (int newSlot, int m, bool sel)
    {
        slot = newSlot; module = m; selected = sel;
        const bool on = proc.apvts.getRawParameterValue (pid (m, "on"))->load() > 0.5f;
        power.setButtonText (on ? "ON" : "OFF");
        power.setColour (juce::TextButton::buttonColourId, on ? moduleColours[m].withAlpha (0.5f) : col::bg);
        left.setEnabled (slot > 0); right.setEnabled (slot < numModules - 1);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        card (g, r);
        const auto c = moduleColours[module];
        if (selected)
        {
            juce::Path p; p.addRoundedRectangle (r.reduced (1.5f), 7);
            glowStroke (g, p, c, 1.3f);
        }
        g.setColour (c); g.fillRoundedRectangle (10, 9, 22, 3, 1.5f);
        g.setColour (col::text); g.setFont (font (13.0f, true));
        g.drawText (moduleNames[module], 10, 15, getWidth() - 14, 18, juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8).removeFromBottom (20);
        power.setBounds (r.removeFromLeft (44));
        right.setBounds (r.removeFromRight (24)); r.removeFromRight (4);
        left.setBounds (r.removeFromRight (24));
    }
    void mouseDown (const juce::MouseEvent&) override { if (onSelect) onSelect (module); }
    std::function<void (int)> onSelect;
private:
    MorphixProcessor& proc;
    int slot = 0, module = 0; bool selected = false;
    juce::TextButton left { "<" }, right { ">" }, power { "OFF" };
};

// ---------------------------------------------------------------- effects page
class EffectsPage : public Page
{
public:
    EffectsPage (MorphixProcessor& p) : proc (p), lfo (p)
    {
        for (int i = 0; i < numModules; ++i)
        {
            tiles[i] = std::make_unique<Tile> (p);
            tiles[i]->onSelect = [this] (int m) { select (m); };
            addAndMakeVisible (*tiles[i]);
            panels[i] = std::make_unique<ModulePanel> (p, i);
            addChildComponent (*panels[i]);
        }
        addAndMakeVisible (lfo);
        for (auto* b : { &presets, &grid, &random, &reverse, &invert, &duplicate, &reset }) addAndMakeVisible (*b);
        presets.setTooltip ("Load a starting curve."); grid.setTooltip ("Grid divisions.");
        duplicate.setTooltip ("Repeat the pattern twice within the cycle.");
        presets.onClick = [this]
        {
            juce::PopupMenu m;
            m.setLookAndFeel (&getLookAndFeel());
            for (int i = 0; i < shapeNames().size(); ++i) m.addItem (i + 1, shapeNames()[i]);
            // Declared here, not in the lambda capture: MSVC resolves `this` wrongly there.
            const juce::Component::SafePointer<EffectsPage> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presets),
                             [safe] (int r)
                             { if (safe != nullptr && r > 0) safe->lfo.edit ([r] (Shape& s) { s = namedShape (r - 1); }); });
        };
        grid.onClick = [this]
        {
            lfo.gridX = lfo.gridX >= 32 ? 4 : lfo.gridX * 2;
            grid.setButtonText ("GRID " + juce::String (lfo.gridX));
            lfo.repaint();
        };
        random.onClick = [this]
        {
            const int steps = lfo.gridX;
            lfo.edit ([steps] (Shape& s)
            {
                juce::Random r; s.points.clear();
                for (int i = 0; i < steps; ++i)
                {
                    const float y = r.nextInt (9) / 8.0f;
                    s.points.push_back ({ (float) i / steps, y, 0 });
                    s.points.push_back ({ (float) (i + 1) / steps, r.nextBool() ? y : r.nextInt (9) / 8.0f, 0 });
                }
            });
        };
        reverse.onClick = [this]
        {
            lfo.edit ([] (Shape& s)
            {
                const auto old = s.points; s.points.clear();
                for (size_t i = old.size(); i-- > 0;)
                    s.points.push_back ({ 1.0f - old[i].x, old[i].y, i > 0 ? -old[i - 1].curve : 0.0f });
            });
        };
        invert.onClick = [this] { lfo.edit ([] (Shape& s) { for (auto& p : s.points) { p.y = 1 - p.y; } }); };
        duplicate.onClick = [this]
        {
            lfo.edit ([] (Shape& s)
            {
                if (s.points.size() > 128) return;
                const auto old = s.points; s.points.clear();
                for (int k = 0; k < 2; ++k) for (auto p : old) s.points.push_back ({ (p.x + k) * 0.5f, p.y, p.curve });
            });
        };
        reset.onClick = [this] { const int m = lfo.getModule(); lfo.edit ([m] (Shape& s) { s = defaultShape (m); }); };
        select (0);
    }

    void select (int m)
    {
        selected = m;
        lfo.setModule (m);
        for (int i = 0; i < numModules; ++i) panels[i]->setVisible (i == m);
        tick(); repaint();
    }

    void tick() override
    {
        int order[numModules];
        proc.getOrder (order);
        for (int i = 0; i < numModules; ++i) tiles[i]->set (i, order[i], order[i] == selected);
        panels[selected]->tick();
        lfo.refresh();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim); g.setFont (font (10.5f, true));
        g.drawText ("SIGNAL FLOW   IN  >  OUT", 2, 0, 300, 14, juce::Justification::centredLeft);
        g.setColour (moduleColours[selected]); g.setFont (font (13.0f, true));
        static const char* what[] { "curve = gain", "curve = filter sweep", "curve = how far back in time to play",
                                    "curve = drive amount", "curve = pan position (centre = middle)", "curve = width (centre = base)" };
        g.drawText (juce::String (moduleNames[selected]).toUpperCase() + "  -  " + what[selected],
                    2, 90, 500, 24, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (16);
        auto row = r.removeFromTop (68);
        const int w = row.getWidth() / numModules;
        for (auto& t : tiles) t->setBounds (row.removeFromLeft (w).reduced (3, 0));
        r.removeFromTop (6);
        auto bar = r.removeFromTop (24);
        for (auto* b : { &reset, &duplicate, &invert, &reverse, &random, &grid, &presets })
        { b->setBounds (bar.removeFromRight (b == &duplicate ? 70 : 76)); bar.removeFromRight (4); }
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (160);
        for (auto& p : panels) p->setBounds (bottom);
        r.removeFromBottom (8);
        lfo.setBounds (r);
    }

private:
    MorphixProcessor& proc;
    int selected = 0;
    std::unique_ptr<Tile> tiles[numModules];
    std::unique_ptr<ModulePanel> panels[numModules];
    LfoEditor lfo;
    juce::TextButton presets { "SHAPES" }, grid { "GRID 16" }, random { "RANDOM" }, reverse { "REVERSE" },
                     invert { "INVERT" }, duplicate { "x2" }, reset { "RESET" };
};

// ---------------------------------------------------------------- modulation page
class ModulationPage : public Page
{
public:
    ModulationPage (MorphixProcessor& p) : proc (p),
        sens (p.apvts, "trig_sens", "Sensitivity", col::violet, "Higher detects quieter, softer hits."),
        retrig (p.apvts, "trig_retrig", "Retrigger", col::violet, "Minimum time between triggers."),
        mode (p.apvts, "trig_mode", "Detector", "Drum: sharp percussive hits. General: softer onsets."),
        side (p.apvts, "trig_sidechain", "USE SIDECHAIN", "Detect from the sidechain input. Route one to the plugin in your DAW.", col::violet)
    {
        addAndMakeVisible (sens); addAndMakeVisible (retrig); addAndMakeVisible (mode); addAndMakeVisible (side);
    }
    void tick() override
    {
        const int t = proc.meters().triggers.load();
        if (t != seen) { seen = t; flash = 1.0f; } else flash *= 0.82f;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto w = (getWidth() - 16) / 3;
        for (int m = 0; m < numModules; ++m)
        {
            juce::Rectangle<float> r ((float) ((m % 3) * (w + 8)), (float) ((m / 3) * 178), (float) w, 170);
            card (g, r);
            const bool on = proc.apvts.getRawParameterValue (pid (m, "on"))->load() > 0.5f;
            const auto c = moduleColours[m].withAlpha (on ? 1.0f : 0.35f);
            g.setColour (col::text); g.setFont (font (13.0f, true));
            g.drawText (juce::String ("LFO ") + juce::String (m + 1) + "  >  " + moduleNames[m], r.reduced (12, 8).removeFromTop (18), juce::Justification::centredLeft);
            auto plot = r.reduced (12).withTrimmedTop (26).withTrimmedBottom (20);
            const auto shape = proc.getShape (m);
            juce::Path path;
            for (int i = 0; i <= 200; ++i)
            {
                const float x = i / 200.0f, px = plot.getX() + x * plot.getWidth(), py = plot.getBottom() - shape.valueAt (x) * plot.getHeight();
                if (i == 0) path.startNewSubPath (px, py); else path.lineTo (px, py);
            }
            glowStroke (g, path, c, 1.6f);
            if (on)
            {
                const float ph = proc.meters().lfoPhase[m].load(), v = proc.meters().lfoValue[m].load();
                g.setColour (juce::Colours::white);
                g.fillEllipse (plot.getX() + ph * plot.getWidth() - 3.5f, plot.getBottom() - v * plot.getHeight() - 3.5f, 7, 7);
            }
            static const char* mode_[] { "Sync", "Audio", "MIDI" };
            const int tm = juce::roundToInt (proc.apvts.getRawParameterValue (pid (m, "trig"))->load());
            g.setColour (col::dim); g.setFont (font (11.0f));
            g.drawText (juce::String (on ? "Active" : "Module off") + "  |  trigger: " + mode_[juce::jlimit (0, 2, tm)],
                        r.reduced (12, 6).removeFromBottom (16), juce::Justification::centredLeft);
        }
        auto t = juce::Rectangle<float> (0, 364, (float) getWidth(), (float) getHeight() - 364);
        card (g, t);
        g.setColour (col::text); g.setFont (font (13.0f, true));
        g.drawText ("AUDIO TRIGGER", 14, 374, 200, 18, juce::Justification::centredLeft);
        g.setColour (col::violet.withAlpha (0.2f + 0.8f * flash));
        g.fillEllipse (130, 377, 12, 12);
        g.setColour (col::dim); g.setFont (font (11.5f));
        g.drawFittedText ("Set a module's Trigger to Audio to restart its curve on each detected hit.\n"
                          "Not yet implemented: envelope follower, step sequencer, random, macro and motion sources, modulation matrix.",
                          450, 396, getWidth() - 470, 60, juce::Justification::centredLeft, 4);
    }
    void resized() override
    {
        mode.setBounds (14, 402, 110, 46);
        sens.setBounds (140, 396, 86, 80);
        retrig.setBounds (232, 396, 86, 80);
        side.setBounds (326, 418, 112, 26);
    }
private:
    MorphixProcessor& proc;
    Knob sens, retrig; Choice mode; Toggle side;
    int seen = 0; float flash = 0;
};

// ---------------------------------------------------------------- analysis
class Spectrum
{
public:
    static constexpr int order = 11, size = 1 << order;
    std::array<float, size> history {};
    std::array<float, size / 2> mags {};
    Spectrum() { mags.fill (-90.0f); }

    void pull (Meters& m)
    {
        int s1, n1, s2, n2;
        const int ready = m.fifo.getNumReady();
        m.fifo.prepareToRead (ready, s1, n1, s2, n2);
        auto push = [&] (int start, int count)
        {
            for (int i = 0; i < count; ++i) { history[(size_t) pos] = m.ring[start + i]; pos = (pos + 1) % size; }
        };
        push (s1, n1); push (s2, n2);
        m.fifo.finishedRead (n1 + n2);

        std::array<float, size * 2> d {};
        for (int i = 0; i < size; ++i) d[(size_t) i] = history[(size_t) ((pos + i) % size)];
        window.multiplyWithWindowingTable (d.data(), size);
        fft.performFrequencyOnlyForwardTransform (d.data());
        for (int i = 0; i < size / 2; ++i)
        {
            const float db = juce::Decibels::gainToDecibels (d[(size_t) i] / (size * 0.25f), -90.0f);
            mags[(size_t) i] = juce::jmax (db, mags[(size_t) i] - 3.0f);
        }
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> r, double sr, Colour c) const
    {
        juce::Path p;
        const double maxF = juce::jmin (20000.0, sr * 0.5);
        for (int x = 0; x <= (int) r.getWidth(); x += 2)
        {
            const double f = 20.0 * std::pow (maxF / 20.0, x / (double) r.getWidth());
            const double bin = juce::jlimit (0.0, size / 2 - 2.0, f * size / sr);
            const int i = (int) bin;
            const float db = mags[(size_t) i] + (mags[(size_t) i + 1] - mags[(size_t) i]) * (float) (bin - i);
            const float y = juce::jmap (juce::jlimit (-90.0f, 0.0f, db), -90.0f, 0.0f, r.getBottom(), r.getY());
            if (x == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + x, y);
        }
        auto fill = p;
        fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();
        g.setColour (c.withAlpha (0.14f)); g.fillPath (fill);
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.2f));
    }
private:
    int pos = 0;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { size, juce::dsp::WindowingFunction<float>::hann };
};

class AnalysisPage : public Page
{
public:
    AnalysisPage (MorphixProcessor& p, Spectrum& s) : proc (p), spec (s) {}
    void tick() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto top = r.removeFromTop (r.getHeight() * 0.6f);
        card (g, top); card (g, r.withTrimmedTop (8));
        const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0;
        auto a = top.reduced (16).withTrimmedTop (18);
        g.setFont (font (10.0f)); 
        for (float f : { 50.0f, 100.0f, 500.0f, 1000.0f, 5000.0f, 10000.0f })
        {
            const float x = a.getX() + a.getWidth() * std::log (f / 20.0f) / std::log ((float) juce::jmin (20000.0, sr * 0.5) / 20.0f);
            g.setColour (col::line); g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
            g.setColour (col::dim); g.drawText (f >= 1000 ? juce::String (f / 1000) + "k" : juce::String (f), (int) x + 3, (int) a.getY(), 40, 12, juce::Justification::left);
        }
        spec.draw (g, a, sr, col::cyan);

        auto b = r.withTrimmedTop (8).reduced (16).withTrimmedTop (18);
        juce::Path wave;
        const int n = Spectrum::size;
        for (int i = 0; i < n; i += 2)
        {
            const float x = b.getX() + b.getWidth() * i / (n - 1);
            const float v = juce::jlimit (-1.0f, 1.0f, spec.history[(size_t) i]);
            const float y = b.getCentreY() - v * b.getHeight() * 0.5f;
            if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
        }
        g.setColour (col::violet); g.strokePath (wave, juce::PathStrokeType (1.0f));
        g.setColour (col::text); g.setFont (font (13.0f, true));
        g.drawText ("OUTPUT SPECTRUM", 16, 10, 200, 16, juce::Justification::left);
        g.drawText ("OUTPUT WAVEFORM", 16, (int) top.getHeight() + 18, 200, 16, juce::Justification::left);
        g.setColour (col::dim); g.setFont (font (11.0f));
        g.drawText ("Loudness (LUFS) metering: not yet implemented", getLocalBounds().reduced (16, 10), juce::Justification::topRight);
    }
private:
    MorphixProcessor& proc;
    Spectrum& spec;
};

// ---------------------------------------------------------------- not implemented
class PlannedPage : public Page
{
public:
    PlannedPage (juce::String t, juce::String ph, juce::String d) : title (t), phase (ph), desc (d) {}
    void paint (juce::Graphics& g) override
    {
        card (g, getLocalBounds().toFloat());
        auto r = getLocalBounds().withSizeKeepingCentre (520, 200);
        g.setColour (col::text); g.setFont (font (26.0f, true)); g.drawText (title, r.removeFromTop (36), juce::Justification::centred);
        g.setColour (col::orange); g.setFont (font (12.0f, true));
        g.drawText ("NOT YET IMPLEMENTED  -  " + phase, r.removeFromTop (30), juce::Justification::centred);
        g.setColour (col::dim); g.setFont (font (14.0f)); g.drawFittedText (desc, r, juce::Justification::centredTop, 4);
    }
private:
    juce::String title, phase, desc;
};
} // namespace morphix::ui

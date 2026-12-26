#include "Engine.h"

namespace morphix {

void Engine::prepare (double sampleRate, int numChannels, const EngineParams& p)
{
    sr = sampleRate;
    nc = juce::jlimit (1, 2, numChannels);
    const juce::dsp::ProcessSpec spec { sr, chunkSize, (juce::uint32) nc };

    filter.prepare (sr); time.prepare (sr); drive.prepare (sr, nc); width.prepare (sr);
    detector.prepare (sr);
    for (int m = 0; m < numModules; ++m)
    {
        lfos[m].prepare (sr);
        bands[m].prepare (spec); dryBands[m].prepare (spec);
        const auto& mp = p.mod[m];
        mixSm[m].prepare (sr, 4, mp.on ? mp.mix : 0.0f);
        const bool split = ! (mp.band[0] && mp.band[1] && mp.band[2]);
        splitSm[m].prepare (sr, 4, split ? 1.0f : 0.0f);
        for (int b = 0; b < 3; ++b) bandSm[m][b].prepare (sr, 4, mp.band[b] ? 1.0f : 0.0f);
    }
    globalMix.prepare (sr, 10, p.mix);
    outGain.prepare (sr, 10, juce::Decibels::decibelsToGain (p.outputDb));
    bypassSm.prepare (sr, 4, p.bypass ? 1.0f : 0.0f);
    for (auto* d : { &dryDelay, &bypassDelay, &driveDry, &driveRest }) d->prepare (spec);
    for (auto* b : { &work, &dry, &raw, &sel, &rest }) b->setSize (nc, chunkSize);
    latency = -1;
    reset();
}

void Engine::reset()
{
    filter.reset(); time.reset(); drive.reset(); width.reset(); detector.reset();
    for (int m = 0; m < numModules; ++m) { lfos[m].reset(); bands[m].reset(); dryBands[m].reset(); wasActive[m] = false; }
    for (auto* d : { &dryDelay, &bypassDelay, &driveDry, &driveRest }) d->reset();
}

void Engine::delayChannels (Delay& line, juce::AudioBuffer<float>& b, int n)
{
    for (int c = 0; c < nc; ++c)
    {
        auto* d = b.getWritePointer (c);
        for (int i = 0; i < n; ++i) { line.pushSample (c, d[i]); d[i] = line.popSample (c); }
    }
}

void Engine::processModule (int id, int n, const EngineParams& p, const Transport& t)
{
    const auto& mp = p.mod[id];
    const float mixTarget = mp.on ? mp.mix : 0.0f;
    const bool active = mixTarget > 0.0f || mixSm[id].z > 0.0f;
    const bool isSplit = ! (mp.band[0] && mp.band[1] && mp.band[2]);
    const bool splitting = active && (isSplit || splitSm[id].z > 0.0f);

    if (active && ! wasActive[id])
    {
        bands[id].reset(); dryBands[id].reset();
        if (id == Filter) filter.reset();
        if (id == Drive) drive.reset();
        if (id == Width) width.reset();
    }
    wasActive[id] = active;

    // sel = signal the effect processes, rest = bands left untouched.
    for (int i = 0; i < n; ++i)
    {
        float g[3] {}, b = 0;
        if (splitting)
        {
            b = splitSm[id].next (isSplit ? 1.0f : 0.0f);
            for (int k = 0; k < 3; ++k) g[k] = bandSm[id][k].next (mp.band[k] ? 1.0f : 0.0f);
        }
        for (int c = 0; c < nc; ++c)
        {
            const float x = work.getSample (c, i);
            float s = x, r = 0;
            if (splitting)
            {
                float bd[3];
                bands[id].split (c, x, bd);
                s = x + b * (g[0] * bd[0] + g[1] * bd[1] + g[2] * bd[2] - x);
                r = b * ((1 - g[0]) * bd[0] + (1 - g[1]) * bd[1] + (1 - g[2]) * bd[2]);

                // Give the global dry path the same all-pass phase so Mix doesn't comb-filter.
                float dd[3];
                const float y = dry.getSample (c, i);
                dryBands[id].split (c, y, dd);
                dry.setSample (c, i, y + b * (dd[0] + dd[1] + dd[2] - y));
            }
            sel.setSample (c, i, s);
            rest.setSample (c, i, r);
        }
    }
    if (! active) { splitSm[id].z = isSplit ? 1.0f : 0.0f; for (int k = 0; k < 3; ++k) bandSm[id][k].z = mp.band[k] ? 1.0f : 0.0f; }

    for (int c = 0; c < nc; ++c) work.copyFrom (c, 0, sel, c, 0, n);
    float* const* io = work.getArrayOfWritePointers();
    const float* m = mod[id];

    switch (id)
    {
        case Volume:   if (active) volume.process (io, nc, n, m, mp.depth); break;
        case Filter:   if (active) filter.process (io, nc, n, m, p); break;
        case TimeWarp:
        {
            const double cycle = mp.sync ? divisionBeats (mp.division) * 60.0 / t.bpm * sr : sr / mp.hz;
            time.process (io, nc, n, m, cycle, mp.depth, active);
            break;
        }
        case Drive:
            if (active) drive.process (io, nc, n, m, p);
            delayChannels (driveDry, sel, n);   // align the unprocessed paths with the oversampler
            delayChannels (driveRest, rest, n);
            break;
        case Pan:      if (active) pan.process (io, nc, n, m, mp.depth); break;
        case Width:    if (active) width.process (io, nc, n, m, p); break;
        default: break;
    }

    for (int i = 0; i < n; ++i)
    {
        const float mix = mixSm[id].next (mixTarget);
        for (int c = 0; c < nc; ++c)
        {
            const float d = sel.getSample (c, i);
            work.setSample (c, i, rest.getSample (c, i) + d + mix * (work.getSample (c, i) - d));
        }
    }
}

void Engine::process (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* side,
                      const int* midi, int numMidi, const EngineParams& p, const Transport& t,
                      const ShapeTable (&tables)[numModules])
{
    const int total = main.getNumSamples();
    const int newLatency = drive.latency (p.oversampling);
    if (newLatency != latency || drive.factorIndex != p.oversampling)
    {
        latency = newLatency;
        drive.factorIndex = p.oversampling;
        drive.reset();
        for (auto* d : { &dryDelay, &bypassDelay, &driveDry, &driveRest }) { d->reset(); d->setDelay ((float) latency); }
    }
    const float nyquistLimit = (float) (sr * 0.45);
    const float lo = juce::jlimit (30.0f, nyquistLimit * 0.5f, p.xoverLow);
    const float hi = juce::jlimit (lo * 1.5f, nyquistLimit, p.xoverHigh);
    for (int m = 0; m < numModules; ++m) { bands[m].set (lo, hi); dryBands[m].set (lo, hi); }

    float peakIn[2] {}, peakOut[2] {};
    double sumLR = 0, sumLL = 0, sumRR = 0;

    for (int start = 0; start < total; start += chunkSize)
    {
        const int n = juce::jmin (chunkSize, total - start);
        for (int c = 0; c < nc; ++c)
        {
            auto* dst = work.getWritePointer (c);
            const auto* src = main.getReadPointer (c, start);
            for (int i = 0; i < n; ++i)
            {
                dst[i] = std::isfinite (src[i]) ? juce::jlimit (-32.0f, 32.0f, src[i]) : 0.0f;
                peakIn[c] = juce::jmax (peakIn[c], std::abs (dst[i]));
            }
            dry.copyFrom (c, 0, work, c, 0, n);
            raw.copyFrom (c, 0, work, c, 0, n);
        }

        std::fill (std::begin (midiTrig), std::end (midiTrig), false);
        for (int e = 0; e < numMidi; ++e)
            if (midi[e] >= start && midi[e] < start + n) midiTrig[midi[e] - start] = true;

        const bool useSide = p.sidechain && side != nullptr && side->getNumChannels() > 0;
        for (int i = 0; i < n; ++i)
        {
            float x = 0;
            if (useSide) { for (int c = 0; c < side->getNumChannels(); ++c) x += side->getSample (c, start + i); x /= (float) side->getNumChannels(); }
            else if (! p.sidechain) { for (int c = 0; c < nc; ++c) x += work.getSample (c, i); x /= (float) nc; }
            audioTrig[i] = detector.process (std::isfinite (x) ? x : 0.0f, p.sensitivity, p.retriggerMs, p.detector);
            if (audioTrig[i]) meters.triggers.fetch_add (1);
        }

        for (int m = 0; m < numModules; ++m)
        {
            const bool* trig = p.mod[m].trigger == TrigMode::midi ? midiTrig : audioTrig;
            lfos[m].render (tables[m], p.mod[m], t, start, trig, mod[m], n, m != TimeWarp);
            meters.lfoPhase[m].store (lfos[m].currentPhase());
            meters.lfoValue[m].store (mod[m][n - 1]);
        }

        for (int slot = 0; slot < numModules; ++slot)
            processModule (juce::jlimit (0, (int) numModules - 1, p.order[slot]), n, p, t);

        delayChannels (dryDelay, dry, n);
        delayChannels (bypassDelay, raw, n);

        bool broken = false;
        for (int i = 0; i < n; ++i)
        {
            const float mix = globalMix.next (p.mix);
            const float gain = outGain.next (juce::Decibels::decibelsToGain (p.outputDb));
            const float byp = bypassSm.next (p.bypass ? 1.0f : 0.0f);
            float y[2] {};
            for (int c = 0; c < nc; ++c)
            {
                const float d = dry.getSample (c, i);
                float v = (d + mix * (work.getSample (c, i) - d)) * gain;
                v += byp * (raw.getSample (c, i) - v);
                if (! std::isfinite (v)) { v = 0; broken = true; }
                y[c] = v;
                main.setSample (c, start + i, v);
                peakOut[c] = juce::jmax (peakOut[c], std::abs (v));
            }
            const float r = nc > 1 ? y[1] : y[0];
            sumLR += y[0] * r; sumLL += y[0] * y[0]; sumRR += r * r;

            int s1, n1, s2, n2;
            meters.fifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 > 0) { meters.ring[s1] = 0.5f * (y[0] + r); meters.fifo.finishedWrite (1); }
        }
        if (broken) reset();
    }

    for (int c = 0; c < 2; ++c)
    {
        const int s = juce::jmin (c, nc - 1);
        // peak-hold until the UI collects it
        meters.in[c].store (juce::jmax (meters.in[c].load(), peakIn[s]));
        meters.out[c].store (juce::jmax (meters.out[c].load(), peakOut[s]));
    }
    const double den = std::sqrt (sumLL * sumRR);
    meters.correlation.store (den > 1.0e-9 ? (float) (sumLR / den) : 0.0f);
}
} // namespace morphix

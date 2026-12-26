#include "PluginProcessor.h"
#include "../ui/PluginEditor.h"

using namespace morphix;

static juce::uint32 packOrder (const int (&o)[numModules])
{
    juce::uint32 v = 0;
    for (int i = 0; i < numModules; ++i) v |= (juce::uint32) o[i] << (i * 3);
    return v;
}
static void unpackOrder (juce::uint32 v, int (&o)[numModules])
{
    for (int i = 0; i < numModules; ++i) o[i] = (int) ((v >> (i * 3)) & 7u);
}

MorphixProcessor::MorphixProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createLayout()),
      presets (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MORPHIX"))
{
    cache.attach (apvts);
    for (int m = 0; m < numModules; ++m) { shapes[m] = defaultShape (m); tables[m].render (shapes[m]); }
    const int o[numModules] { 0, 1, 2, 3, 4, 5 };
    packedOrder = packOrder (o);
    for (auto* p : getParameters()) p->addListener (this);
    resetHistory();
    other = capture();
}

MorphixProcessor::~MorphixProcessor()
{
    cancelPendingUpdate();
    for (auto* p : getParameters()) p->removeListener (this);
}

bool MorphixProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out || (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        return sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo();
    }
    return true;
}

void MorphixProcessor::prepareToPlay (double sampleRate, int blockSize)
{
    EngineParams p;
    cache.read (p);
    engine.prepare (sampleRate, getMainBusNumOutputChannels(), p);
    load.reset (sampleRate, blockSize);
    pendingLatency = engine.latencyFor (p.oversampling);
    setLatencySamples (pendingLatency);
}

void MorphixProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::AudioProcessLoadMeasurer::ScopedTimer timer (load, buffer.getNumSamples());

    EngineParams p;
    cache.read (p);
    unpackOrder (packedOrder.load(), p.order);

    Transport t;
    t.bpm = lastBpm;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto bpm = pos->getBpm()) if (*bpm > 1.0) t.bpm = lastBpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { t.ppq = *ppq; t.playing = pos->getIsPlaying(); }
        }

    int numMidi = 0;
    for (const auto meta : midi)
        if (numMidi < maxMidi && meta.numBytes == 3 && (meta.data[0] & 0xf0) == 0x90 && meta.data[2] > 0)
            midiOffsets[numMidi++] = meta.samplePosition;

    auto mainBus = getBusBuffer (buffer, false, 0);
    const auto side = getBusCount (true) > 1 && getBus (true, 1)->isEnabled() ? getBusBuffer (buffer, true, 1)
                                                                              : juce::AudioBuffer<float>();
    engine.process (mainBus, side.getNumChannels() > 0 ? &side : nullptr, midiOffsets, numMidi, p, t, tables);

    const int latency = engine.latencyFor (p.oversampling);
    if (latency != pendingLatency.load()) { pendingLatency = latency; triggerAsyncUpdate(); }
}

void MorphixProcessor::handleAsyncUpdate() { setLatencySamples (pendingLatency); }

Snapshot MorphixProcessor::capture() const
{
    Snapshot s;
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            s.values[r->getParameterID()] = r->convertFrom0to1 (r->getValue());
    const juce::ScopedLock sl (stateLock);
    for (int m = 0; m < numModules; ++m) s.shapes[m] = shapes[m];
    unpackOrder (packedOrder.load(), s.order);
    return s;
}

void MorphixProcessor::apply (const Snapshot& s)
{
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto it = s.values.find (r->getParameterID());
            const float norm = it != s.values.end() ? r->convertTo0to1 (r->getNormalisableRange().snapToLegalValue (it->second))
                                                    : r->getDefaultValue();
            if (std::abs (norm - r->getValue()) > 1.0e-7f) r->setValueNotifyingHost (norm);
        }
    for (int m = 0; m < numModules; ++m) setShape (m, s.shapes[m]);
    packedOrder = packOrder (s.order);
}

Shape MorphixProcessor::getShape (int m) const { const juce::ScopedLock sl (stateLock); return shapes[m]; }

void MorphixProcessor::setShape (int m, Shape s)
{
    s.sanitise();
    const juce::ScopedLock sl (stateLock);
    shapes[m] = std::move (s);
    tables[m].render (shapes[m]);
}

void MorphixProcessor::getOrder (int (&out)[numModules]) const { unpackOrder (packedOrder.load(), out); }

void MorphixProcessor::moveModule (int slot, int delta)
{
    int o[numModules];
    getOrder (o);
    const int to = slot + delta;
    if (slot < 0 || slot >= numModules || to < 0 || to >= numModules) return;
    std::swap (o[slot], o[to]);
    packedOrder = packOrder (o);
    markDirty();
}

juce::String MorphixProcessor::presetName() const { const juce::ScopedLock sl (stateLock); return currentPreset; }
void MorphixProcessor::setPresetName (const juce::String& n) { const juce::ScopedLock sl (stateLock); currentPreset = n; }

void MorphixProcessor::loadPreset (int index)
{
    if (index < 0 || index >= (int) presets.all().size()) return;
    commitIfDirty();
    const auto preset = presets.all()[(size_t) index];
    auto state = preset.state;
    state.values["bypass"] = apvts.getRawParameterValue ("bypass")->load(); // presets never toggle bypass
    apply (state);
    setPresetName (preset.name);
    markDirty();
    commitIfDirty();
}

void MorphixProcessor::stepPreset (int delta)
{
    const int n = (int) presets.all().size();
    const int i = juce::jmax (0, presets.indexOf (presetName()));
    loadPreset (((i + delta) % n + n) % n);
}

void MorphixProcessor::resetHistory() { history = { capture() }; historyPos = 0; dirty = false; }

void MorphixProcessor::commitIfDirty()
{
    if (! dirty.exchange (false)) return;
    auto now = capture();
    if (now == history[(size_t) historyPos]) return;
    history.resize ((size_t) historyPos + 1);
    history.push_back (std::move (now));
    if (history.size() > 100) history.erase (history.begin());
    historyPos = (int) history.size() - 1;
}

void MorphixProcessor::undo() { commitIfDirty(); if (canUndo()) apply (history[(size_t) --historyPos]); }
void MorphixProcessor::redo() { commitIfDirty(); if (canRedo()) apply (history[(size_t) ++historyPos]); }

void MorphixProcessor::switchAB()
{
    commitIfDirty();
    auto current = capture();
    apply (other);
    other = std::move (current);
    onB = ! onB;
    markDirty();
    commitIfDirty();
}

void MorphixProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto x = capture().toXml();
    x->setAttribute ("preset", presetName());
    copyXmlToBinary (*x, dest);
}

void MorphixProcessor::setStateInformation (const void* data, int size)
{
    if (auto x = getXmlFromBinary (data, size))
    {
        Snapshot s;
        if (Snapshot::fromXml (*x, s))
        {
            apply (s);
            setPresetName (x->getStringAttribute ("preset", "Init"));
            resetHistory();
        }
    }
}

juce::AudioProcessorEditor* MorphixProcessor::createEditor() { return new MorphixEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MorphixProcessor(); }

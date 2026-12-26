#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include "../dsp/Types.h"
#include "../dsp/Shape.h"

namespace morphix {

// Everything that defines a sound. Used for presets, A/B, undo and DAW state.
struct Snapshot
{
    std::map<juce::String, float> values; // plain (not normalised) parameter values; missing = default
    Shape shapes[numModules];
    int order[numModules] { 0, 1, 2, 3, 4, 5 };

    std::unique_ptr<juce::XmlElement> toXml() const;
    static bool fromXml (const juce::XmlElement&, Snapshot&);
    bool operator== (const Snapshot&) const;
};

Shape defaultShape (int module);
const juce::StringArray& shapeNames();
Shape namedShape (int index);

struct Preset
{
    juce::String name, category, description;
    Snapshot state;
    juce::File file; // empty for factory presets
    bool isFactory() const { return file == juce::File(); }
};

class PresetManager
{
public:
    static const juce::StringArray categories;
    explicit PresetManager (juce::File root);

    const std::vector<Preset>& all() const { return presets; }
    void rescan();
    int indexOf (const juce::String& name) const;
    juce::Result save (const juce::String& name, const juce::String& category, const juce::String& description, const Snapshot&);
    juce::Result importFile (const juce::File&);
    static bool load (const juce::File&, Preset&);
    static std::unique_ptr<juce::XmlElement> toXml (const Preset&);

    bool isFavourite (const juce::String& name) const { return favourites.contains (name); }
    void toggleFavourite (const juce::String& name);
    juce::File folder() const { return root.getChildFile ("Presets"); }

private:
    juce::File root;
    std::vector<Preset> presets;
    juce::StringArray favourites;
};
} // namespace morphix

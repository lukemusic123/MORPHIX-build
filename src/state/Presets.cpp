#include "Presets.h"

namespace morphix {
using namespace juce;

std::unique_ptr<XmlElement> Snapshot::toXml() const
{
    auto x = std::make_unique<XmlElement> ("MORPHIX");
    x->setAttribute ("version", 1);
    StringArray o; for (int i : order) o.add (String (i));
    x->setAttribute ("order", o.joinIntoString (","));
    for (auto& [id, v] : values)
    {
        auto* p = x->createNewChildElement ("PARAM");
        p->setAttribute ("id", id); p->setAttribute ("value", (double) v);
    }
    for (int m = 0; m < numModules; ++m)
    {
        auto* s = x->createNewChildElement ("SHAPE");
        s->setAttribute ("module", m); s->setAttribute ("points", shapes[m].toString());
    }
    return x;
}

bool Snapshot::fromXml (const XmlElement& x, Snapshot& out)
{
    if (! x.hasTagName ("MORPHIX")) return false;
    Snapshot s;
    for (int m = 0; m < numModules; ++m) s.shapes[m] = defaultShape (m);
    for (auto* e : x.getChildWithTagNameIterator ("PARAM"))
    {
        const auto v = (float) e->getDoubleAttribute ("value");
        if (std::isfinite (v)) s.values[e->getStringAttribute ("id")] = v;
    }
    for (auto* e : x.getChildWithTagNameIterator ("SHAPE"))
    {
        const int m = e->getIntAttribute ("module", -1);
        if (m >= 0 && m < numModules) s.shapes[m] = Shape::fromString (e->getStringAttribute ("points"));
    }
    auto o = StringArray::fromTokens (x.getStringAttribute ("order"), ",", "");
    if (o.size() == numModules)
    {
        bool seen[numModules] {}; int tmp[numModules] {}; bool ok = true;
        for (int i = 0; i < numModules; ++i)
        {
            const int v = o[i].getIntValue();
            if (v < 0 || v >= numModules || seen[v]) { ok = false; break; }
            seen[v] = true; tmp[i] = v;
        }
        if (ok) std::copy (tmp, tmp + numModules, s.order);
    }
    out = s;
    return true;
}

bool Snapshot::operator== (const Snapshot& o) const
{
    if (values.size() != o.values.size() || ! std::equal (order, order + numModules, o.order)) return false;
    for (auto& [id, v] : values)
    {
        auto it = o.values.find (id);
        if (it == o.values.end() || std::abs (it->second - v) > 1.0e-5f) return false;
    }
    for (int m = 0; m < numModules; ++m)
        if (shapes[m].toString() != o.shapes[m].toString()) return false;
    return true;
}

const StringArray& shapeNames()
{
    static const StringArray n { "Flat High", "Pump", "Gate 1/4", "Ramp Up", "Ramp Down", "Triangle", "Sine", "Square",
                                 "Stutter", "Half Speed", "Tape Stop", "Reverse", "Flat Middle", "Flat Low" };
    return n;
}

Shape namedShape (int index)
{
    Shape s;
    switch (index)
    {
        case 1:  s.points = { { 0, 0, -0.45f }, { 0.55f, 1, 0 }, { 1, 1, 0 } }; break;
        case 2:  s.points = { { 0, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 0, 0 } }; break;
        case 3:  s.points = { { 0, 0, 0 }, { 1, 1, 0 } }; break;
        case 4:  s.points = { { 0, 1, 0 }, { 1, 0, 0 } }; break;
        case 5:  s.points = { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } }; break;
        case 6:
            s.points.clear();
            for (int i = 0; i <= 32; ++i)
                s.points.push_back ({ i / 32.0f, 0.5f + 0.5f * std::sin (MathConstants<float>::twoPi * i / 32.0f), 0 });
            break;
        case 7:  s.points = { { 0, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 0, 0 } }; break;
        // Time Warp curves: height = how far back in the cycle we read.
        case 8:  s.points = { { 0, 0, 0 }, { 0.25f, 0, 0 }, { 0.25f, 0.25f, 0 }, { 0.5f, 0.25f, 0 },
                              { 0.5f, 0.5f, 0 }, { 0.75f, 0.5f, 0 }, { 0.75f, 0.75f, 0 }, { 1, 0.75f, 0 } }; break;
        case 9:  s.points = { { 0, 0, 0 }, { 1, 0.5f, 0 } }; break;
        case 10: s.points = { { 0, 0, 0.333f }, { 1, 0.5f, 0 } }; break; // delay = x^2/2
        case 11: s.points = { { 0, 0, 0 }, { 0.5f, 0, 0 }, { 1, 1, 0 } }; break;
        case 12: s.points = { { 0, 0.5f, 0 }, { 1, 0.5f, 0 } }; break;
        case 13: s.points = { { 0, 0, 0 }, { 1, 0, 0 } }; break;
        default: break;
    }
    s.sanitise();
    return s;
}

Shape defaultShape (int m)
{
    static constexpr int d[numModules] { 1, 4, 8, 1, 6, 6 };
    return namedShape (d[jlimit (0, numModules - 1, m)]);
}

const StringArray PresetManager::categories { "Init", "Bass", "Drums", "Vocals", "Synths", "Pads", "Transitions",
                                              "Glitch", "Experimental", "Mixing", "Mastering", "Sound Design" };

static std::vector<Preset> factoryPresets()
{
    std::vector<Preset> out;
    auto add = [&] (const char* name, const char* cat, const char* desc,
                    std::initializer_list<std::pair<const char*, float>> values,
                    std::initializer_list<std::pair<int, int>> shapes = {})
    {
        Preset p; p.name = name; p.category = cat; p.description = desc;
        for (int m = 0; m < numModules; ++m) p.state.shapes[m] = defaultShape (m);
        for (auto& [id, v] : values) p.state.values[id] = v;
        for (auto& [m, s] : shapes) p.state.shapes[m] = namedShape (s);
        out.push_back (std::move (p));
    };
    add ("Init", "Init", "All modules off.", {});
    add ("Classic Pump", "Mixing", "Quarter-note sidechain-style ducking.", { { "vol_on", 1 } });
    add ("Low End Pump", "Bass", "Ducks only the lows so the highs stay steady.",
         { { "vol_on", 1 }, { "vol_mid", 0 }, { "vol_hi", 0 }, { "xover_lo", 160 } });
    add ("Kick Follower", "Drums", "Volume curve restarts on every detected hit.",
         { { "vol_on", 1 }, { "vol_trig", 1 }, { "vol_div", 6 } });
    add ("Acid Sweep", "Synths", "Resonant falling low-pass with tube drive.",
         { { "flt_on", 1 }, { "flt_reso", 0.78f }, { "flt_cutoff", 120 }, { "flt_depth", 0.8f }, { "flt_div", 6 },
           { "drv_on", 1 }, { "drv_drive", 14 } });
    add ("Grit Bass", "Bass", "Saturates mids and highs, keeps sub clean and mono.",
         { { "drv_on", 1 }, { "drv_type", 4 }, { "drv_drive", 20 }, { "drv_lo", 0 }, { "drv_depth", 0 }, { "drv_tone", 9000 },
           { "wid_on", 1 }, { "wid_depth", 0 }, { "wid_base", 1.3f }, { "wid_mono", 150 } });
    add ("Breathing Wide", "Pads", "Slow width and pan movement.",
         { { "wid_on", 1 }, { "wid_div", 13 }, { "wid_depth", 0.7f }, { "wid_base", 1.3f }, { "wid_mono", 180 },
           { "pan_on", 1 }, { "pan_div", 14 }, { "pan_depth", 0.35f } });
    add ("Auto Pan Eighths", "Synths", "Rhythmic left-right motion.", { { "pan_on", 1 }, { "pan_div", 9 }, { "pan_depth", 0.8f } });
    add ("Stutter Bar", "Glitch", "Repeats the first beat across a bar.",
         { { "time_on", 1 }, { "time_div", 12 } }, { { TimeWarp, 8 } });
    add ("Half Speed", "Experimental", "Half-time, one bar.", { { "time_on", 1 }, { "time_div", 12 } }, { { TimeWarp, 9 } });
    add ("Tape Brake", "Transitions", "Slows to a stop over a bar.", { { "time_on", 1 }, { "time_div", 12 } }, { { TimeWarp, 10 } });
    add ("Reverse Tail", "Transitions", "Second half of the bar plays backwards.",
         { { "time_on", 1 }, { "time_div", 12 } }, { { TimeWarp, 11 } });
    add ("Robot Comb", "Sound Design", "Stepped comb filter for metallic vocals.",
         { { "flt_on", 1 }, { "flt_type", 4 }, { "flt_cutoff", 110 }, { "flt_reso", 0.8f }, { "flt_depth", 0.35f }, { "flt_div", 9 } },
         { { Filter, 8 } });
    add ("Vocal Telephone", "Vocals", "Band-passed and lightly clipped.",
         { { "flt_on", 1 }, { "flt_type", 2 }, { "flt_cutoff", 1400 }, { "flt_depth", 0 }, { "flt_reso", 0.35f },
           { "drv_on", 1 }, { "drv_type", 1 }, { "drv_depth", 0 }, { "drv_drive", 10 } });
    add ("Glue Warmth", "Mastering", "Gentle parallel tube saturation.",
         { { "drv_on", 1 }, { "drv_drive", 6 }, { "drv_depth", 0 }, { "drv_mix", 0.3f } });
    add ("Fold Gate", "Experimental", "Wavefolder driven by a gate pattern.",
         { { "drv_on", 1 }, { "drv_type", 3 }, { "drv_drive", 24 }, { "vol_on", 1 }, { "vol_div", 6 } },
         { { Volume, 2 }, { Drive, 3 } });
    return out;
}

PresetManager::PresetManager (File r) : root (std::move (r))
{
    favourites.addLines (root.getChildFile ("favourites.txt").loadFileAsString());
    favourites.removeEmptyStrings();
    rescan();
}

bool PresetManager::load (const File& f, Preset& out)
{
    if (f.getSize() > 1024 * 1024) return false;
    auto x = parseXML (f);
    if (x == nullptr || ! Snapshot::fromXml (*x, out.state)) return false;
    out.name = x->getStringAttribute ("name", f.getFileNameWithoutExtension());
    out.category = x->getStringAttribute ("category", "Sound Design");
    out.description = x->getStringAttribute ("description");
    out.file = f;
    return true;
}

std::unique_ptr<XmlElement> PresetManager::toXml (const Preset& p)
{
    auto x = p.state.toXml();
    x->setAttribute ("name", p.name);
    x->setAttribute ("category", p.category);
    x->setAttribute ("description", p.description);
    return x;
}

void PresetManager::rescan()
{
    presets = factoryPresets();
    auto files = folder().findChildFiles (File::findFiles, false, "*.morphix");
    files.sort();
    for (auto& f : files)
    {
        Preset p;
        if (load (f, p)) presets.push_back (std::move (p));
    }
}

int PresetManager::indexOf (const String& name) const
{
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].name == name) return (int) i;
    return -1;
}

Result PresetManager::save (const String& name, const String& category, const String& description, const Snapshot& s)
{
    const auto clean = File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return Result::fail ("Please enter a preset name.");
    const int existing = indexOf (clean);
    if (existing >= 0 && presets[(size_t) existing].isFactory()) return Result::fail ("That name belongs to a factory preset.");
    if (! folder().createDirectory()) return Result::fail ("Could not create the preset folder.");
    Preset p { clean, category, description, s, {} };
    if (! toXml (p)->writeTo (folder().getChildFile (clean + ".morphix"))) return Result::fail ("Could not write the preset file.");
    rescan();
    return Result::ok();
}

Result PresetManager::importFile (const File& f)
{
    Preset p;
    if (! load (f, p)) return Result::fail ("Not a MORPHIX preset.");
    auto name = p.name;
    for (int i = 2; indexOf (name) >= 0; ++i) name = p.name + " " + String (i);
    return save (name, p.category, p.description, p.state);
}

void PresetManager::toggleFavourite (const String& name)
{
    if (favourites.contains (name)) favourites.removeString (name); else favourites.add (name);
    root.createDirectory();
    root.getChildFile ("favourites.txt").replaceWithText (favourites.joinIntoString ("\n"));
}
} // namespace morphix

// Drawable modulation curve. Points are edited on the message thread; the audio
// thread only reads the pre-rendered table (atomics, so no locks and no races).
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <vector>

namespace morphix {

struct Point { float x = 0, y = 0, curve = 0; }; // curve (-1..1) bends the segment after this point

struct Shape
{
    std::vector<Point> points { { 0, 1, 0 }, { 1, 1, 0 } };

    void sanitise()
    {
        for (auto& p : points)
        {
            p.x = std::isfinite (p.x) ? juce::jlimit (0.0f, 1.0f, p.x) : 0.0f;
            p.y = std::isfinite (p.y) ? juce::jlimit (0.0f, 1.0f, p.y) : 0.0f;
            p.curve = std::isfinite (p.curve) ? juce::jlimit (-1.0f, 1.0f, p.curve) : 0.0f;
        }
        std::stable_sort (points.begin(), points.end(), [] (auto& a, auto& b) { return a.x < b.x; });
        if (points.size() > 256) points.resize (256);
        if (points.empty()) points = { { 0, 1, 0 }, { 1, 1, 0 } };
        if (points.front().x > 0) points.insert (points.begin(), { 0, points.front().y, 0 });
        if (points.back().x < 1) points.push_back ({ 1, points.back().y, 0 });
    }

    float valueAt (float x) const
    {
        size_t i = 0;
        while (i + 2 < points.size() && points[i + 1].x <= x) ++i;
        const auto a = points[i], b = points[i + 1];
        const float w = b.x - a.x;
        if (w <= 1.0e-6f) return b.y;
        float t = juce::jlimit (0.0f, 1.0f, (x - a.x) / w);
        if (a.curve != 0) t = std::pow (t, std::pow (2.0f, a.curve * 3.0f));
        return a.y + (b.y - a.y) * t;
    }

    juce::String toString() const
    {
        juce::StringArray s;
        for (auto& p : points) s.add (juce::String (p.x, 5) + "," + juce::String (p.y, 5) + "," + juce::String (p.curve, 4));
        return s.joinIntoString (";");
    }

    static Shape fromString (const juce::String& text)
    {
        Shape sh; sh.points.clear();
        for (auto& tok : juce::StringArray::fromTokens (text, ";", ""))
        {
            auto v = juce::StringArray::fromTokens (tok, ",", "");
            if (v.size() == 3) sh.points.push_back ({ v[0].getFloatValue(), v[1].getFloatValue(), v[2].getFloatValue() });
            if (sh.points.size() >= 256) break;
        }
        sh.sanitise();
        return sh;
    }
};

struct ShapeTable
{
    static constexpr int size = 2048;
    std::array<std::atomic<float>, size> data {};
    ShapeTable() { for (auto& d : data) d.store (1.0f); }

    void render (const Shape& s)
    {
        for (int i = 0; i < size; ++i)
            data[(size_t) i].store (s.valueAt ((float) i / (float) (size - 1)), std::memory_order_relaxed);
    }
    float read (double phase) const
    {
        const double p = juce::jlimit (0.0, 1.0, phase) * (size - 1);
        const int i = (int) p, j = juce::jmin (i + 1, size - 1);
        const float a = data[(size_t) i].load (std::memory_order_relaxed), b = data[(size_t) j].load (std::memory_order_relaxed);
        return a + (b - a) * (float) (p - i);
    }
};
} // namespace morphix

#pragma once
#include "Theme.h"
#include "../plugin/PluginProcessor.h"

namespace morphix::ui {

// Click: add a point. Drag: move it. Double-click or right-click: delete.
// Drag the line between two points up/down: bend it. Shift: ignore the grid.
class LfoEditor : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LfoEditor (MorphixProcessor& p) : proc (p)
    {
        setTooltip ("Click to add a point, drag to move, double-click to delete. Drag a line to bend it. Shift disables the grid.");
    }
    void setModule (int m) { module = m; refresh(); }
    int getModule() const { return module; }
    int gridX = 16, gridY = 8;

    void refresh() { if (drag < 0 && bend < 0) { shape = proc.getShape (module); repaint(); } }

    void edit (std::function<void (Shape&)> fn)
    {
        auto s = proc.getShape (module);
        fn (s);
        proc.setShape (module, s);
        proc.markDirty();
        refresh();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = plot();
        const auto accent = moduleColours[module];
        g.setColour (col::bg); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8);
        for (int i = 0; i <= gridX; ++i)
        {
            g.setColour (col::line.withAlpha (i % 4 == 0 ? 0.9f : 0.4f));
            g.drawVerticalLine (juce::roundToInt (r.getX() + r.getWidth() * i / gridX), r.getY(), r.getBottom());
        }
        for (int i = 0; i <= gridY; ++i)
        {
            g.setColour (col::line.withAlpha (i == gridY / 2 ? 0.9f : 0.4f));
            g.drawHorizontalLine (juce::roundToInt (r.getY() + r.getHeight() * i / gridY), r.getX(), r.getRight());
        }
        juce::Path curve;
        curve.startNewSubPath (toScreen (shape.points.front().x, shape.points.front().y));
        for (size_t i = 0; i + 1 < shape.points.size(); ++i)
        {
            const auto a = shape.points[i], b = shape.points[i + 1];
            for (int k = 1; k <= 24; ++k)
            {
                float t = k / 24.0f;
                const float bent = a.curve != 0 ? std::pow (t, std::pow (2.0f, a.curve * 3.0f)) : t;
                curve.lineTo (toScreen (a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * bent));
            }
        }
        auto fill = curve;
        fill.lineTo (r.getBottomRight()); fill.lineTo (r.getBottomLeft()); fill.closeSubPath();
        g.setGradientFill ({ accent.withAlpha (0.30f), 0, r.getY(), accent.withAlpha (0.02f), 0, r.getBottom(), false });
        g.fillPath (fill);
        glowStroke (g, curve, accent, 2.0f);
        for (auto& p : shape.points)
        {
            const auto c = toScreen (p.x, p.y);
            g.setColour (col::bg); g.fillEllipse (c.x - 5, c.y - 5, 10, 10);
            g.setColour (col::text); g.drawEllipse (c.x - 4.5f, c.y - 4.5f, 9, 9, 1.5f);
        }
        const float ph = proc.meters().lfoPhase[module].load();
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.drawVerticalLine (juce::roundToInt (r.getX() + r.getWidth() * ph), r.getY(), r.getBottom());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        shape = proc.getShape (module);
        drag = hit (e.position);
        bend = -1;
        if (e.mods.isPopupMenu()) { remove (drag); drag = -1; return; }
        if (drag >= 0) return;

        const auto v = fromScreen (e.position, e.mods);
        if (std::abs (toScreen (v.x, shape.valueAt (fromScreen (e.position, juce::ModifierKeys::shiftModifier).x)).y - e.position.y) < 9)
        {
            const float x = fromScreen (e.position, juce::ModifierKeys::shiftModifier).x;
            for (size_t i = 0; i + 1 < shape.points.size(); ++i)
                if (x >= shape.points[i].x && x < shape.points[i + 1].x) { bend = (int) i; break; }
            bendStart = bend >= 0 ? shape.points[(size_t) bend].curve : 0;
            if (bend >= 0) return;
        }
        if (shape.points.size() >= 256) return;
        size_t at = 0;
        while (at < shape.points.size() && shape.points[at].x <= v.x) ++at;
        at = juce::jlimit ((size_t) 1, shape.points.size() - 1, at);
        shape.points.insert (shape.points.begin() + (long) at, { v.x, v.y, 0 });
        drag = (int) at;
        push();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag >= 0)
        {
            auto v = fromScreen (e.position, e.mods);
            const int n = (int) shape.points.size();
            auto& p = shape.points[(size_t) drag];
            if (drag == 0) v.x = 0;
            else if (drag == n - 1) v.x = 1;
            else v.x = juce::jlimit (shape.points[(size_t) drag - 1].x, shape.points[(size_t) drag + 1].x, v.x);
            p.x = v.x; p.y = v.y;
            push();
        }
        else if (bend >= 0)
        {
            auto& a = shape.points[(size_t) bend];
            const float dir = shape.points[(size_t) bend + 1].y >= a.y ? 1.0f : -1.0f;
            a.curve = juce::jlimit (-1.0f, 1.0f, bendStart + dir * (float) e.getDistanceFromDragStartY() / 100.0f);
            push();
        }
    }
    void mouseUp (const juce::MouseEvent&) override { drag = bend = -1; proc.markDirty(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { shape = proc.getShape (module); remove (hit (e.position)); }

private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (10); }
    juce::Point<float> toScreen (float x, float y) const
    {
        const auto r = plot();
        return { r.getX() + x * r.getWidth(), r.getBottom() - y * r.getHeight() };
    }
    juce::Point<float> fromScreen (juce::Point<float> p, juce::ModifierKeys mods) const
    {
        const auto r = plot();
        float x = juce::jlimit (0.0f, 1.0f, (p.x - r.getX()) / r.getWidth());
        float y = juce::jlimit (0.0f, 1.0f, (r.getBottom() - p.y) / r.getHeight());
        if (! mods.isShiftDown()) { x = std::round (x * gridX) / gridX; y = std::round (y * gridY) / gridY; }
        return { x, y };
    }
    int hit (juce::Point<float> p) const
    {
        int best = -1; float dist = 9.0f;
        for (size_t i = 0; i < shape.points.size(); ++i)
        {
            const float d = toScreen (shape.points[i].x, shape.points[i].y).getDistanceFrom (p);
            if (d <= dist) { dist = d; best = (int) i; }
        }
        return best;
    }
    void remove (int i)
    {
        if (i > 0 && i < (int) shape.points.size() - 1) { shape.points.erase (shape.points.begin() + i); push(); proc.markDirty(); }
        drag = -1;
    }
    void push() { proc.setShape (module, shape); repaint(); }

    MorphixProcessor& proc;
    Shape shape;
    int module = 0, drag = -1, bend = -1;
    float bendStart = 0;
};
} // namespace morphix::ui

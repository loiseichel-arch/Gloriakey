// Canvas.h
// The window is drawn from a list made again each time something changes:
// what to draw, and the areas that answer to the mouse. Also the look of
// GloriaKey: pills, sharps and flats drawn by hand, sliders.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>
#include "Sketch.h"
#include "../SongBrain.h"

namespace look
{
inline const juce::Colour ink { 0xff2b2622 }, soft { 0xff5c5147 }, accent { 0xffa63524 }, paper { 0xfff4ecd8 }, card { 0xfffaf5ea }, rose { 0xfff1d3c6 };
}

class Canvas : public juce::Component
{
public:
    using Rect = juce::Rectangle<float>;
    using Point = juce::Point<float>;
    struct Mouse { Point at; Rect area; juce::ModifierKeys mods; };
    struct Hot { Rect area; std::function<void (const Mouse&)> down, drag; std::function<void()> up; };
    enum class Hand { text, title };

    std::function<void()> build;                    // fills the lists
    void refresh() { draws.clear(); hots.clear(); if (build) build(); repaint(); }

    void paint (juce::Graphics& g) override { for (auto& d : draws) d (g); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto it = hots.rbegin(); it != hots.rend(); ++it)
            if (it->area.contains (e.position)) { held = *it; holding = true; if (held.down) held.down ({ e.position, held.area, e.mods }); return; }
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (holding && held.drag) held.drag ({ e.position, held.area, e.mods }); }
    void mouseUp (const juce::MouseEvent&) override { if (std::exchange (holding, false) && held.up) held.up(); }
    void mouseMove (const juce::MouseEvent& e) override
    {
        bool over = false; for (auto& h : hots) over = over || (h.area.contains (e.position) && (h.down || h.drag));
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    // ---- building ----
    void draw (std::function<void (juce::Graphics&)> d) { if (! dry) draws.push_back (std::move (d)); }
    void hot (Rect r, std::function<void (const Mouse&)> down, std::function<void (const Mouse&)> drag = {}, std::function<void()> up = {})
    { if (! dry) hots.push_back ({ r, std::move (down), std::move (drag), std::move (up) }); }
    void click (Rect r, std::function<void()> f) { hot (r, [f] (const Mouse&) { f(); }); }
    float measure (const std::function<void (float)>& f, const std::function<float()>& end) { dry = true; f (0); dry = false; return end(); }
    bool dry = false;

    // Font sizes in pixels per em, as in the design.
    juce::Font font (Hand h, float px) const { return h == Hand::title ? fonts->title (px * 1.26f) : fonts->hand (px * 1.188f); }

    // Text with its sharps and flats drawn by hand (the fonts do not have them).
    float textWidth (Hand h, float px, const juce::String& t) const
    {
        const auto f = font (h, px); float w = 0; juce::String run;
        auto flushRun = [&] { if (run.isNotEmpty()) { w += juce::GlyphArrangement::getStringWidth (f, run); run.clear(); } };
        for (auto p = t.getCharPointer(); ! p.isEmpty();) { const auto c = p.getAndAdvance(); if (c == 0x266f || c == 0x266d) { flushRun(); w += px * signWidth; } else run << juce::String::charToString (c); }
        flushRun(); return w;
    }
    void drawText (juce::Graphics& g, Hand h, float px, const juce::String& t, Rect r, juce::Justification j, juce::Colour c) const
    {
        const auto f = font (h, px); const float w = textWidth (h, px, t);
        float x = j.testFlags (juce::Justification::horizontallyCentred) ? r.getCentreX() - w * 0.5f : j.testFlags (juce::Justification::right) ? r.getRight() - w : r.getX();
        const float base = r.getCentreY() + px * 0.33f;
        g.setColour (c); g.setFont (f);
        juce::String run;
        auto flushRun = [&] { if (run.isNotEmpty()) { g.drawSingleLineText (run, juce::roundToInt (x), juce::roundToInt (base)); x += juce::GlyphArrangement::getStringWidth (f, run); run.clear(); } };
        for (auto p = t.getCharPointer(); ! p.isEmpty();)
        {
            const auto ch = p.getAndAdvance();
            if (ch != 0x266f && ch != 0x266d) { run << juce::String::charToString (ch); continue; }
            flushRun(); drawSign (g, ch == 0x266f, x, base, px, h == Hand::title); x += px * signWidth;
        }
        flushRun();
    }

    void text (Hand h, float px, const juce::String& t, Rect r, juce::Justification j, juce::Colour c = look::ink)
    { draw ([this, h, px, t, r, j, c] (juce::Graphics& g) { drawText (g, h, px, t, r, j, c); }); }
    void label (const juce::String& t, float x, float cy) { text (Hand::text, 16, t, { x, cy - 10, 300, 20 }, juce::Justification::left, look::soft); }

    static juce::Path blob (Rect r, float a, float b, float c, float d)          // rounded box, four different corners
    {
        juce::Path p; const float x = r.getX(), y = r.getY(), X = r.getRight(), Y = r.getBottom();
        p.startNewSubPath (x + a, y); p.lineTo (X - b, y); p.quadraticTo (X, y, X, y + b * 0.8f); p.lineTo (X, Y - c); p.quadraticTo (X, Y, X - c, Y);
        p.lineTo (x + d, Y); p.quadraticTo (x, Y, x, Y - d); p.lineTo (x, y + a); p.quadraticTo (x, y, x + a, y); p.closeSubPath(); return p;
    }
    void box (juce::Path p, juce::Colour fill, float width = 2.0f, juce::Colour line = look::ink)
    { draw ([=] (juce::Graphics& g) { g.setColour (fill); g.fillPath (p); g.setColour (line); g.strokePath (p, juce::PathStrokeType (width)); }); }

    enum class Style { normal, selected, red, faded };
    // Returns its width. w = 0: as wide as the text needs.
    float pill (float x, float y, const juce::String& t, Style s, std::function<void()> f, float w = 0, float pad = 12)
    {
        if (w <= 0) w = std::ceil (textWidth (Hand::text, 18, t)) + pad * 2 + 4;
        const Rect r (x, y, w, 36);
        const float a = s == Style::faded ? 0.45f : 1.0f;
        const auto fill = s == Style::selected ? look::ink : s == Style::red ? look::accent : look::card, line = s == Style::red ? look::accent : look::ink;
        box (blob (r.reduced (1), 12, 9, 13, 8), fill.withMultipliedAlpha (a), 2, line.withMultipliedAlpha (a));
        text (Hand::text, 18, t, r, juce::Justification::centred, (s == Style::selected || s == Style::red ? look::card : look::ink).withMultipliedAlpha (a));
        if (f && s != Style::faded) click (r, f);
        return w;
    }
    // A small button with a chevron. dir: -1 left, 1 right.
    float arrow (float x, float y, int dir, std::function<void (bool)> f, bool enabled = true)
    {
        const Rect r (x, y, 33, 36); const float a = enabled ? 1.0f : 0.45f;
        box (blob (r.reduced (1), 12, 9, 13, 8), look::card, 2, look::ink.withMultipliedAlpha (a));
        draw ([r, dir, a] (juce::Graphics& g) { juce::Path p; const float d = 2.5f * (float) dir, cx = r.getCentreX(), cy = r.getCentreY(); p.startNewSubPath (cx - d, cy - 5); p.lineTo (cx + d, cy); p.lineTo (cx - d, cy + 5);
            g.setColour (look::ink.withMultipliedAlpha (a)); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); });
        if (enabled) hot (r, [f] (const Mouse& m) { f (m.mods.isShiftDown()); });
        return 33;
    }
    // A line of choices. Returns the x after it.
    float choices (float x, float y, const juce::StringArray& names, int selected, std::function<void (int)> f, float pad = 12)
    {
        for (int i = 0; i < names.size(); ++i) x += pill (x, y, names[i], i == selected ? Style::selected : Style::normal, [f, i] { f (i); }, 0, pad) + 5;
        return x - 5;
    }

    // For the tests: a click (and a drag) at a place.
    void poke (Point a, Point b, juce::ModifierKeys mods)
    {
        for (auto it = hots.rbegin(); it != hots.rend(); ++it)
            if (it->area.contains (a)) { const Hot h = *it; if (h.down) h.down ({ a, h.area, mods }); if (h.drag) { h.drag ({ (a + b) * 0.5f, h.area, mods }); h.drag ({ b, h.area, mods }); } if (h.up) h.up(); return; }
    }
    juce::SharedResourcePointer<sketch::Fonts> fonts;

private:
    static constexpr float signWidth = 0.46f;
    static void drawSign (juce::Graphics& g, bool isSharp, float x, float base, float px, bool bold)
    {
        juce::Path p; const float w = px * 0.30f, l = x + px * (bold ? 0.11f : 0.07f), t = base - px * 0.66f, b = base + px * 0.02f, h = b - t;
        if (isSharp)
        {
            p.startNewSubPath (l + w * 0.36f, t + h * 0.04f); p.lineTo (l + w * 0.28f, b); p.startNewSubPath (l + w * 0.78f, t); p.lineTo (l + w * 0.70f, b - h * 0.05f);
            p.startNewSubPath (l, t + h * 0.40f); p.lineTo (l + w * 1.05f, t + h * 0.28f); p.startNewSubPath (l, t + h * 0.74f); p.lineTo (l + w * 1.05f, t + h * 0.62f);
        }
        else
        {
            p.startNewSubPath (l + w * 0.12f, t - h * 0.08f); p.lineTo (l + w * 0.10f, b);
            p.startNewSubPath (l + w * 0.10f, t + h * 0.55f); p.cubicTo (l + w * 0.6f, t + h * 0.30f, l + w * 1.1f, t + h * 0.58f, l + w * 0.10f, b);
        }
        g.strokePath (p, juce::PathStrokeType (juce::jmax (1.1f, px * (bold ? 0.065f : 0.07f)), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    std::vector<std::function<void (juce::Graphics&)>> draws;
    std::vector<Hot> hots;
    Hot held; bool holding = false;
};

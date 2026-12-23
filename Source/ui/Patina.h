// Patina.h
// The wear of an old piece of gear, drawn over the whole window
// (same file in every Planet Gloria plugin; each plugin gives its own seed,
// so no two of them are worn in the same places):
//   - large rubbed areas, a little duller
//   - fine scratches, sparse, mostly in two directions, some darker, some
//     polished (lighter); more of them where the surface is rubbed
//   - a few specks of grime, a fine grain, a little dirt along the edges
// Computed once for the window size (no picture to load), then drawn on top
// of everything in paintOverChildren(). Very discreet on purpose
// (strength 1.2, validated by Loïs on 29/11/2026).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <vector>

namespace sketch
{

class Patina
{
public:
    explicit Patina (uint32_t plugSeed, float amount = 1.2f) : seed (plugSeed), strength (amount) {}

    // Draw it over the component (call from paintOverChildren).
    void draw (juce::Graphics& g, int w, int h)
    {
        if (w <= 0 || h <= 0) return;
        if (image.getWidth() != w || image.getHeight() != h)
            image = make (w, h, seed, strength);
        g.drawImageAt (image, 0, 0);
    }

    static juce::Image make (int W, int H, uint32_t seed, float k)
    {
        juce::Random rng ((juce::int64) seed * 7919 + 17);
        const size_t N = (size_t) W * (size_t) H;

        // ---- rubbed areas: smooth value noise at two sizes ----
        auto noise = [&] (float cell)
        {
            const int gw = (int) ((float) W / cell) + 3, gh = (int) ((float) H / cell) + 3;
            std::vector<float> grid ((size_t) (gw * gh));
            for (auto& v : grid) v = rng.nextFloat();
            std::vector<float> out (N);
            for (int y = 0; y < H; ++y)
            {
                const float fy = (float) y / cell;
                const int iy = (int) fy;
                float ty = fy - (float) iy; ty = ty * ty * (3.0f - 2.0f * ty);
                for (int x = 0; x < W; ++x)
                {
                    const float fx = (float) x / cell;
                    const int ix = (int) fx;
                    float tx = fx - (float) ix; tx = tx * tx * (3.0f - 2.0f * tx);
                    auto at = [&] (int a, int b) { return grid[(size_t) (b * gw + a)]; };
                    const float top = at (ix, iy) + (at (ix + 1, iy) - at (ix, iy)) * tx;
                    const float bot = at (ix, iy + 1) + (at (ix + 1, iy + 1) - at (ix, iy + 1)) * tx;
                    out[(size_t) y * (size_t) W + (size_t) x] = top + (bot - top) * ty;
                }
            }
            return out;
        };
        const auto big = noise (90.0f), small = noise (28.0f);
        std::vector<float> rub (N);
        for (size_t i = 0; i < N; ++i) rub[i] = 0.6f * big[i] + 0.4f * small[i];

        // ---- scratches, drawn into two greyscale images ----
        juce::Image dk (juce::Image::SingleChannel, W, H, true), lt (juce::Image::SingleChannel, W, H, true);
        {
            juce::Graphics gd (dk), gl (lt);
            const int count = (int) (700.0 * (double) N / (1276.0 * 600.0));
            const float pi = juce::MathConstants<float>::pi;
            for (int i = 0; i < count; ++i)
            {
                const float x = rng.nextFloat() * (float) W, y = rng.nextFloat() * (float) H;
                const float pick = rng.nextFloat();
                const float base = pick < 0.4f ? 25.0f * pi / 180.0f : (pick < 0.8f ? -35.0f * pi / 180.0f : rng.nextFloat() * pi);
                const float ang = base + gauss (rng) * 0.18f;
                const float len = -18.0f * (std::log (1.0f - rng.nextFloat() * 0.999f) + std::log (1.0f - rng.nextFloat() * 0.999f));
                const float ang2 = ang + gauss (rng) * 0.06f;
                juce::Path p;
                p.startNewSubPath (x, y);
                const float mx = x + std::cos (ang) * len * 0.5f, my = y + std::sin (ang) * len * 0.5f;
                p.lineTo (mx, my);
                p.lineTo (mx + std::cos (ang2) * len * 0.5f, my + std::sin (ang2) * len * 0.5f);
                const float a = (18.0f + rng.nextFloat() * 37.0f) / 255.0f;
                const float width = rng.nextFloat() < 0.8f ? 0.6f : 1.1f;
                auto& gg = rng.nextFloat() < 0.35f ? gl : gd;
                gg.setColour (juce::Colours::white.withAlpha (a));
                gg.strokePath (p, juce::PathStrokeType (width));
            }
        }
        const juce::Image::BitmapData bd (dk, juce::Image::BitmapData::readOnly), bl (lt, juce::Image::BitmapData::readOnly);

        // ---- everything together ----
        juce::Image out (juce::Image::ARGB, W, H, true);
        juce::Image::BitmapData bo (out, juce::Image::BitmapData::writeOnly);
        const juce::Colour grime (0xFF1E1A14);   // warm grey-brown
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const size_t i = (size_t) y * (size_t) W + (size_t) x;
                const float r = rub[i];
                const float rubbed = 0.045f * juce::jlimit (0.0f, 1.0f, (r - 0.45f) * 2.2f);
                const float scr = 0.5f + r;
                const float d = bd.getPixelColour (x, y).getFloatAlpha() * scr;
                const float l = bl.getPixelColour (x, y).getFloatAlpha() * scr;
                const float edge = (float) juce::jmin (juce::jmin (x, W - 1 - x), juce::jmin (y, H - 1 - y));
                const float e = 1.0f - juce::jmin (1.0f, edge / 45.0f);
                const float speck = rng.nextFloat() > 0.9985f ? 0.6f : 0.0f;
                const float dark = k * (rubbed + 0.22f * d + 0.05f * e * e + 0.25f * speck + 0.012f * gauss (rng));
                const float light = k * 0.18f * l;
                const float v = dark - light;
                bo.setPixelColour (x, y, v >= 0.0f ? grime.withAlpha (juce::jmin (1.0f, v))
                                                   : juce::Colours::white.withAlpha (juce::jmin (1.0f, -v)));
            }
        return out;
    }

private:
    static float gauss (juce::Random& r)
    {
        const float u1 = juce::jmax (1.0e-6f, r.nextFloat()), u2 = r.nextFloat();
        return std::sqrt (-2.0f * std::log (u1)) * std::cos (juce::MathConstants<float>::twoPi * u2);
    }

    uint32_t seed;
    float strength;
    juce::Image image;
};

} // namespace sketch

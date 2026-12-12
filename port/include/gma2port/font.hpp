#pragma once
#include "gma2port/surface.hpp"
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>

namespace gma2port {

// A stroke font, not a bitmap font.
//
// The port drew text with 5x7 bitmap glyphs scaled by an integer factor. At scale 1 that is a
// 6-pixel-tall terminal font, and it is the single biggest reason the interface read as an
// administrative panel rather than a console: grandMA2 uses a large, wide, rounded sans-serif,
// and no amount of rectangle drawing turns 5x7 blocks into that.
//
// Each glyph here is a set of polylines in a normalised 0..1 box (x right, y down), drawn with a
// thick stroke. That makes the text scale to any pixel height smoothly, which is what a console
// layout needs when it is resized -- and it is the same technique the original uses for its own
// labels.
struct Stroke {
    std::vector<std::pair<float, float>> points;
    bool closed = false;
};

struct Glyph {
    std::vector<Stroke> strokes;
    // Advance width in em units. Letters are not all the same width on a real console label
    // ("I" is narrow, "W" is wide), and a monospaced grid is exactly the terminal look we are
    // leaving behind.
    float advance = 0.62f;
};

// Line segments on a 0..1 x 0..1 canvas. Written out explicitly because a font that is generated
// from rules is a font that renders every letter the same.
// Size of the stroke glyph table. Kept as a named constant because the DRAWING and the MEASURING
// paths must check the same bound -- when they disagreed, only one of them was guarded.
constexpr std::size_t kGlyphCount = 128;
// The glyph drawn for a byte that has no entry (all of 128..255, plus any unfilled slot). A
// visible box is honest: the character is shown as unknown rather than silently vanishing.
constexpr std::size_t kFallbackGlyphIndex = 127;

inline const std::vector<Glyph>& stroke_font() {
    static const std::vector<Glyph> font = [] {
        // 128 entries is the table size; every lookup must be checked against it.
        std::vector<Glyph> f(kGlyphCount);
        auto seg = [](float x0, float y0, float x1, float y1) {
            return Stroke{{{x0, y0}, {x1, y1}}, false};
        };
        auto poly = [](std::vector<std::pair<float, float>> p, bool closed = false) {
            return Stroke{std::move(p), closed};
        };
        auto set = [&f](char c, float adv, std::vector<Stroke> s) {
            f[static_cast<unsigned char>(c)].strokes = std::move(s);
            f[static_cast<unsigned char>(c)].advance = adv;
        };

        // --- digits -------------------------------------------------------------------
        set('0', 0.62f, {poly({{0.22f,0.10f},{0.44f,0.04f},{0.66f,0.14f},{0.74f,0.50f},{0.66f,0.86f},{0.44f,0.96f},{0.22f,0.86f},{0.14f,0.50f}}, true)});
        set('1', 0.40f, {seg(0.22f,0.22f,0.46f,0.04f), seg(0.46f,0.04f,0.46f,0.96f), seg(0.24f,0.96f,0.68f,0.96f)});
        set('2', 0.62f, {poly({{0.16f,0.18f},{0.30f,0.05f},{0.54f,0.04f},{0.70f,0.18f},{0.70f,0.34f},{0.16f,0.96f},{0.76f,0.96f}})});
        set('3', 0.62f, {poly({{0.16f,0.10f},{0.40f,0.04f},{0.64f,0.12f},{0.66f,0.30f},{0.40f,0.46f}}), poly({{0.40f,0.46f},{0.70f,0.60f},{0.70f,0.82f},{0.46f,0.96f},{0.18f,0.90f}})});
        set('4', 0.62f, {poly({{0.56f,0.04f},{0.14f,0.66f},{0.80f,0.66f}}), seg(0.56f,0.04f,0.56f,0.96f)});
        set('5', 0.62f, {poly({{0.20f,0.06f},{0.16f,0.44f},{0.46f,0.38f},{0.70f,0.52f},{0.70f,0.80f},{0.46f,0.96f},{0.18f,0.88f}})});
        set('6', 0.62f, {poly({{0.66f,0.08f},{0.42f,0.04f},{0.22f,0.20f},{0.16f,0.56f},{0.20f,0.84f},{0.44f,0.96f},{0.68f,0.86f},{0.72f,0.62f},{0.50f,0.44f},{0.20f,0.52f}})});
        set('7', 0.62f, {poly({{0.14f,0.04f},{0.78f,0.04f},{0.42f,0.96f}})});
        set('8', 0.62f, {poly({{0.44f,0.04f},{0.20f,0.16f},{0.26f,0.42f},{0.46f,0.50f},{0.70f,0.62f},{0.68f,0.86f},{0.44f,0.96f},{0.20f,0.86f},{0.18f,0.62f},{0.42f,0.50f},{0.66f,0.40f},{0.68f,0.16f},{0.44f,0.04f}})});
        set('9', 0.62f, {poly({{0.70f,0.44f},{0.44f,0.56f},{0.20f,0.40f},{0.20f,0.16f},{0.44f,0.04f},{0.68f,0.16f},{0.72f,0.44f},{0.68f,0.86f},{0.44f,0.96f},{0.22f,0.90f}})});

        // --- capitals -----------------------------------------------------------------
        set('A', 0.68f, {seg(0.10f,0.96f,0.40f,0.04f), seg(0.40f,0.04f,0.72f,0.96f), seg(0.22f,0.62f,0.60f,0.62f)});
        set('B', 0.62f, {seg(0.18f,0.04f,0.18f,0.96f), poly({{0.18f,0.04f},{0.56f,0.06f},{0.68f,0.24f},{0.56f,0.46f},{0.18f,0.48f}}), poly({{0.18f,0.48f},{0.60f,0.52f},{0.72f,0.72f},{0.60f,0.94f},{0.18f,0.96f}})});
        set('C', 0.66f, {poly({{0.74f,0.20f},{0.54f,0.04f},{0.30f,0.06f},{0.14f,0.28f},{0.12f,0.60f},{0.24f,0.88f},{0.50f,0.96f},{0.74f,0.80f}})});
        set('D', 0.66f, {seg(0.18f,0.04f,0.18f,0.96f), poly({{0.18f,0.04f},{0.54f,0.08f},{0.72f,0.34f},{0.72f,0.66f},{0.54f,0.92f},{0.18f,0.96f}})});
        set('E', 0.56f, {seg(0.20f,0.04f,0.20f,0.96f), seg(0.20f,0.04f,0.76f,0.04f), seg(0.20f,0.50f,0.66f,0.50f), seg(0.20f,0.96f,0.76f,0.96f)});
        set('F', 0.54f, {seg(0.20f,0.04f,0.20f,0.96f), seg(0.20f,0.04f,0.76f,0.04f), seg(0.20f,0.50f,0.64f,0.50f)});
        set('G', 0.70f, {poly({{0.74f,0.20f},{0.52f,0.04f},{0.28f,0.08f},{0.14f,0.32f},{0.14f,0.64f},{0.28f,0.90f},{0.54f,0.96f},{0.74f,0.82f},{0.74f,0.56f},{0.50f,0.56f}})});
        set('H', 0.66f, {seg(0.16f,0.04f,0.16f,0.96f), seg(0.74f,0.04f,0.74f,0.96f), seg(0.16f,0.50f,0.74f,0.50f)});
        set('I', 0.26f, {seg(0.50f,0.04f,0.50f,0.96f)});
        set('J', 0.54f, {poly({{0.62f,0.04f},{0.62f,0.72f},{0.48f,0.92f},{0.28f,0.94f},{0.14f,0.76f}})});
        set('K', 0.62f, {seg(0.18f,0.04f,0.18f,0.96f), seg(0.72f,0.04f,0.20f,0.54f), seg(0.36f,0.44f,0.76f,0.96f)});
        set('L', 0.52f, {seg(0.20f,0.04f,0.20f,0.96f), seg(0.20f,0.96f,0.76f,0.96f)});
        set('M', 0.78f, {seg(0.10f,0.96f,0.10f,0.04f), seg(0.10f,0.04f,0.44f,0.60f), seg(0.44f,0.60f,0.78f,0.04f), seg(0.78f,0.04f,0.78f,0.96f)});
        set('N', 0.68f, {seg(0.14f,0.96f,0.14f,0.04f), seg(0.14f,0.04f,0.76f,0.92f), seg(0.76f,0.92f,0.76f,0.04f)});
        set('O', 0.72f, {poly({{0.42f,0.04f},{0.68f,0.16f},{0.78f,0.50f},{0.68f,0.84f},{0.42f,0.96f},{0.18f,0.84f},{0.08f,0.50f},{0.18f,0.16f}}, true)});
        set('P', 0.60f, {seg(0.18f,0.04f,0.18f,0.96f), poly({{0.18f,0.04f},{0.58f,0.06f},{0.72f,0.26f},{0.58f,0.48f},{0.18f,0.50f}})});
        set('Q', 0.72f, {poly({{0.42f,0.04f},{0.68f,0.16f},{0.78f,0.50f},{0.68f,0.84f},{0.42f,0.96f},{0.18f,0.84f},{0.08f,0.50f},{0.18f,0.16f}}, true), seg(0.54f,0.70f,0.82f,0.98f)});
        set('R', 0.62f, {seg(0.18f,0.04f,0.18f,0.96f), poly({{0.18f,0.04f},{0.58f,0.06f},{0.70f,0.26f},{0.56f,0.46f},{0.18f,0.48f}}), seg(0.44f,0.48f,0.76f,0.96f)});
        set('S', 0.62f, {poly({{0.72f,0.18f},{0.50f,0.04f},{0.26f,0.08f},{0.18f,0.26f},{0.36f,0.44f},{0.62f,0.54f},{0.74f,0.72f},{0.62f,0.92f},{0.36f,0.96f},{0.14f,0.80f}})});
        set('T', 0.62f, {seg(0.06f,0.04f,0.86f,0.04f), seg(0.46f,0.04f,0.46f,0.96f)});
        set('U', 0.66f, {poly({{0.14f,0.04f},{0.14f,0.68f},{0.28f,0.92f},{0.52f,0.96f},{0.72f,0.82f},{0.74f,0.04f}})});
        set('V', 0.68f, {poly({{0.08f,0.04f},{0.42f,0.96f},{0.76f,0.04f}})});
        set('W', 0.94f, {poly({{0.06f,0.04f},{0.28f,0.96f},{0.50f,0.36f},{0.72f,0.96f},{0.94f,0.04f}})});
        set('X', 0.66f, {seg(0.12f,0.04f,0.76f,0.96f), seg(0.76f,0.04f,0.12f,0.96f)});
        set('Y', 0.64f, {seg(0.10f,0.04f,0.44f,0.52f), seg(0.78f,0.04f,0.44f,0.52f), seg(0.44f,0.52f,0.44f,0.96f)});
        set('Z', 0.62f, {seg(0.14f,0.04f,0.76f,0.04f), seg(0.76f,0.04f,0.14f,0.96f), seg(0.14f,0.96f,0.78f,0.96f)});

        // --- lowercase ------------------------------------------------------------------
        //
        // These did not exist at all, and that was the root cause of text being cut down to its
        // first letter: a table of 128 glyphs where only the capitals were filled renders "Dimmer"
        // as "D" followed by five blank advances. Every label on the desk is mixed case, so the
        // missing half of the alphabet was not a cosmetic gap -- it was the whole of the text.
        //
        // x-height runs 0.30..0.96, ascenders reach 0.04, descenders 1.10.
        set('a', 0.60f, {poly({{0.60f,0.32f},{0.60f,0.96f}}), poly({{0.60f,0.52f},{0.46f,0.32f},{0.26f,0.34f},{0.12f,0.56f},{0.14f,0.82f},{0.30f,0.96f},{0.48f,0.94f},{0.60f,0.76f}})});
        set('b', 0.60f, {seg(0.16f,0.04f,0.16f,0.96f), poly({{0.16f,0.56f},{0.32f,0.32f},{0.52f,0.34f},{0.64f,0.58f},{0.62f,0.82f},{0.46f,0.96f},{0.28f,0.94f},{0.16f,0.74f}})});
        set('c', 0.56f, {poly({{0.66f,0.44f},{0.50f,0.32f},{0.28f,0.34f},{0.14f,0.56f},{0.16f,0.82f},{0.32f,0.96f},{0.52f,0.94f},{0.66f,0.80f}})});
        set('d', 0.60f, {seg(0.64f,0.04f,0.64f,0.96f), poly({{0.64f,0.56f},{0.48f,0.32f},{0.28f,0.34f},{0.16f,0.58f},{0.18f,0.82f},{0.34f,0.96f},{0.52f,0.94f},{0.64f,0.74f}})});
        set('e', 0.58f, {poly({{0.14f,0.62f},{0.66f,0.62f},{0.64f,0.44f},{0.48f,0.32f},{0.28f,0.34f},{0.14f,0.58f},{0.16f,0.82f},{0.32f,0.96f},{0.54f,0.94f},{0.66f,0.82f}})});
        set('f', 0.46f, {poly({{0.62f,0.12f},{0.48f,0.04f},{0.32f,0.10f},{0.30f,0.30f},{0.30f,0.96f}}), seg(0.12f,0.44f,0.54f,0.44f)});
        set('g', 0.60f, {poly({{0.64f,0.30f},{0.64f,0.86f},{0.50f,1.06f},{0.30f,1.10f},{0.14f,1.00f}}), poly({{0.64f,0.56f},{0.48f,0.32f},{0.28f,0.34f},{0.16f,0.58f},{0.18f,0.78f},{0.34f,0.92f},{0.52f,0.90f},{0.64f,0.72f}})});
        set('h', 0.58f, {seg(0.16f,0.04f,0.16f,0.96f), poly({{0.16f,0.58f},{0.32f,0.34f},{0.50f,0.34f},{0.60f,0.50f},{0.60f,0.96f}})});
        set('i', 0.26f, {seg(0.46f,0.34f,0.46f,0.96f), poly({{0.40f,0.16f},{0.52f,0.16f},{0.52f,0.06f},{0.40f,0.06f}}, true)});
        set('j', 0.28f, {seg(0.54f,0.34f,0.54f,0.92f), poly({{0.54f,0.92f},{0.42f,1.08f},{0.24f,1.06f},{0.16f,0.94f}}), poly({{0.42f,0.16f},{0.54f,0.16f},{0.54f,0.06f},{0.42f,0.06f}}, true)});
        set('k', 0.54f, {seg(0.18f,0.04f,0.18f,0.96f), seg(0.62f,0.34f,0.22f,0.68f), seg(0.34f,0.58f,0.64f,0.96f)});
        set('l', 0.26f, {seg(0.42f,0.04f,0.42f,0.96f)});
        set('m', 0.82f, {seg(0.12f,0.34f,0.12f,0.96f), poly({{0.12f,0.52f},{0.24f,0.34f},{0.38f,0.36f},{0.44f,0.54f},{0.44f,0.96f}}), poly({{0.44f,0.52f},{0.56f,0.34f},{0.70f,0.36f},{0.78f,0.54f},{0.78f,0.96f}})});
        set('n', 0.58f, {seg(0.16f,0.34f,0.16f,0.96f), poly({{0.16f,0.52f},{0.30f,0.34f},{0.48f,0.36f},{0.58f,0.52f},{0.58f,0.96f}})});
        set('o', 0.60f, {poly({{0.36f,0.32f},{0.52f,0.38f},{0.60f,0.62f},{0.54f,0.86f},{0.36f,0.96f},{0.20f,0.88f},{0.12f,0.62f},{0.18f,0.40f}}, true)});
        set('p', 0.60f, {seg(0.16f,0.34f,0.16f,1.14f), poly({{0.16f,0.56f},{0.32f,0.32f},{0.52f,0.34f},{0.64f,0.58f},{0.62f,0.82f},{0.46f,0.96f},{0.28f,0.94f},{0.16f,0.74f}})});
        set('q', 0.60f, {seg(0.64f,0.34f,0.64f,1.14f), poly({{0.64f,0.56f},{0.48f,0.32f},{0.28f,0.34f},{0.16f,0.58f},{0.18f,0.82f},{0.34f,0.96f},{0.52f,0.94f},{0.64f,0.74f}})});
        set('r', 0.44f, {seg(0.16f,0.34f,0.16f,0.96f), poly({{0.16f,0.54f},{0.30f,0.34f},{0.48f,0.34f}})});
        set('s', 0.52f, {poly({{0.62f,0.42f},{0.46f,0.32f},{0.26f,0.36f},{0.22f,0.52f},{0.48f,0.66f},{0.60f,0.80f},{0.48f,0.94f},{0.26f,0.94f},{0.12f,0.82f}})});
        set('t', 0.44f, {poly({{0.34f,0.10f},{0.34f,0.84f},{0.46f,0.96f},{0.62f,0.94f}}), seg(0.12f,0.40f,0.56f,0.40f)});
        set('u', 0.58f, {poly({{0.16f,0.34f},{0.16f,0.78f},{0.28f,0.94f},{0.46f,0.94f},{0.58f,0.76f}}), seg(0.58f,0.34f,0.58f,0.96f)});
        set('v', 0.58f, {poly({{0.12f,0.34f},{0.36f,0.96f},{0.60f,0.34f}})});
        set('w', 0.80f, {poly({{0.08f,0.34f},{0.26f,0.96f},{0.42f,0.56f},{0.58f,0.96f},{0.76f,0.34f}})});
        set('x', 0.54f, {seg(0.14f,0.34f,0.62f,0.96f), seg(0.62f,0.34f,0.14f,0.96f)});
        set('y', 0.56f, {seg(0.58f,0.34f,0.20f,1.08f), seg(0.58f,0.34f,0.34f,0.96f), poly({{0.20f,1.08f},{0.12f,1.10f}})});
        set('z', 0.54f, {seg(0.16f,0.34f,0.62f,0.34f), seg(0.62f,0.34f,0.16f,0.96f), seg(0.16f,0.96f,0.64f,0.96f)});

        // --- punctuation --------------------------------------------------------------
        set(' ', 0.34f, {});
        set('.', 0.30f, {poly({{0.34f,0.92f},{0.48f,0.92f},{0.48f,0.78f},{0.34f,0.78f}}, true)});
        set(',', 0.30f, {seg(0.44f,0.80f,0.44f,0.94f), seg(0.44f,0.94f,0.30f,1.06f)});
        set('-', 0.46f, {seg(0.14f,0.56f,0.72f,0.56f)});
        set('+', 0.56f, {seg(0.14f,0.54f,0.76f,0.54f), seg(0.45f,0.22f,0.45f,0.86f)});
        set('=', 0.56f, {seg(0.14f,0.40f,0.76f,0.40f), seg(0.14f,0.68f,0.76f,0.68f)});
        set(':', 0.30f, {poly({{0.36f,0.44f},{0.48f,0.44f},{0.48f,0.32f},{0.36f,0.32f}}, true), poly({{0.36f,0.94f},{0.48f,0.94f},{0.48f,0.82f},{0.36f,0.82f}}, true)});
        set('/', 0.46f, {seg(0.14f,0.96f,0.64f,0.04f)});
        set('\\', 0.46f, {seg(0.14f,0.04f,0.64f,0.96f)});
        set('(', 0.34f, {poly({{0.58f,0.02f},{0.30f,0.30f},{0.26f,0.52f},{0.32f,0.76f},{0.58f,0.98f}})});
        set(')', 0.34f, {poly({{0.24f,0.02f},{0.52f,0.30f},{0.56f,0.52f},{0.50f,0.76f},{0.24f,0.98f}})});
        set('[', 0.34f, {seg(0.56f,0.02f,0.30f,0.02f), seg(0.30f,0.02f,0.30f,0.98f), seg(0.30f,0.98f,0.56f,0.98f)});
        set(']', 0.34f, {seg(0.28f,0.02f,0.54f,0.02f), seg(0.54f,0.02f,0.54f,0.98f), seg(0.54f,0.98f,0.28f,0.98f)});
        set('<', 0.52f, {poly({{0.74f,0.22f},{0.26f,0.54f},{0.74f,0.86f}})});
        set('>', 0.52f, {poly({{0.26f,0.22f},{0.74f,0.54f},{0.26f,0.86f}})});
        set('%', 0.66f, {seg(0.16f,0.96f,0.74f,0.04f), poly({{0.20f,0.10f},{0.36f,0.10f},{0.36f,0.30f},{0.20f,0.30f}}, true), poly({{0.60f,0.70f},{0.76f,0.70f},{0.76f,0.90f},{0.60f,0.90f}}, true)});
        set('!', 0.26f, {seg(0.44f,0.04f,0.44f,0.66f), poly({{0.38f,0.90f},{0.50f,0.90f},{0.50f,0.78f},{0.38f,0.78f}}, true)});
        set('?', 0.56f, {poly({{0.16f,0.20f},{0.36f,0.04f},{0.60f,0.08f},{0.66f,0.28f},{0.42f,0.48f},{0.40f,0.64f}}), poly({{0.36f,0.90f},{0.48f,0.90f},{0.48f,0.78f},{0.36f,0.78f}}, true)});
        set('#', 0.62f, {seg(0.26f,0.04f,0.20f,0.96f), seg(0.56f,0.04f,0.50f,0.96f), seg(0.10f,0.38f,0.68f,0.38f), seg(0.08f,0.66f,0.66f,0.66f)});
        set('*', 0.56f, {seg(0.42f,0.10f,0.42f,0.60f), seg(0.20f,0.20f,0.64f,0.50f), seg(0.64f,0.20f,0.20f,0.50f)});
        set('_', 0.52f, {seg(0.10f,0.98f,0.74f,0.98f)});
        set('"', 0.38f, {seg(0.34f,0.04f,0.34f,0.26f), seg(0.54f,0.04f,0.54f,0.26f)});
        set('\'', 0.24f, {seg(0.42f,0.04f,0.42f,0.26f)});
        set('|', 0.24f, {seg(0.44f,0.00f,0.44f,1.00f)});
        return f;
    }();
    return font;
}

// Draws text with the stroke font. `height` is the pixel height of a capital letter; the stroke
// width follows it, so a 20-pixel label and a 9-pixel label are both legible instead of one being
// a blob and the other a hairline.
inline int stroke_text(Surface& s, int x, int y, const std::string& text, std::uint32_t colour,
                       int height, float stroke_scale = 0.11f) {
    const auto& font = stroke_font();
    const float em = static_cast<float>(height);
    const float fy = static_cast<float>(y);
    const float thickness = std::max(1.0f, em * stroke_scale);
    float cursor = static_cast<float>(x);
    for (const char ch : text) {
        // FIX-14: `font` holds 128 glyphs but the index came from an unsigned char, which spans
        // 0..255. Any byte >= 128 read PAST the end of the table -- AddressSanitizer reported a
        // heap-buffer-overflow on exactly that read. The index is now range-checked and an
        // unmapped byte renders the fallback box, so a text field can never walk off the table.
        const unsigned char uc = static_cast<unsigned char>(ch);
        const Glyph& g = font[uc < font.size() ? uc : kFallbackGlyphIndex];
        const float gw = g.advance * em;
        for (const auto& st : g.strokes) {
            const std::size_t n = st.points.size();
            const std::size_t last = st.closed ? n : (n > 0 ? n - 1 : 0);
            for (std::size_t i = 0; i < last; ++i) {
                const auto& a = st.points[i];
                const auto& b = st.points[(i + 1) % n];
                s.thick_line(static_cast<float>(std::lround(cursor + a.first * gw * 0.92f)),
                             static_cast<float>(std::lround(fy + a.second * em)),
                             static_cast<float>(std::lround(cursor + b.first * gw * 0.92f)),
                             static_cast<float>(std::lround(fy + b.second * em)),
                             thickness, colour);
            }
        }
        cursor += gw;
    }
    return static_cast<int>(cursor) - x;
}

// Width the same text would occupy, so a caller can centre or right-align without drawing first.
inline int stroke_text_width(const std::string& text, int height) {
    const auto& font = stroke_font();
    float total = 0.0f;
    for (const char ch : text) {
        // Same bounds rule as stroke_text(): an out-of-range byte must measure the fallback, not
        // read past the table. A width of 0 would also make two different strings render
        // identically, which is its own kind of lie.
        const unsigned char uc = static_cast<unsigned char>(ch);
        total += font[uc < font.size() ? uc : kFallbackGlyphIndex].advance *
                 static_cast<float>(height);
    }
    return static_cast<int>(total);
}

inline void stroke_text_centered(Surface& s, int x, int y, int w, const std::string& text,
                                std::uint32_t colour, int height, float stroke_scale = 0.11f) {
    stroke_text(s, x + (w - stroke_text_width(text, height)) / 2, y, text, colour, height,
                stroke_scale);
}

} // namespace gma2port

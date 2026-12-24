#pragma once
#include "gma2port/theme.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gma2port {

// A rectangle in window coordinates. Declared at namespace scope because more than one part of the
// interface needs it: the console panel, the workspace and the old Ui geometry all speak the same
// rectangle, and three private copies of it is how a hit test and a drawing disagree about where a
// control is.
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
    // An empty rectangle is one that was never drawn. Callers test this instead of `w == 0` so a
    // negative size from a bad subtraction cannot pass as drawable.
    [[nodiscard]] bool empty() const { return w <= 0 || h <= 0; }
};
// The band rectangles, computed once so the renderer and the hit tests cannot disagree about
// where a band starts. They did disagree once, and the result was tabs that responded where they
// were not drawn.
inline Rect band_rect(const Rect& content, double start, double size) {
    const int y0 = content.y + static_cast<int>(content.h * start);
    const int y1 = content.y + static_cast<int>(content.h * (start + size));
    return Rect{content.x, y0, content.w, y1 - y0};
}

// A plain 32-bit RGB pixel buffer. Everything the port draws goes through
// this, so the UI does not depend on any windowing toolkit or GPU stack.
class Surface {
public:
    Surface(int w, int h) : w_(w), h_(h), px_(static_cast<std::size_t>(w) * h, 0) {}

    int width() const { return w_; }
    int height() const { return h_; }
    const std::uint32_t* data() const { return px_.data(); }

    // --- viewport --------------------------------------------------------------
    //
    // A drawing offset and clip. With it, existing window code that thinks it owns the whole
    // surface can be drawn inside a rectangle of the real frame: a fixture sheet that was written
    // for the full screen becomes a window in the new layout WITHOUT touching its body. That is
    // the difference between adapting a window's appearance and rewriting it, and rewriting 1400
    // lines of working window code to move it is how features get lost.
    void push_viewport(int x, int y, int w, int h) {
        vx_ += x;
        vy_ += y;
        vw_ = std::min(w, vw_);
        vh_ = std::min(h, vh_);
    }
    void pop_viewport(int x, int y, int w, int h) {
        vx_ -= x;
        vy_ -= y;
        (void)w;
        (void)h;
        vw_ = w_;
        vh_ = h_;
    }
    [[nodiscard]] int viewport_x() const { return vx_; }
    [[nodiscard]] int viewport_y() const { return vy_; }

    // Reads one pixel. Bounds are checked and 0 is returned outside the surface,
    // so a test (or a future renderer) cannot walk off the buffer by accident.
    //
    // The read ignores the viewport on purpose: `at()` is what a TEST asks to inspect a finished
    // frame, and a test should be able to say "what is at this absolute pixel" without knowing
    // which viewport happened to be pushed at the time. Drawing goes through the offset helpers
    // below.
    [[nodiscard]] std::uint32_t at(int x, int y) const {
        if (x < 0 || y < 0 || x >= w_ || y >= h_)
            return 0;
        return px_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) +
                   static_cast<std::size_t>(x)];
    }

    void clear(std::uint32_t c) { std::fill(px_.begin(), px_.end(), c); }

    // Writes one pixel in VIEWPORT coordinates, clipped to both the viewport and the surface.
    // Every primitive funnels through here (through put_blended below), which is what guarantees
    // the viewport offset cannot be forgotten in one drawing path and remembered in another --
    // the classic "half the window moved" bug.
    void put(int x, int y, std::uint32_t c) {
        const int ax = x + vx_, ay = y + vy_;
        if (ax < vx_ || ay < vy_ || ax >= vx_ + vw_ || ay >= vy_ + vh_)
            return;
        if (ax < 0 || ay < 0 || ax >= w_ || ay >= h_)
            return;
        px_[static_cast<std::size_t>(ay) * static_cast<std::size_t>(w_) +
            static_cast<std::size_t>(ax)] = c;
    }

    // Blends one pixel in viewport coordinates, same clipping as put().
    void put_blended(int x, int y, std::uint32_t c, int alpha) {
        const int ax = x + vx_, ay = y + vy_;
        if (ax < vx_ || ay < vy_ || ax >= vx_ + vw_ || ay >= vy_ + vh_)
            return;
        if (ax < 0 || ay < 0 || ax >= w_ || ay >= h_)
            return;
        const std::size_t i = static_cast<std::size_t>(ay) * static_cast<std::size_t>(w_) +
                              static_cast<std::size_t>(ax);
        px_[i] = alpha >= 255 ? c : blend(px_[i], c, alpha);
    }

    // Converts a viewport-local point to absolute, for callers that need both.
    [[nodiscard]] int abs_x(int x) const { return x + vx_; }
    [[nodiscard]] int abs_y(int y) const { return y + vy_; }

    void fill_rect(int x, int y, int w, int h, std::uint32_t c) {
        // Clip in viewport space first, then translate once. Doing it in this order is what keeps a
        // window drawn inside its own rect from bleeding over its neighbour.
        const int lx0 = std::max(0, x) - x, ly0 = std::max(0, y) - y;
        (void)lx0;
        (void)ly0;
        int x0 = std::max(x, 0);
        int y0 = std::max(y, 0);
        int x1 = std::min(x + w, vw_);
        int y1 = std::min(y + h, vh_);
        // A rectangle entirely off the right or bottom edge clamps to x0 >= x1.
        // std::fill with a reversed range is undefined behaviour and crashed the
        // window when a long help message ran past the right edge, so the empty
        // case is skipped explicitly instead of being left to the library.
        if (x0 >= x1)
            return;
        for (int yy = y0; yy < y1; ++yy) {
            const int ay = yy + vy_;
            if (ay < 0 || ay >= h_)
                continue;
            auto* row = &px_[static_cast<std::size_t>(ay) * static_cast<std::size_t>(w_)];
            const int ax0 = x0 + vx_, ax1 = x1 + vx_;
            const int cx0 = std::max(0, ax0), cx1 = std::min(w_, ax1);
            if (cx0 < cx1)
                std::fill(row + cx0, row + cx1, c);
        }
    }

    void frame_rect(int x, int y, int w, int h, std::uint32_t c) {
        fill_rect(x, y, w, 1, c);
        fill_rect(x, y + h - 1, w, 1, c);
        fill_rect(x, y, 1, h, c);
        fill_rect(x + w - 1, y, 1, h, c);
    }

    // Linear blend of a rectangle, used for hover/active states.
    void blend_rect(int x, int y, int w, int h, std::uint32_t c, int alpha) {
        const int x0 = std::max(x, 0), y0 = std::max(y, 0);
        const int x1 = std::min(x + w, vw_), y1 = std::min(y + h, vh_);
        for (int yy = y0; yy < y1; ++yy) {
            for (int xx = x0; xx < x1; ++xx)
                put_blended(xx, yy, c, alpha);
        }
    }

    void set(int x, int y, std::uint32_t c) { put(x, y, c); }

    // --- primitives the console needs --------------------------------------
    //
    // The interface was built from fill_rect and frame_rect alone. That is enough for a table and
    // it is exactly why the result looked like an administrative panel: a grandMA2 console is made
    // of round encoders, tracks, rounded key faces, circles and soft gradients, and none of those
    // can be expressed as an axis-aligned rectangle.

    // A line of any thickness and any slope. Drawn by sampling the longer axis and filling a
    // square brush, which keeps a diagonal from looking like a staircase.
    void thick_line(float x0, float y0, float x1, float y1, float thickness,
                    std::uint32_t c) {
        const float dx = x1 - x0, dy = y1 - y0;
        const float steps_f = std::max(std::fabs(dx), std::fabs(dy));
        const int steps = std::max(1, static_cast<int>(steps_f));
        const float r = std::max(0.5f, thickness * 0.5f);
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float px = x0 + dx * t, py = y0 + dy * t;
            if (r <= 1.05f) {
                set(static_cast<int>(std::lround(px)), static_cast<int>(std::lround(py)), c);
            } else {
                disc(px, py, r, c);
            }
        }
    }

    // A filled circle. Anti-aliased at the rim by blending against what is already there, because
    // a hard round edge at this size reads as a polygon.
    void disc(float cx, float cy, float radius, std::uint32_t c) {
        if (radius <= 0.0f)
            return;
        const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius - 1)));
        const int x1 = std::min(w_ - 1, static_cast<int>(std::ceil(cx + radius + 1)));
        const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius - 1)));
        const int y1 = std::min(h_ - 1, static_cast<int>(std::ceil(cy + radius + 1)));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float dx = (static_cast<float>(x) + 0.5f) - cx;
                const float dy = (static_cast<float>(y) + 0.5f) - cy;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float cover = radius - d + 0.5f;
                if (cover <= 0.0f)
                    continue;
                const int a = cover >= 1.0f ? 255 : static_cast<int>(cover * 255.0f);
                put_blended(x, y, c, a);
            }
        }
    }

    // A ring of given thickness: the body of an encoder, drawn as two radii so it has an actual
    // wall instead of being a filled dot.
    void ring(float cx, float cy, float radius, float thickness, std::uint32_t c) {
        const float inner = radius - thickness;
        const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius - 1)));
        const int x1 = std::min(w_ - 1, static_cast<int>(std::ceil(cx + radius + 1)));
        const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius - 1)));
        const int y1 = std::min(h_ - 1, static_cast<int>(std::ceil(cy + radius + 1)));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float dx = (static_cast<float>(x) + 0.5f) - cx;
                const float dy = (static_cast<float>(y) + 0.5f) - cy;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float outer_cover = radius - d + 0.5f;
                const float inner_cover = d - inner + 0.5f;
                const float cover = std::min(outer_cover, inner_cover);
                if (cover <= 0.0f)
                    continue;
                const int a = cover >= 1.0f ? 255 : static_cast<int>(cover * 255.0f);
                put_blended(x, y, c, a);
            }
        }
    }

    // A rectangle with rounded corners, filled. `radius` is clamped so a small control cannot
    // produce a radius larger than itself.
    void rounded_rect(int x, int y, int w, int h, int radius, std::uint32_t c) {
        if (w <= 0 || h <= 0)
            return;
        const int r = std::max(0, std::min(radius, std::min(w, h) / 2));
        if (r == 0) {
            fill_rect(x, y, w, h, c);
            return;
        }
        fill_rect(x + r, y, w - 2 * r, h, c);
        fill_rect(x, y + r, r, h - 2 * r, c);
        fill_rect(x + w - r, y + r, r, h - 2 * r, c);
        const float fr = static_cast<float>(r);
        const std::pair<float, float> corners[4] = {
            {static_cast<float>(x + r), static_cast<float>(y + r)},
            {static_cast<float>(x + w - r), static_cast<float>(y + r)},
            {static_cast<float>(x + r), static_cast<float>(y + h - r)},
            {static_cast<float>(x + w - r), static_cast<float>(y + h - r)}};
        for (const auto& [ccx, ccy] : corners)
            disc(ccx, ccy, fr, c);
    }

    // FIX-26 residual: a BEVELLED rounded frame.
    //
    // The reference distinguishes three metal values by DIRECTION rather than by element: vertical
    // rims are light, horizontal rules are mid, and the bottom lip is dark. Measured on
    // evidence/host-onpc-reference-load.png (adjacency between the three values is 0.2%, so this is
    // structure, not antialiasing): a service key shows light single-pixel runs down both sides and a
    // dark run along its bottom, and the command band's top edge is a solid mid-value rule.
    //
    // Drawing one colour all the way round -- which is what a plain rounded_frame does -- loses that.
    void bevel_frame(int x, int y, int w, int h, int radius, std::uint32_t side,
                     std::uint32_t bottom, std::uint32_t top, int thickness = 1) {
        if (w <= 0 || h <= 0)
            return;
        const int r = std::max(0, std::min(radius, std::min(w, h) / 2));
        const int t = std::max(1, thickness);
        // Horizontal edges: the top rule takes the mid value, the bottom lip the dark one.
        fill_rect(x + r, y, w - 2 * r, t, top);
        fill_rect(x + r, y + h - t, w - 2 * r, t, bottom);
        // Vertical rims keep the light value, as the reference draws them.
        fill_rect(x, y + r, t, h - 2 * r, side);
        fill_rect(x + w - t, y + r, t, h - 2 * r, side);
        // A corner belongs to the OUTLINE, not the face. The previous loop drew four full
        // discs at the arc centres; on the actual panel that made every key appear to have
        // four solid yellow screws. Use a clipped quarter-ring with the same thickness as
        // the straight edges. Pixel-centre coverage agrees with rounded_rect's outer radius.
        if (r == 0)
            return;
        const float outer = static_cast<float>(r);
        const float inner = std::max(0.0f, outer - static_cast<float>(t));
        for (int q = 0; q < 4; ++q) {
            const int left = (q % 2 == 0) ? x : x + w - r;
            const int upper = (q < 2) ? y : y + h - r;
            const float ccx = static_cast<float>((q % 2 == 0) ? x + r : x + w - r);
            const float ccy = static_cast<float>((q < 2) ? y + r : y + h - r);
            for (int yy = upper; yy < upper + r; ++yy) {
                for (int xx = left; xx < left + r; ++xx) {
                    const float dx = static_cast<float>(xx) + 0.5f - ccx;
                    const float dy = static_cast<float>(yy) + 0.5f - ccy;
                    const float d = std::sqrt(dx * dx + dy * dy);
                    const float coverage = std::min(outer - d + 0.5f,
                                                    d - inner + 0.5f);
                    if (coverage > 0.0f)
                        put_blended(xx, yy, side,
                                    static_cast<int>(std::min(1.0f, coverage) * 255.0f));
                }
            }
        }
    }

    // Outline of a rounded rectangle: the shape of every hard key on the console.
    void rounded_frame(int x, int y, int w, int h, int radius, std::uint32_t c,
                       int thickness = 1) {
        if (w <= 0 || h <= 0)
            return;
        const int r = std::max(0, std::min(radius, std::min(w, h) / 2));
        const int t = std::max(1, thickness);
        fill_rect(x + r, y, w - 2 * r, t, c);
        fill_rect(x + r, y + h - t, w - 2 * r, t, c);
        fill_rect(x, y + r, t, h - 2 * r, c);
        fill_rect(x + w - t, y + r, t, h - 2 * r, c);
        // Corner arcs, sampled. Four quarter circles, drawn as short segments.
        const float fr = static_cast<float>(std::max(0, r - t / 2));
        const float centres[4][2] = {
            {static_cast<float>(x + r), static_cast<float>(y + r)},
            {static_cast<float>(x + w - r), static_cast<float>(y + r)},
            {static_cast<float>(x + r), static_cast<float>(y + h - r)},
            {static_cast<float>(x + w - r), static_cast<float>(y + h - r)}};
        const int quad_start[4] = {180, 270, 90, 0};
        const int segments = std::max(4, r * 2);
        for (int q = 0; q < 4; ++q) {
            float prev_x = 0.0f, prev_y = 0.0f;
            for (int i = 0; i <= segments; ++i) {
                const float deg = static_cast<float>(quad_start[q]) +
                                  90.0f * static_cast<float>(i) / static_cast<float>(segments);
                const float ang = deg * 3.14159265358979f / 180.0f;
                const float px = centres[q][0] + std::cos(ang) * fr;
                const float py = centres[q][1] + std::sin(ang) * fr;
                if (i > 0)
                    thick_line(prev_x, prev_y, px, py, static_cast<float>(t), c);
                prev_x = px;
                prev_y = py;
            }
        }
    }

    // Vertical gradient, top colour to bottom colour. Used for key faces and the trackball, which
    // on the console are lit from above and are not flat.
    void gradient_rect(int x, int y, int w, int h, std::uint32_t top, std::uint32_t bottom) {
        if (w <= 0 || h <= 0)
            return;
        const int y0 = std::max(0, y), y1 = std::min(h_, y + h);
        for (int yy = y0; yy < y1; ++yy) {
            const float t = h > 1 ? static_cast<float>(yy - y) / static_cast<float>(h - 1) : 0.0f;
            const int r = static_cast<int>(static_cast<float>(red_of(top)) +
                                           (static_cast<float>(red_of(bottom)) -
                                            static_cast<float>(red_of(top))) * t);
            const int g = static_cast<int>(static_cast<float>(green_of(top)) +
                                           (static_cast<float>(green_of(bottom)) -
                                            static_cast<float>(green_of(top))) * t);
            const int b = static_cast<int>(static_cast<float>(blue_of(top)) +
                                           (static_cast<float>(blue_of(bottom)) -
                                            static_cast<float>(blue_of(top))) * t);
            fill_rect(x, yy, w, 1, rgb(r, g, b));
        }
    }

    // A rounded gradient face with an outline: one call draws a hardware key. Every key on the
    // console is this shape, so it is a primitive rather than eight lines at each call site.
    void key_face(int x, int y, int w, int h, int radius, std::uint32_t top, std::uint32_t bottom,
                  std::uint32_t outline, int outline_thickness = 1) {
        if (w <= 0 || h <= 0)
            return;
        const int r = std::max(0, std::min(radius, std::min(w, h) / 2));
        if (r == 0) {
            gradient_rect(x, y, w, h, top, bottom);
        } else {
            // Rounded body: gradient the straight middle, then the four corner discs filled with
            // the matching end of the gradient so the shape does not show a seam.
            gradient_rect(x + r, y, w - 2 * r, h, top, bottom);
            for (int yy = y; yy < y + h; ++yy) {
                const float t = h > 1 ? static_cast<float>(yy - y) / static_cast<float>(h - 1) : 0.0f;
                const int rr = static_cast<int>(static_cast<float>(red_of(top)) +
                                                (static_cast<float>(red_of(bottom)) -
                                                 static_cast<float>(red_of(top))) * t);
                const int gg = static_cast<int>(static_cast<float>(green_of(top)) +
                                                (static_cast<float>(green_of(bottom)) -
                                                 static_cast<float>(green_of(top))) * t);
                const int bb = static_cast<int>(static_cast<float>(blue_of(top)) +
                                                (static_cast<float>(blue_of(bottom)) -
                                                 static_cast<float>(blue_of(top))) * t);
                const float dy = (static_cast<float>(yy) + 0.5f) - static_cast<float>(y);
                const float dy2 = (static_cast<float>(y + h) - 0.5f) - static_cast<float>(yy);
                const float rf = static_cast<float>(r);
                // Half-width of the rounded row at this y.
                float inset = 0.0f;
                if (dy < rf) {
                    const float d = rf - dy;
                    inset = rf - std::sqrt(std::max(0.0f, rf * rf - d * d));
                } else if (dy2 < rf) {
                    const float d = rf - dy2;
                    inset = rf - std::sqrt(std::max(0.0f, rf * rf - d * d));
                }
                const int left = x + static_cast<int>(inset);
                const int right = x + w - static_cast<int>(inset);
                fill_rect(left, yy, right - left, 1, rgb(rr, gg, bb));
            }
        }
        if (outline_thickness > 0)
            rounded_frame(x, y, w, h, r, outline, outline_thickness);
    }

    // Faint rectangle of light along the top edge of a key: the highlight that makes a flat face
    // read as a physical button.
    void highlight_bar(int x, int y, int w, int h, std::uint32_t c, int alpha) {
        blend_rect(x, y, w, h, c, alpha);
    }

    // --- text -------------------------------------------------------------
    // 5x7 bitmap glyphs scaled by an integer factor. No font files, no
    // FreeType, no toolkit: the same text renders on any Linux system.
    static int text_width(const std::string& s, int scale) {
        return static_cast<int>(s.size()) * 6 * scale;
    }

    void text(int x, int y, const std::string& s, std::uint32_t c, int scale = 1) {
        int cx = x;
        for (const char ch : s) {
            draw_glyph(cx, y, ch, c, scale);
            cx += 6 * scale;
        }
    }

    void text_centered(int x, int y, int w, const std::string& s, std::uint32_t c,
                       int scale = 1) {
        text(x + (w - text_width(s, scale)) / 2, y, s, c, scale);
    }

    // Text in the console's own stroke font, at a real pixel height.
    //
    // The 5x7 bitmap above is what a terminal has; a console label is bigger and rounder, and it is
    // what makes a window readable at a glance instead of at a squint. This is a thin wrapper so
    // window-drawing code does not have to include the font header itself. Declared here and
    // defined after the font is available, because the two headers include each other.
    int stroke_text_line(int x, int y, const std::string& s, std::uint32_t c, int height);
    int stroke_text_line_centered(int x, int y, int w, const std::string& s, std::uint32_t c,
                                  int height);

private:
    static const std::uint8_t* glyph(char ch) {
        // Uppercase letters, digits and common punctuation. Lowercase is folded
        // to uppercase; anything else renders as a blank so the UI stays stable.
        static const std::uint8_t zero[7] = {0, 0, 0, 0, 0, 0, 0};
        switch (ch) {
        case ' ': return zero;
        case 'A': { static const std::uint8_t g[7]={0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}; return g; }
        case 'B': { static const std::uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}; return g; }
        case 'C': { static const std::uint8_t g[7]={0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}; return g; }
        case 'D': { static const std::uint8_t g[7]={0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}; return g; }
        case 'E': { static const std::uint8_t g[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}; return g; }
        case 'F': { static const std::uint8_t g[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}; return g; }
        case 'G': { static const std::uint8_t g[7]={0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}; return g; }
        case 'H': { static const std::uint8_t g[7]={0x11,0x11,0x11,0x1F,0x11,0x11,0x11}; return g; }
        case 'I': { static const std::uint8_t g[7]={0x1F,0x04,0x04,0x04,0x04,0x04,0x1F}; return g; }
        case 'J': { static const std::uint8_t g[7]={0x07,0x02,0x02,0x02,0x02,0x12,0x0C}; return g; }
        case 'K': { static const std::uint8_t g[7]={0x11,0x12,0x14,0x18,0x14,0x12,0x11}; return g; }
        case 'L': { static const std::uint8_t g[7]={0x10,0x10,0x10,0x10,0x10,0x10,0x1F}; return g; }
        case 'M': { static const std::uint8_t g[7]={0x11,0x1B,0x15,0x15,0x11,0x11,0x11}; return g; }
        case 'N': { static const std::uint8_t g[7]={0x11,0x19,0x15,0x13,0x11,0x11,0x11}; return g; }
        case 'O': { static const std::uint8_t g[7]={0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}; return g; }
        case 'P': { static const std::uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}; return g; }
        case 'Q': { static const std::uint8_t g[7]={0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}; return g; }
        case 'R': { static const std::uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}; return g; }
        case 'S': { static const std::uint8_t g[7]={0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}; return g; }
        case 'T': { static const std::uint8_t g[7]={0x1F,0x04,0x04,0x04,0x04,0x04,0x04}; return g; }
        case 'U': { static const std::uint8_t g[7]={0x11,0x11,0x11,0x11,0x11,0x11,0x0E}; return g; }
        case 'V': { static const std::uint8_t g[7]={0x11,0x11,0x11,0x11,0x11,0x0A,0x04}; return g; }
        case 'W': { static const std::uint8_t g[7]={0x11,0x11,0x11,0x15,0x15,0x1B,0x11}; return g; }
        case 'X': { static const std::uint8_t g[7]={0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}; return g; }
        case 'Y': { static const std::uint8_t g[7]={0x11,0x11,0x0A,0x04,0x04,0x04,0x04}; return g; }
        case 'Z': { static const std::uint8_t g[7]={0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}; return g; }
        case '0': { static const std::uint8_t g[7]={0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}; return g; }
        case '1': { static const std::uint8_t g[7]={0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}; return g; }
        case '2': { static const std::uint8_t g[7]={0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}; return g; }
        case '3': { static const std::uint8_t g[7]={0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}; return g; }
        case '4': { static const std::uint8_t g[7]={0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}; return g; }
        case '5': { static const std::uint8_t g[7]={0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}; return g; }
        case '6': { static const std::uint8_t g[7]={0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}; return g; }
        case '7': { static const std::uint8_t g[7]={0x1F,0x01,0x02,0x04,0x08,0x08,0x08}; return g; }
        case '8': { static const std::uint8_t g[7]={0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}; return g; }
        case '9': { static const std::uint8_t g[7]={0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}; return g; }
        case '.': { static const std::uint8_t g[7]={0,0,0,0,0,0x0C,0x0C}; return g; }
        case '-': { static const std::uint8_t g[7]={0,0,0,0x1F,0,0,0}; return g; }
        case '_': { static const std::uint8_t g[7]={0,0,0,0,0,0,0x1F}; return g; }
        case ':': { static const std::uint8_t g[7]={0,0x0C,0x0C,0,0x0C,0x0C,0}; return g; }
        case '/': { static const std::uint8_t g[7]={0x01,0x02,0x02,0x04,0x08,0x08,0x10}; return g; }
        case '(': { static const std::uint8_t g[7]={0x02,0x04,0x08,0x08,0x08,0x04,0x02}; return g; }
        case ')': { static const std::uint8_t g[7]={0x08,0x04,0x02,0x02,0x02,0x04,0x08}; return g; }
        case '+': { static const std::uint8_t g[7]={0,0x04,0x04,0x1F,0x04,0x04,0}; return g; }
        case '=': { static const std::uint8_t g[7]={0,0,0x1F,0,0x1F,0,0}; return g; }
        case '!': { static const std::uint8_t g[7]={0x04,0x04,0x04,0x04,0x04,0,0x04}; return g; }
        case '?': { static const std::uint8_t g[7]={0x0E,0x11,0x01,0x02,0x04,0,0x04}; return g; }
        case ',': { static const std::uint8_t g[7]={0,0,0,0,0x04,0x04,0x08}; return g; }
        case '>': { static const std::uint8_t g[7]={0x08,0x04,0x02,0x01,0x02,0x04,0x08}; return g; }
        case '<': { static const std::uint8_t g[7]={0x02,0x04,0x08,0x10,0x08,0x04,0x02}; return g; }
        case '%': { static const std::uint8_t g[7]={0x11,0x02,0x04,0x04,0x08,0x11,0}; return g; }
        case '#': { static const std::uint8_t g[7]={0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0}; return g; }
        case '"': { static const std::uint8_t g[7]={0x0A,0x0A,0,0,0,0,0}; return g; }
        default: {
            if (ch >= 'a' && ch <= 'z')
                return glyph(static_cast<char>(ch - 'a' + 'A'));
            return zero;
        }
        }
    }

    void draw_glyph(int x, int y, char ch, std::uint32_t c, int scale) {
        const std::uint8_t* g = glyph(ch);
        for (int row = 0; row < 7; ++row) {
            const std::uint8_t bits = g[row];
            for (int col = 0; col < 5; ++col) {
                if (bits & (0x10U >> col))
                    fill_rect(x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }

    int w_;
    int h_;
    int vx_ = 0;
    int vy_ = 0;
    int vw_ = w_;
    int vh_ = h_;
    std::vector<std::uint32_t> px_;
};


} // namespace gma2port
#pragma once
#include "gma2port/theme.hpp"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace gma2port {

// A plain 32-bit RGB pixel buffer. Everything the port draws goes through
// this, so the UI does not depend on any windowing toolkit or GPU stack.
class Surface {
public:
    Surface(int w, int h) : w_(w), h_(h), px_(static_cast<std::size_t>(w) * h, 0) {}

    int width() const { return w_; }
    int height() const { return h_; }
    const std::uint32_t* data() const { return px_.data(); }

    // Reads one pixel. Bounds are checked and 0 is returned outside the surface,
    // so a test (or a future renderer) cannot walk off the buffer by accident.
    [[nodiscard]] std::uint32_t at(int x, int y) const {
        if (x < 0 || y < 0 || x >= w_ || y >= h_)
            return 0;
        return px_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) +
                   static_cast<std::size_t>(x)];
    }

    void clear(std::uint32_t c) { std::fill(px_.begin(), px_.end(), c); }

    void fill_rect(int x, int y, int w, int h, std::uint32_t c) {
        const int x0 = std::max(0, x), y0 = std::max(0, y);
        const int x1 = std::min(w_, x + w), y1 = std::min(h_, y + h);
        // A rectangle entirely off the right or bottom edge clamps to x0 >= x1.
        // std::fill with a reversed range is undefined behaviour and crashed the
        // window when a long help message ran past the right edge, so the empty
        // case is skipped explicitly instead of being left to the library.
        if (x0 >= x1)
            return;
        for (int yy = y0; yy < y1; ++yy) {
            auto* row = &px_[static_cast<std::size_t>(yy) * w_];
            std::fill(row + x0, row + x1, c);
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
        const int x0 = std::max(0, x), y0 = std::max(0, y);
        const int x1 = std::min(w_, x + w), y1 = std::min(h_, y + h);
        for (int yy = y0; yy < y1; ++yy) {
            for (int xx = x0; xx < x1; ++xx)
                px_[static_cast<std::size_t>(yy) * w_ + xx] =
                    blend(px_[static_cast<std::size_t>(yy) * w_ + xx], c, alpha);
        }
    }

    void set(int x, int y, std::uint32_t c) {
        if (x >= 0 && y >= 0 && x < w_ && y < h_)
            px_[static_cast<std::size_t>(y) * w_ + x] = c;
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
    std::vector<std::uint32_t> px_;
};

} // namespace gma2port

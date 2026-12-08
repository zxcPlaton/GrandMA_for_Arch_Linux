#pragma once
#include <cstdint>

namespace gma2port {

// Colours measured from a real grandMA2 onPC window capture
// (evidence/wine-onpc-dxvk-resized.png), not invented.
// The capture was RGB; these are the exact dominant values.
struct Theme {
    // Window and panels
    std::uint32_t background = 0x1A1A1A; // (26,26,26)  60.6% of the window
    std::uint32_t panel = 0x303030;      // (48,48,48)  panel faces
    std::uint32_t panel_dark = 0x282828; // (40,40,40)  inset areas
    std::uint32_t well = 0x000000;       // (0,0,0)     screens and inputs
    // (80,80,80) is the window frame line measured on a real onPC; it is the only grey that
    // separates one window from the next, and it is much brighter than the (40,40,40) faces.
    std::uint32_t frame = 0x505050;

    // grandMA accent: the orange used for the active/selected state
    std::uint32_t accent = 0xE8A901;      // (232,169,1)
    std::uint32_t accent_dark = 0xA27501; // (162,117,1)
    std::uint32_t accent_dim = 0xA5780E;  // (165,120,14)

    // Text
    std::uint32_t text = 0xEDEDED;
    std::uint32_t text_dim = 0x7B7B7B; // (123,123,123)
    std::uint32_t text_muted = 0x535353;

    // Semantic states used by the console UI
    std::uint32_t ok = 0x4C9A4C;
    std::uint32_t warn = 0xC08020;

    // Metrics, proportional to the capture (957x565 half-scale of 1914x1130).
    int title_bar = 26;
    int status_bar = 22;
    int command_bar = 34;
    int button_height = 22;
    int gap = 2;
};

inline std::uint32_t rgb(int r, int g, int b) {
    return (static_cast<std::uint32_t>(r) << 16) | (static_cast<std::uint32_t>(g) << 8) |
           static_cast<std::uint32_t>(b);
}

inline int red_of(std::uint32_t c) { return static_cast<int>((c >> 16) & 0xFF); }
inline int green_of(std::uint32_t c) { return static_cast<int>((c >> 8) & 0xFF); }
inline int blue_of(std::uint32_t c) { return static_cast<int>(c & 0xFF); }

// Blends src over dst with 0..255 alpha.
inline std::uint32_t blend(std::uint32_t dst, std::uint32_t src, int alpha) {
    const int inv = 255 - alpha;
    const int r = (red_of(src) * alpha + red_of(dst) * inv) / 255;
    const int g = (green_of(src) * alpha + green_of(dst) * inv) / 255;
    const int b = (blue_of(src) * alpha + blue_of(dst) * inv) / 255;
    return rgb(r, g, b);
}

} // namespace gma2port

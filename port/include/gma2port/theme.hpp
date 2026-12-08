#pragma once
#include <cstdint>

namespace gma2port {

// The console's colours, measured rather than chosen.
//
// Two captures were measured. Scr/cap A (evidence/wine-onpc-ui-2026-12-06.png, 676x400) and the
// user's own full-size capture (Screenshot_284.png, 1919x1145) agree on the dominant values, which
// is why they are trusted:
//
//     rgb(0,0,0)      41.8%   window BODIES, key faces, the screen itself
//     rgb(26,26,26)   24.7%   chrome: title bars, the frame around the screen
//     rgb(48,48,48)    0.7%   a few raised panel faces
//     rgb(80,80,80)    0.6%   the thin line that separates one window from the next
//
// The first version of this file had those numbers right and applied them upside down: every
// window body was filled with the panel grey and black was kept for thin insets. That single
// inversion is why the port looked like a settings dialog. A console is a black screen with a few
// grey controls on it, not a grey dialog with a black inset.
struct Theme {
    // --- surfaces ---------------------------------------------------------------
    std::uint32_t background = 0x1A1A1A; // (26,26,26)   chrome, title bars
    std::uint32_t panel = 0x303030;      // (48,48,48)   raised faces
    std::uint32_t panel_dark = 0x282828; // (40,40,40)   recessed faces
    std::uint32_t well = 0x000000;       // (0,0,0)      window bodies, key faces
    std::uint32_t frame = 0x505050;      // (80,80,80)   window separating line

    // --- the console's own accent colours ---------------------------------------
    //
    // Measured from the original's control surfaces: keys are BLACK with a thin GOLD outline, and
    // gold is also the colour of an active value. The port's earlier solid orange key fill came
    // from a thumbnail of the reference and matched 0.01% of the real frame -- it was inferred, not
    // measured, and this is what it should have been.
    std::uint32_t accent = 0xE8A901;      // (232,169,1)  bright gold: active value, lit key text
    std::uint32_t accent_dark = 0xA27501; // (162,117,1)  gold outline / dim gold
    std::uint32_t accent_dim = 0x6A5208;  // deep gold for an inactive outline on black
    std::uint32_t gold_face = 0x2A2205;   // the near-black gold tint of a lit key's face

    // Key faces: a key is a dark rounded slab with a gradient, not a flat square. The two ends are
    // what make it read as a physical button under a light.
    std::uint32_t key_top = 0x3C3C3C;
    std::uint32_t key_bottom = 0x222222;
    std::uint32_t key_outline = 0x7A5E10;  // gold-grey hairline
    std::uint32_t key_text = 0xE0E0E0;

    // --- semantic colours measured on the original ------------------------------
    std::uint32_t tab_green = 0x2E6B2E;    // attribute tab outline (Dimmer..Shapers)
    std::uint32_t tab_green_lit = 0x6FCF6F;
    std::uint32_t title_blue = 0x1B3A5C;   // working-window title bar
    std::uint32_t title_blue_text = 0xBFD8EE;
    std::uint32_t command_teal = 0x0E3B3B; // the command line's field
    std::uint32_t command_text = 0x4FE0D8;
    std::uint32_t trackball = 0xC8A227;    // the yellow ball

    // --- text -------------------------------------------------------------------
    std::uint32_t text = 0xEDEDED;
    std::uint32_t text_dim = 0x9A9A9A;
    std::uint32_t text_muted = 0x606060;
    std::uint32_t text_black = 0x101010;

    // Semantic states used by the console UI
    std::uint32_t ok = 0x4C9A4C;
    std::uint32_t warn = 0xC08020;

    // --- metrics ----------------------------------------------------------------
    //
    // At 1600x950 the original's hardware keys are about 60x55 pixels and its text is comfortably
    // readable. These are that layout expressed as fractions and minimums so it scales to any
    // window instead of being pinned to one resolution.
    int title_bar = 26;
    int status_bar = 22;
    int command_bar = 34;   // kept for callers that still ask; the new command line is taller
    int button_height = 22;
    int gap = 2;

    // The split the user described and the capture shows: the working area takes most of the
    // width and the physical console sits to its right.
    static constexpr double kWorkspaceFraction = 0.58;
    static constexpr double kConsoleFraction = 0.42;

    // Hardware key metrics at the reference resolution, scaled by the console panel's own size.
    static constexpr int kKeyW = 60;
    static constexpr int kKeyH = 55;
    static constexpr int kKeyRadius = 5;
    static constexpr int kKeyTextH = 15;   // stroke-font height inside a key
    static constexpr int kLabelH = 15;     // a normal label
    static constexpr int kSmallLabelH = 11;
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

// Darkens a colour towards black by `percent` (0..100). Used to build a key's gradient from one
// base colour, so a caller names the key's colour once instead of two hex values that can drift.
inline std::uint32_t shade(std::uint32_t c, int percent) {
    const int keep = 100 - (percent < 0 ? 0 : (percent > 100 ? 100 : percent));
    return rgb(red_of(c) * keep / 100, green_of(c) * keep / 100, blue_of(c) * keep / 100);
}

// Lightens towards white by `percent`.
inline std::uint32_t tint(std::uint32_t c, int percent) {
    const int p = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    return rgb(red_of(c) + (255 - red_of(c)) * p / 100,
               green_of(c) + (255 - green_of(c)) * p / 100,
               blue_of(c) + (255 - blue_of(c)) * p / 100);
}

} // namespace gma2port

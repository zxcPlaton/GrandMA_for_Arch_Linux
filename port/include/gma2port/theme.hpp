#pragma once
#include <cstdint>

namespace gma2port {
// Default anchor is before the navigation rail. A user-dragged panel may
// travel over the ENTIRE physical client, as measured in the original.
// Normalized moved position is independent of the stored working workspace.
struct CommandOverlayPlacement { bool moved=false; double x=0.0, y=0.0; };

// The console's colours, measured rather than chosen.
//
// Two captures were measured. A 676x400 onPC capture (its raw file was removed with the superseded
// Wine route) and the user's own full-size capture (Screenshot_284.png, 1919x1145) agree on the
// dominant values, which is why they are trusted:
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
    //
    // The operator gave exact values for these and they agree with the measured capture, so they
    // are used as given rather than re-derived.
    // FIX-26: the audit sampled the reference's dominant background at #1A1A1A, not #191919.
    // One unit per channel is invisible individually, but it is the value that appears in
    // every flat interior, so the whole screen was very slightly off the measured colour.
    std::uint32_t background = 0x1A1A1A; // #1A1A1A  sampled dominant background
    std::uint32_t panel = 0x303030;
    std::uint32_t panel_dark = 0x282828;
    std::uint32_t well = 0x000000;
    std::uint32_t frame = 0x3A3A3A;

    // --- the console's own accent colours ---------------------------------------
    std::uint32_t accent = 0xFFFF00;      // #FFFF00  an ACTIVE label
    // Cue Colors (manual key_ws_colors_cue): magenta = a tracked value from a selected executor,
    // cyan = an altered value in the active cue. Distinct from `accent` (yellow = programmer/active).
    std::uint32_t cue_tracked = 0xFF00FF; // magenta, tracked value from a selected executor
    std::uint32_t cue_altered = 0x00FFFF; // cyan, altered value in the active cue
    // FIX-26 residual: this is the field that actually paints most key/panel outlines -- the
    // earlier pass changed `key_outline`, which only the dialog headers read, and a pixel probe then
    // showed 11389 outline pixels still in the GUESSED colour while the measured one appeared ZERO
    // times. #B88D00 does not occur in the reference at all (see the metal census below).
    std::uint32_t accent_dark = 0xE8A901; // #E8A901  measured dominant reference metal
    std::uint32_t accent_dim = 0x6A5208;
    std::uint32_t gold_face = 0x2A2205;

    // A key is a NEARLY BLACK slab with a gold hairline. The earlier grey gradient was the single
    // biggest reason the panel still read as a web form: 72 grey tiles in a grid.
    // FIX-26: reference key faces sample as TRUE BLACK #000000, not #050505. Kept distinct
    // from `well`, which is also black but is a well rather than a key.
    std::uint32_t key_face = 0x000000;
    std::uint32_t key_face_lit = 0x2E2A10; // a lit key keeps its gold tint, not a grey fill
    // FIX-26 residual: #B88D00 was a guess and does not occur in the reference AT ALL. Measured over
    // the whole reference client (34413 warm-metal pixels), the outline palette is three distinct
    // values, not one antialiased colour -- they are only adjacent 3.1% of the time, so this is real
    // structure and not edge blending:
    //     #E8A901 9608 px (27.9%)   #BF8D06 7607 px (22.1%)   #BA8701 4331 px (12.6%)
    // The dominant one is used for the general key outline. The other two are genuinely different
    // outline values, but the report does not say WHICH control gets which, so assigning them per
    // element would be invention; only the dominant is adopted.
    std::uint32_t key_outline = 0xE8A901;
    // The reference uses THREE metal values, and measurement shows they are not antialiasing of one
    // colour nor a decorative palette -- they are a consistent BEVEL, each with a structural job:
    //
    //   #E8A901  VERTICAL rims      (a key's left/right edges, drawn as a run of single pixels)
    //   #BF8D06  HORIZONTAL rules   (the long lines above/below bands, e.g. the command band's top
    //                                edge is a solid horizontal run of this value at y557..560)
    //   #BA8701  BOTTOM edges       (the lower lip of a raised control, e.g. y459 of a service key)
    //
    // Measured adjacency between the three values is only 0.2%, so they are NOT edge blending; and
    // each one dominates a different band (command line 71% mid, layer bar 38% dark, tab strip 65%
    // light), which is the bevel signature. Applying only the lightest globally -- what the previous
    // pass did -- flattened the reference's raised look into one colour.
    static constexpr std::uint32_t kRefMetalMid = 0xBF8D06;   // horizontal rules
    static constexpr std::uint32_t kRefMetalDark = 0xBA8701;  // bottom lips
    std::uint32_t key_text = 0xB5B5B5;
    std::uint32_t key_text_lit = 0xFFFF00;

    // --- semantic colours measured on the original ------------------------------
    std::uint32_t tab_outline = 0x7FBF7F;   // light green hairline around every attribute tab
    std::uint32_t tab_selected = 0x4A5A46;  // grey-green face of the chosen tab
    std::uint32_t tab_green = 0x2E6B2E;
    std::uint32_t tab_green_lit = 0x6FCF6F;
    // FIX-26: the reference Stage title samples as #00007F. The old #103A64 was a guess at
    // "saturated navy" and is visibly lighter and greener than the measured value.
    std::uint32_t title_blue = 0x00007F;    // #00007F  sampled Stage title
    std::uint32_t title_blue_text = 0xCFE2F5;
    std::uint32_t command_teal = 0x0E3B3B;
    std::uint32_t command_text = 0x4FE0D8;
    // FIX-22 residual: measured, not guessed. The reference trackball's core samples #F7CB00 at its
    // centre (946,762 with the disc spanning x869..984), and its bright-yellow component resolves as a
    // compact 50x51 disc rather than a diffuse glow. #D8B22E was noticeably duller and browner than
    // the "bright yellow" the audit describes.
    std::uint32_t trackball = 0xF7CB00;

    // --- text -------------------------------------------------------------------
    std::uint32_t text = 0xEDEDED;
    std::uint32_t text_dim = 0x9A9A9A;
    std::uint32_t text_muted = 0x606060;
    std::uint32_t text_black = 0x101010;

    // Semantic states used by the console UI
    std::uint32_t ok = 0x4C9A4C;
    std::uint32_t warn = 0xC08020;
    // §F2 gives the Mini Executor title five distinct colours. Red and dark red were absent, and a
    // state without its own colour must borrow one from another state -- which is exactly how two
    // different states end up looking identical.
    std::uint32_t exec_assign = 0xC02020; // RED: Assign Menu open
    std::uint32_t exec_editor = 0x701010; // DARK RED: temporary sequence editor open

    // --- metrics ----------------------------------------------------------------
    //
    // At 1600x950 the original's hardware keys are about 60x55 pixels and its text is comfortably
    // readable. These are that layout expressed as fractions and minimums so it scales to any
    // window instead of being pinned to one resolution.
    // Native single-window presentation: editable numbered/external screens
    // devote the upper area to the user's windows; command screen retains its measured layout.
    bool expanded_workspace=false;
    // Keep an explicit screen number: Screen 2's encoder strip and Screens
    // 3/4's two playback rows are different controls, not one scaled canvas.
    int workspace_screen=1;
    int button_page_number=1; // painted number; addressing is owned by the bank
    bool attribute_context=true; // no imaginary feature groups on an empty rig
    void set_workspace_screen(int n) { workspace_screen=n; expanded_workspace=(n>=2 && n<=6)||external_playback(); }
    // Full physical executor banks are presentation modes local to ANY host
    // (legacy field name retained for renderer/tests); not external clients.
    int extern_playback_bank=0; // 0=ordinary workspace, 1=1..15, 2=16..30
    void set_executor_bank(int bank){extern_playback_bank=(bank==1||bank==2)?bank:0;set_workspace_screen(workspace_screen);}
    unsigned open_numbered_mask=0; // bit n = public screen n has an open window
    [[nodiscard]] bool external_screen() const { return expanded_workspace && (workspace_screen==5 || workspace_screen==6); }
    [[nodiscard]] bool external_playback() const { return workspace_screen>=1&&workspace_screen<=6&&(extern_playback_bank==1 || extern_playback_bank==2); }
    [[nodiscard]] bool command_hosted_bank() const {return workspace_screen==1&&external_playback();}
    [[nodiscard]] bool numbered_playback() const { return external_playback()||(expanded_workspace&&(workspace_screen==3||workspace_screen==4)); }
    [[nodiscard]] bool encoder_screen() const { return expanded_workspace && workspace_screen==2&&!external_playback(); }
    // Reference 3.9.63.11 at client 1920x1111: 1877px of desk before the
    // right black margin. At narrower aspect ratios reclaim that margin.
    [[nodiscard]] int active_width(int width,int height) const {
        if(!reference_chrome || width<=0 || height<=0) return width;
        const int cap=external_screen()?static_cast<int>(static_cast<long long>(height)*1266/789):
                                         static_cast<int>(static_cast<long long>(height)*1877/1111);
        return (cap<width && cap>0) ? cap : width;
    }
    // Full-height external grids have different measured proportions from
    // screens 2–4 (15x10 vs 16x8 cells).
    [[nodiscard]] int user_grid_width(int active) const {return command_hosted_bank()?view_rail_right(active):(external_screen()?active*1083/1266:active*1622/1877);}
    [[nodiscard]] int view_rail_right(int active) const {return external_screen()?active*1195/1266:active*1778/1877;}
    // Floating Command Overlay is independent of all base geometry and the
    // host's temporary full executor bank. The flag is presentation-only.
    bool command_wing_open=false;
    CommandOverlayPlacement command_overlay_placement{};
    int title_bar = 26;
    int status_bar = 22;

    // The executable opts into the reference client layout at startup. The
    // raw Theme's diagnostic variant remains available explicitly; in it the
    // internal title and protocol footer reclaim space of their own.
    bool reference_chrome = false;

    // Apply the mode. ONE function, so the renderer, the hit tests and the offscreen probe cannot
    // disagree about which bands exist -- two copies of this rule is how a control ends up drawn
    // but dead.
    void set_reference_chrome(bool on) {
        reference_chrome = on;
        // 26px internal show title and 22px footer, both absent in the reference client.
        title_bar = on ? 0 : 26;
        status_bar = on ? 0 : 22;
    }
    int command_bar = 34;   // kept for callers that still ask; the new command line is taller
    int button_height = 22;
    int gap = 2;

    // The reference layout at 1600x950, as fractions so it scales instead of being pinned to one
    // resolution. The numbers in the comments are the operator's coordinates.
    static constexpr double kWorkspaceFraction = 0.58; // 0..930 of 1600
    static constexpr double kConsoleFraction = 0.42;   // 930..1600

    static constexpr int kKeyW = 60;
    static constexpr int kKeyH = 55;
    static constexpr int kKeyRadius = 5;
    static constexpr int kKeyTextH = 15;   // 14..16 px at 1600x950, as asked
    static constexpr int kLabelH = 15;
    static constexpr int kSmallLabelH = 11;

    // Vertical bands of the workspace, as fractions of the content height. Derived from the
    // operator's Y coordinates (25..295 attributes, 295..635 windows, 635..670 command line,
    // 670..855 two executor rows, 855..950 executor keys) over a 925-pixel content height.
    static constexpr double kAttrBand = 0.292;    // 270/925
    static constexpr double kWindowBand = 0.368;  // 340/925
    // ~31px at 1280x800, the reference height. The old 0.038 measured 28px, which made the
    // prompt, the typed text and the status share a band three pixels too short for
    // legible descenders.
    static constexpr double kCommandBand = 0.042; //  calibrated: 31px at 1280x800
    static constexpr double kExecBand = 0.200;    // 185/925
    static constexpr double kExecKeyBand = 0.102;

    // Reference-calibrated pixel metrics. The fractions above reproduce the BANDS, but three
    // controls were sized from those bands and came out far too small: the audit measured tabs and
    // layer buttons at 12px where the reference has ~40 and ~38, and encoder discs at 141px where
    // the reference is ~100.
    //
    // These are expressed at the reference client width 1368 and scaled by width, so they hold
    // their proportion at any window size instead of being pinned to one resolution. Scaling by
    // WIDTH rather than height is deliberate: a wide short window must not shrink the tab strip to
    // nothing, and the reference normalisation the audit used is also width-based.
    static constexpr int kRefWidth = 1368;
    static constexpr int kRefTabH = 41;     // reference attribute tab strip
    static constexpr int kRefLayerH = 38;   // reference layer button bar
    static constexpr int kRefEncoderD = 100; // reference encoder disc diameter
    static constexpr int kRefLampMargin = 47; // leading lamp margin before the first tab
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

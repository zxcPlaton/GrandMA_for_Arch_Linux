#pragma once
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <cstddef>
#include <string>

namespace gma2port {

// The working half of the console: everything left of the hardware panel.
//
// From the top down this is what an operator looks at:
//
//   attribute tabs      Dimmer Position Gobo Color Beam Focus Control Shapers
//   layer buttons       Value Layer, Eff.Layer, Value, Fade, Delay, Align, MAtricks, Special
//   the attribute bar   four encoders with their current attribute and a Normal/Fine/Ultra
//   the window area     whatever working windows are open (fixture sheet, cue sheet, DMX, ...)
//   the command line    the teal field the desk is driven from
//   the executor grid   numbered cells with state and buttons, then their row of keys
//
// The layout is computed from the panel's own rectangle, so the whole thing scales with the
// window instead of being pinned to one resolution.
class Workspace {
public:
    // --- attribute tabs ------------------------------------------------------------
    // The eight attribute groups on the desk. Selecting one changes which attributes the encoders
    // address; the names are the console's own, not invented.
    static constexpr std::size_t kTabCount = 8;
    static const char* tab_label(std::size_t i);
    static Rect tab_rect(int width, int height, const Theme& t, std::size_t i);
    static int tab_at(int width, int height, const Theme& t, int px, int py);

    // --- layer buttons --------------------------------------------------------------
    static constexpr std::size_t kLayerCount = 8;
    static const char* layer_label(std::size_t i);
    static Rect layer_rect(int width, int height, const Theme& t, std::size_t i);
    static int layer_at(int width, int height, const Theme& t, int px, int py);

    // --- encoders ------------------------------------------------------------------
    static constexpr std::size_t kEncoderCount = 4;
    // The knob disc itself (the part you grab), and its two hit halves for turning down/up.
    static Rect encoder_rect(int width, int height, const Theme& t, std::size_t i);
    static int encoder_at(int width, int height, const Theme& t, int px, int py);
    // Which direction a press on the knob means: -1 down, +1 up, 0 when it is not a knob press.
    // The knob is split through its centre: the left half turns down, the right half turns up.
    static int encoder_direction(int width, int height, const Theme& t, int px, int py);
    // The fine-precision switch beside each encoder.
    static Rect encoder_precision_rect(int width, int height, const Theme& t, std::size_t i);

    // --- the window area ------------------------------------------------------------
    static Rect window_area_rect(int width, int height, const Theme& t);
    // Title strip of the whole window area, and of one window inside it.
    static Rect window_title_rect(int width, int height, const Theme& t, std::size_t index,
                                  std::size_t count);
    static Rect window_body_rect(int width, int height, const Theme& t, std::size_t index,
                                 std::size_t count);
    // Which window inside the area is at this point, or -1.
    static int window_at(int width, int height, const Theme& t, std::size_t count, int px, int py);

    // --- the command line -----------------------------------------------------------
    static Rect command_rect(int width, int height, const Theme& t);

    // --- the executor grid ----------------------------------------------------------
    static constexpr std::size_t kExecutorCells = 10;
    static Rect executor_cell_rect(int width, int height, const Theme& t, std::size_t i);
    static int executor_cell_at(int width, int height, const Theme& t, int px, int py);
    // The row of executor keys under the cells (Go, Flash, ...). Drawn as part of the grid.
    static Rect executor_key_rect(int width, int height, const Theme& t, std::size_t i,
                                  std::size_t key);

    // --- drawing --------------------------------------------------------------------
    struct EncoderView {
        const char* attribute = "PAN";
        int value = 0;          // 0..255 as drawn on the ring
        int precision = 0;      // 0 Normal, 1 Fine, 2 Ultra
    };
    struct ExecutorView {
        const char* number = "";
        const char* label = "";
        int level = 0;          // 0..100
        bool running = false;
    };

    static void render(Surface& s, int width, int height, const Theme& t,
                       std::size_t active_tab, std::size_t active_layer,
                       const EncoderView* encoders, std::size_t encoder_count,
                       const std::string& command_text, const std::string& response,
                       bool response_ok, const ExecutorView* executors, std::size_t exec_count,
                       const char* const* window_titles, std::size_t window_count,
                       std::size_t focused_window);
};

} // namespace gma2port

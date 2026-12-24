// Playback window types (A8).
//
// grandMA2 has THREE separate window types here, and the spec is explicit that merging them into one
// "universal Playback table" is wrong:
//
//   Playback Big      large cells, a group per block
//   Playback Small    the same data at a smaller cell size
//   Action Buttons    buttons without faders, with a Direct Action switch
//
// They differ in what a cell DOES, not only in how big it is drawn, so they are three types rather
// than one type with a zoom factor. Collapsing them would give the Action Buttons a fader and the
// Playback Big a Direct Action toggle, neither of which exists on the desk.
//
// The spec also forbids giving every cell an unconditional Go: on Action Buttons with Direct Action
// OFF a cell is for reading state and reaching settings, and pressing it must NOT start the executor.
#ifndef GMA2PORT_PLAYBACK_WINDOW_HPP
#define GMA2PORT_PLAYBACK_WINDOW_HPP

#include <cstddef>
#include <string>

namespace gma2port {

enum class PlaybackWindowKind { PlaybackBig, PlaybackSmall, ActionButtons };
constexpr std::size_t kPlaybackWindowKindCount = 3;
const char* playback_window_name(PlaybackWindowKind k);

// Channel Faders modes (A8). These decide whether the channel faders of the show are shown at all.
enum class ChannelFaderMode { Auto, Forced, Never };
constexpr std::size_t kChannelFaderModeCount = 3;
const char* channel_fader_mode_name(ChannelFaderMode m);

// Fader Executors and Button Executors each choose their own page source.
enum class PageSource { Floating, SelectPage };
constexpr std::size_t kPageSourceCount = 2;
const char* page_source_name(PageSource p);

// Executor groups are shown in blocks of five (A8: "Группы исполнителей разделены на блоки по 5").
constexpr std::size_t kExecutorBlockSize = 5;

// Per-window settings. Playback Big and Playback Small hold the same settings; Action Buttons adds
// Direct Action and does not use the fader modes.
struct PlaybackWindowSettings {
    ChannelFaderMode channel_faders = ChannelFaderMode::Auto;
    PageSource fader_page_source = PageSource::Floating;
    PageSource button_page_source = PageSource::Floating;
    // Only meaningful for a fixed page source. 1-based, like the page a user types.
    int fader_page = 1;
    int button_page = 1;
    // Action Buttons only. False = cells report state and open settings; true = a press runs the
    // assigned action.
    bool direct_action = false;
};

// True when a press on a cell of this kind actually runs something. This is the function that stops
// "every cell gets a Go": on Action Buttons with Direct Action off, and on a fader cell, a press does
// not start a sequence.
bool playback_press_runs(PlaybackWindowKind kind, const PlaybackWindowSettings& s);

// Which page a window's cells come from, resolving Floating to the live current page. Keeping this
// in one place is what stops a Floating window from drawing one page and acting on another.
int playback_effective_page(PlaybackWindowKind kind, const PlaybackWindowSettings& s,
                            bool fader_executors, int current_page);

// How many blocks of five the grid is divided into for `count` executors. Rounding UP, because a
// partial block is still a block and dropping it would hide the last executors of the show.
std::size_t playback_block_count(std::size_t count);

// Settings that do not exist for a kind are REFUSED rather than silently stored: a Playback Small
// window has no Direct Action, so setting one would be a value nobody reads.
struct PlaybackSetResult {
    bool ok = false;
    std::string message;
};
PlaybackSetResult playback_set_channel_faders(PlaybackWindowKind kind, PlaybackWindowSettings& s,
                                              ChannelFaderMode m);
PlaybackSetResult playback_set_direct_action(PlaybackWindowKind kind, PlaybackWindowSettings& s,
                                             bool on);

// §A8/#20-22: the cell grid the THREE playback windows draw and the click handler hit-tests. One
// geometry source: the renderer paints playback_cell_rect(), and a press resolves through
// playback_cell_at() which inverts the SAME rows, including the 3 px gap between blocks of five.
struct PlaybackCellGrid {
    int cols = 1;
    int cell_w = 70;
    int pitch_x = 74;
    int cell_h = 30;
    int top = 16; // y offset of the first row below the window heading
};
[[nodiscard]] PlaybackCellGrid playback_cell_grid(int body_w, PlaybackWindowKind kind);
struct PlaybackCellRect {
    int x = 0, y = 0, w = 0, h = 0;
};
// How many cells one page of a playback window holds (the renderer draws 15: three blocks of five).
constexpr std::size_t kPlaybackPageCells = 15;
// Independent port's flat bank mapping: two 15-slot banks per logical page.
// Native numbering/assignment records are not yet decoded.
constexpr std::size_t kPlaybackSlotsPerPage = 2 * kPlaybackPageCells;
inline std::size_t playback_slot(std::size_t page_zero, bool bank_two, std::size_t local) {
    return page_zero * kPlaybackSlotsPerPage + (bank_two ? kPlaybackPageCells : 0) + local;
}

// First executor index shown on `page` (1-based). One geometry for the renderer and the press.
[[nodiscard]] std::size_t playback_page_first(int page);
// Height in pixels of the filled part of a fader track `track_h` tall at `level` (0..1), clamped.
// 0% fills nothing and 100% fills the whole track, so the bar can show both ends honestly.
[[nodiscard]] int playback_fader_fill(int track_h, double level);
// The button strip at the top of a fader-window cell. A press here runs the executor; the rest of
// the cell is the fader/status body and is NOT a Go.
struct PlaybackCellButton {
    int x = 0, y = 0, w = 0, h = 0;
};
[[nodiscard]] PlaybackCellButton playback_cell_button(const PlaybackCellRect& r);
[[nodiscard]] bool playback_cell_in_button(const PlaybackCellRect& r, int px, int py);
// Rect of the Direct Action toggle drawn in an Action Buttons window header (right-aligned).
struct PlaybackHeaderToggle { int x = 0, y = 0, w = 0, h = 0; };
[[nodiscard]] PlaybackHeaderToggle playback_direct_action_rect(int body_x, int body_y, int body_w);
[[nodiscard]] bool playback_direct_action_at(int body_x, int body_y, int body_w, int px, int py);
// Absolute rect of cell `index` inside a body at (body_x, body_y, body_w). Empty (w=0) when the
// cell falls outside body_h.
[[nodiscard]] PlaybackCellRect playback_cell_rect(int body_x, int body_y, int body_w, int body_h,
                                                  PlaybackWindowKind kind, std::size_t index);
// Index of the cell under (px, py), or -1 outside every drawn cell.
[[nodiscard]] int playback_cell_at(int body_x, int body_y, int body_w, int body_h,
                                   PlaybackWindowKind kind, std::size_t count, int px, int py);
// True when px lies in the middle third of a cell body (the documented way into the executor
// editor on the desk, §B1).
[[nodiscard]] bool playback_cell_middle(const PlaybackCellRect& r, int px);

} // namespace gma2port

#endif

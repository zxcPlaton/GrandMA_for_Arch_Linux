#pragma once
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <algorithm>
#include <cstddef>
#include <string>

// §A2/A3 Tools: ScrollBar horizontal / ScrollBar vertical. Official help (key_of_sheet_options_tools):
// "ScrollBar horizontal is an option in Fixture, Content, Executor, and Tracking Sheets. With this
// option it is possible to turn on or off the horizontal scroll bar at the bottom of the sheet. The
// scroll bar is only visible if it is needed. ScrollBar vertical is an option in Channel, DMX,
// Fixture, Content, Executor, and Tracking Sheets ... at the right side of the sheet. The scroll bar
// is only visible if it is needed."
//
// ONE geometry for drawing, hit-testing and dragging: a scrollbar drawn at one rectangle and
// clickable at another is the exact defect this module exists to prevent. The visibility rule is
// the manual's: drawn and clickable only when content overflow (total > visible).
namespace gma2port {

struct ScrollBarRect {
    Rect track;   // the whole bar
    Rect thumb;   // the draggable thumb inside the track
    int  total = 0;
    int  visible = 0;
};

constexpr int kScrollBarThickness = 10; // px; the track along the right/bottom edge

// True when the bar is drawn/clickable: content does not fit (manual: "only visible if it is
// needed").
[[nodiscard]] bool scrollbar_needed(int total, int visible);

// Vertical bar at the right edge of a body; horizontal bar at its bottom edge.
[[nodiscard]] ScrollBarRect scrollbar_vertical_rect(int body_x, int body_y, int body_w, int body_h,
                                                    int total, int visible, int scroll);
[[nodiscard]] ScrollBarRect scrollbar_horizontal_rect(int body_x, int body_y, int body_w,
                                                      int body_h, int total, int visible,
                                                      int scroll);

enum class ScrollBarHit { None, Thumb, BeforeThumb, AfterThumb };
[[nodiscard]] ScrollBarHit scrollbar_hit(const ScrollBarRect& r, bool vertical, int px, int py);

// New scroll offset after a click on the track: one viewport step before/after the thumb, clamped
// to [0, max(0, total-visible)]. Returns -1 for Thumb/None (the caller keeps its offset; Thumb
// starts a drag).
[[nodiscard]] int scrollbar_click_scroll(const ScrollBarRect& r, ScrollBarHit hit, bool vertical);
// New scroll offset after dragging the thumb by `delta_px` from `start_scroll`. The thumb tracks
// the pointer one-to-one (track travel / scroll travel ratio), clamped to the scroll range.
[[nodiscard]] int scrollbar_drag_scroll(const ScrollBarRect& r, bool vertical, int start_scroll,
                                        int delta_px);

// Paint the bar: track in the frame colour, thumb in accent metal. Nothing is painted when the bar
// is not needed, so a scrollbar appears exactly when the sheet can scroll.
void draw_scrollbar(Surface& s, const Theme& t, const ScrollBarRect& r, bool vertical);

} // namespace gma2port

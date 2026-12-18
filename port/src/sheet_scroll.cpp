#include "gma2port/sheet_scroll.hpp"

#include <algorithm>
#include <cmath>

namespace gma2port {

bool scrollbar_needed(int total, int visible) { return visible > 0 && total > visible; }

ScrollBarRect scrollbar_vertical_rect(int bx, int by, int bw, int bh, int total, int visible,
                                      int scroll) {
    ScrollBarRect r;
    r.total = total;
    r.visible = visible;
    r.track = Rect{bx + bw - kScrollBarThickness, by, kScrollBarThickness, std::max(0, bh)};
    if (!scrollbar_needed(total, visible)) {
        r.thumb = Rect{};
        return r;
    }
    const int track_len = r.track.h;
    const int thumb_len = std::max(12, track_len * std::max(1, visible) / std::max(1, total));
    const int max_scroll = std::max(0, total - visible);
    const int clamped = std::max(0, std::min(scroll, max_scroll));
    const int thumb_y = r.track.y + (track_len - thumb_len) * clamped / std::max(1, max_scroll);
    r.thumb = Rect{r.track.x, thumb_y, kScrollBarThickness, thumb_len};
    return r;
}

ScrollBarRect scrollbar_horizontal_rect(int bx, int by, int bw, int bh, int total, int visible,
                                        int scroll) {
    ScrollBarRect r;
    r.total = total;
    r.visible = visible;
    r.track = Rect{bx, by + bh - kScrollBarThickness, std::max(0, bw), kScrollBarThickness};
    if (!scrollbar_needed(total, visible)) {
        r.thumb = Rect{};
        return r;
    }
    const int track_len = r.track.w;
    const int thumb_len = std::max(12, track_len * std::max(1, visible) / std::max(1, total));
    const int max_scroll = std::max(0, total - visible);
    const int clamped = std::max(0, std::min(scroll, max_scroll));
    const int thumb_x = r.track.x + (track_len - thumb_len) * clamped / std::max(1, max_scroll);
    r.thumb = Rect{thumb_x, r.track.y, thumb_len, kScrollBarThickness};
    return r;
}

ScrollBarHit scrollbar_hit(const ScrollBarRect& r, bool vertical, int px, int py) {
    if (r.track.empty() || r.thumb.empty())
        return ScrollBarHit::None;
    if (!r.track.contains(px, py))
        return ScrollBarHit::None;
    if (r.thumb.contains(px, py))
        return ScrollBarHit::Thumb;
    if (vertical)
        return py < r.thumb.y ? ScrollBarHit::BeforeThumb : ScrollBarHit::AfterThumb;
    return px < r.thumb.x ? ScrollBarHit::BeforeThumb : ScrollBarHit::AfterThumb;
}

int scrollbar_click_scroll(const ScrollBarRect& r, ScrollBarHit hit, bool vertical) {
    (void)vertical;
    if (hit != ScrollBarHit::BeforeThumb && hit != ScrollBarHit::AfterThumb)
        return -1; // Thumb/None: the caller keeps its offset (Thumb starts a drag)
    const int page = std::max(1, r.visible);
    return hit == ScrollBarHit::BeforeThumb ? -page : page;
}

int scrollbar_drag_scroll(const ScrollBarRect& r, bool vertical, int start_scroll, int delta_px) {
    const int track_len = vertical ? r.track.h : r.track.w;
    const int thumb_len = vertical ? r.thumb.h : r.thumb.w;
    const int travel = track_len - thumb_len;
    const int max_scroll = std::max(0, r.total - r.visible);
    if (travel <= 0 || max_scroll <= 0)
        return 0;
    // The thumb travels `travel` px while the view scrolls `max_scroll` rows: scale the pointer
    // delta by that ratio so the thumb tracks the pointer.
    const double scaled = static_cast<double>(delta_px) * max_scroll / travel;
    return std::max(0, std::min(start_scroll + static_cast<int>(std::lround(scaled)), max_scroll));
}

void draw_scrollbar(Surface& s, const Theme& t, const ScrollBarRect& r, bool vertical) {
    (void)vertical;
    if (r.track.empty() || r.thumb.empty())
        return;
    s.fill_rect(r.track.x, r.track.y, r.track.w, r.track.h, t.frame);
    s.fill_rect(r.thumb.x, r.thumb.y, r.thumb.w, r.thumb.h, t.accent_dark);
}

} // namespace gma2port

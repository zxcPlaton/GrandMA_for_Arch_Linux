#include "gma2port/window_layout.hpp"

#include <algorithm>

namespace gma2port {

const WindowFrame& WindowLayout::frame(std::size_t i) const {
    static const WindowFrame kEmpty{};
    return i < frames_.size() ? frames_[i] : kEmpty;
}

void WindowLayout::reset(int area_x, int area_y, int area_w, int area_h, std::size_t count) {
    frames_.clear();
    exact_.clear();
    if (count == 0 || area_w <= 0 || area_h <= 0)
        return;
    // The even grid this port already drew: equal columns, one title row, bodies to the bottom.
    const int col_w = area_w / static_cast<int>(count);
    const int gap = std::max(1, col_w / 60);
    frames_.reserve(count);
    exact_.assign(count,false);
    for (std::size_t i = 0; i < count; ++i) {
        WindowFrame f;
        f.x = area_x + static_cast<int>(i) * col_w + gap;
        f.y = area_y;
        f.w = std::max(kMinWindowW, col_w - 2 * gap);
        // Leave vertical slack. A frame filling the whole band can be dragged sideways but never
        // down: the placement clamp immediately pulls it back to the top, so the vertical half of
        // the move gesture is dead. 4/5 of the band still reads as a tiled window and gives the
        // operator somewhere to drag it.
        f.h = std::max(kMinWindowH, area_h * 4 / 5);
        frames_.push_back(f);
    }
    dragging_ = false;
    drag_index_ = -1;
}

void WindowLayout::set_frame(std::size_t i, Rect r, Rect area) {
    if (i >= frames_.size())
        return;
    exact_[i]=false;
    WindowFrame& f = frames_[i];
    f.x = r.x;
    f.y = r.y;
    f.w = r.w;
    f.h = r.h;
    // Clamp to the minimum size first, then to the area. A window may not be smaller than the
    // minimum (it would become unusable) nor stick out of the workspace (it would be unreachable).
    if (f.w < kMinWindowW)
        f.w = kMinWindowW;
    if (f.h < kMinWindowH)
        f.h = kMinWindowH;
    if (area.w > 0 && f.w > area.w)
        f.w = area.w;
    if (area.h > 0 && f.h > area.h)
        f.h = area.h;
    if (area.w > 0) {
        if (f.x < area.x)
            f.x = area.x;
        if (f.x + f.w > area.x + area.w)
            f.x = area.x + area.w - f.w;
    }
    if (area.h > 0) {
        if (f.y < area.y)
            f.y = area.y;
        if (f.y + f.h > area.y + area.h)
            f.y = area.y + area.h - f.h;
    }
}

bool WindowLayout::set_frame_exact(std::size_t i, Rect r, Rect area) {
    if(i>=frames_.size()||r.empty()||area.empty()||r.x<area.x||r.y<area.y||
       static_cast<long long>(r.x)+r.w>static_cast<long long>(area.x)+area.w||
       static_cast<long long>(r.y)+r.h>static_cast<long long>(area.y)+area.h)return false;
    frames_[i]={r.x,r.y,r.w,r.h};exact_[i]=true;return true;
}

// Scales every frame from `old_area` into `new_area` by FRACTION, then clamps it inside the new area
// through set_frame(). A degenerate old area (zero width or height) cannot be scaled from, so the
// frames are laid out fresh -- refusing to divide by zero is not a nicety here.
void WindowLayout::recontain(Rect old_area, Rect new_area) {
    if (old_area.w <= 0 || old_area.h <= 0 || new_area.w <= 0 || new_area.h <= 0)
        return;
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        const WindowFrame& src = frames_[i];
        // Relative position and size as fractions of the OLD workspace, then projected onto the new
        // one. Integer maths throughout: rounding to the nearest pixel is what keeps a frame from
        // drifting by a pixel on every resize.
        const int rx = src.x - old_area.x;
        const int ry = src.y - old_area.y;
        WindowFrame dst;
        dst.x = new_area.x + (rx * new_area.w + old_area.w / 2) / old_area.w;
        dst.y = new_area.y + (ry * new_area.h + old_area.h / 2) / old_area.h;
        dst.w = (src.w * new_area.w + old_area.w / 2) / old_area.w;
        dst.h = (src.h * new_area.h + old_area.h / 2) / old_area.h;
        Rect r{dst.x, dst.y, dst.w, dst.h};
        // set_frame clamps to the minimum size AND inside the new area, so no frame can end up
        // outside the workspace or too small to use. Doing it through set_frame keeps ONE clamping
        // rule rather than a second copy that could disagree with the drag path.
        if(exact_[i]){
            const int right=new_area.x+((rx+src.w)*new_area.w+old_area.w/2)/old_area.w;
            const int bottom=new_area.y+((ry+src.h)*new_area.h+old_area.h/2)/old_area.h;
            r.w=right-r.x;r.h=bottom-r.y;
            if(!set_frame_exact(i,r,new_area))set_frame(i,r,new_area);
        }else set_frame(i, r, new_area);
    }
}

Rect WindowLayout::title_rect(std::size_t i, int title_h) const {
    const WindowFrame& f = frame(i);
    if (f.empty() || title_h <= 0)
        return Rect{};
    return Rect{f.x, f.y, f.w, std::min(title_h, f.h)};
}

Rect WindowLayout::corner_rect(std::size_t i, int grip) const {
    const WindowFrame& f = frame(i);
    if (f.empty() || grip <= 0)
        return Rect{};
    const int g = std::min(grip, std::min(f.w, f.h));
    return Rect{f.x + f.w - g, f.y + f.h - g, g, g};
}

int WindowLayout::title_at(int px, int py, int title_h) const {
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        const Rect r = title_rect(i, title_h);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

int WindowLayout::corner_at(int px, int py, int grip) const {
    // Corners are checked before titles: a small window's corner can overlap its own title strip, and
    // the corner is the smaller, more deliberate target.
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        const Rect r = corner_rect(i, grip);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

int WindowLayout::body_at(int px, int py) const {
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        if (frames_[i].contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

void WindowLayout::apply_drag(std::size_t i, DragMode mode, int press_x, int press_y, int dx,
                              int dy, Rect area, int title_h, int grip) {
    // press_x/press_y/title_h/grip are part of the gesture signature for callers that need them, but
    // every branch below works from the delta and the captured origin.
    (void)press_x;
    (void)press_y;
    (void)title_h;
    (void)grip;
    // Idle is the explicit release/cancel boundary; the next gesture on
    // the same frame starts from its current geometry, not an earlier drag.
    if(mode==DragMode::Idle){dragging_=false;drag_index_=-1;return;}
    if(i>=frames_.size())return;
    // The origin is captured once per gesture. Without this, each event would move the window by the
    // whole delta again and the window would run away from the pointer.
    if (!dragging_ || drag_index_ != static_cast<int>(i)) {
        drag_origin_ = frames_[i];
        dragging_ = true;
        drag_index_ = static_cast<int>(i);
    }
    WindowFrame f = drag_origin_;
    if (mode == DragMode::Move) {
        // The title strip is what was grabbed, so the window follows the pointer directly.
        f.x = drag_origin_.x + dx;
        f.y = drag_origin_.y + dy;
        set_frame(i, f.rect(), area);
    } else {
        // Resize from the bottom-right corner: the top-left edge stays put.
        const int min_w = std::min(kMinWindowW, area.w > 0 ? area.w : kMinWindowW);
        const int min_h = std::min(kMinWindowH, area.h > 0 ? area.h : kMinWindowH);
        f.w = std::max(min_w, drag_origin_.w + dx);
        f.h = std::max(min_h, drag_origin_.h + dy);
        set_frame(i, f.rect(), area);
    }
}

bool is_empty_workspace(const WindowLayout& layout, Rect area, int px, int py) {
    if (area.empty() || !area.contains(px, py))
        return false;
    return layout.body_at(px, py) < 0;
}

Rect empty_window_region(const WindowLayout& layout,Rect area,int px,int py,int min_w,int min_h){
    if(area.empty()||!area.contains(px,py)||min_w<=0||min_h<=0)return {};
    std::vector<int> xs{area.x,area.x+area.w},ys{area.y,area.y+area.h};
    for(std::size_t n=0;n<layout.size();++n){
      const auto f=layout.frame(n);if(f.empty())continue;
      xs.push_back(std::clamp(f.x,area.x,area.x+area.w));
      xs.push_back(std::clamp(f.x+f.w,area.x,area.x+area.w));
      ys.push_back(std::clamp(f.y,area.y,area.y+area.h));
      ys.push_back(std::clamp(f.y+f.h,area.y,area.y+area.h));
    }
    Rect best{};long long size=0;
    for(int left:xs)for(int right:xs){
      if(left>px||right<=px||right-left<min_w)continue;
      for(int top:ys)for(int bottom:ys){
        if(top>py||bottom<=py||bottom-top<min_h)continue;
        bool overlap=false;
        for(std::size_t n=0;n<layout.size();++n){
          const auto f=layout.frame(n);if(f.empty())continue;
          overlap|=left<f.x+f.w&&right>f.x&&top<f.y+f.h&&bottom>f.y;
        }
        const long long candidate=static_cast<long long>(right-left)*(bottom-top);
        if(!overlap&&candidate>size){best={left,top,right-left,bottom-top};size=candidate;}
      }
    }
    return best;
}
} // namespace gma2port

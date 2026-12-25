#pragma once
// Free-floating window frames: the geometry that moving and resizing a working window needs.
//
// Section A of the spec is explicit that the universal right-click menu with Close/Move/Resize/
// Options must NOT exist. Instead:
//
//   - dragging the BLUE TITLE moves the window
//   - dragging the BOTTOM-RIGHT CORNER resizes it
//   - the yellow ball opens that window's Sheet Options (a separate concern, already implemented)
//   - clicking an empty part of the workspace opens Create Basic Window
//
// The working windows used to be laid out ONLY as an even grid derived from the count, so a window
// had no position or size of its own and could not be moved at all. This type gives each window a
// real frame, keeps it inside the workspace, and makes the three gestures above hit-testable.
#include "gma2port/surface.hpp"
#include <cstddef>
#include <vector>

namespace gma2port {

struct WindowFrame {
    int x = 0, y = 0, w = 0, h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
    Rect rect() const { return Rect{x, y, w, h}; }
    bool contains(int px, int py) const {
        return !empty() && px >= x && px < x + w && py >= y && py < y + h;
    }
};

// The smallest frame that can still show a title and one row of content. Resizing is clamped to it
// rather than allowed to collapse to nothing, which would leave an unreachable window behind.
constexpr int kMinWindowW = 90;
constexpr int kMinWindowH = 56;

// Where a drag started, so a gesture is interpreted the same way from press to release.
enum class DragMode { Idle, Move, Resize };

class WindowLayout {
public:
    // Lays `count` windows out in the given workspace area, as the even grid this port had before,
    // so the default appearance does not change.
    void reset(int area_x, int area_y, int area_w, int area_h, std::size_t count);

    std::size_t size() const { return frames_.size(); }
    const WindowFrame& frame(std::size_t i) const;
    // Keeps a frame inside `area` and no smaller than the minimum. Applied after every move/resize,
    // so a window can never be dragged out of reach -- which is the failure mode that makes a
    // floating window unusable.
    void set_frame(std::size_t i, Rect r, Rect area);
    // Imported grid cells can be smaller than the port's normal drag minimum.
    bool set_frame_exact(std::size_t i, Rect r, Rect area);
    [[nodiscard]] bool frame_exact(std::size_t i) const{return i<exact_.size()&&exact_[i];}

    // Re-fits every frame from an OLD workspace area into a NEW one, keeping each window's position
    // and size as a FRACTION of the workspace. This is what a window resize has to do.
    //
    // Without it, `ConfigureNotify` only recreated the image and the frames kept their ABSOLUTE
    // coordinates: at 640x480 the bodies started at y=246 and ran THROUGH the command line and the
    // executor cards, and at 1600x1000 they stopped short of the encoders -- measured, not inferred.
    // Scaling by fraction preserves whatever arrangement the operator dragged, which a `reset()`
    // would throw away ("my windows jump back" is the same complaint).
    void recontain(Rect old_area, Rect new_area);

    // The title strip of a window: drag here to MOVE.
    Rect title_rect(std::size_t i, int title_h) const;
    // The bottom-right corner grip: drag here to RESIZE.
    Rect corner_rect(std::size_t i, int grip) const;

    // Which window's title is under the point (-1 when none).
    int title_at(int px, int py, int title_h) const;
    // Which window's corner grip is under the point (-1 when none).
    int corner_at(int px, int py, int grip) const;
    // Which window body is under the point (-1 when none).
    int body_at(int px, int py) const;

    // Applies a drag step. `dx`/`dy` are the total delta from the press point, not per-event, so
    // a fast drag and a slow one land in the same place.
    void apply_drag(std::size_t i, DragMode mode, int press_x, int press_y, int dx, int dy,
                    Rect area, int title_h, int grip);

private:
    std::vector<WindowFrame> frames_;
    std::vector<bool> exact_;
    // The frame as it was when the drag started, so dragging is absolute rather than cumulative.
    WindowFrame drag_origin_{};
    bool dragging_ = false;
    int drag_index_ = -1;
};

// True when the point is inside the workspace area but on no window: the condition for
// Create Basic Window. Kept as a free function so the "empty space" rule is testable without a
// window system, and so the renderer and the click handler cannot disagree about what is empty.
bool is_empty_workspace(const WindowLayout& layout, Rect area, int px, int py);
// Largest axis-aligned free region containing the click. Returns empty when a
// full usable window cannot fit; never overlaps or mutates existing frames.
Rect empty_window_region(const WindowLayout& layout,Rect area,int px,int py,int min_w,int min_h);


} // namespace gma2port

// Floating window frames: dragging the title moves, dragging the corner resizes, and a window can
// never be dragged out of reach or collapsed to nothing.
//
// The spec's section A replaces the universal right-click menu with exactly these gestures. Before
// this, windows were an even grid derived from the count, so there was no per-window position to drag
// at all -- the menu was the only thing that could have "moved" a window, which is why the spec bans
// it as a substitute.
#include "gma2port/window_layout.hpp"
#include <cassert>
#include <cstdio>

using namespace gma2port;

namespace {
constexpr int kAreaX = 8, kAreaY = 300, kAreaW = 700, kAreaH = 400;
const Rect kArea{kAreaX, kAreaY, kAreaW, kAreaH};
WindowLayout make(std::size_t n) {
    WindowLayout l;
    l.reset(kAreaX, kAreaY, kAreaW, kAreaH, n);
    return l;
}
} // namespace

int main() {
    // Each gesture is absolute within itself, additive across presses even
    // if the screen's layout was parked and restored between them.
    { WindowLayout first;Rect area{0,0,800,400};first.reset(0,0,800,400,2);
      const auto initial=first.frame(0);first.apply_drag(0,DragMode::Move,20,20,20,8,area,18,8);
      first.apply_drag(0,DragMode::Idle,0,0,0,0,area,18,8);auto parked=first;
      parked.apply_drag(0,DragMode::Move,40,28,10,7,area,18,8);
      assert(parked.frame(0).x==initial.x+30&&parked.frame(0).y==initial.y+15); }
    // --- the default layout is the even grid this port already drew -------------------------
    {
        const auto l = make(3);
        assert(l.size() == 3);
        for (std::size_t i = 0; i < 3; ++i) {
            const auto& f = l.frame(i);
            assert(!f.empty());
            assert(f.y == kAreaY);
            assert(f.x >= kAreaX);
            assert(f.x + f.w <= kAreaX + kAreaW);
        }
        // No overlap horizontally.
        for (std::size_t i = 1; i < 3; ++i)
            assert(l.frame(i).x >= l.frame(i - 1).x + l.frame(i - 1).w);
        std::printf("ok: three windows lay out as a non-overlapping grid\n");
    }

    // --- dragging the title MOVES the window ------------------------------------------------
    {
        auto l = make(2);
        // The default frame fills the whole area height, so it could not move DOWN without the
        // placement clamp. Shrink it first, which is what a resized window looks like anyway.
        l.set_frame(0, Rect{kAreaX + 10, kAreaY + 10, 200, 150}, kArea);
        const auto before = l.frame(0);
        const int press_x = before.x + 20, press_y = before.y + 5;
        // Absolute delta from the press point, applied in one step.
        l.apply_drag(0, DragMode::Move, press_x, press_y, 100, 50, kArea, 18, 10);
        const auto after = l.frame(0);
        assert(after.x == before.x + 100);
        assert(after.y == before.y + 50);
        assert(after.w == before.w && after.h == before.h);
        std::printf("ok: dragging the title moves the window and keeps its size\n");
    }

    // --- a drag is ABSOLUTE, not cumulative -------------------------------------------------
    // Re-applying the same total delta must not compound: a fast drag and a slow drag that end at the
    // same pointer position must leave the window in the same place.
    {
        auto l = make(2);
        const auto before = l.frame(0);
        for (int step = 10; step <= 100; step += 10)
            l.apply_drag(0, DragMode::Move, before.x + 20, before.y + 5, step, 0, kArea, 18, 10);
        assert(l.frame(0).x == before.x + 100);
        std::printf("ok: a drag applied in ten steps equals the same drag in one step\n");
    }

    // --- dragging the CORNER resizes, top-left stays put ------------------------------------
    {
        auto l = make(2);
        // Shrink first: a frame that already fills the area cannot grow by 60 without the clamp.
        l.set_frame(1, Rect{kAreaX + 350, kAreaY + 10, 150, 120}, kArea);
        const auto before = l.frame(1);
        const Rect grip = l.corner_rect(1, 10);
        assert(!grip.empty());
        l.apply_drag(1, DragMode::Resize, grip.x + 5, grip.y + 5, 60, 40, kArea, 18, 10);
        const auto after = l.frame(1);
        assert(after.x == before.x);
        assert(after.y == before.y);
        assert(after.w == before.w + 60);
        assert(after.h == before.h + 40);
        std::printf("ok: the corner grip resizes from the bottom right, anchor unchanged\n");
    }

    // --- a window cannot be collapsed to nothing --------------------------------------------
    {
        auto l = make(1);
        const auto before = l.frame(0);
        l.apply_drag(0, DragMode::Resize, 0, 0, -100000, -100000, kArea, 18, 10);
        const auto after = l.frame(0);
        assert(after.w >= kMinWindowW);
        assert(after.h >= kMinWindowH);
        assert(after.x == before.x && after.y == before.y);
        std::printf("ok: shrinking below the minimum is clamped, not allowed\n");
    }

    // --- a window cannot be dragged out of the workspace ------------------------------------
    // This is the failure that makes a floating window unusable: drag it off the edge and it can
    // never be grabbed again.
    {
        auto l = make(1);
        l.apply_drag(0, DragMode::Move, 0, 0, 100000, 100000, kArea, 18, 10);
        const auto f = l.frame(0);
        assert(f.x + f.w <= kAreaX + kAreaW);
        assert(f.y + f.h <= kAreaY + kAreaH);
        l.apply_drag(0, DragMode::Move, 0, 0, -100000, -100000, kArea, 18, 10);
        const auto g = l.frame(0);
        assert(g.x >= kAreaX);
        assert(g.y >= kAreaY);
        std::printf("ok: a window stays inside the workspace at both extremes\n");
    }

    // --- the two gestures are distinct hit targets -----------------------------------------
    {
        auto l = make(2);
        const auto t = l.title_rect(0, 18);
        const auto c = l.corner_rect(0, 10);
        assert(!t.empty() && !c.empty());
        // A point in the title, away from the corner, is a MOVE with no corner.
        assert(l.title_at(t.x + 30, t.y + 5, 18) == 0);
        assert(l.corner_at(t.x + 30, t.y + 5, 10) == -1);
        // A point in the corner grip is a RESIZE.
        assert(l.corner_at(c.x + 2, c.y + 2, 10) == 0);
        // The corner grip wins over the title when they overlap, because it is the smaller target.
        std::printf("ok: title drag and corner grip are separate hit targets\n");
    }

    // --- empty workspace means Create Basic Window -----------------------------------------
    {
        auto l = make(2);
        // Inside a window: not empty.
        const auto f = l.frame(0);
        assert(!is_empty_workspace(l, kArea, f.x + 5, f.y + 5));
        // Outside the workspace area entirely: not "empty workspace", just outside.
        assert(!is_empty_workspace(l, kArea, kAreaX - 5, kAreaY));
        // A gap inside the area with no window under it IS empty.
        auto l2 = make(1);
        // Shrink the only window so a strip of the area is uncovered.
        l2.set_frame(0, Rect{kAreaX, kAreaY, 200, 200}, kArea);
        assert(is_empty_workspace(l2, kArea, kAreaX + 400, kAreaY + 300));
        std::printf("ok: a click on uncovered workspace is recognised as empty\n");
    }

    // A window can be added in the real free region of a resized workspace.
    {
        WindowLayout l;
        const Rect region{0,0,600,400};
        l.reset(0,0,600,400,1);
        l.set_frame(0,{0,0,600,220},region);
        const auto free=empty_window_region(l,region,100,300,120,105);
        assert(free.x==0&&free.y==220&&free.w==600&&free.h==180);
        assert(empty_window_region(l,region,100,150,120,105).empty());
        assert(empty_window_region(l,region,100,300,120,200).empty());
    }

    // --- a reset with zero windows is harmless ---------------------------------------------
    {
        WindowLayout l;
        l.reset(0, 0, 100, 100, 0);
        assert(l.size() == 0);
        assert(l.frame(0).empty());
        assert(l.body_at(10, 10) == -1);
        std::printf("ok: an empty layout answers no hits and invents no window\n");
    }

    {
        // Recontain: a resize must keep every frame INSIDE the new workspace.
        //
        // Measured defect this pins: a resize only recreated the image, so the frames kept their old
        // absolute coordinates. At 640x480 the bodies started at y=246 and ran THROUGH the command
        // line; at 1600x1000 they stopped short of the encoders.
        Rect small{1, 153, 369, 157};   // workspace at 640x480
        Rect large{1, 304, 925, 349};   // workspace at 1600x1000
        WindowLayout l;
        l.reset(1, 246, 740, 275, 3);
        l.recontain(Rect{1, 246, 740, 275}, small);
        for (std::size_t i = 0; i < l.size(); ++i) {
            const Rect f = l.frame(i).rect();
            assert(f.x >= small.x && f.y >= small.y);
            assert(f.x + f.w <= small.x + small.w);
            assert(f.y + f.h <= small.y + small.h);
            assert(f.w >= kMinWindowW && f.h >= kMinWindowH);
        }
        l.recontain(small, large);
        for (std::size_t i = 0; i < l.size(); ++i) {
            const Rect f = l.frame(i).rect();
            assert(f.x >= large.x && f.y >= large.y);
            assert(f.x + f.w <= large.x + large.w);
            assert(f.y + f.h <= large.y + large.h);
        }
        // Frames must not COLLAPSE onto each other: growing the workspace has to spread them out.
        // A second pass must not shuffle them either, or every resize would drift.
        const WindowLayout before = l;
        l.recontain(large, large);
        for (std::size_t i = 0; i < l.size(); ++i) {
            assert(l.frame(i).x == before.frame(i).x);
            assert(l.frame(i).w == before.frame(i).w);
        }
        // A degenerate old area cannot be scaled from, so nothing is invented.
        WindowLayout d;
        d.reset(0, 0, 100, 100, 2);
        const int y0 = d.frame(0).y;
        d.recontain(Rect{0, 0, 0, 0}, large);
        assert(d.frame(0).y == y0);
        std::printf("ok: a resize re-fits frames inside the workspace and does not drift\n");
    }

    std::printf("all window layout tests passed\n");
    return 0;
}

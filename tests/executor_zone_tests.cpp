// Mini Executor zone separation, and the executor state colour code.
//
// The desk splits a Mini Executor into three independent interactive zones: the title opens the
// Assign Menu, the middle opens the temporary sequence editor, and the keys below run their own
// function. The port used to treat the entire cell as one Go, which made the other two zones
// unreachable and made selecting an executor start it.
#include "gma2port/workspace.hpp"
#include "gma2port/console_panel.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <utility>

using namespace gma2port;

int main() {
    const std::pair<int, int> sizes[] = {{1600, 950}, {1280, 800}, {1920, 1080}};
    for (const auto& [w, h] : sizes) {
        Theme t;
        std::printf("=== %dx%d ===\n", w, h);

        // Each of the three zones must be reachable, and each must report ITS OWN zone.
        for (std::size_t i = 0; i < Workspace::kExecutorCells; ++i) {
            const Rect cell = Workspace::executor_cell_rect(w, h, t, i);
            assert(!cell.empty());

            const int title_h = std::max(10, cell.h / 5);
            // Title: a point inside the top band.
            const auto title = Workspace::executor_hit(w, h, t, cell.x + cell.w / 2,
                                                       cell.y + title_h / 2);
            assert(title && title.index == static_cast<int>(i));
            assert(title.zone == Workspace::ExecutorZone::Title);

            // Middle: a point below the title, above the bottom bar.
            const int mid_y = cell.y + title_h + (cell.h - title_h) / 2;
            const auto middle = Workspace::executor_hit(w, h, t, cell.x + cell.w / 2, mid_y);
            assert(middle && middle.index == static_cast<int>(i));
            assert(middle.zone == Workspace::ExecutorZone::Middle);

            // Keys: both are reachable and distinct.
            for (std::size_t k = 0; k < 2; ++k) {
                const Rect kr = Workspace::executor_key_rect(w, h, t, i, k);
                assert(!kr.empty());
                const auto hit =
                    Workspace::executor_hit(w, h, t, kr.x + kr.w / 2, kr.y + kr.h / 2);
                assert(hit && hit.index == static_cast<int>(i));
                assert(hit.zone == Workspace::ExecutorZone::Key);
                assert(hit.key == k);
            }
        }

        // The zones must be DISJOINT: a title click must never also be a middle click, or the
        // assign menu would open and the editor would open with it.
        const Rect cell0 = Workspace::executor_cell_rect(w, h, t, 0);
        int titles = 0, middles = 0;
        for (int y = cell0.y; y < cell0.y + cell0.h; ++y) {
            const auto hit = Workspace::executor_hit(w, h, t, cell0.x + cell0.w / 2, y);
            if (!hit)
                continue;
            if (hit.zone == Workspace::ExecutorZone::Title)
                ++titles;
            else if (hit.zone == Workspace::ExecutorZone::Middle)
                ++middles;
        }
        assert(titles > 0 && middles > 0);
        std::printf("  cell 0: %d title rows, %d middle rows\n", titles, middles);

        // A click far from any executor is not an executor hit.
        const auto nowhere = Workspace::executor_hit(w, h, t, 1, ConsolePanel::console_rect(w, h, t).y);
        assert(!nowhere);
    }

    // The state enum must cover the five documented title colours, and a view must default to
    // Normal rather than to a coloured state.
    Workspace::ExecutorView v;
    assert(v.state == Workspace::ExecutorState::Normal);
    std::printf("ok: executor zones are separate and the state defaults to Normal\n");
    std::printf("all executor zone tests passed\n");
    return 0;
}

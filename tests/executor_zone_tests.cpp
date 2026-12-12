// Mini Executor zone separation, and the executor state colour code.
//
// The desk splits a Mini Executor into three independent interactive zones: the title opens the
// Assign Menu, the middle opens the temporary sequence editor, and the keys below run their own
// function. The port used to treat the entire cell as one Go, which made the other two zones
// unreachable and made selecting an executor start it.
#include "gma2port/workspace.hpp"
#include "gma2port/console_panel.hpp"
#include <algorithm>
#include <array>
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

            // Key: the reference draws ONE wide assignment button per executor (FIX-24), so a
            // single reachable key zone is correct here and it must map to key index 0.
            for (std::size_t k = 0; k < 1; ++k) {
                const Rect kr = Workspace::executor_key_rect(w, h, t, i, k);
                assert(!kr.empty());
                // The key sits UNDER its own card and never strays sideways into a neighbour.
                assert(kr.x >= cell.x - 1);
                assert(kr.x + kr.w <= cell.x + cell.w + 1);
                const auto hit =
                    Workspace::executor_hit(w, h, t, kr.x + kr.w / 2, kr.y + kr.h / 2);
                assert(hit && hit.index == static_cast<int>(i));
                assert(hit.zone == Workspace::ExecutorZone::Key);
                assert(hit.key == k);
            }
            // A SECOND key must not exist: forty half-width keys under twenty cards was exactly the
            // defect the audit named, so its absence is asserted rather than assumed.
            assert(Workspace::executor_key_rect(w, h, t, i, 1).empty());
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

    // §F2: the five documented title colours, asserted rather than only drawn.
    {
        using gma2port::Workspace;
        std::uint32_t bg = 0, fg = 0;
        std::array<std::uint32_t, 5> bgs{};
        const std::array<Workspace::ExecutorState, 5> states = {
            Workspace::ExecutorState::Normal, Workspace::ExecutorState::Selected,
            Workspace::ExecutorState::Pinned, Workspace::ExecutorState::AssignOpen,
            Workspace::ExecutorState::EditorOpen};
        for (std::size_t i = 0; i < states.size(); ++i) {
            Workspace::executor_title_colours(states[i], bg, fg);
            bgs[i] = bg;
            // A readable title: the text must not be the band's own colour.
            assert(bg != fg);
        }
        // All five backgrounds distinct: two states that look the same are one state.
        for (std::size_t i = 0; i < bgs.size(); ++i)
            for (std::size_t j = i + 1; j < bgs.size(); ++j)
                assert(bgs[i] != bgs[j]);

        // SELECTED must be GREEN, because the spec names that colour. Green dominates the channels.
        const std::uint32_t sel = bgs[1];
        const unsigned r = (sel >> 16) & 0xFF, g = (sel >> 8) & 0xFF, b = sel & 0xFF;
        assert(g > r && g > b);

        // Normal is near-black.
        assert(((bgs[0] >> 16) & 0xFF) < 0x40);

        // EditorOpen is DARKER than AssignOpen so the two red states are distinguishable.
        const std::uint32_t asg = bgs[3], edt = bgs[4];
        const unsigned sum_asg = ((asg >> 16) & 0xFF) + ((asg >> 8) & 0xFF) + (asg & 0xFF);
        const unsigned sum_edt = ((edt >> 16) & 0xFF) + ((edt >> 8) & 0xFF) + (edt & 0xFF);
        assert(sum_edt < sum_asg);
        std::printf("ok: five title colours distinct, Selected green, EditorOpen darker than Assign\n");
    }

    std::printf("all executor zone tests passed\n");
    return 0;
}

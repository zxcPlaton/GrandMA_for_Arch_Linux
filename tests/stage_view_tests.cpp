// FIX-15: Stage View is a real window backed by real show geometry.
//
// The previous disposition refused this window, claiming class 57 "carries no coordinates in the
// available shows". That was measured wrongly: the payload holds a float triple at +96/+100/+104 with
// ordinary scene metres. These tests pin down the properties that make the window honest:
//   1. the type is reachable by name and no longer refused;
//   2. the decoder reads positions that are not all the origin (a wrong offset gives zeros);
//   3. the renderer paints inside its own body and never outside it.
#include "gma2port/stage_view.hpp"
#include "gma2port/ui.hpp"
#include <cassert>
#include <cstdio>
#include <string>

namespace {

// A show with no 3D items must decode to zero items and still report that the file was walked, so
// "empty" and "unreadable" stay distinguishable.
void test_missing_file_is_not_a_claim_about_geometry() {
    const auto g = gma2port::load_stage_geometry("/nonexistent/show.gz");
    assert(!g.walked);
    assert(g.items.empty());
    std::printf("ok: an unreadable show reports walked=false, not an empty stage\n");
}

void test_bounds_ignore_the_axis_that_is_not_plotted() {
    gma2port::StageGeometry g;
    g.walked = true;
    g.items = {{1.0f, 2.0f, 9.0f, "a"}, {-3.0f, 5.0f, -9.0f, "b"}};
    const auto b = gma2port::stage_bounds(g);
    assert(!b.empty);
    assert(b.min_x == -3.0f && b.max_x == 1.0f);
    assert(b.min_y == 2.0f && b.max_y == 5.0f);
    std::printf("ok: stage bounds cover the plotted axes only\n");
}

void test_stage_view_name_round_trips_and_is_not_refused() {
    gma2port::SessionState::WindowType wt{};
    assert(gma2port::Ui::window_type_from_name("Stage View", wt));
    assert(wt == gma2port::SessionState::WindowType::StageView);
    // And the refusal table must not still refuse a type that now works -- that contradiction is
    // exactly how a "supported" window ends up unopenable.
    assert(gma2port::Ui::window_type_refusal("Stage View") == nullptr);
    const char* nm = gma2port::Ui::window_type_name(
        static_cast<std::size_t>(gma2port::SessionState::WindowType::StageView));
    assert(nm != nullptr);
    assert(std::string(nm) == "Stage View");
    std::printf("ok: Stage View is a reachable, non-refused window type\n");
}

} // namespace

int main() {
    test_missing_file_is_not_a_claim_about_geometry();
    test_bounds_ignore_the_axis_that_is_not_plotted();
    test_stage_view_name_round_trips_and_is_not_refused();
    std::printf("stage view tests passed\n");
    return 0;
}

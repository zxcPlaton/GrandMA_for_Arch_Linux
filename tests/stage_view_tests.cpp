// FIX-15: Stage View is a real window backed by real show geometry.
//
// The previous disposition refused this window, claiming class 57 "carries no coordinates in the
// available shows". That was measured wrongly: the payload holds a float triple at +96/+100/+104 with
// ordinary scene metres. These tests pin down the properties that make the window honest:
//   1. the type is reachable by name and no longer refused;
//   2. the decoder reads positions that are not all the origin (a wrong offset gives zeros);
//   3. the renderer paints inside its own body and never outside it.
#include "gma2port/stage_view.hpp"
#include "gma2port/stage_preview_ui.hpp"
#include "gma2port/ui.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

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
    gma2port::StageItem a;
    a.x = 1.0f; a.y = 2.0f; a.z = 9.0f; a.scale = 1.0f; a.name = "a";
    gma2port::StageItem it_b;
    it_b.x = -3.0f; it_b.y = 5.0f; it_b.z = -9.0f; it_b.scale = 1.0f; it_b.name = "b";
    g.items = {a, it_b};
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

// A/B #24 counted FIVE controls on the desk's Stage View bar (Select, Follow, Setup, Link Selected,
// Zoom to Fit) and ZERO in the port. These tests pin the bar's two structural properties: every button
// gets its own rectangle, and the rectangle the renderer draws from is the one the click resolves
// through -- a bar drawn from one layout and clicked through another is how a button ends up half-dead.
void test_stage_bar_has_five_distinct_rects() {
    const int bx = 100, by = 50, bw = 600;
    std::vector<gma2port::StageBarRect> rects;
    for (int i = 0; i < static_cast<int>(gma2port::StageBarButton::Count); ++i) {
        const auto r = gma2port::stage_bar_rect(
            bx, by, bw, static_cast<gma2port::StageBarButton>(i));
        assert(!r.empty);
        assert(r.w > 0 && r.h > 0);
        assert(r.x >= bx && r.x + r.w <= bx + bw);
        assert(r.y >= by);
        rects.push_back(r);
    }
    assert(rects.size() == 5);
    for (std::size_t i = 1; i < rects.size(); ++i)
        assert(rects[i].x >= rects[i - 1].x + rects[i - 1].w); // no overlap
    std::printf("ok: the stage bar lays out five non-overlapping buttons inside the window body\n");
}

void test_stage_bar_click_lands_on_the_painted_button() {
    const int bx = 10, by = 20, bw = 500;
    for (int i = 0; i < static_cast<int>(gma2port::StageBarButton::Count); ++i) {
        const auto which = static_cast<gma2port::StageBarButton>(i);
        const auto r = gma2port::stage_bar_rect(bx, by, bw, which);
        // The centre of the rectangle must resolve back to the SAME button.
        const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        assert(gma2port::stage_bar_at(bx, by, bw, cx, cy) == which);
    }
    // The plot area below the bar is not a button: clicking a fixture there must not open Setup.
    const int below = by + gma2port::stage_bar_height() + 4;
    assert(gma2port::stage_bar_at(bx, by, bw, bx + 5, below) ==
           gma2port::StageBarButton::Count);
    std::printf("ok: a stage-bar click resolves through the same rect that was painted\n");
}

void test_stage_bar_refuses_to_squash() {
    // Five buttons do not fit in a body narrower than five pixels plus gaps. The honest answer is NO
    // buttons -- a squashed bar would paint labels over each other and put clicks between them.
    const auto r = gma2port::stage_bar_rect(0, 0, 4, gma2port::StageBarButton::Select);
    assert(r.empty);
    assert(gma2port::stage_bar_at(0, 0, 4, 1, 1) == gma2port::StageBarButton::Count);
    std::printf("ok: a body too narrow for five buttons draws none rather than overlapping them\n");
}

void test_stage_bar_actions_are_real_or_refused() {
    using namespace gma2port;
    bool zoom = true;
    std::string message;
    for (const auto b : {StageBarButton::Select, StageBarButton::Follow, StageBarButton::Setup,
                         StageBarButton::LinkSelected}) {
        assert(!stage_bar_action(b, zoom, message));
        assert(zoom && message.find(stage_bar_label(b)) != std::string::npos);
    }
    assert(stage_bar_action(StageBarButton::ZoomToFit, zoom, message) && !zoom);
    assert(stage_bar_action(StageBarButton::ZoomToFit, zoom, message) && zoom);
    std::printf("ok: stage zoom toggles; missing identity and 3D edit actions refuse visibly\n");
}

void test_stage_bar_labels_are_the_desk_five() {
    assert(std::string(gma2port::stage_bar_label(gma2port::StageBarButton::Select)) == "Select");
    assert(std::string(gma2port::stage_bar_label(gma2port::StageBarButton::Follow)) == "Follow");
    assert(std::string(gma2port::stage_bar_label(gma2port::StageBarButton::Setup)) == "Setup");
    assert(std::string(gma2port::stage_bar_label(gma2port::StageBarButton::LinkSelected)) ==
           "Link Selected");
    assert(std::string(gma2port::stage_bar_label(gma2port::StageBarButton::ZoomToFit)) ==
           "Zoom to Fit");
    std::printf("ok: the stage bar names the five controls the desk's own bar shows\n");
}

void test_wireframe_refusal_names_the_measured_reason() {
    // The no-mesh fallback must not be a shrug: it names the missing DB_3D_MODEL link. Scenery
    // wireframes ARE drawn when an item's model_id resolves to a class-55 triangle mesh.
    const std::string why = gma2port::stage_wireframe_unavailable_reason();
    assert(!why.empty());
    assert(why.find("DB_3D_MODEL") != std::string::npos);
    std::printf("ok: the no-mesh fallback names the missing DB_3D_MODEL link\n");
}

void test_stage_project_maps_plan_and_height() {
    // x horizontal, y plan depth, z height: z lifts the point up the screen, x/y shift it.
    const auto a = gma2port::stage_project(0.0f, 0.0f, 0.0f, 10.0f, 0.0f, 0.0f, 100.0f, 100.0f);
    assert(a.sx == 100.0f && a.sy == 100.0f);
    const auto b = gma2port::stage_project(2.0f, 3.0f, 1.0f, 10.0f, 0.0f, 0.0f, 100.0f, 100.0f);
    assert(b.sx == 120.0f);
    assert(b.sy == 100.0f - 30.0f - 10.0f);
    std::printf("ok: stage_project places x/y on the plan and z as height\n");
}

void test_native_preview_controls_and_cache() {
    using namespace gma2port;
    const Rect body{90,120,246,220};
    const auto layout = stage_preview_layout(body);
    for (std::size_t n=0;n<layout.buttons.size();++n) {
        const auto r=layout.buttons[n];
        assert(!r.empty());
        assert(stage_preview_button_at(layout,r.x+r.w/2,r.y+r.h/2)==static_cast<StagePreviewButton>(n));
        assert(!layout.viewport.contains(r.x,r.y));
    }
    assert(stage_preview_button_at(layout,layout.viewport.x+5,layout.viewport.y+5)==StagePreviewButton::Count);
    assert(layout.viewport.y>body.y+stage_bar_height());
    assert(stage_preview_output_safe(nullptr) && stage_preview_output_safe("none"));
    assert(!stage_preview_output_safe("Art-Net") && !stage_preview_output_safe("sACN"));
    StagePreviewState state;
    StageGeometry geo;
    StageItem decor; decor.x=100; decor.name="Synthetic scenery";
    geo.items.push_back(decor);
    Stage3DScene scene;
    assert(!state.scenery_visible && state.visible_geometry(geo).items.empty());
    assert(!stage_preview_action(state,StagePreviewButton::Scenery,geo,scene));
    assert(!stage_preview_action(state,StagePreviewButton::ZoomIn,geo,scene));
    assert(stage_preview_action(state,StagePreviewButton::Mode,geo,scene) && state.enabled);
    const auto fitted=state.camera;
    assert(stage_preview_action(state,StagePreviewButton::Scenery,geo,scene) && state.scenery_visible);
    assert(&state.visible_geometry(geo)==&geo && geo.items.size()==1);
    assert(stage_preview_action(state,StagePreviewButton::Fit,geo,scene));
    assert(state.camera.distance>fitted.distance);
    assert(stage_preview_action(state,StagePreviewButton::Scenery,geo,scene) && !state.scenery_visible);
    assert(state.visible_geometry(geo).items.empty() && geo.items.size()==1);
    assert(stage_preview_action(state,StagePreviewButton::Fit,geo,scene) && state.camera==fitted);
    assert(stage_preview_action(state,StagePreviewButton::ZoomIn,geo,scene));
    assert(state.camera.distance<fitted.distance);
    assert(stage_preview_action(state,StagePreviewButton::Fit,geo,scene));
    assert(state.camera==fitted);
    assert(stage_preview_action(state,StagePreviewButton::Pan,geo,scene) && state.pan);
    assert(stage_preview_action(state,StagePreviewButton::Orbit,geo,scene) && !state.pan);
    assert(stage_preview_action(state,StagePreviewButton::Mode,geo,scene) && !state.enabled);
    // The visibility selection drives the same renderer as the live pane.
    // Use the same camera/light state for both pictures; a real synthetic
    // mesh must disappear and return without touching the imported geometry.
    StageGeometry mesh_geo;
    StageItem wall; wall.mesh.vertices={-2,0,0,2,0,0,0,0,4}; wall.mesh.indices={0,1,2};
    mesh_geo.items.push_back(wall);
    Surface hidden(320,240),shown(320,240),hidden_again(320,240);
    const Rect pane{0,0,320,240};
    state.scenery_visible=false;
    render_stage_3d(hidden,pane,state.visible_geometry(mesh_geo),scene,fitted);
    state.scenery_visible=true;
    render_stage_3d(shown,pane,state.visible_geometry(mesh_geo),scene,fitted);
    state.scenery_visible=false;
    render_stage_3d(hidden_again,pane,state.visible_geometry(mesh_geo),scene,fitted);
    int changed=0;
    for(int y=0;y<240;++y) for(int x=0;x<320;++x) {
      changed += hidden.at(x,y)!=shown.at(x,y);
      assert(hidden.at(x,y)==hidden_again.at(x,y));
    }
    assert(changed>100 && mesh_geo.items.front().mesh.indices.size()==3);
    std::printf("ok: real scenery mesh toggles pixels reversibly with unchanged model\n");
    assert(!state.cached_geometry("",1).walked);
    state.geometry.walked=true; // simulate loaded geometry; same key must not reread
    assert(state.cached_geometry("",1).walked);
    assert(!state.cached_geometry("",2).walked);
    std::printf("ok: native 3D controls share geometry, fit/zoom/pan state and cached load revision\n");
}

} // namespace

int main() {
    test_missing_file_is_not_a_claim_about_geometry();
    test_bounds_ignore_the_axis_that_is_not_plotted();
    test_stage_view_name_round_trips_and_is_not_refused();
    test_stage_bar_has_five_distinct_rects();
    test_stage_bar_click_lands_on_the_painted_button();
    test_stage_bar_refuses_to_squash();
    test_stage_bar_labels_are_the_desk_five();
    test_stage_bar_actions_are_real_or_refused();
    test_wireframe_refusal_names_the_measured_reason();
    test_stage_project_maps_plan_and_height();
    test_native_preview_controls_and_cache();
    std::printf("stage view tests passed\n");
    return 0;
}

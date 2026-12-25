#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gma2port {

// FIX-15: real Stage View geometry, decoded from the show rather than invented.
//
// MEASURED, not guessed. An earlier pass recorded that "class 57 carries no coordinates in the
// available shows" and refused Stage View on that basis. That was wrong. Dumping the class-57
// records of theatre_demo_show row by row shows a float triple at payload +96/+100/+104 whose values
// are ordinary scene metres, e.g. a record naming "Stage Plane 1" reading
//      +96  -3.020   +100  3.893   +104  0.124
// and a "demo show 3d 1" record reading  -1.8061, 0.2188, 0.0.
// The same layout resolves 24 of 48 class-57 records, and 21 of 76 class-45 fixtures carry a
// non-zero triple somewhere in their payload, so the show does have positions.
//
// What this module does NOT claim: which axis is "up", and how the desk orients the stage. Those are
// not derivable from the file alone, so the projection picks a documented convention and draws the
// plan (x horizontal, y vertical on screen) which is how a stage plan reads.
// A triangle mesh decoded from DB_3D_MODEL (class 55): the vertex array is xyz triples followed by
// a normal triple and uv pair per vertex (32 bytes); triangles are u16 indices. The link from an item
// to a model is the item's `model_id` at payload+24, which equals the model record's id at
// 28+name_len. Verified across 7 shows; `0xffffffff` means the item has no model.
struct StageMesh {
    std::vector<float> vertices;   // x, y, z per vertex
    std::vector<std::uint16_t> indices; // triangle list
    bool empty() const { return vertices.empty() || indices.empty(); }
};

struct StageItem {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    // Uniform scale, read from the field right after the position. Measured on all thirteen items of
    // `for_my_deepseek`: it is 1.000 for every one of them and the three fields after it are 0.000, which
    // is a scale factor followed by a null rotation.
    float scale = 1.0f;
    std::string name; // the record's own object name, for the label; empty if not recovered
    // DB_3D_MODEL link and geometry, when the item names a readable model.
    std::uint32_t model_id = 0xffffffffu;
    StageMesh mesh;
};

// NULL when the show's models ARE linked to its items and can be drawn as a wireframe. Non-null is
// the honest refusal for a show whose items name `0xffffffff` (no model) or whose model records carry
// no decodable triangle mesh; the message says which. Fixture symbols (class 59/186/277 linkage) are
// still not decoded and are not part of this wireframe.
//
// A/B #24 listed the desk's wireframe/3D symbols against the port's dots. The record layout was measured
// to find out whether that gap is closable:
//   * a class-57 item carries POSITION at 32+name_len+52, a uniform SCALE right after it, and at
//     payload+24 a u32 `model_id` -- the DB_3D_MODEL link that an earlier pass missed.
//   * DB_3D_MODEL (class 55) carries its own id at 28+name_len and a triangle mesh: marker byte 0x23,
//     u32 nverts, nverts * 32-byte vertices (pos3, normal3, uv2), u32 nidx, nidx u16 indices.
// Measured: every non-0xffffffff item reference resolves in 7 shows; Stage Plane 1 -> 1220 verts /
// 3000 indices, Curtain 2 -> 8 verts / 12 indices. Scenery is drawn as a wireframe; fixture symbols
// (class 59/186/277 link) remain refused in their own place.
[[nodiscard]] const char* stage_wireframe_unavailable_reason();

// Reads every class-57 (DB_3D_ITEM) record that carries a plausible position triple.
//
// `ok` reports whether the FILE was readable and the tree walked; it does not claim a minimum count,
// because a show with no 3D items legitimately yields none. Returns the items sorted by name so the
// drawing order is stable between runs.
struct StageGeometry {
    std::vector<StageItem> items;
    bool walked = false;
    // True when at least one item resolves to a non-empty stage mesh.
    bool has_wireframe = false;
    bool limited = false; // bounded geometry budget reached; omitted data is not rendered
};

[[nodiscard]] StageGeometry load_stage_geometry(const std::string& show_path);

// Normalised bounds of the geometry on the plan axes, so a caller can fit it into a window without
// dividing by zero on a single point or on an empty set.
struct StageBounds {
    float min_x = 0.0f, max_x = 0.0f, min_y = 0.0f, max_y = 0.0f;
    bool empty = true;
};
[[nodiscard]] StageBounds stage_bounds(const StageGeometry& g);

// Projects a world point to the stage window. x horizontal, y plan depth, z height: vertical
// screen position is (y + z), which keeps floor planes (z=0) on the plan and shows upright models
// (curtain x/z, stairs x/y/z) as wireframes. `px0/py0` is the centre of the plot.
struct StagePoint {
    float sx = 0.0f;
    float sy = 0.0f;
};
[[nodiscard]] StagePoint stage_project(float world_x, float world_y, float world_z, float scale,
                                       float cx, float cy, float px0, float py0);

// ---- The Stage View's own top bar --------------------------------------------------------------
//
// The desk's Stage View carries five controls across the top; measured on a 1552x928 onPC 3.9.63.11
// screenshot (`onpc_recheck_stage_final.png`) by reading the pixels, then confirmed by OCR of the same
// frame: Select, Follow, Setup, Link Selected, Zoom to Fit. The port drew none of them -- A/B #24.
//
// They are drawn here as a BAR because five dead labels would repeat the exact defect the audit
// found: a control that exists, is clickable, and changes nothing. Each one below either reaches a
// real piece of session state or refuses with the reason.
enum class StageBarButton { Select, Follow, Setup, LinkSelected, ZoomToFit, Count };

// One button's rectangle. Computed from the window body so the renderer and the hit test use the
// SAME numbers -- a bar drawn from one layout and clicked through another is how a button ends up
// dead on one of its two halves.
struct StageBarRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool empty = true;
};
[[nodiscard]] StageBarRect stage_bar_rect(int body_x, int body_y, int body_w,
                                          StageBarButton which);
// Which button is under a point, or StageBarButton::Count.
[[nodiscard]] StageBarButton stage_bar_at(int body_x, int body_y, int body_w, int px, int py);
// The bar's height, so the plot area starts below it instead of under it.
[[nodiscard]] int stage_bar_height();

// The bar's labels, in enum order. A function rather than a table in the renderer so the drawn text,
// the click handler's response and the test all name the same five things.
[[nodiscard]] const char* stage_bar_label(StageBarButton which);

// The only established stage action is Zoom to Fit. The decoder has no fixture/scene-object
// identity mapping and no 3D editor, so the remaining controls must refuse without changing state.
[[nodiscard]] bool stage_bar_action(StageBarButton which, bool& zoom_to_fit, std::string& message);

} // namespace gma2port

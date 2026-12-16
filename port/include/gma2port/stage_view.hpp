#pragma once
#include <cstddef>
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
struct StageItem {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    // Uniform scale, read from the field right after the position. Measured on all thirteen items of
    // `for_my_deepseek`: it is 1.000 for every one of them and the three fields after it are 0.000, which
    // is a scale factor followed by a null rotation. The port does not YET multiply a symbol by it,
    // because it has no symbol -- see `stage_wireframe_unavailable_reason` -- but the value is read rather than assumed
    // so a show that scales its objects cannot be drawn as if it had not.
    float scale = 1.0f;
    std::string name; // the record's own object name, for the label; empty if not recovered
};

// False, with the reason, when a WIREFRAME cannot be drawn from the show file.
//
// A/B #24 listed the desk's wireframe/3D symbols against the port's dots. The record layout was measured
// to find out whether that gap is closable:
//   * a class-57 item carries POSITION, a uniform SCALE (always 1.0 here) and a zero rotation. It carries
//     no reference to a 3D model and no extents -- its payload is 131/132 bytes with no vertex array.
//   * the show DOES carry 48-53 class-55 DB_3D_MODEL records with `Vertices`/`Faces` properties in the
//     schema, and their payloads hold candidate vertex blocks -- but no item points at one, and the
//     model-to-item link is not decoded.
// So a wireframe here would be a symbol this port invented and placed at coordinates the show does have.
// The honest statement is the reason, returned to the caller instead of silently drawing boxes.
[[nodiscard]] const char* stage_wireframe_unavailable_reason();

// Reads every class-57 (DB_3D_ITEM) record that carries a plausible position triple.
//
// `ok` reports whether the FILE was readable and the tree walked; it does not claim a minimum count,
// because a show with no 3D items legitimately yields none. Returns the items sorted by name so the
// drawing order is stable between runs.
struct StageGeometry {
    std::vector<StageItem> items;
    bool walked = false;
};

[[nodiscard]] StageGeometry load_stage_geometry(const std::string& show_path);

// Normalised bounds of the geometry on the plan axes, so a caller can fit it into a window without
// dividing by zero on a single point or on an empty set.
struct StageBounds {
    float min_x = 0.0f, max_x = 0.0f, min_y = 0.0f, max_y = 0.0f;
    bool empty = true;
};
[[nodiscard]] StageBounds stage_bounds(const StageGeometry& g);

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

} // namespace gma2port

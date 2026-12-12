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
    std::string name; // the record's own object name, for the label; empty if not recovered
};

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

} // namespace gma2port

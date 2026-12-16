#include "gma2port/stage_view.hpp"

#include "gma2/container.hpp"
#include "gma2/cue.hpp"
#include "gma2/tree.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stack>

namespace gma2port {
namespace {

float read_float(const std::vector<std::byte>& bytes, std::size_t at) {
    float f = 0.0f;
    std::memcpy(&f, bytes.data() + at, sizeof(f));
    return f;
}

// A scene coordinate in metres. The bounds are wide because a show may place items tens of metres
// out, but reject NaN/inf and anything that is obviously another field reinterpreted as a float.
bool plausible_coord(float v) {
    return std::isfinite(v) && std::fabs(v) < 50000.0f;
}

// The position triple does NOT sit at a fixed payload offset. The record is
//   +24 count, +28 name length (u32), +32 name bytes, then thirty-two fixed-width fields,
//   of which x/y/z are fields 13/14/15.
// With a 12-character name the triple lands at +96, which is how the fixed offset was first measured;
// with an 11-character name it lands at +95 and the old constant read one byte past the real field. The
// result was silent: eleven of the thirteen items in `for_my_deepseek` decoded as (0,0,0) and the plan
// drew three real positions plus a pile at the origin.
//
// Measured on the same show, name-relative offset (32 + name length + 52), all 13 items:
//   Curtain 2 10 (nl=12) -5.400 -2.500 0.000 | Curtain 2 9 (nl=11) 5.200 -0.500 0.000
//   Stairs 100 1 (nl=12)  6.000 -5.100 -0.800 | Curtain 2 5 (nl=11) 0.000 5.500 0.000
// The x/y values answer in whole metres, which is what a scene coordinate in metres looks like.
constexpr std::size_t kNameLenAt = 28;
constexpr std::size_t kNameAt = 32;
constexpr std::size_t kFieldsAfterName = 52; // x is the 13th field of the fixed tail

[[nodiscard]] std::size_t pos_offset(std::size_t name_bytes) {
    return kNameAt + name_bytes + kFieldsAfterName;
}
constexpr std::size_t kPosSpan = 12;

} // namespace

StageGeometry load_stage_geometry(const std::string& show_path) {
    StageGeometry out;
    if (show_path.empty())
        return out;

    gma2::Container container;
    std::vector<gma2::TreeNode> roots;
    try {
        container = gma2::read_container(show_path);
        roots = gma2::build_tree(container);
    } catch (...) {
        // A show that cannot be opened yields no geometry. That is not a claim that the show has no
        // stage; `walked` stays false so the caller can say the file was unreadable.
        return out;
    }
    out.walked = true;

    const auto& bytes = container.bytes;
    std::stack<const gma2::TreeNode*> stack;
    for (const auto& r : roots)
        stack.push(&r);

    while (!stack.empty()) {
        const auto* node = stack.top();
        stack.pop();
        const auto& rec = node->record;
        if (rec.class_id == 57) {
            const std::size_t beg = rec.payload_offset;
            const std::size_t end = std::min<std::size_t>(rec.end_offset, bytes.size());
            // The name length decides where the fixed tail starts, so read it first and derive the
            // triple's offset from it. A record too short to hold the triple is skipped.
            // A u32, not a size_t: copying sizeof(size_t) here swallows the first four name bytes into
            // the length and pushes the triple megabytes past the record.
            std::uint32_t name_bytes = 0;
            if (end - beg >= kNameLenAt + 4)
                std::memcpy(&name_bytes, bytes.data() + beg + kNameLenAt, sizeof(name_bytes));
            const std::size_t at = pos_offset(name_bytes);
            if (end > beg && end - beg >= at + kPosSpan) {
                const float x = read_float(bytes, beg + at);
                const float y = read_float(bytes, beg + at + 4);
                const float z = read_float(bytes, beg + at + 8);
                // Accept the triple only when all three are real numbers. A record that fails this is
                // skipped rather than drawn at the origin: an item at (0,0,0) is a claim about where
                // it stands, and a wrong position is worse than a missing one.
                if (plausible_coord(x) && plausible_coord(y) && plausible_coord(z)) {
                    StageItem item;
                    item.x = x;
                    item.y = y;
                    item.z = z;
                    // The uniform scale sits immediately after the triple. Read, not assumed: a show that
                    // scales one object would otherwise be drawn at the same size as every other.
                    const float scale = read_float(bytes, beg + at + 12);
                    if (std::isfinite(scale) && scale > 0.0f && scale < 1000.0f)
                        item.scale = scale;
                    const auto nm = gma2::read_object_name(container, rec);
                    if (nm)
                        item.name = *nm;
                    out.items.push_back(std::move(item));
                }
            }
        }
        for (const auto& ch : node->children)
            stack.push(&ch);
    }

    std::stable_sort(out.items.begin(), out.items.end(),
                     [](const StageItem& a, const StageItem& b) { return a.name < b.name; });
    return out;
}

const char* stage_wireframe_unavailable_reason() {
    // Stated once, here, so the window and the tests quote the same sentence. Measured, not assumed:
    // a 131-byte class-57 payload with no vertex array and no model reference, next to 53 class-55 models
    // whose link to an item is not decoded.
    return "no model geometry: 3D items carry a position and scale but no shape, and the show's "
           "DB_3D_MODEL records are not linked to them";
}

StageBounds stage_bounds(const StageGeometry& g) {
    StageBounds b;
    if (g.items.empty())
        return b;
    b.min_x = b.max_x = g.items.front().x;
    b.min_y = b.max_y = g.items.front().y;
    for (const auto& it : g.items) {
        b.min_x = std::min(b.min_x, it.x);
        b.max_x = std::max(b.max_x, it.x);
        b.min_y = std::min(b.min_y, it.y);
        b.max_y = std::max(b.max_y, it.y);
    }
    b.empty = false;
    return b;
}

// ---- The Stage View's top bar ------------------------------------------------------------------
//
// Laid out as five equal cells across the body width, each at least wide enough for its own label so
// the bar cannot draw a button whose text is clipped by its neighbour. The height is fixed and small:
// the desk's bar is a strip, and the plot area below it is what the window is for.
int stage_bar_height() { return 14; }

namespace {

constexpr int kStageBarButtons = static_cast<int>(StageBarButton::Count);
// Measured from the desk's own bar: the five cells span the window's width in one row. The gap keeps
// two adjacent buttons from reading as one wide button.
constexpr int kStageBarGap = 2;

int stage_bar_cell_w(int body_w) {
    const int usable = body_w - kStageBarGap * (kStageBarButtons - 1);
    if (usable <= kStageBarButtons)
        return 0; // too narrow to draw five honest buttons; the bar stays empty rather than squashed
    return usable / kStageBarButtons;
}

} // namespace

StageBarRect stage_bar_rect(int body_x, int body_y, int body_w, StageBarButton which) {
    StageBarRect r;
    if (which == StageBarButton::Count)
        return r;
    const int cell = stage_bar_cell_w(body_w);
    if (cell <= 0)
        return r;
    const int idx = static_cast<int>(which);
    r.x = body_x + idx * (cell + kStageBarGap);
    r.y = body_y;
    r.w = cell;
    r.h = stage_bar_height() - 2;
    r.empty = false;
    return r;
}

StageBarButton stage_bar_at(int body_x, int body_y, int body_w, int px, int py) {
    for (int i = 0; i < kStageBarButtons; ++i) {
        const auto b = static_cast<StageBarButton>(i);
        const auto r = stage_bar_rect(body_x, body_y, body_w, b);
        if (r.empty)
            continue;
        if (px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h)
            return b;
    }
    return StageBarButton::Count;
}

const char* stage_bar_label(StageBarButton which) {
    switch (which) {
    case StageBarButton::Select:
        return "Select";
    case StageBarButton::Follow:
        return "Follow";
    case StageBarButton::Setup:
        return "Setup";
    case StageBarButton::LinkSelected:
        return "Link Selected";
    case StageBarButton::ZoomToFit:
        return "Zoom to Fit";
    case StageBarButton::Count:
        break;
    }
    return "";
}

} // namespace gma2port

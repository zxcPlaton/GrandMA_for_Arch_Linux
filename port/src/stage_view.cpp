#include "gma2port/stage_view.hpp"

#include "gma2/container.hpp"
#include "gma2/cue.hpp"
#include "gma2/tree.hpp"

#include <algorithm>
#include <cmath>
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

// Payload offsets measured on theatre_demo_show: x at +96, y at +100, z at +104. The record needs at
// least 108 bytes of payload for the triple to be readable at all.
constexpr std::size_t kPosX = 96;
constexpr std::size_t kPosY = 100;
constexpr std::size_t kPosZ = 104;
constexpr std::size_t kPosEnd = kPosZ + 4;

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
            if (end > beg && end - beg >= kPosEnd) {
                const float x = read_float(bytes, beg + kPosX);
                const float y = read_float(bytes, beg + kPosY);
                const float z = read_float(bytes, beg + kPosZ);
                // Accept the triple only when all three are real numbers. A record that fails this is
                // skipped rather than drawn at the origin: an item at (0,0,0) is a claim about where
                // it stands, and a wrong position is worse than a missing one.
                if (plausible_coord(x) && plausible_coord(y) && plausible_coord(z)) {
                    StageItem item;
                    item.x = x;
                    item.y = y;
                    item.z = z;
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

} // namespace gma2port

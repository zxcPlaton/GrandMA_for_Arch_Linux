#include "gma2port/stage_view.hpp"

#include "gma2/container.hpp"
#include "gma2/cue.hpp"
#include "gma2/tree.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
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
constexpr std::size_t kMaxStageItems = 4096;
constexpr std::size_t kMaxMeshCoordinates = 2'000'000;
constexpr std::size_t kMaxMeshIndices = 2'000'000;

} // namespace

namespace {

std::uint32_t u32_at(const std::vector<std::byte>& bytes, std::size_t at) {
    std::uint32_t v = 0;
    if (at + 4 <= bytes.size())
        std::memcpy(&v, bytes.data() + at, sizeof(v));
    return v;
}

std::uint16_t u16_at(const std::vector<std::byte>& bytes, std::size_t at) {
    return static_cast<std::uint16_t>(
        static_cast<unsigned>(bytes.at(at)) | (static_cast<unsigned>(bytes.at(at + 1)) << 8));
}

// Decodes the DB_3D_MODEL (class 55) payload: id at 28+name_len, then a mesh whose marker byte is
// 0x23 followed by u32 nverts, nverts * 32-byte vertices (pos3 normal3 uv2), u32 nidx and nidx u16
// indices. The scan validates every index and requires the whole index array to fit in the record;
// a record with no such mesh yields an empty StageMesh and is not drawn.
StageMesh read_model_mesh(const std::vector<std::byte>& bytes, std::size_t payload_offset,
                          std::size_t record_end) {
    StageMesh mesh;
    const std::size_t beg = payload_offset;
    const std::size_t end = std::min<std::size_t>(record_end, bytes.size());
    if (end <= beg + 28)
        return mesh;
    const std::uint32_t name_len = u32_at(bytes, beg + 24);
    const std::size_t after_name = beg + 28 + name_len;
    if (name_len > 256 || after_name + 4 > end)
        return mesh;
    for (std::size_t q = after_name + 4; q + 13 < end; ++q) {
        if (static_cast<unsigned char>(bytes[q]) != 0x23u)
            continue;
        const std::uint32_t nverts = u32_at(bytes, q + 4);
        if (nverts == 0 || nverts > 200000)
            continue;
        const std::size_t vbytes = static_cast<std::size_t>(nverts) * 32u;
        if (q + 8 + vbytes + 4 > end)
            continue;
        const std::uint32_t nidx = u32_at(bytes, q + 8 + vbytes);
        if (nidx == 0 || nidx > 4000000u || nidx % 3u != 0)
            continue;
        const std::size_t ibytes = static_cast<std::size_t>(nidx) * 2u;
        if (q + 12 + vbytes + ibytes > end)
            continue;
        const std::size_t ibase = q + 12 + vbytes;
        bool ok = true;
        for (std::uint32_t k = 0; k < nidx; ++k) {
            if (u16_at(bytes, ibase + static_cast<std::size_t>(k) * 2u) >= nverts) {
                ok = false;
                break;
            }
        }
        if (!ok)
            continue;
        // Mesh positions ultimately reach projection and integer pixel casts.
        // Reject non-finite/outlandishly scaled coordinates at the decoder,
        // not after a malformed triangle has reached either render path.
        mesh.vertices.reserve(static_cast<std::size_t>(nverts) * 3u);
        for (std::uint32_t v = 0; v < nverts; ++v) {
            const std::size_t vo = q + 8 + static_cast<std::size_t>(v) * 32u;
            const float x=read_float(bytes,vo), y=read_float(bytes,vo+4), z=read_float(bytes,vo+8);
            if (!plausible_coord(x) || !plausible_coord(y) || !plausible_coord(z)) { ok=false; break; }
            mesh.vertices.insert(mesh.vertices.end(), {x,y,z});
        }
        if (!ok) { mesh.vertices.clear(); continue; }
        mesh.indices.resize(nidx);
        for (std::uint32_t k = 0; k < nidx; ++k)
            mesh.indices[k] = u16_at(bytes, ibase + static_cast<std::size_t>(k) * 2u);
        return mesh;
    }
    return mesh;
}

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
    // First pass: class 55 model id -> decoded mesh.
    std::map<std::uint32_t, StageMesh> models;
    std::size_t model_coordinates=0, model_indices=0;
    {
        std::stack<const gma2::TreeNode*> model_stack;
        for (const auto& r : roots)
            model_stack.push(&r);
        while (!model_stack.empty()) {
            const auto* node = model_stack.top();
            model_stack.pop();
            const auto& rec = node->record;
            if (rec.class_id == 55) {
                const std::size_t beg = rec.payload_offset;
                const std::size_t end = std::min<std::size_t>(rec.end_offset, bytes.size());
                if (end > beg + 28) {
                    const std::uint32_t nl = u32_at(bytes, beg + 24);
                    if (nl <= 256 && beg + 28 + nl + 4 <= end) {
                        const std::uint32_t id = u32_at(bytes, beg + 28 + nl);
                        StageMesh m = read_model_mesh(bytes, beg, end);
                        if (!m.empty() && !models.count(id)) {
                            if (m.vertices.size()>kMaxMeshCoordinates-model_coordinates ||
                                m.indices.size()>kMaxMeshIndices-model_indices) {
                                out.limited=true;
                            } else {
                                model_coordinates+=m.vertices.size(); model_indices+=m.indices.size();
                                models.emplace(id,std::move(m));
                            }
                        }
                    }
                }
            }
            for (const auto& ch : node->children)
                model_stack.push(&ch);
        }
    }

    std::stack<const gma2::TreeNode*> stack;
    for (const auto& r : roots)
        stack.push(&r);

    std::size_t copied_coordinates=0, copied_indices=0;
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
            if (end > beg && end - beg >= kNameLenAt + 4)
                std::memcpy(&name_bytes, bytes.data() + beg + kNameLenAt, sizeof(name_bytes));
            const std::size_t at = pos_offset(name_bytes);
            if (name_bytes <= 256 && end > beg && end - beg >= at + kPosSpan) {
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
                    if (end - beg >= at + kPosSpan + sizeof(float)) {
                        const float scale = read_float(bytes, beg + at + kPosSpan);
                        if (std::isfinite(scale) && scale > 0.0f && scale < 1000.0f)
                            item.scale = scale;
                    }
                    const auto nm = gma2::read_object_name(container, rec);
                    if (nm)
                        item.name = *nm;
                    // The model reference sits at payload + 24 (before the name length). A
                    // `0xffffffff` means the item carries no DB_3D_MODEL and stays a bare marker.
                    item.model_id = u32_at(bytes, beg + 24);
                    if (item.model_id != 0xffffffffu) {
                        const auto mit = models.find(item.model_id);
                        if (mit != models.end()) {
                            const auto& mesh=mit->second;
                            if (mesh.vertices.size()>kMaxMeshCoordinates-copied_coordinates ||
                                mesh.indices.size()>kMaxMeshIndices-copied_indices) {
                                out.limited=true;
                            } else {
                                copied_coordinates+=mesh.vertices.size(); copied_indices+=mesh.indices.size();
                                item.mesh=mesh; out.has_wireframe=true;
                            }
                        }
                    }
                    if (out.items.size() >= kMaxStageItems) { out.limited=true; break; }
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
    // Stated once, here, so the window and the tests quote the same sentence. Scenery wireframe IS
    // drawn when a class-57 item's model_id resolves to a class-55 mesh; this sentence is for a show
    // whose items name 0xffffffff or whose models carry no decodable triangle mesh.
    return "no linked model geometry: these 3D items name no DB_3D_MODEL triangle mesh";
}

StagePoint stage_project(float world_x, float world_y, float world_z, float scale, float cx,
                         float cy, float px0, float py0) {
    // Documented convention (axes are not established in the file): x horizontal, y depth on the
    // plan, z height upward. So the vertical screen axis combines plan depth and height.
    StagePoint p;
    p.sx = px0 + (world_x - cx) * scale;
    p.sy = py0 - (world_y - cy) * scale - world_z * scale;
    return p;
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

bool stage_bar_action(StageBarButton which, bool& zoom_to_fit, std::string& message) {
    switch (which) {
    case StageBarButton::ZoomToFit:
        zoom_to_fit = !zoom_to_fit;
        message = std::string("Stage Zoom to Fit: ") + (zoom_to_fit ? "on" : "off (1:1 metres)");
        return true;
    case StageBarButton::Follow:
    case StageBarButton::LinkSelected:
        message = std::string("Stage ") + stage_bar_label(which) +
                  ": no verified binding between fixture IDs and 3D items";
        return false;
    case StageBarButton::Select:
        message = "Stage Select: scenery is a read-only plan, no selectable 3D identity";
        return false;
    case StageBarButton::Setup:
        message = "Stage Setup: 3D setup editor is not implemented";
        return false;
    case StageBarButton::Count:
        message = "Stage: no button";
        return false;
    }
    message = "Stage: unknown button";
    return false;
}

} // namespace gma2port

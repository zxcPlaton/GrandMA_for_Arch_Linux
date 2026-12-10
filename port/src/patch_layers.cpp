#include "gma2port/patch_layers.hpp"

#include <algorithm>

namespace gma2port {

namespace {
struct Def {
    const char* label;
    int width;
};

// Labels and ordering exactly as §A6 lists them. Widths are wide enough for the label at the 9px
// stroke font the rest of the port uses; "Export Layer" is the longest.
const Def kDefs[kPatchBarCount] = {
    {"Add Layer", 78},  {"Delete Layer", 92}, {"Cut Layer", 74}, {"Copy Layer", 78},
    {"Paste Layer", 82}, {"Export Layer", 90}, {"Diagnostic", 78},
};
constexpr int kButtonH = 18;
constexpr int kGap = 3;
} // namespace

const char* patch_bar_label(PatchBarButton button) {
    switch (button) {
    case PatchBarButton::AddLayer:
        return kDefs[0].label;
    case PatchBarButton::DeleteLayer:
        return kDefs[1].label;
    case PatchBarButton::CutLayer:
        return kDefs[2].label;
    case PatchBarButton::CopyLayer:
        return kDefs[3].label;
    case PatchBarButton::PasteLayer:
        return kDefs[4].label;
    case PatchBarButton::ExportLayer:
        return kDefs[5].label;
    case PatchBarButton::Diagnostic:
        return kDefs[6].label;
    }
    return "";
}

PatchBarButton patch_bar_button(std::size_t index) {
    switch (index) {
    case 0:
        return PatchBarButton::AddLayer;
    case 1:
        return PatchBarButton::DeleteLayer;
    case 2:
        return PatchBarButton::CutLayer;
    case 3:
        return PatchBarButton::CopyLayer;
    case 4:
        return PatchBarButton::PasteLayer;
    case 5:
        return PatchBarButton::ExportLayer;
    default:
        return PatchBarButton::Diagnostic;
    }
}

PatchBarRect patch_bar_rect(int bar_x, int bar_y, int bar_w, std::size_t index) {
    PatchBarRect out;
    if (index >= kPatchBarCount)
        return out; // empty: x/y/w/h all 0
    int x = bar_x;
    for (std::size_t i = 0; i < index; ++i)
        x += kDefs[i].width + kGap;
    const int avail = bar_x + bar_w - x;
    if (avail <= 0)
        return out; // does not fit: empty rather than a rect outside the window
    out.x = x;
    out.y = bar_y;
    out.w = std::min(kDefs[index].width, avail);
    out.h = kButtonH;
    return out;
}

int patch_bar_at(int bar_x, int bar_y, int bar_w, int px, int py) {
    if (py < bar_y || py >= bar_y + kButtonH)
        return -1;
    for (std::size_t i = 0; i < kPatchBarCount; ++i) {
        const auto r = patch_bar_rect(bar_x, bar_y, bar_w, i);
        if (r.w <= 0)
            continue;
        if (px >= r.x && px < r.x + r.w)
            return static_cast<int>(i);
    }
    return -1;
}

PatchLayers patch_layers_from(const std::vector<int>& fixture_numbers) {
    PatchLayers out;
    // One layer named after what it holds. This is the honest reading of a flat patch table: the show
    // carries no named layers this port can decode, so claiming several would be inventing structure.
    PatchLayer only;
    only.name = "Default";
    only.fixtures = fixture_numbers;
    out.layers.push_back(std::move(only));
    out.active = 0;
    return out;
}

bool patch_layers_apply(PatchLayers& layers, PatchBarButton button, std::string& reason) {
    switch (button) {
    case PatchBarButton::AddLayer: {
        if (layers.layers.empty())
            layers.active = 0;
        layers.layers.push_back(PatchLayer{"Layer " + std::to_string(layers.layers.size() + 1), {}});
        layers.active = layers.layers.size() - 1;
        reason = "added " + layers.layers.back().name + " (empty)";
        return true;
    }
    case PatchBarButton::DeleteLayer: {
        if (layers.layers.size() <= 1) {
            // Deleting the last layer would leave the bar with nothing to act on, and the desk keeps
            // at least one. Refusing is more honest than emptying the column.
            reason = "Delete Layer: at least one layer must remain";
            return false;
        }
        const std::string name = layers.layers[layers.active].name;
        layers.layers.erase(layers.layers.begin() + static_cast<std::ptrdiff_t>(layers.active));
        if (layers.active >= layers.layers.size())
            layers.active = layers.layers.size() - 1;
        reason = "deleted " + name;
        return true;
    }
    case PatchBarButton::CutLayer: {
        layers.clipboard = layers.layers[layers.active].fixtures;
        layers.clipboard_is_cut = true;
        // Cut EMPTIES the layer it took from; a Cut that left the fixtures behind would be a Copy, and
        // the operator would have two layers claiming the same fixtures.
        layers.layers[layers.active].fixtures.clear();
        reason = "cut " + std::to_string(layers.clipboard.size()) + " fixture(s) from " +
                 layers.layers[layers.active].name;
        return true;
    }
    case PatchBarButton::CopyLayer: {
        layers.clipboard = layers.layers[layers.active].fixtures;
        layers.clipboard_is_cut = false;
        reason = "copied " + std::to_string(layers.clipboard.size()) + " fixture(s) from " +
                 layers.layers[layers.active].name;
        return true;
    }
    case PatchBarButton::PasteLayer: {
        if (layers.clipboard.empty()) {
            reason = "Paste Layer: the layer clipboard is empty";
            return false;
        }
        auto& target = layers.layers[layers.active].fixtures;
        for (const int f : layers.clipboard) {
            if (std::find(target.begin(), target.end(), f) == target.end())
                target.push_back(f);
        }
        reason = "pasted " + std::to_string(layers.clipboard.size()) + " fixture(s) into " +
                 layers.layers[layers.active].name;
        return true;
    }
    case PatchBarButton::ExportLayer:
        // Writing a layer to disk needs a file format the desk owns and this port does not implement.
        reason = "Export Layer: not implemented in this port (no layer file format)";
        return false;
    case PatchBarButton::Diagnostic:
        reason = "Diagnostic: not implemented in this port";
        return false;
    }
    reason = "unknown";
    return false;
}

PatchLayerLayout patch_layer_layout(int panel_x, int panel_y, int panel_w, int panel_h) {
    PatchLayerLayout out;
    // The Layers column takes the LEFT fifth of the panel, as §A6 puts it on the left. A fifth rather
    // than a fixed width so it follows the window the way the rest of the port does.
    out.w = std::max(60, panel_w / 5);
    out.x = panel_x;
    out.y = panel_y;
    out.rows_top = panel_y + 18;
    out.max_rows = std::max(0, (panel_h - 18) / out.row_h);
    return out;
}

int patch_layer_at(const PatchLayerLayout& layout, std::size_t layer_count, int px, int py) {
    if (px < layout.x || px >= layout.x + layout.w)
        return -1;
    for (int i = 0; i < layout.max_rows && static_cast<std::size_t>(i) < layer_count; ++i) {
        const int ry = layout.rows_top + i * layout.row_h;
        if (py >= ry && py < ry + layout.row_h)
            return i;
    }
    return -1;
}

// ---- the FIXTURES bar -------------------------------------------------------------------------
namespace {
struct FxDef {
    const char* label;
    int width;
};
// Labels reuse the layer bar's wording for the operations that HAVE a fixture meaning. §A6 names no
// separate set, so inventing fixture-specific names would be inventing interface.
const FxDef kFxDefs[kPatchFixtureBarCount] = {
    {"Delete Fixture", 96}, {"Cut Fixture", 84}, {"Copy Fixture", 90}, {"Paste Fixture", 96},
};
} // namespace

const char* patch_fixture_button_label(PatchFixtureButton button) {
    switch (button) {
    case PatchFixtureButton::Delete:
        return kFxDefs[0].label;
    case PatchFixtureButton::Cut:
        return kFxDefs[1].label;
    case PatchFixtureButton::Copy:
        return kFxDefs[2].label;
    case PatchFixtureButton::Paste:
        return kFxDefs[3].label;
    }
    return "";
}

PatchFixtureButton patch_fixture_button(std::size_t index) {
    switch (index) {
    case 0:
        return PatchFixtureButton::Delete;
    case 1:
        return PatchFixtureButton::Cut;
    case 2:
        return PatchFixtureButton::Copy;
    default:
        return PatchFixtureButton::Paste;
    }
}

PatchBarRect patch_fixture_rect(int bar_x, int bar_y, int bar_w, std::size_t index) {
    PatchBarRect out;
    if (index >= kPatchFixtureBarCount)
        return out; // empty rect, same rule as the layer bar
    int x = bar_x;
    for (std::size_t i = 0; i < index; ++i)
        x += kFxDefs[i].width + kGap;
    const int avail = bar_x + bar_w - x;
    if (avail <= 0)
        return out;
    out.x = x;
    out.y = bar_y;
    out.w = std::min(kFxDefs[index].width, avail);
    out.h = kButtonH;
    return out;
}

int patch_fixture_at(int bar_x, int bar_y, int bar_w, int px, int py) {
    if (py < bar_y || py >= bar_y + kButtonH)
        return -1;
    for (std::size_t i = 0; i < kPatchFixtureBarCount; ++i) {
        const auto r = patch_fixture_rect(bar_x, bar_y, bar_w, i);
        if (r.w <= 0)
            continue;
        if (px >= r.x && px < r.x + r.w)
            return static_cast<int>(i);
    }
    return -1;
}

PatchFixtureApply patch_fixtures_apply(const std::vector<int>& selection, PatchFixtureButton button,
                                       PatchFixtureClipboard& clipboard,
                                       const std::function<bool(int)>& remove) {
    PatchFixtureApply out;
    // The spec's sentence is about the SELECTION, so an empty selection is refused by name rather than
    // quietly acting on every fixture in the patch.
    if (selection.empty()) {
        out.reason = std::string(patch_fixture_button_label(button)) +
                     ": nothing selected (these operations act on the selection)";
        return out;
    }
    switch (button) {
    case PatchFixtureButton::Delete:
        for (const int f : selection) {
            if (remove(f))
                out.removed.push_back(f);
            else
                out.refused.push_back(f);
        }
        out.ok = !out.removed.empty();
        out.reason = "deleted " + std::to_string(out.removed.size()) + " fixture(s)" +
                     (out.refused.empty()
                          ? ""
                          : ", " + std::to_string(out.refused.size()) + " were not patched");
        return out;
    case PatchFixtureButton::Cut:
        for (const int f : selection) {
            if (remove(f)) {
                out.removed.push_back(f);
                clipboard.fixtures.push_back(f);
            } else {
                out.refused.push_back(f);
            }
        }
        clipboard.is_cut = true;
        out.ok = !out.removed.empty();
        out.reason = "cut " + std::to_string(out.removed.size()) + " fixture(s) to the clipboard" +
                     (out.refused.empty()
                          ? ""
                          : ", " + std::to_string(out.refused.size()) + " were not patched");
        return out;
    case PatchFixtureButton::Copy:
        // A Copy must not unpatch anything: that would make it a Cut, which is the quiet data loss this
        // port refuses. It only reads the selection.
        for (const int f : selection) {
            if (std::find(clipboard.fixtures.begin(), clipboard.fixtures.end(), f) ==
                clipboard.fixtures.end())
                clipboard.fixtures.push_back(f);
        }
        clipboard.is_cut = false;
        out.ok = true;
        out.reason = "copied " + std::to_string(selection.size()) + " selected fixture(s)";
        return out;
    case PatchFixtureButton::Paste:
        if (clipboard.fixtures.empty()) {
            out.reason = "Paste Fixture: the fixture clipboard is empty";
            return out;
        }
        // Pasting needs a "duplicate a patch entry" operation this port does not have, and inventing one
        // would unpatch or renumber real fixtures. Reporting the clip and refusing the rest is the
        // honest half-step.
        out.ok = false;
        out.reason = "Paste Fixture: " + std::to_string(clipboard.fixtures.size()) +
                     " fixture(s) on the clipboard; pasting needs a duplicate-patch operation this "
                     "port does not have";
        return out;
    }
    out.reason = "unknown";
    return out;
}

} // namespace gma2port

namespace gma2port {

const char* patch_mode_name(PatchMode m) {
    switch (m) {
    case PatchMode::Full:
        return "Patch & Fixture Schedule";
    case PatchMode::Live:
        return "Patch only (Live)";
    }
    return "";
}

bool patch_bar_allowed(PatchMode mode, PatchBarButton button) {
    // In LIVE nothing structural is allowed. The reason each of these is structural rather than a
    // property change: Add/Delete change what layers exist, and Cut/Copy/Paste move fixtures BETWEEN
    // layers -- all four rebuild the show's structure. Export writes the structure out. Diagnostic is
    // not a patch edit at all. So Live allows none of the seven, which is exactly what the spec means
    // by "без перестройки всей структуры шоу".
    //
    // Returning false for all seven is the honest answer and not a stub: Live's editable surface is a
    // FIXTURE's address/type, which lives in the fixture table, not in this bar.
    static_cast<void>(button);
    return mode == PatchMode::Full;
}

bool patch_fixture_allowed(PatchMode mode, PatchFixtureButton button) {
    // Delete and Cut unpatch real fixtures -- structural. Copy/Paste only move numbers around the
    // clipboard, so they are harmless and stay available for reference.
    switch (button) {
    case PatchFixtureButton::Copy:
    case PatchFixtureButton::Paste:
        return true;
    case PatchFixtureButton::Delete:
    case PatchFixtureButton::Cut:
        return mode == PatchMode::Full;
    }
    return false;
}

} // namespace gma2port

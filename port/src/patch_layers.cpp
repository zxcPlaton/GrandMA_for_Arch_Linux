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

} // namespace gma2port

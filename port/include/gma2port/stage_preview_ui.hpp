#pragma once
#include "gma2port/stage_3d.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace gma2port {

// Native preview controls, separate from the documented original Stage bar.
enum class StagePreviewButton { Mode, Orbit, Pan, ZoomOut, ZoomIn, Fit, Scenery, Count };
struct StagePreviewLayout {
    std::array<Rect, static_cast<std::size_t>(StagePreviewButton::Count)> buttons{};
    Rect content, viewport, caption;
};

inline StagePreviewLayout stage_preview_layout(Rect body) {
    StagePreviewLayout l;
    const int top = body.y + stage_bar_height();
    constexpr int row_h = 16;
    constexpr int count = static_cast<int>(StagePreviewButton::Count);
    for (int i = 0; i < count; ++i) {
        const int left = body.x + body.w * i / count;
        const int right = body.x + body.w * (i + 1) / count;
        if (right > left && body.h >= stage_bar_height()+row_h)
            l.buttons[static_cast<std::size_t>(i)] = {left, top, std::max(0,right-left-1), row_h-1};
    }
    const int y = top + row_h;
    l.content = {body.x, y, body.w, std::max(0, body.y + body.h - y)};
    const int caption_h = std::min(22, l.content.h);
    l.caption = {body.x, y, body.w, caption_h};
    l.viewport = {body.x, y + caption_h, body.w, std::max(0,l.content.h-caption_h)};
    return l;
}

inline StagePreviewButton stage_preview_button_at(const StagePreviewLayout& l, int x, int y) {
    for (std::size_t i = 0; i < l.buttons.size(); ++i)
        if (l.buttons[i].contains(x,y)) return static_cast<StagePreviewButton>(i);
    return StagePreviewButton::Count;
}

// Screen-local UI settings; the read-only geometry cache remains shared across screens.
struct StageScreenSettings {
    bool enabled=false, pan=false, scenery_visible=false, zoom_to_fit=true;
    StageCamera camera;
};

struct StagePreviewState {
    bool enabled = false;
    bool pan = false;
    // Visibility only: keep the original scenery in the cached geometry and
    // never mutate the loaded show when clearing the lighting view.
    bool scenery_visible = false;
    StageCamera camera;
    // Geometry belongs to the loaded show, not each redraw or camera gesture.
    mutable std::string geometry_path;
    mutable std::uint64_t geometry_revision = 0;
    mutable bool geometry_cached = false;
    mutable StageGeometry geometry;

    const StageGeometry& visible_geometry(const StageGeometry& source) const {
        static const StageGeometry empty;
        return scenery_visible ? source : empty;
    }

    const StageGeometry& cached_geometry(const std::string& path, std::uint64_t revision) const {
        if (!geometry_cached || path != geometry_path || revision != geometry_revision) {
            geometry_path = path;
            geometry_revision = revision;
            geometry = path.empty() ? StageGeometry{} : load_stage_geometry(path);
            geometry_cached = true;
        }
        return geometry;
    }
};

inline const char* stage_preview_label(StagePreviewButton b, bool enabled) {
    switch (b) {
    case StagePreviewButton::Mode: return enabled ? "Plan" : "3D";
    case StagePreviewButton::Orbit: return "Orbit";
    case StagePreviewButton::Pan: return "Pan";
    case StagePreviewButton::ZoomOut: return "-";
    case StagePreviewButton::ZoomIn: return "+";
    case StagePreviewButton::Fit: return "Fit";
    case StagePreviewButton::Scenery: return "Decor";
    default: return "";
    }
}

// Preview is synchronous software rendering. Keep it simulation-only until
// rendering and real output cadence have been independently measured together.
inline bool stage_preview_output_safe(const char* protocol) {
    return protocol==nullptr || std::string_view(protocol).empty() || std::string_view(protocol)=="none";
}

inline bool stage_preview_action(StagePreviewState& state, StagePreviewButton b,
                                 const StageGeometry& geometry, const Stage3DScene& scene) {
    if (b == StagePreviewButton::Mode) {
        state.enabled = !state.enabled;
        if (state.enabled) stage_3d_fit(state.camera, state.visible_geometry(geometry), scene);
        return true;
    }
    if (!state.enabled) return false;
    switch (b) {
    case StagePreviewButton::Scenery: state.scenery_visible = !state.scenery_visible; return true;
    case StagePreviewButton::Orbit: state.pan = false; return true;
    case StagePreviewButton::Pan: state.pan = true; return true;
    case StagePreviewButton::ZoomOut: stage_3d_zoom(state.camera,-1); return true;
    case StagePreviewButton::ZoomIn: stage_3d_zoom(state.camera,1); return true;
    case StagePreviewButton::Fit: stage_3d_fit(state.camera, state.visible_geometry(geometry), scene); return true;
    default: return false;
    }
}

} // namespace gma2port

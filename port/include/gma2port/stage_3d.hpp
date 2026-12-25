#pragma once
#include "gma2port/stage_view.hpp"
#include "gma2port/surface.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gma2port {

// Native preview convention: metres, X across stage, Y depth, Z up. These
// positions are guarded native XYZ, explicit operator-authored placements or
// distinctly labelled preview-only automatic layout, never guessed show XYZ.
struct StageVec3 { float x=0, y=0, z=0; bool operator==(const StageVec3&) const = default; };
struct StageCamera {
    StageVec3 target{0,0,2};
    float yaw=35, pitch=30, distance=18;
    float roll=0;
    // Zero = legacy independent preview focal length. Native camera field is radians.
    float fov_radians=0;
    bool wireframe=false;
    bool operator==(const StageCamera&) const = default;
};
struct Stage3DFixture {
    int fixture=0; // internal patch identity; label uses public identity
    std::string label;
    StageVec3 position, direction{0,0,-1};
    std::uint32_t color=0xffffff; // 0xRRGGBB, normalized hue; intensity separate
    float intensity=0, beam_angle=22; // intensity [0,1], full cone opening degrees
    bool selected=false, placed=false, light_known=false, approximate=false;
    bool native_position=false;
};
struct Stage3DScene {
    std::vector<Stage3DFixture> fixtures;
    std::size_t automatic_count=0, unresolved_count=0, omitted_count=0;
    std::size_t native_count=0;
};
struct Stage3DPoint { float x=0,y=0,depth=0; };

[[nodiscard]] bool valid_stage_camera(const StageCamera&);

// Decode a native class-61 *payload* with exact modern framing. This does not
// choose a camera; profile/default selection belongs to the View importer.
// Unassigned origin/identity, orthographic and malformed cameras are refused.
[[nodiscard]] std::optional<StageCamera> decode_native_stage_camera(std::span<const std::byte>);

// One shared camera/projection for rendering, interactions and fixture hit tests.
[[nodiscard]] std::optional<Stage3DPoint> stage_3d_project(const StageCamera&, Rect, StageVec3);
void stage_3d_orbit(StageCamera&, float dx, float dy);
void stage_3d_pan(StageCamera&, float dx, float dy);
void stage_3d_zoom(StageCamera&, float wheel_steps);
void stage_3d_fit(StageCamera&, const StageGeometry&, const Stage3DScene&);
[[nodiscard]] int stage_3d_pick_fixture(const StageCamera&, Rect, const Stage3DScene&, int x, int y);

// Dependency-free perspective preview, clipped to rect and the Surface viewport.
// Scenery uses decoded geometry; fixtures use generic proxy meshes and the
// effective native DMX result. No network or physical output, no vendor assets.
struct Stage3DRenderStats {
    bool reduced_resolution=false, geometry_limited=false, budget_limited=false;
    std::size_t fixtures_omitted=0, beams_omitted=0;
    std::size_t mesh_triangles=0, wireframe_segments=0;
};
Stage3DRenderStats render_stage_3d(Surface&, Rect, const StageGeometry&, const Stage3DScene&, const StageCamera&);

class PatchTable;
struct PatchEntry;
// Effective DMX-based approximate light sample for exactly one fixture (without scene size cap).
[[nodiscard]] Stage3DFixture fixture_light_sample(const PatchTable&, const PatchEntry&,
                                                   const std::vector<std::uint8_t>& frame);
class Console;
[[nodiscard]] Stage3DScene stage_3d_scene(const Console&, const std::vector<int>& selected);

} // namespace gma2port

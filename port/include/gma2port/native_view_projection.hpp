#pragma once
#include "gma2port/native_view_import.hpp"
#include "gma2port/ui.hpp"
#include <array>
#include <optional>
#include <string_view>
namespace gma2port {
struct NativeGridSize {int columns=0,rows=0;bool operator==(const NativeGridSize&)const=default;};
[[nodiscard]] std::optional<NativeGridSize> parse_native_grid_size(std::string_view text);
struct NativeProjectionOptions {
    // User-supplied source grid for Extern 1/2, in raw original cells. A
    // supplied grid must contain *every* stored window in that profile.
    std::array<std::optional<NativeGridSize>,2> external_grids{};
    bool native_physical_available=true; // actual importer may explicitly refuse full native namespace
};
// Minimum visible virtual canvases: actual occupied extents + measured 15×10
// default external workspace, never an assertion of the authored canvas.
[[nodiscard]] std::array<NativeGridSize,2> native_external_minimums(const NativeProfile& profile);
struct NativeProjectedProfile {
    SessionState::UserViews views;
    SessionState::UserViews::ScreenSet working;
    std::vector<std::string> diagnostics,geometry_notices;
    bool options_valid=true;
    std::size_t windows=0, buttons=0;
};
NativeProjectedProfile project_native_profile(const NativeProfile& profile,unsigned page,const NativeProjectionOptions& options={});
}

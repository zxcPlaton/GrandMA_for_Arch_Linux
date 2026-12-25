#pragma once
#include "gma2port/native_view_import.hpp"
#include "gma2port/ui.hpp"
namespace gma2port {
// Independent application geometry; never infer a canvas from occupied widgets.
// A profile is interpreted as one explicitly selected ViewButton page. Other
// pages remain available in the raw decoded profile. Unknown external grid
// sizes or oversized arrangements are refused, not silently rescaled/truncated.
struct NativeProjectedProfile {
    SessionState::UserViews views;
    SessionState::UserViews::ScreenSet working;
    std::vector<std::string> diagnostics;
    std::size_t windows=0, buttons=0;
};
NativeProjectedProfile project_native_profile(const NativeProfile& profile,unsigned page);
}

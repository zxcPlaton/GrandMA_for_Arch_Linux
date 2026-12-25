#pragma once
#include "gma2/container.hpp"
#include "gma2port/stage_3d.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace gma2port {
// This is an independently decoded serialized profile, not a runtime object.
// IDs exposed here are 1-based pool/page/slot positions. display is 0-based.
struct NativeViewWidget { std::uint32_t type=0; unsigned display=0; bool focus=false, scroll_focus=false; int x=0,y=0,rows=0,cols=0; };
struct NativeView { unsigned slot=0; std::string name; std::uint32_t display_mask=0; std::vector<NativeViewWidget> widgets; };
struct NativeViewButton { unsigned slot=0; std::uint32_t object_type=0; std::uint32_t object_pool_index=0; unsigned view_slot=0; std::uint32_t object_index=0; };
struct NativeViewPage { unsigned slot=0; std::string name; unsigned slot_count=0; std::map<unsigned,NativeViewButton> buttons; };
struct NativeProfile { unsigned slot=0; std::string name; bool camera_collection_present=false; std::optional<StageCamera> default_camera; std::string camera_diagnostic; std::map<unsigned,NativeView> displays,views; std::map<unsigned,NativeViewPage> pages; };
struct NativeViewImport { enum class DecodeState {Missing,Unsupported,Corrupt,Ok}; DecodeState status=DecodeState::Missing; std::map<unsigned,NativeProfile> profiles; std::string diagnostic; };
NativeViewImport decode_native_views(const gma2::Container& container);
}

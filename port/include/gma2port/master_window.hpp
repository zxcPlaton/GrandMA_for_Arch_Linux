#pragma once
#include "gma2/container.hpp"
#include "gma2port/group_master.hpp"
#include "gma2port/native_master_assignments.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <optional>
#include <vector>
namespace gma2port {
// EGRM native master catalogue is not the old Master Section overlay.
// Raw source scalar is kept opaque: no mapping from native fader encoding
// to BPM/rate/level is inferred without separately measured semantics.
struct SpecialMasterRecord {unsigned family=0,slot=0;std::uint32_t native_id=0;std::string name;std::optional<std::uint32_t> raw_level;bool native=false;bool framing_verified=false;};
struct SpecialMasterInventory {enum class State{Missing,Unsupported,Corrupt,Ok} state=State::Missing;std::array<std::vector<SpecialMasterRecord>,5> families;std::string diagnostic;};
[[nodiscard]] SpecialMasterInventory decode_native_special_masters(const gma2::Container&);
[[nodiscard]] SpecialMasterInventory local_special_master_identities();
enum class MasterWindowTab { Group, Speed, Rate, Playback };
struct MasterWindowState {MasterWindowTab tab=MasterWindowTab::Group;std::size_t first=0;};
struct MasterCardGeometry {Rect frame,title,fader,full,zero;};
struct MasterWindowLayout {Rect pane,header,body,up,down;std::array<Rect,4> tabs{};std::array<Rect,6> bulk{};std::vector<MasterCardGeometry> cards;};
[[nodiscard]] MasterWindowLayout master_window_layout(Rect,MasterWindowTab,std::size_t total);
void render_master_window(Surface&,const Theme&,Rect,const GroupMasterStore&,const ExecutorBank&,const Programmer&,const SpecialMasterInventory&,const MasterWindowState&,const NativeMasterAssignments* native=nullptr);
struct MasterWindowAction {bool consumed=false,ok=true;std::optional<GroupMasterAddress> locate;std::string message;};
[[nodiscard]] MasterWindowAction master_window_click(GroupMasterStore&,const ExecutorBank&,const Programmer&,const SpecialMasterInventory&,MasterWindowState&,Rect,int,int,int,const NativeMasterAssignments* native=nullptr);
}

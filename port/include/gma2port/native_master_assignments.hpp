#pragma once
#include "gma2port/group_master.hpp"
#include "gma2/container.hpp"
#include <array>
#include <map>
#include <iosfwd>
#include <optional>
#include <string>
namespace gma2port {
// Target identity and raw source controls, not a decoded native master mode.
// A native assignment is never automatically activated on loading a show.
struct NativeMasterAssignment {
    unsigned page=0,executor=0;
    std::uint32_t target_class=0,target_id=0,target_aux=0;
    unsigned slot=0,family=0; // 75: group slot; 98: special-master family + slot
    std::string label;
    bool resolved=false,raw_controls_present=false;
    std::array<std::uint32_t,13> raw_controls{};
    bool operator==(const NativeMasterAssignment&)const=default;
};
struct NativeMasterAssignments {
    enum class State { Missing, Unsupported, Corrupt, Ok };
    State state=State::Missing;
    std::map<GroupMasterAddress,NativeMasterAssignment> assignments;
    std::string diagnostic;
    bool operator==(const NativeMasterAssignments&)const=default;
};
[[nodiscard]] NativeMasterAssignments decode_native_master_assignments(const gma2::Container&);
// Bounded own-format records. Only authored local modes and source metadata
// persist; no running external or native controls are claimed.
[[nodiscard]] bool write_master_assignments(std::ostream&,const GroupMasterStore&,const NativeMasterAssignments&);
[[nodiscard]] bool read_master_assignments(std::istream&,GroupMasterStore&,NativeMasterAssignments&);
}

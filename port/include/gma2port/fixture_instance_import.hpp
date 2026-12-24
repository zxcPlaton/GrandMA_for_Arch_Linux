#pragma once
#include "gma2port/fixture_profile.hpp"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gma2port {

// Instance export is not a fixture-type definition. Keep the source patch
// number raw and allow an absolute-address display (MA2 uses 512-channel
// universes, 0 means unpatched). It still specifies no physical footprint or
// channel-to-attribute map.
struct FixtureInstanceInspection {
    std::string name;
    std::uint32_t fixture_id = 0, channel_id = 0, fixture_index = 0;
    std::string fixture_type_name;
    std::uint32_t fixture_type_no = 0, subfixture_index = 0, patch_address = 0;
    std::size_t channel_records = 0; // informational only; never a footprint
    std::vector<std::string> unsupported_metadata;
};

struct FixtureInstanceResult {
    bool ok = false;
    FixtureInstanceInspection instance;
    std::string error;
};

// Read a single regular XML file, without following a final symlink or
// loading schemas/entities. No registry or show mutations.
[[nodiscard]] FixtureInstanceResult inspect_fixture_instance(const std::filesystem::path& file);
// Inspect an already securely read buffer with the same resource restrictions.
[[nodiscard]] FixtureInstanceResult inspect_fixture_instance_xml(std::string_view xml);
// A human-readable inspection result only; does not execute or construct a
// Patch command. Type candidates reflect the registry at the time of the call.
[[nodiscard]] std::string fixture_instance_inspection_diagnostic(const FixtureInstanceResult& result);

enum class FixtureInstanceTypeStatus { Missing, Ambiguous, Unique };
struct FixtureInstanceTypeMatch {
    FixtureInstanceTypeStatus status = FixtureInstanceTypeStatus::Missing;
    std::string profile_id;
};

// An exact case-folded canonical ID or imported display-name match is only
// a candidate, not proof of mode compatibility. Local No is not a registry ID.
[[nodiscard]] FixtureInstanceTypeMatch resolve_fixture_instance_type(const FixtureInstanceInspection& instance);

} // namespace gma2port

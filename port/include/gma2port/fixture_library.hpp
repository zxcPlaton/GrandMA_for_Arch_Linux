#pragma once

#include "gma2port/fixture_profile.hpp"
#include "gma2port/fixture_instance_import.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace gma2port {

struct FixtureLibraryInstance {
    std::string source;
    FixtureInstanceResult result;
};

struct FixtureLibraryScan {
    std::vector<FixtureProfile> profiles;
    std::vector<FixtureLibraryInstance> instances; // inspection only, never registered or patched
    std::vector<std::string> diagnostics; // relative file path + warning/refusal reason
    bool ok = true; // false means the entire directory scan was refused (not a single bad file)
};

// Read a user-owned MA2 fixture-type library without changing the registered
// profiles, the show or the files. A supported type has one physical module and
// one instance; only explicit coarse/fine offsets define its DMX footprint.
[[nodiscard]] FixtureLibraryScan scan_fixture_library(const std::filesystem::path& directory);

} // namespace gma2port

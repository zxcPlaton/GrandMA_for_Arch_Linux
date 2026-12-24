#pragma once
#include "gma2port/fixture_library.hpp"
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <exception>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gma2port {

struct FixtureLibraryStartup {
    std::size_t added = 0;
    bool explicit_directory_ok = true;
    std::vector<std::string> diagnostics;
};

// Use the real executable location, not the current working directory. Portable
// release layout is root/bin/gma2-port and root/fixtures/*.xml. An explicit
// directory replaces defaults so an installation can select its own library.
inline FixtureLibraryStartup load_fixture_library_at_startup(
    const char* argv0, const std::optional<std::filesystem::path>& explicit_path) {
    namespace fs = std::filesystem;
    FixtureLibraryStartup result;
    std::vector<fs::path> paths;
    if (explicit_path) {
        paths.push_back(*explicit_path);
    } else {
        std::error_code ec;
        auto exe = fs::read_symlink("/proc/self/exe", ec);
        if (ec) {
            ec.clear();
            exe = fs::absolute(argv0, ec);
        }
        if (!ec && !exe.empty()) {
            const auto prefix = exe.parent_path().parent_path();
            paths.push_back(prefix / "fixtures");
            paths.push_back(prefix / "share" / "gma2port" / "fixtures");
        }
        const char* xdg = std::getenv("XDG_DATA_HOME");
        const char* home = std::getenv("HOME");
        if (xdg && *xdg && fs::path(xdg).is_absolute())
            paths.emplace_back(fs::path(xdg) / "gma2port" / "fixtures");
        else if (home && *home && fs::path(home).is_absolute())
            paths.emplace_back(fs::path(home) / ".local" / "share" / "gma2port" / "fixtures");
    }
    const auto report = [&](const std::string& msg) {
        result.diagnostics.push_back(msg);
        std::fprintf(stderr, "fixture-library: %s\n", msg.c_str());
    };
    bool any_directory = false;
    std::set<fs::path> visited;
    for (const auto& path : paths) {
        std::error_code ec;
        const bool directory = fs::is_directory(path, ec);
        if (!directory) {
            if (explicit_path) {
                result.explicit_directory_ok = false;
                report(path.string() + ": not an accessible fixtures directory");
            } else if (ec && ec != std::errc::no_such_file_or_directory) {
                report(path.string() + ": " + ec.message());
            }
            continue;
        }
        any_directory = true;
        const auto canonical = fs::weakly_canonical(path, ec);
        if (!visited.insert(ec ? path : canonical).second)
            continue;
        std::fprintf(stderr, "fixture-library: scanning %s\n", path.c_str());
        try {
            const auto scan = scan_fixture_library(path);
            for (const auto& diagnostic : scan.diagnostics)
                report(path.string() + ": " + diagnostic);
            // Register independently so a conflicting definition cannot hide
            // unrelated usable files. The registry refuses collisions with
            // built-in or previously loaded profile identities.
            for (const auto& profile : scan.profiles) {
                const auto registration = register_fixture_profiles({profile});
                if (!registration.ok) {
                    report(path.string() + "/" + profile.source + ": " + registration.message);
                    continue;
                }
                result.added += registration.added;
                std::fprintf(stderr, "fixture-library: accepted %s (%s; known %u DMX channels)\n",
                             profile.name.c_str(), profile.display_name.c_str(),
                             static_cast<unsigned>(profile.footprint()));
            }
        } catch (const std::exception& e) {
            report(path.string() + ": scan failed: " + e.what());
            if (explicit_path)
                result.explicit_directory_ok = false;
        }
    }
    if (!any_directory && !explicit_path)
        report("No fixture library directory found; using built-ins");
    std::fprintf(stderr, "fixture-library: %zu profile(s) added, %zu diagnostic(s)\n",
                 result.added, result.diagnostics.size());
    return result;
}

} // namespace gma2port

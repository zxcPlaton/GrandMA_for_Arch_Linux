#pragma once
#include "gma2port/ui.hpp"
#include "gma2port/patch.hpp"
#include <string>

namespace gma2port {

// Builds the port's view of a real show file.
//
// This lives in its own unit because both the live window and the offscreen
// renderer must draw the *same* data. When the offscreen renderer carried its
// own synthetic numbers, a screenshot could look right while the window showed
// something else entirely.
[[nodiscard]] ShowSummary load_summary(const std::string& path);

// Fills `patch` with the fixture addresses the show file actually carries.
//
// Returns how many fixtures were patched. Only fixtures whose subfixture names a
// real address are added: measured on real shows, a fixture with no subfixture, or
// whose subfixture address is all ones, has no patch anywhere in the file, and
// inventing one would put light on the wrong channels. A small return value
// therefore means "this show is mostly unpatched", which is information, not a
// failure.
std::size_t load_patch_from(const ShowSummary& summary, PatchTable& patch);

} // namespace gma2port

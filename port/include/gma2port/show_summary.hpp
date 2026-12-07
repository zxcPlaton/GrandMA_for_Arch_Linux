#pragma once
#include "gma2port/ui.hpp"
#include <string>

namespace gma2port {

// Builds the port's view of a real show file.
//
// This lives in its own unit because both the live window and the offscreen
// renderer must draw the *same* data. When the offscreen renderer carried its
// own synthetic numbers, a screenshot could look right while the window showed
// something else entirely.
[[nodiscard]] ShowSummary load_summary(const std::string& path);

} // namespace gma2port

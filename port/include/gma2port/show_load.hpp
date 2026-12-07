#pragma once
#include "gma2port/show_summary.hpp"
#include "gma2port/console.hpp"
namespace gma2port {
// Copies the cue hierarchy recovered from a show file into the running console.
//
// The show reader recovers cue NUMBERS and TIMING but not recorded light levels:
// those are stored in an encoding that has not been located, so a cue goes in with
// its timing and an empty picture. Loading the timing is still the difference
// between a loaded show whose sequences can be started and one where every Go says
// "cue 1 does not exist".
//
// Returns the number of cues installed. Never invents levels.
std::size_t load_cues_into(Console& console, const ShowSummary& summary);
}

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

// Installs native Group slots using verified subfixture owner IDs, not user labels.
std::size_t install_native_groups(Programmer& programmer,const ShowSummary& summary,
    const PatchTable& patch,const gma2::Container& container,const std::vector<gma2::TreeNode>& tree);

// Copies the show's stored preset values into the programmer so a pool click or `Preset t.s`
// recalls real levels. Uses `read_preset_values` (simple 52-byte tails, targeted simple presets and
// 16-byte multi-entry records) and maps preset target channel ids to (fixture, attribute) through
// the loaded patch and the show's class-33 attribute table. Presets whose body yields no readable
// values are not stored (never invented). Returns the number of presets installed.
std::size_t load_presets_into(Programmer& programmer, const ShowSummary& summary,
                              const PatchTable& patch);
}

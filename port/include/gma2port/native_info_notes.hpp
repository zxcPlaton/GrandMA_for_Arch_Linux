#pragma once

#include "gma2/container.hpp"
#include "gma2port/info_window.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gma2port {

// Only positively decoded objects are in known_objects. A missing note in
// that set means a proved empty note; an absent key outside it means that
// the native source was not decoded. Never treat an unsupported layout as
// an empty editable Info field.
struct NativeInfoNotes {
    InfoNoteStore notes;
    std::set<InfoObjectKey> known_objects;
    std::vector<std::string> diagnostics;
    // Exact source pool slot -> Console sequence address, established by
    // matching each structural class93 record header to the canonical
    // hierarchy. Holes remain holes here even though current Console
    // addresses are compact live ordinals.
    std::map<int,int> source_sequence_slots;
};

// Read measured 3.9.63.11 sequence and single-part cue Info records,
// and only the identical positively validated empty shapes in 3.9.60.38.
// Present/variant fields in 3.9.60.38 remain unknown.
// Does not mutate the source container. Notes use the Console's actual
// sequence/cue addresses, translated only through matching record headers
// in the canonical live hierarchy. Source positional slots remain explicit.
[[nodiscard]] NativeInfoNotes decode_native_info_notes(const gma2::Container& source);

} // namespace gma2port

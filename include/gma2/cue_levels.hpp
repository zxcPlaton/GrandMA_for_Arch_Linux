#pragma once
#include "gma2/container.hpp"
#include "gma2/tree.hpp"

#include <cstdint>
#include <map>
#include <vector>

namespace gma2 {

// One stored level or position from a cue, resolved to where it lands on the wire.
//
// A cue id indexes the class-47 channels in fixture DFS order. The address
// uses class-47 payload+28 (0-based), not the legacy subfixture+32 hypothesis.
struct CueLevel {
    std::uint16_t address = 0; // 1-based DMX address of the patched block
    // The channel id this record names. Writing a level needs it: the record is addressed by
    // id, not by DMX address, and probing for the id by trial writes would have set every
    // candidate id to the value being written.
    std::uint32_t id = 0;
    float value = 0.0f;        // percent (0..100) or degrees for position channels
    bool percent = false;      // true when the flags word marked a percentage
};

// One cue's decoded picture.
struct CueLevels {
    std::size_t cue_position = 0; // 1-based order inside its sequence
    std::vector<CueLevel> levels;
    // False when this cue cannot be written honestly: two of its records land on one
    // address, so the later would silently overwrite the earlier, or a record names a
    // channel the show has not patched. A caller loads only trusted cues.
    bool trusted = true;
};

// Decodes every cue of every sequence.
//
// `address_map_reliable` is true only when every decoded cue is trusted. It is a
// summary; the per-cue `trusted` flag is what a loader should act on, so one broken
// cue does not darken a whole show.
struct CueLevelDecode {
    std::map<std::size_t, std::vector<CueLevels>> sequences;
    bool address_map_reliable = false;
    std::size_t untrusted_cues = 0;
    std::size_t unpatched_channels = 0; // channels the show never patched
    std::size_t patched_channels = 0;
};

// Single source of native patch addresses. Pointers refer to the supplied roots.
// A fixture is representable only as a disjoint, contiguous universe-1 block;
// missing, mixed, overflow, duplicate and overlapping addresses are never guessed.
enum class NativePatchStatus { Unpatched, Valid, Refused };
struct NativeFixturePatch {
    const TreeNode* fixture = nullptr;
    std::vector<const TreeNode*> channels;
    std::vector<std::uint16_t> addresses; // aligned to channels (DFS ids)
    std::uint16_t base = 0;
    NativePatchStatus status = NativePatchStatus::Unpatched;
};
[[nodiscard]] std::vector<NativeFixturePatch>
resolve_native_patch(const Container& container, const std::vector<TreeNode>& roots);

[[nodiscard]] CueLevelDecode
decode_cue_levels(const Container& container, const std::vector<TreeNode>& roots);

// Total number of channel records, i.e. the size of the id space.
[[nodiscard]] std::size_t channel_count(const std::vector<TreeNode>& roots);

// Writes one cue level in place. Returns how many records were written (0 when the cue has
// no record for that channel id).
//
// No byte shifting: a level record is a fixed 20 bytes, so changing its value cannot move an
// endpoint. That makes this a far smaller operation than rewriting a name, and it can be
// checked by re-reading the cue -- the decoder is the oracle.
//
// Refuses to touch a record whose flags word is not a level record: a wrong match would
// corrupt a neighbouring channel's level instead of failing.
std::size_t write_cue_level(Container& container, std::size_t cue_payload_offset,
 std::size_t cue_payload_end, std::uint32_t channel_id, float value);
} // namespace gma2

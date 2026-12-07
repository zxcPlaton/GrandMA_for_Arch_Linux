#pragma once
#include "gma2/container.hpp"
#include "gma2/tree.hpp"

#include <cstdint>
#include <map>
#include <vector>

namespace gma2 {

// One stored level or position from a cue, resolved to where it lands on the wire.
//
// The chain was established by measurement (see evidence/native-cue-levels-located.md):
// a level record in the DB_CUE body carries an id; that id is the DFS position of a
// DB_CHANNEL record; the channel record carries its DMX address at +36. The address is
// what matters for output -- whether the channel is a dimmer or a colour makes no
// difference to writing the byte.
struct CueLevel {
    std::uint16_t address = 0; // 0-based DMX address, as stored
    float value = 0.0f;        // percent (0..100) or degrees for position channels
    bool percent = false;      // true when the flags word marked a percentage
};

// One cue's decoded picture.
struct CueLevels {
    std::size_t cue_position = 0; // 1-based order inside its sequence
    std::vector<CueLevel> levels;
};

// Decodes every cue of every sequence. Only levels for channels the show actually
// has are returned; a record whose id falls outside the channel table is refused
// rather than clamped onto a neighbouring address.
//
// `address_map_reliable` is false when two channels resolve to the same DMX address.
// The channel field at +36 is NOT an absolute address -- measured: 386 channels gave
// only 52 distinct values across nine universes' worth of restarts (see
// evidence/native-cue-levels-located.md). When two channels share a value they land
// on the same output channel and the later record wins, so a decoder that reports
// levels anyway would drive a subtly wrong rig. Callers must check this flag before
// writing anything to the wire.
struct CueLevelDecode {
    std::map<std::size_t, std::vector<CueLevels>> sequences;
    bool address_map_reliable = false;
    std::size_t colliding_channels = 0;
};

[[nodiscard]] CueLevelDecode
decode_cue_levels(const Container& container, const std::vector<TreeNode>& roots);

// Total number of channel records, i.e. the size of the id space.
[[nodiscard]] std::size_t channel_count(const std::vector<TreeNode>& roots);

} // namespace gma2

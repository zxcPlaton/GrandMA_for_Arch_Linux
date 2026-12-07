#pragma once
#include "gma2port/fixture_profile.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gma2port {

// Per-attribute programmer levels, keyed by (fixture, attribute name) exactly as
// the user typed the attribute. Kept as its own type so the parameter order can
// never be confused with the dimmer map.
using AttributeLevels = std::map<std::pair<int, std::string>, double>;

// One patch entry: where a fixture's channels actually live on the wire.
//
// The console patches a fixture to a universe and a start address; a fixture
// then occupies `footprint` consecutive channels. Without this, output could only
// assume fixture N is channel N, which is wrong for every real show.
struct PatchEntry {
    int fixture = 1;
    // Universe is 1-based, the same number a user types. The Art-Net sender is
    // 0-based on the wire, so exactly one place converts: the sender. Storing
    // 0-based here as well would make the two disagree silently.
    std::uint16_t universe = 1; // 1-based, 1..65535
    std::uint16_t address = 1;  // 1-based, 1..512
    std::uint16_t footprint = 1;
};

// Fixture patch table. Addresses are validated: a fixture whose channels would
// run past 512 is rejected instead of wrapping into the next universe, because
// silent wrapping would light the wrong fixtures.
class PatchTable {
public:
    static constexpr std::uint16_t kMaxAddress = 512;

    // Adds or replaces the entry for `fixture`. Returns false and sets `error`
    // when the address range is impossible or the footprint is zero.
    bool set(const PatchEntry& entry);
    [[nodiscard]] std::string error() const { return error_; }

    [[nodiscard]] const PatchEntry* find(int fixture) const;

    // Fixture type name for a fixture, or "" when it is a plain dimmer. Held in the
    // table rather than in PatchEntry so adding types did not force every existing
    // aggregate initialiser to spell an empty string.
    void set_type(int fixture, std::string type);
    [[nodiscard]] std::string type_of(int fixture) const;
    [[nodiscard]] const std::map<int, std::string>& types() const { return types_; }
    [[nodiscard]] std::size_t size() const { return entries_.size(); }
    [[nodiscard]] const std::vector<PatchEntry>& entries() const { return entries_; }

    void clear() {
        entries_.clear();
        types_.clear();
    }

    // Largest universe referenced, so a sender knows how many universes to emit.
    [[nodiscard]] std::uint16_t max_universe() const;

private:
    std::vector<PatchEntry> entries_;
    std::map<int, std::string> types_;
    std::string error_;
};

// Writes programmer percentages into a full DMX frame for one universe, using
// the patch table. `universe` is 1-based, matching both the command and the patch
// entry. Fixtures that are not patched are skipped rather than being placed at a
// guessed address.
//
// `attributes` carries per-attribute levels keyed by (fixture, attribute name),
// and is what makes an RGBW fixture actually output colour instead of lighting
// only its first channel. An attribute the fixture's type does not have is
// ignored here; the console refuses it at command time instead.
[[nodiscard]] std::vector<std::uint8_t> percent_to_dmx_patched(
    const std::map<int, double>& values, const PatchTable& patch, std::uint16_t universe,
    const std::map<std::pair<int, std::string>, double>& attributes = {});

// Overlays raw channel levels, 1-based channel number -> percent, onto a frame.
// This is the channel layer: `Channel 10 At 50` drives wire channel 10 without
// going through the patch. Channels past 512 are ignored rather than wrapping
// into the next universe, which would light a different rig.
void apply_raw_channels(std::vector<std::uint8_t>& frame,
                        const std::map<int, double>& channels);

} // namespace gma2port

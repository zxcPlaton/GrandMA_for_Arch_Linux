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

struct StagePlacement {
    double x=0, y=0, z=0, yaw=0, pitch=0;
    bool native_xyz=false;
    bool operator==(const StagePlacement&) const = default;
};
[[nodiscard]] bool valid_stage_placement(const StagePlacement&);

// One patch entry: where a fixture's channels actually live on the wire.
//
// The console patches a fixture to a universe and a start address; a fixture
// then occupies `footprint` consecutive channels. Without this, output could only
// assume fixture N is channel N, which is wrong for every real show.
struct PatchEntry {
    bool operator==(const PatchEntry&) const = default;
    int fixture = 1;
    // Universe is 1-based, the same number a user types. The Art-Net sender is
    // 0-based on the wire, so exactly one place converts: the sender. Storing
    // 0-based here as well would make the two disagree silently.
    std::uint16_t universe = 1; // 1-based, 1..65535
    std::uint16_t address = 1;  // 1-based, 1..512
    std::uint16_t footprint = 1;
    // The fixture's own NAME from the show, empty for a patch the port built without one. The Fixture
    // Sheet's second column is "Name" on the desk, and this port printed the DMX destination there
    // instead ("U1 @ 1 +11" under a "Name" heading) because the entry had nowhere to keep a name.
    //
    // Measured offset: the class-45 payload holds the length at +24 and the bytes at +28. Checked against
    // every fixture in three shows -- 83/83, 174/174, 74/74 -- so it is a fixed field, not a guess fitted
    // to one file.
    std::string name;
    std::optional<StagePlacement> stage_position;

    // The show's own Fixture ID and Channel ID, stored in class 45 immediately after the name:
    // [u32 0x30][u32 fixture_id][u32 channel_id]. Measured on the real shows: mean girls 170/170
    // patched records carry the pair (Balc WASH 1 -> 101/101, LEDRGB18 1 -> 667/91, i.e. the two
    // identifiers differ), theatre 70/70, deepseek 83/83, vpu 7/7 (channel_id 0 there). Zero means
    // the show carried no id for this record (templates `[Preset] ...`), never "fixture zero".
    std::uint32_t fixture_id = 0;
    std::uint32_t channel_id = 0;
    // New wizard-authored Channel IDs explicitly opt into logical routing.
    // Older own-format and decoded native records lack this marker; their raw
    // U1 Channel command behavior is not silently rewritten.
    bool authored_channel_id = false;

    // Brace-initialisable from the four positional fields alone, so the twenty-odd call sites that say
    // `PatchEntry{n, u, addr, fp}` keep compiling AND keep warning-free: a plain aggregate would report
    // "missing initializer for member 'name'" at every one of them. The name is show data that most call
    // sites do not have, and an empty name is the honest state for a patch built without a show file.
    PatchEntry() = default;
    PatchEntry(int fx, std::uint16_t uni, std::uint16_t a, std::uint16_t fp,
               std::string nm = {})
        : fixture(fx), universe(uni), address(a), footprint(fp), name(std::move(nm)) {}
};

// A fixture-wizard transaction. Address is the absolute one-based address
// across 512-channel universes; IDs increment independently, zero stays absent.
struct PatchBatchRequest {
    std::string type, name;
    std::uint32_t quantity=0, fixture_id=0, channel_id=0, absolute_address=0;
    std::optional<std::uint16_t> reserve_footprint;
    // Optional explicit IDs in physical patch order, one positive ID per fixture. Empty retains
    // consecutive or absent namespace behavior; no existing fixture is renumbered.
    std::vector<std::uint32_t> fixture_ids{}, channel_ids{};
};
struct PatchBatchResult {
    bool ok=false;
    std::vector<int> fixtures; // stable internal fixture keys
    std::string message;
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
    [[nodiscard]] PatchBatchResult add_batch(const PatchBatchRequest& request);
    bool set_stage_position(int fixture, const StagePlacement&);
    [[nodiscard]] std::string error() const { return error_; }

    [[nodiscard]] const PatchEntry* find(int fixture) const;
    [[nodiscard]] bool has_authored_channel_ids() const;
    [[nodiscard]] const PatchEntry* find_authored_channel_id(int id) const;

    // Removes one fixture's patch entry. Returns false when the fixture was not patched.
    //
    // §A6 needs this: the Fixtures table's bottom bar must act on the SELECTED fixtures, and a Delete
    // Fixture that could not actually unpatch anything would be a button that lies. Kept beside set()
    // so the table is the only place that owns its entries.
    bool erase(int fixture);

    // Fixture type name for a fixture, or "" when it is a plain dimmer. Held in the
    // table rather than in PatchEntry so adding types did not force every existing
    // aggregate initialiser to spell an empty string.
    void set_type(int fixture, std::string type);
    [[nodiscard]] std::string type_of(int fixture) const;
    [[nodiscard]] const std::map<int, std::string>& types() const { return types_; }

    // Which attribute a fixture's channel drives, by 0-based channel offset inside the
    // fixture, e.g. (fixture 2, offset 4) -> "GOBO1".
    //
    // The names come from the show's own attribute table, so a rig whose channel
    // layout this binary has never seen still resolves correctly -- that is the whole
    // point. A fixture with no entry falls back to the built-in profiles, which keeps
    // a hand-patched fixture working.
    void set_channel_attribute(int fixture, int offset, std::string name);
    void clear_channel_attributes(int fixture);
    // The attribute name for (fixture, 0-based channel offset), or empty when the show did not
    // resolve one. The Channel Sheet needs a READER: without it the names could be stored and never
    // shown, and the sheet would draw an unlabelled grid.
    [[nodiscard]] std::string channel_attribute_of(int fixture, int offset) const;
    // Channel offset that drives `attribute`, or -1. Compared case-insensitively
    // because the show stores GOBO1 while a user types `Gobo1`.
    [[nodiscard]] int channel_of_attribute(int fixture, const std::string& attribute) const;
    [[nodiscard]] std::size_t channel_attribute_count() const {
        return channel_attributes_.size();
    }
    [[nodiscard]] const std::map<std::pair<int, int>, std::string>& channel_attributes() const {
        return channel_attributes_;
    }
    [[nodiscard]] std::size_t size() const { return entries_.size(); }
    [[nodiscard]] const std::vector<PatchEntry>& entries() const { return entries_; }

    // Mirroring for pan and tilt.
    //
    // A moving head hung upside-down or facing the wrong way has its pan and tilt
    // running backwards. On the console that is a patch property, not a per-cue
    // correction: you invert once and every cue afterwards is right. Without it the
    // only way to make such a fixture behave is to reverse every value by hand,
    // which no real show does.
    //
    // Kept beside `types_` rather than in PatchEntry for the same reason the type is:
    // PatchEntry stays a plain aggregate so existing code cannot quietly break.
    void set_inverted(int fixture, bool pan, bool tilt);
    // Sets both axes from the packed byte a saved show carries: bit 1 pan, bit 2
    // tilt. Lives here rather than in the save/load code so the packing is known in
    // exactly one place -- a file reader that re-derives it is how the bits end up
    // swapped between the writer and the reader.
    void set_inverted_bits(int fixture, unsigned char bits);
    // True when the axis is inverted. An unpatched or unknown fixture is not
    // inverted, so the common case needs no stored entry at all.
    [[nodiscard]] bool pan_inverted(int fixture) const;
    [[nodiscard]] bool tilt_inverted(int fixture) const;

    void clear() {
        entries_.clear();
        types_.clear();
        inverted_.clear();
        // The attribute table belongs to the show that was unloaded: keeping it would make the
        // NEXT show's fixture offsets point at the previous show's channels.
        channel_attributes_.clear();
        error_.clear();
    }

    // Largest universe referenced, so a sender knows how many universes to emit.
    [[nodiscard]] std::uint16_t max_universe() const;

private:
    std::vector<PatchEntry> entries_;
    std::map<int, std::string> types_;
    // (fixture, channel offset) -> attribute name, from the show's attribute table.
    std::map<std::pair<int, int>, std::string> channel_attributes_;
    // Bit 1 = pan inverted, bit 2 = tilt inverted. A struct would read better but
    // would need an operator== for the map; a byte is enough and cannot disagree
    // with itself.
    std::map<int, unsigned char> inverted_;
    std::string error_;
};

// A single intensity routing decision for DMX, Highlight and Solo. Virtual
// intensity exists only for a documented color-only built-in profile.
enum class DimmerKind { Unavailable, Physical, Virtual };
struct DimmerMapping {
    DimmerKind kind = DimmerKind::Unavailable;
    int offset = -1;
    int fine_offset = -1;
    int ultra_offset = -1;
};
// Empty string is valid; authored imported attributes must use their exact
// declared non-intensity key, never a UI alias or a duplicate dimmer namespace.
[[nodiscard]] std::string validate_imported_levels(const PatchTable& patch,
    const std::map<int, double>& values, const AttributeLevels& attributes);
[[nodiscard]] std::optional<double> imported_default_percent(const PatchTable& patch,
    int fixture, const std::string& attribute);
[[nodiscard]] bool imported_mapping_valid(const PatchTable& patch, int fixture);
[[nodiscard]] bool is_dimmer_attribute(std::string name);
[[nodiscard]] DimmerMapping resolve_dimmer(const PatchTable& patch, int fixture);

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

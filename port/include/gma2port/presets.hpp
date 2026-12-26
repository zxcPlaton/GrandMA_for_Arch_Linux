#pragma once
#include "gma2/container.hpp"
#include "gma2/record.hpp"
#include <cstddef>
#include <optional>
#include <cstdint>
#include <string>
#include <vector>

namespace gma2port {

// Native 3.9.60/63 preset inventory. Class 62 is a top-level collection:
// its +72 child list contains positional class-64 pools (type 0..9), each
// class-64 +24 child list contains positional class-65 objects, including
// null slots. Type vocabulary resides in setup class 27 (+68) -> class 30
// (+32) -> class 31. Class31 explicitly stores two equal little-endian type
// indices immediately after the name and pretty-name strings.
// ALL=0, DIMMER=1, POSITION=2, GOBO=3, COLOR=4, ..., VIDEO=9.
// Do not confuse a zero-based type with a one-based object slot.
struct PresetType {
    // Stored zero-based preset type index, matching the console.
    std::uint32_t number = 0;
    // Name as the show stores it ("COLOR"); empty when the show does not name it.
    std::string name;
    // Pretty form when the show carries one ("Color"); falls back to `name`.
    std::string pretty;
};

// One preset object. `number` is "<type>.<slot>" -- the address a user would type.
struct PresetEntry {
    std::uint32_t type = 0;
    std::uint32_t slot = 0;
    std::string number;
    std::string name;
    // The type's own label, so a pool cell can say what kind of preset it is without the caller
    // looking it up again.
    std::string type_name;
};

// Decode one class-31 record, including the actual numeric type index.
// Invalid strings, truncated index fields and inconsistent duplicated indices
// are rejected rather than assigned a type from traversal order.
[[nodiscard]] std::vector<PresetType> read_preset_types(const std::byte* data, std::size_t size,
                                                        std::uint32_t class31_payload,
                                                        std::size_t class31_end);

// Both the browser summary and executable programmer consume this single
// validated native inventory. Native objects retain their exact raw record
// bounds, zero-based type, one-based slot and label; a null slot is absent.
struct NativePresetObject {
    PresetEntry entry;
    gma2::RootRecord record;
};
struct NativePresetPool {
    enum class State { Missing, Unsupported, Corrupt, Ok };
    State status = State::Missing;
    std::vector<PresetType> types;
    std::vector<NativePresetObject> objects;
    std::string diagnostic;
};
[[nodiscard]] NativePresetPool decode_native_preset_pool(const gma2::Container& container);

// Builds the preset list from the decoded hierarchy: collection -> types -> presets.
//
// A preset whose type has no name still gets its number, because the number is a fact and the name is
// a convenience. A slot with an EMPTY name is kept: an unnamed preset still exists in the show, and
// dropping it would renumber every preset after it.
struct PresetPoolInput {
    // Per type, in order: names (empty string = unnamed object; nullopt = empty slot).
    std::vector<std::vector<std::optional<std::string>>> slots_by_type;
    // Per type, in order: the BODY LABEL of each slot, when one could be read.
    //
    // Measured across mean girls: a preset the record header names carries the SAME text here
    // ("red", "wash move"), while one the header leaves blank carries the console's own automatic
    // label instead ("25%", "75%", "100%"). It is therefore a display label, NOT a level and not a
    // second name -- a dimmer preset labelled "100%" describes what it does, and feeding that number
    // to the engine as a level would be inventing semantics the bytes do not state. Using it as the
    // fallback name turns eight unnamed pool cells into eight usable ones without making anything up:
    // the desk itself wrote those words.
    std::vector<std::vector<std::string>> labels_by_type;
};

// Reads the display LABEL a preset body carries at body+0x30.
//
// This is not a level and not a second name. Measured across mean girls: a preset the record header
// names repeats that same text here ("red", "wash move"); a preset the header leaves blank carries the
// console's own automatic label ("25%", "75%", "100%"). So the label describes the preset the way the
// desk describes it, and using it as a NAME fallback is honest -- the bytes say it. Turning "100%" into
// a level would not be: the number is a label, and the level machinery expects a different grammar.
[[nodiscard]] std::string read_preset_label(const std::byte* data, std::size_t size,
                                            std::size_t body_offset, std::size_t body_end);

[[nodiscard]] std::vector<PresetEntry> build_preset_entries(const PresetPoolInput& input,
                                                            const std::vector<PresetType>& types);

// One stored level inside a preset body.
//
// Measured layouts (see evidence/ab-function-test.md, "Presets: stored levels"):
//   - Simple selection-relative dimmer (tail 52 bytes): f32 percent at tail+0x10, structured
//     sentinel `0x????fffe` at tail+0x1c (`25%` -> 25.0, `75%` -> 75.0, `100%` -> 99.75/100.0).
//   - Simple targeted (`historical sample` (GOBO type 3), tail 52): u32 channel id at tail+0x1c,
//     f32 percent at tail+0x20 (id 29 -> 2.0625).
//   - Multi-entry (`historical sample` (COLOR type 4), other sample (POSITION type 2)): 16-byte records
//     `[u32 channel_id][u32 sentinel][f32 percent][u32 0]` starting at a 4-aligned offset in
//     0x10..0x30 after the tail start (measured tail+0x1c, +0x20, +0x18, +0x20).
//
// Targets are channel ids into the class-47 DFS ordering (the same id space `cue_levels` uses).
// The `0x????fffe` sentinel is NEVER exposed as a value or fade time: every record is gated on
// low 16 bits `0xfffe` and a finite percent in 0..100.
struct PresetValue {
    // Channel id the level targets, or 0 for a selection-relative simple dimmer preset.
    std::uint32_t target_channel = 0;
    // Level in percent (the show stores 0..100 directly).
    double percent = 0.0;
};

// Decodes the stored level values from one class-65 preset body. Empty when the body has no
// recognizable values (never invents one). `expected_type` is accepted for callers that know the
// preset type; the decoded layouts are currently type-independent.
[[nodiscard]] std::vector<PresetValue> read_preset_values(const std::byte* data, std::size_t size,
                                                          std::size_t body_offset,
                                                          std::size_t body_end,
                                                          std::uint32_t expected_type = 0);

} // namespace gma2port

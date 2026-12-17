#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gma2port {

// Presets, read from the show's own preset objects.
//
// Why this exists: the pool used to be filled with class-45 names, and class 45 is the FIXTURE class
// -- so the Preset pool listed light fixtures ("Hazer", "ND 12", "Dim 100"). It then refused
// entirely, which was honest but still empty. The real objects are elsewhere.
//
// The chain was read out of the file, not assumed:
//   class 62  DB_PRESET_POOL_COLLECT_COLLECT  -- one collection
//   class 64  its children                     -- one per preset TYPE, in console order
//   class 65  DB_PRESET                        -- the presets themselves
// and class 31 DB_PRESET_TYPE carries the type NAMES ("ALL", "DIMMER", "POSITION", "GOBO", "COLOR",
// "BEAM", "FOCUS", "CONTROL", "SHAPERS", "VIDEO") in exactly the order the class-64 children appear.
// Two independent facts agreeing is what makes the numbering trustworthy: the colour presets ("red",
// "blue", "cyan") land under type 5, and type 5 is COLOR; the mover presets ("wash move", "spot
// move") land under type 3, and type 3 is POSITION.
//
// So a preset is addressed the way the desk addresses it: "<type>.<number>", e.g. "5.1" = COLOR 1.
struct PresetType {
    // 1-based index of this type, matching the console's own numbering.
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

// The preset TYPE table, in the show's order. Empty when the show carries no class-31 records, in
// which case callers must show numbers alone rather than inventing grandMA's vocabulary.
[[nodiscard]] std::vector<PresetType> read_preset_types(const std::byte* data, std::size_t size,
                                                        std::uint32_t class31_payload,
                                                        std::size_t class31_end);

// Builds the preset list from the decoded hierarchy: collection -> types -> presets.
//
// A preset whose type has no name still gets its number, because the number is a fact and the name is
// a convenience. A slot with an EMPTY name is kept: an unnamed preset still exists in the show, and
// dropping it would renumber every preset after it.
struct PresetPoolInput {
    // Per type, in order: the preset names of its slots (empty string = unnamed preset).
    std::vector<std::vector<std::string>> slots_by_type;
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
//   - Simple targeted (`theatre_demo_show` 4.1 `G1 OPEN`, tail 52): u32 channel id at tail+0x1c,
//     f32 percent at tail+0x20 (id 29 -> 2.0625).
//   - Multi-entry (`for_my_deepseek` 5.1 `red`, `theatre_demo_show` 3.1 `Centre`): 16-byte records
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

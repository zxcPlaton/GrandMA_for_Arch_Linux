#pragma once
#include "gma2/container.hpp"
#include "gma2/record.hpp"
#include "gma2/tree.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gma2 {

// What we can prove about a DB_CUE / DB_SEQUENCE object today.
struct NamedObject {
    std::uint32_t class_id = 0;
    std::size_t header_offset = 0;
    std::optional<std::string> name;
};

// Finds a display name anywhere in an object body using the MA string grammar.
//
// Why this exists: `read_object_name` assumes a fixed payload offset, which is
// only proven for legacy records. Modern (3.9.x) cue bodies store the name
// inside a nested block, so a fixed offset finds nothing there. Scanning the
// body for the length-prefixed grammar itself does find it.
//
// This is not pattern-matching for plausible text: the rule is the same
// u32-LE-length + exact-bytes grammar recovered from gma2onpc.exe 140339300,
// and the candidate must contain at least two letters so binary noise that
// happens to be printable is not reported as a name.
//
// Returns nullopt when no candidate exists. When several exist the first is
// returned; `name_candidates` exposes all of them so a caller can refuse to
// pick rather than guess.
[[nodiscard]] std::vector<std::string> scan_object_name_candidates(
    const Container& container, const RootRecord& record);

// Reads the object's `name` property.
//
// The offset is not guessed: for DB_SEQUENCE (class 93) the recovered property
// schema says property 0 is `name`, a string. The MA string grammar
// (gma2onpc.exe 140339300) then locates it at payload + 20 for legacy records.
// DB_CUE (class 95) has no recovered schema, but resolves at the same offset,
// so the rule is applied to it only because it was proven on a class we know.
//
// Returns nullopt when the bytes do not form a valid MA string, instead of
// returning junk: a wrong offset must look wrong, not plausible.
[[nodiscard]] std::optional<std::string> read_object_name(const Container& container,
                                                          const RootRecord& record);

// Convenience: every object of one class in the show tree.
[[nodiscard]] std::vector<NamedObject> collect_named(const Container& container,
                                                     std::uint32_t class_id);

// Cue timing values, read from the cue's first DB_CUE_PART.
//
// Proven against a purpose-built show (`for_my_deepseek`) whose cue carries
// fade 2.5 and delay 1.0: those exact values appear at part body offsets 0x2c
// and 0x34, and every other set value in that show is a sensible time
// (0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 15.0).
//
// A field is empty when its slot holds the -1.0 "not set" sentinel.
struct CueTiming {
    std::optional<double> in_fade;   // part body +0x2c
    std::optional<double> out_fade;  // part body +0x30
    std::optional<double> in_delay;  // part body +0x34
    std::optional<double> out_delay; // part body +0x38
    // The offsets are only valid for the canonical part shape (196-byte body).
    // Longer bodies place other data over 0x2c (measured: 35 of 515 parts in
    // one show), so those are refused rather than misread.
    bool recovered = false;
};

// One cue as it sits inside a sequence.
//
// `body_size`, `part_count` and `child_count` are structural facts taken from
// the recovered tree. Timings are read from the first part and are only valid
// when `timing.recovered` is true.
struct CueEntry {
    std::size_t position = 0; // order inside the sequence, 1-based
    std::size_t header_offset = 0;
    std::optional<std::string> name;
    std::size_t body_size = 0;   // bytes from payload start to record end
    std::size_t part_count = 0;  // DB_CUE_PART children
    std::size_t child_count = 0; // all decoded children
    bool children_decoded = false;
    CueTiming timing{};
};

// One DB_SEQUENCE with the cues found under it.
// `position` is the sequence's order in the show, not a stored cue number:
// cue numbering may be derived by the console and is not read here.
struct SequenceEntry {
    std::size_t position = 0;
    std::size_t header_offset = 0;
    std::optional<std::string> name;
    std::vector<CueEntry> cues;
};

// Walks the show tree and returns every sequence with its cues, in show order.
[[nodiscard]] std::vector<SequenceEntry> read_sequences(const Container& container);

// Same, but reuses an already-built tree. The port uses this so a show file is
// decoded once instead of once per consumer.
[[nodiscard]] std::vector<SequenceEntry> read_sequences_from(
    const Container& container, const std::vector<TreeNode>& roots);

} // namespace gma2

#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>
namespace gma2 {
// Normalized version order; on-disk modern bytes are build, patch, minor, major.
struct Version {
 std::uint8_t major, minor, patch, build;
 bool legacy_encoding;
 [[nodiscard]] std::string text() const;
};
struct Container {
 Version version;
 std::vector<std::byte> bytes;
 bool gzip;
};
// Recovered from gma2onpc.exe 140328bf0, 140328e90 and 140327f50.
// This reads the generic MA DATA envelope, NOT its object model or show semantics.
[[nodiscard]] Version decode_version_word(std::uint32_t word);
[[nodiscard]] Version parse_header(std::span<const std::byte> data);
[[nodiscard]] Container read_container(const std::filesystem::path& file,
 std::size_t max_uncompressed_bytes=256U*1024U*1024U);
// Reverse of decode_version_word. A legacy word must not be re-emitted as a modern one, so
// both encodings are produced from the flag instead of assumed.
[[nodiscard]] std::uint32_t encode_version_word(const Version& version);
// Writes the MA DATA envelope. The body is copied verbatim: records start at offset 12 and
// nothing here understands the object model, so a rewrite cannot lose or reorder anything
// the reader does not model. `container.gzip` selects the container's own compression, so a
// .show.gz stays gzip and an uncompressed MA DATA blob stays uncompressed.
void write_container(const std::filesystem::path& file, const Container& container);
// Replaces a stored string in place, keeping its length field. `text_offset` is the offset of
// the FIRST TEXT BYTE -- what `--strings` prints and what PayloadString::offset holds; the
// 4-byte length prefix sits immediately before it.
//
// Only a SAME-LENGTH edit is allowed, a measured limitation rather than a convenience:
// record boundaries in this format are absolute file offsets, so changing a payload's length
// invalidates that record's end offset and every record after it.
//
// Throws std::invalid_argument when the offset holds no string or the lengths differ.
bool replace_string_in_place(Container& container, std::size_t text_offset,
 std::string_view replacement);
// Rewrites a stored string to ANY length. `text_offset` is the first text byte (what
// --strings prints).
//
// A different length moves every absolute record endpoint at or after the edit point, which
// shift_endpoints does before the bytes are resized. Endpoints are found by walking the same
// record grammar the reader uses, including child blocks inside payloads; anything that does
// not parse as a record is left untouched, because a wrong fix-up corrupts a show worse than
// refusing the edit.
//
// This is the general form; replace_string_in_place keeps the same-length fast path.
// Removes one child record (a cue) from a sequence, shifting every absolute endpoint that
// contains the hole. The mirror of insert_cue_record, written separately because the rule is the
// opposite one: insertion grows the records that contain the new record, removal SHRINKS the ones
// that contain the hole and leaves a record ending exactly at the hole's start alone. Applying
// the growth rule here moves a neighbour by the wrong length and produces a file that reads as a
// plausible show with one cue's picture displaced.
[[nodiscard]] bool erase_cue_record(Container& container, std::size_t sequence_header,
                                    std::size_t count_offset, std::size_t record_header,
                                    std::size_t record_end, std::string& error);

bool replace_string_resizing(Container& container, std::size_t text_offset,
 std::string_view replacement);

// Inserts one child record (a cue) into a sequence's child block at `insert_at`.
//
// This is the first write that needs an INSERTION, and insertion is where the format's difficulty
// lives: every record endpoint is an absolute file offset, so inserting one byte moves every
// endpoint after it. The steps are the same ordered ones the string resizer uses -- collect,
// resize, apply delta -- because shifting while endpoints still describe the old layout produces a
// file no reader can walk.
//
// `count_offset` is the u32 immediately BEFORE the first child record -- measured, not assumed.
// Updates, in the same call: the parent's child count (+1), the parent's own endpoint (stored in
// ITS parent's pair, so it grows by the inserted length -- handled by the endpoint shift), and
// the new record's own endpoint. Refuses an unknown parent shape, a payload too short to be a
// cue, or an insertion point outside the sequence.
[[nodiscard]] bool insert_cue_record(Container& container, std::size_t sequence_header,
                                     std::size_t sequence_payload_offset, std::size_t count_offset,
                                     std::size_t insert_at, std::uint32_t child_id,
                                     const std::vector<std::byte>& cue_payload,
                                     std::string& error);
}

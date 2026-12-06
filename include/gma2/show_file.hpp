#pragma once
#include "gma2/container.hpp"
#include "gma2/record.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gma2 {

// A UTF-16LE or ANSI-looking run found inside an object payload.
// "Heuristic" means: recovered by scanning, not by a class property schema.
// It is evidence of stored text, not a claim about which property it belongs to.
struct PayloadString {
    std::size_t offset;      // absolute uncompressed offset of the run
    std::size_t byte_length; // bytes consumed by the run
    std::string text;        // transcoded to UTF-8 (ASCII subset preserved)
    bool utf16le;
};

// An object as addressed by the show index: a class id and a byte range.
struct ShowObject {
    std::uint32_t class_id;
    std::size_t header_offset;
    std::size_t payload_offset;
    std::size_t end_offset;
    std::vector<PayloadString> strings;
};

struct ShowFile {
    Version version;
    bool gzip;
    std::size_t uncompressed_bytes;
    std::vector<ShowObject> objects;
};

// Opens a show and indexes every top-level object with its payload strings.
// This is a *reader*: it does not instantiate objects, interpret properties,
// resolve references, or validate that the show can run.
[[nodiscard]] ShowFile open_show(const std::filesystem::path& file);

// Extracts plausible text runs from a payload range. Minimum run length keeps
// short binary noise out; results are sorted by offset.
[[nodiscard]] std::vector<PayloadString> extract_payload_strings(
    std::span<const std::byte> data, std::size_t begin, std::size_t end,
    std::size_t min_length = 2);

} // namespace gma2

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
}

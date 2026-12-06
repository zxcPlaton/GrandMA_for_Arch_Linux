#pragma once
#include "gma2/record.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace gma2 {
struct InfoEntry {
 std::uint32_t opaque_field=0;
 std::array<std::uint32_t,2> packed_time{};
 std::optional<std::string> text; // Exact bytes, including any embedded/trailing NUL.
};
struct ShowHistory {
 RootRecord record;
 std::vector<std::byte> base_header;
 std::uint32_t flags=0;
 Version producer_version;
 std::uint32_t opaque_field=0;
 std::array<std::uint32_t,2> packed_time{};
 std::optional<std::string> text;
 std::vector<InfoEntry> info;
 std::uint32_t inherited_scalar=0;
 std::vector<RootRecord> children;
};
// Actual decoded DB_ROOT_START metadata, not a complete show/engine model.
// Uncertain scalar meanings remain opaque. Other child classes are not decoded.
struct RootStartMetadata {
 Version format;
 std::vector<std::byte> base_header;
 std::uint32_t flags=0;
 std::uint64_t opaque_word=0;
 std::optional<std::string> text;
 std::optional<std::string> legacy_text;
 std::array<std::uint32_t,3> opaque_scalars{};
 std::optional<std::array<std::uint32_t,2>> packed_time;
 std::vector<InfoEntry> info;
 std::optional<std::uint32_t> inherited_scalar;
 std::vector<RootRecord> children;
 std::vector<ShowHistory> history;
};
// These decoders explicitly reject unverified stored format versions.
// Root-start: 1.2.0.0 and 3.0.0.0. Show-history: 3.0.0.0 only.
[[nodiscard]] ShowHistory read_show_history(const Container& container,const RootRecord& record,
 std::size_t max_children=100000,std::size_t max_info_entries=100000);
[[nodiscard]] RootStartMetadata read_root_start(const Container& container,
 std::size_t max_children=100000,std::size_t max_info_entries=100000);
}

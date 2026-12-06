#pragma once
#include "gma2/container.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>
namespace gma2 {
struct RootRecord {
 std::uint32_t class_id;
 std::size_t header_offset;
 std::size_t payload_offset;
 std::size_t end_offset;
};
// Structural show index, not object instantiation or semantic compatibility.
// Evidence: gma2onpc.exe 14011e6a0 / 1401760c0 / 14011dbf0.
// End positions are absolute uncompressed offsets, not payload lengths.
[[nodiscard]] std::vector<RootRecord> index_show_roots(const Container& container,
 std::size_t max_records=100000);
}

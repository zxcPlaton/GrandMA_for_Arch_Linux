#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
namespace gma2 {
// Non-owning bounded view; the caller must keep the underlying bytes alive.
class BinaryReader {
 std::span<const std::byte> bytes_;
 std::size_t position_=0;
public:
 explicit BinaryReader(std::span<const std::byte> bytes):bytes_(bytes){}
 [[nodiscard]] std::size_t position() const noexcept{return position_;}
 [[nodiscard]] std::size_t remaining() const noexcept{return bytes_.size()-position_;}
 [[nodiscard]] std::span<const std::byte> read_bytes(std::size_t count);
 [[nodiscard]] std::uint32_t read_u32();
 [[nodiscard]] std::uint64_t read_u64();
 // gma2onpc.exe 140339300: signed nonpositive length means null;
 // a high-byte 'S' marker is removed before interpreting the length.
 // Returns exact bytes, without assuming UTF-8 or discarding embedded NUL.
 [[nodiscard]] std::optional<std::string> read_ma_string(std::size_t max_bytes=1024U*1024U);
};
}

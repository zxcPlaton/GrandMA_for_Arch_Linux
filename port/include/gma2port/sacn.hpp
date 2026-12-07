#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gma2port {

// sACN / ANSI E1.31 data packet.
//
// Layout (E1.31-2016), all multi-byte fields big endian:
//
//   Root layer
//     0x00  preamble size          2 bytes, 0x0010
//     0x02  post-amble size        2 bytes, 0x0000
//     0x04  ACN packet identifier 12 bytes, "ASC-E1.17\0\0\0"
//     0x10  flags and length       2 bytes: 0x7 << 12 | (length & 0xfff)
//     0x12  vector                 4 bytes, 0x00000004 (VECTOR_ROOT_E131_DATA)
//     0x16  CID                   16 bytes
//   Framing layer
//     0x26  flags and length       2 bytes
//     0x28  vector                 4 bytes, 0x00000002 (VECTOR_E131_DATA_PACKET)
//     0x2c  source name           64 bytes, NUL padded
//     0x6c  priority              1 byte
//     0x6d  synchronization addr   2 bytes, 0
//     0x6f  sequence number        1 byte
//     0x70  options               1 byte
//     0x71  universe               2 bytes
//   DMP layer
//     0x73  flags and length       2 bytes
//     0x75  vector                 1 byte, 0x02 (VECTOR_DMP_SET_PROPERTY)
//     0x76  address type          1 byte, 0xa1
//     0x77  first property addr    2 bytes, 0x0000
//     0x79  address increment      2 bytes, 0x0001
//     0x7b  property count         2 bytes, 513 (1 start code + 512 slots)
//     0x7d  start code             1 byte, 0
//     0x7e  slot data             512 bytes
//
inline constexpr std::size_t kSacnDataOffset = 0x7e;
inline constexpr std::size_t kSacnPacketSize = kSacnDataOffset + 512;
inline constexpr std::size_t kSacnCidOffset = 0x16;
inline constexpr std::size_t kSacnUniverseOffset = 0x71;
inline constexpr std::size_t kSacnSequenceOffset = 0x6f;

// Builds one E1.31 data packet. `universe` is 1-based, as everywhere a user sees
// it. `cid` is the 16-byte component identifier; all-zero is replaced by a fixed
// but non-zero default so a receiver does not discard the stream as malformed.
[[nodiscard]] std::vector<std::uint8_t> build_sacn_packet(std::uint16_t universe,
                                                          std::uint8_t sequence,
                                                          std::uint8_t priority,
                                                          const std::string& source_name,
                                                          const std::vector<std::uint8_t>& levels,
                                                          const std::vector<std::uint8_t>& cid = {});

} // namespace gma2port

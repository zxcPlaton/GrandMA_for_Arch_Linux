#include "gma2port/sacn.hpp"

#include <algorithm>
#include <cstring>

namespace gma2port {
namespace {

void put16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) {
  b[at] = static_cast<std::uint8_t>(v >> 8);
  b[at + 1] = static_cast<std::uint8_t>(v & 0xff);
}

void put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
  b[at] = static_cast<std::uint8_t>((v >> 24) & 0xff);
  b[at + 1] = static_cast<std::uint8_t>((v >> 16) & 0xff);
  b[at + 2] = static_cast<std::uint8_t>((v >> 8) & 0xff);
  b[at + 3] = static_cast<std::uint8_t>(v & 0xff);
}

// E1.31 flags-and-length fields carry the packet length of their own layer with
// the 0x7 flags in the top nibble. A wrong length here is the classic reason a
// receiver silently drops the stream, so each layer is computed from its real
// extent rather than hard-coded.
void put_flags_length(std::vector<std::uint8_t>& b, std::size_t at, std::size_t length) {
  const auto v = static_cast<std::uint16_t>(0x7000 | (length & 0x0fff));
  put16(b, at, v);
}

} // namespace

std::vector<std::uint8_t> build_sacn_packet(std::uint16_t universe, std::uint8_t sequence,
                                            std::uint8_t priority,
                                            const std::string& source_name,
                                            const std::vector<std::uint8_t>& levels,
                                            const std::vector<std::uint8_t>& cid) {
  std::vector<std::uint8_t> p(kSacnPacketSize, 0);

  // Root layer
  put16(p, 0x00, 0x0010); // preamble size
  put16(p, 0x02, 0x0000); // post-amble size
  static constexpr char kAcnId[12] = {'A', 'S', 'C', '-', 'E', '1', '.', '1', '7', 0, 0, 0};
  std::memcpy(p.data() + 0x04, kAcnId, sizeof kAcnId);
  put_flags_length(p, 0x10, kSacnPacketSize - 0x10); // root layer length
  put32(p, 0x12, 0x00000004);                       // VECTOR_ROOT_E131_DATA

  // CID: 16 bytes. An all-zero CID is not a valid component identifier, so a
  // fixed non-zero default is used instead of letting a receiver drop us.
  if (cid.size() == 16)
    std::memcpy(p.data() + kSacnCidOffset, cid.data(), 16);
  else
    for (std::size_t i = 0; i < 16; ++i)
      p[kSacnCidOffset + i] = static_cast<std::uint8_t>(0x10 + i);

  // Framing layer
  put_flags_length(p, 0x26, kSacnPacketSize - 0x26);
  put32(p, 0x28, 0x00000002); // VECTOR_E131_DATA_PACKET
  const std::size_t name_len = std::min<std::size_t>(source_name.size(), 63);
  std::memcpy(p.data() + 0x2c, source_name.data(), name_len);
  p[0x6c] = priority;
  put16(p, 0x6d, 0); // synchronization address: none
  p[kSacnSequenceOffset] = sequence;
  p[0x70] = 0; // options
  put16(p, kSacnUniverseOffset, universe);

  // DMP layer
  put_flags_length(p, 0x73, kSacnPacketSize - 0x73);
  p[0x75] = 0x02; // VECTOR_DMP_SET_PROPERTY
  p[0x76] = 0xa1; // address type & data type
  put16(p, 0x77, 0x0000);
  put16(p, 0x79, 0x0001);
  put16(p, 0x7b, 513); // one start code plus 512 slots
  p[0x7d] = 0x00;      // start code
  for (std::size_t i = 0; i < 512; ++i)
    p[kSacnDataOffset + i] = i < levels.size() ? levels[i] : 0;
  return p;
}

} // namespace gma2port

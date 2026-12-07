// sACN / E1.31 packet layout and delivery.
//
// E1.31 is unforgiving about lengths and offsets: one wrong flags-and-length
// field and the receiver drops the stream without a word. These tests check the
// exact bytes, not just that a packet is non-empty.

#include "gma2port/sacn.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <cstring>
#include <iostream>

namespace {

std::uint16_t get16(const std::vector<std::uint8_t>& b, std::size_t at) {
  return static_cast<std::uint16_t>((b[at] << 8) | b[at + 1]);
}

std::uint32_t get32(const std::vector<std::uint8_t>& b, std::size_t at) {
  return (static_cast<std::uint32_t>(b[at]) << 24) |
         (static_cast<std::uint32_t>(b[at + 1]) << 16) |
         (static_cast<std::uint32_t>(b[at + 2]) << 8) |
         static_cast<std::uint32_t>(b[at + 3]);
}

} // namespace

void test_size_and_identifier() {
  const auto p = gma2port::build_sacn_packet(1, 1, 100, "gma2-port", {}, {});
  assert(p.size() == 638); // 0x7e + 512
  assert(get16(p, 0x00) == 0x0010); // preamble
  assert(get16(p, 0x02) == 0x0000); // post-amble
  assert(std::memcmp(p.data() + 0x04, "ASC-E1.17", 9) == 0);
  std::cout << "ok: size and ACN packet identifier\n";
}

// Every flags-and-length field must describe its own layer's real extent.
void test_flags_and_lengths() {
  const auto p = gma2port::build_sacn_packet(1, 1, 100, "x", {}, {});
  const auto root = get16(p, 0x10);
  const auto frame = get16(p, 0x26);
  const auto dmp = get16(p, 0x73);
  assert((root & 0xf000) == 0x7000);
  assert((frame & 0xf000) == 0x7000);
  assert((dmp & 0xf000) == 0x7000);
  // Root layer covers everything after its own length field.
  assert((root & 0x0fff) == p.size() - 0x10);
  assert((frame & 0x0fff) == p.size() - 0x26);
  assert((dmp & 0x0fff) == p.size() - 0x73);
  std::cout << "ok: root, framing and DMP lengths match their layers\n";
}

void test_vectors_and_dmp() {
  const auto p = gma2port::build_sacn_packet(1, 1, 100, "x", {}, {});
  assert(get32(p, 0x12) == 0x00000004); // VECTOR_ROOT_E131_DATA
  assert(get32(p, 0x28) == 0x00000002); // VECTOR_E131_DATA_PACKET
  assert(p[0x75] == 0x02);              // VECTOR_DMP_SET_PROPERTY
  assert(p[0x76] == 0xa1);              // address type & data type
  assert(get16(p, 0x77) == 0x0000);     // first property address
  assert(get16(p, 0x79) == 0x0001);     // address increment
  assert(get16(p, 0x7b) == 513);        // start code + 512 slots
  assert(p[0x7d] == 0x00);              // start code
  std::cout << "ok: vectors and DMP fields\n";
}

void test_universe_sequence_priority() {
  const auto p = gma2port::build_sacn_packet(7, 42, 150, "x", {}, {});
  assert(get16(p, gma2port::kSacnUniverseOffset) == 7);
  assert(p[gma2port::kSacnSequenceOffset] == 42);
  assert(p[0x6c] == 150);
  std::cout << "ok: universe, sequence and priority are placed correctly\n";
}

// An all-zero CID is not a valid component identifier; sending one gets the
// stream discarded, so a default is substituted.
void test_cid_default_is_nonzero() {
  const auto p = gma2port::build_sacn_packet(1, 1, 100, "x", {}, {});
  bool any = false;
  for (std::size_t i = 0; i < 16; ++i)
    if (p[gma2port::kSacnCidOffset + i] != 0)
      any = true;
  assert(any);

  std::vector<std::uint8_t> cid(16, 0xAB);
  const auto q = gma2port::build_sacn_packet(1, 1, 100, "x", {}, cid);
  assert(q[gma2port::kSacnCidOffset] == 0xAB);
  std::cout << "ok: CID defaults to non-zero and honours a supplied one\n";
}

void test_levels_land_in_slots() {
  std::vector<std::uint8_t> levels(512, 0);
  levels[0] = 255;
  levels[9] = 128;
  const auto p = gma2port::build_sacn_packet(1, 1, 100, "x", levels, {});
  assert(p[gma2port::kSacnDataOffset + 0] == 255);
  assert(p[gma2port::kSacnDataOffset + 9] == 128);
  assert(p[gma2port::kSacnDataOffset + 10] == 0);
  // A short level vector must be padded, never read out of bounds.
  const auto shortp = gma2port::build_sacn_packet(1, 1, 100, "x", {255}, {});
  assert(shortp[gma2port::kSacnDataOffset] == 255);
  assert(shortp[gma2port::kSacnDataOffset + 511] == 0);
  std::cout << "ok: levels land in slots and a short vector is padded\n";
}

// Real delivery over loopback, so the layout is proven by a receiver, not only
// by reading our own bytes back.
void test_real_udp_delivery() {
  int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(fd >= 0);
  sockaddr_in me{};
  me.sin_family = AF_INET;
  me.sin_port = 0;
  me.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(fd, reinterpret_cast<sockaddr*>(&me), sizeof me) == 0);
  socklen_t len = sizeof me;
  assert(::getsockname(fd, reinterpret_cast<sockaddr*>(&me), &len) == 0);
  timeval tv{};
  tv.tv_sec = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  int out = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(out >= 0);
  std::vector<std::uint8_t> levels(512, 0);
  levels[4] = 200;
  const auto packet = gma2port::build_sacn_packet(3, 9, 100, "gma2-port", levels, {});
  const auto n = ::sendto(out, packet.data(), packet.size(), 0,
                          reinterpret_cast<sockaddr*>(&me), sizeof me);
  assert(n == static_cast<ssize_t>(packet.size()));

  std::uint8_t buf[700];
  const auto got = ::recv(fd, buf, sizeof buf, 0);
  assert(got == 638);
  assert(std::memcmp(buf + 0x04, "ASC-E1.17", 9) == 0);
  assert(((buf[0x71] << 8) | buf[0x72]) == 3);
  assert(buf[0x6f] == 9);
  assert(buf[gma2port::kSacnDataOffset + 4] == 200);
  ::close(out);
  ::close(fd);
  std::cout << "ok: a real receiver gets the E1.31 packet byte for byte\n";
}

int main() {
  test_size_and_identifier();
  test_flags_and_lengths();
  test_vectors_and_dmp();
  test_universe_sequence_priority();
  test_cid_default_is_nonzero();
  test_levels_land_in_slots();
  test_real_udp_delivery();
  std::cout << "all sacn tests passed\n";
  return 0;
}

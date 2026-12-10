// DMX input: parsing ArtDMX and E1.31 datagrams, rejecting malformed ones, and
// receiving real UDP.
//
// The rejection cases matter as much as the accept cases. A receiver that quietly
// ignores garbage looks identical to a transmitter that is not sending, and on a
// rig that difference decides whether the operator checks the cable or the desk.

#include "gma2port/artnet.hpp"
#include "gma2port/input.hpp"
#include "gma2port/sacn.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

std::vector<std::uint8_t> art_dmx(std::uint16_t sub_uni, const std::vector<std::uint8_t>& levels) {
  return gma2port::build_art_dmx(sub_uni, 1, levels);
}

void test_artdmx_round_trips_through_the_parser() {
  std::vector<std::uint8_t> levels(512, 0);
  levels[0] = 255;
  levels[9] = 128;
  levels[511] = 7;
  const auto packet = art_dmx(4, levels);
  std::vector<std::uint8_t> out;
  // build_art_dmx takes the 0-based universe; the parser reports the 1-based one a
  // user sees. Universe 4 on the wire is "universe 5" on the desk.
  const std::uint16_t universe = gma2port::parse_art_dmx(packet.data(), packet.size(), out);
  assert(universe == 5);
  assert(out.size() == 512);
  assert(out[0] == 255);
  assert(out[9] == 128);
  assert(out[511] == 7);
  std::cout << "ok: artdmx parses back to its universe and levels\n";
}

void test_artdmx_rejects_malformed_frames() {
  std::vector<std::uint8_t> levels(512, 42);
  const auto good = art_dmx(0, levels);
  std::vector<std::uint8_t> out;

  // Empty and short frames must not be read as a dark universe.
  assert(gma2port::parse_art_dmx(nullptr, 0, out) == 0);
  assert(out.empty());
  assert(gma2port::parse_art_dmx(good.data(), 17, out) == 0);
  assert(out.empty());

  // Wrong protocol id.
  auto alien = good;
  alien[0] = 'X';
  assert(gma2port::parse_art_dmx(alien.data(), alien.size(), out) == 0);

  // Wrong opcode: ArtPoll is valid Art-Net but carries no levels, so it must be
  // rejected rather than treated as a silent 512 zeros.
  auto poll = good;
  poll[8] = 0x00;
  poll[9] = 0x20;
  assert(gma2port::parse_art_dmx(poll.data(), poll.size(), out) == 0);

  // Declared length larger than the datagram carries: truncated, not padded.
  auto truncated = good;
  truncated[16] = 0x02;
  truncated[17] = 0x00;
  const std::size_t half = truncated.size() - 100;
  assert(gma2port::parse_art_dmx(truncated.data(), half, out) == 0);

  // Zero length is malformed, not "an empty universe".
  auto zero = good;
  zero[16] = 0;
  zero[17] = 0;
  assert(gma2port::parse_art_dmx(zero.data(), zero.size(), out) == 0);

  // Length past 512 is not a legal ArtDMX frame.
  auto overlong = good;
  overlong[16] = 0x02;
  overlong[17] = 0x01; // 513
  assert(gma2port::parse_art_dmx(overlong.data(), overlong.size(), out) == 0);

  std::cout << "ok: artdmx rejects malformed frames instead of inventing levels\n";
}

void test_sacn_round_trips_through_the_parser() {
  std::vector<std::uint8_t> levels(512, 0);
  levels[0] = 200;
  levels[255] = 33;
  const auto packet = gma2port::build_sacn_packet(7, 1, 100, "gma2port-test", levels);
  std::vector<std::uint8_t> out;
  const std::uint16_t universe = gma2port::parse_sacn(packet.data(), packet.size(), out);
  assert(universe == 7);
  assert(out.size() == 512);
  assert(out[0] == 200);
  assert(out[255] == 33);
  std::cout << "ok: sacn parses back to its universe and levels\n";
}

void test_sacn_rejects_malformed_frames() {
  std::vector<std::uint8_t> levels(512, 11);
  const auto good = gma2port::build_sacn_packet(3, 1, 100, "t", levels);
  std::vector<std::uint8_t> out;

  assert(gma2port::parse_sacn(nullptr, 0, out) == 0);
  assert(out.empty());
  // Shorter than a root layer plus one slot.
  assert(gma2port::parse_sacn(good.data(), 0x7e, out) == 0);

  // Wrong ACN identifier.
  auto alien = good;
  alien[4] = 'B';
  assert(gma2port::parse_sacn(alien.data(), alien.size(), out) == 0);

  // A synchronisation packet (vector 1) is valid sACN but has no slot data.
  auto sync = good;
  sync[0x2b] = 1;
  assert(gma2port::parse_sacn(sync.data(), sync.size(), out) == 0);

  // Wrong DMP vector.
  auto dmp = good;
  dmp[0x75] = 0x01;
  assert(gma2port::parse_sacn(dmp.data(), dmp.size(), out) == 0);

  // Address increment must be 1 for a linear universe.
  auto incr = good;
  incr[0x79] = 0;
  incr[0x7a] = 2;
  assert(gma2port::parse_sacn(incr.data(), incr.size(), out) == 0);

  // Universe 0 is not a legal E1.31 universe.
  auto zero_u = good;
  zero_u[0x71] = 0;
  zero_u[0x72] = 0;
  assert(gma2port::parse_sacn(zero_u.data(), zero_u.size(), out) == 0);

  std::cout << "ok: sacn rejects malformed frames\n";
}

// Sends a real datagram to the receiver's port and polls it, so the socket path is
// exercised rather than only the byte parser. Uses a high port so it cannot collide
// with a running console.
void test_artnet_receiver_takes_real_udp() {
  constexpr std::uint16_t kPort = 46454;
  gma2port::ArtNetReceiver rx(kPort);
  assert(rx.ok());

  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(fd >= 0);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(kPort);
  assert(::inet_pton(AF_INET, "127.0.0.1", &to.sin_addr) == 1);

  std::vector<std::uint8_t> levels(512, 0);
  levels[0] = 99;
  levels[3] = 17;
  const auto packet = art_dmx(1, levels);
  assert(::sendto(fd, packet.data(), packet.size(), 0,
                  reinterpret_cast<const sockaddr*>(&to), sizeof to) ==
         static_cast<ssize_t>(packet.size()));
  ::close(fd);

  // Give the datagram a moment to land; a single poll immediately after sendto can
  // legitimately see nothing yet, which would make this test flaky rather than strict.
  std::size_t seen = 0;
  for (int i = 0; i < 100 && seen == 0; ++i) {
    seen = rx.poll();
    if (seen == 0)
      ::usleep(2000);
  }
  assert(seen == 1);
  // Universe 2 as the user sees it, because the wire universe was 1.
  const auto& got = rx.levels(2);
  assert(got.size() == 512);
  assert(got[0] == 99);
  assert(got[3] == 17);
  // Nothing was sent for universe 1, so it must read as unknown (empty), not as a
  // universe of zeros: merging zeros would black out a desk that is not talking.
  assert(rx.levels(1).empty());
  assert(rx.frames_received() == 1);
  assert(rx.frames_rejected() == 0);
  std::cout << "ok: artnet receiver takes real udp and leaves silent universes unknown\n";
}

void test_sacn_receiver_takes_real_udp() {
  constexpr std::uint16_t kPort = 45568;
  gma2port::SacnReceiver rx(kPort);
  assert(rx.ok());

  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(fd >= 0);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(kPort);
  assert(::inet_pton(AF_INET, "127.0.0.1", &to.sin_addr) == 1);

  std::vector<std::uint8_t> levels(512, 0);
  levels[1] = 250;
  const auto packet = gma2port::build_sacn_packet(9, 1, 100, "t", levels);
  assert(::sendto(fd, packet.data(), packet.size(), 0,
                  reinterpret_cast<const sockaddr*>(&to), sizeof to) ==
         static_cast<ssize_t>(packet.size()));
  ::close(fd);

  std::size_t seen = 0;
  for (int i = 0; i < 100 && seen == 0; ++i) {
    seen = rx.poll();
    if (seen == 0)
      ::usleep(2000);
  }
  assert(seen == 1);
  const auto& got = rx.levels(9);
  assert(got.size() == 512);
  assert(got[1] == 250);
  assert(rx.frames_received() == 1);
  std::cout << "ok: sacn receiver takes real udp\n";
}

void test_garbage_is_rejected_not_counted_as_input() {
  constexpr std::uint16_t kPort = 46456;
  gma2port::ArtNetReceiver rx(kPort);
  assert(rx.ok());
  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(kPort);
  assert(::inet_pton(AF_INET, "127.0.0.1", &to.sin_addr) == 1);
  const char junk[] = "this is not art-net";
  assert(::sendto(fd, junk, sizeof junk - 1, 0,
                  reinterpret_cast<const sockaddr*>(&to), sizeof to) > 0);
  ::close(fd);

  std::size_t polls = 0;
  for (int i = 0; i < 100 && polls == 0; ++i) {
    rx.poll(); // the return value counts accepted frames only
    if (rx.frames_rejected() == 0)
      ::usleep(2000);
    ++polls;
  }
  assert(rx.frames_received() == 0);
  assert(rx.frames_rejected() == 1);
  std::cout << "ok: garbage is counted as rejected, not as a dark universe\n";
}

void test_htp_merge_takes_the_brightest() {
  const std::vector<std::uint8_t> a = {0, 200, 10, 255};
  const std::vector<std::uint8_t> b = {100, 50, 10, 0};
  const auto m = gma2port::htp_merge({a, b});
  assert(m.size() == 4);
  assert(m[0] == 100);
  assert(m[1] == 200);
  assert(m[2] == 10);
  assert(m[3] == 255);
  // No sources is not a crash, and an empty merge is honestly empty.
  assert(gma2port::htp_merge({}).empty());
  // Unequal widths merge over the longer one; a short frame must not truncate.
  const std::vector<std::uint8_t> c = {5, 5};
  const auto m2 = gma2port::htp_merge({c, a});
  assert(m2.size() == 4);
  assert(m2[3] == 255);
  std::cout << "ok: htp merge takes the brightest slot\n";
}

} // namespace

int main() {
  test_artdmx_round_trips_through_the_parser();
  test_artdmx_rejects_malformed_frames();
  test_sacn_round_trips_through_the_parser();
  test_sacn_rejects_malformed_frames();
  test_artnet_receiver_takes_real_udp();
  test_sacn_receiver_takes_real_udp();
  test_garbage_is_rejected_not_counted_as_input();
  test_htp_merge_takes_the_brightest();
  std::cout << "all input tests passed\n";
  return 0;
}

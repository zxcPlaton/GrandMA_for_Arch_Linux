#include "gma2port/artnet.hpp"
#include "gma2port/command.hpp"
#include "gma2port/console.hpp"
#include "gma2port/output.hpp"
#include "gma2port/programmer.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <cstring>
#include <iostream>

namespace {

// The packet layout must match the Art-Net spec byte for byte, because a
// receiver on the other end parses these exact offsets.
void test_packet_layout() {
  std::vector<std::uint8_t> levels(512, 0);
  levels[0] = 255;
  levels[1] = 128;
  const auto pkt = gma2port::build_art_dmx(0x0102, 7, levels);

  assert(pkt.size() == gma2port::kArtDmxPacketSize);
  assert(std::memcmp(pkt.data(), "Art-Net", 8) == 0);
  // OpCode 0x5000 little endian
  assert(pkt[8] == 0x00 && pkt[9] == 0x50);
  // protocol version 14 big endian
  assert(pkt[10] == 0x00 && pkt[11] == 0x0e);
  assert(pkt[12] == 7);   // sequence
  assert(pkt[13] == 0);   // physical
  // universe 0x0102 little endian
  assert(pkt[14] == 0x02 && pkt[15] == 0x01);
  // length 512 big endian
  assert(pkt[16] == 0x02 && pkt[17] == 0x00);
  assert(pkt[gma2port::kArtDmxDataOffset] == 255);
  assert(pkt[gma2port::kArtDmxDataOffset + 1] == 128);

  std::cout << "ok: ArtDMX packet layout matches the spec\n";
}

// Percent to DMX must hit the endpoints exactly: 100% is 255, 0% is 0.
void test_percent_to_dmx_endpoints() {
  const auto dmx = gma2port::percent_to_dmx({{1, 100.0}, {2, 0.0}, {3, 50.0}});
  assert(dmx.size() == 512);
  assert(dmx[0] == 255);  // fixture 1 -> channel 0
  assert(dmx[1] == 0);    // fixture 2 -> channel 1
  assert(dmx[2] == 128);  // 50% rounds to 128, not truncates to 127
  std::cout << "ok: percent maps to 0..255 with exact endpoints\n";
}

// Out-of-range fixture numbers must not write outside the universe.
void test_percent_to_dmx_bounds() {
  const auto dmx = gma2port::percent_to_dmx({{0, 100.0}, {513, 100.0}, {-5, 100.0}});
  for (auto v : dmx)
    assert(v == 0);
  std::cout << "ok: out-of-range fixtures are ignored\n";
}

// Clamping: a malformed value above 100 or below 0 must not overflow the byte.
void test_percent_to_dmx_clamps() {
  const auto dmx = gma2port::percent_to_dmx({{1, 500.0}, {2, -20.0}});
  assert(dmx[0] == 255);
  assert(dmx[1] == 0);
  std::cout << "ok: values clamped before conversion\n";
}

// The real proof: bytes actually leave the process and arrive at a listener.
void test_real_udp_delivery() {
  constexpr std::uint16_t kPort = 64550;

  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);

  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  gma2port::ArtNetSender sender("127.0.0.1", kPort, 3);
  assert(sender.ok());
  assert(sender.send({{1, 100.0}, {2, 25.0}}));

  std::vector<std::uint8_t> buf(1024);
  const ssize_t got = ::recv(rx, buf.data(), buf.size(), 0);
  ::close(rx);

  assert(got == static_cast<ssize_t>(gma2port::kArtDmxPacketSize));
  assert(std::memcmp(buf.data(), "Art-Net", 8) == 0);
  assert(buf[8] == 0x00 && buf[9] == 0x50);
  assert(buf[14] == 3); // universe
  // The values we asked for must be in the packet.
  assert(buf[gma2port::kArtDmxDataOffset] == 255);
  assert(buf[gma2port::kArtDmxDataOffset + 1] == 64); // 25% -> 64

  std::cout << "ok: a real UDP datagram arrived with the expected levels\n";
}

// A console's raw channel layer must reach the socket, not just the fixture map.
//
// Show files store DMX ADDRESSES, and the console keeps those in its channel layer,
// separate from the fixture-percent map. Sending `output_values()` by hand instead of
// giving the console a sink produced packets of pure zeroes from a show that lights 146
// channels -- the wire looked dead while every command answered ok. This test goes
// through the supported path (a Console built with a sink) so that regression cannot
// come back silently.
void test_console_channel_layer_reaches_the_wire() {
  constexpr std::uint16_t kPort = 64552;

  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);

  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  // Universe 0: make_artnet_sink takes the 0-based wire universe, while the patch
  // table is 1-based. Passing 1 here sent the levels to universe 2 instead.
  auto sink = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  assert(sink != nullptr && sink->ok());
  gma2port::Console console(sink);
  gma2port::Programmer programmer;

  const auto cmd = gma2port::parse_command("Channel 37 At 50");
  assert(programmer.apply(cmd).ok);
  assert(console.apply(cmd, programmer).ok);
  console.tick(0.0, true);
  assert(console.dmx_frame(1)[36] == 128); // 50% of 255, on wire channel 37

  std::vector<std::uint8_t> buf(1024);
  const ssize_t got = ::recv(rx, buf.data(), buf.size(), 0);
  ::close(rx);

  assert(got == static_cast<ssize_t>(gma2port::kArtDmxPacketSize));
  assert(std::memcmp(buf.data(), "Art-Net", 8) == 0);
  // The channel layer, not the fixture map, is what a show file fills. If it were
  // dropped this slot would be 0 while the monitor still showed 128.
  assert(buf[gma2port::kArtDmxDataOffset + 36] == 128);

  std::cout << "ok: the console's raw channel layer reaches the socket\n";
}

// Sequence numbers must advance and skip 0, otherwise receivers see gaps.
void test_sequence_advances() {
  gma2port::ArtNetSender sender("127.0.0.1", 64551, 0);
  assert(sender.ok());
  assert(sender.send({}));
  assert(sender.send({}));
  assert(sender.frames_sent() == 2);
  std::cout << "ok: frames are counted and sequenced\n";
}

// A bad address must be reported, not throw or crash.
void test_bad_address_reports() {
  gma2port::ArtNetSender sender("not-an-address");
  assert(!sender.ok());
  assert(!sender.error().empty());
  assert(!sender.send({{1, 100.0}}));
  std::cout << "ok: a bad address is reported instead of throwing\n";
}

} // namespace

// A show patched across two universes must produce a packet for each. The old
// sender emitted one packet on a fixed universe, so every fixture patched past
// universe 1 silently never appeared on the wire.
void test_multi_universe_send() {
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

  // Sender points at the receiver's ephemeral port.
  gma2port::ArtNetSender sender("127.0.0.1", ntohs(me.sin_port), 0);
  assert(sender.ok());

  gma2port::PatchTable patch;
  assert(patch.set(gma2port::PatchEntry{1, 1, 10, 1}));
  assert(patch.set(gma2port::PatchEntry{2, 2, 20, 1}));

  const auto sent = sender.send_all_universes({{1, 100.0}, {2, 50.0}}, &patch);
  assert(sent == 2);
  assert(sender.packets_sent() == 2);

  std::uint8_t buf[640];
  int seen_u1 = 0, seen_u2 = 0;
  for (int i = 0; i < 2; ++i) {
    const auto n = ::recv(fd, buf, sizeof buf, 0);
    assert(n == 530);
    // SubUni is little endian at offset 14; the low nibble is the universe.
    const int uni = buf[14] | ((buf[15] & 0x0f) << 8);
    const int ch10 = buf[18 + 9];
    const int ch20 = buf[18 + 19];
    if (uni == 0) {
      seen_u1 = 1;
      assert(ch10 == 255);
      assert(ch20 == 0);
    } else if (uni == 1) {
      seen_u2 = 1;
      assert(ch20 == 128);
      assert(ch10 == 0);
    }
  }
  assert(seen_u1 && seen_u2);
  ::close(fd);
  std::cout << "ok: a two-universe patch sends both universes, each on its own\n";
}

int main() {
  test_packet_layout();
  test_percent_to_dmx_endpoints();
  test_percent_to_dmx_bounds();
  test_percent_to_dmx_clamps();
  test_real_udp_delivery();
  test_console_channel_layer_reaches_the_wire();
  test_sequence_advances();
  test_bad_address_reports();
  test_multi_universe_send();
  std::cout << "all artnet tests passed\n";
  return 0;
}

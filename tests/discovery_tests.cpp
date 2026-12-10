// Art-Net discovery: the ArtPoll we send and the ArtPollReply we must parse.
//
// Every other part of this port addresses nodes blindly. Discovery is what answers
// "who is on this network and what are they carrying", so the field offsets here
// have to be exactly right -- a wrong offset reports a node on the wrong universe,
// which is worse than reporting nothing at all.

#include "gma2port/discovery.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

namespace {

// Builds a reply the way a node would, so the parser is checked against the
// documented layout rather than against a fixture captured from my own code.
std::vector<std::uint8_t> make_reply(const std::string& ip, const std::string& short_name,
                                     const std::string& long_name, std::uint8_t net_switch,
                                     std::uint8_t sub_switch, std::uint8_t num_ports,
                                     const std::vector<std::uint8_t>& sw_out) {
  std::vector<std::uint8_t> p(239, 0);
  const char id[8] = {'A', 'r', 't', '-', 'N', 'e', 't', '\0'};
  std::memcpy(p.data(), id, 8);
  p[8] = 0x00; // OpPollReply 0x2100, little endian
  p[9] = 0x21;
  // IP
  unsigned a = 0, b = 0, c = 0, d = 0;
  std::sscanf(ip.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d);
  p[10] = static_cast<std::uint8_t>(a);
  p[11] = static_cast<std::uint8_t>(b);
  p[12] = static_cast<std::uint8_t>(c);
  p[13] = static_cast<std::uint8_t>(d);
  p[14] = 0x36; // 0x1936 = 6454, little endian
  p[15] = 0x19;
  p[20] = net_switch;
  p[21] = sub_switch;
  std::memcpy(p.data() + 28, short_name.data(), std::min<std::size_t>(short_name.size(), 17));
  std::memcpy(p.data() + 46, long_name.data(), std::min<std::size_t>(long_name.size(), 63));
  p[173] = num_ports;
  // Every port is an output (bit 7 of the nibble).
  for (std::size_t i = 0; i < 4; ++i)
    p[174 + i] = 0x80;
  for (std::size_t i = 0; i < sw_out.size() && i < 4; ++i)
    p[194 + i] = sw_out[i];
  return p;
}

void test_poll_packet_has_the_documented_layout() {
  const auto p = gma2port::build_art_poll();
  assert(p.size() >= 14);
  assert(std::memcmp(p.data(), "Art-Net\0", 8) == 0);
  // OpPoll is 0x2000, little endian in the packet.
  assert(p[8] == 0x00);
  assert(p[9] == 0x20);
  // Protocol version 14, big endian.
  assert(p[10] == 0);
  assert(p[11] == 14);
  std::cout << "ok: artpoll carries the right opcode and protocol version\n";
}

void test_reply_parses_into_a_node() {
  const auto reply = make_reply("10.0.0.7", "stage-left", "Stage Left Node", 0x01, 0x02, 2,
                                {0x03, 0x04});
  gma2port::ArtNetNode node;
  assert(gma2port::parse_art_poll_reply(reply.data(), reply.size(), node));
  assert(node.ip == "10.0.0.7");
  assert(node.port == 6454);
  assert(node.short_name == "stage-left");
  assert(node.long_name == "Stage Left Node");
  assert(node.num_ports == 2);
  assert(node.can_output);
  assert(!node.can_input);
  // Port-Address = (net << 8) | (sub << 4) | universe, then +1 for 1-based
  // numbering. Net=1, Sub=2, SwOut=3 -> 0x123 = 291 -> universe 292.
  assert(node.universes.size() == 2);
  assert(node.universes[0] == 292);
  assert(node.universes[1] == 293);
  std::cout << "ok: artpollreply parses into a node with the right universes\n";
}

void test_universe_numbering_matches_the_grandma_convention() {
  // A node on net 0, sub 0, port 0 carries universe 1 as a user sees it. This is
  // the off-by-one that breaks a whole rig if it is wrong, so it gets its own case.
  const auto reply = make_reply("192.168.1.2", "n", "n", 0x00, 0x00, 1, {0x00});
  gma2port::ArtNetNode node;
  assert(gma2port::parse_art_poll_reply(reply.data(), reply.size(), node));
  assert(node.universes.size() == 1);
  assert(node.universes[0] == 1);

  // The last legal Port-Address is universe 32768.
  const auto top = make_reply("192.168.1.3", "n", "n", 0x7f, 0x0f, 1, {0x0f});
  gma2port::ArtNetNode top_node;
  assert(gma2port::parse_art_poll_reply(top.data(), top.size(), top_node));
  assert(top_node.universes.size() == 1);
  assert(top_node.universes[0] == 32768);
  std::cout << "ok: universe numbering is 1-based like the console's\n";
}

void test_reply_rejects_non_node_packets() {
  gma2port::ArtNetNode node;
  // Empty and short.
  assert(!gma2port::parse_art_poll_reply(nullptr, 0, node));
  const auto reply = make_reply("10.0.0.1", "a", "b", 0, 0, 1, {0});
  assert(!gma2port::parse_art_poll_reply(reply.data(), 50, node));

  // Wrong id.
  auto alien = reply;
  alien[0] = 'X';
  assert(!gma2port::parse_art_poll_reply(alien.data(), alien.size(), node));

  // ArtDMX is valid Art-Net but is not a node reply, so it must not create one.
  auto dmx = reply;
  dmx[8] = 0x00;
  dmx[9] = 0x50;
  assert(!gma2port::parse_art_poll_reply(dmx.data(), dmx.size(), node));
  std::cout << "ok: non-node packets are rejected rather than reported as nodes\n";
}

void test_missing_port_defaults_to_the_artnet_port() {
  auto reply = make_reply("10.0.0.9", "n", "n", 0, 0, 1, {0});
  reply[14] = 0;
  reply[15] = 0;
  gma2port::ArtNetNode node;
  assert(gma2port::parse_art_poll_reply(reply.data(), reply.size(), node));
  assert(node.port == 6454);
  std::cout << "ok: a node that omits its port still gets 6454\n";
}

// End-to-end: a fake node listens, answers the poll, and discovery finds it.
void test_discovery_finds_a_listening_node() {
  constexpr std::uint16_t kPort = 46480;
  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(fd >= 0);
  int one = 1;
  static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one));
  sockaddr_in bind_addr{};
  bind_addr.sin_family = AF_INET;
  bind_addr.sin_port = htons(kPort);
  bind_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(fd, reinterpret_cast<sockaddr*>(&bind_addr), sizeof bind_addr) == 0);

  const auto reply = make_reply("127.0.0.1", "test-node", "Test Node", 0, 0, 1, {0x05});

  std::thread node([fd, reply]() {
    std::uint8_t buf[1500];
    sockaddr_in from{};
    socklen_t flen = sizeof from;
    // Wait for the poll, then answer it once. A timeout keeps a failing test from
    // hanging the whole suite.
    timeval tv{};
    tv.tv_sec = 3;
    static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv));
    const ssize_t got = ::recvfrom(fd, buf, sizeof buf, 0,
                                   reinterpret_cast<sockaddr*>(&from), &flen);
    if (got > 0) {
      static_cast<void>(::sendto(fd, reply.data(), reply.size(), 0,
                                 reinterpret_cast<sockaddr*>(&from), flen));
    }
  });

  // Discovery sends to 127.0.0.1 rather than the broadcast address so the test does
  // not depend on a route to 255.255.255.255, which a sandbox often lacks.
  const auto nodes = gma2port::discover_artnet_nodes(1500, "127.0.0.1", kPort);
  node.join();
  ::close(fd);

  assert(nodes.size() == 1);
  assert(nodes[0].short_name == "test-node");
  assert(nodes[0].universes.size() == 1);
  // SwOut 0x05 with net/sub 0 is universe 6.
  assert(nodes[0].universes[0] == 6);
  std::cout << "ok: discovery finds a node that answers the poll\n";
}

void test_discovery_returns_empty_when_nobody_answers() {
  // Port 46481 is bound by nobody; a full wait must end and report honestly rather
  // than hanging or inventing a node.
  const auto nodes = gma2port::discover_artnet_nodes(300, "127.0.0.1", 46481);
  assert(nodes.empty());
  std::cout << "ok: discovery reports no nodes instead of guessing\n";
}

} // namespace

int main() {
  test_poll_packet_has_the_documented_layout();
  test_reply_parses_into_a_node();
  test_universe_numbering_matches_the_grandma_convention();
  test_reply_rejects_non_node_packets();
  test_missing_port_defaults_to_the_artnet_port();
  test_discovery_finds_a_listening_node();
  test_discovery_returns_empty_when_nobody_answers();
  std::cout << "all discovery tests passed\n";
  return 0;
}

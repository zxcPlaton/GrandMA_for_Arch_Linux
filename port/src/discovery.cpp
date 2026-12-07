#include "gma2port/discovery.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace gma2port {
namespace {

constexpr std::uint16_t kOpPoll = 0x2000;
constexpr std::uint16_t kOpPollReply = 0x2100;
// OpPollReply is a fixed 239-byte record in Art-Net 4. Reading it as a byte slab
// with named offsets is what the protocol defines; a struct would depend on
// padding and packing rules the standard does not promise.
constexpr std::size_t kReplyMin = 239;

std::uint16_t rd16_le(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[0]) |
                                    (static_cast<std::uint16_t>(p[1]) << 8));
}

// Reads a NUL-padded fixed-width string. The field is not guaranteed to contain a
// terminator, so the bound is the field width, not strlen.
std::string read_field(const std::uint8_t* p, std::size_t width) {
  std::size_t n = 0;
  while (n < width && p[n] != 0)
    ++n;
  return std::string(reinterpret_cast<const char*>(p), n);
}

bool has_artnet_header(const std::uint8_t* d, std::size_t n) {
  static const char kId[8] = {'A', 'r', 't', '-', 'N', 'e', 't', '\0'};
  return n >= 12 && std::memcmp(d, kId, 8) == 0;
}

} // namespace

std::vector<std::uint8_t> build_art_poll() {
  // "Art-Net\0", OpPoll (0x2000 little endian), ProtVer 14 big endian,
  // TalkToMe (0 = reply on change), Priority (0 = no diagnostic).
  // Art-Net 4 pads ArtPoll to 18 bytes; some nodes ignore shorter frames.
  std::vector<std::uint8_t> p;
  p.reserve(18);
  const char id[8] = {'A', 'r', 't', '-', 'N', 'e', 't', '\0'};
  p.insert(p.end(), id, id + 8);
  p.push_back(static_cast<std::uint8_t>(kOpPoll & 0xff));
  p.push_back(static_cast<std::uint8_t>((kOpPoll >> 8) & 0xff));
  p.push_back(0);
  p.push_back(14); // ProtVer 14
  p.push_back(0);  // TalkToMe
  p.push_back(0);  // Priority
  p.insert(p.end(), 6, 0); // target port address fields, unused when 0
  return p;
}

bool parse_art_poll_reply(const std::uint8_t* data, std::size_t size, ArtNetNode& out) {
  out = ArtNetNode{};
  if (data == nullptr || size < kReplyMin || !has_artnet_header(data, size))
    return false;
  if (rd16_le(data + 8) != kOpPollReply)
    return false; // ArtDMX and friends are valid Art-Net but are not nodes

  // Offsets per Art-Net 4 ArtPollReply:
  //   10  IP address, 4 bytes
  //   14  Port, 2 bytes little endian
  //   18  VersInfo, 2 bytes
  //   20  NetSwitch, 1 byte
  //   21  SubSwitch, 1 byte
  //   22  OemHi, 23 Oem
  //   24  Ubea
  //   25  Status1
  //   26  EstaMan, 2 bytes
  //   28  ShortName, 18 bytes
  //   46  LongName, 64 bytes
  //   108 NodeReport, 64 bytes
  //   172 NumPortsHi, 173 NumPortsLo
  //   174 PortTypes, 4 bytes
  //   178 GoodInput, 4
  //   182 GoodOutput, 4
  //   190 SwIn, 4
  //   194 SwOut, 4
  char ip[16];
  std::snprintf(ip, sizeof ip, "%u.%u.%u.%u", data[10], data[11], data[12], data[13]);
  out.ip = ip;
  out.port = rd16_le(data + 14);
  if (out.port == 0)
    out.port = 0x1936; // some nodes leave it zero; the protocol default is 6454

  const std::uint8_t net_switch = data[20];
  const std::uint8_t sub_switch = data[21];
  out.short_name = read_field(data + 28, 18);
  out.long_name = read_field(data + 46, 64);
  out.node_report = read_field(data + 108, 64);
  out.num_ports = data[173];

  // PortTypes: bit 7 of each nibble marks output (0x80) and bit 6 input (0x40).
  for (int i = 0; i < 4; ++i) {
    const std::uint8_t t = data[174 + static_cast<std::size_t>(i)];
    if ((t & 0x80) != 0)
      out.can_output = true;
    if ((t & 0x40) != 0)
      out.can_input = true;
  }

  // Each port's universe is SwOut[i] combined with the node's Net and SubSwitch,
  // giving a 15-bit Port-Address. The console numbers from 1, so offset here and
  // nowhere else.
  const std::size_t ports = std::min<std::size_t>(out.num_ports, 4);
  for (std::size_t i = 0; i < ports; ++i) {
    const std::uint8_t sw_out = data[194 + i];
    const std::uint16_t addr = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(net_switch & 0x7f) << 8) |
        (static_cast<std::uint16_t>(sub_switch & 0x0f) << 4) | (sw_out & 0x0f));
    out.universes.push_back(static_cast<std::uint16_t>(addr + 1));
  }
  return true;
}

std::vector<ArtNetNode> discover_artnet_nodes(int timeout_ms, const std::string& broadcast,
                                              std::uint16_t port) {
  std::vector<ArtNetNode> found;
  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0)
    return found;
  int one = 1;
  static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one));
  static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one));

  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(port);
  if (::inet_pton(AF_INET, broadcast.c_str(), &to.sin_addr) != 1) {
    ::close(fd);
    return found;
  }
  const auto poll = build_art_poll();
  // Best effort: a network with no route to the broadcast address yields nothing,
  // which is the honest answer rather than an error the caller must handle.
  static_cast<void>(::sendto(fd, poll.data(), poll.size(), 0,
                             reinterpret_cast<const sockaddr*>(&to), sizeof to));

  // Select with a bounded wait, then drain whatever arrived. One select over the
  // whole window is cheaper than a sleep loop and gives a definite end.
  const auto deadline = timeout_ms;
  timeval tv{};
  tv.tv_sec = deadline / 1000;
  tv.tv_usec = (deadline % 1000) * 1000;
  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(fd, &fds);
  const int ready = ::select(fd + 1, &fds, nullptr, nullptr, &tv);
  if (ready > 0) {
    for (;;) {
      std::uint8_t buf[1500];
      const ssize_t got = ::recv(fd, buf, sizeof buf, MSG_DONTWAIT);
      if (got <= 0)
        break;
      ArtNetNode node;
      if (!parse_art_poll_reply(buf, static_cast<std::size_t>(got), node))
        continue;
      // A node that answers twice (once per port, as some do) must not appear
      // twice; key on address and port, which is what identifies a node.
      const bool dup = std::any_of(found.begin(), found.end(), [&](const ArtNetNode& n) {
        return n.ip == node.ip && n.port == node.port;
      });
      if (!dup)
        found.push_back(std::move(node));
    }
  }
  ::close(fd);
  return found;
}

} // namespace gma2port

#include "gma2port/input.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace gma2port {
namespace {

// Art-Net opcode for a DMX frame, little endian in the packet.
constexpr std::uint16_t kOpDmx = 0x5000;
constexpr std::size_t kArtDmxDataOffset = 18;
// The header is 18 bytes and the data length is declared in it; a packet that
// claims more data than it carries is truncated, not padded.
constexpr std::size_t kArtDmxMin = kArtDmxDataOffset + 2;

bool is_artnet(const std::uint8_t* d, std::size_t n) {
  static const char kId[8] = {'A', 'r', 't', '-', 'N', 'e', 't', '\0'};
  return n >= 12 && std::memcmp(d, kId, 8) == 0;
}

std::uint16_t rd16_be(const std::uint8_t* p) {
  return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) |
                                    static_cast<std::uint16_t>(p[1]));
}

std::uint16_t rd16_le(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[0]) |
                                    (static_cast<std::uint16_t>(p[1]) << 8));
}

// Receiver loop shared by both protocols: read what is ready, hand each datagram to
// `parse`, and keep the result. Extracted so Art-Net and sACN cannot drift apart in
// how they treat a malformed packet.
template <typename Parse>
std::size_t drain(int fd, std::map<std::uint16_t, std::vector<std::uint8_t>>& levels,
                  std::uint64_t& accepted, std::uint64_t& rejected, Parse parse) {
  std::size_t n = 0;
  std::uint8_t buf[1500];
  for (;;) {
    const ssize_t got = ::recv(fd, buf, sizeof buf, MSG_DONTWAIT);
    if (got <= 0)
      break; // EAGAIN on an idle socket, or a real read error; either way, stop.
    std::vector<std::uint8_t> frame;
    const std::uint16_t universe =
        parse(buf, static_cast<std::size_t>(got), frame);
    if (universe == 0 || frame.empty()) {
      ++rejected;
      continue;
    }
    levels[universe] = std::move(frame);
    ++accepted;
    ++n;
  }
  return n;
}

int open_receiver(std::uint16_t port, const std::string& bind_address, std::string& error) {
  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) {
    error = std::string("socket: ") + std::strerror(errno);
    return -1;
  }
  int one = 1;
  // Several consoles on one host is normal in a test rig, and without this the
  // second one silently gets no packets -- the worst possible failure for a
  // receiver, because it looks like the network is quiet.
  static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one));
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  if (::inet_pton(AF_INET, bind_address.c_str(), &addr.sin_addr) != 1) {
    ::close(fd);
    error = "bad bind address " + bind_address;
    return -1;
  }
  if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) {
    error = "bind " + bind_address + ":" + std::to_string(port) + ": " +
            std::strerror(errno);
    ::close(fd);
    return -1;
  }
  return fd;
}

} // namespace

std::uint16_t parse_art_dmx(const std::uint8_t* data, std::size_t size,
                            std::vector<std::uint8_t>& levels) {
  levels.clear();
  if (data == nullptr || size < kArtDmxMin || !is_artnet(data, size))
    return 0;
  if (rd16_le(data + 8) != kOpDmx)
    return 0; // ArtPoll, ArtSync, ... are valid Art-Net but carry no levels
  const std::uint16_t length = rd16_be(data + 16);
  // 2..512 slots. A zero length is not an empty universe, it is a malformed frame.
  if (length < 2 || length > 512)
    return 0;
  if (size < kArtDmxDataOffset + length)
    return 0; // declared more data than the datagram carries
  // SubUni is little endian: low nibble universe, high nibble subnet, and the net
  // is in the Port-Address above it. The console numbers from 1, so offset here.
  const std::uint16_t sub_uni = rd16_le(data + 14);
  levels.assign(data + kArtDmxDataOffset, data + kArtDmxDataOffset + length);
  return static_cast<std::uint16_t>(sub_uni + 1);
}

std::uint16_t parse_sacn(const std::uint8_t* data, std::size_t size,
                         std::vector<std::uint8_t>& levels) {
  levels.clear();
  // Root layer is 0x7e bytes before the start code; anything shorter cannot be a
  // complete data packet.
  if (data == nullptr || size < 0x7e + 1)
    return 0;
  static const char kAcn[12] = {'A', 'S', 'C', '-', 'E', '1', '.', '1', '7', '\0', '\0', '\0'};
  if (std::memcmp(data + 4, kAcn, 12) != 0)
    return 0;
  // Vector at 0x28 must be VECTOR_E131_DATA_PACKET (2); a synchronisation or
  // discovery packet is valid sACN and must not be read as levels.
  const std::uint32_t vector = (static_cast<std::uint32_t>(data[0x28]) << 24) |
                               (static_cast<std::uint32_t>(data[0x29]) << 16) |
                               (static_cast<std::uint32_t>(data[0x2a]) << 8) |
                               static_cast<std::uint32_t>(data[0x2b]);
  if (vector != 2)
    return 0;
  // DMP must be a set-property with an address increment of 1 and an 8-bit start
  // code; anything else is a different kind of DMP packet.
  if (data[0x75] != 0x02 || data[0x76] != 0xa1)
    return 0;
  if (rd16_be(data + 0x79) != 1)
    return 0;
  const std::uint16_t count = rd16_be(data + 0x7b);
  if (count < 2 || count > 513)
    return 0;
  const std::size_t slots = static_cast<std::size_t>(count) - 1; // minus start code
  if (size < 0x7e + slots)
    return 0;
  const std::uint16_t universe = rd16_be(data + 0x71);
  if (universe == 0)
    return 0;
  levels.assign(data + 0x7e, data + 0x7e + slots);
  return universe;
}

ArtNetReceiver::ArtNetReceiver(std::uint16_t port, std::string bind_address) {
  fd_ = open_receiver(port, bind_address, error_);
}

ArtNetReceiver::~ArtNetReceiver() {
  if (fd_ >= 0)
    ::close(fd_);
}

std::size_t ArtNetReceiver::poll() {
  if (fd_ < 0)
    return 0;
  return drain(fd_, levels_, frames_received_, frames_rejected_,
               [](const std::uint8_t* d, std::size_t n, std::vector<std::uint8_t>& out) {
                 return parse_art_dmx(d, n, out);
               });
}

const std::vector<std::uint8_t>& ArtNetReceiver::levels(std::uint16_t universe) const {
  static const std::vector<std::uint8_t> kEmpty;
  const auto it = levels_.find(universe);
  return it == levels_.end() ? kEmpty : it->second;
}

SacnReceiver::SacnReceiver(std::uint16_t port, std::string bind_address) {
  fd_ = open_receiver(port, bind_address, error_);
}

SacnReceiver::~SacnReceiver() {
  if (fd_ >= 0)
    ::close(fd_);
}

std::size_t SacnReceiver::poll() {
  if (fd_ < 0)
    return 0;
  return drain(fd_, levels_, frames_received_, frames_rejected_,
               [](const std::uint8_t* d, std::size_t n, std::vector<std::uint8_t>& out) {
                 return parse_sacn(d, n, out);
               });
}

const std::vector<std::uint8_t>& SacnReceiver::levels(std::uint16_t universe) const {
  static const std::vector<std::uint8_t> kEmpty;
  const auto it = levels_.find(universe);
  return it == levels_.end() ? kEmpty : it->second;
}

std::vector<std::uint8_t> htp_merge(const std::vector<std::vector<std::uint8_t>>& sources) {
  std::size_t width = 0;
  for (const auto& s : sources)
    width = std::max(width, s.size());
  std::vector<std::uint8_t> out(width, 0);
  for (const auto& s : sources) {
    for (std::size_t i = 0; i < s.size(); ++i)
      out[i] = std::max(out[i], s[i]);
  }
  return out;
}

} // namespace gma2port

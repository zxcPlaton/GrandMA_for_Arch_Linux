#include "gma2port/artnet.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cmath>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace gma2port {
namespace {

void put_u16le(std::uint8_t* p, std::uint16_t v) {
  p[0] = static_cast<std::uint8_t>(v & 0xffu);
  p[1] = static_cast<std::uint8_t>((v >> 8) & 0xffu);
}

void put_u16be(std::uint8_t* p, std::uint16_t v) {
  p[0] = static_cast<std::uint8_t>((v >> 8) & 0xffu);
  p[1] = static_cast<std::uint8_t>(v & 0xffu);
}

} // namespace

std::vector<std::uint8_t> build_art_dmx(std::uint16_t universe, std::uint8_t sequence,
                                       const std::vector<std::uint8_t>& levels) {
  std::vector<std::uint8_t> pkt(kArtDmxPacketSize, 0);

  const char id[] = "Art-Net";
  std::memcpy(pkt.data(), id, 7); // includes the NUL: 8 bytes total

  put_u16le(pkt.data() + 8, 0x5000);  // OpDmx
  put_u16be(pkt.data() + 10, 14);     // protocol version
  pkt[12] = sequence;                 // sequence, 0 = numbering disabled
  pkt[13] = 0;                        // physical port
  put_u16le(pkt.data() + 14, universe); // subnet in high nibble, universe in low

  // Art-Net requires an even length; a full 512-byte universe always is.
  put_u16be(pkt.data() + 16, 512);

  const std::size_t n = std::min<std::size_t>(levels.size(), 512);
  std::copy_n(levels.begin(), static_cast<std::ptrdiff_t>(n),
              pkt.begin() + static_cast<std::ptrdiff_t>(kArtDmxDataOffset));
  return pkt;
}

std::vector<std::uint8_t> percent_to_dmx(const std::map<int, double>& values) {
  std::vector<std::uint8_t> out(512, 0);
  for (const auto& [fixture, percent] : values) {
    // Fixture numbers are 1-based on the console and channels are 0-based here.
    if (fixture < 1 || fixture > 512)
      continue;
    const double clamped = std::clamp(percent, 0.0, 100.0);
    // 100% must be exactly 255, so round rather than truncate.
    const long level = std::lround(clamped * 255.0 / 100.0);
    out[static_cast<std::size_t>(fixture - 1)] =
        static_cast<std::uint8_t>(std::clamp(level, 0L, 255L));
  }
  return out;
}

ArtNetSender::ArtNetSender(std::string host, std::uint16_t port, std::uint16_t universe)
    : host_(std::move(host)), port_(port), universe_(universe) {
  if (::inet_pton(AF_INET, host_.c_str(), &addr_) != 1) {
    error_ = "bad address: " + host_;
    return;
  }
  fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd_ < 0) {
    error_ = "cannot open UDP socket";
    return;
  }
  // Broadcasting is the normal Art-Net transport; allow it on the socket so a
  // caller can point the port at 255.255.255.255 as well as loopback.
  int one = 1;
  ::setsockopt(fd_, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
}

ArtNetSender::~ArtNetSender() {
  if (fd_ >= 0)
    ::close(fd_);
}

bool ArtNetSender::send(const std::map<int, double>& values) {
  return send_patched(values, nullptr);
}

bool ArtNetSender::send_patched(const std::map<int, double>& values,
                                const PatchTable* patch,
                                const std::map<int, double>& channels,
                                const AttributeLevels& attributes) {
  if (fd_ < 0)
    return false;

  // A null table, or an empty one, means nothing has been patched, so the port
  // falls back to fixture-N-is-channel-N. That keeps a freshly loaded show and the
  // packet tests working; once a fixture is patched, addresses become strict and
  // unpatched fixtures are skipped.
  const bool use_patch = patch != nullptr && patch->size() > 0;
  // `universe_` is the 0-based Art-Net universe on the wire; patch entries are
  // 1-based because that is what a user types. This is the single conversion.
  //
  // Raw channel levels belong to this universe only: a channel layer addresses
  // the wire directly, and it is the configured universe the user is looking at.
  auto levels =
      use_patch
          ? percent_to_dmx_patched(values, *patch, static_cast<std::uint16_t>(universe_ + 1), attributes)
          : percent_to_dmx(values);
  apply_raw_channels(levels, channels);
  const auto packet = build_art_dmx(universe_, sequence_, levels);

  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(port_);
  to.sin_addr.s_addr = addr_;

  const ssize_t sent = ::sendto(fd_, packet.data(), packet.size(), 0,
                                reinterpret_cast<const sockaddr*>(&to), sizeof to);
  if (sent != static_cast<ssize_t>(packet.size())) {
    error_ = "short send";
    return false;
  }
  // Sequence 0 means "not numbered"; otherwise 1..255 cycling.
  ++sequence_;
  if (sequence_ == 0)
    sequence_ = 1;
  ++frames_sent_;
  ++packets_sent_;
  return true;
}

std::size_t ArtNetSender::send_all_universes(const std::map<int, double>& values,
                                             const PatchTable* patch,
                                             const std::map<int, double>& channels,
                                             const AttributeLevels& attributes) {
  if (fd_ < 0)
    return 0;
  // Nothing patched: a single frame on the configured universe is the only thing
  // that can be meant, so keep the old behaviour rather than sending nothing.
  // Raw channels still apply here, otherwise `Channel 10 At 50` would be silently
  // dropped whenever no fixture happened to be patched.
  if (patch == nullptr || patch->size() == 0)
    return send_patched(values, patch, channels, attributes) ? 1 : 0;

  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(port_);
  to.sin_addr.s_addr = addr_;

  std::size_t sent_count = 0;
  // One-based in the table, 0-based on the wire; iterate to the largest universe
  // actually used. An unpatched universe in the middle still sends (all zeros),
  // because a receiver holding the previous frame would otherwise stay lit.
  for (std::uint16_t u = 1; u <= patch->max_universe(); ++u) {
    auto levels = percent_to_dmx_patched(values, *patch, u, attributes);
    // Raw channels address the wire directly, so they land in the configured
    // universe (universe_ + 1 in the user's numbering), not at the patch address.
    if (u == static_cast<std::uint16_t>(universe_ + 1))
      apply_raw_channels(levels, channels);
    const auto packet =
        build_art_dmx(static_cast<std::uint16_t>(u - 1), sequence_, levels);
    const ssize_t n = ::sendto(fd_, packet.data(), packet.size(), 0,
                               reinterpret_cast<const sockaddr*>(&to), sizeof to);
    if (n != static_cast<ssize_t>(packet.size())) {
      error_ = "short send on universe " + std::to_string(u);
      continue;
    }
    ++sequence_;
    if (sequence_ == 0)
      sequence_ = 1;
    ++packets_sent_;
    ++sent_count;
  }
  if (sent_count > 0)
    ++frames_sent_;
  return sent_count;
}

} // namespace gma2port

#include "gma2port/output.hpp"

#include "gma2port/artnet.hpp"
#include "gma2port/sacn.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <string>

namespace gma2port {
namespace {

// Resolves a dotted IPv4 literal. Hostnames are deliberately not resolved: the
// console sends to a known console address, and pulling in a resolver would put a
// DNS failure between the operator and the rig.
std::uint32_t parse_ipv4(const std::string& host) {
  in_addr a{};
  if (::inet_pton(AF_INET, host.c_str(), &a) == 1)
    return a.s_addr;
  return 0;
}

} // namespace

// Art-Net backed sink. Keeps the existing sender, which already owns the packet
// layout and per-universe walk; this only adapts it to OutputSink.
class ArtNetSink final : public OutputSink {
public:
    ArtNetSink(std::string host, std::uint16_t port, std::uint16_t universe)
        : sender_(std::move(host), port, universe) {}

    [[nodiscard]] bool ok() const override { return sender_.ok(); }
    [[nodiscard]] const char* protocol() const override { return "art-net"; }

    std::size_t send_frame(const std::map<int, double>& values,
                           const PatchTable& patch,
                           const std::map<int, double>& channels,
                           const AttributeLevels& attributes) override {
      return sender_.send_all_universes(values, &patch, channels, attributes);
    }

    [[nodiscard]] std::uint64_t frames_sent() const override {
      return sender_.frames_sent();
    }

private:
    ArtNetSender sender_;
};

// sACN (E1.31) backed sink.
class SacnSink final : public OutputSink {
public:
    SacnSink(std::string host, std::uint16_t port)
        : host_(std::move(host)), port_(port), addr_(parse_ipv4(host_)) {
      fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
      if (fd_ >= 0) {
        int one = 1;
        ::setsockopt(fd_, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
      } else {
        error_ = "socket() failed";
      }
    }

    ~SacnSink() override {
      if (fd_ >= 0)
        ::close(fd_);
    }

    SacnSink(const SacnSink&) = delete;
    SacnSink& operator=(const SacnSink&) = delete;

    [[nodiscard]] bool ok() const override { return fd_ >= 0; }
    [[nodiscard]] const char* protocol() const override { return "sacn"; }

    std::size_t send_frame(const std::map<int, double>& values,
                           const PatchTable& patch,
                           const std::map<int, double>& channels,
                           const AttributeLevels& attributes) override {
      if (fd_ < 0)
        return 0;

      sockaddr_in to{};
      to.sin_family = AF_INET;
      to.sin_port = htons(port_);
      to.sin_addr.s_addr = addr_;

      // With no patch, a single universe on 1-based universe 1 keeps the port
      // usable straight after loading a show.
      const std::uint16_t last =
          patch.size() == 0 ? static_cast<std::uint16_t>(1) : patch.max_universe();

      std::size_t sent_count = 0;
      for (std::uint16_t u = 1; u <= last; ++u) {
        // percent_to_dmx_patched already speaks 1-based universes, the same as
        // E1.31, so no offset conversion is needed here -- unlike Art-Net, where
        // the wire universe is 0-based.
        auto levels =
            patch.size() == 0 ? percent_to_dmx(values) : percent_to_dmx_patched(values, patch, u, attributes);
        // Raw channel levels address the wire directly and belong to universe 1,
        // the one a channel-layer user is looking at when no patch exists.
        if (u == 1)
          apply_raw_channels(levels, channels);
        const auto packet = build_sacn_packet(u, next_sequence_(), 100, "gma2-port", levels);
        const auto n = ::sendto(fd_, packet.data(), packet.size(), 0,
                                reinterpret_cast<const sockaddr*>(&to), sizeof to);
        if (n != static_cast<ssize_t>(packet.size()))
          continue;
        ++sent_count;
      }
      if (sent_count > 0)
        ++frames_sent_;
      return sent_count;
    }

    [[nodiscard]] std::uint64_t frames_sent() const override { return frames_sent_; }

private:
    std::uint8_t next_sequence_() {
      // 0 is a valid E1.31 sequence value, but starting at 1 avoids any receiver
      // that treats 0 as "not sequenced" and does not compare it.
      ++sequence_;
      return sequence_;
    }

    std::string host_;
    std::uint16_t port_ = 5568;
    std::uint32_t addr_ = 0;
    int fd_ = -1;
    std::uint8_t sequence_ = 0;
    std::uint64_t frames_sent_ = 0;
    std::string error_;
};

std::shared_ptr<OutputSink> make_artnet_sink(std::string host, std::uint16_t port,
                                             std::uint16_t universe) {
  return std::make_shared<ArtNetSink>(std::move(host), port, universe);
}

std::shared_ptr<OutputSink> make_sacn_sink(std::string host, std::uint16_t port) {
  return std::make_shared<SacnSink>(std::move(host), port);
}

} // namespace gma2port

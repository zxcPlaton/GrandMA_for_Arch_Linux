#pragma once
#include "gma2port/patch.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gma2port {

// Art-Net ArtDMX packet, built as bytes so it can be checked against the
// protocol layout without a network. Layout (Art-Net 4):
//
//   "Art-Net\0"     8 bytes
//   OpCode          2 bytes, little endian, 0x5000
//   ProtVerHi/Lo    2 bytes, big endian, 14
//   Sequence        1 byte
//   Physical        1 byte
//   SubUni          2 bytes, little endian (subnet << 4 | universe)
//   Length          2 bytes, big endian, 2..512
//   Data            512 bytes
//
inline constexpr std::size_t kArtDmxDataOffset = 18;
inline constexpr std::size_t kArtDmxPacketSize = kArtDmxDataOffset + 512;

// Builds one ArtDMX packet. `levels` is 512 channel values, each 0..255.
// The sequence number wraps at 255 and skips 0, which receivers use to detect
// dropped frames; passing 0 is treated as "do not number".
[[nodiscard]] std::vector<std::uint8_t> build_art_dmx(std::uint16_t universe,
                                                      std::uint8_t sequence,
                                                      const std::vector<std::uint8_t>& levels);

// Converts programmer percentages to 512 DMX slots.
//
// Fixture N maps to channel N, which is a deliberate simplification stated in
// the docs: the real console reads a patch table from the show. Until patching
// is recovered, this is the only honest mapping the port can offer, and it is
// labelled as such rather than presented as grandMA's behaviour.
[[nodiscard]] std::vector<std::uint8_t> percent_to_dmx(const std::map<int, double>& values);

// Sends ArtDMX over UDP. Opens a socket on construction and closes it on
// destruction; failure to open is reported by `ok()` instead of throwing, so a
// missing network never takes the whole console down.
class ArtNetSender {
public:
    // `host` defaults to the Art-Net broadcast address. Loopback works for
    // testing: the sender does not care who listens.
    explicit ArtNetSender(std::string host = "127.0.0.1", std::uint16_t port = 6454,
                          std::uint16_t universe = 0);
    ~ArtNetSender();
    ArtNetSender(const ArtNetSender&) = delete;
    ArtNetSender& operator=(const ArtNetSender&) = delete;

    [[nodiscard]] bool ok() const { return fd_ >= 0; }
    [[nodiscard]] const std::string& error() const { return error_; }

    // Sends one frame. Returns false if the socket is unusable or the send
    // failed; callers must not assume silence means delivery.
    bool send(const std::map<int, double>& values);

    // Sends using a patch table, so fixtures land on their real addresses rather
    // than on fixture-N-is-channel-N. A null table keeps the unpatched behaviour.
    // `channels` are raw channel levels for the configured universe.
    bool send_patched(const std::map<int, double>& values, const PatchTable* patch,
                      const std::map<int, double>& channels = {},
                      const AttributeLevels& attributes = {});

    // Sends one ArtDMX packet per universe present in the patch table. A show that
    // spans more than one universe needs this: a single-universe sender silently
    // drops every fixture patched past universe 1, which looks like a dead rig.
    // Returns the number of packets sent.
    std::size_t send_all_universes(const std::map<int, double>& values,
                                   const PatchTable* patch,
                                   const std::map<int, double>& channels = {},
                                   const AttributeLevels& attributes = {});

    [[nodiscard]] std::uint16_t universe() const { return universe_; }

    [[nodiscard]] std::uint64_t frames_sent() const { return frames_sent_; }
    [[nodiscard]] std::uint64_t packets_sent() const { return packets_sent_; }

private:
    int fd_ = -1;
    std::string host_;
    std::uint16_t port_ = 6454;
    std::uint16_t universe_ = 0;
    std::uint8_t sequence_ = 0;
    std::uint64_t frames_sent_ = 0;
    std::uint64_t packets_sent_ = 0;
    std::string error_;
    std::uint32_t addr_ = 0; // IPv4 in host byte order
};

} // namespace gma2port

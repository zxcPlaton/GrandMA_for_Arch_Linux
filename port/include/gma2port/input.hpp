#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gma2port {

// A DMX source the console receives from, as opposed to the OutputSink it sends to.
//
// This is what lets the port take a universe from another console or a media
// server instead of only ever talking: a grandMA on PC in a real rig is usually
// one node among several, and a console that can only transmit cannot be merged
// with, cannot be tracked by, and cannot show what the other desk is doing.
//
// Only the wire format is parsed here. What the values mean to the show (merge,
// HTP/LTP, blind) is the console's business, so this stays a plain level table.
class DmxInput {
public:
    virtual ~DmxInput() = default;

    // Reads and dispatches every datagram that is ready, without blocking. Returns
    // the number of frames accepted. A malformed packet is counted as rejected, not
    // as silence: treating garbage as "no input" would hide a broken source.
    virtual std::size_t poll() = 0;

    [[nodiscard]] virtual bool ok() const = 0;
    [[nodiscard]] virtual const std::string& error() const = 0;
    [[nodiscard]] virtual const char* protocol() const = 0;

    // Last accepted 512-slot frame for `universe`, or empty when nothing has been
    // received for it. Empty means "unknown", which is different from 512 zeros:
    // merging zeros would black out a universe nobody is transmitting.
    [[nodiscard]] virtual const std::vector<std::uint8_t>& levels(std::uint16_t universe) const = 0;

    [[nodiscard]] virtual std::uint64_t frames_received() const = 0;
    [[nodiscard]] virtual std::uint64_t frames_rejected() const = 0;
};

// Parses one ArtDMX datagram. Returns the universe (1-based, as the user sees it)
// and fills `levels`, or returns 0 when the datagram is not a valid ArtDMX packet.
//
// Art-Net carries the universe as a 15-bit field split into subnet and universe
// nibbles; the console numbers universes from 1, so the result is offset by one.
// Keeping the conversion here means no caller has to remember which direction it
// goes, which is exactly how off-by-one bugs between a desk and a node happen.
[[nodiscard]] std::uint16_t parse_art_dmx(const std::uint8_t* data, std::size_t size,
                                          std::vector<std::uint8_t>& levels);

// Parses one E1.31 data packet. Same contract as parse_art_dmx.
[[nodiscard]] std::uint16_t parse_sacn(const std::uint8_t* data, std::size_t size,
                                       std::vector<std::uint8_t>& levels);

// Receives Art-Net on a UDP port. Constructing binds the socket; failure is
// reported through ok() instead of throwing, so a busy port never takes the
// console down at startup.
class ArtNetReceiver : public DmxInput {
public:
    explicit ArtNetReceiver(std::uint16_t port = 6454, std::string bind_address = "0.0.0.0");
    ~ArtNetReceiver();
    ArtNetReceiver(const ArtNetReceiver&) = delete;
    ArtNetReceiver& operator=(const ArtNetReceiver&) = delete;

    [[nodiscard]] bool ok() const { return fd_ >= 0; }
    [[nodiscard]] const std::string& error() const { return error_; }
    [[nodiscard]] const char* protocol() const { return "art-net"; }

    std::size_t poll() override;
    [[nodiscard]] const std::vector<std::uint8_t>& levels(std::uint16_t universe) const;
    [[nodiscard]] std::uint64_t frames_received() const { return frames_received_; }
    [[nodiscard]] std::uint64_t frames_rejected() const { return frames_rejected_; }

private:
    int fd_ = -1;
    std::string error_;
    std::map<std::uint16_t, std::vector<std::uint8_t>> levels_;
    std::uint64_t frames_received_ = 0;
    std::uint64_t frames_rejected_ = 0;
};

// Receives sACN on a UDP port.
class SacnReceiver : public DmxInput {
public:
    explicit SacnReceiver(std::uint16_t port = 5568, std::string bind_address = "0.0.0.0");
    ~SacnReceiver();
    SacnReceiver(const SacnReceiver&) = delete;
    SacnReceiver& operator=(const SacnReceiver&) = delete;

    [[nodiscard]] bool ok() const { return fd_ >= 0; }
    [[nodiscard]] const std::string& error() const { return error_; }
    [[nodiscard]] const char* protocol() const { return "sacn"; }

    std::size_t poll() override;
    [[nodiscard]] const std::vector<std::uint8_t>& levels(std::uint16_t universe) const;
    [[nodiscard]] std::uint64_t frames_received() const { return frames_received_; }
    [[nodiscard]] std::uint64_t frames_rejected() const { return frames_rejected_; }

private:
    int fd_ = -1;
    std::string error_;
    std::map<std::uint16_t, std::vector<std::uint8_t>> levels_;
    std::uint64_t frames_received_ = 0;
    std::uint64_t frames_rejected_ = 0;
};

// HTP merge of several sources for one universe, slot by slot.
//
// HTP (highest takes precedence) is the safe default for a merge: two desks
// fading the same fixture to different levels should not multiply to darkness.
// Stated as a design decision, not as a claim that every console merges this way.
[[nodiscard]] std::vector<std::uint8_t>
htp_merge(const std::vector<std::vector<std::uint8_t>>& sources);

} // namespace gma2port

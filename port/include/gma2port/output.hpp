#pragma once
#include "gma2port/patch.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <string>

namespace gma2port {

// A DMX output that the console can drive without knowing the protocol.
//
// Art-Net and sACN differ only in framing; the cue engine, patch table and fade
// maths are identical. Making the console talk to this interface is what stops
// the second protocol from being dead code bolted onto the side.
class OutputSink {
public:
    virtual ~OutputSink() = default;

    // True when the socket is usable. A failed sink must not be reported as
    // sending successfully.
    [[nodiscard]] virtual bool ok() const = 0;
    [[nodiscard]] virtual const char* protocol() const = 0;

    // Sends one frame for every universe the patch uses. Returns the number of
    // packets written, so callers can tell "sent" from "silently did nothing".
    //
    // `channels` are raw DMX channel levels applied on top of universe 1, outside
    // the patch. They come from `Channel n At v`, which addresses the wire
    // directly instead of a fixture, and must not be silently dropped.
    virtual std::size_t send_frame(const std::map<int, double>& values,
                                   const PatchTable& patch,
                                   const std::map<int, double>& channels = {},
                                   const AttributeLevels& attributes = {}) = 0;

    [[nodiscard]] virtual std::uint64_t frames_sent() const = 0;
};

// Factory functions. The caller picks a protocol at startup; everything after
// that talks to OutputSink and never to a concrete packet format.
[[nodiscard]] std::shared_ptr<OutputSink> make_artnet_sink(std::string host,
                                                          std::uint16_t port,
                                                          std::uint16_t universe);
[[nodiscard]] std::shared_ptr<OutputSink> make_sacn_sink(std::string host,
                                                         std::uint16_t port);

} // namespace gma2port
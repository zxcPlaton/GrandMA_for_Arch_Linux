#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace gma2port {

// One Art-Net node as reported by an ArtPollReply.
//
// Discovery exists because everything else in this port addresses nodes blindly:
// a universe number goes out and whoever is listening takes it. On a real rig
// that is how two desks end up on the same universe, or how an operator sends to
// a node that is not there and sees nothing. ArtPoll/ArtPollReply is the protocol
// that answers "who is on this network, and what are they carrying".
struct ArtNetNode {
    // IPv4 of the node, dotted quad. Taken from the reply's own address fields
    // rather than the datagram source, because a node behind a NAT or a
    // port-forward reports the address it wants to be reached on.
    std::string ip;
    std::uint16_t port = 0x1936; // Art-Net port, 6454
    // Short and long names are NUL-padded fixed fields in the packet.
    std::string short_name;
    std::string long_name;
    std::string node_report;
    // Port-Addresses this node handles, as 1-based universes. Art-Net reports them
    // split into Net/SubNet/Universe nibbles; converting here keeps every caller
    // working in the numbering a user sees.
    std::vector<std::uint16_t> universes;
    std::uint8_t num_ports = 0;
    // Capability bits worth surfacing: a node that cannot output is a different
    // thing from one that can, and an operator should not have to guess.
    bool can_output = false;
    bool can_input = false;
};

// Builds an ArtPoll packet. Art-Net 4, so a node answers with ArtPollReply.
[[nodiscard]] std::vector<std::uint8_t> build_art_poll();

// Parses one ArtPollReply datagram. Returns false when the datagram is not a valid
// reply, so a stray ArtDMX or garbage is never mistaken for a node.
[[nodiscard]] bool parse_art_poll_reply(const std::uint8_t* data, std::size_t size,
                                        ArtNetNode& out);

// Sends ArtPoll and collects replies until `timeout_ms` elapses.
//
// Blocking by design: discovery is an explicit operator action ("who is out
// there?"), not something to poll continuously, and a bounded wait gives a
// definite answer instead of a list that silently fills in later. Returns the
// nodes found; an empty result is a real answer (nothing on the network), not an
// error, so the caller can say so.
//
// Broadcasts to 255.255.255.255 by default, which is how Art-Net discovery is
// meant to reach every node on the segment.
[[nodiscard]] std::vector<ArtNetNode> discover_artnet_nodes(int timeout_ms = 1000,
                                                            const std::string& broadcast = "255.255.255.255",
                                                            std::uint16_t port = 6454);

} // namespace gma2port

// Channel Sheet (A3).
//
// The spec is explicit about the one thing this window must not get wrong:
//
//   "Channel Sheet отображает приборы, имеющие Channel ID ... Fixture ID и Channel ID — разные
//    идентификаторы. Не нужно автоматически считать их взаимозаменяемыми."
//
// So a channel is not a fixture, and the sheet's rows are CHANNELS. A channel row knows its channel id
// (read from the show's own level records, which address channels by id) and, when the patch maps it
// there, the fixture the channel belongs to. The two are stored separately and never derived from each
// other.
//
// This module exists because the sheet used to be a read-only dump of nonzero DMX bytes under a
// heading that said CHANNEL: it had no channel ids at all, so §A3's central distinction could not be
// expressed, and §B2's "clicking a Channel ID selects the fixture" had nothing to click.
#ifndef GMA2PORT_CHANNEL_SHEET_HPP
#define GMA2PORT_CHANNEL_SHEET_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gma2port {

// One row of the Channel Sheet: a channel the show actually has an id for.
struct ChannelRow {
    std::uint32_t channel_id = 0; // the show's own channel id
    std::uint16_t address = 0;    // 1-based DMX address this channel drives
    int fixture = 0;              // fixture the address is patched to, 0 when unpatched
    std::string attribute;        // attribute the channel drives, empty when unknown
};

// The two facts the sheet needs from the patch table, as function pointers so this unit does not
// depend on the whole Console. Both are LOOKUPS: a channel whose address no fixture owns keeps
// fixture 0 instead of being given a guessed one.
struct ChannelPatchLookup {
    // Fixture owning `address` in `universe`, or 0.
    int (*fixture_at)(void* ctx, std::uint16_t universe, std::uint16_t address) = nullptr;
    // Attribute name this address drives, or empty when the show did not resolve one.
    std::string (*attribute_at)(void* ctx, std::uint16_t universe, std::uint16_t address) = nullptr;
    void* ctx = nullptr;
};

// Builds the sheet's rows from what the show decoded.
//
// `address_to_id` is the (address -> channel id) map read from the cue level records; the sheet lists
// exactly those channels, which is what "приборы, имеющие Channel ID" means. Rows are sorted by
// address so the sheet reads like a desk rather than like a hash map.
[[nodiscard]] std::vector<ChannelRow>
build_channel_rows(const std::vector<std::pair<std::uint16_t, std::uint32_t>>& address_to_id,
                   const ChannelPatchLookup& lookup);

// The fixture a click on this row must select, or 0 when the channel is not patched.
//
// 0 is a refusal, not "fixture zero": passing 0 into the programmer would clear the operator's
// selection, so an unpatched channel must not silently do that.
[[nodiscard]] int channel_row_fixture(const ChannelRow& row);

} // namespace gma2port

#endif

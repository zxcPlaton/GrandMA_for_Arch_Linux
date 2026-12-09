#include "gma2port/channel_sheet.hpp"

#include <algorithm>

namespace gma2port {

std::vector<ChannelRow> build_channel_rows(
    const std::vector<std::pair<std::uint16_t, std::uint32_t>>& address_to_id,
    const ChannelPatchLookup& lookup) {
  std::vector<ChannelRow> rows;
  rows.reserve(address_to_id.size());
  for (const auto& [address, id] : address_to_id) {
    ChannelRow row;
    row.channel_id = id;
    row.address = address;
    // The fixture is a LOOKUP of the patch, never a guess: a channel whose address no fixture owns
    // keeps fixture 0. Treating the channel id as a fixture number is the exact conflation §A3
    // forbids, and it would put "fixture 7" under a channel that belongs to fixture 101.
    if (lookup.fixture_at != nullptr)
      row.fixture = lookup.fixture_at(lookup.ctx, 1, address);
    if (lookup.attribute_at != nullptr)
      row.attribute = lookup.attribute_at(lookup.ctx, 1, address);
    rows.push_back(std::move(row));
  }
  // Read like a desk: ascending address. Sorting here rather than trusting the input keeps the sheet
  // stable even when the show's records are stored in another order.
  std::sort(rows.begin(), rows.end(), [](const ChannelRow& a, const ChannelRow& b) {
    if (a.address != b.address)
      return a.address < b.address;
    return a.channel_id < b.channel_id;
  });
  return rows;
}

int channel_row_fixture(const ChannelRow& row) {
  // A channel with no fixture is NOT fixture 0 to select: 0 means "nothing", and a caller passing 0
  // into the programmer would clear the operator's selection.
  return row.fixture > 0 ? row.fixture : 0;
}

} // namespace gma2port

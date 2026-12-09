// Channel Sheet (A3).
//
// The spec's central requirement for this window is that Channel ID and Fixture ID are DIFFERENT
// identifiers and must not be treated as interchangeable. These assertions exist to make that
// conflation impossible to introduce by accident.
#include "gma2port/channel_sheet.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace gma2port;

namespace {

int fixture_at(void*, std::uint16_t, std::uint16_t address) {
  // Two fixtures, deliberately NOT numbered like their channels: fixture 101 owns addresses 1-10,
  // fixture 202 owns 11-20. A channel id that equals neither must still resolve correctly.
  if (address >= 1 && address <= 10)
    return 101;
  if (address >= 11 && address <= 20)
    return 202;
  return 0;
}

std::string attribute_at(void*, std::uint16_t, std::uint16_t address) {
  if (address == 1)
    return "DIM";
  if (address == 5)
    return "RED";
  return std::string();
}

} // namespace

int main() {
  ChannelPatchLookup lookup;
  lookup.fixture_at = &fixture_at;
  lookup.attribute_at = &attribute_at;

  // --- a channel id is NOT a fixture number -------------------------------------------
  {
    // Channel ids chosen to look nothing like fixture numbers, so a sheet that printed the id as the
    // fixture would be caught.
    const std::vector<std::pair<std::uint16_t, std::uint32_t>> ids = {
        {5, 9001},  // address 5 -> fixture 101
        {1, 9002},  // address 1 -> fixture 101
        {15, 9003}, // address 15 -> fixture 202
        {99, 9004}, // address 99 -> nothing patched
    };
    const auto rows = build_channel_rows(ids, lookup);
    assert(rows.size() == 4);

    // Sorted by ADDRESS, not by id and not by construction order.
    assert(rows[0].address == 1);
    assert(rows[1].address == 5);
    assert(rows[2].address == 15);
    assert(rows[3].address == 99);

    // Each row keeps its OWN channel id -- the ids must not have been renumbered or dropped.
    assert(rows[0].channel_id == 9002);
    assert(rows[1].channel_id == 9001);
    assert(rows[2].channel_id == 9003);
    assert(rows[3].channel_id == 9004);

    // The fixture comes from the PATCH, and is not the channel id.
    assert(rows[0].fixture == 101);
    assert(rows[1].fixture == 101);
    assert(rows[2].fixture == 202);
    assert(rows[3].fixture == 0); // unpatched address stays unpatched
    for (const auto& r : rows)
      assert(static_cast<std::uint32_t>(r.fixture) != r.channel_id);

    // The attribute is a lookup too; an address the show did not resolve stays empty rather than
    // borrowing a neighbour's name.
    assert(rows[0].attribute == "DIM");
    assert(rows[1].attribute == "RED");
    assert(rows[2].attribute.empty());
    assert(rows[3].attribute.empty());
    std::printf("ok: channel rows keep channel id, patch fixture and attribute apart\n");
  }

  // --- clicking selects the FIXTURE, and an unpatched channel selects nothing ----------
  {
    ChannelRow patched;
    patched.channel_id = 9003;
    patched.address = 15;
    patched.fixture = 202;
    assert(channel_row_fixture(patched) == 202);

    ChannelRow unpatched;
    unpatched.channel_id = 9004;
    unpatched.address = 99;
    unpatched.fixture = 0;
    // ZERO, so the caller refuses instead of clearing the programmer.
    assert(channel_row_fixture(unpatched) == 0);
    std::printf("ok: a channel click resolves to its fixture, an unpatched one to nothing\n");
  }

  // --- no lookups at all is not a crash, and invents nothing ---------------------------
  {
    const ChannelPatchLookup empty;
    const std::vector<std::pair<std::uint16_t, std::uint32_t>> ids = {{7, 42}};
    const auto rows = build_channel_rows(ids, empty);
    assert(rows.size() == 1);
    assert(rows[0].channel_id == 42);
    assert(rows[0].fixture == 0);
    assert(rows[0].attribute.empty());
    std::printf("ok: without a patch lookup the sheet states the channel and nothing else\n");
  }

  std::printf("all channel sheet tests passed\n");
  return 0;
}

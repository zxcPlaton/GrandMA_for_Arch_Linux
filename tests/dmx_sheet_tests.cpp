// DMX Sheet display options (A5).
//
// Each documented switch is a rule about what a cell SHOWS, so each is asserted here rather than only
// drawn. The four Show Additional variants, both readout address forms, and Show Only Selected.
#include "gma2port/dmx_sheet.hpp"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

using namespace gma2port;

int main() {
  // --- the four documented variants, each with its own name ---------------------------
  {
    std::set<std::string> names;
    for (std::size_t i = 0; i < kDmxAdditionalCount; ++i) {
      const auto n = dmx_additional_name(static_cast<DmxAdditional>(i));
      assert(n != nullptr && n[0] != '\0');
      names.insert(n);
    }
    // Four variants that share a name are fewer than four variants.
    assert(names.size() == kDmxAdditionalCount);
    assert(dmx_additional_name(DmxAdditional::OnlyValues) == std::string("Show only Values"));
    assert(dmx_additional_name(DmxAdditional::Ids) == std::string("Show IDs"));
    assert(dmx_additional_name(DmxAdditional::Attributes) == std::string("Show Attributes"));
    assert(dmx_additional_name(DmxAdditional::ShowAddress) == std::string("Show Address"));
    std::printf("ok: the four Show Additional variants exist with distinct names\n");
  }

  // --- each variant shows what it promises, for one same channel ----------------------
  {
    const int u = 2, ch = 5, val = 128, fixture = 101;
    const std::string attr = "DIMMER";

    // Values: the level and nothing else.
    assert(dmx_cell_text(DmxAdditional::OnlyValues, u, ch, val, attr, fixture, false) == "128");

    // IDs: the fixture patched there.
    assert(dmx_cell_text(DmxAdditional::Ids, u, ch, val, attr, fixture, false) == "101");

    // Attributes: the attribute name driving it.
    assert(dmx_cell_text(DmxAdditional::Attributes, u, ch, val, attr, fixture, false) == "DIMMER");

    // Address: universe:address, or the absolute number when the readout is absolute.
    assert(dmx_cell_text(DmxAdditional::ShowAddress, u, ch, val, attr, fixture, false) == "2.5");
    // Absolute across 512-channel universes: universe 2 channel 5 is 517.
    assert(dmx_cell_text(DmxAdditional::ShowAddress, u, ch, val, attr, fixture, true) == "517");

    // The four variants must not all return the same string, or the switch is decoration.
    std::set<std::string> distinct;
    for (std::size_t i = 0; i < kDmxAdditionalCount; ++i)
      distinct.insert(dmx_cell_text(static_cast<DmxAdditional>(i), u, ch, val, attr, fixture, false));
    assert(distinct.size() == 4);
    std::printf("ok: each Show Additional variant shows its own fact, and they differ\n");
  }

  // --- §A5 Display Readout: the cell value formats through the ONE readout model ---
  {
    const int val = 128;
    assert(dmx_cell_text(DmxAdditional::OnlyValues, 1, 1, val, "", 0, false) == "128");
    assert(dmx_cell_text(DmxAdditional::OnlyValues, 1, 1, val, "", 0, false, Readout::Percent) ==
           "50%");
    assert(dmx_cell_text(DmxAdditional::OnlyValues, 1, 1, val, "", 0, false, Readout::Hex) == "80");
    // The readout is the sheet's Readout choice; it must not alter the other Show Additional forms.
    assert(dmx_cell_text(DmxAdditional::ShowAddress, 2, 5, val, "DIMMER", 101, false,
                         Readout::Hex) == "2.5");
    std::printf("ok: DMX Readout formats the cell value through readout_text\n");
  }

  // --- an unknown attribute or unpatched channel is not invented ---------------------
  {
    // No attribute resolved: fall back to the address rather than showing a made-up name.
    assert(dmx_cell_text(DmxAdditional::Attributes, 1, 7, 0, "", 0, false) == "1.7");
    // Nothing patched: the ID view states the address instead of a fake fixture number.
    assert(dmx_cell_text(DmxAdditional::Ids, 1, 7, 0, "", 0, false) == "1.7");
    // A real fixture still shows its number.
    assert(dmx_cell_text(DmxAdditional::Ids, 1, 7, 0, "", 12, false) == "12");
    std::printf("ok: unresolved attribute and unpatched channel fall back to the address\n");
  }

  // --- Show Only Selected is a filter, not a blackout -------------------------------
  {
    // Filter off: everything visible.
    assert(dmx_universe_visible(false, true, false));
    assert(dmx_universe_visible(false, false, false));
    // Filter on with a selection: only universes holding a selected fixture.
    assert(dmx_universe_visible(true, true, true));
    assert(!dmx_universe_visible(true, true, false));
    // Filter on with NOTHING selected: show everything. Hiding the whole grid would look like a
    // patch failure rather than a filter with nothing to filter by.
    assert(dmx_universe_visible(true, false, false));
    std::printf("ok: Show Only Selected hides unselected universes, and never blacks out an "
                "empty selection\n");
  }
  // --- Programmer Colors (§A5) ----------------------------------------------------------------
  {
    // The switch must be the deciding factor, and ownership the qualifying one: both, or the colour
    // means nothing. Colouring EVERY cell when the switch is on would tell the operator nothing, and
    // colouring cells while the switch is off would make the switch a lie.
    assert(dmx_cell_uses_programmer_colour(true, true));
    assert(!dmx_cell_uses_programmer_colour(true, false));
    assert(!dmx_cell_uses_programmer_colour(false, true));
    assert(!dmx_cell_uses_programmer_colour(false, false));
    std::printf("ok: Programmer Colors needs BOTH the switch and programmer ownership\n");
  }


  std::printf("all dmx sheet tests passed\n");
  return 0;
}

// DMX Sheet display options (A5).
//
// Each documented switch is a rule about what a cell SHOWS, so each is asserted here rather than only
// drawn. The four Show Additional variants, both readout address forms, and Show Only Selected.
#include "gma2port/dmx_sheet.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/programmer.hpp"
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


  // Actual metadata, fixture/attribute ownership, and selected namespace. No
  // invented public ID for a native dense fixture key or anonymous layout.
  {
    PatchTable patch;
    PatchEntry wash{77, 2, 1, 5, "Wash"};
    wash.fixture_id = 667;
    wash.channel_id = 91;
    assert(patch.set(wash));
    patch.set_type(77, "WASH");
    patch.set_channel_attribute(77, 0, "GOBO1");
    patch.set_channel_attribute(77, 2, "DIMMER"); // explicit map moves intensity
    assert(patch.set(PatchEntry{5, 1, 10, 8}));
    patch.set_type(5, "SPOT");
    assert(patch.set(PatchEntry{9, 1, 30, 4}));
    patch.set_type(9, "RGBW");
    assert(patch.set(PatchEntry{99, 1, 40, 4}));
    Programmer p;
    auto run = [&](const char* command) { assert(p.apply(parse_command(command)).ok); };
    run("Fixture 77 At 80");
    auto meta = dmx_cell_metadata(patch, &p, 2, 3);
    assert(meta.fixture_id == 667 && meta.channel_id == 91 && meta.fixture_name == "Wash");
    assert(meta.attribute == "DIMMER" && meta.programmer_owns);
    assert(dmx_cell_text(DmxAdditional::Ids, 2, 3, 204, meta, false) == "667:91 Wash");
    assert(dmx_cell_text(DmxAdditional::Attributes, 2, 3, 204, meta, false) == "DIMMER");
    assert(dmx_cell_metadata(patch, &p, 2, 1).attribute == "GOBO1");
    assert(!dmx_cell_metadata(patch, &p, 2, 1).programmer_owns);
    assert(dmx_cell_metadata(patch, &p, 2, 2).attribute == "red");
    assert(!dmx_cell_metadata(patch, &p, 2, 2).programmer_owns);
    run("Fixture 77 At Red 40");
    assert(dmx_cell_metadata(patch, &p, 2, 2).programmer_owns);
    assert(dmx_universe_has_selection(patch, p, 2));
    assert(!dmx_universe_has_selection(patch, p, 1));
    run("Channel 1 At 50");
    assert(dmx_cell_metadata(patch, &p, 1, 1).programmer_owns);
    assert(!dmx_cell_metadata(patch, &p, 2, 1).programmer_owns);
    assert(dmx_universe_has_selection(patch, p, 1));
    assert(!dmx_universe_has_selection(patch, p, 2));
    run("Fixture 5 At Pan 30");
    assert(dmx_cell_metadata(patch, &p, 1, 11).attribute == "pan");
    assert(dmx_cell_metadata(patch, &p, 1, 12).attribute == "pan fine");
    assert(dmx_cell_metadata(patch, &p, 1, 11).programmer_owns);
    assert(dmx_cell_metadata(patch, &p, 1, 12).programmer_owns);
    assert(!dmx_cell_metadata(patch, &p, 1, 10).programmer_owns);
    run("Fixture 9 At 40");
    assert(dmx_cell_metadata(patch, &p, 1, 30).programmer_owns);
    assert(dmx_cell_metadata(patch, &p, 1, 33).programmer_owns);
    run("Fixture 99 At 40");
    meta = dmx_cell_metadata(patch, &p, 1, 40);
    assert(meta.attribute.empty() && !meta.programmer_owns);
    assert(dmx_cell_text(DmxAdditional::Ids, 1, 40, 0, meta, false) == "1.40");
    assert(dmx_cell_text(DmxAdditional::Attributes, 1, 40, 0, meta, false) == "1.40");
    PatchTable no_patch;
    run("Fixture 6 At 20");
    assert(dmx_cell_metadata(no_patch, &p, 1, 6).programmer_owns);
    assert(!dmx_cell_metadata(no_patch, &p, 2, 6).programmer_owns);
    assert(dmx_universe_has_selection(no_patch, p, 1));
    assert(!dmx_universe_has_selection(no_patch, p, 2));
    std::printf("ok: actual patch metadata, per-address ownership and selection namespace\n");
  }

  // Sparse imported fine slots may come before coarse, not after them. Both
  // bytes of a physical intensity share programmer ownership.
  {
    FixtureProfile imported;
    imported.name = "XML:TEST|SPARSE|1";
    imported.imported = true;
    imported.slots = {{"dim",3,true,0},{"pan",5,true,1},{"colorrgb1",6}};
    assert(register_fixture_profiles({imported}).ok);
    PatchTable patch;
    assert(patch.set(PatchEntry{1,1,100,8}));
    patch.set_type(1, imported.name);
    Programmer pr;
    assert(pr.apply(parse_command("Fixture 1 At 40"), &patch).ok);
    assert(pr.apply(parse_command("Fixture 1 At Pan 20"), &patch).ok);
    const auto frame = percent_to_dmx_patched(pr.raw_values(), patch, 1, pr.attributes());
    const std::string expected[] = {"dim fine", "pan fine", "", "dim", "", "pan", "colorrgb1", ""};
    for (int i = 0; i < 8; ++i) {
      const auto meta = dmx_cell_metadata(patch, &pr, 1, 100+i);
      assert(meta.attribute == expected[i]);
      assert(meta.attribute == patched_channel_attribute(patch, *patch.find(1), i));
      assert(meta.programmer_owns == (i==0 || i==1 || i==3 || i==5));
    }
    assert(frame[99] == 102 && frame[102] == 102); // 40% is 0x6666
    assert(frame[100] == 51 && frame[104] == 51); // 20% is 0x3333
    assert(frame[101] == 0 && frame[103] == 0 && frame[105] == 0 && frame[106] == 0);
    std::puts("ok: imported sparse fine and dimmer metadata match exact output bytes and ownership");
  }
  {
    FixtureProfile imported;
    imported.name = "XML:TEST|ULTRA|1";
    imported.imported = true;
    imported.slots = {{"dim",3,true,0},{"pan",5,true,1}};
    imported.slots[0].ultra_offset = 7;
    imported.slots[1].ultra_offset = 2;
    imported.slots[1].default_dmx = 0x123456;
    assert(imported.footprint() == 8 && register_fixture_profiles({imported}).ok);
    auto conflict = imported; conflict.slots[1].ultra_offset = 4;
    assert(!register_fixture_profiles({conflict}).ok); // ID layout conflict
    conflict.name += "BAD"; conflict.slots[1].ultra_offset = 7;
    assert(!register_fixture_profiles({conflict}).ok); // shared byte
    conflict.slots[1].ultra_offset = 4; conflict.slots[1].fine_offset = -1;
    assert(!register_fixture_profiles({conflict}).ok); // 24 bit must explicitly declare fine
    PatchTable patch;
    assert(patch.set(PatchEntry{1,1,100,8}));
    patch.set_type(1, imported.name);
    auto frame = percent_to_dmx_patched({}, patch, 1, {});
    assert(frame[104] == 0x12 && frame[100] == 0x34 && frame[101] == 0x56);
    Programmer pr;
    assert(pr.apply(parse_command("Fixture 1 At 50"), &patch).ok);
    assert(pr.apply(parse_command("Fixture 1 At Pan 30"), &patch).ok);
    frame = percent_to_dmx_patched(pr.raw_values(), patch, 1, pr.attributes());
    const std::string expected[] = {"dim fine", "pan fine", "pan ultra", "dim", "", "pan", "", "dim ultra"};
    for (int i = 0; i < 8; ++i) {
      const auto meta = dmx_cell_metadata(patch, &pr, 1, 100+i);
      assert(meta.attribute == expected[i]);
      assert(meta.attribute == patched_channel_attribute(patch, *patch.find(1), i));
      assert(meta.programmer_owns == (i!=4 && i!=6));
    }
    assert(frame[102] == 0x80 && frame[99] == 0 && frame[106] == 0); // 50% = 0x800000
    assert(frame[104] == 0x4c && frame[100] == 0xcc && frame[101] == 0xcd); // 30% = 0x4ccccd
    assert(frame[103] == 0 && frame[105] == 0);
    std::puts("ok: 24-bit explicit sparse offsets, default/At bytes, labels and ownership");
  }
  std::printf("all dmx sheet tests passed\n");
  return 0;
}

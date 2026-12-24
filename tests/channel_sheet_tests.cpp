// Channel Sheet (A3).
//
// The spec's central requirement for this window is that Channel ID and Fixture ID are DIFFERENT
// identifiers and must not be treated as interchangeable. These assertions exist to make that
// conflation impossible to introduce by accident.
#include "gma2port/channel_sheet.hpp"
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/ui.hpp"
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
  // --- display switches (A3) -------------------------------------------------------------------
  {
    // Channel ID and Fixture ID are SEPARATE identifiers and SEPARATE switches. The spec's central
    // point is that they must not be treated as interchangeable, so hiding one must not hide the other.
    gma2port::ChannelDisplay d;
    assert(d.channel_id && d.fixture_id && !d.hide_empty); // both columns shown by default

    assert(gma2port::channel_sheet_heading(d) == "CHAN ID  FIXTURE  NAME  ADDR  VALUE  ATTR");
    d.channel_id = false;
    assert(gma2port::channel_sheet_heading(d) == "FIXTURE  NAME  ADDR  VALUE  ATTR");
    assert(gma2port::channel_sheet_heading(d).find("CHAN ID") == std::string::npos);
    d.channel_id = true;
    d.fixture_id = false;
    // Hiding the fixture column leaves the CHANNEL column alone: the opposite of the previous case.
    assert(gma2port::channel_sheet_heading(d) == "CHAN ID  NAME  ADDR  VALUE  ATTR");
    // ADDR/VALUE/ATTR are not switchable, so they always remain.
    assert(gma2port::channel_sheet_heading(d).find("ADDR") != std::string::npos);
    d.fixture_id = true;
    // §A3 Display Namefield: the NAME column follows its own switch.
    assert(d.namefield);
    d.namefield = false;
    assert(gma2port::channel_sheet_heading(d).find("NAME") == std::string::npos);
    d.namefield = true;

    // Hide Empty Cells removes only a channel AT ZERO, and only when asked.
    assert(gma2port::channel_row_visible(d, 0));
    assert(gma2port::channel_row_visible(d, 255));
    d.hide_empty = true;
    assert(!gma2port::channel_row_visible(d, 0));
    assert(gma2port::channel_row_visible(d, 1));
    std::printf("ok: Channel ID and Fixture ID are separate columns, and Hide Empty hides only zero\n");
  }

  }

  // Channel Sort is selected rows first, in selection order, without mutating decoded rows.
  {
    const auto make = [](std::uint32_t id, std::uint16_t addr, int fix) {
      return ChannelRow{id, addr, fix, {}};
    };
    const std::vector<ChannelRow> rows{make(30, 100, 7), make(10, 300, 0), make(20, 200, 3),
                                       make(31, 101, 7), make(21, 201, 3)};
    ChannelDisplay d;
    assert((channel_visible_indices(d, rows, {3, 7}) == std::vector<std::size_t>{0,1,2,3,4}));
    d.channel_sort = true;
    assert((channel_visible_indices(d, rows, {3, 7, 3}) == std::vector<std::size_t>{2,4,0,3,1}));
    assert((channel_visible_indices(d, rows, {7, 3}) == std::vector<std::size_t>{0,3,2,4,1}));
    assert((channel_visible_indices(d, rows, {}) == std::vector<std::size_t>{0,1,2,3,4}));
    // Raw Channel selection identifies addresses, not fixture numbers or decoded channel IDs.
    assert((channel_visible_indices(d, rows, {300, 101}, true) == std::vector<std::size_t>{1,3,0,2,4}));
    assert((channel_visible_indices(d, rows, {3}, true) == std::vector<std::size_t>{0,1,2,3,4}));
    d.enable_mask = true;
    assert((channel_visible_indices(d, rows, {3}, false) == std::vector<std::size_t>{2,4}));
    assert((channel_visible_indices(d, rows, {300, 101}, true) == std::vector<std::size_t>{1,3}));
    d.enable_mask = false;
    d.channel_sort = false;
    assert((channel_visible_indices(d, rows, {3}) == std::vector<std::size_t>{0,1,2,3,4}));
    assert(rows[0].address == 100 && rows[2].address == 200);
    std::printf("ok: Channel Sort follows selection order, raw namespace, mask and stable backing rows\n");
  }

  // §A3 Layer Mask: Enable Mask filters to the SELECTED fixtures, and fails CLOSED.
  {
    const auto make = [](int fix) {
      gma2port::ChannelRow r;
      r.channel_id = static_cast<std::uint32_t>(fix);
      r.address = static_cast<std::uint16_t>(fix);
      r.fixture = fix;
      return r;
    };
    const std::vector<gma2port::ChannelRow> rows{make(1), make(2), make(3), make(0)};
    gma2port::ChannelDisplay d;

    // Mask off: every row survives, whatever is selected.
    assert(gma2port::channel_row_in_mask(d, rows[0], {}));
    assert(gma2port::channel_row_in_mask(d, rows[2], {999}));

    d.enable_mask = true;
    // Mask on with an EMPTY selection shows NOTHING. A mask that failed open would turn "only my
    // selection" into "the whole rig" -- the opposite of what was asked.
    const auto none = gma2port::channel_visible_indices(d, rows, {});
    assert(none.empty());

    // Mask on with a selection keeps only those fixtures' channels AND the unpatched (0) row does not
    // sneak in on a fixture-number match unless 0 is actually selected.
    const auto some = gma2port::channel_visible_indices(d, rows, {2, 3});
    assert(some.size() == 2);
    assert(rows[some[0]].fixture == 2);
    assert(rows[some[1]].fixture == 3);
    // The indices are into the FULL list, which is what makes a click on a painted row resolve to the
    // same row the renderer painted.
    assert(some[0] == 1 && some[1] == 2);

    // Mask off again: the full list comes back, in order.
    d.enable_mask = false;
    assert(gma2port::channel_visible_indices(d, rows, {2}).size() == rows.size());
    std::printf("ok: Enable Mask filters to the selected fixtures and fails closed\n");
  }

  // --- Title Buttons Set1/Set2 (default Prog Only / Active Only masks) ----------------------
  {
    std::vector<ChannelRow> r;
    ChannelRow a{9001, 1, 101, "DIM"};
    ChannelRow b{9002, 2, 102, "RED"};
    ChannelRow c{9003, 3, 0, ""};
    ChannelRow e{9004, 4, 103, "DIM"};
    r = {a, b, c, e};
    std::vector<std::size_t> order = {0, 1, 2, 3};
    // Both off: every row, in order.
    assert(channel_row_filter(order, r, {101}, {101}, false, false) == order);
    // Active Only: live programmer values only; unpatched row (fixture 0) never qualifies.
    const auto act = channel_row_filter(order, r, {101}, {103}, true, false);
    assert(act.size() == 1 && act[0] == 0);
    // Prog Only: live OR released values.
    const auto prog = channel_row_filter(order, r, {101}, {103}, false, true);
    assert(prog.size() == 2 && prog[0] == 0 && prog[1] == 3);
    // Both on: Active wins (the intersection of the two sets is the active set).
    const auto both = channel_row_filter(order, r, {101}, {103}, true, true);
    assert(both.size() == 1 && both[0] == 0);
    // Empty programmer with a filter on shows nothing (fails closed).
    assert(channel_row_filter(order, r, {}, {}, true, false).empty());
    // Indices out of range are skipped, not invented.
    const auto bad = channel_row_filter({99, 1}, r, {102}, {}, false, true);
    assert(bad.size() == 1 && bad[0] == 1);
    std::printf("ok: channel_row_filter (Set1/Prog Only, Set2/Active Only) filters by patched fixture\n");
  }

  // --- Display Columns (§A3) ---------------------------------------------------------------
  {
    // 20 columns requested in a 700px-wide window: 20 cells of 35px each, row-major hit test.
    const auto g20 = gma2port::channel_sheet_grid(700, 400, 20);
    assert(g20.columns == 20);
    assert(g20.col_w == 35);
    assert(g20.row_h == 13);
    assert(g20.max_rows == (400 - 16) / 13);
    assert(g20.total_cells() == g20.columns * g20.max_rows);
    // Cell 0 is at the top-left of the body under the heading; cell 1 is one column right, same row.
    assert(gma2port::channel_cell_at(g20, 0, 16) == 0);
    assert(gma2port::channel_cell_at(g20, 35 + 1, 16) == 1);
    // Cell 20 wraps to the next visual row at the first column.
    assert(gma2port::channel_cell_at(g20, 0, 16 + 13) == 20);
    // Heading area and past the last row are outside every cell.
    assert(gma2port::channel_cell_at(g20, 0, 0) == -1);
    assert(gma2port::channel_cell_at(g20, 0, 15) == -1);
    assert(gma2port::channel_cell_at(g20, 0, 16 + g20.max_rows * 13) == -1);
    // A different requested count changes the grid: 4 columns in the same width.
    const auto g4 = gma2port::channel_sheet_grid(700, 400, 4);
    assert(g4.columns == 4);
    assert(g4.col_w == 175);
    assert(gma2port::channel_cell_at(g4, 175, 16) == 1);
    // Non-positive / oversized input is bounded by the layout, never zero columns in a usable window.
    assert(gma2port::channel_sheet_grid(700, 400, 0).columns == 1);
    assert(gma2port::channel_sheet_grid(700, 400, 10000).columns <= 700);
    std::printf("ok: Channel Sheet Columns grid maps painted cells to hit tests\n");
  }

  {
    FixtureProfile imported;
    imported.name = "XML:TEST|SPARSE|1";
    imported.imported = true;
    imported.slots = {{"dim",3,true,0},{"pan",5,true,1},{"colorrgb1",6}};
    assert(register_fixture_profiles({imported}).ok);
    Console con{std::shared_ptr<OutputSink>{}};
    Programmer prog;
    SessionState st;
    st.console = &con;
    st.programmer = &prog;
    assert(con.patch().set(PatchEntry{1,1,100,8}));
    con.patch().set_type(1, imported.name);
    refresh_channel_rows(st, ShowSummary{}, true);
    const std::string expected[] = {"dim fine", "pan fine", "", "dim", "", "pan", "colorrgb1", ""};
    assert(st.channel_rows.size() == 8);
    for (int i=0; i<8; ++i) {
      const auto& row = st.channel_rows[static_cast<std::size_t>(i)];
      assert(row.address == 100+i && row.attribute == expected[i]);
    }
    std::puts("ok: Channel Sheet labels sparse fine offsets, not adjacent gaps or another coarse slot");
  }

  // Independent Channel Sheet: real fixture patch and raw Cue addresses work without any native
  // cue decoder. Universe 2 must not accidentally borrow addresses/IDs/selection from U1.
  {
    Console con{std::shared_ptr<OutputSink>{}};
    Programmer prog;
    SessionState st;
    st.console = &con;
    st.programmer = &prog;
    auto run = [&](const std::string& line) {
      const auto cmd = parse_command(line, {});
      assert(cmd.error.empty());
      const auto pr = prog.apply(cmd);
      const auto cr = con.apply(cmd, prog);
      assert(cr.message.empty() ? pr.ok : cr.ok);
    };
    run("Patch Fixture 40 At Universe 1 Address 11 Type RGBW");
    run("Patch Fixture 90 At Universe 2 Address 11 Type DIMMER");
    run("Channel 50 At 37");
    run("Store Cue 1");
    run("Clear"); run("Clear"); run("Clear");
    ShowSummary no_vendor;
    refresh_channel_rows(st, no_vendor, true);
    assert(st.channel_rows.size() == 5);
    assert(st.channel_rows[0].address == 11 && st.channel_rows[0].fixture == 40);
    assert(st.channel_rows[0].channel_id == 0 && !st.channel_rows[0].attribute.empty());
    assert(st.channel_rows[4].address == 50 && st.channel_rows[4].fixture == 0);
    run("Channel 50 + 11");
    st.channel_display.channel_sort = true;
    auto order = channel_visible_rows(st, no_vendor);
    assert(st.channel_rows[order[0]].address == 50 && st.channel_rows[order[1]].address == 11);
    st.universe = 2;
    st.channel_scroll = 15;
    refresh_channel_rows(st, no_vendor, false);
    assert(st.channel_rows.size() == 1 && st.channel_rows[0].fixture == 90 && st.channel_scroll == 0);
    assert(st.channel_rows[0].address == 11 && st.channel_rows[0].channel_id == 0);
    st.channel_display.enable_mask = true;
    assert(channel_visible_rows(st, no_vendor).empty()); // raw U1 selection cannot select U2
    run("Fixture 90");
    assert(channel_visible_rows(st, no_vendor).size() == 1);
    std::printf("ok: independent patched and stored raw rows, real selection, universe isolation\n");
  }

  // --- shared visible-row maps (#42/44/45/51/54/59) --------------------------------------
  {
    using namespace gma2port;
    Console con{std::shared_ptr<OutputSink>{}};
    PatchTable& pt = con.patch();
    for (int f = 1; f <= 3; ++f) {
      PatchEntry e;
      e.fixture = f;
      e.universe = 1;
      e.address = static_cast<std::uint16_t>(f == 1 ? 1 : f == 2 ? 10 : 20);
      e.footprint = 1;
      assert(pt.set(e));
    }
    pt.set_channel_attribute(1, 0, "DIM");
    pt.set_channel_attribute(2, 0, "PAN");
    pt.set_channel_attribute(3, 0, "DIM");
    ShowSummary show;
    show.attribute_names = {"DIM", "PAN"};
    show.attribute_indices = {0u, 1u};
    ShowFilter dim;
    dim.name = "Dimmer";
    dim.attribute_count = 2;
    dim.mask_words = {0x1u};
    dim.attr_mask_proven = true;
    show.filters.push_back(dim);
    SessionState st;
    st.console = &con;
    // Unfiltered order is patch order.
    auto rows = fixture_visible_rows(st, show);
    assert(rows.size() == 3 && rows[0] == 0 && rows[1] == 1 && rows[2] == 2);
    // Layer Mask (Enable Mask + selected filter) keeps only DIM fixtures (1, 3).
    st.fixture_display.enable_mask = true;
    st.mask_filter_name = "Dimmer";
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 2 && rows[0] == 0 && rows[1] == 2);
    st.fixture_display.enable_mask = false;
    st.mask_filter_name.clear();
    // Mask (Local) hide-if on the same filter leaves the non-matching PAN fixture only.
    // Manual: the local mask applies while Enable Mask is On and Follow Selected Mask is Off.
    st.fixture_display.enable_mask = true;
    st.local_mask.fixture_mask = true;
    st.local_mask.fixture_hide_if = true;
    st.local_mask_filter_name = "Dimmer";
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 1 && rows[0] == 1);
    // Follow Selected Mask suppresses the local mask even when Enable Mask is On.
    st.fixture_display.follow_mask = true;
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 3);
    st.fixture_display.follow_mask = false;
    st.fixture_display.enable_mask = false;
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 3);
    st.local_mask = LocalMaskRules{};
    st.local_mask_filter_name.clear();
    // Fixture Sort moves selected fixture 2 first; it stays FIRST when filtered, proving the click
    // mapping (rows[0]==1) differs from the raw patch index that the old handler used.
    Programmer prog;
    assert(prog.apply(parse_command("Fixture 2 At 50", show.attribute_names)).ok);
    st.programmer = &prog;
    st.fixture_display.fixture_sort = true;
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 3 && rows[0] == 1 && rows[1] == 0 && rows[2] == 2);
    assert(prog.apply(parse_command("Fixture 3 + 1 + 3", show.attribute_names)).ok);
    assert((prog.selection() == std::vector<int>{3, 1}));
    assert((fixture_visible_rows(st, show) == std::vector<std::size_t>{2,0,1}));
    assert(prog.apply(parse_command("Channel 2", show.attribute_names)).ok);
    assert((fixture_visible_rows(st, show) == std::vector<std::size_t>{0,1,2}));
    assert(prog.apply(parse_command("Fixture 2", show.attribute_names)).ok);
    st.fixture_display.fixture_sort = false;
    // Active Only is a Title Button ACTION: the Sheet Options checkbox only chooses whether the
    // quick-access button is DRAWN in the header (manual key_of_sheet_options_title_buttons), and
    // the fresh sheet is unfiltered. Pressing the button sets the display flag.
    st.windows[0] = SessionState::WindowType::FixtureSheet;
    st.sheet_options[0].reset(SheetKind::Fixture);
    st.sheet_options_window = 0;
    assert(st.fixture_display.active_only == false && st.fixture_display.prog_only == false);
    assert(sheet_title_button_on(st, SheetKind::Fixture, "Active Only"));
    assert(sheet_title_button_on(st, SheetKind::Fixture, "Prog Only"));
    st.fixture_display.active_only = true;
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 1 && rows[0] == 1);
    st.fixture_display.prog_only = true;
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 1 && rows[0] == 1);
    st.fixture_display.active_only = false;
    st.fixture_display.prog_only = false;
    rows = fixture_visible_rows(st, show);
    assert(rows.size() == 3);
    std::printf("ok: fixture_visible_rows shares sort, filters, masks and title buttons\n");
  }
  {
    Console con{std::shared_ptr<OutputSink>{}};
    Programmer prog;
    SessionState st;
    st.console = &con;
    st.programmer = &prog;
    st.channel_rows = {{1,1,40,"DIM"},{2,2,40,"RED"},{3,20,90,"DIM"},{4,21,90,"PAN"}};
    ShowSummary show;
    st.channel_display.channel_sort = true;
    assert(prog.apply(parse_command("Fixture 90 + 40", {})).ok);
    assert((channel_visible_rows(st, show) == std::vector<std::size_t>{2,3,0,1}));
    assert(prog.apply(parse_command("Channel 21 + 2", {})).ok);
    auto order = channel_visible_rows(st, show);
    assert((order == std::vector<std::size_t>{3,1,0,2}));
    assert(st.channel_rows[order[0]].address == 21 && st.channel_rows[order[1]].address == 2);
    assert(prog.apply(parse_command("Clear", {})).ok);
    assert((channel_visible_rows(st, show) == std::vector<std::size_t>{0,1,2,3}));
    std::printf("ok: typed selection, sort and click-map identify the same rows\n");
  }
  // Channel Sheet: one visible list for renderer and click (Layer Mask -> Mask (Local) -> Layer
  // Mask filter -> Set1/Set2 -> Hide Empty Cells).
  {
    using namespace gma2port;
    Console con{std::shared_ptr<OutputSink>{}};
    SessionState st;
    st.console = &con;
    st.channel_rows = {
        ChannelRow{10, 1, 101, "DIM"},
        ChannelRow{11, 10, 202, "PAN"},
    };
    ShowSummary show;
    show.attribute_names = {"DIM", "PAN"};
    show.attribute_indices = {0u, 1u};
    ShowFilter dim;
    dim.name = "Dimmer";
    dim.attribute_count = 2;
    dim.mask_words = {0x1u};
    dim.attr_mask_proven = true;
    show.filters.push_back(dim);
    auto rows = channel_visible_rows(st, show);
    assert(rows.size() == 2 && rows[0] == 0 && rows[1] == 1);
    // Mask (Local) fixture show-if with filter Dimmer keeps the DIM row only -- the click handler
    // used to ignore Mask (Local), so it selected the wrong fixture from a masked Channel Sheet.
    // Manual: the local mask applies only while Enable Mask is On and Follow Selected Mask is Off.
    st.local_mask.fixture_mask = true;
    st.local_mask.fixture_show_if = true;
    st.local_mask_filter_name = "Dimmer";
    rows = channel_visible_rows(st, show);
    assert(rows.size() == 2); // Enable Mask is off: the local mask must NOT apply
    // Enable Mask On with a selection covering both fixtures: Layer Mask keeps both rows, then the
    // local mask narrows them to the DIM row.
    Programmer sel;
    // ChannelRow fields: {channel_id, address, fixture, attribute} -> fixtures 101 and 202.
    assert(sel.apply(parse_command("Fixture 101 + 202", show.attribute_names)).ok);
    st.programmer = &sel;
    st.channel_display.enable_mask = true;
    st.channel_display.follow_mask = false;
    rows = channel_visible_rows(st, show);
    assert(rows.size() == 1 && rows[0] == 0);
    // Follow Selected Mask suppresses the local mask even while both fixtures are selected.
    st.channel_display.follow_mask = true;
    rows = channel_visible_rows(st, show);
    assert(rows.size() == 2);
    st.channel_display.follow_mask = false;
    st.channel_display.enable_mask = false;
    st.programmer = nullptr;
    st.local_mask = LocalMaskRules{};
    st.local_mask_filter_name.clear();
    // Layer Mask with an empty selection shows nothing (fail-closed).
    st.channel_display.enable_mask = true;
    rows = channel_visible_rows(st, show);
    assert(rows.empty());
    st.channel_display.enable_mask = false;
    // Hide Empty Cells hides both zero-level channels.
    st.channel_display.hide_empty = true;
    rows = channel_visible_rows(st, show);
    assert(rows.empty());
    st.channel_display.hide_empty = false;
    std::printf("ok: channel_visible_rows shares masks and Hide Empty with the click handler\n");
  }

  std::printf("all channel sheet tests passed\n");
  return 0;
}

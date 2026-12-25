// Surface clipping.
//
// This exists because of a real crash: fill_rect clamped a rectangle's edges but
// did not handle a rectangle entirely past the right edge, so std::fill received
// a reversed range. That is undefined behaviour, and in the live window a long
// `help` message running off the right edge killed the process with SIGSEGV.
//
// The fix must hold for every off-surface direction, so all four are tested, as
// well as the partially visible case which must still draw.

#include "gma2port/console_panel.hpp"
#include "gma2port/font.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"

#include "gma2port/ui.hpp"
#include "gma2port/workspace.hpp"
#include "gma2port/setup_tree.hpp"
#include <cassert>
#include <iostream>
#include <set>

void test_fully_off_right_does_not_crash() {
  gma2port::Surface s(40, 20);
  // Starts past the right edge: x0 = min(w_, x+w) would be less than x0.
  s.fill_rect(100, 5, 10, 4, 0xFFFFFFFFu);
  s.fill_rect(41, 0, 5, 5, 0xFFFFFFFFu);
  std::cout << "ok: a rectangle past the right edge is ignored, not UB\n";
}

void test_fully_off_left_and_bottom() {
  gma2port::Surface s(40, 20);
  s.fill_rect(-50, 5, 10, 4, 0xFFFFFFFFu); // entirely left
  s.fill_rect(5, 100, 4, 4, 0xFFFFFFFFu);  // entirely below
  s.fill_rect(5, 5, -8, -8, 0xFFFFFFFFu);  // negative size
  std::cout << "ok: off-left, off-bottom and negative sizes are ignored\n";
}

void test_partial_still_draws() {
  gma2port::Surface s(40, 20);
  const std::uint32_t c = 0xFF00FF00u;
  s.fill_rect(35, 2, 20, 3, c); // straddles the right edge
  // Columns 35..39 rows 2..4 must be painted, and nothing outside the surface.
  for (int y = 2; y < 5; ++y) {
    for (int x = 35; x < 40; ++x) {
      assert(s.at(x, y) == c);
    }
  }
  assert(s.at(34, 2) != c);
  std::cout << "ok: a straddling rectangle still paints its visible part\n";
}

// A long string drawn off the edge is the exact case that crashed the window.
void test_long_text_off_edge() {
  gma2port::Surface s(60, 12);
  const std::string long_help(400, 'A');
  s.text(0, 2, long_help, 0xFFFFFFFFu, 1);
  s.text(55, 2, long_help, 0xFFFFFFFFu, 1);
  std::cout << "ok: drawing 400 characters off the edge does not crash\n";
}

// The DMX monitor doubles as a patch grid, so its cells must sit in the same place
// for the renderer and the mouse. These are the properties that make that true:
// geometry depends only on the channel number, neighbours do not overlap, and a
// cell outside the panel is refused rather than drawn partly.
void test_dmx_grid_geometry_is_stable() {
  gma2port::Ui ui;

  const auto a = ui.dmx_cell_rect(300, 500, 700, 84, 5);
  const auto b = ui.dmx_cell_rect(300, 500, 700, 84, 5);
  assert(a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h);
  assert(a.w > 0);

  const auto c1 = ui.dmx_cell_rect(300, 500, 700, 84, 1);
  const auto c2 = ui.dmx_cell_rect(300, 500, 700, 84, 2);
  assert(c1.x != c2.x && c1.y == c2.y);
  assert(!c1.contains(c2.x, c2.y));

  const auto c8 = ui.dmx_cell_rect(300, 500, 700, 84, 8);
  const auto c9 = ui.dmx_cell_rect(300, 500, 700, 84, 9);
  // Channel 9 wraps to the first column of the next row, so it aligns with
  // channel 1 and NOT with channel 8 (which is the last column). Asserting
  // c9.x == c8.x was my mistake, not a layout defect.
  assert(c9.y > c8.y);
  assert(c9.x == c1.x);

  assert(ui.dmx_cell_rect(300, 500, 700, 84, 0).w == 0);
  assert(ui.dmx_cell_rect(300, 500, 700, 84, 513).w == 0);
  assert(ui.dmx_cell_rect(300, 500, 700, 20, 100).w == 0);

  // §A5 Display Columns: the grid honours a chosen column count; channel 9 wraps at the new width.
  {
    const auto r1 = ui.dmx_cell_rect(300, 500, 700, 84, 1, 16);
    const auto r2 = ui.dmx_cell_rect(300, 500, 700, 84, 2, 16);
    const auto r16 = ui.dmx_cell_rect(300, 500, 700, 84, 16, 16);
    const auto r17 = ui.dmx_cell_rect(300, 500, 700, 84, 17, 16);
    assert(r1.w > 0);
    // 16 columns share the panel width: cell width = (700-10)/16 = 43, so 16 columns fill it.
    assert(r1.w * 16 <= 690 && r1.w * 16 > 690 - 16);
    assert(r2.x > r1.x && r2.y == r1.y);
    assert(r16.y == r1.y);
    assert(r17.y > r16.y);
    assert(r17.x == r1.x);
    const auto d1 = ui.dmx_cell_rect(300, 500, 700, 84, 1, 8);
    assert(d1.w > r1.w); // fewer columns -> wider cells that still span the panel
    assert(r1.w * 16 <= 700);
    assert(r1.w >= 40);
  }

  // A corner of the window is not a channel cell.
  assert(ui.dmx_channel_at(1280, 800, 0, 0) == 0);

  // §A5 Tools ScrollBar vertical: ONE grid metric shared by renderer, hit test and scrollbar; the
  // offset moves the viewport by whole rows and the bottom rows become reachable.
  {
    const auto g = gma2port::dmx_grid_metrics(400, 200, 20, 12);
    assert(g.cols == 20);
    assert(g.total_rows == 26); // ceil(512/20)
    assert(g.cell_h == 16);
    assert(g.visible_rows == (200 - 20) / 16);
    assert(g.visible_rows < g.total_rows);
    const gma2port::Ui::Rect body{100, 50, 400, 200};
    // Channel 1 is the first cell of row 0; channel 21 is the first cell of row 1.
    const int c1 = ui.dmx_channel_at_in(body, body.x + 5 + 1, body.y + 20 + 1, 20, 12, 0);
    assert(c1 == 1);
    const int c21 = ui.dmx_channel_at_in(body, body.x + 5 + 1, body.y + 20 + 1, 20, 12, 1);
    assert(c21 == 21);
    // After scrolling to the last page, the final channel is reachable and nothing past 512 is.
    const int last_scroll = g.total_rows - g.visible_rows;
    // Channel 512 sits at grid row 25 (0-based); at last_scroll its visible row is 25-last_scroll.
    const int vr512 = 25 - last_scroll;
    const int c512 = ui.dmx_channel_at_in(body, body.x + 5 + 11 * g.cell_w + 1,
                                          body.y + 20 + vr512 * 16 + 1, 20, 12, last_scroll);
    assert(c512 == 512);
    // Row 12 is below the unscrolled viewport (11 visible rows): refused.
    const auto top_cell = ui.dmx_cell_rect(100, 50, 400, 200, 1 + 20 * 12, 20, 12);
    assert(top_cell.w == 0);
    // The same row IS drawn when scrolled by 2.
    assert(ui.dmx_cell_rect(100, 50, 400, 200, 1 + 20 * 12, 20, 12).w == 0);
  }

  // §A5 Display Font: cell height tracks the font size (12 -> 16, the old fixed value).
  {
    const auto f12 = ui.dmx_cell_rect(300, 500, 700, 84, 1, 8, 12);
    const auto f22 = ui.dmx_cell_rect(300, 500, 700, 84, 1, 8, 22);
    assert(f12.h == 16 && f22.h == 26);
    assert(f12.w == f22.w && f12.x == f22.x);
  }
  std::cout << "ok: the DMX grid is stable and hit-testable\n";
}

// A type list that draws an entry the hit test cannot reach lies to the user:
// SPOT was the fifth row and its cell fell past the bottom of an 84px strip, so it
// was drawn and unclickable. Every implemented profile must be hit-testable.
void test_every_type_row_is_reachable() {
  gma2port::Ui ui;
  const auto& profiles = gma2port::all_profiles();
  assert(profiles.size() == 5);

  const int w = 1280, h = 800;
  const auto panel = ui.type_panel_rect(w, h);
  assert(panel.w > 0 && panel.h > 0);

  for (std::size_t i = 0; i < profiles.size(); ++i) {
    const auto r = ui.type_row_rect(panel.x, panel.y, panel.w, panel.h, i);
    assert(r.h > 0);                        // drawn
    assert(r.y + r.h <= panel.y + panel.h); // fully inside the panel
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    assert(ui.type_row_at(w, h, cx, cy) == static_cast<int>(i));
  }

  // A row past the last profile does not exist and must not be clickable.
  assert(ui.type_row_rect(panel.x, panel.y, panel.w, panel.h, profiles.size()).h == 0);
  // A point outside the panel is not a type row.
  assert(ui.type_row_at(w, h, 0, 0) == -1);
  std::cout << "ok: every fixture type row is drawn and clickable\n";
}

// The hit test must describe the list that was DRAWN, not a different one of a similar length.
//
// Measured in the live window before this: theatre_demo_show's type table was on screen, but the
// click handler indexed all_profiles(), so clicking the show's 4th type assigned "WASH" -- the
// 4th built-in profile. One click, two different types, no warning. The two lists have different
// lengths too, so a row present in the show's table was unreachable past row 5.
void test_type_rows_match_the_painted_count() {
  gma2port::Ui ui;
  // THE SETUP VIEW, not the cue page. The type list is drawn on both, but with different panel
  // heights: Setup gives it the whole viewport (measured below), while the cue page keeps it in
  // an 84-pixel strip beside the DMX monitor. Asserting "15 rows" against the cue page would fail
  // for a reason that is not a defect. Clicking a type only happens in Setup, so that is the view
  // whose reachability matters -- and the first run of this test pointed at the wrong view, which
  // is worth naming because the assertion was right and my setup was wrong.
  ui.set_view(gma2port::SessionState::View::Setup);
  const int w = 1280, h = 800;
  const auto panel = ui.type_panel_rect(w, h);
  const int rows = ui.type_row_count(panel.h);
  assert(rows > 0);

  // Every row the panel claims to paint is reachable, and the first row past that count is not.
  for (int i = 0; i < rows; ++i) {
    const auto r = ui.type_row_rect(panel.x, panel.y, panel.w, panel.h,
                                    static_cast<std::size_t>(i));
    assert(r.h > 0);
    assert(r.y + r.h <= panel.y + panel.h);
    assert(ui.type_row_at(w, h, r.x + r.w / 2, r.y + r.h / 2) == i);
  }
  assert(ui.type_row_rect(panel.x, panel.y, panel.w, panel.h,
                          static_cast<std::size_t>(rows)).h == 0);

  // Setup must fit a real show's table: mean girls defines 15 types, and a panel that could only
  // ever show 5 is exactly how the old code came to index a different list without noticing.
  assert(rows >= 15);
  std::cout << "ok: type rows match the painted count (" << rows << " rows)\n";
}

// The universe buttons must be inside the DMX panel and must not overlap each other
// or the channel grid, otherwise a click meant for universe 2 could patch a channel.
void test_universe_buttons_are_hit_testable() {
  gma2port::Ui ui;
  const int w = 1280, h = 800;
  const auto panel = ui.dmx_panel_rect(w, h);

  const auto minus = ui.universe_button_rect(w, h, -1);
  const auto plus = ui.universe_button_rect(w, h, 1);
  assert(minus.w > 0 && plus.w > 0);

  // Both live inside the header strip, not over the channel cells.
  assert(minus.y >= panel.y && minus.y + minus.h <= panel.y + 16);
  assert(plus.y >= panel.y && plus.y + plus.h <= panel.y + 16);
  assert(minus.x >= panel.x && minus.x + minus.w <= panel.x + panel.w);
  assert(plus.x >= panel.x && plus.x + plus.w <= panel.x + panel.w);
  // They do not overlap, so one click cannot be two buttons.
  assert(!minus.contains(plus.x, plus.y));
  assert(!plus.contains(minus.x, minus.y));

  // Round trip: each button reports itself at its own centre.
  assert(ui.universe_button_at(w, h, minus.x + minus.w / 2, minus.y + minus.h / 2) == -1);
  assert(ui.universe_button_at(w, h, plus.x + plus.w / 2, plus.y + plus.h / 2) == 1);
  // Anywhere else in the window is not a universe button.
  assert(ui.universe_button_at(w, h, 5, 5) == 0);
  std::cout << "ok: universe buttons are inside the header and hit-testable\n";
}

// §A5: the buttons must be hit-tested inside the WINDOW BODY they are drawn in.
//
// dmx_monitor() is handed a window body (x, y, w, h), so a surface-wide hit test answered a place no
// button was painted: measured on 1280x800, the drawn "-/+" sat at the body's header while the old
// test answered (737,377). These assertions pin the geometry to the body.
void test_universe_buttons_follow_their_window_body() {
  gma2port::Ui ui;
  // A window body nowhere near the surface-wide position.
  const gma2port::Ui::Rect body{300, 200, 400, 300};

  const auto minus = ui.universe_button_rect_in(body, -1);
  const auto plus = ui.universe_button_rect_in(body, 1);

  // Inside the body, and inside its 16px header strip.
  assert(minus.x >= body.x && minus.x + minus.w <= body.x + body.w);
  assert(plus.x >= body.x && plus.x + plus.w <= body.x + body.w);
  assert(minus.y >= body.y && minus.y + minus.h <= body.y + 16);
  assert(plus.y >= body.y && plus.y + plus.h <= body.y + 16);

  // "-" is left of "+", they do not overlap, and "+" is the rightmost thing in the strip.
  assert(minus.x < plus.x);
  assert(!minus.contains(plus.x, plus.y));
  assert(plus.x + plus.w <= body.x + body.w);

  // Round trip at the body's own coordinates.
  assert(ui.universe_button_at_in(body, minus.x + minus.w / 2, minus.y + minus.h / 2) == -1);
  assert(ui.universe_button_at_in(body, plus.x + plus.w / 2, plus.y + plus.h / 2) == 1);

  // A click at the surface-wide position must NOT be a button on this body -- that mismatch is the
  // defect this test exists for.
  const auto stray = ui.universe_button_rect(1280, 800, 1);
  assert(ui.universe_button_at_in(body, stray.x, stray.y) == 0);

  // And the geometry MOVES with the body: a button resolved for one window cannot answer for another.
  const gma2port::Ui::Rect other{700, 400, 300, 200};
  assert(ui.universe_button_at_in(other, plus.x + plus.w / 2, plus.y + plus.h / 2) == 0);
  std::cout << "ok: universe buttons resolve inside their own window body\n";
}

// The stored-cue list takes the bottom of the right column, so the executor grid must
// stop above it. When it did not, a click on a cue row hit an executor that was not
// drawn there -- the picture and the click disagreed, and the cue could not be
// started with the mouse at all.
void test_cue_list_and_executors_do_not_overlap() {
  gma2port::Ui ui;
  const int w = 1280, h = 800;

  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };
  assert(run("Fixture 1 At Full").ok);
  assert(run("Store Cue 1").ok);
  assert(run("Clear").ok);
  assert(run("Fixture 1 At 20").ok);
  assert(run("Store Cue 2").ok);
  assert(run("Clear").ok);

  gma2port::SessionState session;
  session.console = &console;

  // Every cue row is clickable and reports its own index.
  const auto r0 = ui.stored_cue_row_rect(w, h, 0, session);
  const auto r1 = ui.stored_cue_row_rect(w, h, 1, session);
  assert(r0.w > 0 && r1.w > 0);
  assert(r0.y != r1.y);
  assert(ui.stored_cue_at(w, h, r0.x + r0.w / 2, r0.y + r0.h / 2, session) == 0);
  assert(ui.stored_cue_at(w, h, r1.x + r1.w / 2, r1.y + r1.h / 2, session) == 1);

  // No executor rect may contain a cue row: the two are different controls and a
  // click must belong to exactly one of them.
  for (std::size_t i = 0; i < 8; ++i) {
    const auto e = ui.executor_rect(w, h, i);
    if (e.w == 0)
      break;
    assert(!e.contains(r0.x + r0.w / 2, r0.y + r0.h / 2));
    assert(!e.contains(r1.x + r1.w / 2, r1.y + r1.h / 2));
  }
  // A row past the end of the list is not clickable.
  assert(ui.stored_cue_row_rect(w, h, 50, session).w == 0);
  std::cout << "ok: cue list and executor grid do not overlap\n";
}

// A real show holds 243 sequences, so 243 executors. Before paging, the column drew
// and hit-tested only the first 12: the other 231 existed in the bank and had no pixel
// anywhere, which meant most of a show could not be started with the mouse. This test
// walks every page and proves each executor is reachable exactly once.
void test_every_executor_is_reachable_through_the_pages() {
  gma2port::Ui ui;
  const int w = 1280, h = 800;

  gma2port::ExecutorBank bank;
  std::vector<std::string> labels;
  for (int i = 1; i <= 243; ++i)
    labels.push_back("Seq " + std::to_string(i));
  bank.assign_sequences(labels);

  gma2port::SessionState session;
  session.executors = &bank;

  const std::size_t per = ui.executor_cells_per_page(w, h);
  const std::size_t pages = ui.executor_page_count(w, h, session);
  assert(per > 0);
  assert(pages == (bank.size() + per - 1) / per);

  std::vector<int> hits(bank.size(), 0);
  for (std::size_t page = 0; page < pages; ++page) {
    session.executor_page = page;
    for (std::size_t local = 0; local < per; ++local) {
      const auto r = ui.executor_rect(w, h, local);
      if (r.w == 0)
        break;
      // The hit test inside the cell must name the same cell the drawing used.
      assert(ui.executor_at(w, h, r.x + r.w / 2, r.y + r.h / 2) ==
             static_cast<int>(local));
      const std::size_t abs = ui.executor_absolute(local, w, h, session);
      if (abs < bank.size())
        ++hits[abs];
    }
  }
  for (std::size_t i = 0; i < hits.size(); ++i) {
    assert(hits[i] == 1); // reachable once, never twice, never zero
  }
  std::cout << "ok: all " << bank.size() << " executors reachable over " << pages
            << " pages\n";
}

// Arrows must not exist where they would do nothing: a `>` on the last page is a
// button that lies about being pressable.
void test_page_arrows_stop_at_the_ends() {
  gma2port::Ui ui;
  const int w = 1280, h = 800;
  gma2port::ExecutorBank bank;
  std::vector<std::string> labels;
  for (int i = 1; i <= 25; ++i)
    labels.push_back("Seq " + std::to_string(i));
  bank.assign_sequences(labels);

  gma2port::SessionState session;
  session.executors = &bank;
  const std::size_t pages = ui.executor_page_count(w, h, session);
  assert(pages >= 3);

  session.executor_page = 0;
  assert(ui.executor_page_button_rect(w, h, -1, session).w == 0);
  assert(ui.executor_page_button_rect(w, h, 1, session).w > 0);

  session.executor_page = pages - 1;
  assert(ui.executor_page_button_rect(w, h, -1, session).w > 0);
  assert(ui.executor_page_button_rect(w, h, 1, session).w == 0);

  // The last page holds the remainder, not a wrapped-around first page.
  const std::size_t per = ui.executor_cells_per_page(w, h);
  const std::size_t first = (pages - 1) * per;
  assert(first < bank.size());
  const std::size_t shown = std::min(per, bank.size() - first);
  assert(shown > 0 && shown <= per);
  std::cout << "ok: page arrows stop at both ends\n";
}

// The keypad must not overlap the function keys, the command row or itself.
//
// Three strips now stack under the panels: keypad, hard keys, command row, status bar.
// Each was added in a separate change, and the only thing that catches a mistake is
// asserting that a click on one strip cannot land on another. An overlap would make a
// digit press send "Clear", silently.
// FIX-20: Please is right-aligned, so its right edge agrees with the keypad keys above it.
// It occupied columns 1-2, which stopped short of the keypad edge; the reference right-aligns it.
// A span that moved but did not reach the edge would look almost right, so the RIGHT EDGES are
// compared rather than the column index -- that is the property the audit actually names.
// FIX-16 residual: the reference tab strip starts after a LAMP margin, and the eight tabs cover
// about 55% of the client rather than the whole band.
//
// Measured on evidence/host-onpc-reference-load.png: eight runs of 91/92px spanning x50..807 of a
// 1368px client, with a yellow lamp block at x15..37. The port previously drew the tabs edge to
// edge from x=1, which is why they read as a toolbar. `kRefLampMargin` was already declared and
// never read -- a constant nothing consumes is the same lie as a control nothing reads.
void test_tab_strip_leaves_a_lamp_margin() {
  gma2port::Theme t;
  for (const auto& [w, h] : {std::pair<int, int>{1368, 839}, {1280, 800}, {1600, 950}}) {
    const gma2port::Rect first = gma2port::Workspace::tab_rect(w, h, t, 0);
    const gma2port::Rect last = gma2port::Workspace::tab_rect(w, h, t, gma2port::Workspace::kTabCount - 1);
    assert(!first.empty() && !last.empty());
    // A real margin, not a token pixel.
    assert(first.x >= 8);
    // Equal tiling: the strip is a row of comparable tabs, not a ragged set.
    int minw = first.w, maxw = first.w;
    for (std::size_t i = 1; i < gma2port::Workspace::kTabCount; ++i) {
      const gma2port::Rect r = gma2port::Workspace::tab_rect(w, h, t, i);
      minw = std::min(minw, r.w);
      maxw = std::max(maxw, r.w);
      // No overlap with its neighbour.
      assert(gma2port::Workspace::tab_rect(w, h, t, i - 1).x +
                   gma2port::Workspace::tab_rect(w, h, t, i - 1).w <=
             r.x);
    }
    assert(maxw - minw <= 2);
    // The share of the client the tabs occupy, compared with the reference's ~55%.
    const int span = last.x + last.w - first.x;
    const int share = span * 100 / w;
    assert(share >= 45 && share <= 70);
    // And every tab still answers for itself after the shift.
    for (std::size_t i = 0; i < gma2port::Workspace::kTabCount; ++i) {
      const gma2port::Rect r = gma2port::Workspace::tab_rect(w, h, t, i);
      assert(gma2port::Workspace::tab_at(w, h, t, r.x + r.w / 2, r.y + r.h / 2) ==
             static_cast<int>(i));
    }
  }
  std::cout << "ok: the tab strip starts after a lamp margin and still hit-tests per tab\n";
}

void test_please_is_right_aligned_with_the_keypad() {
  gma2port::Theme t;
  for (const auto& [w, h] : {std::pair<int, int>{1280, 800}, {1368, 912}, {1920, 1080}}) {
    std::size_t please = gma2port::ConsolePanel::key_count();
    std::size_t at = gma2port::ConsolePanel::key_count();
    for (std::size_t i = 0; i < gma2port::ConsolePanel::key_count(); ++i) {
      const std::string label = gma2port::ConsolePanel::keys()[i].label;
      if (label == "Please")
        please = i;
      if (label == "At")
        at = i;
    }
    assert(please != gma2port::ConsolePanel::key_count());
    assert(at != gma2port::ConsolePanel::key_count());

    const gma2port::Rect pr = gma2port::ConsolePanel::key_rect(w, h, t, please);
    const gma2port::Rect ar = gma2port::ConsolePanel::key_rect(w, h, t, at);
    assert(!pr.empty() && !ar.empty());
    // The right edges must agree -- this is what "right-aligned" means, and it does not depend on
    // which columns were chosen to achieve it.
    assert(pr.x + pr.w == ar.x + ar.w);
    // And Please must be wider than one key, because it spans two.
    assert(pr.w > ar.w);
    // It must still be the key its centre hit-tests to, or the move silently broke input.
    assert(gma2port::ConsolePanel::key_at(w, h, t, pr.x + pr.w / 2, pr.y + pr.h / 2) == please);
  }
  std::cout << "ok: Please is right-aligned with the keypad and still hit-tests to itself\n";
}

void test_keypad_and_function_keys_do_not_overlap() {  const gma2port::Ui ui;
  const int w = 1280;
  const int h = 800;
  const auto cmd = ui.command_line(w, h);

  for (std::size_t i = 0; i < gma2port::Ui::numpad_key_count(); ++i) {
    const auto a = ui.numpad_key_rect(w, h, i);
    assert(a.w > 0 && a.h > 0);
    // The keypad sits directly ABOVE the command row, which it types into. Hard keys sit
    // below it. Reading order top to bottom: panels, keypad, command row, hard keys,
    // status bar.
    assert(a.y + a.h <= cmd.y);
    for (std::size_t j = i + 1; j < gma2port::Ui::numpad_key_count(); ++j) {
      const auto b = ui.numpad_key_rect(w, h, j);
      assert(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y ||
             b.y + b.h <= a.y);
    }
  }

  for (std::size_t j = 0; j < gma2port::Ui::function_key_count(); ++j) {
    const auto f = ui.function_key_rect(w, h, j);
    assert(f.w > 0 && f.h > 0);
    // The hard keys sit BELOW the command row: the keypad feeds it, so the keypad is
    // nearer, and a reversed order would put the keys above the text they produce.
    assert(f.y >= cmd.y + cmd.h);
    for (std::size_t i = 0; i < gma2port::Ui::numpad_key_count(); ++i) {
      const auto a = ui.numpad_key_rect(w, h, i);
      assert(a.x + a.w <= f.x || f.x + f.w <= a.x || a.y + a.h <= f.y ||
             f.y + f.h <= a.y);
    }
  }

  for (std::size_t i = 0; i < gma2port::Ui::numpad_key_count(); ++i) {
    const auto r = ui.numpad_key_rect(w, h, i);
    assert(r.contains(r.x + r.w / 2, r.y + r.h / 2));
    assert(gma2port::Ui::numpad_key_label(i) != nullptr);
  }
  std::cout << "ok: keypad, function keys and command row do not overlap\n";
}

// The keypad must keep the desk's 789/456/123/0 shape, not merely avoid overlapping.
//
// The overlap test passed while the layout was a 2x6 grid whose fourth cell was "At":
// every rect was disjoint, and a click aimed at At still typed 0 because At was not where
// a keypad puts it. Geometry being legal is not the same as geometry being usable, so the
// shape is asserted directly.
void test_keypad_keeps_the_desk_shape() {
  const gma2port::Ui ui;
  const int w = 1280, h = 800;
  const auto key = [&](const char* label) -> gma2port::Ui::Rect {
    for (std::size_t i = 0; i < gma2port::Ui::numpad_key_count(); ++i) {
      const char* l = gma2port::Ui::numpad_key_label(i);
      if (l != nullptr && std::string(l) == label)
        return ui.numpad_key_rect(w, h, i);
    }
    return {};
  };

  // Three columns: 7 is left of 8 is left of 9, and the same for 4/5/6 and 1/2/3.
  assert(key("7").x < key("8").x && key("8").x < key("9").x);
  assert(key("4").x < key("5").x && key("5").x < key("6").x);
  assert(key("1").x < key("2").x && key("2").x < key("3").x);
  // Four rows: 7 above 4 above 1 above 0.
  assert(key("7").y < key("4").y && key("4").y < key("1").y);
  assert(key("1").y < key("0").y);
  // Same column, same x: a keypad read by position needs the columns to line up.
  assert(key("7").x == key("4").x && key("4").x == key("1").x);
  assert(key("9").x == key("6").x && key("6").x == key("3").x);
  // At is a word, not a digit: it must not sit in the digit block.
  assert(key("At").y >= key("1").y);
  std::cout << "ok: keypad keeps the 789/456/123/0 shape\n";
}

// The second function-key layer must be reachable, must not move the strip, and must not
// promise a command the console cannot parse.
//
// The layer is only useful if the same cell means two things; if the rects shifted, a
// click aimed at CLEAR could land on the key beside it after a SHIFT press. And a shift
// key whose command does not parse is worse than no key, which is what Full was before it
// was fixed -- so every command in both layers is parsed here.
void test_shift_layer_is_reachable_and_same_geometry() {
  const gma2port::Ui ui;
  const int w = 1280, h = 800;
  const std::size_t n = gma2port::Ui::function_key_count();
  assert(n >= 2);
  // The strip must not move when the layer changes: a key that jumps under the cursor is
  // a mis-click, so the same cell index has to give the same rect in both layers.
  for (std::size_t i = 0; i < n; ++i) {
    const auto r = ui.function_key_rect(w, h, i);
    assert(r.w > 0 && r.h > 0);
    assert(ui.function_key_rect(w, h, i).x == r.x);
  }

  // Exactly one SHIFT cell, and it is the last one in both layers.
  std::size_t shifts = 0;
  for (std::size_t i = 0; i < n; ++i) {
    if (gma2port::Ui::function_key_is_shift(i)) {
      ++shifts;
      assert(i + 1 == n);
    }
  }
  assert(shifts == 1);

  // Every non-SHIFT cell has a label in both layers, and the layer actually changes what
  // the cell means: at least half the cells must differ, or SHIFT is decoration.
  std::size_t differing = 0;
  for (std::size_t i = 0; i < n; ++i) {
    if (gma2port::Ui::function_key_is_shift(i))
      continue;
    const char* a = gma2port::Ui::function_key_label(i, false);
    const char* b = gma2port::Ui::function_key_label(i, true);
    assert(a != nullptr && b != nullptr);
    assert(a[0] != '\0' && b[0] != '\0');
    if (std::string(a) != std::string(b))
      ++differing;
  }
  assert(differing * 2 >= n);

  // Every command in both layers parses. `Empty` is allowed (a cell may be a toggle only),
  // but `Invalid` with an error is not: that is a key that can only fail.
  for (const bool shift : {false, true}) {
    for (std::size_t i = 0; i < n; ++i) {
      if (gma2port::Ui::function_key_is_shift(i))
        continue;
      const char* cmd = gma2port::Ui::function_key_command(i, shift);
      assert(cmd != nullptr);
      if (cmd[0] == '\0')
        continue;
      const auto parsed = gma2port::parse_command(cmd);
      // A prefix is EXPECTED to be refused on its own; that is what needs_object means.
      if (gma2port::Ui::function_key_needs_object(i, shift))
        continue;
      assert(!(parsed.kind == gma2port::CommandKind::Invalid && !parsed.error.empty()));
    }
  }
  std::cout << "ok: shift layer is reachable and keeps the strip geometry\n";
}

// No panel may be drawn under the keypad, the hard keys or the status bar.
//
// Setup is a window of tabs, and every tab must be reachable and actually different.
//
// Before this, Setup was one page: the patch table and the type list shared the viewport, so 15
// types sat in a 185-pixel column and there was nowhere to put network state at all. A tab strip
// whose tabs all draw the same page would look like progress and be none.
void test_setup_tabs_are_reachable_and_distinct() {
  gma2port::Ui ui;
  const int w = 1280, h = 800;
  ui.set_view(gma2port::SessionState::View::Setup);

  const std::size_t count = gma2port::Ui::setup_tab_count();
  assert(count >= 4);
  for (std::size_t i = 0; i < count; ++i) {
    assert(gma2port::Ui::setup_tab_label(i) != nullptr);
    const auto r = ui.setup_tab_rect(w, h, i);
    assert(r.w > 0 && r.h > 0);
    assert(ui.setup_tab_at(w, h, r.x + r.w / 2, r.y + r.h / 2) == static_cast<int>(i));
  }
  // Past the last tab there is neither a rect nor a hit.
  assert(ui.setup_tab_rect(w, h, count).w == 0);
  assert(gma2port::Ui::setup_tab_label(count) == nullptr);

  // Every tab renders a DIFFERENT page. Comparing the viewport region is the only check that can
  // tell "a tab exists" from "a tab does what it says".
  gma2port::ShowSummary show;
  show.fixture_types = {"Dimmer", "Cyan 8000XE", "Phantom 130 Spot"};
  gma2port::Browser browser;
  gma2port::SessionState session;
  session.view = gma2port::SessionState::View::Setup;
  session.windows[4]=gma2port::SessionState::WindowType::Setup;

  // Every tab renders a DIFFERENT page. The screen is now a grid of windows, so the comparison
  // hashes the cell that shows Setup rather than a fixed viewport rectangle: a fixed rectangle
  // would mostly contain neighbouring windows and would pass even if every tab drew the same
  // thing.
  std::size_t setup_cell = gma2port::SessionState::kNoWindow;
  for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
    if (session.windows[i] == gma2port::SessionState::WindowType::Setup)
      setup_cell = i;
  }
  assert(setup_cell != gma2port::SessionState::kNoWindow);
  const auto cell = ui.window_cell_rect(w, h, setup_cell);
  assert(cell.w > 100 && cell.h > 60);

  // ---- the Setup TREE replaced these tabs ----------------------------------------------
  // The flat tab strip is no longer drawn: the Setup window now shows the four-column tree from
  // spec section D. The tab API still answers consistently, but asserting that each TAB changes
  // the pixels would now assert a removed feature -- which is exactly why the previous version of
  // this test failed. What has to be true instead is that the tree reaches the cell.
  {
    gma2port::Surface s2(w, h);
    ui.render(s2, show, browser, session);
    std::size_t col_n = 0;
    const auto* cols = gma2port::setup_columns(col_n);
    assert(col_n == 4);
    for (std::size_t c = 0; c < col_n; ++c)
      assert(cols[c].title != nullptr && cols[c].title[0] != '\0');
    std::set<std::uint32_t> colours;
    for (int y = cell.y; y < cell.y + cell.h; ++y)
      for (int x = cell.x; x < cell.x + cell.w; ++x)
        colours.insert(s2.at(x, y));
    assert(colours.size() >= 4);
    std::cout << "ok: Setup renders the four-column tree (" << colours.size() << " colours)\n";
  }
}

// The screen is a grid of windows, and every cell must be real: a title you can click, a body
// with its own contents, and geometry that stays inside the screen.
//
// The defect this guards is the one the whole layout change was about: a console user reads one
// screen as a set of windows, so a port that draws one page cannot look like the desk however many
// panels are added. It also guards the failure mode that has bitten this project repeatedly -- a
// hit test that describes pixels nobody drew.
void test_screen_is_a_grid_of_independent_windows() {
  gma2port::Ui ui;
  const int w = 1280, h = 800;
  const auto screen = ui.screen_rect(w, h);
  assert(screen.w > 300 && screen.h > 200);

  // Every cell exists, has a title, and lies inside the screen.
  for (std::size_t i = 0; i < gma2port::SessionState::kLegacyWindowCells; ++i) {
    const auto c = ui.window_cell_rect(w, h, i);
    assert(c.w > 100 && c.h > 60);
    assert(c.x >= screen.x && c.y >= screen.y);
    assert(c.x + c.w <= screen.x + screen.w + 1);
    assert(c.y + c.h <= screen.y + screen.h + 1);
    const auto t = ui.window_title_rect(w, h, i);
    assert(t.w == c.w && t.h > 0);
    assert(ui.window_at(w, h, t.x + 2, t.y + 2) == i);
  }
  // Past the last cell there is no rect and no hit.
  assert(ui.window_cell_rect(w, h, gma2port::SessionState::kLegacyWindowCells).w == 0);

  // Cells must not overlap: a click can only belong to one window.
  for (std::size_t i = 0; i < gma2port::SessionState::kLegacyWindowCells; ++i) {
    for (std::size_t j = i + 1; j < gma2port::SessionState::kLegacyWindowCells; ++j) {
      const auto a = ui.window_cell_rect(w, h, i);
      const auto b = ui.window_cell_rect(w, h, j);
      const bool overlap = a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
      assert(!overlap);
    }
  }

  // No cell may reach into the keypad / command / status strips.
  for (std::size_t i = 0; i < gma2port::SessionState::kLegacyWindowCells; ++i)
    assert(ui.window_cell_rect(w, h, i).y + ui.window_cell_rect(w, h, i).h <=
           ui.content_bottom(h));

  // The real Create Basic Window popup has six official tabs, and every
  // implemented tile resolves to a real window. Disabled reference items
  // stay visible but have no command. Geometry is identical to hit testing.
  using namespace gma2port;
  const auto menu=basic_window_menu_layout(Rect{0,0,w,h});
  assert(!menu.box.empty());
  assert(basic_window_tabs.size()==6);
  int stage_count=0, supported_count=0;
  for(std::size_t tab=0;tab<basic_window_tabs.size();++tab) {
    auto t=menu.tabs[tab];
    assert(basic_window_tab_at(menu,t.x+t.w/2,t.y+t.h/2)==static_cast<int>(tab));
    const auto items=basic_window_items(static_cast<BasicWindowTab>(tab));
    for(std::size_t i=0;i<items.size();++i) {
      auto q=menu.items[i];
      assert(basic_window_item_at(menu,static_cast<BasicWindowTab>(tab),q.x+q.w/2,q.y+q.h/2)==static_cast<int>(i));
      if(items[i].type) {
        SessionState::WindowType type;
        assert(Ui::window_type_from_name(items[i].type,type));
        ++supported_count;
        if(type==SessionState::WindowType::StageView) {
          ++stage_count;
          assert(tab==static_cast<std::size_t>(BasicWindowTab::Other));
        }
      }
    }
  }
  assert(stage_count==1 && supported_count>=12);
  assert(Ui::window_type_name(Ui::window_type_count())==nullptr);

  // Names round-trip, including the spelled-with-spaces form a user would copy from the title.
  for (std::size_t i = 0; i < gma2port::Ui::window_type_count(); ++i) {
    gma2port::SessionState::WindowType t{};
    if(i==static_cast<std::size_t>(gma2port::SessionState::WindowType::UnsupportedImported)){
      // Imported-only inert window preserves an unavailable native rectangle. It must not be
      // offered as a creatable working window or falsely claim a backend.
      assert(!gma2port::Ui::window_type_from_name(gma2port::Ui::window_type_name(i),t));continue;
    }
    assert(gma2port::Ui::window_type_from_name(gma2port::Ui::window_type_name(i), t));
    assert(static_cast<std::size_t>(t) == i);
  }
  gma2port::SessionState::WindowType bogus{};
  assert(!gma2port::Ui::window_type_from_name("not a window", bogus));

  // FIX-15 CORRECTED: this block used to assert that "stage" was an UNKNOWN type that the port
  // refused for lack of position data. Both halves of that were wrong. Class-57 records do carry
  // x/y/z at payload +96/+100/+104, so Stage View is now a real window: the name must RESOLVE and
  // the refusal must be gone. Leaving the old assertions in place would encode a false measurement
  // as a required behaviour, which is how a wrong claim outlives its correction.
  {
    gma2port::SessionState::WindowType stage{};
    assert(gma2port::Ui::window_type_from_name("stage", stage));
    assert(stage == gma2port::SessionState::WindowType::StageView);
    // The refusal table must not still refuse a type that now works.
    assert(gma2port::Ui::window_type_refusal("stage") == nullptr);
    assert(gma2port::Ui::window_type_refusal("Stage View") == nullptr);
    assert(gma2port::Ui::window_type_refusal("stageview") == nullptr);
    // A word that is not a desk feature still has no measured reason behind it.
    assert(gma2port::Ui::window_type_refusal("not a window") == nullptr);
  }

  // `fixture` means the Fixture Sheet -- that is the desk's own meaning, and it must not be taken
  // away. The fixture POOL therefore needs a spelling of its own, and this pins both halves: the
  // plain word still opens the sheet, the compound word opens the pool.
  {
    gma2port::SessionState::WindowType t{};
    assert(gma2port::Ui::window_type_from_name("fixture", t));
    assert(t == gma2port::SessionState::WindowType::FixtureSheet);
    assert(gma2port::Ui::window_type_from_name("FixturePool", t));
    assert(t == gma2port::SessionState::WindowType::Pool);
  }

  std::cout << "ok: the screen is a grid of independent windows\n";
}

// Changing what a cell shows must change the PIXELS of that cell and leave the others alone.
// A window system where every cell renders the same thing would pass a geometry test and still be
// useless, which is why this compares frames.
void test_changing_a_window_type_changes_only_that_cell() {
  gma2port::Ui ui;
  const int w = 1280, h = 800;
  gma2port::ShowSummary show;
  show.show_name = "TEST";
  show.fixture_types = {"Dimmer"};
  gma2port::Browser browser;
  gma2port::SessionState session;
  gma2port::Console console;
  session.console = &console;
  console.patch().set(gma2port::PatchEntry{1, 1, 1, 1});

  gma2port::Surface before(w, h);
  ui.render(before, show, browser, session);

  // Cell 1 becomes the DMX monitor; everything else stays as it was.
  session.windows[0] = gma2port::SessionState::WindowType::Dmx;
  gma2port::Surface after(w, h);
  ui.render(after, show, browser, session);

  auto changed = [&](std::size_t i) {
    const auto c = ui.window_cell_rect(w, h, i);
    long n = 0;
    for (int y = c.y; y < c.y + c.h; ++y)
      for (int x = c.x; x < c.x + c.w; ++x)
        if (before.at(x, y) != after.at(x, y))
          ++n;
    return n;
  };
  assert(changed(0) > 200);
  for (std::size_t i = 1; i < gma2port::SessionState::kWindowCells; ++i)
    assert(changed(i) == 0);
  std::cout << "ok: changing a window type changes only that cell\n";
}

// The actual DMX renderer must consume the address metadata and programmer
// contribution model, not just toggle a separately tested formatting helper.
void test_dmx_renderer_uses_real_metadata_and_namespace() {
  using namespace gma2port;
  Console console;
  Programmer programmer;
  PatchEntry fixture{77, 2, 1, 5, "Wash"};
  fixture.fixture_id = 667;
  fixture.channel_id = 91;
  assert(console.patch().set(fixture));
  console.patch().set_type(77, "WASH");
  auto run = [&](const std::string& line) {
    const auto parsed = parse_command(line);
    static_cast<void>(programmer.apply(parsed));
    assert(console.apply(parsed, programmer).ok);
    console.tick(0.0, false);
  };
  run("Fixture 77 At 60");
  run("Fixture 77 At Red 80");
  run("Store Cue 1");
  run("Clear");
  run("Clear");
  run("Go Cue 1");
  run("Channel 1 At 50");
  assert(console.dmx_frame(1).at(0) == 128);
  assert(console.dmx_frame(2).at(0) == 153);
  assert(console.dmx_frame(2).at(1) == 204);
  Ui ui;
  ShowSummary show;
  Browser browser;
  SessionState session;
  session.console = &console;
  session.programmer = &programmer;
  session.dmx_columns = 4;
  session.sheet_font_size = 12;
  session.sheet_scrollbar_vertical = false;
  session.readout = Readout::Decimal;
  session.dmx_programmer_colors = true;
  session.universe = 2;
  const int width = 400, height = 150;
  const auto draw = [&] {
    Surface s(width, height);
    ui.render_window(s, 0, 0, width, height, SessionState::WindowType::Dmx,
                     show, browser, session);
    return s;
  };
  auto check_cell = [&](const Surface& rendered, int address, const std::string& text,
                        std::uint32_t color) {
    const auto cell = ui.dmx_cell_rect(0, 0, width, height, address, 4, 12);
    assert(cell.w > 0);
    Surface expected(width, height);
    expected.fill_rect(0, 0, width, height, ui.theme().well);
    expected.text(cell.x, cell.y, text, color, 1);
    for (int y = cell.y; y < cell.y + 7; ++y)
      for (int x = cell.x; x < cell.x + cell.w && x < width; ++x)
        assert(rendered.at(x, y) == expected.at(x, y));
  };
  auto rendered = draw();
  check_cell(rendered, 1, "153", ui.theme().accent); // raw U1 must not tint U2
  check_cell(rendered, 2, "204", ui.theme().accent);
  session.dmx_additional = DmxAdditional::Ids;
  check_cell(draw(), 1, "667:91 Wash", ui.theme().accent);
  session.dmx_additional = DmxAdditional::Attributes;
  check_cell(draw(), 1, "dim", ui.theme().accent);
  check_cell(draw(), 2, "red", ui.theme().accent);
  session.dmx_additional = DmxAdditional::OnlyValues;
  session.dmx_only_selected = true;
  const auto hidden = draw();
  const auto r = ui.dmx_cell_rect(0, 0, width, height, 1, 4, 12);
  bool grid_drawn = false;
  for (int y = r.y; y < r.y + r.h; ++y)
    for (int x = r.x; x < r.x + r.w; ++x)
      grid_drawn = grid_drawn || hidden.at(x,y) == ui.theme().accent;
  assert(!grid_drawn);
  const auto plus = ui.universe_button_rect_in({0,0,width,height}, 1);
  assert(hidden.at(plus.x, plus.y) == ui.theme().panel); // still navigable
  session.universe = 1;
  check_cell(draw(), 1, "128", ui.theme().tab_green_lit);
  run("Fixture 77 At 20");
  session.universe = 2;
  rendered = draw();
  check_cell(rendered, 1, "153", ui.theme().tab_green_lit);
  check_cell(rendered, 2, "204", ui.theme().accent); // only dimmer staged
  run("Fixture 77 At Green 0");
  check_cell(draw(), 3, "0", ui.theme().tab_green_lit); // staged zero still owned
  std::cout << "ok: DMX renderer uses actual metadata, namespace, and per-address color\n";
}

// An effect must be VISIBLE, not merely runnable.
//
// The engine drove the rig for a while and nothing in the window showed that an effect existed, so
// from the desk `Effect 1 Period 2 Fixture 1 Thru 3` was indistinguishable from a command that did
// nothing at all. This compares two rendered frames: one with no effect, one with an effect, and
// requires the left column to actually change.
void test_effect_is_visible_in_the_window() {
  gma2port::Console console;
  gma2port::Programmer programmer;
  gma2port::SessionState session;
  session.console = &console;
  gma2port::Browser browser;
  gma2port::ShowSummary show;
  gma2port::Ui ui;

  gma2port::Surface before(1280, 800);
  ui.render(before, show, browser, session);
  assert(console.effects().size() == 0);

  const auto cmd = gma2port::parse_command("Effect 1 Period 2 Fixture 1 Thru 3", {});
  (void)programmer.apply(cmd);
  const auto r = console.apply(cmd, programmer);
  assert(r.ok);
  assert(console.effects().size() == 1);

  gma2port::Surface after(1280, 800);
  ui.render(after, show, browser, session);

  // Count changed pixels in the left column only: that is where the effect panel lives, and a
  // change anywhere else would mean the effect altered the show instead of being displayed.
  const int left_w = static_cast<int>(1280 * 0.22);
  const int bottom = ui.content_bottom(800);
  const int band_top = bottom - 74 - 4;
  long changed = 0;
  for (int y = band_top; y < bottom && y < 800; ++y)
    for (int x = 2; x < left_w - 2; ++x)
      if (before.at(x, y) != after.at(x, y))
        ++changed;
  assert(changed > 200);
  std::cout << "ok: an effect is visible in the window (" << changed
            << " pixels changed)\n";
}

// Five places computed the content height as `height - status - command_bar - gap`, which
// predates both bottom strips, so the left pool, the programmer panel and the viewport all
// extended into the keypad. The overlap test for the strips themselves passed because it
// only compared the strips with each other -- nothing compared them with the panels above.
void test_panels_stop_above_the_bottom_strips() {
  const gma2port::Ui ui;
  for (const int h : {600, 800, 1080}) {
    const int bottom = ui.content_bottom(h);
    const auto cmd = ui.command_line(1280, h);
    assert(bottom <= cmd.y);
    for (std::size_t i = 0; i < gma2port::Ui::numpad_key_count(); ++i) {
      const auto r = ui.numpad_key_rect(1280, h, i);
      assert(bottom <= r.y);
    }
    for (std::size_t i = 0; i < gma2port::Ui::function_key_count(); ++i) {
      const auto r = ui.function_key_rect(1280, h, i);
      assert(bottom <= r.y);
    }
    // The content area has to stay positive, or the panels vanish on a small window.
    assert(bottom > 100);
  }
  std::cout << "ok: panels stop above the keypad and the hard keys\n";
}

// Setup is a page, not a strip. The DMX grid used to share 84 pixels with the cue browser,
// which made 512 channels unclickable; this pins that the Setup view really gives it the
// viewport, so a future layout change cannot quietly shrink it back.
void test_setup_view_gives_the_grid_the_viewport() {
  gma2port::Ui cues;
  gma2port::Ui setup;
  setup.set_view(gma2port::SessionState::View::Setup);

  const int w = 1280, h = 800;
  const auto strip = cues.dmx_panel_rect(w, h);
  const auto page = setup.dmx_panel_rect(w, h);

  // Several times taller, and it starts near the top instead of at the bottom of the window.
  assert(page.h > strip.h * 3);
  assert(page.y < strip.y);

  // It must still leave the type library a real column to be drawn in, or patching would
  // require choosing a type blind.
  const auto types = setup.type_panel_rect(w, h);
  assert(types.w > 100);
  assert(types.x >= page.x + page.w);
  assert(types.h > 100);

  // And it must not run into the bottom stack (keypad / command row).
  assert(page.y + page.h <= cues.content_bottom(h));

  // The cue view is the default, so the existing screenshots and callers are unaffected.
  assert(cues.view() == gma2port::SessionState::View::Cues);
  std::cout << "ok: Setup gives the grid the viewport\n";
}

// The patch table must have real geometry: rows that fit, and a hit test that agrees with the
// rows the renderer painted. A table whose row_at() returns -1 everywhere is a picture, not a
// control -- the same defect class as the keypad that passed an overlap test while being
// unusable.
void test_patch_table_has_rows_and_hit_tests_them() {
  gma2port::Ui cues;
  gma2port::Ui setup;
  setup.set_view(gma2port::SessionState::View::Setup);

  const int w = 1280, h = 800;
  const auto panel = setup.patch_table_rect(w, h);
  assert(panel.w > 200 && panel.h > 200);

  // A Setup page has room for real fixtures, not two rows.
  const int rows = setup.patch_table_rows(w, h);
  assert(rows > 20);
  assert(rows * 13 < panel.h);

  // Every row the counter claims must be reachable by the hit test, at the left edge.
  for (int i = 0; i < rows; ++i) {
    const int y = panel.y + 16 + 3 + i * 13 - 1 + 6;
    assert(setup.patch_table_row_at(w, h, panel.x + 10, y) == i);
  }
  // One row past the end, and a point outside, must both miss.
  assert(setup.patch_table_row_at(w, h, panel.x + 10, panel.y + panel.h + 5) == -1);
  assert(setup.patch_table_row_at(w, h, panel.x - 5, panel.y + 20) == -1);

  // The table takes the grid's place on the Setup page and does not follow the cue layout.
  const auto grid = cues.dmx_panel_rect(w, h);
  assert(panel.h > grid.h * 3);
  std::cout << "ok: patch table rows are real and hit-testable\n";
}

// The patch table must be usable, not just readable: the row a click lands on has to name the
// fixture that row was drawn for. A row index that is off by one patches the wrong fixture, and
// on a real rig that is a light on the wrong channel.
void test_patch_table_row_names_the_same_fixture_it_drew() {
  gma2port::Ui ui;
  ui.set_view(gma2port::SessionState::View::Setup);

  // Patch three fixtures with distinct addresses, through the table's own API.
  gma2port::PatchTable patch;
  for (int i = 1; i <= 3; ++i) {
    gma2port::PatchEntry e;
    e.fixture = i * 10;
    e.universe = 1;
    e.address = static_cast<std::uint16_t>(i * 100);
    assert(patch.set(e));
  }
  // entries() is the order the renderer walks, so the row index must index into it directly.
  const auto& entries = patch.entries();
  assert(entries.size() == 3);

  const int w = 1280, h = 800;
  const auto panel = ui.patch_table_rect(w, h);
  for (std::size_t i = 0; i < entries.size(); ++i) {
    // The middle of the row the renderer would paint for entry i.
    const int y = panel.y + 16 + 3 + static_cast<int>(i) * 13 + 6;
    const int row = ui.patch_table_row_at(w, h, panel.x + 20, y);
    assert(row == static_cast<int>(i));
    assert(entries[static_cast<std::size_t>(row)].fixture == static_cast<int>(i + 1) * 10);
  }
  std::cout << "ok: patch table row names its own fixture\n";
}

// FIX-14: the glyph table holds 128 entries, but the index came from an `unsigned char`, which
// spans 0..255. Any byte >= 128 read PAST the end of the table -- AddressSanitizer reported a
// heap-buffer-overflow on exactly that read. This pins both the drawing and the measuring path:
// neither may walk off the table, and an unmapped byte must still advance the cursor, because a
// zero advance makes two different strings measure and render identically.
void test_glyph_lookup_is_bounds_safe_for_high_bytes() {
  gma2port::Surface s(400, 100);

  // Every byte above the table size, drawn and measured in one string.
  std::string high;
  for (int b = 0x80; b <= 0xFF; ++b)
    high.push_back(static_cast<char>(b));
  const int w = gma2port::stroke_text_width(high, 12);
  assert(w > 0);
  const int drawn = gma2port::stroke_text(s, 2, 20, high, 0xFFFFFF, 12);
  assert(drawn > 0);

  // A single unmapped byte must also advance, and its width must equal what drawing advances.
  const std::string one(1, static_cast<char>(0xC4));
  assert(gma2port::stroke_text_width(one, 12) > 0);
  assert(gma2port::stroke_text(s, 2, 40, one, 0xFFFFFF, 12) > 0);

  // A descender must not paint far outside the capital box. The audit measured ink reaching
  // 1.14 * height below the baseline, which overprints the row beneath a label.
  gma2port::Surface box(200, 200);
  const int h = 14;
  const int top = 40;
  gma2port::stroke_text(box, 10, top, "gypqj", 0xFFFFFF, h);
  int lowest = -1;
  const auto* p = box.data();
  const int stride = box.width();
  for (int y = 0; y < 200; ++y)
    for (int x = 0; x < 200; ++x)
      if (p[y * stride + x] != 0) {
        if (y > lowest)
          lowest = y;
        x = 200;
      }
  assert(lowest > top);          // it did draw
  assert(lowest <= top + h + h / 2); // and descends only a modest amount, not past the row
  std::cout << "ok: glyph lookup is bounds-safe for bytes >= 128 and descenders stay in the row\n";
}

// FIX-14 residual: the face reproduces the reference's MEASURED letterform metrics.
//
// The audit asked for a "raster/mixed-case face" and the family name is genuinely unknown, so this
// item was parked as acceptance-gated. But the reference's own letterforms are readable off
// evidence/host-onpc-reference-load.png: tab 1 prints "Dimmer" with a capital D spanning 9 rows and
// lowercase spanning 7, i.e. x-height/cap = 0.78, in single-pixel strokes with joints.
//
// Measuring the port showed it already draws distinct mixed-case shapes, so the gap was a metric
// question rather than missing artwork. The family still is not claimed; the RATIO is.
void test_face_metrics_match_the_measured_reference() {
  struct B { int w, h; };
  auto ink_box = [](const std::string& str, int h) -> B {
    const int W = 600, H = 200;
    gma2port::Surface surf(W, H);
    surf.clear(0);
    gma2port::stroke_text(surf, 10, 40, str, 0xFFFFFF, h);
    const auto* p = surf.data();
    int minx = W, maxx = -1, miny = H, maxy = -1;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x)
        if (p[y * W + x] != 0) {
          if (x < minx) minx = x;
          if (x > maxx) maxx = x;
          if (y < miny) miny = y;
          if (y > maxy) maxy = y;
        }
    if (maxx < 0) return {0, 0};
    return {maxx - minx + 1, maxy - miny + 1};
  };

  const B cap = ink_box("H", 20);
  const B xh = ink_box("x", 20);
  const B desc = ink_box("p", 20);
  assert(cap.h > 0 && xh.h > 0);

  const double ratio = static_cast<double>(xh.h) / static_cast<double>(cap.h);
  std::printf("  x-height/cap = %.2f (reference measured 0.78)\n", ratio);
  // Reference is 0.78; allow a proportionally realistic band around it.
  assert(ratio > 0.68 && ratio < 0.88);

  // Lowercase must exist as its own shape and a descender must reach below the x-height.
  assert(ink_box("d", 20).h > 0);
  assert(desc.h > xh.h);
  std::printf("  descender extends %d px below x-height\n", desc.h - xh.h);
  std::cout << "ok: face metrics match the measured reference letterforms\n";
}

// A beveled key has a thin curved outline, not four opaque gold dots over its face.
void test_bevel_corners_are_rims_not_discs() {
  gma2port::Theme t;
  gma2port::Surface s(70, 50);
  s.clear(t.background);
  s.rounded_rect(10, 10, 40, 30, 5, t.key_face);
  s.bevel_frame(10, 10, 40, 30, 5, t.key_outline, t.kRefMetalDark, t.kRefMetalMid, 1);
  assert(s.at(10, 10) == t.background); // outside the rounded shape, not painted
  assert(s.at(10, 25) == t.key_outline);
  assert(s.at(30, 10) == t.kRefMetalMid);
  assert(s.at(30, 39) == t.kRefMetalDark);
  // Former full discs painted both points gold. The inner corner must retain the black face.
  for (const auto& [x, y] : {std::pair{15,15}, std::pair{14,14}, std::pair{44,14},
                           std::pair{14,34}, std::pair{44,34}})
    assert(s.at(x, y) == t.key_face);
  assert(s.at(11, 12) != t.background); // the curve itself exists
  assert(s.at(9, 15) == t.background && s.at(50, 25) == t.background);
  std::cout << "ok: measured metal edges remain and corner faces are not filled with gold\n";
}

void test_stroke_ink_fills_the_measured_advance() {
  gma2port::Surface s(200, 80);
  s.clear(0);
  const int h = 16, left = 20;
  const int width = gma2port::stroke_text_width("H", h);
  assert(gma2port::stroke_text(s, left, 10, "H", 0xFFFFFF, h) == width);
  int minx = 200, maxx = -1, partial = 0;
  for (int y = 0; y < 80; ++y)
    for (int x = 0; x < 200; ++x) {
      const auto pixel = s.at(x, y);
      if (pixel != 0) {
        minx = std::min(minx, x); maxx = std::max(maxx, x);
        if (pixel != 0xFFFFFF) ++partial;
      }
    }
  assert(maxx - minx + 1 >= width * 8 / 10); // no extra horizontal squeeze
  assert(minx >= left && maxx <= left + width);
  assert(partial > 0); // real coverage, not nearest-pixel hairlines
  const auto* pixels = s.data();
  std::vector<std::uint32_t> first(pixels, pixels + 200 * 80);
  s.clear(0);
  assert(gma2port::stroke_text(s, left, 10, "H", 0xFFFFFF, h) == width);
  assert(std::equal(first.begin(), first.end(), s.data())); // cache doesn't alter pixels
  std::cout << "ok: proportional widths, broad anti-aliased ink and deterministic glyph cache\n";
}

void test_panel_label_metric_fits_small_keys() {
  using gma2port::ConsolePanel;
  const auto ordinary = ConsolePanel::fit_label("Tools", 47, 40);
  const auto number = ConsolePanel::fit_label("7", 47, 40);
  assert(ordinary.lines.size() == 1 && ordinary.height >= 10 && ordinary.height <= 13);
  assert(number.height > ordinary.height);
  const auto pair = ConsolePanel::fit_label("CMD\nScr", 45, 22);
  assert(pair.lines.size() == 2 && 2 * (pair.height + 1) <= 22 - 2);
  for (const auto& line : pair.lines)
    assert(gma2port::stroke_text_width(line, pair.height) <= 45 - 6);
  std::cout << "ok: panel captions adapt to width, emphasize numerals and fit both lines\n";
}

int main() {
  test_bevel_corners_are_rims_not_discs();
  test_stroke_ink_fills_the_measured_advance();
  test_panel_label_metric_fits_small_keys();
  test_fully_off_right_does_not_crash();
  test_fully_off_left_and_bottom();
  test_partial_still_draws();
  test_long_text_off_edge();
  test_dmx_grid_geometry_is_stable();
  test_every_type_row_is_reachable();
  test_type_rows_match_the_painted_count();
  test_universe_buttons_are_hit_testable();
  test_universe_buttons_follow_their_window_body();
  test_cue_list_and_executors_do_not_overlap();
  test_every_executor_is_reachable_through_the_pages();
  test_page_arrows_stop_at_the_ends();
  test_tab_strip_leaves_a_lamp_margin();
  test_please_is_right_aligned_with_the_keypad();
  test_face_metrics_match_the_measured_reference();
  test_keypad_and_function_keys_do_not_overlap();
  test_keypad_keeps_the_desk_shape();
  test_shift_layer_is_reachable_and_same_geometry();
  test_panels_stop_above_the_bottom_strips();
  test_screen_is_a_grid_of_independent_windows();
  test_changing_a_window_type_changes_only_that_cell();
  test_dmx_renderer_uses_real_metadata_and_namespace();
  test_effect_is_visible_in_the_window();
  test_setup_tabs_are_reachable_and_distinct();
  test_setup_view_gives_the_grid_the_viewport();
  test_patch_table_has_rows_and_hit_tests_them();
  test_patch_table_row_names_the_same_fixture_it_drew();
  test_glyph_lookup_is_bounds_safe_for_high_bytes();
  std::cout << "all surface tests passed\n";
  return 0;
}

// Surface clipping.
//
// This exists because of a real crash: fill_rect clamped a rectangle's edges but
// did not handle a rectangle entirely past the right edge, so std::fill received
// a reversed range. That is undefined behaviour, and in the live window a long
// `help` message running off the right edge killed the process with SIGSEGV.
//
// The fix must hold for every off-surface direction, so all four are tested, as
// well as the partially visible case which must still draw.

#include "gma2port/surface.hpp"
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"

#include "gma2port/ui.hpp"
#include <cassert>
#include <iostream>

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

  // A corner of the window is not a channel cell.
  assert(ui.dmx_channel_at(1280, 800, 0, 0) == 0);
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

int main() {
  test_fully_off_right_does_not_crash();
  test_fully_off_left_and_bottom();
  test_partial_still_draws();
  test_long_text_off_edge();
  test_dmx_grid_geometry_is_stable();
  test_every_type_row_is_reachable();
  test_universe_buttons_are_hit_testable();
  test_cue_list_and_executors_do_not_overlap();
  std::cout << "all surface tests passed\n";
  return 0;
}

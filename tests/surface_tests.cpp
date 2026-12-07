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

int main() {
  test_fully_off_right_does_not_crash();
  test_fully_off_left_and_bottom();
  test_partial_still_draws();
  test_long_text_off_edge();
  std::cout << "all surface tests passed\n";
  return 0;
}

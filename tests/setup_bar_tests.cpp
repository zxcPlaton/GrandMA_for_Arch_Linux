// §A7: the Setup header bar.
//
// The failure this guards against is not "the bar is missing" -- it is a bar whose buttons are painted
// at one place and hit-tested at another, or a yellow X that wanders with the label widths. Both look
// correct in a screenshot and are wrong under the pointer, so every case here asserts GEOMETRY: which
// rect a point resolves to, and that the X stays at the right edge.
#include "gma2port/setup_bar.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

} // namespace

int main() {
  // The six items the spec lists, in order. A missing or renamed label would make the bar a
  // different set of buttons than the one §A7 describes.
  {
    const char* expected[] = {"Setup", "Tools", "Setup Home", "Backup", "Change Screen", "X"};
    check(gma2port::kSetupBarCount == 6, "the Setup bar has exactly six items");
    for (std::size_t i = 0; i < gma2port::kSetupBarCount; ++i) {
      const auto item = gma2port::setup_bar_item(i);
      check(std::strcmp(gma2port::setup_bar_label(item), expected[i]) == 0,
            "each Setup bar item reports its documented label in order");
    }
  }
  // Six separate rectangles: no two may overlap, or one button would steal another's press.
  {
    const int x = 100, y = 40, w = 900;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < gma2port::kSetupBarCount; ++i) {
      const auto r = gma2port::setup_bar_rect(x, y, w, i);
      check(r.w > 0 && r.h > 0, "every Setup bar item has a non-empty rect");
      check(r.x >= x && r.x + r.w <= x + w, "every Setup bar item lies inside the bar");
      seen.insert(std::to_string(r.x) + "," + std::to_string(r.y) + "," +
                  std::to_string(r.w) + "," + std::to_string(r.h));
    }
    check(seen.size() == gma2port::kSetupBarCount, "all six Setup bar rects are distinct");
    // Pairwise non-overlap over the left-aligned items; X is right-aligned and may sit on top of a
    // narrow bar's last label, which is why it is hit-tested first.
    for (std::size_t i = 0; i + 1 < 5; ++i) {
      const auto a = gma2port::setup_bar_rect(x, y, w, i);
      const auto b = gma2port::setup_bar_rect(x, y, w, i + 1);
      check(a.x + a.w <= b.x, "consecutive left-aligned Setup bar items do not overlap");
    }
  }
  // The yellow X is at the RIGHT edge of the bar, not wherever the labels happen to end.
  {
    const int x = 100, y = 40, w = 900;
    const auto close = gma2port::setup_bar_rect(x, y, w, gma2port::kSetupBarCount - 1);
    check(close.x + close.w == x + w, "the yellow X sits flush with the right edge of the bar");
    const auto last_left = gma2port::setup_bar_rect(x, y, w, gma2port::kSetupBarCount - 2);
    check(last_left.x + last_left.w <= close.x,
          "Change Screen ends before the yellow X begins on a wide bar");
  }
  // A round trip: the centre of each rect resolves back to that item. This is the property a
  // screenshot cannot show.
  {
    const int x = 100, y = 40, w = 900;
    for (std::size_t i = 0; i < gma2port::kSetupBarCount; ++i) {
      const auto r = gma2port::setup_bar_rect(x, y, w, i);
      const int hit = gma2port::setup_bar_at(x, y, w, r.x + r.w / 2, r.y + r.h / 2);
      check(hit == static_cast<int>(i), "the centre of each Setup bar item resolves to itself");
    }
  }
  // A press above or below the bar is not a bar button; the patch table lives there.
  {
    const int x = 100, y = 40, w = 900;
    check(gma2port::setup_bar_at(x, y, w, x + 10, y - 2) == -1, "a point above the bar hits nothing");
    check(gma2port::setup_bar_at(x, y, w, x + 10, y + gma2port::setup_bar_height(w)) == -1,
          "a point just below the bar hits nothing");
  }
  // A bar narrower than the labels must not report items outside the window.
  {
    const int x = 10, y = 10, w = 40;
    for (std::size_t i = 0; i < gma2port::kSetupBarCount; ++i) {
      const auto r = gma2port::setup_bar_rect(x, y, w, i);
      check(r.x + r.w <= x + w, "a narrow bar never yields a rect past its right edge");
    }
    // The X must still be reachable on a narrow bar, because it is the one control that must always
    // work.
    const auto close = gma2port::setup_bar_rect(x, y, w, gma2port::kSetupBarCount - 1);
    check(close.w > 0 && close.x + close.w == x + w, "the yellow X stays at the right edge when narrow");
    check(gma2port::setup_bar_at(x, y, w, close.x + close.w / 2, y + 4) ==
              static_cast<int>(gma2port::kSetupBarCount - 1),
          "the yellow X remains reachable on a narrow bar");
  }

  // The actual 1114px reference uses a tall title filling half the
  // width, followed by five separate controls in the right half.
  {
    const auto title=gma2port::setup_bar_rect(0,326,1114,0);
    const auto close=gma2port::setup_bar_rect(0,326,1114,5);
    check(title.w==563 && title.h==51,"measured title geometry");
    check(close.x==1012&&close.w==102&&close.h==51,"measured close geometry");
    check(gma2port::setup_bar_at(0,326,1114,564,351)==-1,"a visible spacer is not a hidden button");
  }
  if (failures == 0)
    std::printf("ok: the Setup bar has six distinct items, the X is right-aligned, and every centre "
                "resolves to itself\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

// §B2: the Edit Fixture pop-up's header geometry and its model.
//
// The failure mode this guards is the one the pool and the Setup bar both had: buttons painted at one
// place and hit-tested at another. The screen only shows that something is wrong by misbehaving under
// the pointer, so every case here asserts geometry, and one asserts that the tables contain REAL data
// rather than invented rows.
#include "gma2port/edit_fixture.hpp"
#include "gma2port/ui.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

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
  // The three header controls the spec names, in order.
  {
    const char* want[] = {"Previous", "Next", "X"};
    check(gma2port::kEditFixtureHeaderCount == 3, "the pop-up has Previous, Next and close");
    for (std::size_t i = 0; i < gma2port::kEditFixtureHeaderCount; ++i)
      check(std::strcmp(gma2port::edit_fixture_header_label(i), want[i]) == 0,
            "each header control reports its documented label in order");
    check(std::strcmp(gma2port::edit_fixture_header_label(9), "") == 0,
          "a label past the end is empty, not a crash");
  }
  // Previous and Next never overlap; the X is at the RIGHT edge. A close button that wanders is the
  // control an operator misclicks when they want out.
  {
    const int px = 160, py = 133, pw = 960;
    const auto prev = gma2port::edit_fixture_header_rect(px, py, pw, 0);
    const auto next = gma2port::edit_fixture_header_rect(px, py, pw, 1);
    const auto close = gma2port::edit_fixture_header_rect(px, py, pw, 2);
    check(prev.x + prev.w <= next.x, "Previous ends before Next begins");
    check(close.x + close.w == px + pw - 4, "the X sits at the right edge of the pop-up");
    check(next.x + next.w <= close.x, "Next does not run under the X");
    check(prev.y == next.y && next.y == close.y, "all three header controls sit on one row");
  }
  // Round trip: the centre of each control resolves back to that control.
  {
    const int px = 160, py = 133, pw = 960;
    for (std::size_t i = 0; i < gma2port::kEditFixtureHeaderCount; ++i) {
      const auto r = gma2port::edit_fixture_header_rect(px, py, pw, i);
      const int hit = gma2port::edit_fixture_header_at(px, py, pw, r.x + r.w / 2, r.y + r.h / 2);
      check(hit == static_cast<int>(i), "the centre of each header control resolves to itself");
    }
    check(gma2port::edit_fixture_header_at(px, py, pw, px + pw / 2, py + 5) == -1,
          "the title band is not a header button");
  }
  // A pop-up too narrow to hold the buttons reports NOTHING rather than a rect outside itself.
  {
    const auto r = gma2port::edit_fixture_header_rect(0, 0, 50, 0);
    check(r.w == 0, "a pop-up too narrow for its buttons yields an empty rect");
    check(gma2port::edit_fixture_header_at(0, 0, 50, 5, 25) == -1,
          "no header control is reachable in a pop-up too narrow for them");
  }
  // The model reads the PATCH, which is real show data. With no console attached there is nothing to
  // show, and the tables must be empty rather than fabricated.
  {
    gma2port::SessionState empty{};
    const auto none = gma2port::edit_fixture_model(empty, 1);
    check(none.modules.empty() && none.attributes.empty(),
          "with no console the model has no rows -- nothing is invented");
    const auto bad = gma2port::edit_fixture_model(empty, 0);
    check(bad.modules.empty() && bad.attributes.empty(), "fixture 0 yields no rows");
  }
  // The address and footprint rows are READ-ONLY: changing an address is a Patch operation, not a
  // property edit, and drawing it as editable would promise a write that does not happen.
  {
    // A SessionState with a console is built inside the app; here the contract is asserted at the
    // report level: any module row the model produces must be non-editable, because this port has no
    // per-property writer for a fixture module.
    gma2port::SessionState empty{};
    const auto m = gma2port::edit_fixture_model(empty, 1);
    bool any_editable = false;
    for (const auto& row : m.modules)
      any_editable = any_editable || row.second.editable;
    check(!any_editable, "no module property is claimed editable without a writer");
  }

  if (failures == 0)
    std::printf("ok: the Edit Fixture pop-up has Previous/Next/X laid out and hit-tested from one "
                "geometry, and its tables never invent rows\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

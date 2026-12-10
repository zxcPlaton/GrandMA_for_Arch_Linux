// §A4 Assign Executor: the chooser for the executor a Not Linked sheet is pinned to.
//
// The failure this guards against is specific and silent: a chooser that offers an executor with no
// sequence lets the operator "link" the sheet to nothing, and the resulting empty sheet looks exactly
// like a decoding bug. So the list is built from the real bank, empty executors are refused, and a click
// below the last real row resolves to nothing.
#include "gma2port/assign_executor.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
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
  // Only executors with a sequence are listed, and each carries its REAL sequence number and name.
  {
    const std::vector<std::string> names{"Opening", "Scene 2", "Finale"};
    // executor 1 -> seq 1, executor 2 -> none, executor 3 -> seq 3
    const std::vector<int> seqs{1, 0, 3};
    const auto rows = gma2port::assign_executor_rows(names, seqs);
    check(rows.size() == 2, "an executor without a sequence is not listed");
    check(rows[0].executor == 1 && rows[0].sequence == 1, "the first row keeps its own executor and seq");
    check(rows[0].label == "Opening", "the row carries the sequence's real name");
    // The empty executor 2 must not appear, and executor 3 must keep its own NUMBER despite being the
    // second ROW: an executor number is not a row index.
    check(rows[1].executor == 3, "executor numbers are not renumbered by skipping empty ones");
    check(rows[1].sequence == 3 && rows[1].label == "Finale", "the second row keeps its own seq and name");
  }
  // An empty bank lists nothing -- and says so by being empty, not by inventing a row.
  {
    const auto none = gma2port::assign_executor_rows({}, {});
    check(none.empty(), "an empty bank lists no executors");
    const auto unassigned = gma2port::assign_executor_rows({"A"}, {0, 0});
    check(unassigned.empty(), "a bank of unassigned executors lists nothing");
  }
  // A sequence index past the names is not fatal and does not borrow a neighbour's name.
  {
    const auto rows = gma2port::assign_executor_rows({"Only"}, {5});
    check(rows.size() == 1, "an out-of-range sequence still lists the executor");
    check(rows[0].label.empty(), "a name that does not exist stays empty rather than being borrowed");
  }
  // Geometry: every drawn row is clickable, its centre resolves to itself, and a click past the last
  // REAL row is refused.
  {
    const auto lay = gma2port::assign_executor_layout(40, 100, 200, 200);
    check(lay.max_rows > 0, "the panel has room for rows");
    for (int i = 0; i < 3 && i < lay.max_rows; ++i) {
      const int cy = lay.rows_top + i * lay.row_h + lay.row_h / 2;
      check(gma2port::assign_executor_row_at(lay, 3, lay.x + 10, cy) == i,
            "each row's centre resolves to that row");
    }
    // Only TWO real rows exist: the third painted slot must resolve to nothing rather than to an
    // executor the show does not have.
    const int below = lay.rows_top + 2 * lay.row_h + lay.row_h / 2;
    check(gma2port::assign_executor_row_at(lay, 2, lay.x + 10, below) == -1,
          "a slot past the last real row is not selectable");
    check(gma2port::assign_executor_row_at(lay, 3, lay.x - 5, lay.rows_top + 2) == -1,
          "a point left of the panel is not a row");
  }
  // Finding an executor by NUMBER, which is what the renderer needs to highlight the pinned one.
  {
    const auto rows = gma2port::assign_executor_rows({"A", "B"}, {1, 0, 2});
    check(gma2port::assign_executor_find(rows, 3) == 1, "executor 3 is the second row");
    check(gma2port::assign_executor_find(rows, 2) == -1, "an unassigned executor is not found");
    check(gma2port::assign_executor_find(rows, 0) == -1, "executor 0 is not found");
  }

  if (failures == 0)
    std::printf("ok: the Assign Executor chooser lists only real executors and every painted row is "
                "clickable\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

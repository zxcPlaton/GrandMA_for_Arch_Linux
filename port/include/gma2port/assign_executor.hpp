#pragma once
// §A4 Assign Executor: choosing which executor the Sequence Executor Sheet is PINNED to.
//
// The spec: "Assign Executor — Выбор исполнителя, к которому привязан лист при Not Linked."
//
// Without this panel the Not Linked mode was unreachable from the mouse in a meaningful way: the mode
// existed, the field `cue_sheet_executor` existed, and nothing could set it except a command. A mode you
// can select but cannot point at anything is the "drawn but dead" defect this project keeps finding.
//
// The panel lists the executors the show ACTUALLY has, with the sequence each is assigned, because an
// executor chooser that offers empty slots would let the operator pin the sheet to nothing. The list is
// built from the real ExecutorBank, never from a fixed range.
#include <cstddef>
#include <string>
#include <vector>

namespace gma2port {

// One row of the chooser: an executor that has something to show.
struct AssignExecutorRow {
    int executor = 0;         // 1-based executor number, as the desk uses
    int sequence = 0;         // the sequence it is assigned to, 0 when unassigned
    std::string label;        // the sequence's name, empty when unassigned
};

// Builds the chooser's rows from the REAL executor bank.
//
// An executor with no sequence is NOT listed: pinning the sheet to it would show an empty sheet while
// claiming to be linked, and "linked to nothing" is indistinguishable from a bug.
std::vector<AssignExecutorRow> assign_executor_rows(
    const std::vector<std::string>& sequence_names,
    const std::vector<int>& sequence_of_executor);

// Panel geometry. Fixed height rows so a click resolves to the row that was drawn.
struct AssignExecutorLayout {
    int x = 0, y = 0, w = 0, h = 0;
    int row_h = 14;
    int rows_top = 0;
    int max_rows = 0;
};

AssignExecutorLayout assign_executor_layout(int panel_x, int panel_y, int panel_w, int panel_h);

// Row index under (px, py), or -1. `row_count` is the number of real rows, so a click below the last
// one is refused instead of selecting an executor that does not exist.
int assign_executor_row_at(const AssignExecutorLayout& layout, std::size_t row_count, int px, int py);

// Row index for an executor number, or -1 when that executor is not in the list.
int assign_executor_find(const std::vector<AssignExecutorRow>& rows, int executor);

} // namespace gma2port

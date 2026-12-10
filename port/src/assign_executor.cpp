#include "gma2port/assign_executor.hpp"

#include <algorithm>

namespace gma2port {

std::vector<AssignExecutorRow> assign_executor_rows(
    const std::vector<std::string>& sequence_names,
    const std::vector<int>& sequence_of_executor) {
    std::vector<AssignExecutorRow> out;
    for (std::size_t i = 0; i < sequence_of_executor.size(); ++i) {
        const int seq = sequence_of_executor[i];
        // An executor with no sequence is skipped: pinning the sheet to it would show an empty sheet
        // while claiming to be linked, which is indistinguishable from a defect.
        if (seq <= 0)
            continue;
        AssignExecutorRow r;
        r.executor = static_cast<int>(i) + 1;
        r.sequence = seq;
        const auto idx = static_cast<std::size_t>(seq - 1);
        if (idx < sequence_names.size())
            r.label = sequence_names[idx];
        out.push_back(std::move(r));
    }
    return out;
}

AssignExecutorLayout assign_executor_layout(int panel_x, int panel_y, int panel_w, int panel_h) {
    AssignExecutorLayout l;
    l.x = panel_x;
    l.y = panel_y;
    l.w = panel_w;
    l.h = panel_h;
    l.row_h = 14;
    // A title strip of 16px, then rows.
    l.rows_top = panel_y + 16;
    l.max_rows = std::max(0, (panel_h - 16) / l.row_h);
    return l;
}

int assign_executor_row_at(const AssignExecutorLayout& layout, std::size_t row_count, int px, int py) {
    if (px < layout.x || px >= layout.x + layout.w)
        return -1;
    for (int i = 0; i < layout.max_rows && static_cast<std::size_t>(i) < row_count; ++i) {
        const int ry = layout.rows_top + i * layout.row_h;
        if (py >= ry && py < ry + layout.row_h)
            return i;
    }
    return -1;
}

int assign_executor_find(const std::vector<AssignExecutorRow>& rows, int executor) {
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (rows[i].executor == executor)
            return static_cast<int>(i);
    return -1;
}

} // namespace gma2port

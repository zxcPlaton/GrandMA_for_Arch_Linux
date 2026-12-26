#pragma once
// The Setup tree (spec section D).
//
// Setup is NOT a normal working window: it is a special console dialog opened by the hardware Setup
// key, and its content is a four-column tree of confirmed items. Names and order below are taken
// from the specification's own lists, which it says were transcribed from the official screenshot.
//
// Two rules shape this model:
//
//   1. Do not invent buttons to fill space. Every entry here appears in the spec.
//   2. If a function is absent from the backend, do not simulate it. Such an entry is marked
//      `implemented = false`; the UI may show it (a user must see it exists) but must not pretend
//      pressing it does something.
//
// The tree is data, not pixels, so the renderer, the hit test and the tests read one source.
#include "gma2port/surface.hpp"
#include <cstddef>
#include <array>
#include <string>

namespace gma2port {

// The four columns.
enum class SetupColumn {
    Show,    // 1 -- Show
    Console, // 2 -- Console
    User,    // 3 -- User
    Network, // 4 -- Network
};

constexpr std::size_t kSetupColumnCount = 4;

// One entry in a column.
struct SetupEntry {
    const char* label = "";
    // True when this port can actually open/perform it. False means the entry is documented and
    // visible but has no backend yet -- shown, never faked.
    bool implemented = false;
    // For entries that open a sub-list, the extra confirmed items (may be null).
    const char* const* sub_items = nullptr;
    std::size_t sub_count = 0;
};

struct SetupColumnData {
    const char* title = "";
    const SetupEntry* entries = nullptr;
    std::size_t entry_count = 0;
};

// The whole tree. `count` receives 4.
const SetupColumnData* setup_columns(std::size_t& count);

// Title of a column, e.g. "Show".
const char* setup_column_title(std::size_t column);

// Find an entry by label across all columns. Returns null when absent -- callers must not fabricate.
const SetupEntry* setup_entry(const char* label);

// Layout of the Setup dialog: the four columns, each a list of rows. Computed from the dialog
// rectangle so a click and the drawn row cannot disagree.
//
// The four columns do NOT fit side by side in a narrow window: their labels need roughly 110px each
// (about 450px total) while a working-window cell can be only ~238px wide. Forcing four columns in a
// row there overflowed every label past its column. So the layout folds to a 2x2 grid when the
// width cannot hold four, which keeps every label inside its own column.
struct SetupLayout {
    int x = 0, y = 0, w = 0, h = 0;
    // Real position of each column, because in the folded grid they are not on one line.
    int col_x[kSetupColumnCount]{};
    int col_y_of[kSetupColumnCount]{};
    int col_y = 0;
    int col_w = 0;
    int col_h = 0;
    int title_h = 0;
    int title_gap = 0;
    int row_h = 0;
    int row_gap = 0;
    // 4x1 on a wide window, 2x2 when it is too narrow for four columns in a row.
    int grid_cols = 4;
    int grid_rows = 1;
};

// Narrowest a column may be and still show its labels at the documented font size.
constexpr int kSetupMinColumnWidth = 110;

SetupLayout setup_layout(int x, int y, int w, int h);
Rect setup_column_title_rect(const SetupLayout& l,std::size_t column);
Rect setup_entry_rect(const SetupLayout& l,std::size_t column,std::size_t row);
// Descriptive subtitles must come from the actual application/show/profile,
// never from the version, login name or network state pictured in a sample.
void draw_setup_tree(Surface& s,const Theme& t,const SetupLayout& l,
                     const std::array<std::string,kSetupColumnCount>& subtitles);

// Which column contains a point, or -1.
int setup_column_at(const SetupLayout& l, int px, int py);
// Which entry row of `column` contains a point, or -1.
int setup_entry_at(const SetupLayout& l, std::size_t column, int px, int py);

} // namespace gma2port

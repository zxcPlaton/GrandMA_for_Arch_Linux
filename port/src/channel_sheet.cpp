#include "gma2port/channel_sheet.hpp"

#include <algorithm>
#include <unordered_set>

namespace gma2port {

std::vector<ChannelRow> build_channel_rows(
    const std::vector<std::pair<std::uint16_t, std::uint32_t>>& address_to_id,
    const ChannelPatchLookup& lookup) {
  std::vector<ChannelRow> rows;
  rows.reserve(address_to_id.size());
  for (const auto& [address, id] : address_to_id) {
    ChannelRow row;
    row.channel_id = id;
    row.address = address;
    // The fixture is a LOOKUP of the patch, never a guess: a channel whose address no fixture owns
    // keeps fixture 0. Treating the channel id as a fixture number is the exact conflation §A3
    // forbids, and it would put "fixture 7" under a channel that belongs to fixture 101.
    if (lookup.fixture_at != nullptr)
      row.fixture = lookup.fixture_at(lookup.ctx, 1, address);
    if (lookup.attribute_at != nullptr)
      row.attribute = lookup.attribute_at(lookup.ctx, 1, address);
    rows.push_back(std::move(row));
  }
  // Read like a desk: ascending address. Sorting here rather than trusting the input keeps the sheet
  // stable even when the show's records are stored in another order.
  std::sort(rows.begin(), rows.end(), [](const ChannelRow& a, const ChannelRow& b) {
    if (a.address != b.address)
      return a.address < b.address;
    return a.channel_id < b.channel_id;
  });
  return rows;
}

int channel_row_fixture(const ChannelRow& row) {
  // A channel with no fixture is NOT fixture 0 to select: 0 means "nothing", and a caller passing 0
  // into the programmer would clear the operator's selection.
  return row.fixture > 0 ? row.fixture : 0;
}

bool channel_row_visible(const ChannelDisplay& d, int value) {
  // Only `hide_empty` can remove a row, and it removes only a channel at zero. Also hiding unpatched
  // channels would conflate "dark" with "not patched", which are different facts.
  if (!d.hide_empty)
    return true;
  return value != 0;
}

bool channel_row_in_mask(const ChannelDisplay& d, const ChannelRow& row,
                         const std::vector<int>& selected_fixtures) {
  if (!d.enable_mask)
    return true;
  // An EMPTY selection with the mask on shows NOTHING, not everything. A mask that fails open would
  // make "show me only my selection" silently mean "show me the whole rig", which is the opposite of
  // what the operator asked for.
  if (selected_fixtures.empty())
    return false;
  return std::find(selected_fixtures.begin(), selected_fixtures.end(), row.fixture) !=
         selected_fixtures.end();
}

std::vector<std::size_t> channel_visible_indices(const ChannelDisplay& d,
                                                  const std::vector<ChannelRow>& rows,
                                                  const std::vector<int>& selected_fixtures) {
  // ONE list, consulted by both the renderer and the click handler. The renderer used to skip hidden
  // rows inline while the click handler indexed the FULL row list, so with a mask or Hide Empty on, a
  // click on the third visible row selected whatever fixture happened to be third in the unfiltered
  // list -- the draw/hit disagreement this project has now hit in four different places.
  std::vector<std::size_t> out;
  out.reserve(rows.size());
  for (std::size_t i = 0; i < rows.size(); ++i) {
    if (!channel_row_in_mask(d, rows[i], selected_fixtures))
      continue;
    out.push_back(i);
  }
  return out;
}

std::vector<std::size_t> channel_row_filter(std::vector<std::size_t> order,
                                            const std::vector<ChannelRow>& rows,
                                            const std::vector<int>& active,
                                            const std::vector<int>& released,
                                            bool active_only, bool prog_only) {
  if (!active_only && !prog_only)
    return order;
  std::unordered_set<int> live(active.begin(), active.end());
  std::unordered_set<int> prog = live;
  prog.insert(released.begin(), released.end());
  std::vector<std::size_t> kept;
  kept.reserve(order.size());
  for (const std::size_t idx : order) {
    if (idx >= rows.size())
      continue;
    const int f = rows[idx].fixture;
    if (f <= 0)
      continue;
    const bool hit = active_only ? live.find(f) != live.end() : prog.find(f) != prog.end();
    if (hit)
      kept.push_back(idx);
  }
  return kept;
}

std::string channel_sheet_heading(const ChannelDisplay& d) {
  // Built from the flags, so a hidden column takes its label with it: a heading over no data is a lie
  // about what the sheet is showing.
  std::string h;
  const auto add = [&h](const char* part) {
    if (!h.empty())
      h += "  ";
    h += part;
  };
  if (d.channel_id)
    add("CHAN ID");
  if (d.fixture_id)
    add("FIXTURE");
  if (d.namefield)
    add("NAME");
  add("ADDR");
  add("VALUE");
  add("ATTR");
  return h;
}

void sort_channel_rows(std::vector<ChannelRow>& rows, ChannelDisplay::Sort sort) {
  // stable_sort, not sort: two channels can share an address or a fixture, and an unstable sort would
  // make the sheet's row order change between two presses that should be idempotent.
  switch (sort) {
  case ChannelDisplay::Sort::Address:
    std::stable_sort(rows.begin(), rows.end(), [](const ChannelRow& a, const ChannelRow& b) {
      return a.address != b.address ? a.address < b.address : a.channel_id < b.channel_id;
    });
    break;
  case ChannelDisplay::Sort::Fixture:
    std::stable_sort(rows.begin(), rows.end(), [](const ChannelRow& a, const ChannelRow& b) {
      // An unpatched channel has fixture 0. It goes AFTER the patched ones rather than ahead of them:
      // "no fixture" is not fixture number zero.
      if ((a.fixture == 0) != (b.fixture == 0))
        return b.fixture == 0;
      return a.fixture != b.fixture ? a.fixture < b.fixture : a.address < b.address;
    });
    break;
  case ChannelDisplay::Sort::ChannelId:
  default:
    std::stable_sort(rows.begin(), rows.end(), [](const ChannelRow& a, const ChannelRow& b) {
      return a.channel_id < b.channel_id;
    });
    break;
  }
}

// §A3 Display Columns: one grid for drawing and hit testing. The requested column count is honoured
// as asked; only the window width limits it (cell width at least one pixel). The header line takes
// one row_h at the top, matching the renderer's `y + 16` origin.
ChannelSheetGrid channel_sheet_grid(int w, int h, int requested_columns, int font_h) {
    ChannelSheetGrid g;
    const int want = requested_columns < 1 ? 1 : requested_columns;
    const int max_fit = w > 0 ? w : 1;
    g.columns = std::max(1, std::min(want, max_fit));
    g.col_w = w > 0 ? w / g.columns : 0;
    // §A3 Display Font: row height = font size + 1 padding (default 12 -> 13, the previous value).
    if (font_h >= 8 && font_h <= 32) {
        g.font_h = font_h;
        g.row_h = font_h + 1;
    } else {
        g.row_h = 13;
    }
    g.max_rows = std::max(1, (h - 16) / g.row_h);
    if (g.col_w <= 0)
        g.columns = 0;
    return g;
}

int channel_cell_at(const ChannelSheetGrid& grid, int px, int py) {
    if (grid.columns <= 0 || grid.col_w <= 0 || grid.row_h <= 0 || grid.max_rows <= 0)
        return -1;
    if (px < 0 || py < 16)
        return -1; // heading line
    const int col = px / grid.col_w;
    const int row = (py - 16) / grid.row_h;
    if (col < 0 || col >= grid.columns || row < 0 || row >= grid.max_rows)
        return -1;
    return row * grid.columns + col;
}

} // namespace gma2port

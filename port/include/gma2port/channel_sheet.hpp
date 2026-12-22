// Channel Sheet (A3).
//
// The spec is explicit about the one thing this window must not get wrong:
//
//   "Channel Sheet отображает приборы, имеющие Channel ID ... Fixture ID и Channel ID — разные
//    идентификаторы. Не нужно автоматически считать их взаимозаменяемыми."
//
// So a channel is not a fixture, and the sheet's rows are CHANNELS. A channel row knows its channel id
// (read from the show's own level records, which address channels by id) and, when the patch maps it
// there, the fixture the channel belongs to. The two are stored separately and never derived from each
// other.
//
// This module exists because the sheet used to be a read-only dump of nonzero DMX bytes under a
// heading that said CHANNEL: it had no channel ids at all, so §A3's central distinction could not be
// expressed, and §B2's "clicking a Channel ID selects the fixture" had nothing to click.
#ifndef GMA2PORT_CHANNEL_SHEET_HPP
#define GMA2PORT_CHANNEL_SHEET_HPP

#include "gma2port/cell_edit.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gma2port {

// One row of the Channel Sheet: a channel the show actually has an id for.
struct ChannelRow {
    std::uint32_t channel_id = 0; // the show's own channel id
    std::uint16_t address = 0;    // 1-based DMX address this channel drives
    int fixture = 0;              // fixture the address is patched to, 0 when unpatched
    std::string attribute;        // attribute the channel drives, empty when unknown
};

// The two facts the sheet needs from the patch table, as function pointers so this unit does not
// depend on the whole Console. Both are LOOKUPS: a channel whose address no fixture owns keeps
// fixture 0 instead of being given a guessed one.
struct ChannelPatchLookup {
    // Fixture owning `address` in `universe`, or 0.
    int (*fixture_at)(void* ctx, std::uint16_t universe, std::uint16_t address) = nullptr;
    // Attribute name this address drives, or empty when the show did not resolve one.
    std::string (*attribute_at)(void* ctx, std::uint16_t universe, std::uint16_t address) = nullptr;
    void* ctx = nullptr;
};

// Builds the sheet's rows from what the show decoded.
//
// `address_to_id` is the (address -> channel id) map read from the cue level records; the sheet lists
// exactly those channels, which is what "приборы, имеющие Channel ID" means. Rows are sorted by
// address so the sheet reads like a desk rather than like a hash map.
[[nodiscard]] std::vector<ChannelRow>
build_channel_rows(const std::vector<std::pair<std::uint16_t, std::uint32_t>>& address_to_id,
                   const ChannelPatchLookup& lookup);

// The fixture a click on this row must select, or 0 when the channel is not patched.
//
// 0 is a refusal, not "fixture zero": passing 0 into the programmer would clear the operator's
// selection, so an unpatched channel must not silently do that.
[[nodiscard]] int channel_row_fixture(const ChannelRow& row);

// ---- display switches (A3) ------------------------------------------------------------------
//
// The Channel Sheet's Display tab offers `Channel ID`, `Fixture ID` and `Hide Empty Cells`. These are
// RULES about what the sheet draws, so the renderer and any test read ONE decision here rather than a
// condition written at the drawing site.
struct ChannelDisplay {
    bool channel_id = true;  // show the show's own channel id column
    bool fixture_id = true;  // show the fixture column (a DIFFERENT identifier, never derived)
    bool hide_empty = false; // hide channels that are currently at 0
    // §A3 "Channel Sort". The desk's Channel Sort is not one ordering but a CHOICE of them; the port
    // offers the two the show data actually supports: by the show's channel id (the author's order)
    // and by DMX address (what an operator reading a rig wants). Sorting by anything the port cannot
    // read -- group, name, colour -- is not offered rather than faked.
    enum class Sort { ChannelId, Address, Fixture };
    Sort sort = Sort::ChannelId;
    // §A3 Layer Mask. The spec names four controls but does not describe what a mask CONTAINS, so this
    // port implements only the part it can derive honestly: with Enable Mask on, the sheet shows only
    // the channels of the fixtures currently SELECTED in the programmer. That is the documented meaning
    // of a layer mask on the desk -- a filter over the layer -- and it needs no invented mask storage.
    // Follow Selected Mask is the opposite direction (move the mask to follow the selection) and Save
    // Mask Always needs a place to save masks to; both refuse by name.
    bool enable_mask = false;
    // §A3 Layer Mask Follow Selected Mask (Title Button: Follow Mask): manual "When this option is
    // On, then the sheet will activate masks and the sheet will use the mask selected in the Mask
    // Pool" -- the selected mask is SessionState::mask_filter_name.
    bool follow_mask = false;
    [[nodiscard]] bool mask_active() const { return enable_mask || follow_mask; }
    // Set1 / Set2 title-button actions on the Channel Sheet (their default masks are Prog Only /
    // Active Only). Separate from the Sheet Options checkboxes that only show the buttons in the
    // header; these start off so a fresh sheet lists every channel.
    bool prog_only = false;
    bool active_only = false;
    // §A3 Display: Marker (same semantics as FixtureDisplay::markers): red bar when the channel's
    // fixture holds an active programmer value, yellow when a sequence tracks it.
    bool markers = true;
    // §A3 Display: Columns. Manual: "Columns is an option in Channel, DMX, Fixture, and Content
    // sheets. Tapping the green input field allows you to set a number of columns in the sheets."
    // For the Channel Sheet it is the number of channel entries laid out side by side per visual
    // row. Seeded from the onPC Sheet Options field observed showing 20. The effective count is
    // capped so a cell stays readable (see channel_sheet_grid).
    int columns = 20;
    // §A3 Display: Namefield. Manual: "Namefield is an option in Channel, Fixture, Content, and
    // Tracking sheets. ... When it is On then the name of the fixture is displayed in the sheet."
    // The name comes from the patch table entry of the channel's fixture.
    bool namefield = true;
    // §A2/A3 Display: Cue Colors / Symbol Output / Preset Readout share the Fixture Sheet's models
    // (same enums, same rules) so the two sheets cannot disagree about what "On" means.
    FixtureDisplay::CueColors cue_colors = FixtureDisplay::CueColors::Off;
    FixtureDisplay::SymbolOutput symbol_output = FixtureDisplay::SymbolOutput::None;
    FixtureDisplay::PresetReadout preset_readout = FixtureDisplay::PresetReadout::Numbers;
    // §A3 Display Symbol Feature: same toggle/model the Fixture Sheet uses; the Channel Sheet renderer
    // draws the feature glyph (position cross, colour square, gobo box, dimmer bar) in the cell.
    bool symbol_feature = false;
};

// Applies `sort` to a channel row list, IN PLACE. A stable sort keeps rows that share a key in the
// order the show listed them, so sorting twice cannot shuffle equal rows.
void sort_channel_rows(std::vector<ChannelRow>& rows, ChannelDisplay::Sort sort);

// Whether a row belongs in the sheet at all. `value` is the channel's current DMX byte.
//
// With `hide_empty` off every row stays: a channel at 0 is still a channel, and removing it would make
// the sheet look like a patch that lost channels.
[[nodiscard]] bool channel_row_visible(const ChannelDisplay& d, int value);

// §A3 Layer Mask: whether `row` survives the mask. With `enable_mask` off every row survives. With it
// on, only the channels of the SELECTED fixtures survive, and an EMPTY selection shows nothing -- a mask
// that failed open would turn "only my selection" into "the whole rig".
[[nodiscard]] bool channel_row_in_mask(const ChannelDisplay& d, const ChannelRow& row,
                                       const std::vector<int>& selected_fixtures);

// Indices of the rows that are actually SHOWN, in display order. One list for both the renderer and
// the click handler: computing visibility separately in each is how a click lands on a row the operator
// never saw.
[[nodiscard]] std::vector<std::size_t> channel_visible_indices(
    const ChannelDisplay& d, const std::vector<ChannelRow>& rows,
    const std::vector<int>& selected_fixtures);

// §A2/A3 Title Buttons: `Prog Only` / `Active Only` are the default masks assigned to the Set1 /
// Set2 title buttons (official key_of_sheet_options_title_buttons.html: "Prog Only - This is the Set1
// button with a default assigned mask", "Active Only - This is the Set2 button..."). A channel's
// fixture holds an active level when it is in `active` (Programmer::raw_values) and a released
// (still printed, no longer driving output) level when it is in `released`. With `active_only` on
// only live fixtures survive; with `prog_only` on live or released fixtures survive; Active wins when
// both are set (the intersection of the two sets is the active set, as on the Fixture Sheet). A row
// with no patched fixture (fixture 0) holds no programmer value and is dropped when either is on.
[[nodiscard]] std::vector<std::size_t> channel_row_filter(std::vector<std::size_t> order,
                                                          const std::vector<ChannelRow>& rows,
                                                          const std::vector<int>& active,
                                                          const std::vector<int>& released,
                                                          bool active_only, bool prog_only);

// The heading the sheet draws, built from the SAME flags as the rows, so a hidden column cannot keep
// its label -- a heading over no data is a lie about what is shown.
[[nodiscard]] std::string channel_sheet_heading(const ChannelDisplay& d);

// §A3 Display: Columns grid geometry. One layout for the renderer and the click handler, so the
// n-th painted channel cell is the n-th clickable cell.
struct ChannelSheetGrid {
    int columns = 1;      // effective columns side by side
    int col_w = 0;        // width of one channel cell
    int row_h = 0;        // height of one visual row
    int max_rows = 0;     // visual rows that fit
    int font_h = 12;      // §A3 Display Font size (10..22; default 12)
    int total_cells() const { return columns * max_rows; }
};
// `requested_columns` is the Columns option (<=0 falls back to 1). The count is honoured as asked,
// limited only by the window width (never more than one column per pixel); cell text is shrunk and
// truncated to its cell rather than bleeding into the neighbour.
[[nodiscard]] ChannelSheetGrid channel_sheet_grid(int w, int h, int requested_columns,
                                                  int font_h = 12);
// Row-major visual cell index under a window-local point (px, py), or -1 outside every drawn cell.
[[nodiscard]] int channel_cell_at(const ChannelSheetGrid& grid, int px, int py);

} // namespace gma2port

#endif

#pragma once
// Per-cell editing for the sheet types (§B1–B3).
//
// Section B is emphatic that there is NO universal Delete/Copy/Move/Label/Trigger/Timing context menu.
// Instead: clicking a row SELECTS it for further work, and editing a particular CELL opens the editor
// appropriate to that cell's TYPE.
//
//   Name       text field
//   Trig       choice: Go / Time / Follow
//   Trig Time  numeric time
//   Fade       numeric time
//   Out Fade   numeric time
//   Delay      numeric time
//   Out Delay  numeric time
//   CMD        command text
//   Info       text
//   Number     cue number
//
// Right-click, or Edit followed by a click on the cell, opens the matching editor. Cue-level
// operations stay COMMANDS (`Delete Cue 3`, `Copy Cue 3 At Cue 5`, ...), which is why nothing here
// offers them as menu items.
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {

// The editable columns of a Sequence Executor Sheet, in the documented order.
enum class CueColumn {
    Number,
    Name,
    Trig,
    TrigTime,
    Fade,
    OutFade,
    Delay,
    OutDelay,
    Cmd,
    Info,
    // §A4 lists Mode between MIB and CMD. It is the one column of the ten missing ones whose data this
    // port actually holds: `StoredCue::block` says whether a cue is a block cue. The other nine (Snap
    // Percent, MIB, CMD Delay, Loop, Ltime, Lcount, Path, I.Fade, I.Delay) are absent on purpose -- the
    // cue class in the property schema carries none of them, so drawing them would be invention.
    Mode,
};
constexpr std::size_t kCueColumnCount = 11;

const char* cue_column_name(CueColumn c);
// Column headings exactly as the sheet shows them ("Out Fade", not "OutFade").
const char* cue_column_heading(CueColumn c);
CueColumn cue_column_at(std::size_t i);

// What kind of editor a cell needs. The cell's TYPE decides, and an unknown type gets no editor
// rather than a generic text box that would silently write a wrong kind of value.
enum class CellEditor { None, Text, Number, Time, Choice, Command };

CellEditor cue_column_editor(CueColumn c);

// The Trig choices, in the documented order.
constexpr std::size_t kTriggerChoiceCount = 3;
const char* trigger_choice_name(std::size_t i);
// Maps a typed/clicked word to a choice index, or -1. Case-insensitive, and "follow" is not silently
// treated as "go": a wrong trigger starts a cue at the wrong moment, which is very visible.
int trigger_choice_from_name(const std::string& word);

// The Trig cell for a cue read out of a SHOW FILE.
//
// A show file carries no trigger: evidence/property-schema.tsv lists no such property on the cue class,
// and the part bodies measured 203-228 bytes with no trigger word in them. So this asks the CONSOLE --
// which does hold a trigger per cue -- and returns "" when the console has never heard of that cue.
// "" is the honest answer: the trigger is unknown, not Go. Trig Time then refuses to be edited, because
// a trigger time without a trigger means nothing.
std::string cue_trigger_from_console(const class Console* console, int sequence, int number);

// One cell of one row, as the editor needs to know it.
struct CueCell {
    CueColumn column = CueColumn::Number;
    CellEditor editor = CellEditor::None;
    std::string text;       // current value as it should be shown
    bool editable = true;   // Trig Time has no meaning unless the trigger is Time/Follow
    // For a Choice cell: which option is current, or -1 when not a choice.
    int choice = -1;
};

// Builds one cell from the values a caller can supply. Kept free of Console so it is testable, and so
// the sheet and any future editor cannot disagree about what a cell holds.
struct CueCellValues {
    int number = 1;
    std::string name;
    // EMPTY by default, deliberately. It used to default to "Go", which meant any caller that did not
    // fill it in silently claimed every cue was a Go cue. A cue read out of a show file has NO decoded
    // trigger (class 96 carries no such property -- measured in evidence/property-schema.tsv), so the
    // honest cell is blank, not "Go". An empty string also makes trigger_choice_from_name() return -1,
    // so Trig Time correctly refuses to be edited for a trigger nobody knows.
    std::string trigger;
    std::string trigger_time;
    std::string fade;
    std::string out_fade;
    std::string delay;
    std::string out_delay;
    std::string cmd;
    std::string info;
    // §A4 Mode: whether the cue is a block cue. EMPTY means the port does not know, which is different
    // from "not a block": a cue read from a show file has no decoded block flag either, so the cell is
    // blank until something in this port actually says. Only a cue the console holds gets a word.
    std::string mode;
};
CueCell cue_cell(const CueCellValues& v, CueColumn c);

// Every cell of one row, in column order.
std::vector<CueCell> cue_row_cells(const CueCellValues& v);

// The executor editor's own additional actions (§B1). A temporary editor opened by Edit or by the
// middle of a Mini Executor -- NOT a row context menu.
enum class ExecutorEditorAction {
    EditPreviousCue,
    EditCurrentCue,
    EditNextCue,
    CmdDisable,
    TestCmd,
    Label,
};
constexpr std::size_t kExecutorEditorActionCount = 6;
const char* executor_editor_action_name(std::size_t i);

// ---- Fixture Sheet / Channel Sheet (§B2) ---------------------------------------------------
//
// A click on fixture id, channel id or the name area SELECTS the fixture; that selection must reach
// the Programmer so the encoders follow. Editing properties needs Edit Fixture N, or Edit plus a
// click -- NOT a menu with Align/Locate/Solo/Blind/Invert, which the spec bans.
struct FixtureEditRow {
    std::string module;   // upper table: the fixture's modules and their properties
    std::string property;
    std::string value;
    bool editable = false; // editable fields must LOOK different from read-only ones
};
// Fields that a Fixture Sheet click may select on.
bool fixture_sheet_click_selects(int fixture_id);

// ---- Patch (§B3) ----------------------------------------------------------------------------
enum class PatchColumn { FixID, ChaID, Name, FixtureType, Patch };
constexpr std::size_t kPatchColumnCount = 5;
const char* patch_column_heading(PatchColumn c);
CellEditor patch_column_editor(PatchColumn c);

// The documented fields of the Add Fixtures wizard, in order.
enum class WizardField {
    FixtureType,
    LibraryType,
    Quantity,
    FixtureId,
    ChannelId,
    StartAddress,
    Apply,
};
constexpr std::size_t kWizardFieldCount = 7;
const char* wizard_field_name(std::size_t i);

// A DMX overlap check. Modifying a patch must verify that addresses do not collide: two fixtures on
// one address is the defect this exists to refuse, because the second silently wins on the wire.
struct DmxRange {
    std::uint16_t universe = 1;
    int address = 1; // 1-based
    int footprint = 1;
    int end() const { return address + footprint - 1; }
};
// True when `probe` overlaps any range in `existing`. A fixture may not overlap ITSELF when being
// re-patched, so the caller passes the list without it.
bool dmx_overlaps(const DmxRange& probe, const std::vector<DmxRange>& existing);
// The first range that collides, or -1. Reporting WHICH one is what lets the user fix it.
int dmx_first_collision(const DmxRange& probe, const std::vector<DmxRange>& existing);

// ---- the sheet's column geometry -----------------------------------------------------------
//
// The Sequence Executor Sheet draws ten columns (§B1). The widths are proportional so the sheet
// survives a window resize, and they are DERIVED here rather than written twice in the renderer and
// the hit test -- the two drifted before, and a click then edited the wrong cell.
struct CueColumnLayout {
    int x[kCueColumnCount]{};
    int w[kCueColumnCount]{};
    int header_h = 0;
    int row_h = 0;
};
// `font_h` is the Sequence Executor Sheet's Display Font size (10..22; <=0 keeps 12): the header
// and row heights grow with it so a larger font is not clipped (manual: Font is an option in all
// sheets).
//
// §A4 Tools ScrollBar horizontal (manual h_key_of_sheet_options_tools.html: "turn on or off the
// horizontal scroll bar at the bottom of the sheet. The scroll bar is only visible if it is
// needed"): with `natural_width` true the columns keep a readable width derived from their weight
// (the total exceeds a normal window, so the sheet really overflows) and the whole table is shifted
// left by `scroll_px`. With it false the previous behaviour is unchanged: proportional widths that
// fit exactly in `sheet_w`. ONE function for renderer, hit test and scroll metrics.
CueColumnLayout cue_column_layout(int sheet_x, int sheet_y, int sheet_w, int sheet_h,
                                  int font_h = 12, int scroll_px = 0,
                                  bool natural_width = false);

// Content width of the natural-width cue table, and the horizontal scroll range for a body of
// `body_w` px. Shared by the renderer's bar and the click/drag handler so they cannot disagree.
[[nodiscard]] int cue_hscroll_content_width(int font_h);
[[nodiscard]] int cue_hscroll_max(int body_w, int font_h);

// Which column a point hits, or -1. Points in the header or past the last row are refused.
int cue_column_at_point(const CueColumnLayout& layout, int sheet_y, int px, int py);
// Which row index a point hits, or -1.
int cue_row_at_point(const CueColumnLayout& layout, int sheet_x, int sheet_y, int px, int py);

// Number of columns that fit at a given width. A narrow window shows fewer columns rather than
// overlapping them, which is what the console does too.
//
// Superseded by cue_visible_columns(set_index, sheet_w) below; kept because callers that do not care
// about column sets still ask this question.
std::size_t cue_visible_columns(int sheet_w);

// §A4 Hide Timing Countdown: whether a column carries a TIMING value the switch hides.
//
// The switch HIDES THE VALUES, not the columns: a sheet whose timing columns vanished would renumber
// every column to its right, so a click aimed at Name would land in Cmd. The desk greys the countdowns
// out; it does not re-lay the row.
[[nodiscard]] bool cue_column_is_timing(CueColumn c);
// Whether the cell should be drawn at all under the switch.
[[nodiscard]] bool cue_cell_visible(bool hide_timing_countdown, CueColumn c);

// §A4 Autoscroll: the first row the sheet should start drawing at, so the CURRENT cue stays visible.
//
// `manual_scroll` is the operator's own offset and is returned untouched when autoscroll is off -- the
// switch must not silently steal the scroll position. When it is on, the window is shifted just enough
// to contain `current_row`, never further: a sheet that jumped to put the current cue at the top would
// lose the operator's surrounding context on every Go.
[[nodiscard]] std::size_t cue_autoscroll_start(bool autoscroll, std::size_t current_row,
                                              std::size_t visible_rows,
                                              std::size_t manual_scroll);

// Formats a timing value the way the sheet shows it: seconds with at most three decimals, and an
// empty string when the show did not store one. An absent time must NOT be drawn as 0.0, because
// 0.0 is a real (instant) time.
std::string format_time(const std::optional<double>& seconds);

// ---- §A4 Set1-Set5: column sets ---------------------------------------------------------------
//
// The spec says Set1-Set5 "позволяют переключать наборы отображаемых столбцов" but does NOT list what
// columns each set holds. So the MECHANISM is implemented and the specific membership is marked for
// verification (READ from real hardware) rather than invented:
//
//   Set1 = every column this port decodes, in the spec's own order;
//   Set2-Set5 group the columns by what an operator is doing (timing, triggering, commands, notes).
//     They are DERIVED only from columns the spec itself names, so no set offers a column the spec
//     does not, and each carries verified=false until someone checks it against the desk.
//
// A set can only ever NARROW the sheet. It never invents a column and never drops Number or Name: a cue
// sheet without cue numbers is unusable, and a set that hid them would look like data loss.
struct CueColumnSet {
    const char* name;   // "Set1" .. "Set5"
    const char* intent; // what an operator uses it for
    bool verified;      // false when the spec does not state this set's membership
};

// §A2/A3/A4/A5 Title Buttons all list "Set1-Set10", so the count is ten. It was five, and the click
// path refused Set6..Set10 as "not a ... Sheet set" -- a limit the prompt does not contain.
constexpr std::size_t kCueColumnSetCount = 10;
const CueColumnSet& cue_column_set(std::size_t index);

// Whether `column` is shown under set `index` (0-based). Set 0 shows every decoded column.
[[nodiscard]] bool cue_column_in_set(std::size_t set_index, CueColumn column);

// How many columns set `index` shows, capped by what fits at `sheet_w`.
std::size_t cue_visible_columns(std::size_t set_index, int sheet_w);
// ---- Fixture Sheet row geometry (§B2) -------------------------------------------------------
//
// §A2 Display tab: the Fixture Sheet's own presentation switches.
//
// Source: key_of_sheet_options_display.html (fetched, HTTP 200). It documents Sheet Style as exactly
// two values -- Horizontal ("fixtures as rows and Attributes as columns") and Vertical ("fixtures as
// columns and Attributes as rows").
//
// Which of the 48 Fixture-sheet controls this models, and why only these: these are the ones this
// sheet can honour with the data it actually has. The rest stay listed and unsupported rather than
// being ticked and ignored -- measured before this, ZERO of the 48 had a handler.
struct FixtureDisplay {
    // Sheet Style. Horizontal is the default and is what the sheet drew before, so nothing changes
    // appearance silently. Vertical is honoured for the FIXTURE LIST (fixtures become columns), which
    // is the honest half: the attribute columns this port has no attribute data for.
    enum class Style { Horizontal, Vertical };
    Style style = Style::Horizontal;
    bool hide_empty = false; // hide fixtures whose dimmer level is 0
    bool namefield = true;    // draw the fixture's name
    // §A2 Display: Fixture ID / Channel ID (manual key_of_sheet_options_display): both are separate
    // identifiers read from the show (PatchEntry::fixture_id / channel_id), distinct from the dense
    // row number. "If the fixture has both a Channel ID and Fixture ID and the ID number is the same,
    // then there is only displayed one number even if both Channel ID and Fixture ID is On. If the
    // fixture has two different ID numbers and both are set to On, then they are shown separated by a
    // colon. The Fixture ID is on the left side of the colon and the Channel ID is on the right side."
    bool fixture_id = false;  // draw the show's Fixture ID
    bool channel_id = false;  // draw the show's Channel ID

    // Fixture Sort (the manual: "The selected fixtures are displayed first in the sheets and they
    // are displayed in the selection order"). This port CAN honour that exactly: the programmer holds
    // an ordered selection vector, so selected fixtures move to the top in selection order.
    bool fixture_sort = false;

    // Feature Sort: group the sheet's ATTRIBUTE COLUMNS by feature, and order fixtures by the feature
    // they contribute most of.
    //
    // The A/B recheck (fixture sheet, #12) counted this button on the desk and the port drew it OFF with
    // the reason "grouping by feature needs attribute values per fixture; this port decodes levels
    // only". That is no longer true: `attribute_columns.cpp` derives a feature for every attribute and
    // the Fixture Sheet draws one column per feature. What Feature Sort adds on top is ORDER -- features
    // in the desk's programming order rather than in the order the patch happens to mention them, and
    // fixtures sorted by their first contributing feature.
    bool feature_sort = false;

    // Active Only / Prog Only title-button ACTIONS over the Fixture Sheet's rows. Separate from
    // the Sheet Options "Title Buttons" tab, which only chooses whether the header button EXISTS:
    // a fresh sheet must show the full patch (the desk's fresh sheet is unfiltered), and the button
    // toggles the filter only when pressed.
    bool active_only = false;
    bool prog_only = false;

    // Cue Colors (the manual: how attribute values are PRESENTED -- Off gives every value the same
    // yellow, On colours values that came from a cue). The port paints a level with the tone its
    // source implies: a value the PROGRAMMER holds is distinct from one an executor is driving.
    // "My Exec" (values from executors assigned to the user) is not modelled and is refused.
    enum class CueColors { Off, On, MyExec };
    CueColors cue_colors = CueColors::Off;

    // §A2 Display: Symbol Feature. Official manual: "Each feature of the fixtures can have a small
    // symbol displaying a graphic representations of the features value ... dimmer value is
    // represented by a dimmer bar. The position values are represented by vertical and horizontal
    // line intersecting. Gobos are displaying a small image of the gobo. Colors are displayed as
    // small squares ... next to each color feature." Off by default; read by Fixture and Channel.
    bool symbol_feature = false;

    // Symbol Output (the manual: a small square next to the name showing "the combined intensity and
    // color output"). This port has intensity; colour values are not decoded, so the square is drawn
    // from intensity ONLY and its colour axis stays flat. "None" hides it.
    enum class SymbolOutput { None, Auto, ValueLayer, OutputLayer, DmxLayer };
    SymbolOutput symbol_output = SymbolOutput::None;

    // §A2 Display: Preset Readout. How a preset ID is printed in the sheet when a value came from a
    // preset (manual: Names / Numbers / Numbers & Names). Only applies when the programmer recorded
    // a preset source for the value; a directly typed value keeps printing its level.
    enum class PresetReadout { Names, Numbers, NumbersAndNames };
    PresetReadout preset_readout = PresetReadout::Numbers;

    // §A2 Display: Merge Same Values. Attributes of one column holding the same displayed value are
    // printed once (manual: MixColor R/G/B equal -> merged; different -> split). Read by the Fixture
    // Sheet's attribute cell via attribute_cell(..., merge_same).
    bool merge_same_values = false;

    // §A2 Layer Mask Enable Mask: restrict rows to the filter selected in the Layer Mask tab
    // (SessionState::mask_filter_name). Off leaves the sheet unfiltered.
    bool enable_mask = false;
    // §A2 Layer Mask Follow Selected Mask (Title Button: Follow Mask): manual "When this option is
    // On, then the sheet will activate masks and the sheet will use the mask selected in the Mask
    // Pool". The selected mask IS SessionState::mask_filter_name, so turning this on both activates
    // the mask and follows whatever Select Mask / the Mask Control bar picked.
    bool follow_mask = false;
    [[nodiscard]] bool mask_active() const { return enable_mask || follow_mask; }
    // §A2 Display: Marker. Manual (key_ws_colors_marker + key_of_sheet_options_display): "The colored
    // markers in the sheets provide additional information of what is affecting the values...
    // By default, the markers are enabled." The port draws the one marker it can support honestly:
    // a red bar (manual: "Red markers indicate active programmer values") at the left of a row whose
    // fixture holds a value in the programmer, and a small yellow bar when the value comes from a
    // sequence (console tracked values). Parked/effect/preset-from-cue markers need per-value
    // provenance this port does not decode and are not drawn.
    bool markers = true;

    // §A2 Display: Columns. The official manual: "Columns is an option in Channel, DMX, Fixture,
    // and Content sheets. Tapping the green input field allows you to set a number of columns in
    // the sheets. The column number is only used in Fixture and Content Sheets if the sheet is in
    // Vertical Sheet Style." Seeded from the onPC 3.9.63.11 Sheet Options field observed showing 20.
    // Applied to the Vertical fixture layout as a cap on fixture columns; Horizontal ignores it.
    int columns = 20;
};

// §A2 Display Fixture ID / Channel ID: the ID text the Fixture Sheet prints for one row, from the
// manual's own rule (key_of_sheet_options_display). With both switches off the dense row number is
// shown (previous behaviour); with either on, the show's stored id is printed, combined with a colon
// ("FixtureID:ChannelID") when the two differ, and "-" when the show carried no id to print.
[[nodiscard]] std::string fixture_sheet_id_text(int row_number, std::uint32_t fixture_id,
                                                std::uint32_t channel_id,
                                                bool show_fixture_id, bool show_channel_id);

// The documented names of the Symbol Output choices, in the manual's order. A name function rather
// than a table in the renderer, so the dialog, the handler and the test agree on the same strings.
[[nodiscard]] const char* symbol_output_name(FixtureDisplay::SymbolOutput s);

// The documented names of the Preset Readout choices (Names / Numbers / Numbers & Names).
[[nodiscard]] const char* preset_readout_name(FixtureDisplay::PresetReadout r);

// The documented names of the Cue Colors choices (Off / On / My Exec).
[[nodiscard]] const char* cue_colors_name(FixtureDisplay::CueColors c);

// Cue Colors source role for a displayed value (manual "Cue Colors"): magenta = tracked value from a
// selected executor (carried by tracking, not written in the active cue), cyan = altered value in
// the active cue (stored in the active cue). Normal means no cue attribution (e.g. nothing playing
// or a fixture no cue touches). Pure so the renderer and the test agree on the rule.
enum class CueColorRole { Normal, Tracked, Altered };
[[nodiscard]] CueColorRole cue_color_role(const std::map<int, double>& active_cue_values,
                                          const std::map<int, double>& tracked_values, int fixture);

// Fixture Sort as a pure function so the renderer and the test read the SAME rule: when sorting is on,
// the selected fixtures come first in SELECTION ORDER, then everything else in its original order.
// Returns indices into the caller's arrays.
[[nodiscard]] std::vector<std::size_t> fixture_sort_order(std::size_t count,
                                                          const std::vector<int>& selection,
                                                          const std::vector<int>& numbers);

// §A2 Active Only / Prog Only: which fixtures the sheet shows. These two title buttons change WHICH ROWS
// EXIST rather than their order, so they are a filter over the ordered list.
//
//   Active Only -> fixtures holding a LIVE programmer value (what drives output)
//   Prog Only   -> fixtures anywhere in the programmer, live OR released (what the desk still prints)
//
// Active Only wins when both are set: the intersection of the two sets IS the active set. With neither
// set the list comes back untouched, which is why this returns indices rather than a predicate -- the
// caller keeps one code path for drawing and hit-testing.
[[nodiscard]] std::vector<std::size_t> fixture_row_filter(std::vector<std::size_t> order,
                                                          const std::vector<int>& numbers,
                                                          const std::vector<int>& active,
                                                          const std::vector<int>& released,
                                                          bool active_only,
                                                          bool prog_only);

struct FixtureSheetLayout {
    int header_h = 14;
    int row_h = 14;
    int rows_top = 0; // first row's y
    int max_rows = 0; // how many rows fit
    // §A2 Display Font: the sheet's text height in pixels (onPC "Small Select Font": 10..22, default
    // 12). Row height grows with it so a larger font is not clipped into the next row.
    int font_h = 12;
    // §A2: the x where the LEVEL column starts, relative to the sheet's left edge. It lives in the
    // layout, not in the renderer, because the address text changes width with the footprint
    // ("U1 @ 1" vs "U1 @ 1 +7") and appending the level produced "U1 @ 1 +7100%" -- measured, so a
    // column needs its own coordinate rather than whatever x the previous column happened to end at.
    int level_offset = 200;
    // §A2 Attribute columns (A/B #12): the desk's Fixture Sheet carries one column per attribute
    // (Position, Gob01, Gob02, Color1, MixColor), not just a Dimmer level. The x of each column lives
    // here for the same reason level_offset does: a column whose position is computed by appending to
    // the previous column's text is not a column.
    //
    // `attribute_offsets[i]` belongs to `attribute_columns[i]`; both are filled together, so they can
    // never disagree in length.
    std::vector<int> attribute_offsets;
    // Width reserved per attribute cell. Fixed, not measured from the text: every row prints through
    // the same readout, so the widest value is known and a text-measured column would jitter by row.
    int attribute_width = 56;
};
// `font_h` is the Display Font size (10..22; <=0 keeps the default 12). The row height tracks it.
[[nodiscard]] FixtureSheetLayout fixture_sheet_layout(int sheet_y, int sheet_h, int font_h = 12);

// Lays out the attribute columns to the RIGHT of the level column, one fixed-width cell each, and
// returns the offsets. Split from fixture_sheet_layout because the column COUNT depends on the show --
// the layout cannot know it, and a layout function that silently varied with show data could not be
// tested without a show file.
[[nodiscard]] std::vector<int> attribute_column_offsets(int level_offset, int column_count,
                                                        int cell_width);

// How wide each attribute cell can be in a window of `available_width`, or 0 when not even one legible
// column fits.
//
// Measured on the real sheet: eleven features at the preferred 56 px want 872 px and the Fixture Sheet's
// own window is 563 px, so the old fixed width silently drew ONE column and let the rest fall off the
// `break`. A column that cannot be drawn must not be counted as drawn -- and the honest response to a
// narrow window is fewer columns at a readable width, never eleven at four pixels each.
[[nodiscard]] int attribute_fit_cell_width(int level_offset, int available_width, int column_count,
                                           int preferred_width, int minimum_width);

// Row index at `py`, or -1 when the point is in the header, above the first row, past the last
// drawn row, or outside the sheet. The horizontal axis is not constrained: a fixture row is one
// target across its width (fixture id, address and level all select the fixture).
int fixture_row_at_point(const FixtureSheetLayout& layout, int sheet_y, int px, int py);

// ---- Fixture Sheet, Vertical style (§A2 "Display: Sheet Style") -----------------------------
//
// The manual defines Vertical as "fixtures as columns and Attributes as rows" -- the transpose of
// Horizontal. Geometry lives here, like the horizontal layout, so the renderer and the click
// handler cannot disagree about which fixture column a point lands in.
struct FixtureVerticalLayout {
    int label_w = 80;  // width of the attribute-label column on the left
    int col_w = 56;    // width of one fixture column
    int header_h = 14; // fixture-id header strip at the top
    int row_h = 14;
    int rows_top = 0;  // y of the first attribute row (below the id strip)
    int max_cols = 0;  // fixture columns that fit
    int max_rows = 0;  // attribute rows that fit
    int font_h = 12;   // §A2 Display Font size (10..22; default 12)
};
// `columns_override` (0 = none) caps the fixture columns at the Sheet Options Columns value. The
// manual restricts Columns to Vertical Style for the Fixture Sheet, so only this layout reads it.
// `font_h` is the Display Font size; the row height and column width grow with it.
[[nodiscard]] FixtureVerticalLayout fixture_vertical_layout(int sheet_x, int sheet_y, int sheet_w,
                                                             int sheet_h, int columns_override = 0,
                                                             int font_h = 12);
// x of fixture column `col` (0-based, after the label column).
[[nodiscard]] int fixture_vertical_column_x(const FixtureVerticalLayout& layout, int sheet_x,
                                            int col);
// Fixture column under (px, py), or -1 in the label column, header outside columns, or past the
// last column. The whole column (id strip + value rows) selects the fixture, as a whole horizontal
// row does.
[[nodiscard]] int fixture_column_at_point(const FixtureVerticalLayout& layout, int sheet_x,
                                          int sheet_y, int sheet_w, int sheet_h, int px, int py,
                                          int fixture_count);

} // namespace gma2port

#include "gma2port/cell_edit.hpp"
#include "gma2port/console.hpp"
#include "gma2port/show_summary.hpp"
#include <charconv>

#include <algorithm>
#include <cstdio>
#include <cctype>

namespace gma2port {

int cue_number_from_row(const std::string& number) {
    const auto dot=number.find('.');
    const auto* start=number.data()+(dot==std::string::npos?0:dot+1);
    const auto* end=number.data()+number.size();
    int value=0;
    const auto parsed=std::from_chars(start,end,value);
    return parsed.ec==std::errc{} && parsed.ptr==end && value>0 ? value : 0;
}

std::vector<std::size_t> visible_cue_rows(const ShowSummary& show,int sequence,
    std::size_t scroll,std::size_t visible,bool autoscroll,int active_cue) {
    std::vector<std::size_t> filtered;
    if(sequence<=0 || visible==0) return filtered;
    for(std::size_t i=0;i<show.cues.size();++i)
      if(i<show.cue_sequences.size() && show.cue_sequences[i]==static_cast<std::size_t>(sequence))
        filtered.push_back(i);
    if(autoscroll && active_cue>0)
      for(std::size_t r=0;r<filtered.size();++r)
        if(cue_number_from_row(show.cues[filtered[r]].number)==active_cue) {
          scroll=cue_autoscroll_start(true,r,visible,scroll); break;
        }
    scroll=std::min(scroll,filtered.size());
    const auto end=std::min(filtered.size(),scroll+std::min(visible,filtered.size()-scroll));
    return {filtered.begin()+static_cast<std::ptrdiff_t>(scroll),
            filtered.begin()+static_cast<std::ptrdiff_t>(end)};
}

const char* cue_column_name(CueColumn c) {
    switch (c) {
    case CueColumn::Number:
        return "Number";
    case CueColumn::Name:
        return "Name";
    case CueColumn::Trig:
        return "Trig";
    case CueColumn::TrigTime:
        return "Trig Time";
    case CueColumn::Fade:
        return "Fade";
    case CueColumn::OutFade:
        return "Out Fade";
    case CueColumn::Delay:
        return "Delay";
    case CueColumn::OutDelay:
        return "Out Delay";
    case CueColumn::Cmd:
        return "CMD";
    case CueColumn::Info:
        return "Info";
    case CueColumn::Mode:
        return "Mode";
    }
    return "";
}

const char* cue_column_heading(CueColumn c) { return cue_column_name(c); }

CueColumn cue_column_at(std::size_t i) {
    const CueColumn all[kCueColumnCount] = {
        CueColumn::Number, CueColumn::Name,   CueColumn::Trig,  CueColumn::TrigTime,
        CueColumn::Fade,   CueColumn::OutFade, CueColumn::Delay, CueColumn::OutDelay,
        CueColumn::Cmd,    CueColumn::Info,   CueColumn::Mode};
    return i < kCueColumnCount ? all[i] : CueColumn::Number;
}

// The cell's TYPE chooses the editor. Returning None for anything unrecognised is deliberate: a
// generic text box on a timing cell would happily write "abc" into a fade.
CellEditor cue_column_editor(CueColumn c) {
    switch (c) {
    case CueColumn::Number:
        return CellEditor::Number;
    case CueColumn::Name:
    case CueColumn::Info:
        return CellEditor::Text;
    case CueColumn::Trig:
        return CellEditor::Choice;
    case CueColumn::TrigTime:
    case CueColumn::Fade:
    case CueColumn::OutFade:
    case CueColumn::Delay:
    case CueColumn::OutDelay:
        return CellEditor::Time;
    case CueColumn::Cmd:
        return CellEditor::Command;
    case CueColumn::Mode:
        // Mode is a WORD with exactly two values here, so it is a choice, not free text: a text box
        // would let "blok" be typed and read as nothing.
        return CellEditor::Choice;
    }
    return CellEditor::None;
}

const char* trigger_choice_name(std::size_t i) {
    switch (i) {
    case 0:
        return "Go";
    case 1:
        return "Time";
    case 2:
        return "Follow";
    default:
        return "";
    }
}

int trigger_choice_from_name(const std::string& word) {
    std::string lower = word;
    for (char& ch : lower)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    for (std::size_t i = 0; i < kTriggerChoiceCount; ++i) {
        std::string name = trigger_choice_name(i);
        for (char& ch : name)
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (lower == name)
            return static_cast<int>(i);
    }
    return -1;
}

std::string cue_trigger_from_console(const Console* console, int sequence, int number) {
    if (console == nullptr)
        return std::string();
    const StoredCue* cue = console->find_cue(sequence, number);
    if (cue == nullptr)
        return std::string();
    switch (cue->timing.trigger) {
    case CueTrigger::Go:
        return std::string("Go");
    case CueTrigger::Time:
        return std::string("Time");
    case CueTrigger::Follow:
        return std::string("Follow");
    }
    return std::string();
}

CueCell cue_cell(const CueCellValues& v, CueColumn c) {
    CueCell cell;
    cell.column = c;
    cell.editor = cue_column_editor(c);
    switch (c) {
    case CueColumn::Number:
        cell.text = std::to_string(v.number);
        break;
    case CueColumn::Name:
        cell.text = v.name;
        break;
    case CueColumn::Trig:
        cell.text = v.trigger;
        cell.choice = trigger_choice_from_name(v.trigger);
        break;
    case CueColumn::TrigTime:
        cell.text = v.trigger_time;
        // A trigger time only means something when the trigger is Time or Follow. Marking it
        // non-editable (rather than silently accepting a value) is the honest answer.
        cell.editable = trigger_choice_from_name(v.trigger) > 0;
        break;
    case CueColumn::Fade:
        cell.text = v.fade;
        break;
    case CueColumn::OutFade:
        cell.text = v.out_fade;
        break;
    case CueColumn::Delay:
        cell.text = v.delay;
        break;
    case CueColumn::OutDelay:
        cell.text = v.out_delay;
        break;
    case CueColumn::Cmd:
        cell.text = v.cmd;
        break;
    case CueColumn::Info:
        cell.text = v.info;
        break;
    case CueColumn::Mode:
        cell.text = v.mode;
        break;
    }
    return cell;
}

std::vector<CueCell> cue_row_cells(const CueCellValues& v) {
    std::vector<CueCell> out;
    out.reserve(kCueColumnCount);
    for (std::size_t i = 0; i < kCueColumnCount; ++i)
        out.push_back(cue_cell(v, cue_column_at(i)));
    return out;
}

const char* executor_editor_action_name(std::size_t i) {
    switch (i) {
    case 0:
        return "Edit Previous Cue";
    case 1:
        return "Edit Current Cue";
    case 2:
        return "Edit Next Cue";
    case 3:
        return "Cmd Disable";
    case 4:
        return "Test Cmd";
    case 5:
        return "Label";
    default:
        return "";
    }
}

bool fixture_sheet_click_selects(int fixture_id) { return fixture_id > 0; }

std::string fixture_sheet_id_text(int row_number, std::uint32_t fixture_id,
                                  std::uint32_t channel_id, bool show_fixture_id,
                                  bool show_channel_id) {
    if (!show_fixture_id && !show_channel_id)
        return std::to_string(row_number);
    if (show_fixture_id && show_channel_id) {
        if (fixture_id != 0 && channel_id != 0)
            return fixture_id == channel_id ? std::to_string(fixture_id)
                                            : std::to_string(fixture_id) + ":" +
                                                  std::to_string(channel_id);
        if (fixture_id != 0)
            return std::to_string(fixture_id);
        if (channel_id != 0)
            return std::to_string(channel_id);
        return "-";
    }
    const std::uint32_t want = show_fixture_id ? fixture_id : channel_id;
    return want != 0 ? std::to_string(want) : std::string("-");
}

const char* patch_column_heading(PatchColumn c) {
    switch (c) {
    case PatchColumn::FixID:
        return "FixID";
    case PatchColumn::ChaID:
        return "ChaID";
    case PatchColumn::Name:
        return "Name";
    case PatchColumn::FixtureType:
        return "Fixture Type";
    case PatchColumn::Patch:
        return "Patch";
    }
    return "";
}

CellEditor patch_column_editor(PatchColumn c) {
    switch (c) {
    case PatchColumn::FixID:
    case PatchColumn::ChaID:
        return CellEditor::Number;
    case PatchColumn::Name:
        return CellEditor::Text;
    case PatchColumn::FixtureType:
        return CellEditor::Choice;
    case PatchColumn::Patch:
        return CellEditor::Text; // "universe.address", e.g. 1.101
    }
    return CellEditor::None;
}

const char* wizard_field_name(std::size_t i) {
    switch (i) {
    case 0:
        return "Fixture Type";
    case 1:
        return "Library Type";
    case 2:
        return "Quantity";
    case 3:
        return "Fixture ID";
    case 4:
        return "Channel ID";
    case 5:
        return "Start Address";
    case 6:
        return "Apply";
    default:
        return "";
    }
}

namespace {
bool overlaps(const DmxRange& a, const DmxRange& b) {
    if (a.universe != b.universe)
        return false; // different universes never collide
    return !(a.end() < b.address || b.end() < a.address);
}
} // namespace

bool dmx_overlaps(const DmxRange& probe, const std::vector<DmxRange>& existing) {
    return dmx_first_collision(probe, existing) >= 0;
}

int dmx_first_collision(const DmxRange& probe, const std::vector<DmxRange>& existing) {
    for (std::size_t i = 0; i < existing.size(); ++i)
        if (overlaps(probe, existing[i]))
            return static_cast<int>(i);
    return -1;
}

namespace {
// Natural (unfitted) column widths: the same proportional weights scaled by a font-dependent unit
// so a 12 pt sheet gives Number 56 px and Name 140 px, and the whole 11-column table is 756 px.
// Sum of kWeight is 108.
constexpr int kCueWeight[kCueColumnCount] = {8, 20, 7, 8, 8, 8, 8, 8, 15, 10, 8};
int cue_natural_unit(int font_h) {
    const int f = (font_h >= 8 && font_h <= 32) ? font_h : 12;
    return std::max(6, (f + 2) / 2);
}
} // namespace

int cue_hscroll_content_width(int font_h) {
    const int unit = cue_natural_unit(font_h);
    int total = 0;
    for (int i = 0; i < static_cast<int>(kCueColumnCount); ++i)
        total += std::max(24, kCueWeight[i] * unit);
    return total;
}

int cue_hscroll_max(int body_w, int font_h) {
    return std::max(0, cue_hscroll_content_width(font_h) - std::max(0, body_w));
}

CueColumnLayout cue_column_layout(int sheet_x, int sheet_y, int sheet_w, int sheet_h,
                                  int font_h, int scroll_px, bool natural_width) {
    CueColumnLayout l;
    l.header_h = 14;
    // §A4 Display Font: header and row height track the font size (12 -> 14, the previous fixed
    // values).
    if (font_h >= 8 && font_h <= 32) {
        l.header_h = std::max(l.header_h, font_h + 2);
        l.row_h = std::max(14, font_h + 2);
    } else {
        l.row_h = 14;
    }
    // Rows are 14px tall like every other list in this port, at least three of them.
    const int avail = sheet_h - l.header_h - 2;
    if (avail < l.row_h * 3)
        l.row_h = std::max(8, avail / 3);
    // Proportional weights: Number and the times are narrow, Name/CMD/Info are wide. Sum is whatever the
    // table says -- it was hardcoded as "100" in a comment while the entries summed to 100 for ten
    // columns, and adding Mode made the table eleven long. The divisor is computed from the table, so a
    // column can never be added to the enum and forgotten here.
    if (natural_width) {
        // Natural widths, table shifted left by scroll_px (clamped to the content so a stale
        // offset cannot blank the sheet).
        const int unit = cue_natural_unit(font_h);
        const int content = cue_hscroll_content_width(font_h);
        const int max_scroll = std::max(0, content - std::max(0, sheet_w));
        const int sc = std::max(0, std::min(scroll_px, max_scroll));
        int cx = sheet_x + 1 - sc;
        for (std::size_t i = 0; i < kCueColumnCount; ++i) {
            const int w = std::max(24, kCueWeight[i] * unit);
            l.x[i] = cx;
            l.w[i] = w;
            cx += w;
        }
        static_cast<void>(sheet_y);
        return l;
    }
    // Fitted layout (default): proportional widths that fill the sheet exactly, using the shared
    // kCueWeight table (the old local kWeight of the same values is gone).
    int total = 0;
    for (int i = 0; i < static_cast<int>(kCueColumnCount); ++i)
        total += kCueWeight[i];
    int cx = sheet_x + 1;
    const int usable = std::max(0, sheet_w - 2);
    int acc = 0;
    for (std::size_t i = 0; i < kCueColumnCount; ++i) {
        acc += kCueWeight[i];
        const int next = sheet_x + 1 + static_cast<int>(static_cast<long long>(usable) * acc / total);
        l.x[i] = cx;
        l.w[i] = std::max(0, next - cx);
        cx = next;
    }
    static_cast<void>(sheet_y);
    return l;
}

std::size_t cue_visible_columns(int sheet_w) {
    // Below 240px the wide columns are dropped; below 120px only Number and Name remain. Refusing to
    // draw a column is better than drawing it two pixels wide.
    if (sheet_w < 120)
        return 2;
    if (sheet_w < 240)
        return 5;
    if (sheet_w < 420)
        return 8;
    return kCueColumnCount;
}

// ---- §A4 Set1-Set10 -----------------------------------------------------------------------------
namespace {
// Intent, not invention: each set groups columns the spec itself names. The spec lists Set1..Set10 in
// every sheet's Title Buttons (§A2, §A3, §A4, §A5) but never says which columns each holds, so
// membership beyond Set1 is DERIVED from the column names the spec does give and marked unverified.
//
// Ten sets exist because the spec names ten. Offering five and refusing "Set6" with "not a Sequence
// Executor Sheet set" was this port inventing a limit the prompt does not contain -- the same class of
// error as a fake menu. Every set below admits a DISTINCT, non-empty subset of the eleven decoded
// columns, so none of them is a decorative duplicate of another.
const CueColumnSet kColumnSets[kCueColumnSetCount] = {
    {"Set1", "all decoded columns", true},
    {"Set2", "cue identity and timing (unverified grouping)", false},
    {"Set3", "triggering only (unverified grouping)", false},
    {"Set4", "commands and notes (unverified grouping)", false},
    {"Set5", "timing in and out together (unverified grouping)", false},
    {"Set6", "fades only, in and out (unverified grouping)", false},
    {"Set7", "delays only, in and out (unverified grouping)", false},
    {"Set8", "trigger time and mode (unverified grouping)", false},
    {"Set9", "identity and name only (unverified grouping)", false},
    {"Set10", "information and mode (unverified grouping)", false},
};
} // namespace

const CueColumnSet& cue_column_set(std::size_t index) {
    return kColumnSets[index < kCueColumnSetCount ? index : 0];
}

bool cue_column_in_set(std::size_t set_index, CueColumn column) {
    // Set1 is everything; an out-of-range index falls back to everything rather than to nothing, so a
    // bad index cannot blank the sheet.
    if (set_index == 0 || set_index >= kCueColumnSetCount)
        return true;
    // Number and Name are never dropped: a cue sheet that cannot say which cue it is, is not a cue sheet.
    if (column == CueColumn::Number || column == CueColumn::Name)
        return true;
    switch (set_index) {
    case 1: // identity + timing
        return column == CueColumn::TrigTime || column == CueColumn::Fade ||
               column == CueColumn::Delay;
    case 2: // triggering
        return column == CueColumn::Trig;
    case 3: // commands + notes
        return column == CueColumn::Cmd || column == CueColumn::Info;
    case 4: // all timing, in and out
        return column == CueColumn::TrigTime || column == CueColumn::Fade ||
               column == CueColumn::Delay || column == CueColumn::OutFade ||
               column == CueColumn::OutDelay;
    case 5: // fades only
        return column == CueColumn::Fade || column == CueColumn::OutFade;
    case 6: // delays only
        return column == CueColumn::Delay || column == CueColumn::OutDelay;
    case 7: // trigger time and mode
        return column == CueColumn::TrigTime || column == CueColumn::Mode;
    case 8: // identity only -- Number and Name are all this set admits beyond them
        return false;
    case 9: // information and mode
        return column == CueColumn::Info || column == CueColumn::Mode;
    default:
        return true;
    }
}

std::size_t cue_visible_columns(std::size_t set_index, int sheet_w) {
    // The width cap still applies, but a SET is a narrower list, so the count is the number of decoded
    // columns the set admits, capped by what fits. Counting only admitted columns keeps the header and
    // the body in step -- a header drawn from the set and a body drawn from the full list would put
    // "Fade" over a Cmd value.
    const std::size_t fit = cue_visible_columns(sheet_w);
    std::size_t admitted = 0;
    for (std::size_t i = 0; i < kCueColumnCount; ++i)
        if (cue_column_in_set(set_index, cue_column_at(i)))
            ++admitted;
    return admitted < fit ? admitted : fit;
}

bool cue_column_is_timing(CueColumn c) {
    switch (c) {
    case CueColumn::TrigTime:
    case CueColumn::Fade:
    case CueColumn::OutFade:
    case CueColumn::Delay:
    case CueColumn::OutDelay:
        return true;
    case CueColumn::Number:
    case CueColumn::Name:
    case CueColumn::Trig:
    case CueColumn::Cmd:
    case CueColumn::Info:
    case CueColumn::Mode:
        return false;
    }
    return false;
}

bool cue_cell_visible(bool hide_timing_countdown, CueColumn c) {
    // Only timing cells are affected, and only when the switch is on. Everything else stays, so the row
    // keeps its layout and a click cannot land in the column next door.
    return !(hide_timing_countdown && cue_column_is_timing(c));
}

std::size_t cue_autoscroll_start(bool autoscroll, std::size_t current_row, std::size_t visible_rows,
                                 std::size_t manual_scroll) {
    // Off: the operator's scroll is theirs. Returning anything else here would make the switch act
    // even when it is off.
    if (!autoscroll || visible_rows == 0)
        return manual_scroll;
    // Above the window: bring it to the top.
    if (current_row < manual_scroll)
        return current_row;
    // Already visible: leave the view alone. This is the difference between autoscroll and "jump to the
    // playhead" -- the operator keeps the context they were reading.
    if (current_row < manual_scroll + visible_rows)
        return manual_scroll;
    // Below the window: scroll by the smallest amount that shows it, i.e. put it on the LAST visible
    // row rather than at the top.
    return current_row - visible_rows + 1;
}

int cue_column_at_point(const CueColumnLayout& layout, int sheet_y, int px, int py) {
    if (py < sheet_y + layout.header_h)
        return -1;
    for (std::size_t i = 0; i < kCueColumnCount; ++i) {
        if (layout.w[i] > 0 && px >= layout.x[i] && px < layout.x[i] + layout.w[i])
            return static_cast<int>(i);
    }
    return -1;
}

int cue_row_at_point(const CueColumnLayout& layout, int sheet_x, int sheet_y, int px, int py) {
    // px matters: a point past the LAST column is outside the sheet, and refusing it here is what
    // stops a click beyond the table from selecting a row that is not there.
    const int right = layout.x[kCueColumnCount - 1] + layout.w[kCueColumnCount - 1];
    if (px < sheet_x || px > right + 1)
        return -1;
    const int top = sheet_y + layout.header_h;
    if (py < top || layout.row_h <= 0)
        return -1;
    return (py - top) / layout.row_h;
}

std::string format_time(const std::optional<double>& seconds) {
    if (!seconds.has_value())
        return std::string(); // absent is NOT zero: zero is an instant time
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.3f", *seconds);
    std::string s(buf);
    // Trim trailing zeros but keep at least one decimal, so 2.000 reads as "2.0".
    while (s.size() > 2 && s.back() == '0' && s[s.size() - 2] != '.')
        s.pop_back();
    return s;
}

// Fixture Sort. The manual is explicit: "The selected fixtures are displayed first in the sheets and
// they are displayed in the selection order." That is exactly implementable because the programmer
// keeps an ORDERED selection vector -- so this is a real sort, not a pretend one.
//
// Returns indices into the caller's arrays. A fixture number in `selection` that is not present in
// `numbers` is skipped rather than inventing a row for it; a number appearing twice in `numbers`
// keeps both original rows (the secondary pass is stable and never drops data).
const char* preset_readout_name(FixtureDisplay::PresetReadout r) {
    switch (r) {
    case FixtureDisplay::PresetReadout::Names:
        return "Names";
    case FixtureDisplay::PresetReadout::Numbers:
        return "Numbers";
    case FixtureDisplay::PresetReadout::NumbersAndNames:
        return "Numbers & Names";
    }
    return "Numbers";
}

const char* symbol_output_name(FixtureDisplay::SymbolOutput s) {
    switch (s) {
    case FixtureDisplay::SymbolOutput::None:
        return "None";
    case FixtureDisplay::SymbolOutput::Auto:
        return "Auto";
    case FixtureDisplay::SymbolOutput::ValueLayer:
        return "Value Layer";
    case FixtureDisplay::SymbolOutput::OutputLayer:
        return "Output Layer";
    case FixtureDisplay::SymbolOutput::DmxLayer:
        return "DMX Layer";
    }
    return "";
}

const char* cue_colors_name(FixtureDisplay::CueColors c) {
    switch (c) {
    case FixtureDisplay::CueColors::Off:
        return "Off";
    case FixtureDisplay::CueColors::On:
        return "On";
    case FixtureDisplay::CueColors::MyExec:
        return "My Exec";
    }
    return "";
}

CueColorRole cue_color_role(const std::map<int, double>& active_cue_values,
                            const std::map<int, double>& tracked_values, int fixture) {
    if (fixture <= 0)
        return CueColorRole::Normal;
    if (active_cue_values.find(fixture) != active_cue_values.end())
        return CueColorRole::Altered;
    if (tracked_values.find(fixture) != tracked_values.end())
        return CueColorRole::Tracked;
    return CueColorRole::Normal;
}

std::vector<std::size_t> fixture_sort_order(std::size_t count,
                                           const std::vector<int>& selection,
                                           const std::vector<int>& numbers) {
    std::vector<std::size_t> order;
    order.reserve(count);
    std::vector<bool> taken(count, false);

    // Selected fixtures first, in SELECTION order (not in sheet order) -- that is the documented
    // behaviour and the reason the sort is worth having.
    for (const int sel : selection) {
        for (std::size_t i = 0; i < count && i < numbers.size(); ++i) {
            if (!taken[i] && numbers[i] == sel) {
                taken[i] = true;
                order.push_back(i);
                break;
            }
        }
    }
    // Then everything else in its original order. Stable, so an unselected sheet looks unchanged.
    for (std::size_t i = 0; i < count; ++i)
        if (!taken[i])
            order.push_back(i);
    return order;
}

std::vector<std::size_t> fixture_row_filter(std::vector<std::size_t> order,
                                            const std::vector<int>& numbers,
                                            const std::vector<int>& active,
                                            const std::vector<int>& released,
                                            bool active_only,
                                            bool prog_only) {
    if (!active_only && !prog_only)
        return order; // neither button: the sheet is the whole patch

    // Membership sets, built once. The programmer hands out sorted vectors, so a linear scan per row
    // would be quadratic over the whole patch; the sets make it one pass each.
    std::map<int, bool> is_active;
    for (int n : active)
        is_active[n] = true;
    std::map<int, bool> in_prog;
    for (int n : active)
        in_prog[n] = true;
    for (int n : released)
        in_prog[n] = true;

    std::vector<std::size_t> kept;
    kept.reserve(order.size());
    for (const std::size_t idx : order) {
        // `numbers[idx]` IS the fixture number the programmer keys its maps by. An earlier version of
        // this loop parsed the number out of the INDEX, which would have filtered on row position and
        // matched whatever fixture happened to share that number.
        if (idx >= numbers.size())
            continue;
        const int fno = numbers[idx];
        const bool hit = active_only ? is_active.find(fno) != is_active.end()
                                     : in_prog.find(fno) != in_prog.end();
        if (hit)
            kept.push_back(idx);
    }
    return kept;
}

FixtureSheetLayout fixture_sheet_layout(int sheet_y, int sheet_h, int font_h) {
    FixtureSheetLayout l;
    // §A2 Display Font: the text height comes from the Sheet Options Font cell (10..22, default 12).
    // Row height is text height + 2 px padding, floored at the classic 14 so the default 12 keeps the
    // exact previous geometry (12 + 2 = 14).
    if (font_h >= 8 && font_h <= 32) {
        l.font_h = font_h;
        l.row_h = std::max(l.row_h, font_h + 2);
        l.header_h = std::max(l.header_h, font_h + 2);
    }
    l.rows_top = sheet_y + l.header_h;
    // At least one row must exist in a usable window; a sheet so short that no row fits reports
    // zero rather than pretending to hold a row it cannot draw.
    const int below = sheet_y + sheet_h - l.rows_top;
    l.max_rows = below <= 0 ? 0 : below / l.row_h;
    return l;
}

int attribute_fit_cell_width(int level_offset, int available_width, int column_count,
                             int preferred_width, int minimum_width) {
    if (column_count <= 0 || available_width <= 0)
        return 0;
    // Room left after the level column: the attribute columns live to its right and inside the window.
    const int room = available_width - level_offset - 6;
    if (room <= 0)
        return 0;
    const int fit = room / column_count;
    if (fit >= preferred_width)
        return preferred_width; // plenty of space: keep the readable width rather than stretching
    if (fit < minimum_width)
        return 0; // not even one legible column fits
    return fit;
}

std::vector<int> attribute_column_offsets(int level_offset, int column_count, int cell_width) {
    std::vector<int> out;
    if (column_count <= 0 || cell_width <= 0)
        return out;
    out.reserve(static_cast<std::size_t>(column_count));
    // The level column needs room for its own widest readout ("100.0%" is six characters, but Hex and
    // Decimal readouts are wider), so the first attribute starts one full cell to its right rather than
    // sharing its space.
    int x = level_offset + cell_width;
    for (int i = 0; i < column_count; ++i) {
        out.push_back(x);
        x += cell_width;
    }
    return out;
}

int fixture_row_at_point(const FixtureSheetLayout& layout, int sheet_y, int px, int py) {
    const int top = layout.rows_top;
    if (py < top || layout.row_h <= 0)
        return -1;
    const int last = top + layout.max_rows * layout.row_h;
    if (py >= last)
        return -1; // below the last drawn row: empty space, not a row
    static_cast<void>(sheet_y);
    static_cast<void>(px);
    return (py - top) / layout.row_h;
}

FixtureVerticalLayout fixture_vertical_layout(int sheet_x, int sheet_y, int sheet_w,
                                              int sheet_h, int columns_override, int font_h) {
    FixtureVerticalLayout l;
    // §A2 Display Font: row height tracks the font size (default 12 -> 14), and a wider font needs a
    // wider column so the fixture id/value is not clipped. The default keeps the previous geometry.
    if (font_h >= 8 && font_h <= 32) {
        l.font_h = font_h;
        l.row_h = std::max(l.row_h, font_h + 2);
        l.header_h = std::max(l.header_h, font_h + 2);
        l.col_w = std::max(l.col_w, font_h * 5);
    }
    l.rows_top = sheet_y + l.header_h;
    const int room_w = sheet_w - l.label_w;
    l.max_cols = (room_w <= 0 || l.col_w <= 0) ? 0 : room_w / l.col_w;
    // §A2 Display Columns: manual — "The column number is only used in Fixture and Content Sheets
    // if the sheet is in Vertical Sheet Style." A positive override caps the fixture columns; the
    // window width still limits them (never draw past the window edge).
    if (columns_override > 0 && l.max_cols > columns_override)
        l.max_cols = columns_override;
    const int below = sheet_y + sheet_h - l.rows_top;
    l.max_rows = (below <= 0 || l.row_h <= 0) ? 0 : below / l.row_h;
    static_cast<void>(sheet_x);
    return l;
}

int fixture_vertical_column_x(const FixtureVerticalLayout& layout, int sheet_x, int col) {
    return sheet_x + layout.label_w + col * layout.col_w;
}

int fixture_column_at_point(const FixtureVerticalLayout& layout, int sheet_x, int sheet_y,
                            int sheet_w, int sheet_h, int px, int py, int fixture_count) {
    if (layout.col_w <= 0 || layout.max_cols <= 0)
        return -1;
    // The whole fixture column (id strip and value rows) selects that fixture, mirroring the
    // horizontal sheet where a fixture row is one target across its width.
    if (px < sheet_x + layout.label_w || px >= sheet_x + sheet_w)
        return -1;
    if (py < sheet_y || py >= sheet_y + sheet_h)
        return -1;
    const int col = (px - (sheet_x + layout.label_w)) / layout.col_w;
    if (col < 0 || col >= layout.max_cols || col >= fixture_count)
        return -1;
    return col;
}

} // namespace gma2port

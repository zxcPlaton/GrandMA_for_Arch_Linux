#include "gma2port/cell_edit.hpp"

#include <algorithm>
#include <cctype>

namespace gma2port {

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
    }
    return "";
}

const char* cue_column_heading(CueColumn c) { return cue_column_name(c); }

CueColumn cue_column_at(std::size_t i) {
    const CueColumn all[kCueColumnCount] = {
        CueColumn::Number, CueColumn::Name,   CueColumn::Trig,  CueColumn::TrigTime,
        CueColumn::Fade,   CueColumn::OutFade, CueColumn::Delay, CueColumn::OutDelay,
        CueColumn::Cmd,    CueColumn::Info};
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

} // namespace gma2port

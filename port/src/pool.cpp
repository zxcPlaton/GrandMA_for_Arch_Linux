#include "gma2port/pool.hpp"

#include <cctype>

namespace gma2port {

const char* pool_kind_name(PoolKind k) {
    switch (k) {
    case PoolKind::Group:
        return "Group";
    case PoolKind::Preset:
        return "Preset";
    case PoolKind::Sequence:
        return "Sequence";
    case PoolKind::Macro:
        return "Macro";
    case PoolKind::Effect:
        return "Effect";
    case PoolKind::Fixture:
        return "Fixture";
    case PoolKind::Timer:
        return "Timer";
    }
    return "";
}

const char* pool_kind_keyword(PoolKind k) {
    switch (k) {
    case PoolKind::Group:
        return "group";
    case PoolKind::Preset:
        return "preset";
    case PoolKind::Sequence:
        return "sequence";
    case PoolKind::Macro:
        return "macro";
    case PoolKind::Effect:
        return "effect";
    case PoolKind::Fixture:
        return "fixture";
    case PoolKind::Timer:
        return "timer";
    }
    return "";
}

const char* pool_action_name(PoolAction a) {
    switch (a) {
    case PoolAction::None:
        return "None";
    case PoolAction::Select:
        return "Select";
    case PoolAction::Store:
        return "Store";
    case PoolAction::Delete:
        return "Delete";
    case PoolAction::Copy:
        return "Copy";
    case PoolAction::Move:
        return "Move";
    case PoolAction::Edit:
        return "Edit";
    case PoolAction::Refused:
        return "Refused";
    }
    return "";
}

PendingVerb pending_verb_from_word(const std::string& word) {
    std::string lower;
    lower.reserve(word.size());
    for (char ch : word)
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    if (lower == "store")
        return PendingVerb::Store;
    if (lower == "delete")
        return PendingVerb::Delete;
    if (lower == "copy")
        return PendingVerb::Copy;
    if (lower == "move")
        return PendingVerb::Move;
    if (lower == "edit")
        return PendingVerb::Edit;
    if (lower == "update")
        return PendingVerb::Update;
    if (lower == "off")
        return PendingVerb::Off;
    if (lower == "select")
        return PendingVerb::Select;
    return PendingVerb::None;
}

bool pool_kind_has_go(PoolKind k) {
    // Only a sequence carries a playhead. A group, a preset, a macro, an effect, a fixture and a timer
    // do not, so drawing a Go on them would be the uniform fake set of buttons the spec forbids.
    return k == PoolKind::Sequence;
}

PoolClick pool_click(PoolKind kind, PendingVerb verb, bool has_objects) {
    PoolClick out;
    switch (verb) {
    case PendingVerb::None:
        // A plain click. For a pool whose objects are selections (group, preset) that means SELECT.
        // A fixture cell selects the fixture. An EMPTY cell has nothing to select, so it refuses
        // rather than silently clearing the selection.
        if (!has_objects) {
            out.action = PoolAction::Refused;
            out.reason = "this cell is empty, nothing to select";
            return out;
        }
        if (kind == PoolKind::Macro) {
            // A macro pool cell RUNS the macro; it does not "select" it.
            out.action = PoolAction::Select;
            return out;
        }
        out.action = PoolAction::Select;
        return out;
    case PendingVerb::Store:
        // Storing into a cell is always meaningful: it creates or overwrites.
        out.action = PoolAction::Store;
        return out;
    case PendingVerb::Delete:
        if (!has_objects) {
            out.action = PoolAction::Refused;
            out.reason = "cannot delete an empty pool cell";
            return out;
        }
        out.action = PoolAction::Delete;
        return out;
    case PendingVerb::Copy:
        if (!has_objects) {
            out.action = PoolAction::Refused;
            out.reason = "cannot copy from an empty pool cell";
            return out;
        }
        out.action = PoolAction::Copy;
        out.expects_target = true; // this click was the SOURCE
        return out;
    case PendingVerb::Move:
        if (!has_objects) {
            out.action = PoolAction::Refused;
            out.reason = "cannot move from an empty pool cell";
            return out;
        }
        out.action = PoolAction::Move;
        out.expects_target = true;
        return out;
    case PendingVerb::Edit:
        if (!has_objects) {
            out.action = PoolAction::Refused;
            out.reason = "nothing in this cell to edit";
            return out;
        }
        out.action = PoolAction::Edit;
        return out;
    case PendingVerb::Update:
        // Update applies to cues and presets, not to a group or a macro. Refusing by kind is the
        // point: a pool that accepted Update everywhere would be the uniform behaviour the spec bans.
        if (kind == PoolKind::Preset || kind == PoolKind::Sequence) {
            if (!has_objects) {
                out.action = PoolAction::Refused;
                out.reason = "nothing in this cell to update";
                return out;
            }
            out.action = PoolAction::Edit;
            return out;
        }
        out.action = PoolAction::Refused;
        out.reason = "Update does not apply to this pool";
        return out;
    case PendingVerb::Off:
        if (kind == PoolKind::Sequence) {
            out.action = PoolAction::Select;
            return out;
        }
        out.action = PoolAction::Refused;
        out.reason = "Off applies to executors, not to this pool";
        return out;
    case PendingVerb::Select:
        if (!has_objects) {
            out.action = PoolAction::Refused;
            out.reason = "this cell is empty, nothing to select";
            return out;
        }
        out.action = PoolAction::Select;
        return out;
    }
    out.action = PoolAction::Refused;
    out.reason = "unknown pending command";
    return out;
}

} // namespace gma2port

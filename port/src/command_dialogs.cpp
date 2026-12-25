#include "gma2port/command_dialogs.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace gma2port {

const char* assign_type_name(AssignType t) {
    switch (t) {
    case AssignType::Empty:
        return "Empty";
    case AssignType::Sequence:
        return "Sequence";
    case AssignType::GroupMaster:
        return "Group Master";
    case AssignType::SpecialMaster:
        return "Special Master";
    case AssignType::Effect:
        return "Effect";
    case AssignType::Macro:
        return "Macro";
    case AssignType::Timer:
        return "Timer";
    }
    return "";
}

// Builds the list of objects that ACTUALLY EXIST for a given assignable type.
//
// The rule from the spec: "Выбор типа открывает список реально существующих объектов" and "списки
// формируются из текущего состояния шоу, а не из статических примеров." So an empty show yields an
// empty list. Nothing here invents a number to make the dialog look populated.
std::vector<AssignChoice> assign_choices(AssignType type, const Console* console,
                                        const Programmer* programmer) {
    std::vector<AssignChoice> out;
    switch (type) {
    case AssignType::Empty:
        // Deliberately empty: "Empty" is the option that assigns nothing.
        return out;
    case AssignType::Sequence: {
        if (console == nullptr)
            return out;
        // Sequences are discovered from the stored cues, since that is what the console owns.
        std::vector<int> seen;
        for (const auto& c : console->cues()) {
            if (std::find(seen.begin(), seen.end(), c.sequence) != seen.end())
                continue;
            seen.push_back(c.sequence);
            out.push_back(AssignChoice{c.sequence, "Sequence " + std::to_string(c.sequence)});
        }
        std::sort(out.begin(), out.end(),
                  [](const AssignChoice& a, const AssignChoice& b) { return a.number < b.number; });
        return out;
    }
    case AssignType::GroupMaster: {
        if (programmer == nullptr)
            return out;
        for (const auto& [number, fixtures] : programmer->groups()) {
            out.push_back(AssignChoice{number, "Group " + std::to_string(number) + " (" +
                                                  std::to_string(fixtures.size()) + ")"});
        }
        return out;
    }
    case AssignType::Effect: {
        if (console == nullptr)
            return out;
        for (const auto& e : console->effects().effects()) {
            out.push_back(AssignChoice{e.number, e.name.empty() ? "Effect " + std::to_string(e.number)
                                                                : e.name});
        }
        return out;
    }
    case AssignType::Macro: {
        if (console == nullptr)
            return out;
        for (const auto& [number, commands] : console->macros()) {
            out.push_back(AssignChoice{number, "Macro " + std::to_string(number) + " (" +
                                                  std::to_string(commands.size()) + ")"});
        }
        return out;
    }
    case AssignType::SpecialMaster:
    case AssignType::Timer:
        // Documented types whose pools this port does not model yet. Returning an empty list is
        // the honest answer: the type exists in the menu, and it has nothing to offer because
        // nothing of that kind has been created.
        return out;
    }
    return out;
}

// ---- Update Menu ---------------------------------------------------------------------------

UpdateMenu build_update_menu(const Console* console, const Programmer* programmer) {
    UpdateMenu m;
    if (console == nullptr || programmer == nullptr)
        return m;

    m.cues = console->updatable_cues(*programmer);
    // `active` is exactly the condition that lights the key: at least one cue would change.
    m.active = !m.cues.empty();

    // Preset area: the programmer's own presets, which are what Update Preset could touch.
    for (const auto& [number, preset] : programmer->presets()) {
        m.presets.push_back(
            AssignChoice{number, "Preset " + std::to_string(number) + " (" +
                                     std::to_string(preset.values.size()) + ")"});
    }
    // Effect area: the console's effects.
    for (const auto& e : console->effects().effects()) {
        m.effects.push_back(AssignChoice{e.number, e.name.empty() ? "Effect " + std::to_string(e.number)
                                                                  : e.name});
    }
    return m;
}

const char* preset_filter_name(PresetFilter f) {
    switch (f) {
    case PresetFilter::Selective:
        return "Selective";
    case PresetFilter::Global:
        return "Global";
    case PresetFilter::Universal:
        return "Universal";
    case PresetFilter::PresetTypeDefault:
        return "Preset Type Default";
    }
    return "";
}

const char* executor_filter_name(ExecutorFilter f) {
    switch (f) {
    case ExecutorFilter::SelectedExecutorOnly:
        return "Selected Executor only";
    case ExecutorFilter::ExecutorsCalledByMe:
        return "Executors Called By Me";
    case ExecutorFilter::LastCalledExecutorOnly:
        return "Last called Executor only";
    case ExecutorFilter::AllPossibleExecutors:
        return "All possible Executors";
    }
    return "";
}

const char* update_tracking_name(UpdateTracking t) {
    switch (t) {
    case UpdateTracking::TrackingUpdate:
        return "Tracking update";
    case UpdateTracking::CueOnly:
        return "Update Cue Only";
    case UpdateTracking::TrackingShield:
        return "Update Tracking Shield";
    }
    return "";
}

// ---- Store Options -------------------------------------------------------------------------

const char* store_data_source_name(StoreDataSource d) {
    switch (d) {
    case StoreDataSource::Prog:
        return "Prog.";
    case StoreDataSource::Output:
        return "Output";
    case StoreDataSource::DmxIn:
        return "DMX In";
    }
    return "";
}

const char* store_use_selection_name(StoreUseSelection u) {
    switch (u) {
    case StoreUseSelection::Active:
        return "Active";
    case StoreUseSelection::AllForSelected:
        return "All for selected";
    case StoreUseSelection::ActiveForSelected:
        return "Active for selected";
    case StoreUseSelection::All:
        return "All";
    case StoreUseSelection::Look:
        return "Look";
    }
    return "";
}

// ---- Delete Cue ----------------------------------------------------------------------------

const char* delete_cue_mode_name(DeleteCueMode m) {
    switch (m) {
    case DeleteCueMode::Normal:
        return "Normal";
    case DeleteCueMode::CueOnly:
        return "Cue Only";
    }
    return "";
}

// ---- incomplete vs unknown -----------------------------------------------------------------

bool verb_awaits_arguments(const std::string& verb) {
    // The verbs that take an object argument. Pressing the key alone must leave the command line
    // waiting (as the desk does) rather than print "unknown command".
    static const char* const kWaiting[] = {"store", "copy",  "move",   "delete", "update",
                                           "goto",  "label", "assign", "select", "off"};
    std::string lower = verb;
    for (char& c : lower)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const char* v : kWaiting)
        if (lower == v)
            return true;
    return false;
}

const char* dialog_kind_title(DialogKind k) {
    switch (k) {
    case DialogKind::Closed:
        return "";
    case DialogKind::Assign:
        return "Assign Menu";
    case DialogKind::Update:
        return "Update Menu";
    case DialogKind::StoreOptions:
        return "Store Options";
    case DialogKind::DeleteCue:
        return "Delete Cue";
    }
    return "";
}

std::size_t dialog_header_button_count(DialogKind k) {
    // Only the Assign Menu documents header buttons in the spec (§C2). The other dialogs' headers are
    // not described, and inventing buttons for them is what §A/§D warn against.
    return k == DialogKind::Assign ? 4u : 0u;
}

const char* dialog_header_button_label(DialogKind k, std::size_t i) {
    if (k != DialogKind::Assign)
        return nullptr;
    // §C2's own list, in its own order.
    static const char* const kAssignHeader[] = {
        "Save Default Assignment", "Load Default Assignment", "Change Screen", "Close"};
    return i < 4 ? kAssignHeader[i] : nullptr;
}

gma2port::Rect dialog_header_button_rect(const DialogLayout& l, std::size_t i) {
    if (l.header_button_w <= 0)
        return {};
    // Four buttons across the title band, each a quarter of the dialog's width.
    const int bw = l.header_button_w;
    const int bx = l.x + 4 + static_cast<int>(i) * bw;
    if (bx + bw > l.x + l.w)
        return {};
    return gma2port::Rect{bx, l.header_buttons_top, bw - 2, l.header_h - 6};
}

int dialog_header_button_at(const DialogLayout& l, DialogKind k, int px, int py) {
    const std::size_t n = dialog_header_button_count(k);
    for (std::size_t i = 0; i < n; ++i) {
        const auto r = dialog_header_button_rect(l, i);
        if (r.w > 0 && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

DialogLayout dialog_layout(int host_x, int host_y, int host_w, int host_h) {
    DialogLayout l;
    // A dialog must FIT its own host. A comfortable minimum overriding the host size is how an
    // earlier Sheet Options dialog became 320px wide inside a 238px window, at x=-36 off-screen.
    l.w = host_w - 16;
    if (l.w < 60)
        l.w = host_w;
    l.h = host_h - 16;
    if (l.h < 40)
        l.h = host_h;
    l.x = host_x + (host_w - l.w) / 2;
    l.y = host_y + (host_h - l.h) / 2;
    l.row_h = 16;
    // §C2 header buttons get their OWN band under the title, so the dialog name and the buttons do
    // not fight for the same 22 pixels (they overlapped when the buttons first went in).
    l.header_h = 22;
    l.header_buttons_top = l.y + 20;
    l.header_button_w = std::max(1, (l.w - 8) / 4);
    l.rows_top = l.y + 42; // title band + header-button band
    const int bottom = l.y + l.h - 6;
    l.max_rows = (l.rows_top <= bottom) ? (bottom - l.rows_top) / l.row_h : 0;
    if (l.max_rows < 0)
        l.max_rows = 0;
    return l;
}

std::vector<DialogRow> dialog_rows(DialogKind kind, const Console* console,
                                   const Programmer* programmer, const UpdateOptions& update_opts,
                                   const StoreOptions& store_opts, AssignType assign_type,
                                   int assign_executor) {
    std::vector<DialogRow> rows;
    switch (kind) {
    case DialogKind::Closed:
        return rows;
    case DialogKind::Assign: {
        // Function / Options / Label: the documented assignable types, then the objects that
        // actually exist for the CHOSEN one. §C2: "Выбор типа открывает список реально
        // существующих объектов". The list used to be hard-wired to Sequence, so the other six type
        // rows were selectable but changed nothing.
        for (std::size_t i = 0; i < kAssignTypeCount; ++i) {
            const auto t = static_cast<AssignType>(i);
            DialogRow r;
            r.label = assign_type_name(t);
            r.selected = (t == assign_type);
            rows.push_back(r);
        }
        if (assign_executor >= 0 && console && console->executors() &&
            static_cast<std::size_t>(assign_executor) < console->executors()->size()) {
            const auto& executor = console->executors()->executors()[static_cast<std::size_t>(assign_executor)];
            DialogRow heading;
            heading.heading = true;
            heading.label = "Primary button function";
            rows.push_back(heading);
            for (std::size_t i = 0; i < kButtonFunctionCount; ++i) {
                const auto fn = static_cast<ButtonFunction>(i);
                DialogRow row;
                row.label = button_function_name(fn);
                row.button_function = fn;
                row.selected = executor.button_function == fn;
                row.value = row.selected ? "Assigned" : "";
                rows.push_back(row);
            }
            rows.push_back(DialogRow{"Options / Priority",{},true});
            for(auto priority:{ExecutorPriority::LegacyMax,ExecutorPriority::Ltp,ExecutorPriority::High}){
                DialogRow row;
                row.label=std::string("Priority ")+executor_priority_name(priority);
                row.priority_choice=priority;
                row.selected=executor.priority==priority;
                row.value=row.selected?"Assigned":"";
                rows.push_back(row);
            }
        }
        DialogRow sep;
        sep.heading = true;
        sep.label = std::string("Objects in show (") + assign_type_name(assign_type) + ")";
        rows.push_back(sep);
        const auto choices = assign_choices(assign_type, console, programmer);
        if (choices.empty()) {
            // An honest empty state rather than a decorative placeholder: the show really has no
            // objects of this type, and saying so is different from showing a fake list.
            DialogRow none;
            none.heading = true;
            none.label = "none in this show";
            rows.push_back(none);
            return rows;
        }
        for (const auto& c : choices) {
            DialogRow r;
            r.label = c.label;
            r.assign_object_number = c.number;
            rows.push_back(r);
        }
        return rows;
    }
    case DialogKind::Update: {
        const auto m = build_update_menu(console, programmer);
        DialogRow cue_h;
        cue_h.heading = true;
        cue_h.label = "Cue";
        rows.push_back(cue_h);
        for (const auto& c : m.cues) {
            DialogRow r;
            r.label = "Cue " + std::to_string(c.number);
            r.value = "Seq " + std::to_string(c.sequence) + ": " + std::to_string(c.matches) + " parameters";
            r.update_sequence = c.sequence;
            r.update_cue = c.number;
            rows.push_back(r);
        }
        DialogRow pre_h;
        pre_h.heading = true;
        pre_h.label = "Preset";
        rows.push_back(pre_h);
        for (const auto& c : m.presets) {
            DialogRow r;
            r.label = c.label;
            rows.push_back(r);
        }
        DialogRow eff_h;
        eff_h.heading = true;
        eff_h.label = "Effect";
        rows.push_back(eff_h);
        for (const auto& c : m.effects) {
            DialogRow r;
            r.label = c.label;
            rows.push_back(r);
        }
        DialogRow opt_h;
        opt_h.heading = true;
        opt_h.label = "Options";
        rows.push_back(opt_h);
        rows.push_back(DialogRow{"Preset filter", preset_filter_name(update_opts.preset_filter)});
        rows.push_back(DialogRow{"Executor filter", executor_filter_name(update_opts.executor_filter)});
        rows.push_back(DialogRow{"Tracking", update_tracking_name(update_opts.tracking)});
        rows.push_back(DialogRow{"Original content only", update_opts.original_only ? "On" : "Off"});
        return rows;
    }
    case DialogKind::StoreOptions: {
        rows.push_back(DialogRow{"Data Source", store_data_source_name(store_opts.data_source)});
        rows.push_back(
            DialogRow{"Use Selection", store_use_selection_name(store_opts.use_selection)});
        rows.push_back(DialogRow{"Presets", store_opts.presets ? "On" : "Off"});
        rows.push_back(DialogRow{"Store Filter", store_opts.store_filter ? "On" : "Off"});
        rows.push_back(DialogRow{"If not empty", store_opts.if_not_empty ? "On" : "Off"});
        // §C1 "Дополнительные настройки": Cue Only and Tracking Shield. Both were documented and
        // both were unaddressable -- the fields existed on Command (nothing ever set them) and this
        // dialog had no rows, so the documented settings could not be seen or chosen.
        rows.push_back(DialogRow{"Cue Only", store_opts.cue_only ? "On" : "Off"});
        rows.push_back(DialogRow{"Tracking Shield", store_opts.tracking_shield ? "On" : "Off"});
        return rows;
    }
    case DialogKind::DeleteCue: {
        DialogRow h;
        h.heading = true;
        h.label = "Delete method";
        rows.push_back(h);
        DialogRow n;
        n.label = delete_cue_mode_name(DeleteCueMode::Normal);
        n.selected = true;
        rows.push_back(n);
        DialogRow c;
        c.label = delete_cue_mode_name(DeleteCueMode::CueOnly);
        rows.push_back(c);
        return rows;
    }
    }
    return rows;
}

// ---- activating a dialog row (§C) -----------------------------------------------------------
//
// Rows used to highlight and nothing else, which made the dialogs pictures of menus. These apply
// the choice the row stands for. Every cycle goes through the documented enum and REFUSES an
// unknown row instead of silently doing nothing while claiming to have acted.
namespace {

// Cycles an enum through all of its values. Written once because six different options all mean
// "next value in the documented list", and a per-option copy is how one of them drifts.
template <typename E, std::size_t N> E cycle(E current, const E (&all)[N]) {
    for (std::size_t i = 0; i < N; ++i)
        if (all[i] == current)
            return all[(i + 1) % N];
    return all[0];
}

constexpr PresetFilter kPresetFilters[] = {PresetFilter::Selective, PresetFilter::Global,
                                           PresetFilter::Universal, PresetFilter::PresetTypeDefault};
constexpr ExecutorFilter kExecutorFilters[] = {
    ExecutorFilter::SelectedExecutorOnly, ExecutorFilter::ExecutorsCalledByMe,
    ExecutorFilter::LastCalledExecutorOnly, ExecutorFilter::AllPossibleExecutors};
constexpr UpdateTracking kUpdateTrackings[] = {UpdateTracking::TrackingUpdate,
                                               UpdateTracking::CueOnly,
                                               UpdateTracking::TrackingShield};
constexpr StoreDataSource kStoreSources[] = {StoreDataSource::Prog, StoreDataSource::Output,
                                             StoreDataSource::DmxIn};
constexpr StoreUseSelection kStoreSelections[] = {
    StoreUseSelection::Active, StoreUseSelection::AllForSelected,
    StoreUseSelection::ActiveForSelected, StoreUseSelection::All, StoreUseSelection::Look};

} // namespace

Command update_dialog_command(const DialogRow& row, const UpdateOptions& opts) {
    Command c;
    if (row.update_sequence<=0 || row.update_cue<=0) {
        c.error="Update: select an existing cue";
        return c;
    }
    // Preserve selected object's explicit sequence even when cue numbers repeat.
    c.kind=CommandKind::Update;
    c.container.kind=ObjectKind::Sequence;
    c.container.ranges={{row.update_sequence,row.update_sequence}};
    c.target.kind=ObjectKind::Cue;
    c.target.ranges={{row.update_cue,row.update_cue}};
    c.cue_only=opts.tracking==UpdateTracking::CueOnly;
    c.tracking_shield=opts.tracking==UpdateTracking::TrackingShield;
    c.update_original_only=opts.original_only;
    if(opts.executor_filter!=ExecutorFilter::AllPossibleExecutors)
        c.error="Update: this executor filter is not implemented";
    return c;
}

DialogActivation activate_dialog_row(DialogKind kind, const std::vector<DialogRow>& rows,
                                     std::size_t row, UpdateOptions& update_opts,
                                     StoreOptions& store_opts) {
    DialogActivation out;
    if (row >= rows.size() || rows[row].heading)
        return out; // a heading is not a choice
    const std::string& label = rows[row].label;
    switch (kind) {
    case DialogKind::Closed:
        return out;
    case DialogKind::Update: {
        if (label == "Preset filter") {
            update_opts.preset_filter = cycle(update_opts.preset_filter, kPresetFilters);
            out.effect = DialogEffect::Redraw;
            out.message = std::string("Update: preset filter ") +
                          preset_filter_name(update_opts.preset_filter);
        } else if (label == "Executor filter") {
            update_opts.executor_filter = cycle(update_opts.executor_filter, kExecutorFilters);
            out.effect = DialogEffect::Redraw;
            out.message = std::string("Update: executor filter ") +
                          executor_filter_name(update_opts.executor_filter);
        } else if (label == "Tracking") {
            update_opts.tracking = cycle(update_opts.tracking, kUpdateTrackings);
            out.effect = DialogEffect::Redraw;
            out.message =
                std::string("Update: tracking ") + update_tracking_name(update_opts.tracking);
        } else if (label == "Original content only") {
            update_opts.original_only = !update_opts.original_only;
            out.effect = DialogEffect::Redraw;
            out.message = std::string("Update: original content only ") +
                          (update_opts.original_only ? "On" : "Off");
        } else if (label.rfind("Cue ", 0) == 0) {
            // A cue target completes the command.
            out.effect = DialogEffect::Close;
            out.message = "Update " + label;
        } else {
            // Preset/Effect areas list objects this port cannot write into a cue yet. Reporting that
            // is honest; silently closing would claim an update that never happened.
            out.message = "Update " + label + " is not implemented yet";
        }
        return out;
    }
    case DialogKind::StoreOptions: {
        if (label == "Data Source") {
            store_opts.data_source = cycle(store_opts.data_source, kStoreSources);
            out.message = std::string("Store: data source ") +
                          store_data_source_name(store_opts.data_source);
        } else if (label == "Use Selection") {
            store_opts.use_selection = cycle(store_opts.use_selection, kStoreSelections);
            out.message = std::string("Store: use selection ") +
                          store_use_selection_name(store_opts.use_selection);
        } else if (label == "Presets") {
            store_opts.presets = !store_opts.presets;
            out.message = std::string("Store: presets ") + (store_opts.presets ? "On" : "Off");
        } else if (label == "Store Filter") {
            store_opts.store_filter = !store_opts.store_filter;
            out.message =
                std::string("Store: filter ") + (store_opts.store_filter ? "On" : "Off");
        } else if (label == "If not empty") {
            store_opts.if_not_empty = !store_opts.if_not_empty;
            out.message =
                std::string("Store: if not empty ") + (store_opts.if_not_empty ? "On" : "Off");
        } else if (label == "Cue Only") {
            // A row that paints On/Off but changes nothing would be the decorative control this
            // project refuses, so the click has to move the value the row prints.
            store_opts.cue_only = !store_opts.cue_only;
            out.message = std::string("Store: cue only ") + (store_opts.cue_only ? "On" : "Off");
        } else if (label == "Tracking Shield") {
            store_opts.tracking_shield = !store_opts.tracking_shield;
            out.message = std::string("Store: tracking shield ") +
                          (store_opts.tracking_shield ? "On" : "Off");
        } else {
            return out;
        }
        out.effect = DialogEffect::Redraw;
        return out;
    }
    case DialogKind::DeleteCue: {
        if (label == delete_cue_mode_name(DeleteCueMode::Normal)) {
            out.effect = DialogEffect::Close;
            out.message = "Delete Cue (Normal)";
            return out;
        }
        if (label == delete_cue_mode_name(DeleteCueMode::CueOnly)) {
            out.effect = DialogEffect::Close;
            out.message = "Delete Cue / Cue Only";
            return out;
        }
        return out;
    }
    case DialogKind::Assign: {
        // The Assign dialog's objects are chosen by the following command (`Assign Sequence 3 At
        // Executor 1`); a row click cannot complete it on its own, so it reports instead of closing.
        out.message = "Assign " + label + " (follow with At to place it)";
        return out;
    }
    }
    return out;
}


} // namespace gma2port

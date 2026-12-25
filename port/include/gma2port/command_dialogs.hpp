#pragma once
// The command dialogs: Assign Menu, Update Menu, Store Options and the Delete Cue dialog.
//
// The spec's section C is specific about what these are and are not:
//
//   * Pressing Store/Copy/Move/Delete must NOT immediately produce a parser error about a missing
//     argument. An incomplete command awaiting arguments is not an unknown command.
//   * Update must be VISUALLY HIGHLIGHTED when there are programmer values that can update the
//     active cue, and pressing it opens a menu with three areas: Preset, Effect, Cue.
//   * Every list is built from the CURRENT show state, never from static examples.
//
// This header holds the list-building and the option model. It takes the real Console/Programmer,
// so a test can assert that a list contains what the show contains -- and that an empty show gives
// an empty list rather than a plausible-looking sample.
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/surface.hpp"

#include <string>
#include <vector>

namespace gma2port {

// An assignable object type, as the Assign Menu's Function section offers it (C2).
enum class AssignType {
    Empty,
    Sequence,
    GroupMaster,
    SpecialMaster,
    Effect,
    Macro,
    Timer,
};

constexpr std::size_t kAssignTypeCount = 7;
const char* assign_type_name(AssignType t);

// One row of a choose-a-thing list, built from the show.
struct AssignChoice {
    int number = 0;      // the object number in its pool
    std::string label;   // what the row shows (name, or "Sequence N" when unnamed)
};

// The objects of `type` that actually EXIST in this show/programmer. Empty when none exist -- the
// caller must show nothing rather than invent a plausible number.
std::vector<AssignChoice> assign_choices(AssignType type, const Console* console,
                                         const Programmer* programmer);

// Button functions live in ExecutorBank, so the editor, command line and file writer
// agree on a single model.

// Executor button/fader widths 1..5.
constexpr int kMaxExecutorWidth = 5;

// ---- Update Menu (C3) ----------------------------------------------------------------------
//
// Three areas, each listing the updatable targets that exist NOW.
struct UpdateMenu {
    std::vector<Console::UpdatableCue> cues;  // the Cue area
    std::vector<AssignChoice> presets;        // the Preset area, from the programmer's presets
    std::vector<AssignChoice> effects;        // the Effect area, from the console's effects
    // True when the programmer holds something that a cue would take: the condition that LIGHTS
    // the Update key. Kept explicit so the key and the menu cannot disagree.
    bool active = false;
};
UpdateMenu build_update_menu(const Console* console, const Programmer* programmer);

// The documented Update options (C3). `original_only` is the Original content only / Add new
// content switch; the rest are the filters and the tracking choice.
enum class PresetFilter { Selective, Global, Universal, PresetTypeDefault };
enum class ExecutorFilter {
    SelectedExecutorOnly,
    ExecutorsCalledByMe,
    LastCalledExecutorOnly,
    AllPossibleExecutors,
};
enum class UpdateTracking { TrackingUpdate, CueOnly, TrackingShield };

const char* preset_filter_name(PresetFilter f);
const char* executor_filter_name(ExecutorFilter f);
const char* update_tracking_name(UpdateTracking t);

struct UpdateOptions {
    bool original_only = true;
    PresetFilter preset_filter = PresetFilter::Selective;
    ExecutorFilter executor_filter = ExecutorFilter::AllPossibleExecutors;
    UpdateTracking tracking = UpdateTracking::TrackingUpdate;
};

// ---- Store Options (C1) ---------------------------------------------------------------------

enum class StoreDataSource { Prog, Output, DmxIn };
enum class StoreUseSelection { Active, AllForSelected, ActiveForSelected, All, Look };

const char* store_data_source_name(StoreDataSource d);
const char* store_use_selection_name(StoreUseSelection u);

struct StoreOptions {
    StoreDataSource data_source = StoreDataSource::Prog;
    StoreUseSelection use_selection = StoreUseSelection::ActiveForSelected;
    bool presets = false;
    bool store_filter = false;
    bool if_not_empty = false;
    // §C1 lists these two under "Дополнительные настройки" for Store. They existed as dead fields on
    // Command (nothing parsed them) and were missing from this dialog entirely, so the documented
    // settings were unaddressable. Carried here, where the dialog and the command can both see them.
    bool cue_only = false;
    bool tracking_shield = false;
};

constexpr std::size_t kStoreDataSourceCount = 3;
constexpr std::size_t kStoreUseSelectionCount = 5;

// ---- Delete Cue dialog (C4) -----------------------------------------------------------------
//
// Normal lets the deletion affect following cues through tracking; Cue Only preserves the
// resulting values of the following cues where needed.
enum class DeleteCueMode { Normal, CueOnly };
const char* delete_cue_mode_name(DeleteCueMode m);

// ---- An incomplete command is not an unknown command (C8) -----------------------------------
//
// These verbs wait for arguments. The parser must report them as INCOMPLETE, so the command line
// can stay in a "waiting" state instead of printing an error.
bool verb_awaits_arguments(const std::string& verb);


// ---- on-screen dialogs ---------------------------------------------------------------------
//
// A model the user cannot see is not a UI feature. These describe and draw the four command
// dialogs so each one is a real panel over the workspace, not just data in a test.
// The no-dialog member is CLOSED, not NONE: <X11/Xlib.h> defines `None` as a macro (0L), so
// `DialogKind::None` in a translation unit that includes Xlib expands to `DialogKind::0L` and does
// not compile. That is exactly what happened when this reached main.cpp.
enum class DialogKind { Closed, Assign, Update, StoreOptions, DeleteCue };
const char* dialog_kind_title(DialogKind k);

struct DialogRow {
    std::string label; // the row's text
    std::string value; // current value/target, shown right-aligned when non-empty
    bool heading = false; // a group heading, not selectable
    bool selected = false;
    std::optional<ButtonFunction> button_function = std::nullopt;
    int assign_object_number = 0;
    std::optional<ExecutorPriority> priority_choice=std::nullopt;
    int update_sequence = 0;
    int update_cue = 0;
};

struct DialogLayout {
    int x = 0, y = 0, w = 0, h = 0;
    int row_h = 16;
    int rows_top = 0;   // first row's y
    int max_rows = 0;   // how many rows fit
    // §C2: the dialog's HEADER BUTTONS, laid out in the title band. The Assign Menu documents four
    // (Save Default Assignment / Load Default Assignment / Change Screen / Close) and they were not
    // drawn at all, so the only way out was Escape -- which the spec does not offer.
    // Geometry lives here so the renderer and the hit test cannot disagree.
    int header_h = 22;
    int header_buttons_top = 0;
    int header_button_w = 0;
};

// Number of header buttons a dialog shows (0 for dialogs whose header documents none).
std::size_t dialog_header_button_count(DialogKind k);
// Label of header button `i`, or nullptr when out of range.
const char* dialog_header_button_label(DialogKind k, std::size_t i);
// Rectangle of header button `i`. Empty when the dialog has none or `i` is out of range.
[[nodiscard]] Rect dialog_header_button_rect(const DialogLayout& l, std::size_t i);
// Index of the header button at a point, or -1.
[[nodiscard]] int dialog_header_button_at(const DialogLayout& l, DialogKind k, int px, int py);

// Fits inside `host` (the workspace area), never outside it.
DialogLayout dialog_layout(int host_x, int host_y, int host_w, int host_h);

// The rows for a dialog, built from live state. An empty show gives headings only -- no invented
// rows. `selected` marks the highlighted row for a given dialog.
//
// `assign_type` decides which object list the Assign dialog shows: §C2 says choosing a type opens the
// list of objects that really exist, so the list must FOLLOW the choice. The default keeps Sequence
// for callers that do not care.
std::vector<DialogRow> dialog_rows(DialogKind kind, const Console* console,
                                   const Programmer* programmer, const UpdateOptions& update_opts,
                                   const StoreOptions& store_opts,
                                   AssignType assign_type = AssignType::Sequence,
                                   int assign_executor = -1);

// What activating a dialog row does. A row that only highlights is not a choice: §C requires the
// Store Method / Update target / Delete mode to actually change the command's behaviour.
enum class DialogEffect {
    NoOp,   // headings and rows that cannot be acted on
    Close,  // the choice is complete; the dialog closes
    Redraw, // the choice changed an option; the dialog stays open showing the new values
};

// Translate a particular live row to a command without guessing its sequence.
[[nodiscard]] Command update_dialog_command(const DialogRow&, const UpdateOptions&);

struct DialogActivation {
    DialogEffect effect = DialogEffect::NoOp;
    std::string message; // what the row did, for the response line; empty when it did nothing
};

// Activates row `row` of the open dialog. Options are written into `update_opts` / `store_opts`; a
// row that is a heading, out of range, or belongs to something this port cannot act on is refused
// with DialogEffect::NoOp rather than pretending to have chosen it.
DialogActivation activate_dialog_row(DialogKind kind, const std::vector<DialogRow>& rows,
                                     std::size_t row, UpdateOptions& update_opts,
                                     StoreOptions& store_opts);

} // namespace gma2port

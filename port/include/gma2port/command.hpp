#pragma once
#include "gma2port/fade.hpp"
#include "gma2port/matricks_command.hpp"
#include "gma2port/executor.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <string>
#include <vector>

namespace gma2port {

// A set of object numbers, e.g. `1`, `1 Thru 5`, `1 Thru 5 + 8`.
struct NumberRange {
    int from = 0;
    int to = 0; // inclusive, >= from
    [[nodiscard]] std::size_t count() const {
        return static_cast<std::size_t>(to - from + 1);
    }
};

// What kind of object a selector addresses. Only kinds the port can actually act
// on are listed: adding names here without behaviour would be a lie.
enum class ObjectKind {
    None,
    Fixture,
    Channel,
    Cue,
    Sequence,
    Executor,
    Group,
    Preset,
    Macro,
    Preview,
    Timer,
    Effect,
    Layout, Filter, Mask, World, Matricks
};

struct Selector {
    ObjectKind kind = ObjectKind::None;
    std::vector<NumberRange> ranges;
    // Preset addresses as the desk writes them: "<type>.<slot>" (goal.txt:530 uses `Preset 1.2`).
    //
    // Why this cannot ride on `ranges`: a grandMA preset address is two numbers separated by a dot,
    // and `NumberRange` holds integers, so `Preset 5.1` and `Preset 5.9` both collapse to 5. Measured
    // before adding this, so the loss was a fact rather than a suspicion. For kind==Preset these are
    // the AUTHORITATIVE values and `ranges` is filled in parallel for callers that only want a count.
    //
    // An address with no dot ("Preset 5") keeps slot 0, meaning "type only": the caller decides what
    // that means instead of this parser inventing slot 1.
    std::vector<std::pair<int, int>> preset_addresses;
    [[nodiscard]] bool empty() const { return kind == ObjectKind::None; }
    // Flattens the ranges into individual numbers.
    [[nodiscard]] std::vector<int> numbers() const;
    // Selection order, with duplicate members removed at their first occurrence.
    [[nodiscard]] std::vector<int> ordered_numbers() const;
};

// The value side of `At`.
enum class AtMode { Absolute, RelativeAdd, RelativeSub, Full, Zero };

struct AtValue {
    AtMode mode = AtMode::Absolute;
    double percent = 0.0; // 0..100 for Absolute/Relative
};

enum class CommandKind {
    Invalid,
    // A command that is valid but still WAITING for its argument. The spec is explicit that pressing
    // Store / Copy / Move / Delete alone must not immediately produce a parser error: an incomplete
    // command is not an unknown command. A separate kind from Invalid because the command line must
    // stay open and the key may be waiting for a click on a cell or an executor.
    Incomplete,
    Empty,
    Clear,
    Off,
    Select,   // Fixture 1 Thru 5
    SetAt,    // <selector> At 50
    Timing,   // <selector> Fade 2.5 / <selector> Delay 1
    // Trigger: `Cue n Trigger Go|Time|Follow [seconds]`. How a cue starts, which is
    // what lets a sequence run itself instead of needing a button press per cue.
    Trigger,
    Store,    // Store Cue 1 / Store Sequence 1 Cue 2
    // Update merges the programmer into an existing cue and keeps that cue's
    // timing, unlike Store which replaces the cue wholesale.
    Update, // Update Cue 1
    Go,       // Go Sequence 1 / Go
    PlaybackFunction, // executor key: Flash/Pause/Toggle/GoBack/On
    Goto,     // Goto Cue 5
    Delete,   // Delete Cue 1
    Copy,     // Copy Cue 1 At Cue 2
    Move,     // Move Cue 1 At Cue 2
    Label,    // Label Cue 1 "name"
    Save,     // Save <path>
    Load,     // Load <path>
    Patch,    // Patch Fixture 1 At Universe 1 Address 10
    StagePosition, // independent 3D preview placement; no DMX/patch address change
    // Effect N Period p [Width w] [Base b] [Phase ph] Fixture f Thru g ...
    Effect,
    // Assign Executor N Sequence M: which sequence an executor's fader and button
    // drive. Without it every executor was hardwired to sequence N, so a show could
    // not point two executors at one sequence or skip a number.
    Assign,
    // Speed <factor>: effect speed master. A global multiplier on effect time, as
    // the console's speed master is.
    Speed,
    // Nodes: Art-Net discovery. An operator action, not a background poll, so it is a
    // command rather than something the frame loop does on its own.
    Nodes,
    // Macro: `Macro n "cmd"` appends a command to macro n; `Macro n` runs it. Stored
    // sequences of commands are how an operator replays a repeated routine.
    Macro,
    // Highlight [On|Off]: apply highlight values to the current selection.
    Highlight,
    // Invert Pan|Tilt: mirror one axis for the named fixtures. A mover hung upside
    // down runs its pan and tilt backwards, and the console fixes that in the patch so
    // every cue afterwards is right instead of every cue being wrong.
    Invert,
    // `Fix Executor n` -- "Fixes and unfixes an executor for all pages" (official Key Overview,
    // evidence/key-overview-shortcuts.tsv). The panel's Fix key SENT this word and the parser
    // answered "unknown command: Fix", so the key could only print an error.
    //
    // NOTE: `Full` and `Zero` are NOT kinds. They parse to SetAt with AtMode::Full/Zero, i.e. the
    // exact command the desk would run, so there is one implementation of "write 100%" and not two
    // that can drift. Adding kinds for them here is what produced -Wswitch errors: three enum values
    // with no handler.
    Fix,
    // Edit Fixture N: open the Edit Fixture pop-up for the named fixtures. §B2 lists this as one of
    // the three ways to reach that dialog (hold the name, Edit + click, Edit Fixture N) and the
    // parser had no Edit verb at all, so the whole dialog was unreachable by command.
    Edit,
    Help,
    // List [Sequence|Cue|Group|Preset|Fixture]: print pool contents on the command line.
    // The console has a `List` key, and it is how an operator answers "what do I actually
    // have" without leaving the desk. Without it the only cue list was the browser panel,
    // which shows one sequence at a time.
    List,
    // Black: grand master to zero, the desk's panic key.
    Black,
    // View: which page the viewport shows. `Setup` opens the patch page; `Setup Off` or `Cues`
    // returns to the cue browser. A separate command rather than a mode flag, because a mode
    // nobody can see is how an operator ends up clicking a cue list that is not on screen.
    View,
    // Window: `Window 3 DMX` sets what screen cell 3 shows; `Window 3` focuses it. This is how
    // the console's screen config is reached, and the reason a cell can host something other
    // than a 3D renderer.
    Window,
    // Page: `Page 2` moves the executor page; `FaderPage 2` / `ButtonPage 2` move one of the two
    // independently. A real keyword on the desk, and NOT a synonym for an executor number: the page
    // advances the show while the executor numbers stay put.
    Page,
    // Preview: `Preview [Cue n|Executor n]` loads a cue into the Preview editor without touching
    // DMX output. A preview is a view, like Highlight, so it lives in its own kind instead of
    // borrowing Freeze, which is a different desk function.
    Preview,
    // PreviewEdit: the `Prvw Prvw` toggle that turns the Preview editor on/off once a cue is loaded.
    PreviewEdit,
    // Timer: `Timer N` selects/reports timer N. `Go Timer N`, `Pause Timer N`, `Off Timer N`,
    // `Top Timer N`, `Restart Timer N` and `Assign Timer N /param = value` use their own verbs
    // with ObjectKind::Timer as the target (official Timer keyword help, 3.9).
    Timer,
    // Pause: the Pause key's keyword. `Pause Timer N` / `Pause On|Off Timer N`.
    Pause,
    // Top: `Top Timer N` resets the timer to its start.
    Top,
    // Restart: `Restart Timer N` restarts the timer, honouring WhenRestarting.
    Restart,
    Solo, // Solo [On|Off]: suppress unselected intensity, independent of Highlight.
    MatricksAction, // documented ordered-selection action; separate from pool object selection
    Stage6ObjectAction, // typed local channel-page, image-lock and group-master actions
};

enum class PresetScope { Legacy, Selective, Global };
enum class Stage6ObjectVerb {ChannelPageSelect,ChannelPageStore,ChannelPageLabel,ChannelAssign,ImageLock,ImageUnlock,GroupMasterAssign};
struct Stage6ObjectCommand {Stage6ObjectVerb verb;unsigned slot=0,page=0,position=0;std::string label;};

struct Command {
    CommandKind kind = CommandKind::Invalid;
    std::optional<MatricksRouteCommand> matricks_action;
    std::optional<Stage6ObjectCommand> stage6_object;
    ObjectKind matricks_default_keyword=ObjectKind::Fixture;
    bool clear_all=false; // full release, distinct from one Clear step

    Selector target;    // the object being acted on
    Selector container; // outer object for `Store Sequence 1 Cue 2`
    // `Goto Cue 5 Executor 201`: the executor that PLAYS the cue, alongside the cue target. Its own
    // selector because container already means "the sequence a cue lives in" -- overloading it
    // would make `Goto Cue 5 Executor 201` silently release a sequence instead of moving an
    // executor's playhead. kind == None when the command named no executor.
    Selector executor;
    Selector recall_preset; // typed At Preset reads this existing object
    AtValue at;

    // Set by a Timing command (Fade / Delay), in seconds. Negative input is
    // rejected at parse time rather than clamped silently.
    double timing_seconds = 0.0;
    FadeTiming store_timing; // optional inline cue timing fields
    bool store_next = false;
    bool goto_snap = false;
    bool select_if_output = false;
    bool explicit_select = false; // Select Filter is persistent, plain Filter is a one-use call.

    std::string label;  // for Label
    // Attribute name for `<selector> At <v> Colour ...` style programming, plus
    // the attribute's own level. Empty name means the command targets the dimmer,
    // which is the old behaviour and stays the default.
    std::string attribute;
    // Fixture type named on a Patch command, e.g. `Patch Fixture 1 ... Type RGBW`.
    // Empty keeps the single-channel dimmer.
    std::string patch_type;
    // Patch destination, set by a Patch command. Kept in its own fields so a patch
    // target can never be confused with a selection or an At level.
    std::uint16_t patch_universe = 0; // 1-based, as typed
    std::uint16_t patch_address = 0;  // 1-based, as typed
    // Channels the fixture occupies. Defaults to 1 (the old behaviour), but a real
    // fixture needs its real size so the next patch cannot land inside it.
    std::uint16_t patch_footprint = 1;
    bool patch_has_footprint = false; // omitted means preserve the existing fixture size

    // Explicit, own-format Stage 3D placement in metres/degrees. Typed ID is
    // resolved by Console as a fixture selector, never an assumed patch key.
    int stage_fixture = 0;
    double stage_x = 0, stage_y = 0, stage_z = 0, stage_yaw = 0, stage_pitch = 0;
    bool stage_auto = false;

    // Effect authoring. Kept in their own fields so an effect's numbers can never
    // be confused with a selector or an At level; they mean different things.
    int effect_number = 0;
    double effect_period = 1.0;
    double effect_width = 100.0;
    double effect_base = 0.0;
    double effect_phase = 0.0;
    // Waveform name (SIN/RAMP/PULSE/RANDOM/LFO). Empty means the default triangle.
    std::string effect_form;
    std::vector<int> effect_fixtures;
    // Effect Layers (row 56): Low/High are the documented Effect Layers readout of an effect's
    // range (official "Layers in Sheets – Channel Sheet and Fixture Sheet": Low, High, Phase,
    // Width, Form, Speed). `Effect n Low 20 High 80` edits an existing effect without restating
    // its fixtures; the flags say which parameters the command actually named, so an edit never
    // resets a field the operator did not type.
    double effect_low = 0.0;
    double effect_high = 100.0;
    bool effect_has_period = false;
    bool effect_has_width = false;
    bool effect_has_base = false;
    bool effect_has_phase = false;
    bool effect_has_form = false;
    bool effect_has_low = false;
    bool effect_has_high = false;
    bool effect_has_fixtures = false;
    // Path for Save/Load. Kept separate from label so a file path is never
    // confused with an object name.
    std::string path;
    // Timer parameters for `Assign Timer N /param = value`. Stored as typed so the console
    // validates the name and value and reports a refusal by parameter name rather than the
    // parser silently dropping an unknown one.
    std::vector<std::pair<std::string, std::string>> timer_params;
    // Pause On / Pause Off. Explicit distinguishes `Pause On Timer 1` from a bare toggle.
    bool pause_explicit = false;
    bool pause_on = false;
    // Sequence an executor is assigned to, for `Assign Executor N Sequence M`.
    // A new field rather than reusing container: container already means "the
    // sequence a cue lives in", and overloading it would make a typo silent.
    int assign_sequence = 0;
    std::optional<ButtonFunction> assign_button_function;
    std::optional<ExecutorPriority> assign_priority;
    bool assign_empty = false;
    ButtonFunction playback_function = ButtonFunction::Go;
    // -1 toggles, 0 releases/turns off, 1 holds/turns on.
    int playback_switch = -1;
    // Speed master factor for `Speed <x>`. Kept apart from timing_seconds: one is a
    // duration to record, the other a rate multiplier, and sharing a field would make
    // `Speed 2` and `Fade 2` indistinguishable downstream.
    double speed_factor = 1.0;
    // Block: store the whole stage picture instead of only this cue's changes. A
    // block cue starts a new tracking chain, so the flag belongs to the command and
    // not to a global mode that would silently affect later stores.
    bool block = false;
    // Which Store method the operator chose, as the "Choose Store Method" dialog offers.
    // Overwrite is what a bare `Store` has always done here, so it is the default and the existing
    // behaviour is unchanged. Merge and the others must be implemented by the cue engine to mean
    // anything; the parser names them so the command line and any dialog agree, and the console
    // REFUSES the ones it cannot perform rather than storing as if it had.
    enum class StoreMethod { Overwrite, Merge, StatusMerge, Remove, Release };
    StoreMethod store_method = StoreMethod::Overwrite;
    bool store_method_explicit=false; // distinguish an occupied Layout requiring a choice
    PresetScope preset_scope=PresetScope::Legacy;
    // `Cue Only` and `Tracking Shield` on a Store. Both change how tracking is written forward, so
    // they are command flags, not global modes.
    bool cue_only = false;
    bool update_original_only = false;
    bool tracking_shield = false;
    // Which page `Setup`/`Cues` asks the viewport to show. A dedicated field so a view command
    // cannot be mistaken for an object selection: `Setup` names a screen, not a fixture.
    enum class View { Cues, Setup };
    View view = View::Cues;
    // `Window n [type]` sets what a screen cell shows, or focuses it when no type is given.
    // Parsed in the command layer rather than the window, because every key and click must be
    // able to do exactly what the command line can -- the rule this project has followed since
    // the first function key. Without it the slot where the console puts its 3D renderer could
    // not be repurposed at all.
    //
    // `window_cell` is 1-based, as typed and as drawn in the title bar; 0 means "not given".
    int window_cell = 0;
    // Type name as typed ("DMX", "Cue Sheet"). Empty means no type was given, i.e. the command
    // only focuses the cell. Text rather than Ui's enum so the command layer does not depend on
    // the renderer.
    std::string window_type;
    // `Page n` / `FaderPage n` / `ButtonPage n`. Which of the two pages moves is its own field, as
    // the desk lets the fader and button pages be linked or independent.
    enum class PageTarget { Both, Fader, Button };
    PageTarget page_target = PageTarget::Both;
    int page_number = 0;
    // Align: `At 0 Thru 100` spreads values evenly across the selection instead of
    // setting one level. A separate flag from `at` because the two mean different
    // things and a command cannot be both a single level and a range.
    bool align = false;
    double align_to = 100.0;
    // Preview. No extra fields beyond the selector (target kind Cue or Executor) and the
    // PreviewEdit flags above: the selector carries what to load.
    // Highlight/Solo toggle command. `highlight_on` is the target state; `highlight_explicit` says whether
    // the user asked for it (`Highlight On`/`Off`) or just pressed the key (`Highlight`),
    // which toggles. Without the flag a bare Highlight could only ever turn on.
    bool highlight_on = true;
    bool highlight_explicit = false;
    // PreviewEdit: target state when explicit (`PreviewEdit On`/`Off`), and whether explicit.
    // A bare `PreviewEdit` toggles, exactly like Highlight.
    bool preview_edit_on = true;
    bool preview_edit_explicit = false;
    // Invert: which axis, for the fixtures named in target. `invert_pan` and
    // `invert_tilt` are separate because a fixture can be mounted so only one of them
    // is backwards -- physically common, and forcing both to change would break the
    // axis that was already right.
    bool invert_pan = false;
    bool invert_tilt = false;
    // Cue trigger for `Cue n Trigger Go|Time|Follow [t]`. Kept as a command field
    // because it is parsed from text and then applied to a stored cue, the same way
    // timing is; sharing FadeTiming directly would let a parse failure half-apply.
    bool set_trigger = false;
    CueTrigger trigger = CueTrigger::Go;
    std::optional<double> trigger_time;
    std::string error;  // set when kind == Invalid
    std::string raw;    // the original line, for echoing back
};

// Human-readable name of an object kind, as the console prints it.
[[nodiscard]] const char* object_kind_name(ObjectKind kind);

// Parses one console command line.
//
// This is a bounded subset of the real grandMA2 syntax: only the forms the port
// implements. Anything else returns CommandKind::Invalid with a specific error
// rather than being silently accepted, so an unsupported command can never look
// like a successful one.
[[nodiscard]] Command parse_command(const std::string& line);

// Same, but recognising attribute names beyond the built-in ten.
//
// The built-in list (dim, red, green, blue, white, colour, pan, tilt) is the port's
// guess at one rig. A real show carries its own vocabulary -- measured 233 names in
// mean girls, 210 in theatre_demo_show, 238 in surpriz, and each show has different
// ones -- so a command like `At Gobo1 50` is a valid thing to type on a rig this port
// knows nothing about. Passing the show's names here is what keeps the program general:
// the vocabulary comes from the file instead of from the theatre it was written in.
//
// Recognising a name only lets it be parsed; whether a fixture has it, and which
// channel it lands on, is still decided by the patch.
[[nodiscard]] Command parse_command(const std::string& line,
                                   const std::vector<std::string>& known_attributes);

// MA2 quick-start: numeric selectors use the active default keyword. Omitted
// context means Channel, as on a new show; explicit Fixture/Channel wins.
[[nodiscard]] Command parse_command(const std::string& line,
                                   const std::vector<std::string>& known_attributes,
                                   ObjectKind default_keyword);
// A bare object key followed by Please changes the prompt, not selection.
// The UI calls this only upon submitting a command, not while editing it.
[[nodiscard]] ObjectKind default_object_keyword(const std::string& line);

} // namespace gma2port

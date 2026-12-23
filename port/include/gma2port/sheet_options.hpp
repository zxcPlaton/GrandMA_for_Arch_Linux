#pragma once
// Per-window Sheet Options.
//
// The spec is explicit that there is NO universal context menu. What there is: the little yellow
// ball on a window's title opens THAT window's own settings, each window instance keeps its own
// values, and the dialog has four header buttons (Save to Default, Load from Default, Delete
// Window, a yellow X that closes without deleting).
//
// The control lists here are taken from the documented tabs in the specification (section A2..A5)
// and are grouped exactly as the documentation groups them: Tools, Layer Mask, Display, Title
// Buttons. Where the spec says the ORDER of controls inside a tab still needs a screenshot
// cross-check, the order here is the documentation's list order and is marked as such -- it is not
// presented as a verified pixel match.
//
// Deliberately absent: any invented control. If an option is documented but the backend cannot
// honour it, it is still listed but reported UNSUPPORTED, so a user can see it exists and is not
// being faked. That is the spec's own instruction (D: "если конкретная функция отсутствует в
// backend, не имитируй её выполнение").
#include <array>
#include <cstddef>
#include <string>

namespace gma2port {

// Which sheet a set of options belongs to. A window instance's type decides which tabs exist.
enum class SheetKind {
    Fixture,        // Fixture Sheet        (A2)
    Channel,        // Channel Sheet        (A3)
    SequenceExec,   // Sequence Executor Sheet (A4 -- the spec renames Cue Sheet)
    Dmx,            // DMX Sheet            (A5)
};

// A control's input type. The dialog must not draw a checkbox where the desk draws a choice list.
enum class ControlKind {
    Toggle,   // on/off
    Choice,   // one of several named values
    Button,   // an action, not a value
    Slider,   // ScrollBar horizontal/vertical
    Number,   // a numeric input field (official manual: Columns is a green input field)
};

// One documented control inside a Sheet Options tab.
struct SheetControl {
    const char* label = "";
    ControlKind kind = ControlKind::Toggle;
    // For Choice controls: the documented values, in the documentation's order. Empty for
    // Toggle/Button/Slider.
    const char* const* choices = nullptr;
    std::size_t choice_count = 0;
    // True when this port cannot honour the setting yet. Drawn and listed, but not clickable, and
    // never silently applied. The spec allows exactly this -- rather than a simulation.
    bool unsupported = false;
};

// One tab of a sheet's options.
struct SheetTab {
    const char* name = "";
    const SheetControl* controls = nullptr;
    std::size_t control_count = 0;
};

// Whether `label` is a control this port actually HONOURS -- a control whose value something reads.
//
// The list is explicit rather than "everything not marked unsupported": that inverted default is how 40
// switches ended up flipping their own checkbox while changing nothing on screen. A control without a
// backend must be REFUSED BY NAME at the click site, never silently toggled. This function is the single
// place that decides, so the renderer (dimming) and the handler (refusing) cannot disagree.
[[nodiscard]] bool control_has_backend(const char* label);

// The same question asked about a (SHEET, LABEL) PAIR, which is the only honest form of it.
//
// `control_has_backend("Namefield")` is true because the FIXTURE Sheet's renderer reads it. That does
// NOT mean the CHANNEL Sheet reads it -- and the Channel Sheet was measured to have 26 of its 33
// controls dead. A label-only answer therefore reports genuinely dead switches as live, which is the
// "switch that lies" this project keeps digging out. The click site asks the pair form.
[[nodiscard]] bool control_has_backend(SheetKind sheet, const char* label);

// WHY a control is unsupported, or nullptr when it is honoured (or has no recorded reason).
//
// A bare flag tells an operator "no" without saying what is missing. The reason distinguishes a gap in
// THIS PORT from a gap in the SHOW FILE, which are very different things: "needs the fixture profile's
// From/To ranges, which this port does not decode" is honest about the port, while "the show has no
// RDM strings" is a fact about the file that would stay true in onPC too.
[[nodiscard]] const char* control_unsupported_reason(const char* label);
// Sheet-aware form used at the click site. The label-only form above answers "is this refused
// everywhere"; this one lets the SAME label be live on one sheet and refused on another with the
// reason naming the sheet's actual gap (e.g. Readout is live on Fixture/Channel, refused on DMX).
[[nodiscard]] const char* control_unsupported_reason(SheetKind sheet, const char* label);

// The four header actions every Sheet Options dialog carries (A1).
enum class SheetAction {
    SaveToDefault,
    LoadFromDefault,
    DeleteWindow,
    Close,
};

// Geometry of the dialog, computed from the window's own rectangle. Kept out of the renderer so
// a click and the pixels it lands on cannot disagree.
struct SheetOptionsLayout {
    // The dialog panel, centred on the window it belongs to.
    int x = 0, y = 0, w = 0, h = 0;
    // Header button rectangles, in SheetAction order.
    std::array<int, 4> header_x{};
    std::array<int, 4> header_y{};
    std::array<int, 4> header_w{};
    std::array<int, 4> header_h{};
    // Tab strip.
    int tab_x = 0, tab_y = 0, tab_w = 0, tab_h = 0;
    // Rows of the selected tab's controls.
    int row_x = 0, row_y = 0, row_w = 0, row_h = 0;
};

// The documentation's control tables. One function per sheet kind so the lists live in one place
// and the renderer, the hit test and the tests cannot drift apart.
const SheetTab* sheet_tabs(SheetKind kind, std::size_t& count);

// Human-readable sheet name, as the window title shows it. SequenceExec is "Sequence Executor
// Sheet" because the spec explicitly rejects the invented name "Cue Sheet".
const char* sheet_kind_name(SheetKind kind);

// Official 3.9 help "Display — Font": "There is currently only one font type available in the grandMA2
// software. So the only thing to change regarding the Font is the size. Tapping the button opens the
// Small Select Font pop-up ... one of the six different sizes - ranging from 10 to 22." The six
// labels are read from the official popup screenshot (popup_select-font_v3-3.png): 10, 12, 14, 16,
// 18, 22. Index 1 (12) is the onPC default observed in the Sheet Options row ("Dejavu12").
// §A2/A3 Layer Mask: Select Layer dropdown. The manual (key_of_sheet_options_layer_mask.html):
// "This is a drop down list that allows you to select one of the data layers. This will show the
// values in that layer. This can also be selected using the Layer Control bar". The eight names are
// Workspace::layer_label(0..7), the same strings the Layer Control bar paints, exported here so the
// dialog and the click handler share one list.
extern const char* const kSheetLayers[];
extern const std::size_t kSheetLayerCount;

extern const char* const kFontSizes[];
extern const std::size_t kFontSizeCount;

// Map a window title string to a sheet kind. Returns false for windows that have no sheet options
// (Setup, Patch, Playback, Network, Empty), which is a real distinction: those are not sheets and
// must not get a generic options dialog.
bool sheet_kind_from_title(const std::string& title, SheetKind& out);

// The sheet KIND a window type is, or false for a window that is not a sheet (Setup, Patch,
// Playback, Pool, Stage View...). This exists so a window can seed its OWN options the moment it is
// created: the values used to be zeroed until the user opened the options dialog, which meant a fresh
// Fixture Sheet drew no title buttons at all while the desk draws five -- A/B #12's `(none)`.
[[nodiscard]] bool sheet_kind_of_window(int window_type, SheetKind& out);

// Per-window option values: the control values of one window INSTANCE. Two Fixture Sheets can hold
// different settings, which is why this is keyed per instance rather than per type.
class SheetOptionsState {
  public:
    void reset(SheetKind kind);
    // Value of a Toggle/Choice control, addressed by tab index and control index. Returns 0 when
    // the address is out of range rather than inventing a value.
    [[nodiscard]] int value(std::size_t tab, std::size_t control) const;
    // Sets a value, refusing out-of-range addresses and clamping a Choice to its own count. Returns
    // false when the control is unsupported or the address is invalid, so a caller can tell a real
    // change from a no-op.
    bool set_value(std::size_t tab, std::size_t control, int v);
    [[nodiscard]] SheetKind kind() const { return kind_; }
    [[nodiscard]] std::size_t tab_count() const { return tab_count_; }
    // Storage caps. Public because the per-type default store (§A1) holds the SAME shape, and a second
    // copy of these two numbers is how a saved default would silently truncate.
    static constexpr std::size_t kMaxTabs = 8;
    static constexpr std::size_t kMaxControls = 40;
    // Which tab is showing in the dialog for this instance.
    std::size_t active_tab = 0;
    // Show-driven filter names chosen through Select Mask / Mask (Local) Load from. The Choice rows
    // have no fixed table (the labels come from the loaded show's DB_FILTER objects), so their
    // selection lives here too and travels with Save to Default / Load from Default. Without this
    // the dialog showed "-" after a restart even though the saved default was restored.
    std::string mask_filter_name;
    std::string local_mask_filter_name;
    // §A3: which control row the visible list starts at. A tab with more controls than the dialog can
    // show (Display has 14, the dialog fits 8) needs this, or its tail can never be reached -- and an
    // unreachable row is worse than a missing one, because the sheet paints it as if it were there.
    std::size_t row_scroll = 0;

    // ---- Save to Default / Load from Default (§A1) ----------------------------------
    //
    // The defaults belong to the sheet TYPE, not to this instance: that is the whole point of
    // "save these as the standard for this kind of window". The store is process-wide and keyed by
    // SheetKind, so two Fixture Sheets can differ while still sharing one saved default.
    //
    // SaveToDefault returns false when the instance has NO values to save (an unknown kind), so a
    // caller cannot report "saved" for something nothing stored.
    bool save_to_default();
    // LoadFromDefault returns false when no default has ever been saved for this kind, which is a
    // real state and must not be reported as "loaded": there is nothing to load.
    bool load_from_default();
    // Whether a default exists for `kind`. Needed so the UI can be honest about the button.
    [[nodiscard]] static bool has_default(SheetKind kind);

  private:
    SheetKind kind_ = SheetKind::Fixture;
    std::size_t tab_count_ = 0;
    // values_[tab][control]. Flat-ish storage with a fixed per-tab cap keeps this simple and avoids
    // a map whose missing key would read as a lie (0) instead of "not set".
    std::array<std::array<int, kMaxControls>, kMaxTabs> values_{};
};

// Layout for a dialog belonging to a window at (wx,wy,ww,wh).
SheetOptionsLayout sheet_options_layout(int wx, int wy, int ww, int wh);

// Which header action is under a point, or -1.
int sheet_action_at(const SheetOptionsLayout& l, int px, int py);
// Which tab is under a point, or -1.
int sheet_tab_at(const SheetOptionsLayout& l, SheetKind kind, int px, int py);
// Which control row is under a point, or -1. `scroll` shifts the mapping so the rows that fit higher
// up can still be reached after the list scrolls.
int sheet_row_at(const SheetOptionsLayout& l, SheetKind kind, std::size_t tab, int px, int py,
                 int scroll = 0);
// How many rows FIT in the dialog. A tab with more controls than this needs scrolling, otherwise its
// tail is drawn nowhere and can never be clicked.
int sheet_visible_rows(const SheetOptionsLayout& l, int host_h);
// The first control row actually visible for `row_scroll`/`visible_rows`, clamped to the last full
// page. The renderer and the click handler MUST use this same value, or an over-scrolled list paints
// one row and activates another.
int sheet_clamp_scroll(std::size_t control_count, std::size_t row_scroll, int visible_rows);

} // namespace gma2port

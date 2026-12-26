#pragma once
#include "gma2port/effect.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/readout.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <cstddef>
#include <string>

namespace gma2port {

// The working half of the console: everything left of the hardware panel.
//
// The vertical bands are the operator's reference coordinates at 1600x950, expressed as fractions
// of the content height so the structure survives any window size:
//
//   25..295    attribute tabs, the layer bar and the four encoders  (kAttrBand)
//   295..635   the working windows                                  (kWindowBand)
//   635..670   the command line                                     (kCommandBand)
//   670..855   two rows of executor cells                           (kExecBand)
//   855..950   two rows of executor keys                            (kExecKeyBand)
//
// Bands are computed in one place (band_rect) and used by BOTH the renderer and the hit tests,
// because the earlier version computed them twice and the tabs responded where they were not drawn.
class Workspace {
public:
    // --- attribute tabs ------------------------------------------------------------
    static constexpr std::size_t kTabCount = 8;
    static const char* tab_label(std::size_t i);
    static Rect tab_rect(int width, int height, const Theme& t, std::size_t i);
    static int tab_at(int width, int height, const Theme& t, int px, int py);
    // The bar under the tabs: group name, Value Layer, Eff.Layer, Value, Fade, Delay, Align Off,
    // MAtricks, Special Dialog.
    static Rect attribute_bar_rect(int width, int height, const Theme& t);
    static std::size_t kAttributeBarCount();
    static const char* attribute_bar_label(std::size_t i);

    // --- layer buttons --------------------------------------------------------------
    static constexpr std::size_t kLayerCount = 8;
    static const char* layer_label(std::size_t i);
    static Rect layer_rect(int width, int height, const Theme& t, std::size_t i);
    // The group-name cell at the left of the attribute bar. NOT a layer: a click there must not select
    // a layer, so the hit test has to be able to recognise it as deliberately inert.
    static Rect layer_name_rect(int width, int height, const Theme& t);
    static int layer_at(int width, int height, const Theme& t, int px, int py);
    // §A2 #27: what an encoder turn means depends on the selected value layer. Value Layer (0) and
    // Value (2) write an attribute level via `At`. Fade (3) and Delay (4) would edit cue timing, but
    // this port has no measured encoder increment for seconds, so they refuse by NAME instead of
    // guessing a step. Eff.Layer (1), Align Off (5), MAtricks (6) and Special (7) have no encoder
    // backend at all. Returns the command line to parse, or "" with `reason` set.
    [[nodiscard]] static std::string layer_encoder_command(std::size_t layer, int direction,
                                                            int step, const char* attr,
                                                            std::string& reason);

    // §A2 Effect Layers (row 56). Official "Layers in Sheets – Channel Sheet and Fixture Sheet":
    // Effect Layers comprise Form, Speed, Speed Group, Low, High, Phase, Width, Fade, Delay,
    // Attack, Decay, ID. Five are modelled in the effect engine (Form, Low, High, Width, Phase);
    // the four encoder knobs carry Form, Low, High, Width, and Phase is reached on the command
    // line (`Effect n Phase x`). The knob-to-parameter order follows the manual's listed order;
    // it is a port layout choice, not a measured onPC encoder assignment.
    static constexpr std::size_t kEffectLayerEncoders = 4;
    [[nodiscard]] static const char* effect_layer_encoder_name(std::size_t knob);
    // Builds the command for one Eff.Layer encoder turn. `effect` is the selected effect or null
    // (then `reason` names "Eff.Layer: no effect selected ..."). Refuses by name when the effect
    // is missing or the value cannot move (Low at High).
    [[nodiscard]] static std::string effect_layer_encoder_command(int effect_number, std::size_t knob,
                                                                   int direction, int step,
                                                                   const Effect* effect,
                                                                   std::string& reason);
    // Readout value 0..255 for the knob arc: Form = index across the four forms; Low/High/Width
    // = percent mapped to 0..255.
    [[nodiscard]] static int effect_layer_encoder_value(std::size_t knob, const Effect* effect);

    // --- encoders ------------------------------------------------------------------
    static constexpr std::size_t kEncoderCount = 4;
    // The knob disc. 110..120 px diameter at 1600x950.
    static Rect encoder_rect(int width, int height, const Theme& t, std::size_t i);
    static int encoder_at(int width, int height, const Theme& t, int px, int py);
    static int encoder_direction(int width, int height, const Theme& t, int px, int py);
    // The rectangle above a knob that names its attribute and shows the value.
    static Rect encoder_label_rect(int width, int height, const Theme& t, std::size_t i);
    // The Normal/Fine/Ultra switch, split into its three zones.
    static Rect encoder_precision_rect(int width, int height, const Theme& t, std::size_t i);
    static int encoder_precision_at(int width, int height, const Theme& t, int px, int py);

    // --- the window area ------------------------------------------------------------
    static Rect window_area_rect(int width, int height, const Theme& t);
    static Rect view_button_rect(int width,int height,const Theme& t,int slot);
    // Screen 3/4 two rows of 15; 0..14 faders, 15..29 buttons. Screen 2
    // has no hardware dials in its bottom readout area.
    static Rect numbered_executor_rect(int width,int height,const Theme& t,std::size_t cell);
    static int numbered_executor_number(const Theme& t,std::size_t cell);
    static Rect numbered_strip_rect(int width,int height,const Theme& t);
    enum class Screen2Control {NoControl,SelectedMaster,XFade,Select,GoBack,Go,ProgramTime,ExecTime,EncoderLabel};
    struct Screen2Hit { Screen2Control control=Screen2Control::NoControl; int encoder=-1; double level=0; };
    static Rect screen2_rect(int width,int height,const Theme& t,Screen2Control control);
    static Screen2Hit screen2_hit(int width,int height,const Theme& t,int px,int py);
    static void render_screen2_status(Surface&,int width,int height,const Theme&,
        double selected_master, bool default_times);

    static Rect window_title_rect(int width, int height, const Theme& t, std::size_t index,
                                  std::size_t count);
    static Rect window_body_rect(int width, int height, const Theme& t, std::size_t index,
                                std::size_t count);
    static int window_at(int width, int height, const Theme& t, std::size_t count, int px, int py);
    // The little yellow round indicator on the LEFT of a window title. Clicking it opens THAT
    // window's Sheet Options -- it is not a universal context menu, and it is not the title bar
    // (dragging the title moves the window; this opens its settings). Separate from the title
    // rectangle because the two do different things, and a single hit test would have merged them.
    static Rect window_options_ball_rect(int width, int height, const Theme& t, std::size_t index,
                                         std::size_t count);
    // Index of the window whose options ball is under the point, or -1.
    static int window_options_ball_at(int width, int height, const Theme& t, std::size_t count,
                                      int px, int py);

    // --- the command line -----------------------------------------------------------
    static Rect command_rect(int width, int height, const Theme& t);
    static Rect command_status_plus_rect(int width,int height,const Theme& t);

    // --- the executor grid ----------------------------------------------------------
    // Two rows of ten cells: 201..210 and 211..220.
    static constexpr std::size_t kExecutorRows = 2;
    static constexpr std::size_t kExecutorCols = 10;
    static constexpr std::size_t kExecutorCells = kExecutorRows * kExecutorCols;
    static Rect executor_cell_rect(int width, int height, const Theme& t, std::size_t i);
    static int executor_cell_at(int width, int height, const Theme& t, int px, int py);
    static Rect executor_key_rect(int width, int height, const Theme& t, std::size_t i,
                                  std::size_t key);

    // A Mini Executor has three independent interactive zones, and they must NOT all be the same
    // click. On the desk:
    //
    //   Title (number + sequence name)  -> Assign Menu
    //   Middle (cue information)        -> temporary Sequence Executor Editor
    //   Keys below (Go / Off / ...)     -> that key's own function
    //
    // Treating the whole cell as one "Go" (or as one "Select") is what made the grid feel fake:
    // there was no way to reach the assign menu or the editor, and no way to select an executor
    // without starting it.
    enum class ExecutorZone { None, Title, Middle, Key, Fader, UnsupportedKey };
    struct ExecutorHit {
        int index = -1;      // which cell, or -1
        ExecutorZone zone = ExecutorZone::None;
        std::size_t key = 0; // which key, when zone == Key
        int number=0;        // printed physical address, not a dense bank index
        bool fader=false;    // uses fader rather than button page
        double level=0.0;    // only for Fader zone
        explicit operator bool() const { return index >= 0 && zone != ExecutorZone::None; }
    };
    static ExecutorHit executor_hit(int width, int height, const Theme& t, int px, int py);
    // Upper and lower Empty buttons with no verified assignment are not
    // interchangeable with the one native Button key or fader.
    enum class ExternalExecutorPart { UpperKey1,UpperKey2,Track,LowerKey,ButtonKey };
    static Rect external_executor_rect(int width,int height,const Theme& t,std::size_t cell,ExternalExecutorPart part);

    // --- drawing --------------------------------------------------------------------
    struct EncoderView {
        const char* attribute = "Pan";
        int value = 0;
        int precision = 0;
        // True when the selected fixtures hold DIFFERENT values for this attribute. Drawn as a
        // distinct marker: showing one number would claim they agree, and showing the highest as if
        // it were "the" value is the fake this flag replaces.
        bool mixed = false;
        // Display format for the value; the manual (key_of_sheet_options_display) says changing a
        // sheet's readout also changes the Encoder Bar, so the bar prints through the same formatter.
        // Decimal keeps non-level bars (DMX tester, Executor Toolbar) printing plain numbers.
        Readout readout = Readout::Decimal;
        std::string value_text_override; // exact linked optical unit, not an 8-bit DMX fiction
    };
    // The text an encoder prints: "--" when the selected fixtures disagree, otherwise the value in
    // the view's readout (8-bit level; natural/physical fall back to percent by readout_text()).
    [[nodiscard]] static std::string encoder_value_text(const EncoderView& view);

    // What an encoder shows for a given attribute group and knob, read from the PROGRAMMER's own
    // state for the current selection.
    //
    // This is a free function rather than a few lines inside the window renderer because it is the
    // part that has to be true: a knob whose drawn value is not the fixtures' value is decoration.
    // Kept out of the renderer so it can be tested against a real Programmer with no window.
    static EncoderView encoder_view(const Programmer& programmer, std::size_t attribute_group,
                                    std::size_t knob, int precision);
    // The attribute name a knob addresses in a group. Group 0 knob 0 is Dimmer, and so on.
    static const char* encoder_attribute(std::size_t attribute_group, std::size_t knob);
    // The title colour is state, not decoration. The desk uses it to tell an operator at a glance
    // which executor is selected, pinned, or has a dialog open on it.
    enum class ExecutorState {
        Normal,     // black title
        Selected,   // green title
        Pinned,     // orange title
        AssignOpen, // red title
        EditorOpen, // dark red title
    };
    struct ExecutorView {
        const char* number = "";
        const char* label = "";
        const char* cue = "";
        int level = 0;
        bool running = false;
        ExecutorState state = ExecutorState::Normal;
        const char* button_label = "";
        bool native_button_only=false; // original fader namespace not imported
    };
    // The title band colours for a state, extracted from the renderer so all five documented colours
    // can be TESTED rather than only looked at. They are the whole point of the state field, and a
    // colour that is drawn but never checked is how a green selected title could silently go black.
    static void executor_title_colours(ExecutorState state, std::uint32_t& bg, std::uint32_t& fg);

    static void render(Surface& s, int width, int height, const Theme& t,
                       std::size_t active_tab, std::size_t active_layer,
                       const EncoderView* encoders, std::size_t encoder_count,
                       const std::string& command_text, const std::string& response,
                       bool response_ok, const ExecutorView* executors, std::size_t exec_count,
                       const char* const* window_titles, std::size_t window_count,
                       std::size_t focused_window,
                       // Optional per-window frames from WindowLayout. When null the even grid is
                       // used, which keeps every existing offscreen screenshot unchanged; when
                       // present a window draws where the user actually dragged it.
                       const Rect* window_frames = nullptr,
                       // Layer Control: false hides the attribute/layer strip row.
                       bool show_layers = true,
                       const char* command_prompt = "[Channel]> ",
                       bool attribute_context=true, bool offline_status=false,
                       std::size_t command_caret=std::string::npos);
    // Draw the two real numbered-screen playback strips using the same physical
    // slot-to-model binding used by executor_hit. Missing assignments stay blank.
    static void render_numbered_executors(Surface& s, int w,int h,const Theme& t,
        const ExecutorView* cells,int fader_page,int button_page);
};

} // namespace gma2port

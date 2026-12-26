#pragma once
#include "gma2port/command_line.hpp"
#include "gma2port/console.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include "gma2port/workspace.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {

// Actual original CSEC (selected executor and timing controls), CBAR
// (six faders/buttons with command and encoder toolbar) and EBAR (encoder
// bar). These are persistent windows, NOT the floating Command Overlay
// and never synthesize clicks on hidden physical screen coordinates.
enum class ControlWindowKind { CommandSection, CommandWingBar, EncoderBar };
enum class ControlAction {
    None, Title, Options, CommandLine, CommandStatus, SelectedMaster, SelectedSelect,
    SelectedGo, SelectedGoBack, SelectedOff, SelectedOn, SelectedPause, SelectedEditor,
    UnsupportedXFade, UnsupportedProgramTime, UnsupportedExecTime, UnsupportedRate,
    UnsupportedOffTime, UnsupportedFastPlayback, UnavailableEncoder, AttributeTab, Layer, EncoderPrecision,
    EncoderValue, EncoderTurn, PhysicalExecutor
};
struct ControlHit {
    ControlAction action=ControlAction::None;
    int index=-1,mode=-1,direction=0;
    double level=0.;
    std::size_t caret=0;
    Workspace::ExecutorHit executor;
    explicit operator bool()const{return action!=ControlAction::None;}
};

struct ControlCue {
    int number=0;
    std::string label;
    bool active=false;
};
struct SelectedControlModel {
    std::optional<std::size_t> slot;
    int sequence=0,group_master=0;
    std::string caption;
    std::optional<double> master;
    bool active=false,paused=false;
    std::array<ControlCue,3> cues{}; // previous/current/next
};
[[nodiscard]] SelectedControlModel control_selected_model(const Console&);
struct WingExecutorPresentation {
    int number=0;
    std::optional<std::size_t> slot;
    int sequence=0,cue=0,group_master=0;
    std::string name,cue_label,key_label;
    std::optional<double> fader;
    bool selected=false,running=false,paused=false;
    bool native_record_present=false,native_occupied=false,native_controls_verified=false;
    std::uint32_t native_target_class=0,native_target_id=0;
};
[[nodiscard]] WingExecutorPresentation wing_executor_model(const Console&,std::size_t page_zero,int printed_number);
[[nodiscard]] std::vector<std::size_t> control_encoder_tabs(const Console&);

// Renderer receives the SAME active encoder presentation that the main
// console builds. It never maintains a second unrelated programmer, and
// the caller may mark a real external linked toolbar instead of attributes.
struct ControlWindowContext {
    std::size_t active_tab=0,active_layer=0,fader_page=0,button_page=0;
    int encoder_precision=0;
    bool linked_toolbar=false,wing_executor_toolbar=false,fixture_keyword=false,offline_status=false;
    std::array<Workspace::EncoderView,4> encoders{};
    std::string command_text,response;
    std::size_t command_caret=0;
    bool response_ok=true;
};
struct WingExecutorLayout {Rect frame,title,middle,fader,key;int printed=0;bool is_fader=false;};
struct ControlWindowLayout {
    Rect frame,title,options,command,command_status,command_text;
    Rect selected_cues,selected_master,selected_xfade,program_time,exec_time;
    std::array<Rect,6> selected_keys{}; // Off,On,Go; Select,GoBack,Go
    Rect feature_name,encoder_area;
    std::array<Rect,8> tabs{},layers{};
    std::array<Rect,4> encoder_fields{},encoder_precision{};
    std::array<Rect,12> wing_transport{}; // editor, fast, GoBack, Pause, Off, Go, fast, Master, Rate, OffTime...
    std::array<WingExecutorLayout,12> wing_slots{};
    Rect fader_row_title,button_row_title;
    int font=11;
};
[[nodiscard]] ControlWindowLayout control_window_layout(Rect frame,ControlWindowKind,
                                                         const std::vector<std::size_t>& visible_tabs,bool wing_executor_toolbar=false);
[[nodiscard]] ControlHit control_window_hit(const ControlWindowLayout&,ControlWindowKind,
                                             const Console&,const Programmer*,const ControlWindowContext&,int x,int y,int button);
void render_control_window(Surface&,const Theme&,Rect frame,ControlWindowKind,const Console&,
                           const Programmer*,const ControlWindowContext&);

struct ControlResult {bool consumed=false,ok=true;std::string message;};
// Direct selected playback controls and shared command caret have real
// engine dispatch here. PhysicalExecutor and Encoder* hits intentionally
// return not consumed for the existing richer semantic main dispatcher
// (pending Select / Assign / editor / Flash / calculator / active layer).
ControlResult apply_control_window_action(Console&,Programmer&,CommandLine&,const ControlHit&);
} // namespace gma2port

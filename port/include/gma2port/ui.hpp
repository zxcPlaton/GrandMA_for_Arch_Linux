#pragma once
#include "gma2port/readout.hpp"
#include "gma2port/browser.hpp"
#include "gma2port/cell_edit.hpp"
#include "gma2port/filters.hpp"
#include "gma2/cue_levels.hpp"
#include "gma2port/command_dialogs.hpp"
#include "gma2port/basic_window_menu.hpp"
#include "gma2port/sequence_window.hpp"
#include "gma2port/info_window.hpp"
#include "gma2port/monitor_windows.hpp"
#include "gma2port/color_picker_window.hpp"
#include "gma2port/control_windows.hpp"
#include "gma2port/system_windows.hpp"
#include "gma2port/page_windows.hpp"
#include "gma2port/universe_window.hpp"
#include "gma2port/smart_window.hpp"
#include "gma2port/help_window.hpp"
#include "gma2port/camera_pool.hpp"
#include "gma2port/form_pool.hpp"
#include "gma2port/selection_pool_windows.hpp"
#include "gma2port/timecode_windows.hpp"
#include "gma2port/layout_window.hpp"
#include "gma2port/view_store.hpp"
#include "gma2port/view_ui.hpp"
#include "gma2port/fixture_wizard_ui.hpp"
#include "gma2port/attribute_calculator.hpp"
#include "gma2port/color_picker_ui.hpp"
#include "gma2port/attribute_calculator_ui.hpp"
#include "gma2port/channel_sheet.hpp"
#include "gma2port/dmx_sheet.hpp"
#include "gma2port/command_line.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/input.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/sound_input_window.hpp"
#include "gma2port/native_master_assignments.hpp"
#include "gma2port/patch_layers.hpp"
#include "gma2port/playback_window.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/sheet_options.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/stage_preview_ui.hpp"
#include "gma2port/theme.hpp"
#include "gma2port/window_layout.hpp"
#include <cstdint>
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gma2port {

// ExecutorBank is included, not forward-declared: the renderer calls its members,
// and a forward declaration only compiled because a cast hid the incomplete type.
class Console;

// One entry in the show / pool listings shown by the port.
struct PoolItem {
    std::string number;
    std::string name;
    bool active = false;
};

// Fixed-size value storage on the heap for newly independent per-screen
// window settings. A stack SessionState (offscreen and public library callers)
// must not grow with all 8x128 potential popup editors. Copies are deep;
// assigning {} resets exactly N cells rather than introducing a variable size.
template<class T,std::size_t N>
class WindowAuxStates {
public:
    WindowAuxStates()=default;
    WindowAuxStates(const WindowAuxStates&)=default;
    WindowAuxStates& operator=(const WindowAuxStates&)=default;
    [[nodiscard]] constexpr std::size_t size()const{return N;}
    T& operator[](std::size_t i){return data_[i];}
    const T& operator[](std::size_t i)const{return data_[i];}
    auto begin(){return data_.begin();}auto end(){return data_.end();}
    auto begin()const{return data_.begin();}auto end()const{return data_.end();}
private:
    std::vector<T> data_=std::vector<T>(N);
};

struct ShowSummary {
    std::string file;
    std::string version;
    std::string show_name;
    std::size_t objects = 0;
    std::size_t text_fields = 0;
    std::vector<PoolItem> stations;  // read from DB_NETWORK_CONFIG
    std::vector<PoolItem> sequences; // read from the recovered object tree
    std::vector<PoolItem> cues;      // DB_CUE records under sequences
    // Real decoded timing per cue, index-matched with `cues`. The sheet draws these in the Fade /
    // Delay columns; an unrecovered value stays empty rather than becoming a fake 0.0.
    std::vector<gma2::CueTiming> cue_timings;
    // Which SEQUENCE each entry in `cues` belongs to, index-matched with it. The flat list used to
    // carry the sequence only inside the "2.5" number string, so the Sequence Executor Sheet could
    // not filter by executor without parsing a display label -- and it did not filter at all, showing
    // every cue of the whole show (§A4). An explicit field derived from the recovered hierarchy is
    // the same fact stated once, not a second source of truth.
    std::vector<std::size_t> cue_sequences;
    // Real pool contents, read from the show rather than drawn as decoration.
    //
    // CORRECTED, and the comments here used to be the wrong way round. Measured on two shows:
    // class 45 is the FIXTURE class and class 57 is the 3D scene-object class. The evidence: only
    // class-45 records own class-46 subfixtures, and a subfixture is where the DMX address lives;
    // the patch decoder reads 33 real fixtures out of class 45 with addresses 1/10/16/41...
    //
    // `presets` is therefore EMPTY on purpose. It used to be filled with class-45 names, which meant
    // the Preset pool listed light fixtures ("Hazer", "ND 12", "Dim 100"). The real preset class was
    // searched for and not found, so the pool refuses instead of showing another kind's objects.
    std::vector<PoolItem> presets;  // class 62 -> 64 -> 65, numbered "<type>.<slot>"
    // The preset TYPE labels the show itself stores (class 31): "All", "Dimmer", "Position", "Gobo",
    // "Color", "Beam", "Focus", "Control", "Shapers", "Video". Read rather than hardcoded, because
    // an invented type table would label a pool the user cannot reconcile with their desk.
    std::vector<std::string> preset_type_names;
    std::vector<PoolItem> fixtures; // class 45
    // §B4: the other pool kinds. Class ids were found by walking the DECODED tree of two real shows and
    // reading the names each class carries -- not guessed:
    //   75 -> group names   ("All", "RGB row 4")
    //   78 -> effect names  ("Circle", "Swing")
    //   93 -> macro names   ("start", "scene 16")
    // A class whose names are not readable in a given show yields an empty list, and that pool then says
    // so instead of drawing invented cells.
    std::vector<PoolItem> groups;  // class 75
    // Native class-75 references identify class-46 Subfixtures, not port fixture numbers.
    // Pool position is the identity even if several groups have identical labels.
    std::map<int, std::vector<std::uint32_t>> group_subfixture_ids;
    std::vector<PoolItem> effects; // class 78
    std::vector<PoolItem> macros;  // class 93
    // §B4: the Timer pool. `DB_TIMER` is class 297 (the pool container itself is 296), taken from
    // evidence/show-registry.tsv, which lists "297 DB_TIMER". theatre_demo_show carries the pool
    // (class 296 = 1) and no timers (class 297 = 0), so this pool is correctly EMPTY there -- but a
    // show that does define timers must show them, and `pool_src = nullptr` made that impossible.
    std::vector<PoolItem> timers;  // class 297
    // §A3 Select Mask: the show's FILTER objects (class 68), read by `read_filters`. Their labels are
    // what the desk puts in the Select Mask dropdown, so the port fills that dropdown from the file
    // instead of from the manual's prose. The masks are carried but NOT applied: the bit order is
    // unproven across shows, and a wrong bit order hides the wrong fixtures silently.
    std::vector<ShowFilter> filters;
    std::size_t tree_nodes = 0;
    std::size_t tree_depth = 0;
    // The recovered sequence/cue hierarchy itself, so the interactive browser
    // filters real show data instead of re-parsed strings.
    std::vector<gma2::SequenceEntry> hierarchy;
    // Stored levels and positions, decoded from the cue bodies and resolved to DMX
    // addresses: sequence -> cues -> (address, value). Empty when the show could not be
    // decoded, and the loader then installs cues with timing and no picture rather than
    // inventing one.
    std::map<std::size_t, std::vector<gma2::CueLevels>> levels;
    // True when every decoded cue is trusted. A cue is untrusted when two of its own
    // records resolve to one address; those cues are refused individually, so one bad
    // cue does not darken a show.
    bool levels_reliable = false;
    std::size_t untrusted_cues = 0;
    // Real attribute names from the show's own attribute table (class 33), in the
    // order the console stores them: DIM, STROBEINTENSITY, DIMMERCURVE, PAN, TILT,
    // ... Measured 233 of them in mean girls, 210 in theatre_demo_show, 238 in
    // surpriz -- each show different, which is why they are read rather than written
    // into the source.
    std::vector<std::string> attribute_names;
    // Parallel to attribute_names: the DB_ATTRIBUTE.attribute_index each class-33 record carries in
    // its body (+4). 0xffffffff marks a table entry with no assigned index. Needed to apply a
    // DB_FILTER mask, whose bit i is attribute_index i.
    std::vector<std::uint32_t> attribute_indices;
    // Channel number inside its fixture (0-based) -> the attribute that channel drives,
    // as a name taken from attribute_names.
    //
    // Native class47 +36 is a channel-definition ID. The guarded class38
    // definition supplies explicit attribute ID (+80), resolved against the
    // class33 body indices above; storage row numbers are not IDs.
    //
    // Keyed by (fixture, channel offset) rather than by DMX address because the same
    // address in another universe is a different channel, and a patch change must not
    // silently repoint an attribute.
    std::map<std::pair<int, int>, std::string> channel_attributes;
    // Fixture TYPES the show itself defines, read from DB_FIXTURE_TYPE records (class 35).
    //
    // The name sits at payload + 28 with NO length prefix -- measured by dumping the bytes of
    // the first record, which reads "Universal Attributes". A length prefix was assumed first,
    // the read returned nothing, and that is why the dump came before the code.
    //
    // mean girls defines 16: Cyan 8000XE, Phantom 130 Spot, STAGELEDRGB180 V2, LED - IRGBWAS and
    // others. Falling back to the port's five built-in profiles would tell an operator their rig
    // is made of DIMMERs, which is a lie a patcher cannot work around.
    std::vector<std::string> fixture_types;

    // Class-35 fixture type metadata measured from the record itself: the display name at +28
    // (length-prefixed u32), then short name and manufacturer as consecutive u32-length strings.
    // Example (mean girls): name "Cyan 6000XE", short "C6000XE1", manufacturer "Silver Star";
    // the same display name appears twice with different short names ("C6000XE1"/"C6000XE5"),
    // which is what makes the duplicates distinguishable rows rather than a decode fault.
    struct FixtureTypeInfo {
        std::string name;         // class-35 display name (payload +28)
        std::string short_name;   // payload +28+len(name): the fixture's "[Preset] <short>" suffix
        std::string manufacturer; // next length-prefixed string
        std::string display;      // label to draw: name, with short/#N disambiguation for duplicates
    };
    std::vector<FixtureTypeInfo> fixture_type_infos;
};

// Grouped cell-local auxiliary state. The live object stores are separate
// authoritative models: switching screens never copies a camera/form,
// timecode playback, active command filter or selected world.
struct Stage5WindowState {
    PageWindowState page;
    UniverseWindowState universe;
    SmartWindowState smart;
    HelpWindowState help;
    CameraPoolState camera_pool;
    CameraLinkSettings camera_link;
    CameraLinkMenuState camera_menu;
    // Local inspection of an immutable imported perspective. Never stored as
    // a source-camera mutation, and never applied after changing its identity.
    std::optional<StageCamera> camera_inspection_pose;
    int camera_inspection_slot=0;
    std::uint64_t camera_inspection_revision=0;
    void clear_camera_inspection(){camera_inspection_pose.reset();camera_inspection_slot=0;camera_inspection_revision=0;}
    FormPoolState form_pool;
    SelectionPoolWindowState selection;
    TimecodeWindowState timecode;
    [[nodiscard]] Stage5PersistentOptions persistent()const{
        return {smart.settings,help.settings,camera_link,selection.row_height,timecode.view_start,timecode.visible_ticks};
    }
    void restore(const Stage5PersistentOptions& options){
        *this={};smart.settings=options.smart;help.settings=options.help;camera_link=options.camera_link;
        selection.row_height=options.selection_row_height;timecode.view_start=options.timecode_view_start;
        timecode.visible_ticks=options.timecode_visible_ticks;
    }
    void cancel_transient(){
        smart.menu=SmartMenu::Closed;smart.notice.clear();smart.notice_ok=true;
        help.search_focus=false;help.select_all=false;
        camera_pool.cancel_transient();camera_menu={};form_pool.cancel_transient();
        selection_pool_cancel_transient(selection);timecode.cancel_transient();
    }
};
// Everything the window draws that is not derived from the show file itself.
struct SessionState {
    const CommandLine* command = nullptr;
    const Programmer* programmer = nullptr;
    // Executor bank and console, when the window has them. Null keeps the
    // previous layout, so offscreen screenshots of show data alone are unaffected.
    const ExecutorBank* executors = nullptr;
    const Console* console = nullptr;
    // Non-owning read-only renderer access to the actual live show/runtime.
    // Main owns mutable access; passive X11 host copies cannot mutate stores.
    const CameraStore* camera_store=nullptr;
    const FormStore* form_store=nullptr;
    const TimecodeStore* timecode_store=nullptr;
    const SelectionPools* selection_pools=nullptr;
    const SelectionPoolState* selection_pool_state=nullptr;
    SelectionPoolWindowContext selection_pool_context;
    // Stage6 caches and actual show models are externally owned. Passive
    // renderers only observe these pointers; no provider is opened or polled.
    const DeviceSnapshotStore* device_store=nullptr;
    const SoundInputModel* sound_input=nullptr;
    const PluginPoolStore* plugin_store=nullptr;
    const AgendaStore* agenda_store=nullptr;
    std::optional<AgendaClock> agenda_clock;
    const MediaFrameHub* media_hub=nullptr;
    std::int64_t media_now_ms=0;
    const PixelMapperStore* pixel_mapper_store=nullptr;
    const ImagePoolStore* image_store=nullptr;
    const ChannelPageStore* channel_page_store=nullptr;
    const GroupMasterStore* group_master_store=nullptr;
    const SpecialMasterInventory* special_master_inventory=nullptr;
    const NativeMasterAssignments* native_master_assignments=nullptr;
    RdmSelectionContext rdm_context;
    // Name of the active output protocol, e.g. "art-net" or "sacn". Null when the
    // console is silent; the status bar must not claim a protocol it is not using.
    const char* protocol = nullptr;
    // Received DMX, when the window listens. Null means the console only sends.
    // The status bar shows the frame count so a user can tell "no rig connected"
    // from "rig talking but nothing patched to it".
    const DmxInput* input = nullptr;
    // Universe the Setup view is working in. Patched cells and DMX-monitor clicks
    // use this instead of a hardcoded universe 1, which made multi-universe rigs
    // unpatchable by mouse.
    std::uint16_t universe = 1;
    // §A5: what a DMX cell shows besides its level, and how addresses are written. These belong to
    // the SESSION, because the renderer and any hit test must read ONE decision -- a switch that
    // changed the picture but not the model is how this port got buttons that paint where nothing
    // answers.
    DmxAdditional dmx_additional = DmxAdditional::OnlyValues;
    bool dmx_readout_absolute = false;
    bool dmx_only_selected = false;
    // §A2/A3/A5 Display tab: how sheets PRINT a level. ONE value, read by the renderer, because the
    // manual says the same readout also drives the Encoder Bar -- a value only the dialog knew would
    // be one more "switch that lies".
    //
    // Default Percent is what the sheets printed before this existed, so no appearance changes
    // silently.
    Readout readout = Readout::Percent;
    // §A8: per-window playback settings, held ONCE per window kind so the renderer and the click
    // handler read the same values. Before this the model (playback_window.cpp) existed and was
    // fully tested, but nothing in the UI ever consulted it: Direct Action, the fader mode and the
    // page sources were settings no pixel and no click could observe, which is exactly the
    // "switch that lies" the port is supposed to refuse.
    std::array<gma2port::PlaybackWindowSettings, gma2port::kPlaybackWindowKindCount>
        playback_settings{};

    // §A5 Programmer Colors: paint a cell in the programmer's colour when the programmer holds that
    // channel. Off by default, because colouring every programmed cell is a choice, not a default.
    bool dmx_programmer_colors = false;
    // §A5 Display: Columns. Manual: "Columns is an option in Channel, DMX, Fixture, and Content
    // sheets." For the DMX monitor it is the grid column count (dmx_cell_rect / dmx_channel_at).
    // Seeded from the onPC Sheet Options field observed showing 20.
    int dmx_columns = 20;
    // §A5 Tools / Title Buttons: Link Encoders. Manual (h_key_of_sheet_options_tools.html): "If
    // this option is on then activating the sheet (by tapping inside the sheet) will change the
    // Encoder Toolbar. DMX Sheet: The Encoder Toolbar will turn into the DMX tester." The DMX
    // Sheet's own cell click already calls this "activating the sheet", so the link flag plus the
    // focused DMX window puts the encoder bar in DMX-tester mode: Encoder 1 = Universe, Encoder 2 =
    // DMX address, Encoder 3 = test output percent (the three controls the manual describes).
    bool dmx_link_encoders = false;
    // Tester selection: the address the centre-left encoder steps and the centre-right encoder drives.
    int dmx_tester_address = 1;
    double dmx_tester_output = 0.0;
    // §A2/A3 Display: Font. Official help: only one font type exists in grandMA2; the Font button
    // opens "Small Select Font" with six sizes 10 12 14 16 18 22. onPC 3.9.63.11 showed "Dejavu12"
    // (size 12) as the current value. Read by the Fixture Sheet (horizontal + vertical) and the
    // Channel Sheet layouts; 0 means "not changed" and keeps each sheet's own default.
    int sheet_font_size = 12;
    // §A2/A3 Tools ScrollBar horizontal/vertical. These are Tools tab toggles in Sheet Options; the
    // horizontal one has no backend (the fixture sheet's columns fit its width). The vertical one
    // draws a real scrollbar widget on the Fixture and Channel sheets when the rows overflow, and
    // its thumb can be clicked/dragged/wheeled — the manual: "at the right side of the sheet. The
    // scroll bar is only visible if it is needed."
    bool sheet_scrollbar_vertical = false;
    // §A2 Tools ScrollBar horizontal: Fixture Sheet horizontal style scrolls its attribute columns
    // (manual h_key_of_sheet_options_tools: "turn on or off the horizontal scroll bar at the bottom
    // of the sheet. The scroll bar is only visible if it is needed."). `fixture_hscroll` is the
    // first visible attribute column; the bar is drawn only when the columns overflow the body.
    bool sheet_scrollbar_horizontal = false;
    int fixture_hscroll = 0;
    // §A4 Tools ScrollBar horizontal: Sequence Executor horizontal offset in PIXELS over the
    // natural-width cue table (cue_column_layout(..., scroll_px, true)).
    int cue_hscroll = 0;
    // §A5 Tools ScrollBar vertical: the DMX grid is a fixed 512-channel wall with a vertical bar
    // when it overflows. The offset is in GRID ROWS; dmx_monitor/dmx_cell_rect/dmx_channel_at read it.
    int dmx_scroll = 0;
    // Thumb drag state: >0 while the pointer is dragging the vertical scrollbar of sheet
    // `scrollbar_drag_window`; `scrollbar_drag_origin` is where the press hit the thumb and
    // `scrollbar_drag_start` the scroll offset at the press.
    bool scrollbar_dragging = false;
    int scrollbar_drag_window = -1;
    int scrollbar_drag_press_x = 0;
    int scrollbar_drag_press_y = 0;
    int scrollbar_drag_start = 0;
    // True while the drag is on the horizontal Fixture Sheet bar (the drag delta then comes from X).
    bool scrollbar_drag_horizontal = false;

    // §A3: the Channel Sheet's display switches, read by the renderer so a hidden column cannot keep
    // its heading and a hidden row cannot leave a gap in what the sheet claims to list.
    ChannelDisplay channel_display;
    // §A2: the Fixture Sheet's own switches. Same rule as the channel sheet -- ONE model, read by the
    // renderer, because measured before this ALL 48 Fixture-sheet controls had no handler at all.
    FixtureDisplay fixture_display;
    // §A2/A3 Layer Mask: the DB_FILTER label picked with Select Mask. Empty means no filter chosen;
    // Enable Mask then leaves the sheet unchanged (and says so) instead of failing open or closed.
    std::string mask_filter_name;
    // §A2 Mask (Local): in-memory rule matrix applied by Fixture/Channel sheets when the subject
    // is enabled and a rule (show-if/hide-if) is set; Save/Load remain named refusals.
    LocalMaskRules local_mask;
    // §A2 Mask (Local) "Load from": manual key_wfm_create_mask.html ("Load From: ... allows you to
    // load a set of mask criterions from the mask pool"), key_of_sheet_options_mask_local.html
    // ("The mask is applied when 'Enable Mask' is On. If 'Follow Selected Mask' is also on, then
    // the local mask is not applied, but instead the mask selected in the mask pool is applied").
    // This is the filter the LOCAL rule matrix reads, separate from mask_filter_name (the pool mask
    // used by Enable/Follow Selected Mask): the two are distinct pools of state on the desk.
    std::string local_mask_filter_name;
    bool local_mask_loaded = false;
    //
    // Canonical rows for the currently displayed universe. A missing decoded channel ID stays 0
    // (shown as '-'); new owned-format patches do not require a vendor cue to become visible.
    std::vector<ChannelRow> channel_rows;
    std::vector<std::pair<std::uint16_t, std::uint32_t>> channel_source_ids;
    std::uint16_t channel_rows_universe = 1;
    // Result of the last command, as the window resolved it from the programmer and
    // the console. The panel used to print the programmer's message alone, so an
    // `Assign` that the console had just accepted still showed the programmer's
    // "needs the console" refusal -- a success displayed as a failure.
    const char* response = nullptr;
    bool response_ok = true;
    // The text `response` points at, OWNED HERE.
    //
    // `response` used to be set to `local_text.c_str()` for a std::string on the HANDLER'S STACK. When
    // the handler returned the pointer dangled and the next repaint read freed bytes -- measured as
    // SIGSEGV (-11) when Symbol Output was changed, and as corrupted `shown=` output on other Display
    // controls. Keeping the text in the session makes the pointer's lifetime equal the session's,
    // which is what the field always assumed.
    std::string response_text;
    // The ONE way to set a response. Callers must not assign `response` directly: doing so is exactly
    // what produced the dangling pointer, and a single helper is the only thing that keeps the
    // invariant true as handlers are added.
    void set_response(std::string text, bool ok = true) {
        response_text = std::move(text);
        response = response_text.c_str();
        response_ok = ok;
    }
    // First executor shown in the right column. A real show has 243 sequences; with
    // 12 cells visible, 231 executors existed and could not be reached by mouse at
    // all. Paging is how the console solves the same problem.
    std::size_t executor_page = 0;
    // Which executor is SELECTED, or kNoExecutor. Distinct from the page and from any playhead:
    // selecting says "this is the one I am working on" and starts nothing. The desk draws a
    // selected executor's title green and points cue commands at it, so it has to be state.
    static constexpr int kNoExecutor = -1;
    int selected_executor = kNoExecutor;
    // §F2 names FIVE title colours and each is a different state, so each needs its own field --
    // deriving one from another would paint two different states the same colour:
    //   Black normal / Green selected / Orange fixed / Red Assign Menu open / Dark Red editor open.
    // -1 means "no executor in that state".
    //
    // HONEST SCOPE, measured rather than assumed: `fixed_executor` is READ by the renderer
    // (paints the orange title when exec_idx matches) but NOTHING IN THE PROGRAM SETS IT. §F2 names
    // the colour and does not describe how an executor becomes fixed, so there is no legal gesture
    // to implement: inventing a menu entry would be inventing the original's UI, and a "Fix"
    // command appears nowhere in the spec's command list. The orange state is therefore reachable
    // from CODE ONLY, not from the UI. It is kept because the five-colour rule is real and the
    // renderer half is finished; claiming "fixed executors are shown orange" would be true of the
    // pixel code and false of the program.
    int fixed_executor = kNoExecutor;
    // §B1: the executor editor is a TEMPORARY editor opened by Edit or by the middle of a Mini
    // Executor -- explicitly NOT a row context menu. -1 means closed. Held on the session so the
    // renderer and the hit test read one value, which is the only way the box drawn and the box
    // pressed can be the same box.
    int executor_editor = kNoExecutor;
    // §B3: the Add Fixtures wizard. Adding a fixture opens it, and it carries the seven fields the
    // spec lists. -1 means closed. Like the executor editor these seven names existed only as strings:
    // nothing in the program opened a wizard, so the whole master was unreachable.
    int fixture_wizard = -1;
    // Which wizard field a typed key goes into, or -1 when none is focused. Without it a typed address
    // would go to the command line and the wizard fields could never be filled at all.
    int wizard_field = -1;
    // The wizard's own field values, in WizardField order. Kept as text so a half-typed address cannot
    // become a wrong number behind the operator's back.
    std::array<std::string, gma2port::kWizardFieldCount> wizard_values{};
    // Which executor's Assign Menu is open (red title on the desk), or kNoExecutor.
    int assign_executor = kNoExecutor;
    // Which executor's temporary sequence editor is open (dark red title), or kNoExecutor.
    int editor_executor = kNoExecutor;
    // §A4 Link Mode: which executor the SEQUENCE EXECUTOR SHEET follows.
    //
    //   Selected  -- the executor the user selected (the desk's default)
    //   Not Linked -- one executor chosen explicitly, regardless of selection
    //   Last Go   -- the executor whose Go the user pressed last
    //
    // The sheet used to iterate the WHOLE show's cue list, which §A4 forbids in so many words
    // ("последовательность выбранного исполнителя, а не все cues всего шоу одновременно").
    enum class CueSheetLink { Selected, NotLinked, LastGo };
    CueSheetLink cue_sheet_link = CueSheetLink::Selected;
    // §A4 Hide Timing Countdown / Autoscroll, read by the renderer through cue_cell_visible() so the
    // switch and the picture cannot disagree.
    bool cue_hide_timing = false;
    bool cue_autoscroll = false;
    // §A4 Tools/Title Buttons Link Encoders: manual h_key_of_sheet_options_tools.html ("Executor Sheet:
    // It is a bit hidden as an option for the Executor Sheet. You need to add it as a title button to
    // enable or disable it. It also opens the Executor Toolbar.") and key_exec_what_are.html ("The
    // bottom encoder row gives access to change the: Master, Rate, and Off Time. They are each
    // assigned to one of the four encoders."). When on and the Sequence Executor is the focused
    // window, the encoder bar shows those three fields for the sheet's linked sequence instead of
    // the programmer's attribute encoders.
    bool cue_link_encoders = false;
    // Rate multiplier for the linked sequence's Executor Toolbar. 1.0 = authored speed; written to
    // the console's effect/sequence speed factor so the knob is not a painted number. Off Time is
    // refused by name when turned: the port's FadeTiming has no out-fade field (Console header).
    double cue_rate = 1.0;
    // §A4 Set1-Set5: which COLUMN SET the Sequence Executor Sheet shows. 0 = Set1 (everything). The
    // spec says these switch "наборы отображаемых столбцов" without listing their contents, so the
    // sets beyond Set1 are marked unverified in cue_column_set() rather than presented as confirmed.
    std::size_t cue_column_set = 0;
    // The executor a Not Linked sheet is pinned to, or kNoExecutor.
    int cue_sheet_executor = kNoExecutor;
    // The executor whose Go was pressed most recently, for Link Last Go.
    int last_go_executor = kNoExecutor;

    // ---- the screen views -------------------------------------------------------------
    //
    // The far column's keys are VIEW SWITCHES, not device commands. The spec is explicit that
    // Masters, Extern 1/2, Screen 2/3/4 and Command Overlay must not be fed to the command parser;
    // before this they were text keys, so `Masters` typed itself into the command line and the
    // parser answered "unknown command: Masters" -- a screen button that was really a typo machine.
    //
    // Each view has its OWN workspace state, so switching away and back does not reset what the
    // operator had arranged. `Screen 2/3/4` are separate views in this single-window port, which is
    // the SingleScreen behaviour the spec allows for a one-window native build.
    enum class ScreenView { Command, Masters, Extern1, Extern2, Screen2, Screen3, Screen4, Overlay };
    ScreenView screen_view = ScreenView::Command;
    // Which view to return to when the Command Overlay closes. The overlay is a temporary look at
    // the command section, so closing it must go back where the user was, not to Command.
    ScreenView return_view = ScreenView::Command;
    // Executor BANK: which fifteen executors the grids show (1-15/101-115 or 16-30/116-130).
    // NOT the page: the page moves the whole show forward, the bank chooses which slice of it is
    // visible. Mixing the two would make the second bank look like page 2.
    bool executor_bank_two = false;
    // Statement of the fader/button page link, as the desk implements it. When true, changing one
    // page changes both; when false they move independently (Fd Pg / Bt Pg).
    bool link_fader_button_page = true;
    std::size_t fader_page = 0;
    std::size_t button_page = 0;
    [[nodiscard]] std::size_t page_slot(bool fader, std::size_t local) const {
        return playback_slot(fader ? fader_page : button_page, executor_bank_two, local);
    }
    [[nodiscard]] int playback_page(PlaybackWindowKind kind) const {
        const bool fader = kind != PlaybackWindowKind::ActionButtons;
        return playback_effective_page(kind, playback_settings.at(static_cast<std::size_t>(kind)),
                                       fader, static_cast<int>((fader ? fader_page : button_page) + 1));
    }
    [[nodiscard]] std::size_t playback_slot_at(PlaybackWindowKind kind, std::size_t local) const {
        const auto page=static_cast<std::size_t>(std::max(1, playback_page(kind))-1);
        if(executors&&executors->addressing()!=ExecutorAddressing::Legacy) {
            // Native Buttons do not prove any fader or 101..130 assignment.
            const int number=(kind==PlaybackWindowKind::ActionButtons?101:1)+
                (executor_bank_two?15:0)+static_cast<int>(local);
            return executors->display_slot(page,number).value_or(ExecutorBank::kInvalidSlot);
        }
        return playback_slot(page,executor_bank_two,local);
    }
    // Cells per executor page: two columns, and rows that fit are derived from the
    // column height. Declared here so the window and the renderer agree.
    static constexpr std::size_t kExecutorColumns = 2;
    // Which function key is currently held down, or kNoFunctionKey. Used to invert the
    // key while pressed, the way a backlit hard key lights on the desk: an operator needs
    // to see the press register before the response line changes.
    static constexpr std::size_t kNoFunctionKey = static_cast<std::size_t>(-1);
    std::size_t pressed_function_key = kNoFunctionKey;
    // Which keypad key is held down, or kNoFunctionKey. Same reason as the function keys:
    // the press has to register visibly before the digit reaches the command line.
    std::size_t pressed_numpad_key = kNoFunctionKey;
    // Which function-key layer is active. False is the primary layer; the SHIFT key
    // toggles it. Both layers occupy the same rects, so the strip does not move under the
    // cursor when the layer changes -- a key that jumps is a mis-click waiting to happen.
    bool shift_layer = false;
    // Which view the viewport shows. The console is not one screen: Setup, Patch and the cue
    // view are separate pages an operator switches between, and until now this port drew one
    // fixed layout with every panel at once. That is why Setup could not be reached as a
    // window: the DMX grid lived in a strip that also had to hold the cue browser.
    //
    // An enum rather than a set of booleans, so two views can never both be "on" and fight
    // over the same pixels.
    enum class View { Cues, Setup };
    View view = View::Cues;
    // Which Setup PAGE is shown. The real console's Setup is a window of tabs, and a single
    // scroll-free page was the reason Setup could only hold one idea at a time. A separate enum
    // from View because Setup is still one view: switching tabs must not change what the left
    // column or the command line are doing.
    enum class SetupTab { Patch, Types, Network, Live, Schedule };
    SetupTab setup_tab = SetupTab::Patch;
    // §A7: which item of the Setup header bar is selected, or -1. The bar is state because the
    // renderer paints the selected item and the click handler sets it; two separate notions would let
    // a button look selected while a different one was active.
    int setup_bar_item = -1;
    // §B2: which fixture the Edit Fixture pop-up is open for, or -1. A separate field rather than
    // reusing `edit_row` because that one belongs to a SHEET CELL: an Edit Fixture pop-up is not a
    // cell editor, and sharing the row would make closing one close the other.
    int edit_fixture = -1;
    // §A6: the Patch interface's Layers column and its bottom bar. This port cannot decode named
    // layers from the show file, so the model starts as ONE layer holding the real patch table -- the
    // honest reading of a flat patch -- and Add Layer / Cut / Copy / Paste change it from there.
    gma2port::PatchLayers patch_layers;
    // Which of the two bottom-bar tables is active: true when the Layers table is the target, false
    // when the Fixtures table is. §A6 says the bottom buttons depend on which one is active.
    bool patch_layers_active = true;
    // §B3: Full (Patch & Fixture Schedule) or Live (Patch only). Live refuses every structural
    // operation, so the mode must be read by the renderer AND the click handler -- one value, so a button
    // drawn and a button pressable cannot disagree.
    gma2port::PatchMode patch_mode = gma2port::PatchMode::Full;
    // §A6: the FIXTURES table's own clipboard. Separate from PatchLayers::clipboard because one holds
    // fixture numbers and the other holds a layer's members; sharing one would let a Cut on Layers
    // paste into Fixtures.
    gma2port::PatchFixtureClipboard patch_fixture_clipboard;

    // ---- The screen is a grid of windows ---------------------------------------------
    //
    // grandMA2 onPC does not have one fixed layout. It shows a SCREEN divided into window
    // cells, each with its own title bar and its own contents, and the operator changes what a
    // cell shows (Setup > Screen Config). Measured on a real 676x400 capture of the running onPC
    // (raw file removed with the superseded Wine route): a title strip across the top, an inset screen
    // below it, and window frames at x=405..430, 512..538, 539..564, 641..675 -- cells with
    // borders, not one panel.
    //
    // This replaced a single page. The single page was the reason the port could not look like
    // the console no matter how many panels were added: a console user reads a screen as a set
    // of windows, and moving between them is the primary navigation.
    //
    // `Empty` is a real choice, not a placeholder: a cell can be blank, exactly as a window can
    // be closed on the desk. The original's 3D window is one of these cells and is NOT special
    // here -- any cell can show any type, which is how the slot where the 3D renderer would sit
    // ends up holding something useful instead.
    enum class WindowType {
        Empty,
        FixtureSheet, // fixture numbers with their live attribute values
        ChannelSheet, // DMX channel numbers with levels, the programmer's own view
        CueSheet,     // the show's cue list
        Playback,     // executors: fader and buttons
        Setup,        // the tabbed Setup page (patch table, types, network, live)
        Patch,        // the patch table alone, full cell
        Dmx,          // the DMX monitor grid
        Network,      // protocol, universe, frames, nodes
        // A8: three SEPARATE playback windows. Not one "Playback" with a size, because they differ
        // in what a cell does: the Action Buttons have Direct Action, the fader windows have faders.
        PlaybackBig,
        PlaybackSmall,
        ActionButtons,
        // A POOL as a window. The live layout had no pool surface at all: Ui::render drew pools but is
        // only reached from offscreen.cpp, so wiring clicks to Ui's pool rectangles put a handler on
        // a box nobody painted -- over encoder 0. Making the pool a window type means the renderer
        // and the click handler both go through window_body_rect, so they cannot disagree.
        Pool,
        // FIX-15: a real Stage View. This is not a decoration: the geometry comes from class-57
        // records in the show itself (payload +96/+100/+104 are x/y/z in metres), measured on
        // theatre_demo_show as 24 items with names like "Relaxing M 1" at (1.210, 4.127, 0.000).
        // An earlier pass refused this window claiming those coordinates did not exist; they do.
        StageView,
        CommandFeedback,
        UnsupportedImported, // preserves an unreadable imported widget's frame; never emulates its function
        ViewPool,
        SequenceContent,
        SequenceTracking,
        Info,
        Clock,
        RunningPlaybacks,
        RunningEffects,
        SequenceInfo,
        LayoutPool,
        LayoutView,
        ColorPicker,
        CommandSection,
        CommandWingBar,
        EncoderBar,
        DeskStatus,
        SystemMonitor,
        MessageCenter,
        Performance,
        PagesExec, Universes, Smart, Help, CameraPool, FormPool,
        FilterPool, MaskPool, WorldPool, MatricksPool, CommandFilter,
        TimecodePool, TimecodeSlots, TimecodeView,
        Rdm, NetworkDimmer, SoundInput, PluginPool, Agenda, CitpViewer,
        PixelMapper, Masters, ImagePool, ChannelPages,
    };
    // An internal 16×8 original grid can hold at most 128 nonoverlapping
    // one-cell widgets. Do not lose a valid imported view merely because the
    // old independent app displayed a six-cell convenience arrangement.
    static constexpr std::size_t kWindowCells = 16*8;
    static constexpr std::size_t kLegacyWindowCells = 6;
    // Measured on 3.9.63.11: a clean profile has no user windows on ANY screen.
    // Window creation/recall/import, never startup, supplies sheets and pools.
    std::array<WindowType, kWindowCells> windows{};
    // §E: "Каждый экран должен иметь независимое состояние рабочей области. Не сбрасывай содержимое
    // экрана при переключении." One shared `windows` array was exactly that reset in disguise: switch
    // to Extern 1, arrange it, switch away, and Extern 1 held the arrangement of whoever was last
    // edited. Each screen view now keeps its OWN cell contents and focus, so coming back shows what
    // was left there.
    static constexpr std::size_t kScreenViewCount = 8;
    std::array<std::array<WindowType, kWindowCells>, kScreenViewCount> view_windows{};
    std::array<std::size_t, kScreenViewCount> view_focus{};
    // True once view_windows has been seeded from the default `windows` above. A flag rather than a
    // constructor, because SessionState is aggregate-initialised in the app and in tests.
    bool view_windows_ready = false;
    bool basic_window_menu_open = false;
    ObjectKind default_keyword=ObjectKind::Channel;
    struct FeedbackEntry { std::string command, result; bool ok=true; };
    std::vector<FeedbackEntry> feedback;
    SystemDiagnostics* diagnostics=nullptr; // single app runtime, never copied with a View
    void record_feedback(std::string command,std::string result,bool ok) {
        if(diagnostics)diagnostics->record_feedback(command,result,ok);
        if(feedback.size()>=256)feedback.erase(feedback.begin());
        feedback.push_back({std::move(command),std::move(result),ok});
    }
    // Official numbered screen keys mapped independently of Masters/Overlay.
    int public_screen_number() const {
        switch(screen_view) {
        case ScreenView::Command:return 1;case ScreenView::Screen2:return 2;
        case ScreenView::Screen3:return 3;case ScreenView::Screen4:return 4;
        case ScreenView::Extern1:return 5;case ScreenView::Extern2:return 6;
        default:return 0;
        }
    }
    static ScreenView view_for_public_screen(int n) {
        switch(n){case 2:return ScreenView::Screen2;case 3:return ScreenView::Screen3;
        case 4:return ScreenView::Screen4;case 5:return ScreenView::Extern1;
        case 6:return ScreenView::Extern2;default:return ScreenView::Command;}
    }
    using UserViews=ViewStore<WindowType,PoolKind,kWindowCells,6>;
    UserViews user_views;
    int active_view_page=1; // chosen native profile's page; factory is page 1
    unsigned open_numbered_mask=1u<<1; // actual mapped physical X11 screen windows
    // A physical bank presentation is local to each of the six X11 host
    // clients and never destroys the host's working arrangement.
    std::array<int,7> external_banks{};
    [[nodiscard]] int external_playback_bank() const {const int n=public_screen_number();return n>=1&&n<=6?external_banks[static_cast<std::size_t>(n)]:0;}
    int store_view_slot=0,store_view_screen=0,rename_view_id=0;
    bool store_view_dialog=false,store_view_replace=false,store_name_selected=false;
    std::optional<ViewThumbnail> pending_view_thumbnail;
    bool fixture_wizard_open=false,fixture_wizard_replace=false;
    int fixture_wizard_focus=-1;
    std::array<std::string,7> fixture_wizard_fields{};
    std::string fixture_wizard_notice;
    bool color_picker_open=false;
    bool color_picker_fader=false;
    PickerFaderSpace color_picker_space=PickerFaderSpace::Hsb;
    int color_picker_drag=-1;
    ColorPickerSelection color_picker_targets;
    ColorPickerHsb color_picker_hsb{0,0,1};
    std::string color_picker_notice;
    bool attribute_calculator_open=false;
    NamedAttributeCalculator attribute_calculator;
    std::string attribute_calculator_input,attribute_calculator_notice;
    int attribute_calculator_scroll=0;

    std::string store_view_name,store_view_notice;
    std::array<bool,6> store_view_screens{};

    BasicWindowTab basic_window_tab = BasicWindowTab::Sheets;
    std::string basic_window_notice;
    // Command Overlay is a separate floating presentation owned by the
    // physical client, never a new workspace or independent programmer.
    bool command_wing_open=false;
    CommandOverlayPlacement command_overlay_placement{};
    bool has_workspace() const {
        return screen_view != ScreenView::Masters && screen_view != ScreenView::Overlay && external_playback_bank()==0;
    }
    // Which cell has focus. The console draws the focused window's title in the accent colour and
    // its border brighter; without a focus an operator cannot tell which window a command acts
    // on. kNoWindow when nothing is focused.
    static constexpr std::size_t kNoWindow = static_cast<std::size_t>(-1);
    std::size_t focus_window = kNoWindow;

    // ---- the console surface's own state -----------------------------------------------
    //
    // These belong to the desk, not to the show: which attribute group is being worked, which value
    // layer is being written, how precise the encoders are, and the three latches the desk lights.
    // They live here rather than in the drawing code because a click on a tab and the pixels of
    // that tab have to read one value, or the port has a tab that looks active and is not.
    std::size_t active_attribute_tab = 0;
    std::size_t active_value_layer = 0;
    // §A2 Layer Control: On shows the attribute/layer strip under the tabs; Off hides that row
    // (the desk's own measured On->Off removing the lower row). Set from Sheet Options Tools.
    // The Sheet Options Tools row "Layer Control" has persisted value 0; the first click must turn
    // it ON. Leaving this true made the first click a no-op while the bar was already visible.
    bool layer_control = false;
    // §A2/A3 Tools: the three bottom bars of Fixture/Channel sheets. Preset Control shows the
    // show's preset types (selecting one switches the active attribute group / encoder toolbar);
    // Mask Control shows the show's DB_FILTER masks (selecting one sets mask_filter_name, the same
    // value Select Mask uses); Multi Control replaces both plus Layer Control with one bar with
    // three expanding buttons (manual key_of_sheet_options_tools.html). While Multi Control is On
    // the three separate bars are hidden.
    bool preset_control = false;
    bool mask_control = false;
    bool multi_control = false;
    // Multi Control expanding section: 0 Layer, 1 Preset, 2 Mask.
    int multi_control_section = 0;
    // Index into ShowSummary::preset_type_names of the preset type chosen in the Preset Control bar.
    int active_preset_type = 0;
    // Encoder precision: 0 Normal, 1 Fine, 2 Ultra. Multiplies the step a turn applies, so a
    // precision switch that changes the drawn word but not the step would be a lie.
    int encoder_precision = 0;
    bool blind = false;
    bool freeze = false;
    bool highlight_on = false;
    // Console::preview_edit(): the Prvw key lights only when the Preview editor is active. Kept
    // separate from `freeze`, which is a different desk function.
    bool preview_on = false;
    // Level the grand master fader holds, 0..100. The desk's panic control, and the same value
    // `Black` drives, so the key and the fader cannot disagree.
    int grand_master = 100;
    // Which console key is held, or kNoConsoleKey, for the press highlight.
    static constexpr std::size_t kNoConsoleKey = static_cast<std::size_t>(-1);
    std::size_t pressed_console_key = kNoConsoleKey;
    // Set when the recent change came from the new console layout, so the window can tell an old
    // strip click from a hardware key without guessing from coordinates.
    bool layout_console = true;

    // ---- per-window Sheet Options -------------------------------------------------------
    //
    // The spec forbids a universal context menu: the yellow ball on a window's title opens THAT
    // window's settings, and each instance may hold its own values. So this is per CELL, not per
    // type: two Fixture Sheets can be configured differently, which one shared settings object
    // could not express.
    std::array<SheetOptionsState, kWindowCells> sheet_options{};
    // Which cell's Sheet Options dialog is open, or kNoWindow. Opening it must NOT be confused
    // with focusing the window or with changing its type -- the spec says these are three
    // different actions.
    std::size_t sheet_options_window = kNoWindow;
    // §A2 Display Columns is a numeric input field, not a checkbox. Tapping it opens this small
    // editor over the dialog: digits edit the buffer, Enter commits through set_value and
    // apply_sheet_number, Backspace deletes, Escape cancels the edit and keeps the dialog.
    // `sheet_option_edit_control` is the control index within the active tab; -1 when none.
    int sheet_option_edit_tab = -1;
    int sheet_option_edit_control = -1;
    std::string sheet_option_edit_buffer;
    bool sheet_option_edit_fresh = false;

    // ---- Stage View top bar ------------------------------------------------------------
    //
    // Geometry is a read-only stage plan; Zoom to Fit is its only verified action. Follow,
    // Link Selected, Select and Setup refuse by name until fixture-to-scene identity is decoded.
    bool stage_zoom_to_fit = true;
    StagePreviewState stage_preview;
    std::array<StageScreenSettings,kScreenViewCount> screen_stage_settings{};
    [[nodiscard]] StageScreenSettings stage_settings() const {
        return {stage_preview.enabled,stage_preview.pan,stage_preview.scenery_visible,
                stage_zoom_to_fit,stage_preview.camera};
    }
    void set_stage_settings(const StageScreenSettings& value) {
        stage_preview.enabled=value.enabled&&stage_preview_output_safe(protocol);
        stage_preview.pan=value.pan;
        stage_preview.scenery_visible=value.scenery_visible;
        stage_zoom_to_fit=value.zoom_to_fit;
        stage_preview.camera=value.camera;
    }

    // ---- a command dialog open over the workspace -------------------------------------
    //
    // Section C's dialogs are real panels, not just parser side effects. One at a time, like the
    // desk: opening Assign closes an open Update. `dialog_window` is the cell it covers, so the
    // panel is laid out over the window the command came from rather than floating at a fixed spot.
    DialogKind dialog = DialogKind::Closed;
    UpdateOptions update_options;
    StoreOptions store_options;
    int dialog_selected_row = 0;
    std::size_t dialog_window = kNoWindow;
    // §C2: which assignable TYPE the Assign dialog is showing. The spec says choosing a type opens
    // the list of objects that really exist, so the object list must FOLLOW this choice. It was
    // hard-wired to Sequence, which made the other six type rows select nothing.
    AssignType assign_type = AssignType::Sequence;

    // ---- an open CELL EDITOR (§B1) ------------------------------------------------------
    //
    // Editing a particular cell opens the editor its TYPE calls for. -1 means none. The column and
    // row are stored so the editor can show the current value and write back to the right place,
    // and so the drawn editor and the applied change cannot refer to different cells.
    int edit_row = -1;
    int edit_column = -1;
    std::size_t edit_window = kNoWindow;
    std::string edit_buffer;
    // True until the first keystroke: the editor opens with the CURRENT value shown and selected, so
    // typing replaces it. Appending to the old value by default is the classic "why is my new name
    // H/L + PresetNEW" bug.
    bool edit_fresh = false;
    // §B: a plain click on a cell SELECTS it; the editor opens on right-click (or Edit+click). These
    // record the selected cell so the renderer can highlight it and a right-click opens the cell the
    // user actually sees selected.
    int sel_row = -1;
    int sel_column = -1;
    std::size_t sel_window = kNoWindow;
    // The highlighted row inside a Pool window. Separate from sel_row because the Cue Sheet and a pool
    // are different windows with different row numbering; sharing one field would light a cue row when
    // a pool row was clicked.
    // Per-window pool scroll and selection: two Pool windows showing two pools must not scroll or
    // highlight together (audit R3 §4.4 "общий scroll/выбор"). These arrays are the live state; the
    // accessors below are the one way renderer, click handler and tests read it.
    std::array<int, kWindowCells> window_pool_scroll{};
    std::array<int, kWindowCells> window_pool_selected=[](){std::array<int,kWindowCells> a{};a.fill(-1);return a;}();
    // §A1: "Правая кнопка мыши используется, в частности, для редактирования отдельных элементов и
    // ячеек." The Cue Sheet's right-click already opened a cell editor; the POOL did not distinguish
    // buttons at all, so right-clicking a preset applied it exactly like a left click and there was no
    // way to edit an element's label at all. These two fields make the element editor real: the
    // absolute pool index being relabelled, or -1.
    int pool_edit_row = -1;
    int pool_options_type=-1;
    bool preset_scope_open=false;
    PresetScope pending_preset_scope=PresetScope::Legacy;
    std::array<std::uint32_t,10> preset_frame_colors{};
    std::string pool_edit_buffer;
    // The Preset pool's right-click editor addresses a preset by its typed key (type.slot), not by
    // the flat row index. Enter used to call label_group(row + 1) for EVERY pool kind, so naming a
    // preset renamed a group instead (audit R2 §P1 "Edit Preset"). -1 = Group row.
    int pool_edit_preset_key = -1;
    // How many pool rows to skip. This show has 31 presets and the window shows 15 rows, so without
    // scrolling the FIXTURE rows below the fold cannot be reached at all -- a pool you can see the top
    // of and nothing else. Scrolling is a real requirement, not a nicety.
    // (pool scrolling moved to window_pool_scroll above)
    // The Fixture Sheet's first visible row. Separate from pool_scroll because the sheet and the pool
    // scroll independently -- one shared offset made a wheel over the pool move the sheet and vice versa.
    // Measured before adding it: render_window was always handed a literal 0, so the sheet could not
    // scroll at all, and a click below the fold used the VISIBLE row as the absolute index.
    int fixture_scroll = 0;
    // The Channel Sheet's first visible row for the vertical ScrollBar (same | scroll model as
    // fixture_scroll). The wheel over the Channel Sheet moves it when the scrollbar is enabled.
    int channel_scroll = 0;
    // The Sequence Executor Sheet's first visible row for Tools ScrollBar vertical (manual lists
    // Executor Sheets). Same offset model; Autoscroll overrides the first row while active.
    int cue_scroll = 0;
    // §B4: the click that supplied the SOURCE of a Copy/Move from a pool. A pool copy is two clicks --
    // source then target -- and the second click needs to know what the first one picked. -1 means no
    // copy/move is in progress. The KIND is stored too, because a source picked in the Group pool must
    // not be used to overwrite a preset cell.
    std::string pool_copy_source_number; // actual object address, not an unstable visible row index
    PoolKind pool_copy_kind = PoolKind::Preset;
    bool pool_copy_is_move = false;
    // §B4: WHICH pool a Pool window shows. The spec gives each object kind its own semantics and says
    // outright "Не реализовывай все пулы как одинаковый набор кнопок Go". One combined
    // presets+fixtures list could not express that: a group cell selects fixtures, a macro cell RUNS,
    // a sequence cell has Go. The kind is state so the renderer and the click handler cannot disagree
    // about what a row means.
    PoolKind pool_kind = PoolKind::Preset;
    // §B4/#23: WHICH pool EACH Pool WINDOW shows. One session-wide kind made `Window 1 Group`
    // followed by `Window 2 Macro` paint the SAME macro list in both windows (diff = 0). The
    // per-cell kind is what the renderer and the click handler both read; `pool_kind` above stays
    // as the fallback for a render call with no cell context (tests, legacy path) and is kept in
    // sync with the window the operator last configured.
    std::array<PoolKind,kWindowCells> window_pool_kind=[](){std::array<PoolKind,kWindowCells>a{};a.fill(PoolKind::Preset);return a;}();
    std::array<PoolGridShape,kWindowCells> window_pool_grids{};
    std::array<std::array<PoolGridShape,kWindowCells>,kScreenViewCount> screen_pool_grids{};
    [[nodiscard]] PoolGridShape pool_grid_for(std::size_t cell)const{return cell<kWindowCells?window_pool_grids[cell]:PoolGridShape{};}
    // The pool kind a window cell shows: per-cell when the cell is known, the session fallback
    // otherwise. One function so renderer, click handler and tests cannot disagree.
    std::array<std::array<PoolKind,kWindowCells>,kScreenViewCount> screen_pool_kinds{};
    std::array<std::array<SheetOptionsState,kWindowCells>,kScreenViewCount> screen_sheet_options{};
    WindowAuxStates<std::uint32_t,kWindowCells> window_native_types{};
    WindowAuxStates<WindowAuxStates<std::uint32_t,kWindowCells>,kScreenViewCount> screen_native_types{};
    using NativeWindowData=std::optional<std::array<std::uint32_t,4>>;
    WindowAuxStates<NativeWindowData,kWindowCells> window_native_data{};
    WindowAuxStates<WindowAuxStates<NativeWindowData,kWindowCells>,kScreenViewCount> screen_native_data{};
    WindowAuxStates<std::uint8_t,kWindowCells> window_native_data_verified{};
    WindowAuxStates<WindowAuxStates<std::uint8_t,kWindowCells>,kScreenViewCount> screen_native_data_verified{};
    WindowAuxStates<NativeCellGeometry,kWindowCells> window_native_geometry{};
    WindowAuxStates<WindowAuxStates<NativeCellGeometry,kWindowCells>,kScreenViewCount> screen_native_geometry{};
    WindowAuxStates<SequenceSheetState,kWindowCells> sequence_windows{};
    WindowAuxStates<WindowAuxStates<SequenceSheetState,kWindowCells>,kScreenViewCount> screen_sequence_windows{};
    WindowAuxStates<InfoWindowState,kWindowCells> info_windows{};
    WindowAuxStates<WindowAuxStates<InfoWindowState,kWindowCells>,kScreenViewCount> screen_info_windows{};
    WindowAuxStates<MonitorWindowState,kWindowCells> monitor_windows{};
    WindowAuxStates<WindowAuxStates<MonitorWindowState,kWindowCells>,kScreenViewCount> screen_monitor_windows{};
    WindowAuxStates<LayoutPoolState,kWindowCells> layout_pools{};
    WindowAuxStates<WindowAuxStates<LayoutPoolState,kWindowCells>,kScreenViewCount> screen_layout_pools{};
    WindowAuxStates<LayoutViewState,kWindowCells> layout_windows{};
    WindowAuxStates<WindowAuxStates<LayoutViewState,kWindowCells>,kScreenViewCount> screen_layout_windows{};
    WindowAuxStates<ColorWindowState,kWindowCells> color_windows{};
    WindowAuxStates<WindowAuxStates<ColorWindowState,kWindowCells>,kScreenViewCount> screen_color_windows{};
    WindowAuxStates<SystemWindowState,kWindowCells> system_windows{};
    WindowAuxStates<WindowAuxStates<SystemWindowState,kWindowCells>,kScreenViewCount> screen_system_windows{};
    WindowAuxStates<Stage5WindowState,kWindowCells> stage5_windows{};
    WindowAuxStates<WindowAuxStates<Stage5WindowState,kWindowCells>,kScreenViewCount> screen_stage5_windows{};
    WindowAuxStates<Stage6WindowState,kWindowCells> stage6_windows{};
    WindowAuxStates<WindowAuxStates<Stage6WindowState,kWindowCells>,kScreenViewCount> screen_stage6_windows{};
    void reset_window_aux(std::size_t cell){if(cell>=kWindowCells)return;window_native_types[cell]=0;window_native_data[cell].reset();window_native_data_verified[cell]=0;window_native_geometry[cell]={};sequence_windows[cell]={};info_windows[cell]={};monitor_windows[cell]={};layout_pools[cell]={};layout_windows[cell]={};color_windows[cell]={};system_windows[cell]={};stage5_windows[cell]={};stage6_windows[cell]={};}
    [[nodiscard]] WindowPersistentOptions window_options(std::size_t cell)const{
        if(cell>=kWindowCells)return {};
        return {window_native_types[cell],sequence_windows[cell].settings,info_windows[cell].link,info_windows[cell].manual_target,window_native_geometry[cell],monitor_windows[cell].settings,layout_windows[cell].settings,color_windows[cell].settings,system_windows[cell].settings,window_native_data[cell],window_native_data_verified[cell]!=0,stage5_windows[cell].persistent(),stage6_windows[cell].persistent()};
    }
    void restore_window_options(std::size_t cell,const WindowPersistentOptions& o){if(cell>=kWindowCells)return;
        reset_window_aux(cell);window_native_types[cell]=o.native_type;window_native_geometry[cell]=o.native_geometry;sequence_windows[cell].settings=o.sequence;info_windows[cell].link=o.info_link;info_windows[cell].manual_target=o.info_target;monitor_windows[cell].settings=o.monitor;layout_windows[cell].settings=o.layout;color_windows[cell].settings=o.color;system_windows[cell].settings=o.system;window_native_data[cell]=o.native_data;window_native_data_verified[cell]=o.native_data_semantics_verified?1:0;stage5_windows[cell].restore(o.stage5);stage6_windows[cell].restore(o.stage6);if(pixel_mapper_store)stage6_windows[cell].resolve_authored_pixel_references(*pixel_mapper_store);
    }

    [[nodiscard]] PoolKind pool_variant_for(std::size_t cell) const {
        return cell < kWindowCells ? window_pool_kind[cell] : pool_kind;
    }
    [[nodiscard]] PoolKind pool_kind_for(std::size_t cell) const {
        return base_pool_kind(pool_variant_for(cell));
    }
    [[nodiscard]] int pool_scroll_for(std::size_t cell) const {
        return cell < kWindowCells ? window_pool_scroll[cell] : 0;
    }
    [[nodiscard]] int pool_selected_for(std::size_t cell) const {
        return cell < kWindowCells ? window_pool_selected[cell] : -1;
    }

    // ---- window move/resize drag (§A2) --------------------------------------------------
    //
    // The frames themselves live in a WindowLayout inside the window's own main(), because they are
    // per-run geometry rather than show state. What the SESSION carries is the gesture: which window
    // is being dragged, in which mode, and where the press landed. Keeping it here means the press,
    // the motion and the release all agree about what is moving.
    int drag_window = -1;
    DragMode drag_mode = DragMode::Idle;
    int drag_press_x = 0;
    int drag_press_y = 0;

    // Fixture catalog selection belongs to this UI, not the show's patch. The
    // canonical profile ID is passed to the existing validated Patch command.
    int setup_type_target_fixture = -1; // -1 browse, 0 add, >0 change type
    int setup_type_scroll = 0;
    bool setup_type_diagnostics = false;
    bool setup_type_filter_edit = false;
    std::string setup_type_query;
    std::string setup_type_detail_id; // canonical ID, not a registry pointer
    int setup_type_detail_scroll = 0;
    std::vector<std::string> fixture_library_diagnostics;
};

// §E: switching a screen view must PRESERVE what was arranged on the other screens.
//
// "Каждый экран должен иметь независимое состояние рабочей области. Не сбрасывай содержимое экрана
// при переключении." One shared `windows` array was that reset in disguise. Declared here rather than
// in workspace.hpp because ScreenView is a nested type of SessionState, and a forward declaration
// cannot name it.
void switch_screen_view(SessionState& session, SessionState::ScreenView to);

// Layout of the console window, measured from a real onPC capture:
// title bar, left pool, right pool, viewport area, command line, status bar.
class Ui {
public:
    explicit Ui(Theme t = {}) : t_(t) {}
    // The theme, so a second presentation (the console layout in main.cpp) draws the same colours
    // instead of keeping its own copy that drifts.
    [[nodiscard]] const Theme& theme() const { return t_; }
    void set_expanded_workspace(bool b) { t_.expanded_workspace=b; }
    void set_workspace_screen(int n) { t_.set_workspace_screen(n); }
    void set_extern_playback_bank(int bank){t_.set_executor_bank(bank);}
    void set_open_numbered_mask(unsigned mask){t_.open_numbered_mask=mask;}
    void set_attribute_context(bool on) { t_.attribute_context=on; }
    void set_command_wing_open(bool b) { t_.command_wing_open=b; }
    void set_command_overlay_placement(CommandOverlayPlacement p){t_.command_overlay_placement=p;}

    // Sets which view the geometry describes. The window calls this before both rendering and
    // hit-testing, so a click always lands on the pixels that were drawn for that view. Default
    // is the cue view, so existing callers and screenshots are unaffected.
    void set_view(SessionState::View v) { view_ = v; }
    [[nodiscard]] SessionState::View view() const { return view_; }

    // Renders the whole window into the surface. Must be called with the same
    // width/height as the window so hit-testing below stays in sync.
    void render(Surface& s, const ShowSummary& show, const Browser& browser,
                const SessionState& session) const;

    // Number of cue-browser rows the viewport can show at this window size.
    // The window code uses it both for the drawing and for Page Up / Page Down,
    // so the two can never disagree about the page height.
    [[nodiscard]] int browser_rows(int width, int height) const;

    // Hit-testing for the few clickable regions this port implements.
    struct Rect {
        int x = 0, y = 0, w = 0, h = 0;
        bool contains(int px, int py) const {
            return px >= x && py >= y && px < x + w && py < y + h;
        }
        // An empty rectangle is one that was never drawn. Same rule as surface.hpp's Rect, so a
        // caller that tests .empty() gets the same answer from either type instead of "a negative
        // width is drawable" on one of them.
        [[nodiscard]] bool empty() const { return w <= 0 || h <= 0; }
    };
    Rect command_line(int width, int height) const;

    // The PRESETS pool block on screen, or an empty rect when the show has no presets (the pool is
    // not drawn at all then). Public because a click on a preset cell must resolve the same cell the
    // renderer drew -- a second copy of those numbers is how the wrong preset gets recalled.
    [[nodiscard]] Rect presets_pool_rect(int width, int height, const ShowSummary& show) const;
    // The FIXTURES pool block, same rules. Its x depends on whether PRESETS is present, and both
    // functions mirror render()'s own branch, so a click cannot land on a block nobody drew.
    [[nodiscard]] Rect fixtures_pool_rect(int width, int height, const ShowSummary& show) const;

    // ---- The screen of windows -----------------------------------------------------
    //
    // The area the console fills with window cells: everything inside the title bar and above
    // the keypad/command/status strips. Public because the tests assert that no cell reaches into
    // a strip, and because the hit test and the renderer must read one number.
    [[nodiscard]] Rect screen_rect(int width, int height) const;
    // Where cell `index` sits. Returns an empty rect past the end, so a caller cannot address a
    // cell that was never drawn. This is the ONLY definition of the grid: the renderer, the
    // title hit test and the body hit test all call it, because a grid computed twice is how a
    // click lands on a window that is not there.
    [[nodiscard]] Rect window_cell_rect(int width, int height, std::size_t index) const;
    // The title strip of a cell. Clicking it focuses the cell, which is what the console does:
    // the title bar is the handle you grab a window by.
    [[nodiscard]] Rect window_title_rect(int width, int height, std::size_t index) const;
    // Which cell's title (or body) is at this point, or kNoWindow. Used for focus.
    [[nodiscard]] std::size_t window_at(int width, int height, int px, int py) const;
    // The console's screen-config menu, drawn as a list over the focused cell: the window types a
    // cell can be set to. Without a list the only way to change a window is to remember a
    // command, which is not how the desk works.
    [[nodiscard]] static std::size_t window_type_count();
    [[nodiscard]] static const char* window_type_name(std::size_t index);
    [[nodiscard]] static bool window_type_from_name(const std::string& name,
                                                    SessionState::WindowType& out);
    // Non-null when `name` is a window type that EXISTS on the desk but that this port cannot
    // draw, carrying the measured reason. "unknown type" would claim the operator typed
    // something that is not there, which is a different and untrue statement.
    [[nodiscard]] static const char* window_type_refusal(const std::string& name);
    // Row rect of the type menu, so a click and the painted row cannot disagree.


    // Function-key strip: the hard keys a grandMA operator presses instead of typing
    // (Clear, Store, Go, Off, Delete, Copy, Move, Update, Full, Highlight). Typing
    // "Clear" for the most common action on a desk is the difference between a port
    // and a console.
    //
    // The rect is shared by the renderer and the mouse handler so a click can never
    // land on a key that was not drawn.
    [[nodiscard]] Rect function_key_rect(int width, int height, std::size_t index) const;
    // Command a function key sends, e.g. "Clear". Null when the index is out of range,
    // so a caller cannot invent a key that does not exist. `shift` selects the second
    // layer; both layers have the same length and the same SHIFT cell.
    [[nodiscard]] static const char* function_key_command(std::size_t index, bool shift);
    // Label drawn on a key. Separate from the command because SHIFT has a label and no
    // command, and abbreviating a drawn label (HIGH for Highlight) is what keeps the text
    // inside the key.
    [[nodiscard]] static const char* function_key_label(std::size_t index, bool shift);
    // True for the SHIFT cell itself. The window needs it to toggle instead of sending.
    [[nodiscard]] static bool function_key_is_shift(std::size_t index);
    // True when the key is a PREFIX that names an object next (Delete, Copy, Move, Store,
    // Update). Pressing one sends nothing on its own: the word goes to the cursor and the
    // user finishes the command, exactly as on a desk.
    [[nodiscard]] static bool function_key_needs_object(std::size_t index, bool shift);
    [[nodiscard]] static std::size_t function_key_count();
    // Lowest y a panel may use: everything below the command row is reserved for the
    // keypad, the hard keys and the status bar. Public because the tests assert that no
    // panel reaches into the strips, and a private number would go unmeasured.
    [[nodiscard]] int content_bottom(int height) const;
    void function_keys(Surface& s, int width, int height, const SessionState& session) const;

    // Numeric keypad. On a desk this is the primary input, not an accessory: a level is
    // pressed, not typed. The rects are shared with the mouse handler for the same reason
    // the function keys are -- a click must not land where nothing was drawn.
    [[nodiscard]] static std::size_t numpad_key_count();
    // Label of a keypad key ("0".."9", "At", "."), or null when out of range.
    [[nodiscard]] static const char* numpad_key_label(std::size_t index);
    [[nodiscard]] Rect numpad_key_rect(int width, int height, std::size_t index) const;
    void numpad(Surface& s, int width, int height, const SessionState& session) const;

    // Encoders: the control a moving-light operator touches constantly. On a desk they are
    // wheels, one per attribute; here each is a "-"/"+" pair sending a relative At, which
    // the console already understands -- so an encoder can only do what the command line
    // can, the same rule as every other key.
    [[nodiscard]] static std::size_t encoder_count();
    [[nodiscard]] static const char* encoder_attribute(std::size_t index);
    // `side` -1 is the down half, +1 the up half, 0 the whole block (its label). Empty
    // when the window is too narrow to hold the encoders, so a drawn button always exists.
    [[nodiscard]] Rect encoder_rect(int width, int height, std::size_t index, int side) const;
    void encoders(Surface& s, int width, int height) const;

    // Executor column geometry, shared by the renderer and the mouse handler so a
    // click cannot hit a fader that was not drawn. Returns the rect of executor
    // `index`, or an empty rect when the column does not exist.
    [[nodiscard]] Rect executor_rect(int width, int height, std::size_t index) const;
    // Executor cells that fit on one page at this window size. Derived from the same
    // geometry executor_rect uses, so a page can never be a different size from what
    // is drawn. A real show has 243 sequences and this window shows 12 cells, so
    // without a page size the other 231 executors are unreachable.
    [[nodiscard]] std::size_t executor_cells_per_page(int width, int height) const;
    // How many pages the bank needs, minimum 1 so the label reads "1/1" rather than
    // "0/0" for an empty bank. Takes the session because the bank size lives there.
    [[nodiscard]] std::size_t executor_page_count(int width, int height,
                                                  const SessionState& session) const;
    // Converts a page-local cell index (what executor_rect and executor_at speak) into
    // an absolute index into the bank. Kept explicit because the two spaces differ by
    // exactly the page offset, and mixing them is how a click drives the wrong
    // executor. Needs width/height because the page size depends on the window.
    [[nodiscard]] std::size_t executor_absolute(std::size_t local, int width, int height,
                                                const SessionState& session) const;
    // Which executor's fader/button is at this point. -1 when none.
    [[nodiscard]] int executor_at(int width, int height, int px, int py) const;
    // Page arrows in the executor column header: -1 is the previous page, +1 the next.
    // Returns an empty rect when that direction is unavailable, so the caller cannot
    // step past the ends of the bank.
    [[nodiscard]] Rect executor_page_button_rect(int width, int height, int delta,
                                                 const SessionState& session) const;
    // True when the point is inside the fader part (lower area) rather than the
    // button part (upper). The window uses this to decide drag vs Go.
    [[nodiscard]] bool point_in_fader(int width, int height, int px, int py) const;
    // DMX channel (1-based) whose cell is at this point in the monitor, or 0. The
    // monitor grid must have fixed geometry for this to exist: a layout that skipped
    // dark rows would move cells under the cursor as levels changed, so clicking a
    // channel would patch a different one than the user aimed at.
    // Cell for one DMX channel in the monitor, in window coordinates. Empty when
    // the monitor is too small to show that channel. Shared by drawing and hit
    // testing so a click cannot land on a cell that was not drawn.
    [[nodiscard]] Rect dmx_cell_rect(int mx, int my, int mw, int mh, int channel,
                                     int columns = 8, int font_h = 12) const;
    [[nodiscard]] int dmx_channel_at(int width, int height, int px, int py,
                                     int columns = 8, int font_h = 12) const;
    // §A5 Tools ScrollBar vertical: same channel hit test inside a window body, with the DMX
    // grid scrolled down `row_offset` rows by the vertical bar.
    [[nodiscard]] int dmx_channel_at_in(Rect body, int px, int py, int columns, int font_h,
                                        int row_offset) const;
    // §A3/§B2: the VISUAL Channel Sheet row under a point, or -1. Window-relative, resolved through
    // the SAME window_rows()/row-height arithmetic the renderer draws with, so a row that is painted
    // is a row that can be clicked. Returns the visual row; the caller adds its scroll offset, the
    // same contract pool_item_at_point() uses.
    [[nodiscard]] int channel_row_at(int h, int px, int py) const;
    // Universe selector buttons in the DMX monitor header. Returns -1 for "-", +1
    // for "+", 0 when the point is neither. A universe you cannot change makes
    // every patched cell in a multi-universe rig land on universe 1.
    [[nodiscard]] int universe_button_at(int width, int height, int px, int py) const;
    [[nodiscard]] Rect universe_button_rect(int width, int height, int delta) const;
    // The SAME buttons, positioned inside a window's own body rectangle. The DMX monitor is drawn
    // inside a window body (x,y,w,h), but the button geometry above is derived from the whole
    // surface, so the drawn "-/+" and the clickable "-/+" were in different places: measured,
    // drawing put them at the body's header while the hit test answered (737,377) on a 1280x800
    // screen. Window-relative geometry is what a click on a window must use.
    [[nodiscard]] Rect universe_button_rect_in(Rect body, int delta) const;
    [[nodiscard]] int universe_button_at_in(Rect body, int px, int py) const;
    // Index of the patch-table row at this point, or -1. The patch panel is drawn
    // from a position that depends on what the show contains, so the hit test takes
    // the same ShowSummary the renderer took. Deriving the position twice is how a
    // click ends up on a row that was never drawn.
    [[nodiscard]] int patch_row_at(int width, int height, int px, int py,
                                   const ShowSummary& show, std::size_t row_count) const;
    // Index of the fixture-type row at this point, or -1. Public like the other
    // hit tests: the window handler is what turns a click into a command.
    [[nodiscard]] int type_row_at(int width, int height, int px, int py) const;
    // Number of rows the type panel actually paints. Public so the renderer, the hit test and
    // the click handler read ONE formula instead of three copies of `(h - 16) / 12` -- the
    // duplication is how a click came to report a row that was never drawn.
    [[nodiscard]] int type_row_count(int panel_h) const;
    // Row index in the cue browser at this point, or -1. Without this the browser could
    // be scrolled with the keyboard but not selected with the mouse, so an operator who
    // clicked a cue got nothing -- the keyboard path worked and hid the gap.
    [[nodiscard]] int browser_row_at(int width, int height, int px, int py) const;
    // Setup strip geometry, shared by the renderer and both hit tests. Public for
    // the same reason executor_rect is: the tests assert that every drawn entry is
    // reachable, which requires naming the geometry rather than guessing it.
    [[nodiscard]] Rect dmx_panel_rect(int width, int height) const;
    [[nodiscard]] Rect type_panel_rect(int width, int height) const;
    // Setup tab strip geometry and hit test. The tabs are drawn AND clicked, so both read this
    // one rect -- the type-row bug is exactly what happens when they do not.
    [[nodiscard]] static std::size_t setup_tab_count();
    [[nodiscard]] static const char* setup_tab_label(std::size_t index);
    [[nodiscard]] Rect setup_tab_rect(int width, int height, std::size_t index) const;
    [[nodiscard]] int setup_tab_at(int width, int height, int px, int py) const;
    [[nodiscard]] Rect type_row_rect(int x, int y, int w, int h, std::size_t index) const;
    // Index into console->cues() at this point, or -1. Public because the window is
    // what turns a click into a Go, and the list a user sees must be the list they
    // can click.
    [[nodiscard]] int stored_cue_at(int width, int height, int px, int py,
                                    const SessionState& session) const;
    // Rect of row `row` in the stored cue list, shared by drawing and hit testing so
    // the two cannot disagree about where a row is.
    [[nodiscard]] Rect stored_cue_row_rect(int width, int height, std::size_t row,
                                           const SessionState& session) const;

    void patch_table(Surface& s, int x, int y, int w, int h, const SessionState& session) const;

    // Draws ONE existing window into an arbitrary rectangle, without its own title bar.
    //
    // This is how the old windows are kept rather than rewritten: the workspace layout decides
    // where a window goes, draws its blue title itself, and then asks for the window's BODY here.
    // The body code is the same code that drew these windows full-screen, so a fixture sheet in a
    // cell and a fixture sheet as the whole screen are the same fixture sheet.
    //
    // `scroll` is how many rows to skip, which is what makes a small window usable: a cue sheet
    // showing eight of ninety-five cues is a window you can navigate, not a truncated one.
    void render_window(Surface& s, int x, int y, int w, int h, SessionState::WindowType type,
                       const ShowSummary& show, const Browser& browser,
                       const SessionState& session, std::size_t scroll = 0,
                       std::size_t window_cell = SessionState::kNoWindow) const;
    // How many content rows a window body shows at this size, and of what unit. The window code
    // needs it for scrolling, and deriving it in two places is how a scroll by page and a drawn
    // page end up different sizes.
    [[nodiscard]] int window_rows(int h, SessionState::WindowType type) const;
    // Row hit-test for the patch table, in the same geometry the renderer uses. Returns the
    // index into the fixture list, or -1. Kept beside the drawing so a click cannot land on
    // a row that was not painted.
    [[nodiscard]] int patch_table_row_at(int width, int height, int px, int py) const;
    // How many fixture rows fit, and the panel they live in. Declared so the hit test and the
    // renderer read one geometry instead of two copies of the same arithmetic.
    [[nodiscard]] int patch_table_rows(int width, int height) const;
    [[nodiscard]] Rect patch_table_rect(int width, int height) const;

private:
    void title_bar(Surface& s, const ShowSummary& show) const;
    void status_bar(Surface& s, int width, int height, const ShowSummary& show,
                    const Browser& browser, const SessionState& session) const;
    void cue_browser(Surface& s, int x, int y, int w, const Browser& browser) const;
    // Detail strip for the selected cue. Shows structural facts that are
    // actually known (name, body size, parts, children) and says so plainly;
    // it does not print fade/trigger values, whose property names are only
    // filled at runtime in the original binary.
    void cue_detail(Surface& s, int x, int y, int w, const Browser& browser) const;
    // DMX monitor: the real bytes the sink would send for one universe, drawn as a
    // channel grid. grandMA has this and an operator needs it -- without it there is
    // no way to see whether a level reached the wire, only whether the programmer
    // thinks it did.
    void dmx_monitor(Surface& s, int x, int y, int w, int h,
                     const SessionState& session, int row_offset = 0) const;
    // Patch table: one row per patched fixture with Fixture / Type / Universe / Address.
    //
    // This is how a real desk patches -- a table you read and edit, not a wall of channel
    // numbers. The DMX grid answers "what is on channel 217", which is a different question:
    // it cannot tell you that 217 belongs to fixture 41 of type SPOT.
    // The implemented fixture types as a clickable list. A profile you can only
    // reach by remembering `Type RGBW` is a type most users will never find.
    //  supplies the types the show itself defines. Without it the library could only
    // ever list the port's five built-in profiles, which tells an operator their rig is made of
    // DIMMERs while the file plainly says Phantom 130 Spot.
    void type_library(Surface& s, int x, int y, int w, int h, const ShowSummary& show) const;
    [[nodiscard]] Rect patch_panel_rect(int width, int height, const ShowSummary& show,
                                        std::size_t row_count) const;
    // The effect list. Effects could be authored by command and driven the rig, but nothing in
    // the window showed them, so an operator could not tell a running effect from a typo.
    void effect_panel(Surface& s, int x, int y, int w, int h, const SessionState& session) const;
    void command_bar(Surface& s, int width, int height, const SessionState& session) const;
    void programmer_panel(Surface& s, int x, int y, int w, int h,
                          const SessionState& session) const;
    void pool(Surface& s, int x, int y, int w, int h, const std::string& title,
              const std::vector<PoolItem>& items) const;
    // The executor column. Declared here because the renderer and the hit test both use it; it was
    // dropped by a careless delete while adding presets_pool_rect, and the build caught it.
    void executor_column(Surface& s, int x, int y, int w, int h,
                         const SessionState& session) const;
    // The cues this session has stored, listed in the right column. The browser above
    // reads the show file, so without this a user could store a cue and see no sign
    // anywhere in the window that it exists.
    void stored_cue_list(Surface& s, int x, int y, int w, int h,
                         const SessionState& session) const;

    Theme t_;
    // View the geometry was last resolved for. The Setup panel and the cue browser occupy the
    // same pixels, so the hit-test functions must ask the same question the renderer did.
    // Holding it here (rather than passing it to six signatures) keeps one source of truth:
    // render() sets it and every rect function reads it in the same call.
    mutable SessionState::View view_ = SessionState::View::Cues;
    // Window types the geometry was last resolved for. Same reason as view_: setup_tab_rect has
    // to know WHICH cell shows Setup, and working that out from a stored copy is how a click and
    // the painted tab stay together. render() sets it before drawing.
    // Initialised to the same defaults SessionState carries, NOT to empty. A zero-initialised
    // array made every cell Empty before the first frame, so geometry asked before a render
    // described a screen with no windows -- and a cell that "exists only after drawing" is
    // exactly the click/paint disagreement this project keeps having to fix.
    mutable std::array<SessionState::WindowType, SessionState::kWindowCells> windows_ = {
        SessionState::WindowType::FixtureSheet, SessionState::WindowType::ChannelSheet,
        SessionState::WindowType::CueSheet,     SessionState::WindowType::Playback,
        SessionState::WindowType::Setup,        SessionState::WindowType::Dmx};
};

// §A4: which SEQUENCE the Sequence Executor Sheet must show, or 0 when it can show nothing.
//
// The sheet must display the sequence of the LINKED executor, not every cue in the show. Link mode
// decides which executor that is: Selected follows the selection, Not Linked is pinned to one
// executor, Last Go follows the last Go pressed. Returns 0 -- not sequence 1 -- when there is no
// answer, so the caller can say "not linked" instead of silently showing the first sequence.
[[nodiscard]] int cue_sheet_sequence(const SessionState& session);
[[nodiscard]] std::optional<ControlWindowKind> control_kind_of(SessionState::WindowType);
[[nodiscard]] std::optional<SystemWindowKind> system_kind_of(SessionState::WindowType);
[[nodiscard]] std::optional<MonitorWindowKind> monitor_kind_of(SessionState::WindowType);
[[nodiscard]] std::optional<SelectionWindowKind> selection_kind_of(SessionState::WindowType);
[[nodiscard]] std::optional<TimecodeWindowKind> timecode_kind_of(SessionState::WindowType);
[[nodiscard]] bool is_stage5_grid_pool(SessionState::WindowType);
[[nodiscard]] bool stage5_full_frame(SessionState::WindowType);
[[nodiscard]] bool is_stage6_grid_pool(SessionState::WindowType);
[[nodiscard]] bool stage6_full_frame(SessionState::WindowType);
[[nodiscard]] bool stage6_external_preview_sensitive(SessionState::WindowType);
[[nodiscard]] bool timer_pool_inventory_known(const SessionState&);
[[nodiscard]] std::vector<PoolItem> timer_pool_items(const SessionState&);
[[nodiscard]] std::optional<std::size_t> timer_editor_active(const SessionState&);
[[nodiscard]] bool render_stage6_window(Surface&,const Theme&,Rect frame,Rect body,SessionState::WindowType,const SessionState&,std::size_t cell,bool thumbnail=false);
[[nodiscard]] PageWindowContext make_page_window_context(const SessionState&);
[[nodiscard]] UniverseWindowContext make_universe_window_context(const SessionState&);
[[nodiscard]] std::optional<std::size_t> selection_editor_active(const SessionState&);
[[nodiscard]] bool render_stage5_window(Surface&,const Theme&,Rect frame,Rect body,SessionState::WindowType,const SessionState&,std::size_t cell);
void render_stage5_editor(Surface&,const Theme&,Rect host,const SessionState&);
[[nodiscard]] Rect stage_camera_link_anchor(Rect body);
[[nodiscard]] std::optional<StageCamera> stage_window_camera(const SessionState&,std::size_t cell);
[[nodiscard]] bool stage_camera_inspection_set(Stage5WindowState&,const CameraStore&,const StageCamera&);

[[nodiscard]] MonitorMetadata monitor_metadata(const SessionState&,const ShowSummary&);
[[nodiscard]] InfoPresentation info_presentation(const SessionState& session,const ShowSummary& show,std::size_t cell);

// (FixtureHScrollLayout is declared below next to cue_sheet_sequence, together with the other
// sheet-geometry helpers; see the definition there.)
// §A2 Tools ScrollBar horizontal: geometry shared by the Fixture Sheet renderer and the click/drag
// handler. `total` is the number of attribute columns the show carries (ID/Name/Dimmer stay fixed),
// `visible` how many of them fit at the readable cell width, `level_offset` the Dimmer column's x.
// One struct, so the bar that is drawn and the bar that is hit cannot disagree.
struct FixtureHScrollLayout {
    std::size_t total = 0;
    std::size_t visible = 0;
    int cell_w = 56;
    int level_offset = 200;
};
[[nodiscard]] FixtureHScrollLayout fixture_hscroll_layout(const SessionState& session, int body_w);

// §A2/A3/A4/A5 Title Buttons: whether the title button `want` is switched on for the sheet `kind`.
// Looks the flag up in the Sheet Options state of the window cell that holds `kind` (preferring the
// cell whose options dialog is open). On the Fixture Sheet `Prog Only`/`Set1` and `Active Only`/`Set2`
// are the same mask (the manual: "Prog Only - This is the Set1 button with a default assigned
// mask"), so either row being on answers true for the other. One reader for the renderer and the
// click handler, so a click and a painted row cannot disagree.
[[nodiscard]] bool sheet_title_button_on(const SessionState& session, SheetKind kind,
                                         const char* want);

// §A2/A3 shared visible-row maps (#42, 44, 45, 51, 54, 59): the Fixture Sheet renderer, the
// Fixture Sheet click handler, and the Vertical style all read ONE ordered list of patch-entry
// indices (Fixture Sort -> Active/Prog Only -> Mask (Local) -> Layer Mask).
// `show` supplies the filter table and attribute names. Indexes patch entries (console.patch()).
// Empty on success/no true Follow Selected Mask; a nonempty notice means
// the complete projection was refused and existing visible rows are kept.
[[nodiscard]] std::string sheet_follow_mask_notice(const SessionState&,bool fixture);
[[nodiscard]] std::vector<std::size_t> fixture_visible_rows(const SessionState& session,
                                                            const ShowSummary& show);

// Rebuild the current universe's actual channel rows from the patch and authored raw addresses.
// refresh_sources is true on initial load/show replacement and after a command may edit cue data;
// ordinary redraws reuse the decoded ID/address inventory rather than walking every cue again.
void refresh_channel_rows(SessionState& session, const ShowSummary& show, bool refresh_sources);

// The Channel Sheet's ONE visible row list: channel_visible_indices (Layer Mask) -> Mask (Local)
// -> Layer Mask filter (Enable/Follow) -> Title Buttons Set1/Set2 -> Hide Empty Cells. Indexes
// session.channel_rows.
[[nodiscard]] std::vector<std::size_t> channel_visible_rows(const SessionState& session,
                                                            const ShowSummary& show);

// §A1 header actions of the Sheet Options dialog, as one function the window's click handler and
// the tests both call. `message` receives the operator-facing outcome (also printed to the log by
// the live window). Close keeps the window; DeleteWindow empties its cell; Save/Load act on the
// per-kind default, with Load refusing by name when nothing was ever saved.
void apply_sheet_action(SessionState& session, std::size_t cell, SheetAction action,
                        std::string& message, bool* ok = nullptr);

// #60: copy the dialog's stored option values (after Load from Default) into the WORKING session
// fields the renderers read (fixture_display/channel_display/dmx_*/sheet_font_size/readout/...).
// "Load from Default" used to restore only the dialog's own array, so the sheet looked unchanged
// until each control was clicked again.
void apply_sheet_options_to_session(SessionState& session, SheetKind kind,
                                    const SheetOptionsState& opts);

// One Title Button drawn in a sheet header (the buttons the Sheet Options "Title Buttons" tab
// enables). Shared by the header painter and the click handler so a button the header shows and a
// button the pointer activates are the same rectangle.
struct TitleButtonRect {
    std::string label;
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

struct SheetTitleLayout {
    std::vector<TitleButtonRect> buttons;
    // Right edge of the heading area left of the buttons. Heading text must stop here (or be
    // skipped), so a button can never be painted over "Dimmer"/"LEVEL" (audit: 238 px header).
    int heading_edge = 0;
};

// Lay out the enabled Title Buttons inside the header band [y, y+th+2) of a sheet `x..x+w`.
// `heading_right` is the right edge the caller's column headings need; buttons go to the right of
// it, right-aligned, and a button that does not fit is skipped rather than drawn over the headings.
// `sheet_kind` chooses the right tab (Fixture/Channel have different Title Buttons).
[[nodiscard]] SheetTitleLayout sheet_title_layout(const SessionState& session, std::size_t cell,
                                                  SheetKind sheet_kind, int x, int y, int w,
                                                  int th, int heading_right);

// The Fixture Sheet's Title Buttons: layout from the options of the cell that owns the sheet.
[[nodiscard]] SheetTitleLayout fixture_title_layout(const SessionState& session, std::size_t cell,
                                                    int x, int y, int w, int th,
                                                    int heading_right = 150);

// Right edge of the Fixture Sheet's heading text (ID/Name/Dimmer) at `th` for a layout whose
// level column starts at `level_offset`. The renderer and the Title Button hit test both read it,
// so the strip cannot be painted over the headings.
[[nodiscard]] int fixture_header_heading_right(int x, int th, int level_offset);

// Right edge of the Channel Sheet's single heading line at `th`.
[[nodiscard]] int channel_header_heading_right(const SessionState& session, int x, int th);

// Both the Display toggle and the corresponding Title Button reach this state change. The
// button-visibility checkbox remains separate. It also synchronizes the persisted Display
// value and returns the sheet to the first row so selected fixtures are actually visible.
bool set_sheet_sort(SessionState& session, SheetKind kind, const std::string& label,
                    bool enabled, std::string& message);

// A Title Button is a quick-access control in the sheet header (manual
// key_of_sheet_options_title_buttons): pressing it toggles/cycles the OPTION it stands for, while the
// Sheet Options "Title Buttons" tab only decides whether the button is drawn. Returns false and sets
// `message` to a named refusal when the button has no backend in this port.
bool press_title_button(SessionState& session, SheetKind kind, const std::string& label,
                        std::string& message);

// §A2 Display Columns: commit a numeric control value into the session state that the renderers
// read. `label` is the control's own label; only "Columns" has a numeric backend today, and any
// other label refuses by name instead of storing a value nothing paints. Returns false on
// refusal.
bool apply_sheet_number(SessionState& session, SheetKind kind, const char* label, int value,
                        std::string& message);

// The fixtures a Patch-table operation should act on.
//
// §A6 says the Fixtures buttons act on the SELECTED fixtures. Read from the programmer's live selection
// on every call rather than from a stored copy: a stored copy would go stale the moment the operator
// selects something else, and the bar would then act on a set nobody can see. Returns an empty vector
// when there is no programmer, which makes every operation refuse by name instead of acting on
// everything patched.
[[nodiscard]] std::vector<int> patch_selected_from(const SessionState& session);

} // namespace gma2port

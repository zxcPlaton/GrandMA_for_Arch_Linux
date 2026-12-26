#pragma once
#include "gma2port/console.hpp"
#include "gma2port/monitor_window_settings.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <ctime>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gma2port {

// MA2 3.9 Clock, Running Playbacks, Running Effects and Sequence Info.
// Distinguish the implemented local effect layer from unavailable native
// effect playback classes. Sequence Info reads/edits the SAME cue notes as Info.
enum class MonitorWindowKind { Clock, RunningPlaybacks, RunningEffects, SequenceInfo };
// Metadata is optional; undecoded native effect names never imply playback.
struct MonitorMetadata {
    std::map<int,std::string> sequence_names;
    std::size_t unexecutable_effect_count=0;
};

enum class MonitorPlaybackKind { Sequence, Effect, Timer };
struct MonitorPlaybackId {
    MonitorPlaybackKind kind=MonitorPlaybackKind::Sequence;
    int number=0;
    bool operator==(const MonitorPlaybackId&)const=default;
};
struct MonitorPlaybackRow {
    MonitorPlaybackId id;
    std::optional<std::size_t> executor;
    int cue=0;
    std::string executor_name,priority,name,cue_name,info;
    bool paused=false;
    std::optional<double> master;
};
struct MonitorEffectRow {
    int number=0;
    std::string name,form;
    std::size_t fixture_count=0;
    double bpm=0,phase=0,sample=0;
};
struct MonitorSequenceEntry {
    InfoObjectKey key;
    std::string label,note;
    bool active=false,note_known=true;
};
struct MonitorSequenceModel {
    int sequence=0;
    std::optional<std::size_t> executor;
    std::string title;
    bool notes_available=true;
    std::vector<MonitorSequenceEntry> entries;
};

[[nodiscard]] std::string monitor_clock_text(const Console&,const MonitorWindowSettings&,std::time_t);
[[nodiscard]] int monitor_clock_timer(const Console&,const MonitorWindowSettings&);
[[nodiscard]] std::vector<MonitorPlaybackRow> monitor_playback_rows(const Console&,const MonitorWindowSettings&,const MonitorMetadata& = {});
[[nodiscard]] std::vector<MonitorEffectRow> monitor_effect_rows(const Console&,const Programmer*,const MonitorWindowSettings&);
[[nodiscard]] MonitorSequenceModel monitor_sequence_model(const Console&,const MonitorWindowSettings&,const MonitorMetadata& = {});

enum class MonitorEditor { Closed, CueInfo, ClockOffset, ClockLabel };
struct MonitorWindowState {
    MonitorWindowSettings settings;
    std::size_t scroll=0,tab_first=0;
    std::optional<MonitorPlaybackId> selected_playback;
    bool options_open=false,chooser_open=false,sequence_edit=false;
    MonitorEditor editor=MonitorEditor::Closed;
    std::optional<InfoObjectKey> editing_cue;
    std::uint64_t editing_load_revision=0;
    // A NoteStore working copy and existing Info text editor are reused for
    // multiline, validated, cursor-aware editing. Commit on Enter/Please.
    InfoNoteStore draft;
    InfoWindowState draft_state;
    std::string original_note,edit_buffer;
    std::size_t caret=0;
};
struct MonitorWindowLayout {
    Rect frame,title,options,body,status,scrollbar;
    // Per-kind toolbar, tabs / columns, content area; paint and hit use the same geometry.
    std::array<Rect,4> title_buttons{};
    std::array<Rect,8> tabs{};
    std::array<Rect,9> columns{};
    std::array<Rect,4> effect_columns{};
    std::array<std::array<Rect,3>,4> effect_actions{};
    Rect local_effects,local_all_off,table_header,table_rows,linked_controls;
    std::array<Rect,4> playback_actions{};
    int font=12,row_height=20;
    [[nodiscard]] Rect row_rect(std::size_t row) const;
};
[[nodiscard]] MonitorWindowLayout monitor_window_layout(Rect frame,MonitorWindowKind,const MonitorWindowState&);
// All states draw inside the full frame. Caller does not add a generic title.
void render_monitor_window(Surface&,const Theme&,Rect frame,const Console&,const Programmer*,
                           const MonitorWindowState&,MonitorWindowKind,
                           const MonitorMetadata& = {},std::time_t wall_now=std::time(nullptr));
struct MonitorWindowAction {
    bool consumed=false,ok=true;
    std::string message;
};
// Mouse button 4/5=wheel. Caller owns whole-frame move/resize and generic
// window deletion. Options, choices, rows and supported actions handled here.
MonitorWindowAction monitor_window_click(Console&,Programmer&,MonitorWindowState&,MonitorWindowKind,
                                        Rect frame,int x,int y,int button,const MonitorMetadata& = {});
// Shift+Enter inserts newline, unmodified Enter commits cue info. Escape
// cancels the draft without touching actual show notes. Return consumed=false
// when not editing, for the regular command line.
MonitorWindowAction monitor_window_edit_key(Console&,MonitorWindowState&,MonitorWindowKind,
                                           Rect frame,InfoEditKey,std::string_view text={},bool shift=false);
// Cancel transient editor/focus before replacing show or working-view cell.
// Settings may be persisted independently from runtime scroll/focus.
void monitor_cancel_transient(MonitorWindowState&);
} // namespace gma2port

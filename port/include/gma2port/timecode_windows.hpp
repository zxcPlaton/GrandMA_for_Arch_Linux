#pragma once
#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include "gma2port/timecode_store.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {
enum class TimecodeWindowKind { Pool, Slots, Timeline };
struct TimecodeWindowState {
    int first_slot=1;
    std::size_t first_track=0;
    std::int64_t view_start=0,visible_ticks=1000;
    std::optional<unsigned> copy_source;
    void cancel_transient(){copy_source.reset();}
};
struct TimecodeTrack {
    unsigned page=0,executor=0;
    std::vector<std::size_t> event_indices;
};
[[nodiscard]] std::vector<TimecodeTrack> timecode_tracks(const TimecodeObject*);
[[nodiscard]] const char* timecode_transport_name(TimecodeTransport);
[[nodiscard]] std::string timecode_event_name(const TimecodeEvent&);
struct TimecodeWindowLayout {
    Rect body,header,info_panel;
    std::array<Rect,2> source_info{};
    PoolGridLayout grid{};
    int first_physical=0;
    [[nodiscard]] int visible_slots()const{return std::max(0,grid.columns*grid.rows-first_physical);}
    // Timeline controls are independent of imported native unknown toolbar bits.
    Rect status,toolbar,ruler,track_names,tracks;
    Rect record,play,pause,stop,zoom_out,zoom_in,pan_left,pan_right;
    int row_h=24,visible_tracks=0;
};
[[nodiscard]] TimecodeWindowLayout timecode_window_layout(Rect,TimecodeWindowKind,PoolGridShape={});
[[nodiscard]] Rect timecode_window_card_rect(const TimecodeWindowLayout&,int visible_index);
struct TimecodeSlotCardLayout {Rect frame,index,clock,label,generator;};
[[nodiscard]] TimecodeSlotCardLayout timecode_slot_card_layout(Rect);
[[nodiscard]] unsigned timecode_window_slot_at(const TimecodeWindowLayout&,TimecodeWindowKind,
                                                const TimecodeWindowState&,int x,int y);
[[nodiscard]] std::int64_t timecode_time_at(const TimecodeWindowLayout&,const TimecodeWindowState&,int x);
void render_timecode_window(Surface&,const Theme&,Rect,TimecodeWindowKind,
                           const TimecodeStore&,const TimecodeWindowState&,PoolGridShape={});
struct TimecodeWindowAction {
    bool consumed=false,ok=true,keep_pending=false;
    std::string message;
};
// Click/scroll paths share the render geometry. No action replays imported
// native bodies or starts external clocks; playback dispatch remains the
// existing store/console's explicit operator-controlled path.
[[nodiscard]] TimecodeWindowAction timecode_window_click(TimecodeStore&,TimecodeWindowState&,
                    Rect,PoolGridShape,TimecodeWindowKind,int x,int y,int button,PendingVerb);
} // namespace gma2port


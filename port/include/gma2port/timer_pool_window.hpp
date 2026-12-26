#pragma once
#include "gma2port/info_window.hpp"
#include "gma2port/pool.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
namespace gma2port {
struct SessionState;
struct TimerPoolEditor {
    enum class Field { Name,Seconds };
    unsigned slot=0;
    std::uint64_t load_revision=0;
    bool existed=false,original_countdown=false,original_reset=false;
    double original_seconds=0;
    std::string original_name;
    std::string name,seconds="1.00";
    bool countdown=false,restart_reset=false;
    std::optional<Field> field;
    std::size_t caret=0;
    bool select_all=false;
    std::string notice;
};
struct TimerPoolWindowState {
    int first_slot=1;
    bool start_stop=false,options=false;
    std::optional<TimerPoolEditor> editor;
    void cancel_transient(){options=false;editor.reset();}
};
struct TimerGridSlot {
    unsigned slot=0;
    std::string name;
    bool occupied=false,known=false,available=false,locked=false,selected=false,countdown=false,running=false,paused=false;
    std::optional<double> seconds;
};
struct TimerGridLayout {
    PoolGridLayout grid;
    Rect header,dialog,close,delete_window,action_mode,mode,restart,name,seconds,accept,cancel,notice;
    int first_slot=1;
};
struct TimerGridAction {
    bool consumed=false,ok=true;
    unsigned slot=0;
    std::string command,message;
    bool commit_editor=false,delete_window=false;
};
[[nodiscard]] TimerGridLayout timer_grid_layout(Rect body,PoolGridShape,const TimerPoolWindowState&);
[[nodiscard]] unsigned timer_grid_slot_at(const TimerGridLayout&,int x,int y);
[[nodiscard]] TimerGridSlot timer_grid_slot(const SessionState&,unsigned slot);
void render_timer_pool(Surface&,const Theme&,Rect body,const SessionState&,const TimerPoolWindowState&,PoolGridShape={});
[[nodiscard]] TimerGridAction timer_grid_click(const SessionState&,TimerPoolWindowState&,Rect body,PoolGridShape,int x,int y,int button,PendingVerb={});
[[nodiscard]] TimerGridAction timer_grid_key(const SessionState&,TimerPoolWindowState&,InfoEditKey,std::string_view text={});
// After the normal Console dispatcher accepts/refuses the one structured
// Assign command, close only on success. Never run or emit hardware here.
void timer_grid_finish_editor(TimerPoolWindowState&,bool ok,std::string_view result={});
} // namespace gma2port

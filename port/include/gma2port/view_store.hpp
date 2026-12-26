#pragma once
#include "gma2port/surface.hpp"
#include "gma2port/view_thumbnail.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/stage_3d.hpp"
#include "gma2port/sequence_sheet_settings.hpp"
#include "gma2port/info_window.hpp"
#include "gma2port/monitor_window_settings.hpp"
#include "gma2port/color_picker_window_settings.hpp"
#include "gma2port/layout_window.hpp"
#include "gma2port/system_windows.hpp"
#include "gma2port/smart_window.hpp"
#include "gma2port/help_window.hpp"
#include "gma2port/camera_pool.hpp"
#include "gma2port/timecode_store.hpp"
#include "gma2port/stage6_window_state.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
namespace gma2port {
// Workspace-relative geometry survives a host/window size change. Empty
// frames are distinct from real rectangles and project to an empty Rect.
struct ViewFrame {
    double x=0,y=0,w=0,h=0;
    bool operator==(const ViewFrame&) const = default;
    [[nodiscard]] bool valid() const {
        return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(w)&&std::isfinite(h)&&
               x>=0&&y>=0&&w>=0&&h>=0&&x+w<=1.000000001&&y+h<=1.000000001&&
               ((w==0&&h==0)||(w>0&&h>0));
    }
    [[nodiscard]] static ViewFrame capture(Rect frame,Rect area) {
        if(frame.empty()||area.empty())return {};
        const auto relative=[](int origin,int base,int extent){
            return std::clamp((static_cast<double>(origin)-base)/extent,0.0,1.0);
        };
        const double left=relative(frame.x,area.x,area.w),top=relative(frame.y,area.y,area.h);
        const double right=std::clamp((static_cast<double>(frame.x)+frame.w-area.x)/area.w,0.0,1.0);
        const double bottom=std::clamp((static_cast<double>(frame.y)+frame.h-area.y)/area.h,0.0,1.0);
        if(right<=left||bottom<=top)return {};
        return {left,top,right-left,bottom-top};
    }
    [[nodiscard]] Rect project(Rect area) const {
        if(!valid()||w==0||h==0||area.empty())return {};
        // Project both edges, not width independently (adjacent edges stay adjacent).
        const auto edge=[](double fraction,int extent){
            return static_cast<int>(std::lround(std::clamp(fraction,0.0,1.0)*extent));
        };
        const int left=edge(x,area.w),top=edge(y,area.h);
        const int right=edge(x+w,area.w),bottom=edge(y+h,area.h);
        if(right<=left||bottom<=top)return {};
        const auto representable=[](int origin,int delta) {
            return static_cast<long long>(origin)+delta<=std::numeric_limits<int>::max();
        };
        if(!representable(area.x,left)||!representable(area.y,top)||
           !representable(area.x,right)||!representable(area.y,bottom))return {};
        return {area.x+left,area.y+top,right-left,bottom-top};
    }
};

// Typed persistent per-window options. Raw native identity is preserved even
// for a type we cannot yet render, so a saved View never forgets what it was.
// Info object references are stable keys, not note text; sequence settings
// carry no live programmer, playhead, selection or editor input.
enum class NativeCanvasAuthority { None, VerifiedInternal, VirtualMinimum, Explicit };
struct NativeCellGeometry {
    int x=0,y=0,columns=0,rows=0,canvas_columns=0,canvas_rows=0;
    NativeCanvasAuthority authority=NativeCanvasAuthority::None;
    bool operator==(const NativeCellGeometry&)const=default;
    [[nodiscard]] bool valid()const{
        if(authority==NativeCanvasAuthority::None)return x==0&&y==0&&columns==0&&rows==0&&canvas_columns==0&&canvas_rows==0;
        return static_cast<int>(authority)>=1&&static_cast<int>(authority)<=3&&x>=0&&y>=0&&columns>0&&rows>0&&canvas_columns>0&&canvas_rows>0&&
            canvas_columns<=128&&canvas_rows<=128&&columns<=canvas_columns&&rows<=canvas_rows&&x<=canvas_columns-columns&&y<=canvas_rows-rows;
    }
};
// Only real presentation settings are serialized. Pool scroll, pending
// copy/overwrite, draft editors, live transport and query/history stay runtime.
struct Stage5PersistentOptions {
    SmartWindowSettings smart;
    HelpWindowSettings help;
    CameraLinkSettings camera_link;
    int selection_row_height=27;
    std::int64_t timecode_view_start=0,timecode_visible_ticks=1000;
    bool operator==(const Stage5PersistentOptions&)const=default;
    [[nodiscard]] bool valid()const{
        return smart.valid()&&help.valid()&&camera_link.valid()&&selection_row_height>=19&&selection_row_height<=48&&
            timecode_visible_ticks>=100&&timecode_visible_ticks<=TimecodeStore::max_tick&&
            timecode_view_start>=0&&timecode_view_start<=TimecodeStore::max_tick-timecode_visible_ticks;
    }
};
struct WindowPersistentOptions {
    std::uint32_t native_type=0;
    SequenceSheetSettings sequence;
    InfoLink info_link=InfoLink::Selected;
    std::optional<InfoObjectKey> info_target;
    NativeCellGeometry native_geometry;
    MonitorWindowSettings monitor;
    LayoutViewSettings layout;
    ColorWindowSettings color;
    SystemWindowSettings system;
    std::optional<std::array<std::uint32_t,4>> native_data;
    bool native_data_semantics_verified=false;
    Stage5PersistentOptions stage5;
    Stage6PersistentOptions stage6;
    bool operator==(const WindowPersistentOptions&)const=default;
    [[nodiscard]] bool valid()const{
        return sequence.valid()&&static_cast<int>(info_link)>=0&&static_cast<int>(info_link)<=4&&
            (!info_target||info_target->valid())&&native_geometry.valid()&&monitor.valid()&&layout.valid()&&color.valid()&&system.valid()&&(!native_data||native_type!=0)&&(!native_data_semantics_verified||native_data.has_value())&&stage5.valid()&&stage6.valid()&&
            (stage6.native_layout.authority==NativeLayoutAuthority::None||native_type==0x4c41594fu);
    }
};
// The UI chooses its existing enum types and stable screen-number mapping.
// Views are value-only snapshots: no pointers, transient selection, programmer,
// patch, playback data, or dialog state is ever copied when a view is recalled.
template<class WindowT,class PoolT,std::size_t Cells,std::size_t Screens=8>
class ViewStore {
public:
    static constexpr int kButtons=10;
    static constexpr int kMaxViews=9999;
    static constexpr std::size_t kNoFocus=static_cast<std::size_t>(-1);
    struct Arrangement {
        std::array<WindowT,Cells> windows{};
        std::array<PoolT,Cells> pools{};
        std::array<ViewFrame,Cells> frames{};
        std::array<PoolGridShape,Cells> pool_grids{};
        std::array<WindowPersistentOptions,Cells> options{};
        std::size_t focus=kNoFocus;
        // Stored Stage display mode for this screen. Camera/gesture state is runtime-only.
        bool stage_3d=false;
        bool stage_scenery_visible=false;
        bool stage_wireframe=false;
        std::optional<StageCamera> stage_camera;
        bool operator==(const Arrangement&) const = default;
        [[nodiscard]] bool valid() const {
            if(focus!=kNoFocus&&focus>=Cells)return false;
            return std::all_of(frames.begin(),frames.end(),[](const auto& frame){return frame.valid();})&&
                   std::all_of(pool_grids.begin(),pool_grids.end(),[](auto shape){return shape.valid();})&&
                   std::all_of(options.begin(),options.end(),[](const auto& option){return option.valid();})&&
                   (!stage_camera||valid_stage_camera(*stage_camera));
        }
    };
    using ScreenSet=std::map<int,Arrangement>; // one through Screens (public UI screen keys)
    struct View {
        int id=0;
        std::string name;
        ScreenSet screens;
        std::optional<ViewThumbnail> thumbnail;
        bool operator==(const View&) const = default;
    };

    // Save into a pool tile. Overwriting is explicit and all buttons referencing
    // this ID then recall the replacement snapshot.
    bool store_view(int id,std::string name,ScreenSet screens,bool overwrite=false) {
        if(id<=0||id>kMaxViews||!valid_screens(screens)||!valid_name(name)||
           (!overwrite&&views_.count(id)))return false;
        if(name.empty())name="View "+std::to_string(id);
        views_.insert_or_assign(id,View{id,std::move(name),std::move(screens),{}});
        return true;
    }
    [[nodiscard]] int next_free_id() const {
        for(int id=1;id<=kMaxViews;++id)if(!views_.count(id))return id;
        return 0;
    }
    bool set_thumbnail(int id,ViewThumbnail thumbnail) {
        auto it=views_.find(id);if(it==views_.end())return false;
        it->second.thumbnail=std::move(thumbnail);return true;
    }
    [[nodiscard]] std::optional<int> create_view(std::string name,ScreenSet screens) {
        for(int id=1;id<=kMaxViews;++id)if(!views_.count(id)){
            if(!store_view(id,std::move(name),std::move(screens)))return {};
            return id;
        }
        return {};
    }
    // Storing on a new button creates the next empty view-pool entry. Replacing
    // an occupied assignment requires explicit approval; the old pool object
    // still exists and any other assigned buttons stay untouched.
    [[nodiscard]] std::optional<int> store_button(int screen,int slot,std::string name,
                                                   ScreenSet screens,bool replace_assignment=false) {
        if(!valid_button(screen,slot)||(!replace_assignment&&button_id(screen,slot)))return {};
        auto id=create_view(std::move(name),std::move(screens));
        if(id)assign_button(screen,slot,*id,true);
        return id;
    }
    bool assign_button(int screen,int slot,int id,bool replace_assignment=false) {
        if(!valid_button(screen,slot)||!views_.count(id))return false;
        auto& current=buttons_[static_cast<std::size_t>(screen-1)][static_cast<std::size_t>(slot-1)];
        if(current&&current!=id&&!replace_assignment)return false;
        current=id;
        return true;
    }
    [[nodiscard]] int button_id(int screen,int slot) const {
        if(!valid_button(screen,slot))return 0;
        return buttons_[static_cast<std::size_t>(screen-1)][static_cast<std::size_t>(slot-1)];
    }
    [[nodiscard]] const View* find(int id) const {
        const auto it=views_.find(id);
        return it==views_.end()?nullptr:&it->second;
    }
    [[nodiscard]] const View* recall_button(int screen,int slot) const {return find(button_id(screen,slot));}
    [[nodiscard]] const std::map<int,View>& views() const {return views_;}
    bool rename_view(int id,std::string name) {
        auto it=views_.find(id);
        if(it==views_.end()||name.empty()||!valid_name(name))return false;
        it->second.name=std::move(name);
        return true;
    }
    bool unassign_button(int screen,int slot) {
        if(!button_id(screen,slot))return false;
        buttons_[static_cast<std::size_t>(screen-1)][static_cast<std::size_t>(slot-1)]=0;
        return true;
    }
    bool delete_view(int id) {
        if(!views_.erase(id))return false;
        for(auto& screen:buttons_)for(auto& assigned:screen)if(assigned==id)assigned=0;
        return true;
    }
    void clear() {views_.clear();buttons_={};}

private:
    static bool valid_button(int screen,int slot){
        return screen>=1&&static_cast<std::size_t>(screen)<=Screens&&slot>=1&&slot<=kButtons;
    }
    static bool valid_name(const std::string& name){
        if(name.size()>128)return false;
        for(unsigned char c:name)if(c<32||c==127)return false;
        return true;
    }
    static bool valid_screens(const ScreenSet& screens){
        if(screens.empty())return false;
        for(const auto& [screen,arr]:screens)
            if(screen<1||static_cast<std::size_t>(screen)>Screens||!arr.valid())return false;
        return true;
    }
    std::map<int,View> views_;
    std::array<std::array<int,kButtons>,Screens> buttons_{};
};
} // namespace gma2port

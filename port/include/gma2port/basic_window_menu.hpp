#pragma once
#include "gma2port/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace gma2port {
// From the official grandMA2 3.9 Create Basic Window catalog (key_windows.html).
// A null command is a visibly unavailable original item, never a fake popup.
enum class BasicWindowTab : std::size_t { Sheets, Pools, Presets, Playbacks, Other, System, Count };
struct BasicWindowItem { std::string_view label; const char* type; };
inline constexpr std::array<std::string_view,6> basic_window_tabs =
    {"Sheets","Pools","Presets","Playbacks","Other","System"};
inline constexpr BasicWindowItem basic_sheets[] = {
    {"Channel","Channel Sheet"},{"DMX","DMX"},{"Fixture","Fixture Sheet"},
    {"Sequence\nContent",nullptr},{"Sequence\nExecutor","Cue Sheet"},{"Sequence\nTracking",nullptr},{"RDM",nullptr}};
inline constexpr BasicWindowItem basic_pools[] = {
    {"Camera",nullptr},{"Effects","Effect"},{"Filters",nullptr},{"Forms",nullptr},{"Groups","Group Grid"},
    {"Images",nullptr},{"Layout",nullptr},{"Macros","Macro"},{"Masks",nullptr},{"MAtricks",nullptr},
    {"Pages\nChannel",nullptr},{"Pages\nExecutor",nullptr},{"Sequence","Sequence"},{"Timecode",nullptr},
    {"Timecode Slots",nullptr},{"Timer","Timer"},{"Views","View Pool"},{"Universes",nullptr},{"Worlds",nullptr}};
inline constexpr BasicWindowItem basic_presets[] = {
    {"Dynamic","Preset Dynamic"},{"All","Preset All"},{"1 Dimmer","Preset Dimmer"},{"2 Position","Preset Position"},{"3 Gobo","Preset Gobo"},
    {"4 Color","Preset Color"},{"5 Beam","Preset Beam"},{"6 Focus","Preset Focus"},{"7 Control","Preset Control"},{"8 Shapers","Preset Shapers"},{"9 Video","Preset Video"}};
inline constexpr BasicWindowItem basic_playbacks[] = {
    {"Action\nButtons","Action Buttons"},{"Playback\nBig","Playback Big"},{"Playback\nSmall","Playback Small"},
    {"Running\nEffects",nullptr},{"Running\nPlaybacks",nullptr}};
inline constexpr BasicWindowItem basic_other[] = {
    {"Agenda",nullptr},{"CITP Video\nViewer",nullptr},{"Clock",nullptr},{"Color Picker",nullptr},
    {"Command\nFilter",nullptr},{"Command\nSection",nullptr},{"Command\nWing Bar",nullptr},{"Encoder Bar",nullptr},
    {"Info",nullptr},{"Layout View",nullptr},{"Masters",nullptr},{"Sequence Info",nullptr},{"Smart",nullptr},
    {"Stage","Stage"},{"Timecode\nView",nullptr},{"VPU Pixel\nMapper View",nullptr}};
inline constexpr BasicWindowItem basic_system[] = {
    {"Command Line","Command Feedback"},{"Desk Status",nullptr},{"Help",nullptr},{"Message\nCenter",nullptr},
    {"Network\nDimmer",nullptr},{"Performance",nullptr},{"Plugins",nullptr},{"Sound Input",nullptr},{"System\nMonitor",nullptr}};
inline constexpr std::span<const BasicWindowItem> basic_window_items(BasicWindowTab tab) {
    switch(tab) {
    case BasicWindowTab::Sheets:return basic_sheets;
    case BasicWindowTab::Pools:return basic_pools;
    case BasicWindowTab::Presets:return basic_presets;
    case BasicWindowTab::Playbacks:return basic_playbacks;
    case BasicWindowTab::Other:return basic_other;
    case BasicWindowTab::System:return basic_system;
    default:return {};
    }
}
struct BasicWindowMenuLayout {
    Rect box,title,clear,close,notice;
    std::array<Rect,6> tabs{};
    std::array<Rect,20> items{};
};
inline BasicWindowMenuLayout basic_window_menu_layout(Rect host) {
    BasicWindowMenuLayout l;
    if(host.w<120 || host.h<110) return l;
    // Screen 4, 1348 x 793 client: the complete menu is 699 x 373,
    // centred in its host (which includes the ten View slots). Scale the
    // entire dialog with viewport height and constrain it to a narrow host.
    // The title, tabs and controls remain exactly the same geometry for hits.
    const int w=std::min(host.w-8,static_cast<int>(static_cast<long long>(host.h)*699/793));
    const int h=std::min(host.h-8,static_cast<int>(static_cast<long long>(w)*373/699));
    const int x=host.x+(host.w-w)/2,y=host.y+(host.h-h)/2;
    const auto at=[](int n,int size,int basis){return static_cast<int>((static_cast<long long>(n)*size+basis/2)/basis);};
    auto r=[&](int a,int b,int c,int d){
        return Rect{x+at(a,w,699),y+at(b,h,373),
                    at(a+c,w,699)-at(a,w,699),at(b+d,h,373)-at(b,h,373)};
    };
    l.box={x,y,w,h};l.title=r(0,0,516,35);l.clear=r(517,0,112,35);l.close=r(630,0,69,35);
    for(int i=0;i<6;++i) {
        const int x0=i*699/6,x1=(i+1)*699/6;
        l.tabs[static_cast<std::size_t>(i)]=r(x0,37,x1-x0-1,39);
    }
    for(int i=0;i<20;++i)l.items[static_cast<std::size_t>(i)]=r(23+(i%5)*133,98+(i/5)*66,122,55);
    l.notice=r(8,355,683,16);
    return l;
}
inline int basic_window_tab_at(const BasicWindowMenuLayout& l,int x,int y) {
    for(std::size_t i=0;i<l.tabs.size();++i) if(l.tabs[i].contains(x,y))return static_cast<int>(i);
    return -1;
}
inline int basic_window_item_at(const BasicWindowMenuLayout& l,BasicWindowTab tab,int x,int y) {
    const auto items=basic_window_items(tab);
    for(std::size_t i=0;i<items.size();++i)if(l.items[i].contains(x,y))return static_cast<int>(i);
    return -1;
}
} // namespace gma2port

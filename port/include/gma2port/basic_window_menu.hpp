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
    const int w=std::min(600,host.w-8),h=std::min(325,host.h-8);
    const int x=host.x+(host.w-w)/2,y=host.y+(host.h-h)/2;
    auto r=[&](int a,int b,int c,int d){return Rect{x+a*w/600,y+b*h/325,c*w/600,d*h/325};};
    l.box={x,y,w,h};l.title=r(0,0,440,31);l.clear=r(441,0,97,31);l.close=r(539,0,61,31);
    for(int i=0;i<6;++i)l.tabs[static_cast<std::size_t>(i)]=r(i*100,32,99,36);
    for(int i=0;i<20;++i)l.items[static_cast<std::size_t>(i)]=r(20+(i%5)*114,86+(i/5)*57,105,49);
    l.notice=r(8,309,584,15);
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

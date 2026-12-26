#pragma once
#include "gma2port/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace gma2port {
// Single catalog shared by Create Basic Window and native View import.
// A null command remains a visibly unavailable original item, never a fake
// popup. A nonzero native_type is an independently verified serialized
// discriminator for this *specific* menu item, not an abbreviation guess.
enum class BasicWindowTab : std::size_t { Sheets, Pools, Presets, Playbacks, Other, System, Count };
constexpr std::uint32_t native_window_fourcc(char a,char b,char c,char d) {
    return (std::uint32_t(static_cast<unsigned char>(a))<<24)|
           (std::uint32_t(static_cast<unsigned char>(b))<<16)|
           (std::uint32_t(static_cast<unsigned char>(c))<<8)|
           std::uint32_t(static_cast<unsigned char>(d));
}
struct BasicWindowItem {
    std::string_view label;
    const char* type;
    std::uint32_t native_type=0;
    // A real local creation route is not proof its native serialized data
    // can be imported. Keep the known discriminator without projecting a
    // misleading widget where the required native namespace is unavailable.
    bool native_ready=true;
};
inline constexpr std::array<std::string_view,6> basic_window_tabs =
    {"Sheets","Pools","Presets","Playbacks","Other","System"};
inline constexpr BasicWindowItem basic_sheets[] = {
    {"Channel","Channel Sheet",native_window_fourcc('C','H','A','N')},{"DMX","DMX",native_window_fourcc('D','M','X',' ')},{"Fixture","Fixture Sheet",native_window_fourcc('O','U','T','P')},
    {"Sequence\nContent","Sequence Content",native_window_fourcc('F','C','O','N')},{"Sequence\nExecutor","Cue Sheet",native_window_fourcc('E','X','E','C')},{"Sequence\nTracking","Sequence Tracking",native_window_fourcc('T','R','A','C')},{"RDM","RDM",0x52444d56u,true}};
inline constexpr BasicWindowItem basic_pools[] = {
    {"Camera Pool","Camera Pool",0x43414d50u,true},{"Effects","Effect",native_window_fourcc('E','N','G','I')},{"Filters","Filters",0x46494c54u,true},{"Forms","Forms",0x464f524du,true},{"Groups","Group Grid",native_window_fourcc('G','R','O','U')},
    {"Images","Images",0x494d4750u,true},{"Layout Pool","Layout Pool",native_window_fourcc('L','A','Y','P')},{"Macros","Macro",native_window_fourcc('M','A','C','R')},{"Masks","Masks",0x5346494cu,true},{"MAtricks","MAtricks",0x4d415458u,true},
    {"Pages\nChannel","Pages Channel",0x50414743u,true},{"Pages\nExec","Pages Exec",0x50414745u,true},{"Sequence","Sequence",native_window_fourcc('S','E','Q','U')},{"Timecode Pool","Timecode Pool",0x54434f44u,true},
    {"Timecode Slots\nPool","Timecode Slots Pool",0x54435350u,true},{"Timer","Timer",0x54494d50u,true},{"Views","View Pool",native_window_fourcc('V','I','E','W')},{"Universes","Universes",0x444d5850u,true},{"Worlds","Worlds",0x57454c54u,true}};
inline constexpr BasicWindowItem basic_presets[] = {
    {"Dynamic","Preset Dynamic",0x505245ffu},{"All","Preset All",0x50524500u},{"1 Dimmer","Preset Dimmer",0x50524501u},{"2 Position","Preset Position",0x50524502u},{"3 Gobo","Preset Gobo",0x50524503u},
    {"4 Color","Preset Color",0x50524504u},{"5 Beam","Preset Beam",0x50524505u},{"6 Focus","Preset Focus",0x50524506u},{"7 Control","Preset Control",0x50524507u},{"8 Shapers","Preset Shapers",0x50524508u},{"9 Video","Preset Video",0x50524509u}};
inline constexpr BasicWindowItem basic_playbacks[] = {
    {"Action\nButtons","Action Buttons",0x42555454u},{"Playback\nBig","Playback Big",0x504c4159u},{"Playback\nSmall","Playback Small",0x57494e47u},
    {"Running\nEffects","Running Effects",0x52454646u},{"Running\nPlaybacks","Running Playbacks",0x454f4646u}};
inline constexpr BasicWindowItem basic_other[] = {
    {"Agenda","Agenda",0x4147454eu,true},{"CITP Video\nViewer","CITP Video Viewer",0x43495450u,true},{"Clock","Clock",native_window_fourcc('U','H','R',' ')},{"Color Picker","Color Picker",native_window_fourcc('C','O','L','W')},
    {"Command\nFilter","Command Filter",0x4346494cu,true},{"Command\nSection","Command Section",native_window_fourcc('C','S','E','C')},{"Command\nWing Bar","Command Wing Bar",native_window_fourcc('C','B','A','R')},{"Encoder Bar","Encoder Bar",native_window_fourcc('E','B','A','R')},
    {"Info","Info",native_window_fourcc('S','I','N','F')},{"Layout View","Layout View",native_window_fourcc('L','A','Y','O')},{"Masters","Masters",native_window_fourcc('E','G','R','M'),true},{"Sequence Info","Sequence Info",native_window_fourcc('I','N','F','O')},{"Smart","Smart",0x534d4152u,true},
    {"Stage","Stage",native_window_fourcc('S','T','G','E')},{"Timecode\nView","Timecode View",0x54434456u,true},{"VPU Pixel\nMapper View","VPU Pixel Mapper View",0x504d4745u,true}};
inline constexpr BasicWindowItem basic_system[] = {
    {"Command Line","Command Feedback",0x434f4e53u},{"Desk Status","Desk Status",0x53544154u},{"Help","Help",0x484c5056u,true},{"Message\nCenter","Message Center",0x53544157u},
    {"Network\nDimmer","Network Dimmer",0x454e4450u,true},{"Performance","Performance",0x50455246u},{"Plugins","Plugins",0x53435249u,true},{"Sound Input","Sound Input",0x534f554eu,true},{"System\nMonitor","System Monitor",0x44425547u}};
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
// Returns a catalog item even if its native identity is verified but its
// actual renderer/backend has not been implemented yet. Unknown type words
// remain unknown; code zero is never a native identity.
inline constexpr const BasicWindowItem* basic_window_from_native_type(std::uint32_t code) {
    if(code==0)return nullptr;
    for(std::size_t tab=0;tab<static_cast<std::size_t>(BasicWindowTab::Count);++tab)
        for(const auto& item:basic_window_items(static_cast<BasicWindowTab>(tab)))
            if(item.native_type==code)return &item;
    return nullptr;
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

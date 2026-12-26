#pragma once

// Independent Stage6 per-cell state. Shared show models and external source
// caches deliberately do not belong here; only window presentation state does.
#include "gma2port/agenda_window.hpp"
#include "gma2port/device_windows.hpp"
#include "gma2port/image_pool.hpp"
#include "gma2port/master_window.hpp"
#include "gma2port/media_preview.hpp"
#include "gma2port/native_widget_settings.hpp"
#include "gma2port/channel_pages.hpp"
#include "gma2port/plugin_pool.hpp"
#include "gma2port/timer_pool_window.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <tuple>

namespace gma2port {

// Raw LAYO class237 provenance is independent of the operator's subsequent
// local LayoutViewSettings::linked_layout. A local manual rebind does not
// erase or rewrite what the source contained.
enum class NativeLayoutAuthority { None,Unavailable,Selected,Fixed,UnknownFixed };
struct NativeLayoutPresentation {
    NativeLayoutAuthority authority=NativeLayoutAuthority::None;
    std::optional<std::array<std::uint32_t,9>> raw_words;
    bool operator==(const NativeLayoutPresentation&)const=default;
    [[nodiscard]] bool valid()const{
        if(authority==NativeLayoutAuthority::None)return !raw_words;
        if(authority==NativeLayoutAuthority::Unavailable)return true;
        if(!raw_words)return false;
        constexpr std::array<std::uint32_t,9> measured{24,63536,0,0,191,2,0,0,0};
        for(std::size_t i=0;i<measured.size();++i)if(i!=3&&(*raw_words)[i]!=measured[i])return false;
        const auto target=(*raw_words)[3];
        if(authority==NativeLayoutAuthority::Selected)return target==0xffffffffu;
        if(authority==NativeLayoutAuthority::Fixed)return target==0;
        return authority==NativeLayoutAuthority::UnknownFixed&&target!=0&&target!=0xffffffffu;
    }
    [[nodiscard]] int initial_native_link()const{
        return authority==NativeLayoutAuthority::Selected&&valid()?0:authority==NativeLayoutAuthority::Fixed&&valid()?1:-1;
    }
};
[[nodiscard]] inline NativeLayoutPresentation native_layout_presentation(const std::optional<NativeLayoutWidgetSettings>& source){
    NativeLayoutPresentation out;out.authority=NativeLayoutAuthority::Unavailable;
    if(!source)return out;
    out.raw_words=source->raw_words;
    switch(source->link){
      case NativeLayoutWidgetSettings::Link::Selected:out.authority=NativeLayoutAuthority::Selected;break;
      case NativeLayoutWidgetSettings::Link::Fixed:
        if(source->fixed_slot==1)out.authority=NativeLayoutAuthority::Fixed;
        break;
      case NativeLayoutWidgetSettings::Link::UnknownFixed:out.authority=NativeLayoutAuthority::UnknownFixed;break;
      case NativeLayoutWidgetSettings::Link::Unavailable:break;
    }
    // Never trust a claimed link without its exact adjacent raw evidence.
    if(!out.valid()||(out.raw_words&&source->raw_target!=(*out.raw_words)[3]))out.authority=NativeLayoutAuthority::Unavailable;
    return out;
}
struct Stage6PersistentOptions {
    RdmWindowSettings rdm;
    NdpWindowSettings ndp;
    AgendaMode agenda_mode=AgendaMode::Week;
    std::optional<AgendaDate> agenda_date;
    bool agenda_all=false;
    unsigned citp_requested_fps=15;
    unsigned pixel_area=0,pixel_output=0;
    bool pixel_grid=false,pixel_areas_outputs=true,pixel_move=false;
    MasterWindowTab master_tab=MasterWindowTab::Group;
    NativeLayoutPresentation native_layout;
    bool timer_start_stop=false;
    [[nodiscard]] bool valid()const{
        const auto am=static_cast<int>(agenda_mode),mt=static_cast<int>(master_tab);
        return rdm.valid()&&ndp.valid()&&am>=0&&am<=3&&(!agenda_date||agenda_date_valid(*agenda_date))&&
            (citp_requested_fps==5||citp_requested_fps==10||citp_requested_fps==15||citp_requested_fps==20||citp_requested_fps==30)&&
            pixel_area<=PixelMapperStore::max_areas&&pixel_output<=PixelMapperStore::max_outputs&&(!pixel_output||pixel_area)&&mt>=0&&mt<=3&&native_layout.valid();
    }
    bool operator==(const Stage6PersistentOptions& other)const{
        return std::tie(rdm.filter,rdm.section,rdm.sort,rdm.ascending,rdm.dynamic_sort,ndp.view,ndp.readout,
                        agenda_mode,agenda_date,agenda_all,citp_requested_fps,pixel_area,pixel_output,pixel_grid,
                        pixel_areas_outputs,pixel_move,master_tab,native_layout,timer_start_stop)==
            std::tie(other.rdm.filter,other.rdm.section,other.rdm.sort,other.rdm.ascending,other.rdm.dynamic_sort,
                     other.ndp.view,other.ndp.readout,other.agenda_mode,other.agenda_date,other.agenda_all,
                     other.citp_requested_fps,other.pixel_area,other.pixel_output,other.pixel_grid,
                     other.pixel_areas_outputs,other.pixel_move,other.master_tab,other.native_layout,other.timer_start_stop);
    }
};

// Independently scoped pane state. SoundInputModel, ImagePoolStore,
// PluginPoolStore, AgendaStore, PixelMapperStore, MediaFrameHub,
// DeviceSnapshotStore, ChannelPageStore and masters/timers stay actual
// shared model/cache owners. No copied audio stream, source command or
// device connection is serialized into a View.
struct Stage6WindowState {
    RdmWindowState rdm;
    NdpWindowState ndp;
    AgendaWindowState agenda;
    CitpViewerState citp;
    PixelMapperWindowState pixel;
    MasterWindowState master;
    ImagePoolWindowState image;
    PluginPoolWindowState plugin;
    ChannelPageWindowState channel_page; // scroll only; actual selected channel page is global
    NativeLayoutPresentation native_layout;
    TimerPoolWindowState timer;
    [[nodiscard]] Stage6PersistentOptions persistent()const{
        return {rdm.settings,ndp.settings,agenda.mode,agenda.date,agenda.all,citp.requested_fps,pixel.area,pixel.output,
            pixel.grid,pixel.areas_outputs,pixel.move,master.tab,native_layout,timer.start_stop};
    }
    // Recall a local view presentation. Source identities/generations, media
    // frames, transport, selected discovered UID, dimMA path, uncommitted
    // agenda/pixel edits, pool copy and scroll state are NEVER recalled here.
    void restore(const Stage6PersistentOptions& saved){
        *this={};
        if(!saved.valid())return;
        rdm.settings=saved.rdm;ndp.settings=saved.ndp;agenda.mode=saved.agenda_mode;agenda.date=saved.agenda_date;
        agenda.all=saved.agenda_all;citp.requested_fps=saved.citp_requested_fps;
        pixel.area=saved.pixel_area;pixel.output=saved.pixel_output;pixel.grid=saved.pixel_grid;
        pixel.areas_outputs=saved.pixel_areas_outputs;pixel.move=saved.pixel_move;master.tab=saved.master_tab;native_layout=saved.native_layout;timer.start_stop=saved.timer_start_stop;
    }
    // Leaving an actual physical host cancels editors/armed copy operations;
    // independent observed panes keep their own harmless scroll/selection and
    // local authorized media view while the host stays alive. A View recall,
    // New or Load must call restore/reset instead, not this focus-switch helper.
    void cancel_transient(){
        rdm.menu=-1;agenda.cancel_transient();agenda.edit_slot=0;agenda.edit_revision=0;agenda.draft={};
        pixel.cancel_editor();pixel.setup=false;pixel.edit_revision=0;pixel.draft_area={};pixel.draft_output={};
        citp.options=false;image.cancel_transient();plugin.copy_source.reset();timer.cancel_transient();
    }
    // References saved in a local View are merely authored geometry IDs.
    // Missing current show objects never select a different item by position.
    void resolve_authored_pixel_references(const PixelMapperStore& store){
        if(pixel.area&&!store.area(pixel.area)){pixel.area=0;pixel.output=0;}
        else if(pixel.output&&(!pixel.area||!store.output(pixel.area,pixel.output)))pixel.output=0;
    }
};

// Exact identity from the controlled original 3.9 Create Basic Window export.
// This is an identity catalogue, NOT evidence that any of the four native
// instance Data words encode a particular local mode. Native pane content
// is independently decoded by its own model. Until paired evidence exists,
// the per-instance settings stay visibly unavailable/opaque and the local
// presentation starts with independent defaults.
enum class Stage6NativeKind {
    None,Rdm,NetworkDimmer,SoundInput,PluginPool,Agenda,CitpViewer,PixelMapper,
    Masters,Images,ChannelPages,TimerPool
};
enum class Stage6NativeSettingsAuthority { NotStage6, Missing, Uninterpreted };
[[nodiscard]] constexpr Stage6NativeKind stage6_native_kind(std::uint32_t type){
    switch(type){
    case 0x52444d56u:return Stage6NativeKind::Rdm;             // RDMV
    case 0x454e4450u:return Stage6NativeKind::NetworkDimmer;   // ENDP
    case 0x534f554eu:return Stage6NativeKind::SoundInput;      // SOUN
    case 0x53435249u:return Stage6NativeKind::PluginPool;      // SCRI
    case 0x4147454eu:return Stage6NativeKind::Agenda;         // AGEN
    case 0x43495450u:return Stage6NativeKind::CitpViewer;      // CITP
    case 0x504d4745u:return Stage6NativeKind::PixelMapper;    // PMGE
    case 0x4547524du:return Stage6NativeKind::Masters;        // EGRM
    case 0x494d4750u:return Stage6NativeKind::Images;         // IMGP
    case 0x50414743u:return Stage6NativeKind::ChannelPages;   // PAGC
    case 0x54494d50u:return Stage6NativeKind::TimerPool;       // TIMP
    default:return Stage6NativeKind::None;
    }
}
[[nodiscard]] inline Stage6NativeSettingsAuthority stage6_native_settings_authority(
    std::uint32_t type,const std::optional<std::array<std::uint32_t,4>>& raw_data){
    if(stage6_native_kind(type)==Stage6NativeKind::None)return Stage6NativeSettingsAuthority::NotStage6;
    // Even an all-zero controlled Data tuple does not prove which fields
    // vary with every option, so retain it losslessly in WindowPersistentOptions
    // and do not mark it as semantic evidence or initialize state from it.
    return raw_data?Stage6NativeSettingsAuthority::Uninterpreted:Stage6NativeSettingsAuthority::Missing;
}
[[nodiscard]] constexpr std::string_view stage6_native_settings_notice(Stage6NativeSettingsAuthority authority){
    switch(authority){
    case Stage6NativeSettingsAuthority::Missing:return "Native window options unavailable; local presentation defaults";
    case Stage6NativeSettingsAuthority::Uninterpreted:return "Native window options not interpreted; local presentation only";
    default:return {};
    }
}

} // namespace gma2port

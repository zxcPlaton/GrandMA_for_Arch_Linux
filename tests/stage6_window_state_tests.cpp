#include "gma2port/stage6_window_state_io.hpp"
#include <cassert>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
using namespace gma2port;

namespace {
Stage6PersistentOptions custom(){
    Stage6PersistentOptions o;o.rdm.filter=RdmFilter::AlertsWarnings;o.rdm.section=RdmSection::Sensors;
    o.rdm.sort=RdmColumn::Uid;o.rdm.ascending=false;
    o.rdm.dynamic_sort=RdmDynamicColumn{RdmDynamicColumn::Kind::Sensor,230,0};
    o.ndp.view=NdpView::Log;o.ndp.readout=NdpReadout::Consumption;
    o.agenda_mode=AgendaMode::Month;o.agenda_date=AgendaDate{2028,2,29};o.agenda_all=true;
    o.citp_requested_fps=20;o.pixel_area=5;o.pixel_output=7;o.pixel_grid=true;
    o.pixel_areas_outputs=false;o.pixel_move=true;o.master_tab=MasterWindowTab::Playback;o.timer_start_stop=true;
    assert(o.valid());return o;
}
std::string encode(const Stage6PersistentOptions& o){std::stringstream out;assert(write_stage6_window_options(out,o));return out.str();}
void codec(){
    const auto o=custom();const auto encoded=encode(o);
    assert(encoded==" s6 3 3 2 5 0 1 1 230 0 2 3 1 1 2028 2 29 1 20 5 7 1 0 1 3 0 0 1");
    Stage6PersistentOptions dest;std::istringstream read(encoded);assert(read_stage6_window_options(read,dest)&&dest==o);
    auto legacy2=encoded;legacy2.replace(legacy2.find("s6 3"),4,"s6 2");legacy2.resize(legacy2.size()-2);
    auto old_expected=o;old_expected.timer_start_stop=false;std::istringstream v2(legacy2);assert(read_stage6_window_options(v2,dest)&&dest==old_expected);
    auto legacy=legacy2;legacy.replace(legacy.find("s6 2"),4,"s6 1");legacy.resize(legacy.size()-4);
    std::istringstream v1(legacy);assert(read_stage6_window_options(v1,dest)&&dest==old_expected);
    const Stage6PersistentOptions defaults;std::istringstream old(encode(defaults));assert(read_stage6_window_options(old,dest)&&dest==defaults);
    auto with_pid=o;with_pid.rdm.dynamic_sort=RdmDynamicColumn{RdmDynamicColumn::Kind::Parameter,0xF123u,0x0102u};
    std::istringstream pid(encode(with_pid));assert(read_stage6_window_options(pid,dest)&&dest==with_pid);
    auto reject=[&](std::string s){auto before=dest;std::istringstream in(s);assert(!read_stage6_window_options(in,dest)&&dest==before);};
    reject("");reject(encoded+" extra");reject(encoded+std::string(512,' '));reject(std::string(300,' ')+encoded);
    reject(encoded.substr(0,encoded.rfind(' ')));reject(" s6 4"+encoded.substr(5));reject(" s6 03"+encoded.substr(5));
    std::vector<std::string> tokens;std::istringstream fields(encoded);for(std::string s;fields>>s;)tokens.push_back(s);
    assert(tokens.size()==28);
    auto mutate=[&](std::size_t i,std::string bad){auto parts=tokens;parts[i+2]=std::move(bad);std::string s;for(const auto& part:parts)s+=' '+part;reject(std::move(s));};
    mutate(0,"5");mutate(0,"-1");mutate(0,"03");mutate(2,"10");mutate(3,"2");mutate(4,"0");mutate(5,"2");
    mutate(6,"4294967296");mutate(6,"256");mutate(7,"1");mutate(8,"3");mutate(9,"4");mutate(10,"4");
    mutate(11,"0");mutate(12,"2027");mutate(13,"13");mutate(14,"0");mutate(15,"2");mutate(16,"17");
    mutate(17,"0");mutate(18,"129");mutate(19,"2");mutate(20,"-0");mutate(21,"true");mutate(22,"4");mutate(23,"5");mutate(23,"2");mutate(24,"1");mutate(25,"2");
    auto provenance=o;provenance.native_layout={NativeLayoutAuthority::Selected,std::array<std::uint32_t,9>{24,63536,0,0xffffffffu,191,2,0,0,0}};
    std::istringstream source(encode(provenance));assert(read_stage6_window_options(source,dest)&&dest==provenance);
    assert(dest.native_layout.initial_native_link()==0);
    auto unknown=provenance;unknown.native_layout.authority=NativeLayoutAuthority::UnknownFixed;(*unknown.native_layout.raw_words)[3]=91;
    std::istringstream unknown_in(encode(unknown));assert(read_stage6_window_options(unknown_in,dest)&&dest==unknown&&dest.native_layout.initial_native_link()==-1);
    auto false_claim=encode(unknown);const auto authority=false_claim.rfind(" 4 1 24 ");assert(authority!=std::string::npos);false_claim.replace(authority,8," 2 1 24 ");reject(false_claim);
    auto invalid=o;invalid.citp_requested_fps=17;std::ostringstream untouched;untouched<<"sentinel";
    assert(!write_stage6_window_options(untouched,invalid)&&untouched.str()=="sentinel");
    std::cout<<"ok: canonical v3 Stage6 suffix (v1/v2 migration), strict bounds/version/grammar, sparse IDs/leap date, transactional rejection\n";
}
void runtime(){
    const auto o=custom();Stage6WindowState state;state.restore(o);
    assert(state.persistent()==o);
    state.rdm.selected=RdmUid{0x4242,7};state.rdm.first_row=99;state.rdm.menu=1;state.ndp.location={2,1,1,1};
    state.agenda.selected=8;state.agenda.scroll=10;state.agenda.editing=true;state.agenda.input="draft";state.agenda.edit_slot=8;state.agenda.edit_revision=99;
    state.agenda.draft.info="draft only";state.citp.source=9;state.citp.source_generation=123;state.citp.running=true;state.citp.options=true;state.citp.held=MediaFrame{};
    state.pixel.source=10;state.pixel.source_generation=124;state.pixel.setup=true;state.pixel.editing=PixelEditKind::Output;state.pixel.input="unsafe draft";
    state.pixel.edit_revision=78;state.pixel.draft_output.name="draft only";
    state.timer.first_slot=8;state.timer.options=true;state.timer.editor=TimerPoolEditor{};
    state.image.first_slot=2;state.image.copy_source=4;state.plugin.first_slot=3;state.plugin.copy_source=6;state.master.first=7;state.channel_page.first_slot=9;
    const auto persistent=state.persistent();assert(persistent==o);
    state.cancel_transient();
    assert(!state.agenda.editing&&state.agenda.draft.info.empty()&&!state.agenda.edit_revision&&!state.pixel.setup&&state.pixel.editing==PixelEditKind::None&&state.pixel.draft_output.name.empty());
    assert(!state.image.copy_source&&!state.plugin.copy_source&&state.rdm.menu==-1&&!state.citp.options&&!state.timer.options&&!state.timer.editor&&state.timer.first_slot==8&&state.timer.start_stop);
    assert(state.rdm.selected&&state.rdm.first_row==99&&state.ndp.location.depth()==4&&state.citp.running&&state.citp.source==9&&state.citp.held);
    assert(state.image.first_slot==2&&state.plugin.first_slot==3&&state.master.first==7&&state.channel_page.first_slot==9);
    state.restore(persistent);
    assert(!state.rdm.selected&&!state.rdm.first_row&&!state.ndp.location.depth()&&!state.agenda.selected&&!state.agenda.editing&&!state.agenda.edit_revision);
    assert(!state.citp.source&&!state.citp.source_generation&&!state.citp.running&&!state.citp.held&&!state.citp.options);
    assert(!state.pixel.source&&!state.pixel.source_generation&&!state.pixel.setup&&state.pixel.editing==PixelEditKind::None&&!state.pixel.edit_revision);
    assert(state.image.first_slot==1&&state.plugin.first_slot==1&&!state.master.first&&state.channel_page.first_slot==1&&state.timer.first_slot==1&&state.timer.start_stop&&!state.timer.editor&&!state.timer.options);
    assert(state.persistent()==o);
    PixelMapperStore store;assert(store.add_area(5).ok);PixelOutput output;output.id=7;assert(store.add_output(5,output).ok);
    state.resolve_authored_pixel_references(store);assert(state.pixel.area==5&&state.pixel.output==7);
    assert(store.erase_output(5,7).ok);assert(store.add_output(5,PixelOutput{8,"Other"}).ok);
    state.resolve_authored_pixel_references(store);assert(state.pixel.area==5&&!state.pixel.output);
    assert(store.erase_area(5).ok);assert(store.add_area(6).ok);state.resolve_authored_pixel_references(store);assert(!state.pixel.area&&!state.pixel.output);
    auto invalid=o;invalid.pixel_area=0;state.restore(invalid);assert(state.persistent()==Stage6PersistentOptions{}&&!state.citp.running);
    std::cout<<"ok: host-local observation state, cancel editor, view recall revokes media/source runtime, sparse authored references never substitute\n";
}
void native_guard(){
    constexpr std::array<std::pair<std::uint32_t,Stage6NativeKind>,11> ids{{
        {0x52444d56u,Stage6NativeKind::Rdm},{0x454e4450u,Stage6NativeKind::NetworkDimmer},{0x534f554eu,Stage6NativeKind::SoundInput},
        {0x53435249u,Stage6NativeKind::PluginPool},{0x4147454eu,Stage6NativeKind::Agenda},{0x43495450u,Stage6NativeKind::CitpViewer},
        {0x504d4745u,Stage6NativeKind::PixelMapper},{0x4547524du,Stage6NativeKind::Masters},{0x494d4750u,Stage6NativeKind::Images},
        {0x50414743u,Stage6NativeKind::ChannelPages},{0x54494d50u,Stage6NativeKind::TimerPool}}};
    for(const auto& [id,kind]:ids){assert(stage6_native_kind(id)==kind);const std::optional<std::array<std::uint32_t,4>> absent;
        const std::optional<std::array<std::uint32_t,4>> raw=std::array<std::uint32_t,4>{0,0,0,0};
        const auto missing=stage6_native_settings_authority(id,absent),opaque=stage6_native_settings_authority(id,raw);
        assert(missing==Stage6NativeSettingsAuthority::Missing&&opaque==Stage6NativeSettingsAuthority::Uninterpreted);
        assert(!stage6_native_settings_notice(missing).empty()&&!stage6_native_settings_notice(opaque).empty()&&(*raw==std::array<std::uint32_t,4>{0,0,0,0}));}
    assert(stage6_native_kind(0x4c41594fu)==Stage6NativeKind::None);
    assert(stage6_native_settings_authority(0,std::array<std::uint32_t,4>{0,0,0,0})==Stage6NativeSettingsAuthority::NotStage6);
    assert(stage6_native_settings_notice(Stage6NativeSettingsAuthority::NotStage6).empty());
    const std::array<std::uint32_t,9> selected{24,63536,0,0xffffffffu,191,2,0,0,0};
    NativeLayoutWidgetSettings source;source.link=NativeLayoutWidgetSettings::Link::Selected;source.raw_words=selected;source.raw_target=selected[3];
    auto known=native_layout_presentation(source);assert(known.initial_native_link()==0&&known.raw_words==selected);
    source.link=NativeLayoutWidgetSettings::Link::Fixed;source.fixed_slot=1;(*source.raw_words)[3]=0;source.raw_target=0;
    known=native_layout_presentation(source);assert(known.initial_native_link()==1);
    source.fixed_slot=2;assert(native_layout_presentation(source).initial_native_link()==-1);
    source.link=NativeLayoutWidgetSettings::Link::UnknownFixed;(*source.raw_words)[3]=222;source.raw_target=222;
    known=native_layout_presentation(source);assert(known.initial_native_link()==-1&&known.authority==NativeLayoutAuthority::UnknownFixed);
    source.link=NativeLayoutWidgetSettings::Link::Selected;assert(native_layout_presentation(source).authority==NativeLayoutAuthority::Unavailable);
    assert(native_layout_presentation(std::nullopt).initial_native_link()==-1);
    std::cout<<"ok: exact controlled stage6 native Widget identities and independently measured LAYO links, missing/opaque per-instance raw Data never inferred\n";
}
}
int main(){codec();runtime();native_guard();std::cout<<"all stage6 window state tests passed\n";}

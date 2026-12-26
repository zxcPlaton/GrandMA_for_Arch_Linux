#include "gma2port/view_store_io.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
enum class Kind {Empty,Channel,Pool};
enum class Pool {Preset,Group,Macro};
using Store=ViewStore<Kind,Pool,6,6>;
constexpr auto window=[](int x){return x>=0&&x<=2;};
constexpr auto pool=[](int x){return x==0||x==1||x==2;};
int main(){
    Store store;
    Store::Arrangement a,b;
    a.windows[1]=Kind::Channel;
    a.frames[1]={0.123456789012345,0.2,0.5,0.6};
    a.focus=1;a.options[1].native_type=0x54524143;a.options[1].native_geometry={2,1,7,3,24,16,NativeCanvasAuthority::VirtualMinimum};a.options[1].sequence.link=SequenceSheetLink::NotLinked;a.options[1].sequence.executor_slot=15;a.options[1].sequence.cue_mode=SequenceCueMode::Manual;a.options[1].sequence.manual_cue=8;a.options[1].info_link=InfoLink::NotLinked;a.options[1].info_target=InfoObjectKey{InfoObjectKind::Cue,1,8};
    a.options[1].monitor.clock_mode=MonitorClockMode::Timer;a.options[1].monitor.timer_number=4;a.options[1].monitor.clock_label="Test clock";a.options[1].monitor.show_empty=false;a.options[1].layout.linked_layout=42;a.options[1].layout.auto_fit=false;a.options[1].layout.center_x=2.5;a.options[1].layout.zoom=.125;a.options[1].color.page=ColorWindowPage::RawFaders;a.options[1].color.linked=ColorWindowLink::Rgb;a.options[1].system.filters[2]="Error";a.options[1].system.performance_draw=true;a.options[1].native_data=std::array<std::uint32_t,4>{0xffffffffu,1,12,0};a.options[1].native_data_semantics_verified=true;
    a.options[1].stage5.smart.preferred={"Gobo \"","GOBO1","GOBO1_ROT"};
    a.options[1].stage5.smart.symbols=SmartSymbols::Big;a.options[1].stage5.help.topic="assign";
    a.options[1].stage5.camera_link.fixed_slot=7;a.options[1].stage5.selection_row_height=40;
    a.options[1].stage5.timecode_view_start=150;a.options[1].stage5.timecode_visible_ticks=2000;
    a.options[1].stage6.rdm.filter=RdmFilter::AlertsWarnings;
    a.options[1].stage6.rdm.dynamic_sort=RdmDynamicColumn{RdmDynamicColumn::Kind::Sensor,19,0};
    a.options[1].stage6.agenda_date=AgendaDate{2028,2,29};a.options[1].stage6.citp_requested_fps=30;
    a.options[1].stage6.pixel_area=3;a.options[1].stage6.pixel_output=7;a.options[1].stage6.master_tab=MasterWindowTab::Speed;a.options[1].stage6.timer_start_stop=true;
    a.stage_3d=true;a.stage_scenery_visible=true;a.stage_wireframe=true;StageCamera camera;camera.wireframe=true;camera.fov_radians=1.0f;a.stage_camera=camera;
    b.windows[5]=Kind::Pool;
    b.pools[5]=Pool::Macro;
    b.frames[5]={0.5,0.5,0.5,0.5};b.pool_grids[5]={8,4};
    b.options[5].native_type=0x4c41594fu;b.options[5].layout.linked_layout=1;
    b.options[5].stage6.native_layout={NativeLayoutAuthority::Fixed,std::array<std::uint32_t,9>{24,63536,0,0,191,2,0,0,0}};
    assert(store.store_view(1,"Quoted \"view\" \\ name",{{2,a},{6,b}}));
    assert(store.store_view(9999,"Unassigned",{{5,b}}));
    Surface pixels(72,40);pixels.clear(0xff0000);
    pixels.fill_rect(36,0,36,40,0x0000ff);
    auto thumb=ViewThumbnail::capture(pixels,{0,0,72,40});
    assert(thumb && thumb->pixels[0]==0xf800 && thumb->pixels[35]==0x001f);
    assert(store.set_thumbnail(1,*thumb) && !store.set_thumbnail(2,*thumb));
    assert(store.assign_button(2,1,1));
    assert(store.assign_button(6,10,1));
    std::ostringstream text;
    assert(write_view_store(text,store,window,pool).ok);
    Store restored;
    assert(restored.store_view(88,"Old",{{1,a}}));
    std::istringstream input(text.str());
    assert(read_view_store(input,restored,window,pool).ok);
    assert(restored.views()==store.views());
    assert(restored.button_id(2,1)==1&&restored.button_id(6,10)==1&&!restored.find(88));
    std::ostringstream repeat;
    assert(write_view_store(repeat,restored,window,pool).ok&&repeat.str()==text.str());
    const auto refuse=[&](std::string invalid){
        std::istringstream in(invalid);
        assert(!read_view_store(in,restored,window,pool).ok);
        assert(restored.views()==store.views()&&restored.button_id(6,10)==1&&restored.button_id(2,1)==1);
    };
    const auto change=[&](const std::string& before,const std::string& after){
        auto invalid=text.str(); auto n=invalid.find(before);assert(n!=std::string::npos);
        invalid.replace(n,before.size(),after);refuse(invalid);
    };
    change("GMA2PORT_VIEWS 9","GMA2PORT_VIEWS 10");
    change(" s6 3 "," s6 4 ");
    auto v8=text.str();v8.replace(v8.find("VIEWS 9"),7,"VIEWS 8");
    std::istringstream v8_src(v8);std::ostringstream v8_dst;
    for(std::string row;std::getline(v8_src,row);){
        if(row.starts_with("cell ")){const auto suffix=row.rfind(" s6 3 ");assert(suffix!=std::string::npos);row.resize(suffix);}
        v8_dst<<row<<'\n';
    }
    Store migrated8;std::istringstream v8_input(v8_dst.str());assert(read_view_store(v8_input,migrated8,window,pool).ok);
    auto expected8=a;expected8.options[1].stage6={};assert(migrated8.find(1)->screens.at(2)==expected8);
    auto expected8b=b;expected8b.options[5].stage6={};assert(migrated8.find(1)->screens.at(6)==expected8b);
    change("screen 2 1 1","screen 2 1 2");
    // V7 cell records did not yet have the grouped stage5 suffix; genuine
    // old snapshots restore default options without losing prior metadata.
    auto v7=v8_dst.str();v7.replace(v7.find("VIEWS 8"),7,"VIEWS 7");
    std::ostringstream special;
    const auto& aux=a.options[1].stage5;
    special<<' '<<std::quoted(aux.smart.preferred.feature)<<' '<<std::quoted(aux.smart.preferred.attribute)
           <<' '<<std::quoted(aux.smart.preferred.subattribute)<<" 2 "<<std::quoted(aux.help.topic)<<" 7 40 150 2000";
    const std::string blank=" \"\" \"\" \"\" 1 \"start\" 0 27 0 1000";
    std::istringstream v7_src(v7);std::ostringstream v7_dst;
    for(std::string row;std::getline(v7_src,row);){
        if(row.starts_with("cell ")){
            const auto suffix=row.ends_with(special.str())?special.str():blank;
            assert(row.ends_with(suffix));row.resize(row.size()-suffix.size());
        }
        v7_dst<<row<<'\n';
    }
    Store migrated7;std::istringstream v7_input(v7_dst.str());assert(read_view_store(v7_input,migrated7,window,pool).ok);
    auto expected7=expected8;expected7.options[1].stage5={};assert(migrated7.find(1)->screens.at(2)==expected7);
    change(" 2 \"assign\" 7 40 150 2000"," 9 \"assign\" 7 40 150 2000");
    change(" 2 \"assign\" 7 40 150 2000"," 2 \"unknown-topic\" 7 40 150 2000");
    change(" 2 \"assign\" 7 40 150 2000"," 2 \"assign\" 7 49 150 2000");

    // Legacy files lacked a mode. Read without guessing 3D; keep the old Plan default.
    std::istringstream legacy("GMA2PORT_VIEWS 1 6 6 10\n"
        "view 1 \"Legacy\" 1\nscreen 2 1\n"
        "cell 0 0 0 0 0 0 0\ncell 1 1 0 0 0 1 1\ncell 2 0 0 0 0 0 0\n"
        "cell 3 0 0 0 0 0 0\ncell 4 0 0 0 0 0 0\ncell 5 0 0 0 0 0 0\n"
        "endview\nbutton 2 1 1\nend\n");
    Store migrated;
    assert(read_view_store(legacy,migrated,window,pool).ok);
    assert(!migrated.recall_button(2,1)->screens.at(2).stage_3d);
    auto legacy2=legacy.str();
    legacy2.replace(legacy2.find("VIEWS 1"),7,"VIEWS 2");
    legacy2.replace(legacy2.find("screen 2 1"),10,"screen 2 1 1");
    std::istringstream v2input(legacy2);
    assert(read_view_store(v2input,migrated,window,pool).ok && migrated.recall_button(2,1)->screens.at(2).stage_3d);
    assert(!migrated.recall_button(2,1)->thumbnail);
    using Larger=ViewStore<Kind,Pool,128,6>;Larger expanded;std::istringstream expanded_input(legacy2);assert(read_view_store(expanded_input,expanded,window,pool).ok&&expanded.recall_button(2,1)->screens.at(2).windows[1]==Kind::Channel&&expanded.recall_button(2,1)->screens.at(2).windows[127]==Kind::Empty);
    change("thumbnail RGB565 36 20","thumbnail RGB565 36 21");
    change("f800f800","z800f800");
    change("view 9999","view 1");
    change("screen 6 ","screen 2 ");
    change("screen 6 ","screen 7 ");
    change("screen 2 1","screen 2 6");
    change("cell 0 0 0 0 0 0 0","cell 1 0 0 0 0 0 0");
    change("cell 0 0 0 0 0 0 0","cell 0 3 0 0 0 0 0");
    change("cell 0 0 0 0 0 0 0","cell 0 0 -1 0 0 0 0");
    change("cell 0 0 0 0 0 0 0","cell 0 0 0 nan 0 0 0");
    change("cell 0 0 0 0 0 0 0","cell 0 0 0 0.9 0 0.5 0.5");
    change("cell 0 0 0 0 0 0 0","cell 0 0 0 0 0 0.5 0");
    change("button 6 10 1","button 2 1 1");
    change("button 6 10 1","button 6 10 2");
    change("button 6 10 1","button 6 11 1");
    change("\"Unassigned\"","Unassigned");
    change("\"Unassigned\"","\"bad\tlabel\"");
    change("\"Unassigned\"","\"" + std::string(129,'x') + "\"");
    change("endview\n","endview\nunknown\n");
    refuse(text.str()+"extra\n");
    refuse(text.str().substr(0,text.str().size()-4));
    refuse(std::string(2048,'x'));
    auto invalid=store;
    auto bad=a;bad.windows[2]=static_cast<Kind>(129);
    assert(invalid.store_view(99,"Bad enum",{{3,bad}}));
    std::ostringstream protected_output;
    assert(!write_view_store(protected_output,invalid,window,pool).ok);
    assert(protected_output.str().empty());
    Store empty;
    std::ostringstream clear;
    assert(write_view_store(clear,empty,window,pool).ok);
    std::istringstream empty_input(clear.str());
    assert(read_view_store(empty_input,restored,window,pool).ok&&restored.views().empty());
    assert(!restored.button_id(2,1)&&!restored.button_id(6,10));
    std::cout<<"View store I/O tests passed\n";
}

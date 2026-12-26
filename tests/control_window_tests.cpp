#include "gma2port/control_windows.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace gma2port;
namespace {
Console::Result run(Console& console,Programmer& pr,const std::string& line){
    const auto command=parse_command(line);
    static_cast<void>(pr.apply(command,&console.patch()));
    return console.apply(command,pr);
}
ControlHit center(const ControlWindowLayout& l,ControlWindowKind k,const Console& console,const Programmer* pr,const ControlWindowContext& ctx,Rect r,int button=1){
    assert(!r.empty());return control_window_hit(l,k,console,pr,ctx,r.x+r.w/2,r.y+r.h/2,button);
}
StoredCue cue(int seq,int number,const char* label,double value){
    StoredCue c;c.sequence=seq;c.number=number;c.label=label;c.values={{1,value}};return c;
}
void selected_controls(){
    Console c;Programmer p;ExecutorBank bank;bank.new_show();c.set_executors(&bank);CommandLine line;
    assert(c.select_executor_slot(0));
    const auto blank=control_selected_model(c);assert(blank.slot==0&&blank.sequence==0&&!blank.master);
    const Rect frame{10,12,1000,400};ControlWindowContext ctx;
    const auto k=ControlWindowKind::CommandSection;
    auto l=control_window_layout(frame,k,{});
    const auto off=center(l,k,c,&p,ctx,l.selected_keys[0]);
    assert(off.action==ControlAction::SelectedOff&&!apply_control_window_action(c,p,line,off).ok);
    assert(run(c,p,"Patch Fixture 1 At Universe 1 Address 1 Type Dimmer").ok);
    auto slot1=bank.display_slot(0,1),slot2=bank.display_slot(0,2);assert(slot1&&slot2);
    c.put_cue(cue(12,1,"Opening",25));c.put_cue(cue(12,2,"Later",60));c.put_cue(cue(23,1,"Other",80));
    assert(bank.assign_sequence(*slot1,12)&&bank.assign_sequence(*slot2,23));
    assert(c.select_executor_slot(*slot1));
    assert(c.executor_action(*slot2,ButtonFunction::Go).ok);
    assert(apply_control_window_action(c,p,line,center(l,k,c,&p,ctx,l.selected_keys[1])).ok);
    auto view=control_selected_model(c);assert(view.sequence==12&&view.cues[1].number==1&&view.cues[2].number==2&&view.cues[1].active);
    const auto master=center(l,k,c,&p,ctx,l.selected_master);
    assert(master.action==ControlAction::SelectedMaster&&master.level>.45&&master.level<.55);
    assert(apply_control_window_action(c,p,line,master).ok&&std::abs(bank.fader(*slot1)-master.level)<1.e-8);
    assert(std::abs(c.playback_master_of(12)-master.level)<1.e-8);
    assert(apply_control_window_action(c,p,line,center(l,k,c,&p,ctx,l.selected_keys[2])).ok&&c.current_cue_of(12)==2);
    assert(c.current_cue_of(23)==1);
    assert(apply_control_window_action(c,p,line,center(l,k,c,&p,ctx,l.selected_keys[4])).ok&&c.current_cue_of(12)==1);
    assert(apply_control_window_action(c,p,line,center(l,k,c,&p,ctx,l.selected_keys[3])).ok&&line.text()=="Select ");
    for(const auto r:{l.selected_xfade,l.program_time,l.exec_time}){
        assert(!apply_control_window_action(c,p,line,center(l,k,c,&p,ctx,r)).ok);
        assert(c.current_cue_of(12)==1&&c.current_cue_of(23)==1);
    }
    assert(apply_control_window_action(c,p,line,off).ok&&!c.sequence_active(12)&&c.sequence_active(23));
    std::cout<<"ok: CSEC actual independent selected Master/On/Go/GoBack/Off; unsupported XFade/Time no mutation\n";
}
void wing_geometry(){
    Console c;Programmer p;ExecutorBank bank;bank.new_show();c.set_executors(&bank);CommandLine line;
    auto f=bank.display_slot(0,1),b=bank.display_slot(0,101),command=bank.display_slot(0,201);assert(f&&b&&command&&*f!=*b&&*f!=*command&&*b!=*command);
    assert(bank.assign_sequence(*f,1)&&bank.assign_sequence(*b,2)&&bank.assign_sequence(*command,3));
    assert(c.select_executor_slot(*b));
    assert(wing_executor_model(c,0,1).sequence==1&&!wing_executor_model(c,0,1).selected);
    assert(wing_executor_model(c,0,101).sequence==2&&wing_executor_model(c,0,101).selected);
    const Rect frame{7,9,1300,300};
    const auto kind=ControlWindowKind::CommandWingBar;ControlWindowContext ctx;ctx.wing_executor_toolbar=true;
    line.set_text("Fixture 1 At 50");ctx.command_text=line.text();ctx.command_caret=line.cursor();ctx.fixture_keyword=true;
    const auto l=control_window_layout(frame,kind,{},true);
    for(std::size_t i=0;i<12;++i){
        const auto& slot=l.wing_slots[i];
        const auto h=center(l,kind,c,&p,ctx,slot.title);
        assert(h.action==ControlAction::PhysicalExecutor&&h.executor.zone==Workspace::ExecutorZone::Title);
        assert(h.executor.number==(i<6?1+static_cast<int>(i):101+static_cast<int>(i-6)));
        assert(h.executor.fader==(i<6));
        assert(center(l,kind,c,&p,ctx,slot.middle).executor.zone==Workspace::ExecutorZone::Middle);
        assert(center(l,kind,c,&p,ctx,slot.key).executor.zone==Workspace::ExecutorZone::Key);
        if(i<6)assert(center(l,kind,c,&p,ctx,slot.fader).executor.zone==Workspace::ExecutorZone::Fader);
    }
    const auto h=control_window_hit(l,kind,c,&p,ctx,l.command_text.x+1,l.command_text.y+l.command_text.h/2,1);
    assert(h.action==ControlAction::CommandLine&&h.caret==0);
    assert(apply_control_window_action(c,p,line,h).ok&&line.cursor()==0&&line.text()==ctx.command_text);
    // Unsupported native fader/button namespaces are not aliased to the
    // old imported 201 button even if its sequence is occupied.
    std::vector<Executor> native(30);native[0].number=201;native[0].sequence=9;
    bank.restore_slots(native,ExecutorAddressing::NativeButtons);
    assert(!wing_executor_model(c,0,1).slot&&!wing_executor_model(c,0,101).slot);
    assert(wing_executor_model(c,0,201).sequence==9&&wing_executor_model(c,0,201).key_label=="Local Go");
    // Controlled NativePhysical records retain exact missing/unassigned/
    // unresolved-target distinctions and local fallback key labels.
    std::vector<Executor> physical(ExecutorBank::kPhysicalPageSize);
    for(std::size_t i=0;i<physical.size();++i)physical[i].number=static_cast<int>(i+1);
    auto& unresolved=physical[0];unresolved.native_record_present=true;unresolved.native_occupied=true;
    unresolved.native_target_class=105;unresolved.native_target_id=17;
    physical[1].native_record_present=true;
    auto& known=physical[100];known.native_record_present=true;known.native_occupied=true;
    known.sequence=9;known.native_target_class=23;known.native_target_id=9;
    bank.restore_slots(std::move(physical),ExecutorAddressing::NativePhysical);
    assert(bank.set_page_labels({{0,"Synthetic page"}}));
    const auto occupied=wing_executor_model(c,0,1),empty=wing_executor_model(c,0,2),missing=wing_executor_model(c,0,3),
               resolved=wing_executor_model(c,0,101);
    assert(occupied.slot&&occupied.sequence==0&&occupied.native_record_present&&occupied.native_occupied&&
           occupied.native_target_class==105&&occupied.native_target_id==17&&occupied.key_label=="Unavailable");
    assert(empty.slot&&empty.native_record_present&&!empty.native_occupied&&empty.key_label=="Local controls");
    assert(missing.slot&&!missing.native_record_present&&!missing.native_occupied&&missing.key_label.empty());
    assert(resolved.slot&&resolved.sequence==9&&resolved.native_occupied&&!resolved.native_controls_verified&&resolved.key_label=="Local Go");
    assert(!wing_executor_model(c,1,1).slot);
    std::cout<<"ok: CBAR six independent real faders and buttons, shared command caret and explicit native namespace gaps\n";
}
void encoder_geometry(){
    Console c;Programmer p;
    assert(control_encoder_tabs(c).empty());
    assert(run(c,p,"Patch Fixture 1 At Universe 1 Address 1 Type Dimmer").ok);
    assert(run(c,p,"Patch Fixture 2 At Universe 1 Address 20 Type RGBW").ok);
    const auto tabs=control_encoder_tabs(c);
    assert(std::find(tabs.begin(),tabs.end(),0)!=tabs.end()&&std::find(tabs.begin(),tabs.end(),3)!=tabs.end());
    assert(std::find(tabs.begin(),tabs.end(),1)==tabs.end());
    const auto kind=ControlWindowKind::EncoderBar;const Rect frame{5,8,800,250};ControlWindowContext ctx;
    ctx.active_tab=0;ctx.active_layer=0;
    for(std::size_t i=0;i<4;++i)ctx.encoders[i]=Workspace::encoder_view(p,ctx.active_tab,i,0);
    const auto l=control_window_layout(frame,kind,tabs);
    assert(!l.tabs[0].empty()&&l.tabs[1].empty()&&!l.tabs[3].empty());
    assert(center(l,kind,c,&p,ctx,l.tabs[3]).action==ControlAction::AttributeTab);
    assert(center(l,kind,c,&p,ctx,l.encoder_fields[0]).action==ControlAction::UnavailableEncoder);
    assert(run(c,p,"Fixture 1 At 25").ok);
    for(std::size_t i=0;i<4;++i)ctx.encoders[i]=Workspace::encoder_view(p,ctx.active_tab,i,0);
    assert(center(l,kind,c,&p,ctx,l.encoder_fields[0]).action==ControlAction::EncoderValue);
    auto turn=center(l,kind,c,&p,ctx,l.encoder_fields[0],4);
    assert(turn.action==ControlAction::EncoderTurn&&turn.index==0&&turn.direction==1);
    auto prec=center(l,kind,c,&p,ctx,l.encoder_precision[0]);
    assert(prec.action==ControlAction::EncoderPrecision&&prec.mode==1);
    assert(center(l,kind,c,&p,ctx,l.layers[1]).action==ControlAction::Layer);
    assert(center(l,kind,c,&p,ctx,l.layers[7]).action==ControlAction::UnavailableEncoder);
    Theme theme;
    const std::array<ControlWindowKind,3> kinds{ControlWindowKind::EncoderBar,ControlWindowKind::CommandWingBar,ControlWindowKind::CommandSection};
    for(auto k:kinds)for(const auto rc:{Rect{10,12,800,250},Rect{3,5,170,90},Rect{2,3,45,36}}){
        Surface s(rc.w+30,rc.h+40);s.clear(0x123456);
        render_control_window(s,theme,rc,k,c,&p,ctx);
        assert(s.at(rc.x+rc.w/2,rc.y+rc.h/2)!=0x123456);
        for(int y=0;y<s.height();++y)for(int x=0;x<s.width();++x)if(!rc.contains(x,y))assert(s.at(x,y)==0x123456);
    }
    std::cout<<"ok: EBAR actual declared types and shared encoder actions, no invisible blank attribute hit, bounded paint\n";
}
}
int main(){selected_controls();wing_geometry();encoder_geometry();std::cout<<"all control window tests passed\n";}

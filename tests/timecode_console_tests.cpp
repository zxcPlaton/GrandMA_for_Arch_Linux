#include "gma2port/timecode_console.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>
using namespace gma2port;
namespace {
void cue(Console& c,int sequence,int n,int raw,double value){
    StoredCue x;x.sequence=sequence;x.number=n;x.channels[raw]=value;x.timing.fade=0.;x.timing.delay=0.;c.put_cue(x);
}
TimecodeEvent event(unsigned page,unsigned printed,TimecodeAction action,int cue_number=0,double level=0.){
    return {0,page,printed,action,cue_number,level};
}
bool near(double a,double b){return std::abs(a-b)<1e-9;}
}
int main(){
    ExecutorBank bank;bank.new_show();
    assert(bank.assign_sequence(0,1)&&bank.assign_sequence(100,2)&&bank.assign_sequence(200,3)&&bank.assign_sequence(219,4));
    assert(bank.assign_sequence(1,1)); // another physical fader on same actual sequence
    Console c;Programmer p;
    c.set_executors(&bank);assert(c.select_executor_slot(100));
    c.tick(0.,false);
    for(int s=1;s<=4;++s){cue(c,s,10,s,100.);cue(c,s,20,s,40.);}
    assert(bank.assign_button(0,ButtonFunction::Flash));
    auto dispatch=[&](TimecodeEvent e){return dispatch_timecode_event(c,bank,p,e);};
    // Typed event is explicit Go, not the current assigned Flash function.
    assert(dispatch(event(1,1,TimecodeAction::Go)).ok);
    assert(c.current_cue_of(1)==10&&!bank.flashing(0)&&c.last_go_executor()==0);
    assert(c.selected_executor_slot()==100&&c.selected_sequence()==2);
    assert(dispatch(event(1,101,TimecodeAction::Go)).ok&&c.current_cue_of(2)==10);
    assert(dispatch(event(1,201,TimecodeAction::Goto,20)).ok&&c.current_cue_of(3)==20);
    assert(c.playback_executor_of(3)==200&&c.last_go_executor()==200);
    assert(c.current_cue_of(2)==10&&c.selected_executor_slot()==100&&c.selected_sequence()==2);
    assert(dispatch(event(1,201,TimecodeAction::GoBack)).ok&&c.current_cue_of(3)==10);
    assert(dispatch(event(1,1,TimecodeAction::Pause)).ok&&c.sequence_paused(1));
    assert(dispatch(event(1,1,TimecodeAction::Pause)).ok&&!c.sequence_paused(1));
    assert(dispatch(event(1,1,TimecodeAction::Fader,0,.4)).ok);
    assert(near(bank.authored_fader(0),.4)&&near(c.playback_master_of(1),.4));
    c.tick(1.,false);
    assert(c.dmx_frame(1)[0]==102&&c.dmx_frame(1)[1]==255&&c.dmx_frame(1)[2]==255);
    assert(dispatch(event(1,1,TimecodeAction::Off)).ok&&!c.sequence_active(1));
    c.tick(2.,false);
    assert(c.dmx_frame(1)[0]==0&&c.dmx_frame(1)[1]==255);
    assert(c.sequence_active(2)&&c.sequence_active(3)&&c.selected_executor_slot()==100);
    // Fader event addresses only printed1–30, no button/X-key aliases,
    // gaps, absent pages, unassigned targets, malformed modes or missing cue.
    assert(!dispatch(event(1,101,TimecodeAction::Fader,0,.5)).ok);
    assert(!dispatch(event(1,201,TimecodeAction::Fader,0,.5)).ok);
    assert(!dispatch(event(1,31,TimecodeAction::Go)).ok);
    assert(!dispatch(event(2,1,TimecodeAction::Go)).ok&&bank.size()==220);
    assert(!dispatch(event(1,3,TimecodeAction::Go)).ok);
    assert(!dispatch(event(1,201,TimecodeAction::Goto,999)).ok&&c.current_cue_of(3)==10);
    assert(!dispatch(event(1,1,TimecodeAction::Fader,0,std::numeric_limits<double>::quiet_NaN())).ok);
    assert(!dispatch(event(1,1,static_cast<TimecodeAction>(99))).ok);
    ExecutorBank other;other.new_show();assert(other.assign_sequence(0,1));
    assert(!dispatch_timecode_event(c,other,p,event(1,1,TimecodeAction::Go)).ok);
    // Same sequence Flash is a transient not representable by event schema.
    assert(dispatch(event(1,1,TimecodeAction::Go)).ok);
    assert(c.executor_action(1,ButtonFunction::Flash,1).ok&&bank.flashing(1));
    assert(!dispatch(event(1,1,TimecodeAction::Fader,0,.6)).ok&&near(bank.authored_fader(0),.4));
    assert(!timecode_record_fader(bank,0,.4,true));
    assert(c.executor_action(1,ButtonFunction::Flash,0).ok&&!bank.flashing(1));

    // Record actual successful local action only; strongly preserve address
    // and don't guess the executor's authored/unknown function metadata.
    auto button=timecode_record_button(bank,0,ButtonFunction::Go,true);
    assert(button&&*button==event(1,1,TimecodeAction::Go));
    auto back=timecode_record_button(bank,100,ButtonFunction::GoBack,true);
    assert(back&&*back==event(1,101,TimecodeAction::GoBack));
    auto off=timecode_record_button(bank,200,ButtonFunction::Off,true);
    assert(off&&*off==event(1,201,TimecodeAction::Off));
    auto pause=timecode_record_button(bank,0,ButtonFunction::Pause,true);
    assert(pause&&*pause==event(1,1,TimecodeAction::Pause));
    assert(!timecode_record_button(bank,0,ButtonFunction::Pause,true,1));
    assert(!timecode_record_button(bank,0,ButtonFunction::Go,true,0));
    assert(!timecode_record_button(bank,0,ButtonFunction::Go,false));
    assert(!timecode_record_button(bank,0,ButtonFunction::Flash,true));
    assert(!timecode_record_button(bank,0,ButtonFunction::Toggle,true));
    assert(!timecode_record_button(bank,30,ButtonFunction::Go,true));
    assert(!timecode_record_button(bank,2,ButtonFunction::Go,true));
    auto goto_record=timecode_record_goto(bank,219,20,true);
    assert(goto_record&&*goto_record==event(1,220,TimecodeAction::Goto,20));
    assert(!timecode_record_goto(bank,219,20,false)&&!timecode_record_goto(bank,219,20,true,true));
    assert(!timecode_record_goto(bank,219,0,true));
    auto fader=timecode_record_fader(bank,0,.4,true);
    assert(fader&&*fader==event(1,1,TimecodeAction::Fader,0,.4));
    assert(!timecode_record_fader(bank,100,bank.fader(100),true));
    assert(!timecode_record_fader(bank,0,.5,true)&&!timecode_record_fader(bank,0,.4,false));
    assert(c.frames_sent()==0&&p.value_count()==0&&c.selected_executor_slot()==100);

    // High actual native page and exact 1/101/201 identity. Explicit
    // operator-authored local typed action accepts resolved class93 even
    // though its original native button-function/fader semantics are unknown.
    ExecutorBank native;std::vector<Executor> slots(289*ExecutorBank::kPhysicalPageSize);
    for(std::size_t n=0;n<slots.size();++n)slots[n].number=static_cast<int>(n+1);
    auto assigned=[&](std::size_t i,int seq,std::uint32_t id){
        auto& e=slots.at(i);e.sequence=seq;e.native_record_present=e.native_occupied=true;
        e.native_target_class=93;e.native_target_id=id;e.native_controls_verified=false;
    };
    assigned(0,1,3);assigned(100,2,4);assigned(200,3,5);
    const auto high=288*ExecutorBank::kPhysicalPageSize+219;
    assigned(high,4,6);
    auto& unresolved=slots[201];unresolved.native_record_present=unresolved.native_occupied=true;unresolved.native_target_class=81;unresolved.native_target_id=17;
    auto& empty=slots[202];empty.native_record_present=true;empty.native_target_id=0xffffffff;
    native.restore_slots(std::move(slots),ExecutorAddressing::NativePhysical);
    assert(native.set_page_labels({{0,""},{288,"High"}}));
    assert(native.assign_button(high,ButtonFunction::Toggle)); // typed Go must still not infer Toggle
    Console nc;Programmer np;nc.set_executors(&native);assert(nc.select_executor_slot(100));nc.tick(0.,false);
    for(int s=1;s<=4;++s){cue(nc,s,1,s,75.);cue(nc,s,2,s,33.);}
    auto nd=[&](const auto&e){return dispatch_timecode_event(nc,native,np,e);};
    assert(nd(event(1,1,TimecodeAction::Go)).ok&&nc.current_cue_of(1)==1);
    assert(nd(event(1,101,TimecodeAction::Go)).ok&&nc.current_cue_of(2)==1);
    assert(nd(event(1,201,TimecodeAction::Go)).ok&&nc.current_cue_of(3)==1);
    assert(nd(event(289,220,TimecodeAction::Goto,2)).ok);
    assert(nc.current_cue_of(4)==2&&nc.playback_executor_of(4)==high&&nc.last_go_executor()==static_cast<int>(high));
    assert(nc.selected_executor_slot()==100&&nc.selected_sequence()==2&&nc.current_cue_of(2)==1);
    assert(!nd(event(2,1,TimecodeAction::Go)).ok);
    assert(!nd(event(1,202,TimecodeAction::Go)).ok&&!nd(event(1,203,TimecodeAction::Go)).ok);
    assert(!timecode_record_button(native,201,ButtonFunction::Go,true)&&!timecode_record_button(native,202,ButtonFunction::Go,true));
    auto high_record=timecode_record_goto(native,high,1,true);
    assert(high_record&&*high_record==event(289,220,TimecodeAction::Goto,1));
    assert(nd(event(1,1,TimecodeAction::Fader,0,.25)).ok&&near(native.authored_fader(0),.25)&&near(nc.playback_master_of(1),.25));
    assert(timecode_record_fader(native,0,.25,true)==event(1,1,TimecodeAction::Fader,0,.25));
    // Legacy aliases and partial native fallback are not authorable
    // physical timecode namespaces even for an apparently assigned slot.
    ExecutorBank legacy;legacy.assign_sequences({"Legacy"});
    Console lc;Programmer lp;lc.set_executors(&legacy);cue(lc,1,1,1,50.);
    assert(!dispatch_timecode_event(lc,legacy,lp,event(1,1,TimecodeAction::Go)).ok);
    assert(!timecode_record_button(legacy,0,ButtonFunction::Go,true));
    ExecutorBank fallback;std::vector<Executor> packed(30);
    packed[0].number=1;packed[0].sequence=1;packed[0].native_record_present=packed[0].native_occupied=true;packed[0].native_target_class=93;
    fallback.restore_slots(std::move(packed),ExecutorAddressing::NativeButtons);
    Console fc;Programmer fp;fc.set_executors(&fallback);cue(fc,1,1,1,50.);
    assert(!dispatch_timecode_event(fc,fallback,fp,event(1,201,TimecodeAction::Go)).ok);
    assert(!timecode_record_button(fallback,0,ButtonFunction::Go,true));

    // Real TimecodeStore advance only runs explicit authored local events
    // after play. A refused exact target stops the timeline, no fallback.
    TimecodeStore clock;
    assert(clock.store(1,"Synthetic authored").ok);
    auto a=*high_record;a.tick=1;
    auto missing=event(2,1,TimecodeAction::Go);missing.tick=2;
    auto later=event(1,201,TimecodeAction::Off);later.tick=3;
    assert(clock.author(1,TimecodeSource::Internal,0,3,{a,missing,later}).ok);
    clock.advance(100,nd);assert(nc.current_cue_of(4)==2);
    assert(clock.play(1).ok);clock.advance(1,nd);assert(nc.current_cue_of(4)==1);
    clock.advance(2,nd);
    assert(clock.runtime(1)->transport==TimecodeTransport::Stopped&&!clock.runtime(1)->error.empty());
    assert(nc.sequence_active(3)); // later Off did not execute after failure
    nc.tick(1.,false);
    assert(nc.frames_sent()==0&&lc.frames_sent()==0&&fc.frames_sent()==0&&c.frames_sent()==0);
    std::cout<<"Timecode typed physical executor dispatcher, exact Goto and selection preservation, actual manual recording, native/high page guards and no physical output PASS\n";
}


#include "gma2port/console.hpp"
#include "gma2port/stage6_show_state.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <unistd.h>
using namespace gma2port;
namespace {
void cue(Console& c,int sequence,int n,int raw,double value){
    StoredCue x;x.sequence=sequence;x.number=n;x.channels[raw]=value;x.timing.fade=0.;x.timing.delay=0.;c.put_cue(x);
}
AgendaDefinition appointment(int second,TimecodeAction action,unsigned page,unsigned executor,int cue=0,double level=0){
    return {{2026,12,26},{2026,12,28},second,AgendaRepeat::Daily,{0,page,executor,action,cue,level},"Synthetic local appointment"};
}
Console::Result run(Console& c,Programmer& p,const std::string& text){
    const auto cmd=parse_command(text);auto a=c.apply_programmer(cmd,p);auto r=c.apply(cmd,p);
    return r.message.empty()?Console::Result{a.ok,a.message}:r;
}
}
int main(){
    ExecutorBank bank;bank.new_show();assert(bank.assign_sequence(0,1)&&bank.assign_sequence(100,2));
    Console c;Programmer p;c.set_executors(&bank);assert(c.select_executor_slot(100));c.tick(0.,false);
    cue(c,1,1,1,100.);cue(c,1,2,1,25.);cue(c,2,1,2,70.);
    // Explicit typed Go must be Go even though actual physical key is Flash.
    assert(bank.assign_button(0,ButtonFunction::Flash));
    auto& a=c.agenda_media().agenda();
    assert(a.add(appointment(3600,TimecodeAction::Go,1,1),1).ok);
    assert(a.add(appointment(3601,TimecodeAction::Goto,1,1,2),2).ok);
    assert(a.add(appointment(3602,TimecodeAction::Off,1,101),3).ok);
    assert(a.add(appointment(3603,TimecodeAction::Go,2,1),4).ok); // absent actual page
    assert(a.add(appointment(3604,TimecodeAction::Off,1,1),5).ok);
    const AgendaDate day{2026,12,26};
    // Schedule isn't armed on initial authored creation.
    c.advance_agenda({day,3600},p);assert(!c.sequence_active(1));
    assert(c.timecode_store().store(1,"Manual only").ok&&c.timecode_store().record(1).ok);
    assert(a.start({day,3599}).ok);
    c.advance_agenda({day,3600},p);assert(c.current_cue_of(1)==1&&!bank.flashing(0)&&c.selected_executor_slot()==100);
    c.advance_agenda({day,3600},p);c.advance_agenda({day,3599},p);c.advance_agenda({day,3600},p);assert(c.current_cue_of(1)==1);
    c.tick(1.,false);assert(c.dmx_frame(1)[0]==255&&c.frames_sent()==0);
    c.advance_agenda({day,3601},p);assert(c.current_cue_of(1)==2&&c.selected_executor_slot()==100);
    c.tick(2.,false);assert(c.dmx_frame(1)[0]==64&&c.frames_sent()==0);
    // Missing exactly-due target stops the Agenda; next valid Off never fires.
    c.advance_agenda({day,3603},p);assert(!a.running()&&!a.diagnostic().empty());
    c.advance_agenda({day,3604},p);assert(c.sequence_active(1));
    assert(c.timecode_store().find(1)->events.empty()); // automatic actions not recorded as physical manual input
    // Actual Test is explicit, uses the same typed route, including refusal.
    assert(c.agenda_test(5,p).ok&&!c.sequence_active(1));
    assert(!c.agenda_test(4,p).ok&&!c.agenda_test(999,p).ok);
    assert(c.timecode_store().find(1)->events.empty()&&c.frames_sent()==0);
    assert(c.timecode_store().stop(1).ok);
    // Author real local preview geometry and an explicit provider; actual
    // own Save/Load preserves only geometry and appointments, never armed
    // Agenda state, source frames or authorization.
    assert(c.agenda_media().pixel().add_area(2,"Local Area",2,3).ok);
    PixelOutput out;out.id=5;out.columns=2;out.rows=3;assert(c.agenda_media().pixel().add_output(2,out).ok);
    auto image=std::make_shared<ImageAsset>();image->width=image->height=1;image->rgba={11,22,33,255};
    assert(c.agenda_media().frames().add_local_image("Synthetic",image).ok);
    assert(a.start({{2026,12,27},3599}).ok&&c.agenda_media().needs_tick());
    const auto saved=c.agenda_media().snapshot();
    const auto path=std::filesystem::temp_directory_path()/("gma2port-stage6-agenda-"+std::to_string(getpid())+".show");
    auto r=run(c,p,"Save "+path.string());if(!r.ok)std::cerr<<r.message<<'\n';assert(r.ok);
    c.new_show(p);assert(c.agenda_media().agenda().objects().empty()&&c.agenda_media().pixel().areas().empty());
    r=run(c,p,"Load "+path.string());if(!r.ok)std::cerr<<r.message<<'\n';assert(r.ok);
    assert(c.agenda_media().snapshot()==saved&&!c.agenda_media().needs_tick()&&c.agenda_media().frames().sources().empty());
    c.advance_agenda({{2026,12,27},3600},p);assert(!c.sequence_active(1)&&c.frames_sent()==0);
    assert(c.agenda_test(1,p).ok&&c.current_cue_of(1)==1&&c.frames_sent()==0);
    c.agenda_media().mark_native_unavailable();assert(!c.agenda_test(1,p).ok&&!c.agenda_media().needs_tick());
    std::filesystem::remove(path);
    std::cout<<"Stage6 actual Console Agenda: local typed Go/Goto/Test, rollback/skip/refusal, no Timecode recording, own stopped reload, no emitted frames PASS\n";
}

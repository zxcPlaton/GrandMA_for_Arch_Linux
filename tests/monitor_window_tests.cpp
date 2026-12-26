#include "gma2port/monitor_windows.hpp"
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace gma2port;
namespace {
Console::Result run(Console& console,Programmer& p,const std::string& line){
    const auto command=parse_command(line);
    static_cast<void>(p.apply(command));
    return console.apply(command,p);
}
MonitorWindowAction press(Console& c,Programmer& p,MonitorWindowState& state,MonitorWindowKind kind,Rect frame,Rect rect,int button=1){
    assert(!rect.empty());return monitor_window_click(c,p,state,kind,frame,rect.x+rect.w/2,rect.y+rect.h/2,button);
}
StoredCue cue(int seq,int number,const char* label,double value){
    StoredCue c;c.sequence=seq;c.number=number;c.label=label;c.values={{seq,value}};return c;
}
void test_clock(){
    setenv("TZ","UTC",1);tzset();
    Console console;Programmer p;
    MonitorWindowState state;const Rect frame{10,20,559,219};
    auto& settings=state.settings;
    const auto epoch=static_cast<std::time_t>(1735689600); // 2025-01-01 00:00:00 UTC synthetic
    assert(monitor_clock_text(console,settings,epoch)=="00:00:00");
    assert(monitor_clock_text(console,settings,epoch+1)=="00:00:01");
    settings.clock_offset_minutes=-60;
    assert(monitor_clock_text(console,settings,epoch)=="23:00:00");
    settings.clock_readout=MonitorClockReadout::DateDMY;
    assert(monitor_clock_text(console,settings,epoch)=="31-12-2024");
    settings.clock_readout=MonitorClockReadout::DateMDY;
    assert(monitor_clock_text(console,settings,epoch)=="12-31-2024");
    auto layout=monitor_window_layout(frame,MonitorWindowKind::Clock,state);
    assert(press(console,p,state,MonitorWindowKind::Clock,frame,layout.title_buttons[3]).ok);
    assert(settings.clock_mode==MonitorClockMode::Timecode && monitor_clock_text(console,settings,epoch)=="Timecode unavailable");
    auto& timecode=console.timecode_store();
    assert(timecode.select_clock(3).ok&&timecode.seek_clock(3,372345).ok);
    assert(monitor_clock_text(console,settings,epoch)=="Timecode unavailable"); // stopped local source
    assert(timecode.start_clock(3).ok&&monitor_clock_text(console,settings,epoch)=="1:02:03.45");
    timecode.advance(25,{});
    assert(monitor_clock_text(console,settings,epoch)=="1:02:03.70");
    assert(timecode.stop_clock(3).ok&&monitor_clock_text(console,settings,epoch)=="Timecode unavailable");
    assert(press(console,p,state,MonitorWindowKind::Clock,frame,layout.title_buttons[3]).ok);
    assert(settings.clock_mode==MonitorClockMode::Timer);
    layout=monitor_window_layout(frame,MonitorWindowKind::Clock,state);
    console.tick(0,false);
    assert(press(console,p,state,MonitorWindowKind::Clock,frame,layout.title_buttons[0]).ok);
    console.tick(2.5,false);
    assert(console.timer(1)->running && std::abs(console.timer_value(1)-2.5)<1e-8);
    assert(monitor_clock_text(console,settings,epoch)=="00:00:02.5");
    assert(press(console,p,state,MonitorWindowKind::Clock,frame,layout.title_buttons[0]).ok);
    console.tick(3.5,false);
    assert(console.timer(1)->paused && console.timer_value(1)==2.5);
    assert(press(console,p,state,MonitorWindowKind::Clock,frame,layout.title_buttons[1]).ok);
    assert(console.timer_value(1)==0.);
    settings.timer_number=999;
    assert(monitor_clock_text(console,settings,epoch)=="No Timer");
    assert(!press(console,p,state,MonitorWindowKind::Clock,frame,layout.title_buttons[0]).ok);
    std::cout<<"ok: deterministic clock time/date and real Timer 1 start/pause/reset\n";
}
void test_running_playbacks(){
    Console console;Programmer p;ExecutorBank bank;bank.new_show();console.set_executors(&bank);
    MonitorWindowState state;const Rect frame{15,20,820,360};
    auto& st=state.settings;
    console.put_cue(cue(12,1,"First",20));console.put_cue(cue(12,2,"Second",30));
    console.put_cue(cue(7,1,"Unassigned",50));console.put_cue(cue(23,1,"Inactive",80));
    auto fader=bank.display_slot(0,1),button=bank.display_slot(0,201);assert(fader&&button&&*fader!=*button);
    assert(bank.assign_sequence(*fader,12)&&bank.assign_sequence(*button,12));
    bank.set_fader(*button,.4);
    assert(monitor_playback_rows(console,st).empty());
    assert(console.executor_action(*button,ButtonFunction::Go).ok);
    assert(run(console,p,"Go Sequence 7").ok);
    assert(run(console,p,"Go Timer 1").ok);
    auto rows=monitor_playback_rows(console,st);
    assert(rows.size()==3 && rows[0].id.number==7 && !rows[0].executor);
    assert(rows[1].id.number==12 && rows[1].executor==button && rows[1].executor_name=="1.201");
    assert(rows[1].cue==1 && rows[1].cue_name=="First" && rows[1].master && std::abs(*rows[1].master-.4)<1e-8);
    assert(rows[2].id.kind==MonitorPlaybackKind::Timer);
    st.preview_playbacks=true;assert(monitor_playback_rows(console,st).empty());st.preview_playbacks=false;
    st.playback_tab=MonitorPlaybackTab::Chaser;assert(monitor_playback_rows(console,st).empty());
    st.playback_tab=MonitorPlaybackTab::Sequence;
    auto layout=monitor_window_layout(frame,MonitorWindowKind::RunningPlaybacks,state);
    assert(press(console,p,state,MonitorWindowKind::RunningPlaybacks,frame,layout.title_buttons[2]).ok);
    layout=monitor_window_layout(frame,MonitorWindowKind::RunningPlaybacks,state);
    assert(st.link_encoders&&!st.off_mode);
    assert(press(console,p,state,MonitorWindowKind::RunningPlaybacks,frame,layout.row_rect(1)).ok);
    assert(console.current_cue_of(12)==1); // inspecting a row never implicitly runs Go
    assert(press(console,p,state,MonitorWindowKind::RunningPlaybacks,frame,layout.playback_actions[1]).ok);
    assert(console.current_cue_of(12)==2 && console.current_cue_of(7)==1);
    assert(press(console,p,state,MonitorWindowKind::RunningPlaybacks,frame,layout.playback_actions[0]).ok);
    assert(console.current_cue_of(12)==1);
    assert(press(console,p,state,MonitorWindowKind::RunningPlaybacks,frame,layout.title_buttons[3]).ok);
    assert(st.off_mode&&!st.link_encoders);
    layout=monitor_window_layout(frame,MonitorWindowKind::RunningPlaybacks,state);
    assert(press(console,p,state,MonitorWindowKind::RunningPlaybacks,frame,layout.row_rect(1)).ok);
    assert(!console.sequence_active(12) && console.sequence_active(7) && console.timer(1)->running);
    std::cout<<"ok: active sequence owner and actual playback controls (no alias/double rows)\n";
}
void test_effects(){
    Console console;Programmer p;MonitorWindowState state;const Rect frame{10,10,600,270};
    auto& st=state.settings;
    assert(monitor_effect_rows(console,&p,st).empty());
    assert(run(console,p,"Effect 2 Fixture 1 Thru 2 Period 2 Base 50 Width 80").ok);
    assert(run(console,p,"Effect 4 Fixture 3 Period 1 Base 40 Width 50").ok);
    console.tick(0,false);console.tick(.5,false);
    auto rows=monitor_effect_rows(console,&p,st);assert(rows.size()==2 && rows[0].number==2 && rows[0].fixture_count==2);
    assert(rows[0].bpm==30. && rows[0].phase==.25);
    auto layout=monitor_window_layout(frame,MonitorWindowKind::RunningEffects,state);
    assert(press(console,p,state,MonitorWindowKind::RunningEffects,frame,layout.title_buttons[0]).ok);
    assert(st.follow_selection);
    static_cast<void>(run(console,p,"Fixture 1"));
    rows=monitor_effect_rows(console,&p,st);assert(rows.size()==1 && rows[0].fixture_count==1);
    assert(!press(console,p,state,MonitorWindowKind::RunningEffects,frame,layout.local_all_off).ok);
    assert(console.effects().running_count()==2);
    assert(press(console,p,state,MonitorWindowKind::RunningEffects,frame,layout.title_buttons[0]).ok);
    assert(press(console,p,state,MonitorWindowKind::RunningEffects,frame,layout.title_buttons[3]).ok);
    assert(press(console,p,state,MonitorWindowKind::RunningEffects,frame,layout.row_rect(0)).ok);
    assert(console.effects().size()==2 && !console.effects().active(2) && console.effects().active(4));
    assert(monitor_effect_rows(console,&p,st).size()==1);
    assert(press(console,p,state,MonitorWindowKind::RunningEffects,frame,layout.local_all_off).ok);
    assert(console.effects().running_count()==0 && console.effects().size()==2);
    assert(!console.stop_effects({2,999}).ok); // no partial stop/release
    assert(run(console,p,"Effect 2 Base 55").ok && console.effects().active(2));
    std::cout<<"ok: real active local effects with selection-safe Off, no deletion or invented native effects\n";
}
void test_sequence_info(){
    Console console;Programmer p;ExecutorBank bank;bank.new_show();console.set_executors(&bank);
    const auto e=bank.display_slot(0,1),other=bank.display_slot(0,201);assert(e&&other);
    console.put_cue(cue(12,1,"Opening",25));console.put_cue(cue(12,2,"Later",50));console.put_cue(cue(23,1,"Other",80));
    assert(bank.assign_sequence(*e,12)&&bank.assign_sequence(*other,23));
    assert(console.select_executor_slot(*e));
    std::string error;const InfoObjectKey first{InfoObjectKind::Cue,12,1},second{InfoObjectKind::Cue,23,1};
    assert(console.info_notes().set(first,"Line one\nLine two",error));
    assert(console.info_notes().set(second,"Other sequence",error));
    MonitorWindowState state;const Rect frame{10,15,600,250};
    auto& st=state.settings;
    auto model=monitor_sequence_model(console,st);assert(model.sequence==12 && model.executor==e && model.entries.size()==2);
    assert(model.entries[0].note=="Line one\nLine two" && !model.entries[0].active);
    st.show_empty=false;assert(monitor_sequence_model(console,st).entries.size()==1);
    assert(console.executor_action(*e,ButtonFunction::Go).ok);
    assert(monitor_sequence_model(console,st).entries[0].active);
    auto layout=monitor_window_layout(frame,MonitorWindowKind::SequenceInfo,state);
    assert(press(console,p,state,MonitorWindowKind::SequenceInfo,frame,layout.title_buttons[3]).ok);
    assert(press(console,p,state,MonitorWindowKind::SequenceInfo,frame,layout.row_rect(0)).ok);
    assert(state.editor==MonitorEditor::CueInfo && state.editing_cue==first);
    assert(monitor_window_edit_key(console,state,MonitorWindowKind::SequenceInfo,frame,InfoEditKey::Enter,{},true).ok);
    assert(monitor_window_edit_key(console,state,MonitorWindowKind::SequenceInfo,frame,InfoEditKey::Insert,"Third").ok);
    assert(console.info_notes().text(first)=="Line one\nLine two"); // transactional modal draft
    assert(monitor_window_edit_key(console,state,MonitorWindowKind::SequenceInfo,frame,InfoEditKey::Enter).ok);
    assert(console.info_notes().text(first)=="Line one\nLine two\nThird");
    assert(console.info_notes().text(second)=="Other sequence" && console.current_cue_of(12)==1);
    // Link Selected changes target, but does not mutate notes or output.
    assert(console.select_executor_slot(*other));
    assert(monitor_sequence_model(console,st).sequence==23);
    st.sequence_link=MonitorSequenceLink::LastGo;
    assert(monitor_sequence_model(console,st).sequence==12);
    // A native note on an undecoded source cannot be silently edited.
    console.set_source_show("synthetic-no-native-info");
    console.restore_info_notes({},false);
    auto unknown=monitor_sequence_model(console,st);
    assert(!unknown.notes_available && unknown.entries.size()==2 && !unknown.entries[0].note_known);
    state.sequence_edit=false;
    assert(!press(console,p,state,MonitorWindowKind::SequenceInfo,frame,layout.title_buttons[3]).ok);
    std::cout<<"ok: Sequence Info is shared object-owned multiline cue notes, not an inspector\n";
}
void test_render_geometry(){
    Console console;Programmer p;Theme theme;
    constexpr std::array<MonitorWindowKind,4> kinds{MonitorWindowKind::Clock,MonitorWindowKind::RunningPlaybacks,MonitorWindowKind::RunningEffects,MonitorWindowKind::SequenceInfo};
    for(auto kind:kinds)for(const auto frame:{Rect{10,20,559,219},Rect{2,3,155,100},Rect{8,8,21,21}}){
        MonitorWindowState state;Surface surface(frame.w+30,frame.h+40);surface.clear(0x123456);
        render_monitor_window(surface,theme,frame,console,&p,state,kind,{},1735689600);
        const auto layout=monitor_window_layout(frame,kind,state);
        assert(surface.at(frame.x+frame.w/2,frame.y+frame.h/2)!=0x123456);
        for(int y=0;y<surface.height();++y)for(int x=0;x<surface.width();++x)if(!frame.contains(x,y))assert(surface.at(x,y)==0x123456);
        for(auto r:layout.title_buttons)if(!r.empty())assert(frame.contains(r.x,r.y)&&frame.contains(r.x+r.w-1,r.y+r.h-1));
    }
    std::cout<<"ok: bounded responsive shared paint/hit geometry\n";
}
}
int main(){test_clock();test_running_playbacks();test_effects();test_sequence_info();test_render_geometry();std::cout<<"all monitor window tests passed\n";}

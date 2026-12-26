#include "gma2port/system_windows.hpp"
#include "gma2port/console.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace gma2port;
using namespace std::chrono_literals;
namespace {
Console::Result run(Console& c,Programmer& p,const std::string& line){
    const auto command=parse_command(line);
    static_cast<void>(p.apply(command,&c.patch()));return c.apply(command,p);
}
SystemWindowAction click(const SystemDiagnostics& d,SystemWindowState& state,SystemWindowKind k,Rect pane,Rect target,int button=1,
                         SystemSteadyClock::time_point now=SystemSteadyClock::now()){
    assert(!target.empty());return system_window_click(d,state,k,pane,target.x+target.w/2,target.y+target.h/2,button,now);
}
void counts_and_status(){
    Console c;Programmer p;
    assert(!system_desk_counts(c).assigned_executors);
    ExecutorBank bank;bank.new_show();c.set_executors(&bank);
    auto a=system_desk_counts(c);assert(a.assigned_executors==0&&a.running_executors==0&&a.cues==0&&a.fixtures==0);
    assert(run(c,p,"Patch Fixture 1 At Universe 1 Address 1 Type Dimmer").ok);
    assert(run(c,p,"Patch Fixture 2 At Universe 1 Address 5 Type RGBW").ok);
    assert(c.patch().size()==2);
    StoredCue cue;cue.sequence=3;cue.number=1;cue.values={{1,50}};c.put_cue(cue);
    cue.number=2;c.put_cue(cue);
    cue.number=1;cue.sequence=7;c.put_cue(cue);
    auto fader=bank.display_slot(0,1),button=bank.display_slot(0,201);assert(fader&&button);
    assert(bank.assign_sequence(*fader,3)&&bank.assign_sequence(*button,3));
    assert(c.executor_action(*button,ButtonFunction::Go).ok);
    assert(run(c,p,"Go Sequence 7").ok);
    assert(run(c,p,"Go Timer 1").ok);
    assert(run(c,p,"Effect 2 Fixture 1 Period 2 Base 50 Width 80").ok);
    auto counts=system_desk_counts(c);
    assert(counts.assigned_executors==2&&counts.running_executors==1&&counts.active_sequences==2);
    assert(counts.cues==3&&counts.sequences==2&&counts.fixtures==2&&counts.active_effects==1&&counts.active_timers==1);
    std::size_t footprint=0;for(const auto& entry:c.patch().entries())footprint+=entry.footprint;
    assert(counts.patched_dmx_slots==footprint);
    SystemDiagnostics d;const auto now=SystemSteadyClock::now();
    assert(d.sample_status(c,".",false,"synthetic test version",now));
    assert(d.status().sampled&&d.status().counts==counts&&d.status().output_enabled==false&&!d.status().frames_sent);
    assert(d.status().app_version=="synthetic test version");
    if(const auto& m=d.status().memory)assert(m->total_bytes>0&&m->available_bytes+m->used_bytes==m->total_bytes);
    if(const auto& disk=d.status().disk)assert(disk->total_bytes>0&&disk->available_bytes+disk->used_bytes==disk->total_bytes);
    assert(!d.status().process_cpu_percent);
    assert(!d.sample_status(c,".",false,"different",now+500ms));
    assert(d.status().app_version=="synthetic test version");
    assert(c.executor_action(*button,ButtonFunction::Off).ok);
    assert(d.sample_status(c,"/nonexistent-dir-1234567/unknown/file",false,"",now+1s));
    assert(!d.status().disk&&d.status().counts.running_executors==0&&d.status().counts.active_sequences==1);
    if(d.status().process_cpu_percent)assert(*d.status().process_cpu_percent>=0.&&std::isfinite(*d.status().process_cpu_percent));
    assert(c.frames_sent()==0);
    std::cout<<"ok: status reflects actual unique running owner, fixture/DMX slot counts, local resource sample and missing data\n";
}
void journal_and_filters(){
    SystemDiagnostics d;
    d.record_message(SystemSeverity::Info,"Engine","Startup","runtime","Synthetic engine ready",1234);
    d.record_feedback("Fixture 1","Selected 1",true,1235);
    d.record_feedback("Invalid","Syntax error",false,1236);
    d.record_message(SystemSeverity::Error,"Output","Sink","runtime","Actual synthetic error\nMore detail",1237);
    assert(d.messages().size()==4&&d.messages().front().id==1&&d.messages().back().timestamp==1237);
    assert(d.messages()[2].severity==SystemSeverity::Warning&&d.messages()[2].text=="Invalid -> Syntax error");
    SystemWindowState state;assert(state.settings.valid());
    const Rect pane{13,15,820,400};const auto kind=SystemWindowKind::MessageCenter;
    auto layout=system_window_layout(pane,kind,state);
    assert(click(d,state,kind,pane,layout.filters[2]).ok&&state.open_filter==2);
    layout=system_window_layout(pane,kind,state);
    const auto choices=system_filter_choices(d,state.settings,2);
    const auto warn=std::find(choices.begin(),choices.end(),"Warning");assert(warn!=choices.end());
    assert(click(d,state,kind,pane,layout.filter_row_rect(static_cast<std::size_t>(warn-choices.begin()))).ok);
    assert(state.settings.filters[2]=="Warning"&&state.open_filter==-1);
    auto selected=system_filtered_messages(d,state.settings);
    assert(selected.size()==1&&selected[0]->id==3);
    layout=system_window_layout(pane,kind,state);
    assert(click(d,state,kind,pane,layout.row_rect(0)).ok&&state.selected_id==3);
    assert(click(d,state,kind,pane,layout.filters[0]).ok);
    layout=system_window_layout(pane,kind,state);
    const auto cat=system_filter_choices(d,state.settings,0);
    auto it=std::find(cat.begin(),cat.end(),"Engine");assert(it!=cat.end());
    assert(click(d,state,kind,pane,layout.filter_row_rect(static_cast<std::size_t>(it-cat.begin()))).ok);
    assert(system_filtered_messages(d,state.settings).empty()&&state.selected_id==0);
    const auto settings=state.settings;system_window_cancel_transient(state);
    assert(state.settings==settings&&state.open_filter==-1);
    for(int i=0;i<800;++i)d.record_message(SystemSeverity::Info,"Synthetic","Load","test",std::string(5000,'x'),i);
    assert(d.messages().size()<=SystemDiagnostics::max_messages&&d.journal_bytes()<=SystemDiagnostics::max_journal_bytes);
    assert(d.messages().back().text.size()==SystemDiagnostics::max_message_bytes&&d.latest_message_id()==804);
    assert(d.messages().front().id>4);
    state.settings.filters={};
    layout=system_window_layout(pane,kind,state);
    assert(click(d,state,kind,pane,layout.scroll_up).ok&&state.scroll==1&&state.seen_through==804);
    assert(click(d,state,kind,pane,layout.scroll_down).ok&&state.scroll==0);
    assert(click(d,state,kind,pane,layout.horizontal_right).ok&&state.horizontal==8);
    assert(click(d,state,kind,pane,layout.horizontal_left).ok&&state.horizontal==0);
    std::cout<<"ok: bounded timestamped local diagnostics, exact four filters, selection detail and independent scrolling\n";
}
void performance(){
    SystemDiagnostics d;const auto now=SystemSteadyClock::now();
    d.record_timing(SystemTimingLane::Tick,2.,now-5s-1ms);
    d.record_timing(SystemTimingLane::Tick,3.,now-700ms);
    d.record_timing(SystemTimingLane::Screen2,4.,now-600ms);
    d.record_timing(SystemTimingLane::Tick,7.,now-10ms);
    d.record_timing(SystemTimingLane::Tick,-1.,now);
    d.record_timing(SystemTimingLane::Screen1,std::numeric_limits<double>::quiet_NaN(),now);
    assert(d.timings().size()==4);
    const auto rt=system_performance_stats(d.timings(),SystemTimingLane::Tick,now);
    assert(rt&&rt->samples==2&&rt->mean_ms==5&&rt->peak_ms==7&&rt->last_ms==7);
    assert(std::abs(rt->busy_percentage-.2)<1e-8);
    assert(!system_performance_stats(d.timings(),SystemTimingLane::Screen1,now));
    SystemWindowState a,b;const Rect pane{10,8,760,270};const auto kind=SystemWindowKind::Performance;
    auto l=system_window_layout(pane,kind,a);
    assert(click(d,a,kind,pane,l.pause,1,now).ok&&a.paused&&!b.paused);
    assert(a.frozen_timings.size()==4&&a.frozen_now==now);
    d.record_timing(SystemTimingLane::Tick,20.,now+1ms);
    d.record_timing(SystemTimingLane::Screen1,6.,now+2ms);
    assert(d.timings().size()==6&&a.frozen_timings.size()==4);
    Theme theme;Surface before(800,300),after(800,300);
    render_system_window(before,theme,pane,kind,d,a,now);
    render_system_window(after,theme,pane,kind,d,a,now+1s);
    assert(std::equal(before.data(),before.data()+before.width()*before.height(),after.data()));
    assert(click(d,a,kind,pane,l.mode,1,now+1s).ok&&a.settings.performance_draw&&!b.settings.performance_draw);
    assert(click(d,a,kind,pane,l.pause,1,now+1s).ok&&!a.paused&&a.frozen_timings.empty());
    for(std::size_t i=0;i<SystemDiagnostics::max_timings+10;++i)d.record_timing(SystemTimingLane::Screen6,2.,now+2s+std::chrono::milliseconds(i));
    assert(d.timings().size()==SystemDiagnostics::max_timings);
    std::cout<<"ok: real measured timing stats, isolated Pause freezes only graph, bounded continuous samples\n";
}
void bounded_paint(){
    SystemDiagnostics d;const auto now=SystemSteadyClock::now();
    d.record_feedback("Synthetic","A very long diagnostic "+std::string(4000,'x'),false,12345);
    Theme theme;
    for(auto kind:{SystemWindowKind::DeskStatus,SystemWindowKind::SystemMonitor,SystemWindowKind::MessageCenter,SystemWindowKind::Performance}){
        for(Rect pane:{Rect{10,11,800,400},Rect{7,9,180,90},Rect{2,3,35,20}}){
            SystemWindowState state;
            if(kind==SystemWindowKind::MessageCenter){state.selected_id=1;state.open_filter=3;}
            Surface s(pane.w+30,pane.h+30);s.clear(0x123456);
            render_system_window(s,theme,pane,kind,d,state,now);
            for(int y=0;y<s.height();++y)for(int x=0;x<s.width();++x)if(!pane.contains(x,y))assert(s.at(x,y)==0x123456);
            assert(!system_window_click(d,state,kind,pane,0,0,1,now).consumed);
        }
    }
    std::cout<<"ok: all four kinds have bounded paint/hit geometry even for very small panes\n";
}
}
int main(){counts_and_status();journal_and_filters();performance();bounded_paint();std::cout<<"all system window tests passed\n";}

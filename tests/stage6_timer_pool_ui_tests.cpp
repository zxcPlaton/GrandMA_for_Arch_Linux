#include "gma2port/ui.hpp"
#include "gma2port/console.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
using namespace gma2port;

namespace {
void grid_editor(){
    Console c{std::shared_ptr<OutputSink>{}};Programmer p;auto s=std::make_unique<SessionState>();s->console=&c;
    TimerPoolWindowState state;const Rect body{9,11,400,320};const PoolGridShape shape{4,4};
    auto layout=[&]{return timer_grid_layout(body,shape,state);};
    auto click=[&](Rect r,int button=1,PendingVerb verb=PendingVerb::None){assert(!r.empty());return timer_grid_click(*s,state,body,shape,r.x+r.w/2,r.y+r.h/2,button,verb);};
    auto slot=[&](int n){return pool_grid_physical_rect(layout().grid,n);};
    auto dispatch=[&](const TimerGridAction& a){assert(a.ok&&!a.command.empty());const auto cmd=parse_command(a.command);(void)p.apply(cmd);auto result=c.apply(cmd,p);if(a.commit_editor)timer_grid_finish_editor(state,result.ok,result.message);assert(result.ok);};
    auto l=layout();assert(l.grid.header_tile&&l.grid.columns==4&&l.grid.rows==4&&l.grid.slot_count()==15);
    assert(!timer_grid_slot_at(l,l.header.x+2,l.header.y+2));
    assert(timer_grid_slot_at(l,slot(3).x+2,slot(3).y+2)==3);
    auto stock=timer_grid_slot(*s,1);assert(stock.occupied&&stock.available&&stock.locked&&stock.name=="Stopwatch");
    assert(!click(slot(1),1,PendingVerb::Edit).ok&&!state.editor);
    auto select=click(slot(1));assert(select.command=="Timer 1");dispatch(select);
    assert(timer_grid_slot(*s,1).selected);
    assert(click(slot(3),1,PendingVerb::Edit).ok&&state.editor&&state.editor->slot==3&&!c.timer_exists(3));
    l=layout();assert(click(l.name).ok&&state.editor->field==TimerPoolEditor::Field::Name);
    assert(timer_grid_key(*s,state,InfoEditKey::Insert,"Synthetic countdown").ok);
    assert(click(l.mode).ok&&state.editor->countdown);assert(click(l.restart).ok&&state.editor->restart_reset);
    assert(click(l.seconds).ok&&timer_grid_key(*s,state,InfoEditKey::Insert,"0").ok);
    assert(!click(l.accept).ok&&state.editor&&!c.timer_exists(3));
    assert(click(l.seconds).ok&&timer_grid_key(*s,state,InfoEditKey::Insert,"37.25").ok);
    auto save=click(l.accept);assert(save.ok&&save.commit_editor&&state.editor&&!c.timer_exists(3));dispatch(save);
    assert(!state.editor&&c.timer(3)&&c.timer(3)->countdown&&c.timer(3)->when_restarting_reset&&c.timer(3)->name=="Synthetic countdown"&&c.timer_value(3)==37.25);
    // Existing name-only edit must not reset or round an unedited Timer duration.
    assert(click(slot(3),3).ok&&state.editor);l=layout();assert(click(l.name).ok);
    assert(timer_grid_key(*s,state,InfoEditKey::Insert,"Renamed timer").ok);
    save=click(l.accept);assert(save.command.find("/countdowntime")==std::string::npos);dispatch(save);
    assert(c.timer(3)->name=="Renamed timer"&&c.timer_value(3)==37.25);
    l=layout();assert(click(l.header).ok&&state.options);l=layout();assert(click(l.action_mode).ok&&state.start_stop);
    assert(click(l.close).ok&&!state.options);auto go=click(slot(3));assert(go.command=="Go Timer 3");dispatch(go);
    assert(timer_grid_slot(*s,3).running&&!click(slot(3),3).ok);
    auto pause=click(slot(3));assert(pause.command=="Pause Timer 3");dispatch(pause);assert(timer_grid_slot(*s,3).paused);
    auto off=click(slot(3),1,PendingVerb::Off);assert(off.command=="Off Timer 3");dispatch(off);
    assert(!timer_grid_slot(*s,3).paused&&!timer_grid_slot(*s,3).running);
    assert(click(slot(3),3).ok&&state.editor);l=layout();
    assert(c.apply(parse_command("Assign Timer 3 /name = Concurrent"),p).ok);
    assert(!click(l.accept).ok&&state.editor&&c.timer(3)->name=="Concurrent");
    assert(timer_grid_key(*s,state,InfoEditKey::Escape).ok&&!state.editor);
    assert(click(slot(15),5).ok&&state.first_slot==5);assert(timer_grid_slot_at(layout(),slot(1).x+2,slot(1).y+2)==5);
    state.first_slot=1;
    Theme theme;Surface surface(430,350);surface.clear(0x123456);render_timer_pool(surface,theme,body,*s,state,shape);
    for(int y=0;y<surface.height();++y)for(int x=0;x<surface.width();++x)if(!body.contains(x,y))assert(surface.at(x,y)==0x123456);
    c.mark_native_stage6_unavailable();auto unknown=timer_grid_slot(*s,1);assert(!unknown.known&&!unknown.occupied&&!unknown.available);
    assert(!click(slot(4)).ok&&!c.timer_exists(4));
    auto& inv=c.stage6().auxiliary.native_timers;inv.state=NativeTimerInventory::State::Ok;
    NativeTimerObject opaque;opaque.slot=4;opaque.name="Opaque";opaque.diagnostic="Unknown native settings";inv.objects.emplace(4,opaque);
    c.install_native_timer_states();unknown=timer_grid_slot(*s,4);assert(unknown.known&&unknown.occupied&&unknown.locked&&!unknown.available&&!unknown.seconds);
    assert(!click(slot(4)).ok&&!click(slot(4),3).ok&&!state.editor&&c.frames_sent()==0);
    std::cout<<"Timer grid actual sparse hit geometry, staged editor -> atomic Assign, real Select/Go/Pause/Off, stale/read-only/no fake/native missing passed\n";
}
}
int main(){grid_editor();
    auto s=std::make_unique<SessionState>();
    assert(!timer_pool_inventory_known(*s)&&timer_pool_items(*s).empty());
    Console c{std::shared_ptr<OutputSink>{}};s->console=&c;
    assert(timer_pool_inventory_known(*s));
    auto rows=timer_pool_items(*s);assert(rows.size()==c.timers().size());
    // Unknown native source clears local factory timers; a missing source is
    // not proof of an empty native pool and never creates Timer 1.
    c.mark_native_stage6_unavailable();
    assert(!timer_pool_inventory_known(*s)&&c.timers().empty()&&timer_pool_items(*s).empty());
    auto& inventory=c.stage6().auxiliary.native_timers;
    inventory.state=NativeTimerInventory::State::Ok;
    NativeTimerObject opaque;opaque.slot=5;opaque.name="Synthetic opaque timer";opaque.diagnostic="Unknown native settings";
    NativeTimerObject decoded;decoded.slot=12;decoded.name="Synthetic countdown";decoded.settings=NativeTimerSettings{true,false,37.25};
    inventory.objects.emplace(12,decoded);inventory.objects.emplace(5,opaque);inventory.known=1;inventory.unavailable=1;
    c.install_native_timer_states();
    assert(timer_pool_inventory_known(*s)&&!c.timer_exists(1)&&!c.timer_exists(5)&&c.timer_exists(12));
    rows=timer_pool_items(*s);assert(rows.size()==2&&rows[0].number=="5"&&rows[0].name=="Synthetic opaque timer [unavailable]"&&!rows[0].active);
    assert(rows[1].number=="12"&&rows[1].name=="Synthetic countdown"&&rows[1].active);
    assert(std::abs(c.timer_value(12)-37.25)<1e-8&&c.frames_sent()==0);
    // Own conversion can drop the native baseline marker while retaining
    // its source scope; explicit origin flag, not native_source(), decides.
    Console converted{std::shared_ptr<OutputSink>{}};auto converted_state=converted.stage6().snapshot();
    converted_state.local_factory_stopwatch=false;assert(converted.restore_stage6(converted_state).ok);
    converted.install_native_timer_states();s->console=&converted;
    assert(!converted.stage6().native_source()&&!timer_pool_inventory_known(*s)&&timer_pool_items(*s).empty());
    std::cout<<"Timer pool actual sparse native + supported runtime rows, unknown visible/refused, no fake Timer 1 or output passed\n";
}

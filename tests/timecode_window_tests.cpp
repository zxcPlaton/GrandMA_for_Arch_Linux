#include "gma2port/timecode_windows.hpp"
#include <cassert>
#include <iostream>
#include <map>
#include <vector>
using namespace gma2port;
namespace {
std::pair<int,int> centre(Rect r){assert(!r.empty());return {r.x+r.w/2,r.y+r.h/2};}
}
int main(){
    TimecodeStore store;
    TimecodeWindowState pool_state,slot_state,timeline;
    const Rect pool_area{7,9,404,405},slot_area{415,9,404,405},tl_area{7,420,812,400};
    const PoolGridShape shape{4,4};
    const auto pool=timecode_window_layout(pool_area,TimecodeWindowKind::Pool,shape);
    const auto clocks=timecode_window_layout(slot_area,TimecodeWindowKind::Slots,shape);
    const auto tl=timecode_window_layout(tl_area,TimecodeWindowKind::Timeline);
    assert(pool.first_physical==3&&pool.visible_slots()==13&&pool.grid.header_tile);
    assert(!pool.info_panel.empty()&&pool.info_panel.w>pool.header.w);
    auto [hx,hy]=centre(pool.header);assert(timecode_window_slot_at(pool,TimecodeWindowKind::Pool,pool_state,hx,hy)==0);
    for(const auto r:pool.source_info){auto [x,y]=centre(r);assert(timecode_window_slot_at(pool,TimecodeWindowKind::Pool,pool_state,x,y)==0);}
    const auto first=timecode_window_card_rect(pool,0);
    assert(first.y==pool.header.y&&first.x>pool.info_panel.x+pool.info_panel.w);
    auto [px,py]=centre(first);
    auto pool_click=[&](Rect r,PendingVerb verb=PendingVerb::None){auto[x,y]=centre(r);return timecode_window_click(store,pool_state,pool_area,shape,TimecodeWindowKind::Pool,x,y,1,verb);};
    auto slot_click=[&](Rect r,PendingVerb verb=PendingVerb::None){auto[x,y]=centre(r);return timecode_window_click(store,slot_state,slot_area,shape,TimecodeWindowKind::Slots,x,y,1,verb);};
    auto timeline_click=[&](Rect r){auto[x,y]=centre(r);return timecode_window_click(store,timeline,tl_area,{},TimecodeWindowKind::Timeline,x,y,1,PendingVerb::None);};
    assert(!timeline_click(tl.play).ok&&!timeline_click(tl.record).ok&&!timeline_click(tl.stop).ok);
    assert(!pool_click(first).ok&&store.objects().empty());
    assert(pool_click(first,PendingVerb::Store).ok&&store.find(1)&&store.find(1)->events.empty());
    assert(!pool_click(first,PendingVerb::Store).ok&&store.objects().size()==1);
    assert(pool_click(first).ok&&store.selected()==1&&store.runtime(1)->transport==TimecodeTransport::Stopped);
    assert(clocks.first_physical==1);
    auto t8=timecode_slot_card_layout(timecode_window_card_rect(clocks,7));
    assert(!t8.generator.empty()&&slot_click(t8.index).ok&&store.selected_slot()==8&&!store.clock(8)->generated);
    assert(slot_click(t8.generator).ok&&store.clock(8)->generated);
    std::vector<TimecodeEvent> sent;
    auto dispatch=[&](const auto&e){sent.push_back(e);return TimecodeResult{true,{}};};
    store.advance(42,dispatch);
    assert(store.clock(8)->tick==42&&sent.empty());
    assert(slot_click(t8.generator).ok&&!store.clock(8)->generated&&sent.empty());
    const auto extra=timecode_window_card_rect(clocks,8);
    auto [ex,ey]=centre(extra);assert(timecode_window_slot_at(clocks,TimecodeWindowKind::Slots,slot_state,ex,ey)==0);
    assert(slot_click(extra).ok&&store.selected_slot()==8&&!store.clock(8)->generated);
    assert(timeline_click(tl.record).ok&&store.runtime(1)->transport==TimecodeTransport::Recording);
    assert(!timeline_click(tl.play).ok);
    assert(store.record_event({0,1,1,TimecodeAction::Go,0,0}).ok);
    store.advance(45,dispatch);
    assert(store.record_event({0,1,101,TimecodeAction::Fader,0,.5}).ok);
    store.advance(55,dispatch);
    assert(store.record_event({0,1,1,TimecodeAction::Off,0,0}).ok);
    assert(timeline_click(tl.stop).ok&&store.runtime(1)->transport==TimecodeTransport::Stopped&&sent.empty());
    const auto tracks=timecode_tracks(store.find(1));assert(tracks.size()==2);
    assert(tracks[0].page==1&&tracks[0].executor==1&&(tracks[0].event_indices==std::vector<std::size_t>{0,2}));
    assert(tracks[1].executor==101&&tracks[1].event_indices[0]==1);
    assert(timecode_event_name(store.find(1)->events[1])=="Fader 50%");
    assert(timeline_click(tl.play).ok&&sent.empty());
    store.advance(1,dispatch);assert(sent.size()==1&&sent[0].executor==1);
    assert(timeline_click(tl.pause).ok&&sent.size()==1);
    store.advance(100,dispatch);assert(sent.size()==1);
    assert(timeline_click(tl.play).ok);store.advance(44,dispatch);assert(sent.size()==2&&sent.back().executor==101);
    store.advance(55,dispatch);assert(sent.size()==3&&sent.back().action==TimecodeAction::Off);
    assert(timeline_click(tl.stop).ok);
    const auto before=store.find(1)->events;
    // Ruler seek is local-only, never replays previous events.
    const std::int64_t tick_at_half=timecode_time_at(tl,timeline,tl.ruler.x+tl.ruler.w/2);
    assert(tick_at_half>=490&&tick_at_half<=510);
    assert(timeline_click(tl.ruler).ok&&store.runtime(1)->tick==store.find(1)->duration&&sent.size()==3);
    assert(timeline_click(tl.tracks).ok&&store.find(1)->events==before&&sent.size()==3);
    assert(timeline_click(tl.zoom_in).ok&&timeline.visible_ticks==500);
    assert(timeline_click(tl.zoom_out).ok&&timeline.visible_ticks==1000);
    assert(timeline_click(tl.pan_right).ok&&timeline.view_start>0);
    assert(timeline_click(tl.pan_left).ok);
    assert(timeline_click(tl.stop).ok);
    // Copy needs two explicit actual pool clicks and never overwrites.
    auto other=timecode_window_card_rect(pool,1);
    assert(pool_click(first,PendingVerb::Copy).keep_pending&&pool_state.copy_source==1);
    assert(pool_click(other,PendingVerb::Copy).ok&&store.find(2)&&store.find(2)->events==before);
    assert(!pool_state.copy_source);
    assert(pool_click(other,PendingVerb::Delete).ok&&!store.find(2));
    assert(timecode_window_click(store,pool_state,pool_area,shape,TimecodeWindowKind::Pool,px,py,5,PendingVerb::None).ok);
    assert(pool_state.first_slot==5);
    // Preserve native identity but never invent native event data or actions.
    TimecodeObject native;native.slot=1000;native.native=true;native.events_known=false;
    auto objects=store.objects();objects.emplace(1000,native);
    assert(store.restore(objects,true,1000,1).ok);
    pool_state.first_slot=1000;
    auto last=timecode_window_card_rect(pool,pool.visible_slots()-1);
    auto [lx,ly]=centre(last);assert(timecode_window_slot_at(pool,TimecodeWindowKind::Pool,pool_state,lx,ly)==1000);
    assert(pool_click(last).ok&&store.selected()==1000);
    assert(!timeline_click(tl.play).ok&&!timeline_click(tl.record).ok&&!timeline_click(tl.stop).ok);
    assert(!pool_click(last,PendingVerb::Delete).ok&&store.find(1000));
    assert(!pool_click(last,PendingVerb::Copy).ok&&timecode_tracks(store.find(1000)).empty());
    assert(store.restore({},false).ok);
    pool_state.first_slot=1;
    assert(!pool_click(first,PendingVerb::Store).ok&&store.objects().empty());
    Theme t;Surface s(830,840);
    render_timecode_window(s,t,pool_area,TimecodeWindowKind::Pool,store,pool_state,shape);
    render_timecode_window(s,t,slot_area,TimecodeWindowKind::Slots,store,slot_state,shape);
    render_timecode_window(s,t,tl_area,TimecodeWindowKind::Timeline,store,timeline);
    assert(store.objects().empty()&&sent.size()==3); // render causes no transport or event mutation
    assert(!timecode_window_click(store,timeline,{},shape,TimecodeWindowKind::Timeline,0,0,1,PendingVerb::None).consumed);
    std::cout<<"Timecode windows: measured header/info-slot mapping, 8 local generators, explicit transport/record/select/seek, actual track/ruler/zoom, native unknown guard; no implicit dispatch PASS\n";
}


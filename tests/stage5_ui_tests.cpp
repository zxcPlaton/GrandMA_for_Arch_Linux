#include "gma2port/ui.hpp"
#include <cassert>
#include <iostream>
#include <memory>
using namespace gma2port;

namespace {
void masks(){
    Console c{std::shared_ptr<OutputSink>{}};Programmer p;
    auto s=std::make_unique<SessionState>();s->console=&c;s->programmer=&p;
    s->selection_pools=&c.selection_pools();s->selection_pool_state=&c.selection_pool_state();
    const ShowSummary show;
    assert(c.patch().set({1,1,1,2}));
    assert(c.patch().set({2,1,10,2}));
    c.patch().set_channel_attribute(1,0,"DIM");c.patch().set_channel_attribute(1,1,"PAN");
    c.patch().set_channel_attribute(2,0,"DIM");c.patch().set_channel_attribute(2,1,"COLORRGB1");
    assert(p.apply(parse_command("Fixture 1 At Pan 30",{"DIM","PAN","COLORRGB1"}),&c.patch()).ok);
    assert((fixture_visible_rows(*s,show)==std::vector<std::size_t>{0,1}));
    assert(fixture_hscroll_layout(*s,1000).total==2);
    refresh_channel_rows(*s,show,true);
    auto addresses=[&]{std::vector<int> out;for(auto i:channel_visible_rows(*s,show))out.push_back(s->channel_rows[i].address);return out;};
    assert((addresses()==std::vector<int>{1,2,10,11}));
    auto mask=[&](unsigned slot){assert(select_mask(c.selection_pools(),c.selection_pool_state(),slot).ok);};
    s->fixture_display.enable_mask=true;s->fixture_display.follow_mask=true;
    s->channel_display.enable_mask=true;s->channel_display.follow_mask=true;
    mask(3); // stock Active Only includes selection, but attrs must be active
    assert((fixture_visible_rows(*s,show)==std::vector<std::size_t>{0}));
    assert(fixture_hscroll_layout(*s,1000).total==1);
    assert((addresses()==std::vector<int>{2}));
    assert(sheet_follow_mask_notice(*s,true).empty()&&sheet_follow_mask_notice(*s,false).empty());
    mask(4); // no Park model: both projections must refuse, preserving genuine rows
    assert(!sheet_follow_mask_notice(*s,true).empty()&&!sheet_follow_mask_notice(*s,false).empty());
    assert((fixture_visible_rows(*s,show)==std::vector<std::size_t>{0,1}));
    assert(fixture_hscroll_layout(*s,1000).total==2);
    assert((addresses()==std::vector<int>{1,2,10,11}));
    auto custom=[&](unsigned slot,MaskPredicate predicate){MaskDefinition d;d.fixtures[0].predicate=d.attributes[0].predicate=predicate;
        assert(put_mask(c.selection_pools(),1,slot,"Synthetic mask",d).ok);mask(slot);};
    StoredCue cue;cue.sequence=12;cue.number=1;cue.attributes[{2,"COLORRGB1"}]=50;c.put_cue(cue);
    c.select_executor_sequence(12);custom(20,MaskPredicate::UsedSelectedSequence);
    assert((fixture_visible_rows(*s,show)==std::vector<std::size_t>{1}));
    assert(fixture_hscroll_layout(*s,1000).total==1);
    assert((addresses()==std::vector<int>{11}));
    c.set_tester_level(2,25);custom(21,MaskPredicate::DmxTested);
    assert((fixture_visible_rows(*s,show)==std::vector<std::size_t>{0}));
    assert(fixture_hscroll_layout(*s,1000).total==1);
    assert((addresses()==std::vector<int>{2}));
    assert(c.frames_sent()==0);
    s->fixture_display.follow_mask=false;
    assert((fixture_visible_rows(*s,show)==std::vector<std::size_t>{0,1}));
    s->fixture_display.follow_mask=true;mask(1);
    assert(fixture_hscroll_layout(*s,1000).total==2);
    assert((addresses()==std::vector<int>{1,2,10,11}));
    std::cout<<"ok: real selected Mask on Fixture and Channel sheets, visible attribute projection/hit indices, actual cue and tester facts, conservative missing-fact fallback\n";
}
void camera_inspection(){
    CameraStore cameras;
    CameraObject source;source.number=1;source.name="Synthetic native";source.pose=StageCamera{};
    source.origin=CameraOrigin::NativePerspective;source.native_type=0;source.step_through.reset();source.diagnostic="Native control data unknown";
    CameraObject local;local.number=2;local.name="Synthetic local";local.pose=StageCamera{};local.pose->yaw=90;
    assert(cameras.replace({{1,source},{2,local}},1).ok);
    auto s=std::make_unique<SessionState>();s->camera_store=&cameras;
    auto& w=s->stage5_windows[0];w.camera_link.fixed_slot=1;
    auto initial=stage_window_camera(*s,0);assert(initial&&initial->yaw==source.pose->yaw);
    auto inspection=*initial;stage_3d_orbit(inspection,20,10);
    assert(stage_camera_inspection_set(w,cameras,inspection));
    assert(stage_window_camera(*s,0)==inspection&&cameras.find(1)->pose==source.pose);
    // Native inspection does not mutate the linked source; another window
    // retains its own camera settings. Persistent View contains only link.
    s->stage5_windows[1].camera_link.fixed_slot=1;
    assert(stage_window_camera(*s,1)==initial);
    auto persisted=w.persistent();assert(persisted.camera_link.fixed_slot==1);
    Stage5WindowState recalled;recalled.restore(persisted);assert(!recalled.camera_inspection_pose);
    assert(cameras.select(2).ok);assert(stage_window_camera(*s,0)==initial);
    w.camera_link.fixed_slot=0;w.clear_camera_inspection();
    assert(stage_window_camera(*s,0)->yaw==90);
    assert(!stage_camera_inspection_set(w,cameras,inspection));
    assert(camera_link_update(cameras,w.camera_link,inspection).ok);
    assert(stage_window_camera(*s,0)==inspection&&cameras.find(1)->pose==source.pose);
    std::cout<<"ok: per-cell local native Stage inspection invalidation, no source modification, genuine local camera update and persistent link\n";
}
}
int main(){masks();camera_inspection();std::cout<<"all stage5 UI tests passed\n";}

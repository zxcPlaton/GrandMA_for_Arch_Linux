#include "gma2port/layout_window.hpp"
#include "gma2port/console.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

using namespace gma2port;
namespace {
void cmd(Console& c,Programmer& p,const std::string& line){
    const auto command=parse_command(line);
    assert(c.apply_programmer(command,p).ok);
    assert(c.apply(command,p).ok);
}
std::pair<int,int> center(Rect r){return {r.x+r.w/2,r.y+r.h/2};}
LayoutWindowAction pointer(LayoutStore& l,Console& c,Programmer& p,LayoutViewState& s,Rect f,LayoutPointerPhase phase,int x,int y,bool ctrl=false){
    return layout_view_pointer(l,c,p,s,f,phase,x,y,1,ctrl);
}
LayoutWindowAction click(LayoutStore& l,Console& c,Programmer& p,LayoutViewState& s,Rect f,int x,int y,bool ctrl=false){
    const auto a=pointer(l,c,p,s,f,LayoutPointerPhase::Press,x,y,ctrl);
    assert(a.consumed);
    if(s.drag!=LayoutDragMode::None)return pointer(l,c,p,s,f,LayoutPointerPhase::Release,x,y,ctrl);
    return a;
}
}
int main(){
    Console c;Programmer p;
    assert(c.patch().set({11,1,11,1,"Fixture Eleven"}));
    assert(c.patch().set({12,1,12,1,"Fixture Twelve"}));
    assert(c.patch().set({23,1,23,1,"Fixture Twenty-three"}));
    cmd(c,p,"Fixture 11 At 40");cmd(c,p,"Fixture 12 At 70");
    cmd(c,p,"Fixture 11 + 12");
    const auto staged=p.raw_values();
    LayoutStore layouts;
    assert(layouts.store(22,p,c.patch()).ok&&!layouts.find(1)&&layouts.find(22));
    const auto* o=layouts.find(22);
    assert(o->elements.size()==2&&o->elements[0].target==11&&o->elements[1].target==12);
    assert(o->elements[0].x==0&&o->elements[1].x==1&&o->grid_x==1&&o->snap_x==.5);
    assert(o->elements[0].width==1&&o->elements[0].height==1);
    assert(!layouts.store(22,p,c.patch()).ok);
    assert(layouts.store(22,p,c.patch(),LayoutStoreMethod::Merge).ok&&layouts.find(22)->elements.size()==2);
    cmd(c,p,"Fixture 12 + 23");
    assert(layouts.store(22,p,c.patch(),LayoutStoreMethod::Merge).ok&&layouts.find(22)->elements.size()==3);
    assert(layouts.find(22)->elements.back().x==2);
    assert(layouts.select(22).ok&&layouts.selected()==22);
    assert(layouts.label(22,"Actual layout").ok);
    assert(layouts.copy(22,99).ok&&!layouts.copy(22,99).ok&&layouts.find(99)->name=="Actual layout");
    assert(layouts.copy(99,101,true).ok&&!layouts.find(99)&&layouts.find(101));
    assert(layouts.select(101).ok&&layouts.selected()==101&&layouts.erase(101).ok&&layouts.selected()==0);
    assert(layouts.select(22).ok);
    assert(!layouts.label(22,"invalid\n").ok&&!layouts.erase(9999).ok);
    assert(p.raw_values()==staged);
    // Geometry edits are transactional, preserve the programmer and spacing.
    const auto ids=std::vector<std::uint32_t>{layouts.find(22)->elements[0].element_id,layouts.find(22)->elements[1].element_id};
    assert(layouts.move_elements(22,ids,.61,.26).ok);
    assert(layouts.find(22)->elements[0].x==.5&&layouts.find(22)->elements[1].x==1.5&&layouts.find(22)->elements[0].y==.5);
    const auto before=*layouts.find(22);
    assert(!layouts.resize_elements(22,ids,-10,0).ok&&*layouts.find(22)==before);
    assert(!layouts.move_elements(22,{ids.front(),99999},1,2).ok&&*layouts.find(22)==before);
    assert(!layouts.move_elements(22,ids,std::numeric_limits<double>::quiet_NaN(),0).ok);
    assert(layouts.resize_elements(22,ids,.5,0).ok&&layouts.find(22)->elements[0].width==1.5);
    assert(layouts.resize_elements(22,ids,-.5,0).ok);
    assert(layouts.move_elements(22,{layouts.find(22)->elements[2].element_id},2,0).ok);
    LayoutElement rectangle;rectangle.kind=LayoutElementKind::Rectangle;rectangle.x=-1;rectangle.y=2;rectangle.fill=0x304050;
    assert(layouts.insert_element(22,rectangle).ok);
    LayoutElement annotation;annotation.kind=LayoutElementKind::Text;annotation.x=-1;annotation.y=-2;annotation.width=2;annotation.label="STAGE LEFT";
    assert(layouts.insert_element(22,annotation).ok);
    LayoutElement duplicate;duplicate.kind=LayoutElementKind::Fixture;duplicate.target=11;
    assert(!layouts.insert_element(22,duplicate).ok);

    // Independent fitted transforms: one layout two different windows.
    const Rect frame{10,10,700,400};
    LayoutViewState state,other;
    assert(layout_view_number(layouts,state)==22);
    const auto g=layout_window_geometry(frame,state);
    auto tr=layout_transform(g.canvas,layouts.find(22),state.settings);
    auto small=layout_transform({0,0,180,120},layouts.find(22),other.settings);
    for(const auto& e:layouts.find(22)->elements){
        auto [x,y]=center(tr.project(e));assert(g.canvas.contains(x,y));
        auto w=tr.world(x,y);assert(std::abs(w.first-e.x)<1/tr.pixels_per_unit&&std::abs(w.second-e.y)<1/tr.pixels_per_unit);
        auto [sx,sy]=center(small.project(e));assert(small.canvas.contains(sx,sy));
    }
    const auto& e1=layouts.find(22)->elements[0];auto [x1,y1]=center(tr.project(e1));
    const auto& e2=layouts.find(22)->elements[1];auto [x2,y2]=center(tr.project(e2));
    assert(layout_hit(*layouts.find(22),tr,x1,y1)==e1.element_id);
    assert(layout_hit(*layouts.find(22),tr,x2,y2)==e2.element_id);
    // Select/ctrl toggle through the real programmer; output values unaffected.
    assert(click(layouts,c,p,state,frame,x1,y1).ok&&p.selection()==std::vector<int>{11});
    assert(click(layouts,c,p,state,frame,x2,y2,true).ok&&(p.selection()==std::vector<int>{11,12}));
    assert(click(layouts,c,p,state,frame,x1,y1,true).ok&&p.selection()==std::vector<int>{12});
    assert(p.raw_values()==staged);
    const auto count=c.frames_sent();static_cast<void>(c.tick(0,false));assert(c.frames_sent()==count);
    assert(c.output_values().at(11)==40&&c.output_values().at(12)==70);
    Surface image(760,460);Theme theme;render_layout_view(image,theme,frame,layouts,c,&p,state);
    const auto normal=tr.project(e1),selected=tr.project(e2);
    assert(image.at(normal.x,normal.y)==e1.outline&&image.at(selected.x,selected.y)==theme.accent);
    // Lasso selects exactly the members reached through real geometry.
    int x0=normal.x+1,y0=normal.y+1,xr=selected.x+selected.w-1,yr=selected.y+selected.h-1;
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Press,x0,y0).consumed);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Motion,xr,yr).consumed);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Release,xr,yr).ok);
    assert((p.selection()==std::vector<int>{11,12}));
    // Setup local selection and bounded position edit; no programmer mutation.
    auto [setupx,setupy]=center(g.setup);assert(click(layouts,c,p,state,frame,setupx,setupy).ok&&state.setup);
    const auto selected_before=p.selection();
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Press,x1,y1).consumed&&state.drag==LayoutDragMode::SetupMove);
    const int move=static_cast<int>(std::lround(tr.pixels_per_unit*.55));
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Motion,x1+move,y1).consumed);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Release,x1+move,y1).ok);
    assert(layouts.find(22)->elements[0].x==1.0&&p.selection()==selected_before&&p.raw_values()==staged);
    // Camera from current drag remains stable, other view settings untouched.
    assert(!state.settings.auto_fit&&other.settings.auto_fit);
    auto fitted=layout_transform(g.canvas,layouts.find(22),state.settings);
    const auto world_before=fitted.world(x1,y1);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::WheelUp,x1,y1).ok);
    auto zoomed=layout_transform(g.canvas,layouts.find(22),state.settings);
    const auto world_after=zoomed.world(x1,y1);
    assert(zoomed.pixels_per_unit>fitted.pixels_per_unit&&std::abs(world_after.first-world_before.first)<1e-8&&std::abs(world_after.second-world_before.second)<1e-8);
    auto [tx,ty]=center(g.move_select);assert(click(layouts,c,p,state,frame,tx,ty).ok&&state.settings.tool==LayoutTool::Move);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Press,x1,y1).consumed);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Motion,x1+40,y1+30).consumed);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Release,x1+40,y1+30).ok);
    assert(state.settings.center_x<zoomed.center_x&&state.settings.center_y>zoomed.center_y);
    // A view-bound fixed layout remains same while Link Selected follows other pool choice.
    assert(layouts.copy(22,3).ok);
    other.settings.linked_layout=22;
    assert(layouts.select(3).ok&&layout_view_number(layouts,state)==3&&layout_view_number(layouts,other)==22);
    // Stale cross-host edit can't move either layout.
    state.settings.tool=LayoutTool::Move;
    auto [cx,cy]=center(g.canvas);
    assert(pointer(layouts,c,p,state,frame,LayoutPointerPhase::Press,cx,cy).consumed);
    assert(layouts.select(22).ok);
    assert(!pointer(layouts,c,p,state,frame,LayoutPointerPhase::Release,cx+10,cy).ok);
    assert(state.drag==LayoutDragMode::None);
    // Distinguish unavailable raw/native objects from a known empty slot.
    LayoutStore unknown;
    LayoutObject partial;partial.number=7;partial.name="Partial";partial.completeness=LayoutCompleteness::Partial;partial.unknown_items=2;partial.diagnostic="Native children undecoded";
    LayoutElement ref;ref.element_id=7;ref.kind=LayoutElementKind::Unresolved;ref.label="Unknown reference";
    partial.elements={ref};
    assert(unknown.replace({{7,partial}},7,false).ok);
    assert(!unknown.store(1,p,c.patch()).ok&&!unknown.erase(7).ok&&!unknown.copy(7,11).ok);
    assert(!unknown.move_elements(7,{7},1,1).ok);
    auto invalid=partial;invalid.completeness=LayoutCompleteness::Complete;
    assert(!unknown.replace({{7,invalid}},7,true).ok&&unknown.find(7)->completeness==LayoutCompleteness::Partial);
    LayoutViewState us;const auto ug=layout_window_geometry(frame,us);
    auto [ux,uy]=center(ug.canvas);assert(!click(unknown,c,p,us,frame,ux,uy).ok&&p.selection()==selected_before);
    auto [usx,usy]=center(ug.setup);assert(!click(unknown,c,p,us,frame,usx,usy).ok&&!us.setup);
    // The Layout Pool uses real sparse grid address routing (header not slot).
    LayoutStore pool;LayoutPoolState ps;const Rect body{0,0,480,260};const PoolGridShape shape{5,4};
    const auto grid=pool_grid_layout(body,shape);
    auto [hx,hy]=center(pool_grid_header(grid));assert(layout_pool_slot_at(body,shape,ps,hx,hy)==0);
    auto [bx,by]=center(pool_grid_rect(grid,4));assert(layout_pool_slot_at(body,shape,ps,bx,by)==5);
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,bx,by,1,PendingVerb::Store).ok&&pool.find(5));
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,bx,by,1,PendingVerb::None).ok&&pool.selected()==5);
    auto [dx,dy]=center(pool_grid_rect(grid,6));
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,bx,by,1,PendingVerb::Copy).keep_pending);
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,dx,dy,1,PendingVerb::Copy).ok&&pool.find(7));
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,bx,by,1,PendingVerb::Store).keep_pending&&ps.pending_store==5);
    // Modal consumes clicks on underlying pool; Cancel button is drawn/hit by same dialog.
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,dx,dy,1,PendingVerb::Store).keep_pending&&ps.pending_store==5);
    const auto chosen=layout_pool_click(pool,p,c.patch(),ps,body,shape,153,150,1,PendingVerb::Store);
    assert(chosen.ok&&!ps.pending_store);
    assert(pool.find(5)->elements.size()==2);
    // Cross-host model or programmer changes invalidate an unfinished Store/Copy.
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,bx,by,1,PendingVerb::Store).keep_pending);
    cmd(c,p,"Fixture 23");
    assert(!layout_pool_click(pool,p,c.patch(),ps,body,shape,153,150,1,PendingVerb::Store).ok&&!ps.pending_store);
    assert(pool.find(5)->elements.size()==2);
    assert(layout_pool_click(pool,p,c.patch(),ps,body,shape,bx,by,1,PendingVerb::Copy).keep_pending);
    assert(pool.label(5,"Changed").ok);
    assert(!layout_pool_click(pool,p,c.patch(),ps,body,shape,dx,dy,1,PendingVerb::Copy).ok&&!ps.copy_source);
    // Legacy raw Channel namespace is separate from logical Fixture keys.
    Console raw_console;Programmer raw_prog;
    cmd(raw_console,raw_prog,"Channel 5 At 50");cmd(raw_console,raw_prog,"Channel 5 + 9");
    LayoutStore channel_layout;assert(channel_layout.store(1,raw_prog,raw_console.patch()).ok);
    assert(channel_layout.select(1).ok&&channel_layout.find(1)->elements[0].kind==LayoutElementKind::RawChannel);
    LayoutViewState channel_state;
    const auto channel_geometry=layout_window_geometry(frame,channel_state);
    auto channel_transform=layout_transform(channel_geometry.canvas,channel_layout.find(1),channel_state.settings);
    auto [chx,chy]=center(channel_transform.project(channel_layout.find(1)->elements[1]));
    assert(click(channel_layout,raw_console,raw_prog,channel_state,frame,chx,chy).ok&&raw_prog.selection()==std::vector<int>{9}&&raw_prog.selection_kind()==ObjectKind::Channel);
    const auto raw_count=raw_console.frames_sent();static_cast<void>(raw_console.tick(0,false));
    assert(raw_console.dmx_frame(1)[4]>=127&&raw_console.dmx_frame(1)[4]<=128&&raw_console.frames_sent()==raw_count);
    const auto raw_level=layout_element_intensity(raw_console,channel_layout.find(1)->elements.front());
    assert(raw_level&&std::abs(*raw_level-50)<.5);
    // Native cues carry raw channels, not a Fixture programmer value.
    // Read their actual effective dimmer byte from the shared DMX frame.
    Console native_console;Programmer native_programmer;
    assert(native_console.patch().set({77,1,77,1,"Synthetic native fixture"}));
    StoredCue cue;cue.sequence=1;cue.number=1;cue.channels[77]=80;native_console.put_cue(cue);
    const auto go=parse_command("Go Sequence 1");assert(native_console.apply(go,native_programmer).ok);
    static_cast<void>(native_console.tick(0,false));
    LayoutElement native_element;native_element.element_id=1;native_element.kind=LayoutElementKind::Fixture;native_element.target=77;
    const auto native_intensity=layout_element_intensity(native_console,native_element);
    assert(native_intensity&&std::abs(*native_intensity-80)<.5&&native_console.frames_sent()==0);

    LayoutElement fixture;fixture.kind=LayoutElementKind::Fixture;fixture.target=77;fixture.x=3;
    assert(channel_layout.insert_element(1,fixture).ok);
    channel_transform=layout_transform(channel_geometry.canvas,channel_layout.find(1),channel_state.settings);
    auto [fx,fy]=center(channel_transform.project(channel_layout.find(1)->elements.back()));
    assert(!click(channel_layout,raw_console,raw_prog,channel_state,frame,fx,fy,true).ok&&raw_prog.selection()==std::vector<int>{9});
    // A native/unknown reference is never silently selected by coincidental ID.
    auto authored=PatchEntry{77,1,77,1};authored.channel_id=5;authored.authored_channel_id=true;
    assert(raw_console.patch().set(authored));
    channel_transform=layout_transform(channel_geometry.canvas,channel_layout.find(1),channel_state.settings);
    auto [rwx,rwy]=center(channel_transform.project(channel_layout.find(1)->elements.front()));
    assert(!click(channel_layout,raw_console,raw_prog,channel_state,frame,rwx,rwy).ok&&raw_prog.selection()==std::vector<int>{9});
    Surface pool_img(480,260);render_layout_pool(pool_img,theme,body,pool,ps,shape);
    assert(c.frames_sent()==count&&p.raw_values()==staged);
    std::cout<<"Layout: sparse authored model, native unavailable, actual programmer, real intensity, bounded Setup, independent camera/link, Pool hit/commands PASS\n";
}

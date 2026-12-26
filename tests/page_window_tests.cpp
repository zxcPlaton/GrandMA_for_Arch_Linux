#include "gma2port/page_windows.hpp"
#include "gma2port/universe_window.hpp"
#include <cassert>
#include <iostream>
#include <map>
#include <vector>

using namespace gma2port;
namespace {
std::pair<int,int> centre(Rect r){assert(!r.empty());return {r.x+r.w/2,r.y+r.h/2};}
}
int main(){
    ExecutorBank bank;
    std::vector<Executor> slots(289*ExecutorBank::kPhysicalPageSize);
    for(std::size_t n=0;n<slots.size();++n)slots[n].number=static_cast<int>(n+1);
    auto& a=slots[0];a.sequence=2;a.native_record_present=a.native_occupied=true;a.native_target_class=93;a.native_target_id=17;
    auto& b=slots[100];b.sequence=9;b.native_record_present=b.native_occupied=true;b.native_target_class=93;b.native_target_id=19;
    auto& unknown=slots[200];unknown.native_record_present=unknown.native_occupied=true;unknown.native_target_class=81;unknown.native_target_id=3;
    auto& empty=slots[201];empty.native_record_present=true;empty.native_target_id=0xffffffff;
    bank.restore_slots(std::move(slots),ExecutorAddressing::NativePhysical);
    assert(bank.set_page_labels({{0,""},{2,"Sparse page"},{288,"Actual high page"}}));
    PageWindowContext ctx{&bank,0,2};
    const auto first=page_window_card(PageWindowKind::Exec,1,ctx);
    assert(first.state==PageCardState::NativeStored&&first.label=="Page 1"&&first.complete_physical_namespace);
    assert(first.fader_selected&&!first.button_selected);
    assert(first.domains[0].available==30&&first.domains[0].assigned==1);
    assert(first.domains[1].available==30&&first.domains[1].assigned==1);
    assert(first.domains[2].available==20&&first.domains[2].assigned==0);
    assert(first.domains[2].unresolved_occupied==1&&first.domains[2].explicit_unassigned==1);
    const auto third=page_window_card(PageWindowKind::Exec,3,ctx);
    assert(third.label=="Sparse page"&&third.button_selected&&!third.fader_selected&&third.state==PageCardState::NativeStored);
    assert(page_window_card(PageWindowKind::Exec,2,ctx).state==PageCardState::Absent);
    assert(page_window_card(PageWindowKind::Exec,289,ctx).label=="Actual high page");
    assert(page_window_card(PageWindowKind::Channel,1,ctx).state==PageCardState::Unknown);
    assert(!page_window_card(PageWindowKind::Channel,1,ctx).selectable());
    const Rect body{7,9,500,180};const PoolGridShape shape{5,3};
    auto g=pool_grid_layout(body,shape);PageWindowState st{};
    auto [x,y]=centre(pool_grid_rect(g,0));
    auto hit=page_window_click(body,shape,PageWindowKind::Exec,st,ctx,x,y,1,PendingVerb::None);
    assert(hit.consumed&&hit.ok&&hit.page==0&&ctx.fader_page==0&&ctx.button_page==2);
    auto [nx,ny]=centre(pool_grid_rect(g,1));
    auto missing=page_window_click(body,shape,PageWindowKind::Exec,st,ctx,nx,ny,1,PendingVerb::Select);
    assert(missing.consumed&&!missing.ok&&!missing.page);
    auto channel=page_window_click(body,shape,PageWindowKind::Channel,st,ctx,x,y,1,PendingVerb::None);
    assert(channel.consumed&&!channel.ok&&!channel.page);
    auto mutation=page_window_click(body,shape,PageWindowKind::Exec,st,ctx,x,y,1,PendingVerb::Delete);
    assert(mutation.consumed&&!mutation.ok&&bank.executors()[0].sequence==2);
    auto [hx,hy]=centre(pool_grid_header(g));
    assert(!page_window_click(body,shape,PageWindowKind::Exec,st,ctx,hx,hy,1,PendingVerb::None).page);
    st.first_slot=289;
    assert(page_window_slot_at(body,shape,st,x,y)==289);
    assert(page_window_click(body,shape,PageWindowKind::Exec,st,ctx,x,y,1,PendingVerb::Select).page==288);
    const auto before=st.first_slot;
    assert(page_window_click(body,shape,PageWindowKind::Exec,st,ctx,x,y,4,PendingVerb::None).ok);
    assert(st.first_slot==before-5);
    st.first_slot=9999;assert(page_window_slot_at(body,shape,st,x,y)==999-g.slot_count()+1);

    ExecutorBank local;local.new_show();
    PageWindowContext lc{&local,0,0};
    assert(page_window_card(PageWindowKind::Exec,1,lc).state==PageCardState::LocalPage);
    assert(local.make_physical_page_available(1));
    assert(page_window_card(PageWindowKind::Exec,2,lc).state==PageCardState::Absent); // allocation not stored page
    assert(local.assign_sequence(220,7));
    assert(page_window_card(PageWindowKind::Exec,2,lc).state==PageCardState::LocalPage);
    assert(page_window_card(PageWindowKind::Exec,2,lc).domains[0].assigned==1);
    assert(local.page_labels().empty()); // local caption is never fake imported metadata
    ExecutorBank fallback;std::vector<Executor> packed(30);
    packed[0].native_record_present=packed[0].native_occupied=true;packed[0].native_target_class=93;packed[0].sequence=1;
    fallback.restore_slots(std::move(packed),ExecutorAddressing::NativeButtons);
    auto partial=page_window_card(PageWindowKind::Exec,1,{&fallback,0,0});
    assert(partial.state==PageCardState::PartialPage&&!partial.complete_physical_namespace);
    assert(partial.domains[0].available==0&&partial.domains[1].available==0&&partial.domains[2].assigned==1);
    assert(page_window_card(PageWindowKind::Exec,2,{&fallback,0,0}).state==PageCardState::Unknown);
    assert(!page_window_card(PageWindowKind::Exec,1,{}).selectable());

    PatchTable patch;
    assert(patch.set({1,1,510,3}));assert(patch.set({2,3,1,4}));assert(patch.set({3,3,10,2}));
    assert(patch.set({4,65535,512,1}));
    const auto inv=universe_inventory(patch);
    assert(inv.size()==3&&inv.at(1)==(UniverseUsage{1,3})&&inv.at(3)==(UniverseUsage{2,6})&&inv.at(65535)==(UniverseUsage{1,1}));
    UniverseWindowContext uc{&patch,1,nullptr};UniverseWindowState us{};
    assert(universe_window_card(1,uc,inv).selected&&universe_window_card(1,uc,inv).usage==(UniverseUsage{1,3}));
    assert(universe_window_card(2,uc,inv).usage==(UniverseUsage{}));
    assert(!universe_window_card(3,{},{}).usage);
    assert(universe_window_click(body,shape,us,uc,nx,ny,1,PendingVerb::Select).selected_universe==2);
    assert(uc.selected_universe==1&&patch.entries().size()==4); // view request only, no route mutation
    assert(!universe_window_click(body,shape,us,uc,nx,ny,1,PendingVerb::Store).ok);
    us.first_slot=65535;
    auto [lx,ly]=centre(pool_grid_rect(g,g.slot_count()-1));
    assert(universe_window_slot_at(body,shape,us,lx,ly)==65535);
    assert(universe_window_click(body,shape,us,uc,lx,ly,1,PendingVerb::None).selected_universe==65535);
    assert(!universe_window_click(body,shape,us,uc,hx,hy,1,PendingVerb::None).selected_universe);
    Surface surface(520,200);Theme theme;
    render_page_window(surface,theme,body,PageWindowKind::Exec,{},ctx,shape);
    render_page_window(surface,theme,body,PageWindowKind::Channel,{},ctx,shape);
    render_universe_window(surface,theme,body,{},uc,shape);
    // Tiny empty geometry and invalid indices remain inert.
    assert(!page_window_click({},shape,PageWindowKind::Exec,st,ctx,0,0,1,PendingVerb::None).consumed);
    assert(!universe_window_click({},shape,us,uc,0,0,1,PendingVerb::None).consumed);
    std::cout<<"Page/Universe windows: exact sparse native identity, independent physical domains, unknown channel pages, authored local controls, real patch occupancy and selection-only actions\n";
}


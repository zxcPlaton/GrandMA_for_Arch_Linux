#include "gma2port/console_programming_access.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
namespace {void apply(Programmer&p,const char* text,const PatchTable* patch=nullptr){auto r=p.apply(parse_command(text),patch);assert(r.ok);}}
int main(){
 SelectionPools pools=SelectionPools::factory();SelectionPoolState state;PatchTable patch;Programmer p;
 const std::vector<std::string> names{"DIM","RED"};const std::vector<std::uint32_t> indices{0,7};
 ProgrammingAccessContext ctx{pools,state,patch,names,indices};ConsoleProgrammingAccess core;
 assert(put_world(pools,7,"Fixtures 1/3",{false,{1,3},AttributeMembership{true}}).ok);
 assert(put_world(pools,9,"Restricted dim",{false,{1,3},AttributeMembership{false,{},{"DIM"}}}).ok);
 assert(put_filter(pools,2,"Dim",{AttributeMembership{false,{},{"DIM"}},1u}).ok);
 assert(put_filter(pools,3,"Red",{AttributeMembership{false,{},{ "RED"}},1u}).ok);
 assert(put_matricks(pools,1,7,"Two",{2}).ok);
 Programmer::Preset look;look.values[0]=50;look.attributes[{1,"red"}]=23;
 p.set_presets({{Programmer::preset_key(0,1),look}});apply(p,"Fixture 1 + 2 + 3");apply(p,"Preset 0.1");
 apply(p,"Fixture 2 At Red 71");apply(p,"Fixture 1 + 2 + 3");
 auto outside=p.preset_links().dimmers.at(2);
 assert(!core.activate_world(ctx,7,p).ok&&state.selected_world==1);
 assert(!core.select_matricks_pool(ctx,7,p).ok&&state.selected_matricks==1);
 core.set_readiness({true,true,false});
 assert(!core.activate_world(ctx,9,p).ok&&state.selected_world==1); // attr coverage not claimed
 const auto old_values=p.raw_values();const auto old_attrs=p.attributes();const auto old_links=p.preset_links();
 assert(core.activate_world(ctx,7,p).ok&&state.selected_world==7&&p.selection()==std::vector<int>({1,3}));
 assert(p.raw_values()==old_values&&p.attributes()==old_attrs&&p.preset_links()==old_links);
 assert(core.guard(ctx,ProgrammingAccessRoute::Playback).empty()&&core.guard(ctx,ProgrammingAccessRoute::SafetyRelease).empty());
 for(auto r:{ProgrammingAccessRoute::PatchMutation,ProgrammingAccessRoute::DirectCueParameterEdit,ProgrammingAccessRoute::DmxTesterWrite,ProgrammingAccessRoute::Solo,ProgrammingAccessRoute::LayoutMutation})
   assert(!core.guard(ctx,r).empty());
 // Critical double-policy case: the only edit matching Red Filter is an
 // outside-world edit. The valid dim write is filtered out, not a false success.
 assert(call_filter(pools,state,3).ok);
 Programmer candidate=p;apply(candidate,"Fixture 1 At 60");apply(candidate,"Fixture 2 At Red 80");apply(candidate,"Fixture 1 + 2 + 3");
 assert(!core.commit_value_edit(ctx,candidate,p,ObjectKind::Fixture).ok);
 assert(candidate.raw_values()==old_values&&candidate.attributes()==old_attrs&&candidate.preset_links()==old_links&&state.called_filter==3);
 // Real mixed candidate: Red1 passes World+Filter, Red2 and Dim1 denied.
 candidate=p;apply(candidate,"Fixture 1 At 60");apply(candidate,"Fixture 1 At Red 44");apply(candidate,"Fixture 2 At Red 80");
 apply(candidate,"Fixture 1 + 2 + 3");
 assert(core.commit_value_edit(ctx,candidate,p,ObjectKind::Fixture).ok);
 assert(!state.called_filter&&candidate.raw_values()==old_values&&candidate.attributes().at({1,"red"})==44&&candidate.attributes().at({2,"red"})==71);
 assert(candidate.preset_links().dimmers.at(2)==outside&&candidate.selection()==std::vector<int>({1,3}));
 p=std::move(candidate);
 // Actual mixed external selection projection and MAtricks adoption.
 candidate=p;apply(candidate,"Fixture 3 + 2 + 1");
 assert(core.commit_external_selection(ctx,candidate,p,ObjectKind::Fixture).ok&&candidate.selection()==std::vector<int>({3,1}));
 p=std::move(candidate);
 assert(core.select_matricks_pool(ctx,7,p).ok&&state.matricks.interleave==2&&p.selection()==std::vector<int>({3,1}));
 assert(core.matricks_action(ctx,{MatricksRouteAction::Next},p).ok&&p.selection()==std::vector<int>({3}));
 candidate=p;apply(candidate,"At 82");assert(core.commit_value_edit(ctx,candidate,p).ok);p=std::move(candidate);
 assert(core.matricks_action(ctx,{MatricksRouteAction::All},p).ok&&p.selection()==std::vector<int>({3,1}));
 // Store snapshot keeps exact allowed fixtures and Filter subset; no one-use
 // consumption on mere preparation or refused actual backend operation.
 assert(call_filter(pools,state,2).ok);auto prepared=core.prepare_store(ctx,p);
 assert(prepared.ok&&prepared.programmer.raw_values().size()==2&&prepared.programmer.raw_values().at(3)==82&&prepared.programmer.raw_values().at(1)==50);
 assert(prepared.programmer.raw_values().count(2)==0&&prepared.programmer.attributes().empty()&&p.raw_values().at(2)==50);
 core.finish_store(ctx,prepared,false);assert(state.called_filter==2);
 core.finish_store(ctx,prepared,true);assert(!state.called_filter);
 // Scoped three-step Clear must not erase inaccessible active records nor
 // stall on them; sticky and MAtricks reset only on accessible completion.
 assert(set_temporary_filter(state,{AttributeMembership{true},1u},true).ok);
 assert(core.clear(ctx,p).ok&&state.temporary_filter&&state.matricks.interleave==2&&p.selection().empty());
 assert(core.clear(ctx,p).ok&&state.temporary_filter&&p.released_values().count(1)&&p.raw_values().at(2)==50);
 assert(core.clear(ctx,p).ok&&!state.temporary_filter&&state.matricks.interleave==1&&state.selected_matricks==1);
 assert(p.raw_values().at(2)==50&&p.attributes().at({2,"red"})==71&&p.preset_links().dimmers.at(2)==outside);
 // World-scoped Off with a mixed explicit target leaves denied content.
 candidate=p;apply(candidate,"Fixture 1 At 61");assert(core.commit_value_edit(ctx,candidate,p,ObjectKind::Fixture).ok);p=std::move(candidate);
 assert(core.off(ctx,p,parse_command("Off Fixture 1 + 2")).ok&&p.raw_values().count(1)==0&&p.raw_values().at(2)==50);
 assert(!core.off(ctx,p,parse_command("Off Fixture 2")).ok&&p.raw_values().at(2)==50);
 assert(!core.store_world(ctx,p,12,"All denied",true).ok);
 // Full recovery preserves inaccessible original values, then permits ordinary
 // programming without restriction.
 assert(core.activate_world(ctx,1,p).ok);
 candidate=p;apply(candidate,"Fixture 2 At 95");assert(core.commit_value_edit(ctx,candidate,p,ObjectKind::Fixture).ok);
 assert(candidate.raw_values().at(2)==95);p=std::move(candidate);
 // Unknown imported World never masquerades as Full, but explicit playback
 // and Full selection are recoverable.
 WorldPoolObject unknown;unknown.origin={0,42,68,true,0,0};pools.worlds.emplace(42,unknown);
 state.selected_world=42;assert(!core.guard(ctx,ProgrammingAccessRoute::ValueEdit).empty()&&core.guard(ctx,ProgrammingAccessRoute::Playback).empty());
 assert(core.activate_world(ctx,1,p).ok);
 std::cout<<"Console programming access core: readiness, one exact World+Filter intersection, real selection/MAtricks, Store/Off/Clear, guarded bypass and preserved values/links pass\n";
}

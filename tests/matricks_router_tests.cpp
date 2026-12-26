#include "gma2port/matricks_router.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
namespace {
void apply(Programmer&p,const char* text){auto r=p.apply(parse_command(text));assert(r.ok);}
void selected(const Programmer&p,std::initializer_list<int> want){assert(p.selection()==std::vector<int>(want));}
}
int main(){
 auto pool=SelectionPools::factory();SelectionPoolState state;MatricksRouter router;Programmer p;
 assert(put_matricks(pool,1,7,"Interleave 2",{2}).ok);
 Programmer::Preset look;look.values[0]=38;look.attributes[{1,"red"}]=72;
 p.set_presets({{Programmer::preset_key(0,1),look}});
 apply(p,"Fixture 8 + 1 + 7 + 3 + 9");apply(p,"Preset 0.1");
 auto saved_values=p.raw_values();auto saved_attrs=p.attributes();auto saved_links=p.preset_links();
 assert(router.adopt_external(p,pool,state).ok);
 assert(router.select_pool(pool,state,7,p).ok);selected(p,{8,1,7,3,9});
 auto run=[&](std::string_view text,std::optional<MatricksDomain> domain={}){
    auto cmd=parse_matricks_route(text);assert(cmd.recognized&&cmd.command);
    auto r=router.execute(pool,state,*cmd.command,p,nullptr,std::move(domain));if(!r.ok)std::cerr<<text<<": "<<r.message<<'\n';assert(r.ok);
 };
 auto refuse=[&](std::string_view text,std::optional<MatricksDomain> domain={}){
    auto cmd=parse_matricks_route(text);assert(cmd.recognized&&cmd.command);
    const auto before=p.selection();const auto id=state.selected_matricks;const auto def=state.matricks;
    auto r=router.execute(pool,state,*cmd.command,p,nullptr,std::move(domain));assert(!r.ok);
    assert(p.selection()==before&&state.selected_matricks==id&&state.matricks==def);
 };
 run("Next");selected(p,{8,7,9});run("Next");selected(p,{1,3});refuse("Next");
 run("Previous");selected(p,{8,7,9});
 run("All");selected(p,{8,1,7,3,9});
 run("Prev");selected(p,{1,3});run("All");
 run("PrevRow");selected(p,{9});refuse("NextRow");
 // Column 2 does not exist in the ragged last row: refuse instead of
 // inventing a wrap or advancing to an unrelated fixture.
 refuse("Previous");selected(p,{9});
 run("AllRows");selected(p,{8,1,7,3,9});
 run("NextRow");selected(p,{8,1});run("NextRow");selected(p,{7,3});run("Next");selected(p,{7});
 run("All");selected(p,{7,3}); // All resets X, Y retained
 run("AllRows");selected(p,{8,1,7,3,9});
 run("Next");selected(p,{8,7,9});run("MAtricks Toggle");selected(p,{8,1,7,3,9});
 run("MAtricks Toggle");selected(p,{8,7,9});run("MAtricks Off");selected(p,{8,1,7,3,9});
 run("MAtricks Off");selected(p,{8,1,7,3,9});run("MAtricks On");selected(p,{8,7,9});
 assert(!router.store_simple(pool,state,17,"Cannot encode active X").ok&&!pool.profiles.at(1).matricks.count(17));
 run("All");assert(router.store_simple(pool,state,17,"Authored simple").ok&&pool.profiles.at(1).matricks.at(17).definition->interleave==2);
 assert(p.raw_values()==saved_values&&p.attributes()==saved_attrs&&p.preset_links()==saved_links);
 // A wholly new command selection equal to the old projection must be
 // deliberately adopted; it may not resurrect hidden fixtures.
 run("Next");selected(p,{8,7,9});apply(p,"Fixture 8 + 7 + 9");
 assert(router.adopt_external(p,pool,state).ok);run("Next");selected(p,{8,9});run("All");selected(p,{8,7,9});
 // A changed external selection is detected even if a legacy caller forgot
 // the explicit adoption hook; exact ordered IDs replace the old base.
 apply(p,"Fixture 11 + 12 + 13 + 14");run("Next");selected(p,{11,13});run("All");selected(p,{11,12,13,14});
 run("MAtricksInterleave 2.2");selected(p,{12,14});assert(state.selected_matricks==0&&state.matricks.interleave==2);
 run("MI +");selected(p,{11,12,13,14});assert(state.matricks.interleave==3);
 run("MI -");assert(state.matricks.interleave==2);
 run("Next");selected(p,{11,13});run("MAtricksReset");selected(p,{11,12,13,14});
 assert(state.selected_matricks==1&&state.matricks.interleave==1);refuse("NextRow");
 assert(p.raw_values()==saved_values&&p.attributes()==saved_attrs&&p.preset_links()==saved_links);
 // Unknown imported object retains identity; never apply invented settings.
 MatricksPoolObject unresolved;unresolved.origin={1,41,238,true,0,0};unresolved.label="Unknown";unresolved.diagnostic="opaque matrix";
 pool.profiles.at(1).matricks.emplace(41,unresolved);
 assert(!router.select_pool(pool,state,41,p).ok&&state.selected_matricks==1);
 state.selected_matricks=41;refuse("Next");run("MR");assert(state.selected_matricks==1);
 // Idle Next/Prev resolve actual accessible patch IDs only, no wrap.
 p.clear_all();router.clear_all(pool,state);assert(!router.cursor()&&state.matricks.interleave==1);
 refuse("Next");MatricksDomain actual{ObjectKind::Fixture,{1,3,7,8,9}};
 run("Next",actual);selected(p,{1});run("Next",actual);selected(p,{3});run("Previous",actual);selected(p,{1});
 refuse("Previous",actual);p.clear_all();router.clear_all(pool,state);
 run("Previous",actual);selected(p,{9});refuse("Next",actual);
 // Raw Channel domain is separate from Fixture; no guessed mixed namespace.
 p.clear_all();router.clear_all(pool,state);
 MatricksDomain raw{ObjectKind::Channel,{10,44,90}};
 run("Next",raw);selected(p,{10});assert(p.selection_kind()==ObjectKind::Channel);
 refuse("Next",actual);run("Next",raw);selected(p,{44});
 // Authoritatively ordered public logical Channels may resolve to
 // nonascending internal Fixture IDs. Never sort these resolved IDs again.
 p.clear_all();router.clear_all(pool,state);
 PatchTable patch;
 for(auto [id,channel]:{std::pair{22,1},std::pair{5,2},std::pair{11,3}}){
    PatchEntry entry{id,1,static_cast<std::uint16_t>(channel+10),1};
    entry.authored_channel_id=true;entry.channel_id=static_cast<std::uint32_t>(channel);
    assert(patch.set(entry));patch.set_type(id,"Dimmer");
 }
 auto authored=matricks_patch_domain(patch,ObjectKind::Channel);
 assert(authored&&authored->ordered_ids==std::vector<int>({22,5,11}));
 auto fixture_domain=matricks_patch_domain(patch,ObjectKind::Fixture);
 assert(fixture_domain&&fixture_domain->ordered_ids==std::vector<int>({5,11,22}));
 auto scoped_domain=matricks_patch_domain(patch,ObjectKind::Channel,std::set<int>{22,11});
 assert(scoped_domain&&scoped_domain->ordered_ids==std::vector<int>({22,11}));
 assert(p.apply(parse_command("Channel 1"),&patch).ok);selected(p,{22});
 router.discard_runtime();
 assert(router.execute(pool,state,{MatricksRouteAction::Next},p,&patch,authored).ok);selected(p,{5});
 assert(router.execute(pool,state,{MatricksRouteAction::Previous},p,&patch,authored).ok);selected(p,{22});
 // Invalid/unknown typed syntax never leaks into an apparently successful operation.
 for(auto text:{"MI","MI 0","MI 1025","MI 3.2","MI 1.2.3","MI a","MAtricks Toggle extra","Next 1"}){
    auto cmd=parse_matricks_route(text);assert(cmd.recognized&&!cmd.command&&!cmd.diagnostic.empty());
 }
 assert(!parse_matricks_route("MAtricks 7").recognized&&!parse_matricks_route("Fixture 1").recognized);
 std::cout<<"MAtricks router: actual ordered Programmer, columns/rows/Set/Reset, explicit rebasing, idle namespace, safe boundaries and exact links passed\n";
}

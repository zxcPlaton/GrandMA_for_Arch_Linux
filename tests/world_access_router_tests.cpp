#include "gma2port/world_access_router.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
namespace {void apply(Programmer&p,const char* text){assert(p.apply(parse_command(text)).ok);}}
int main(){
 SelectionPools pools=SelectionPools::factory();SelectionPoolState state;Programmer p;
 apply(p,"Fixture 1 + 2");auto [empty,all]=capture_authored_world(p);
 assert(empty.ok&&all&&all->fixtures==std::set<int>({1,2})&&all->attributes.all&&!all->all_fixtures);
 assert(store_authored_world(pools,p,9,"Fixtures only").ok);
 Programmer::Preset look;look.values[0]=50;look.attributes[{8,"red"}]=23;
 p.set_presets({{Programmer::preset_key(0,1),look}});apply(p,"Preset 0.1");apply(p,"Fixture 2 At Red 71");apply(p,"Fixture 1 + 2");
 auto [capture,typed]=capture_authored_world(p);assert(capture.ok&&typed&&typed->attributes.names==std::set<std::string>({"DIM","RED"}));
 // World creation has no stored look or state mutation.
 assert(store_authored_world(pools,p,10,"Known active attr").ok);
 assert(put_world(pools,7,"One dim",{false,{1},AttributeMembership{false,{},{"DIM"}}}).ok);
 const auto original_values=p.raw_values();const auto original_attrs=p.attributes();const auto original_links=p.preset_links();
 assert(!activate_world(pools,state,7,p,nullptr,false).ok&&state.selected_world==1&&p.selection()==std::vector<int>({1,2}));
 assert(activate_world(pools,state,7,p,nullptr,true).ok&&state.selected_world==7&&p.selection()==std::vector<int>({1}));
 assert(p.raw_values()==original_values&&p.attributes()==original_attrs&&p.preset_links()==original_links);
 auto access=selected_world_policy(pools,state);assert(access&&!access->unrestricted());
 assert(access->fixture_visible(1)==true&&access->fixture_visible(2)==false);
 assert(access->attribute_visible("dim")==true&&access->attribute_visible("red")==false);
 auto source=prepare_world_store_source(*access,p);
 assert((source.ok&&source.programmer.raw_values()==std::map<int,double>({{1,50}})&&source.programmer.attributes().empty()));
 assert(source.programmer.preset_links().dimmers.at(1)==original_links.dimmers.at(1));
 assert(source.programmer.preset_links().dimmers.count(2)==0);
 // Actual compound programmer operation filters known denied writes and
 // restores the denied target's exact original preset relationship.
 Programmer edit=p;apply(edit,"Fixture 1 + 2 At 81");
 auto accepted=enforce_world_edit(*access,edit,p);
 assert(accepted.ok&&edit.selection()==std::vector<int>({1})&&edit.raw_values().at(1)==81&&edit.raw_values().at(2)==50);
 assert(edit.preset_links().dimmers.at(2)==original_links.dimmers.at(2)&&edit.attributes()==original_attrs);
 p=std::move(edit);
 auto before=p;edit=p;apply(edit,"Fixture 1 At Red 99");
 assert(!enforce_world_edit(*access,edit,p).ok&&edit.attributes()==before.attributes()&&edit.preset_links()==before.preset_links());
 edit=p;apply(edit,"Channel 5 At 90");
 assert(!enforce_world_edit(*access,edit,p).ok&&edit.raw_channels().empty()&&edit.selection()==p.selection());
 // Accessible Clear progression does not stall on permanently denied
 // active records, nor erase them as a side effect.
 auto clear1=clear_world_programmer(*access,p);assert(clear1.ok&&!clear1.scope_fully_cleared&&p.selection().empty()&&p.raw_values().at(1)==81);
 auto clear2=clear_world_programmer(*access,p);assert(clear2.ok&&!clear2.scope_fully_cleared&&p.raw_values().count(1)==0&&p.released_values().at(1)==81);
 auto clear3=clear_world_programmer(*access,p);assert(clear3.ok&&clear3.scope_fully_cleared&&p.released_values().count(1)==0);
 assert(p.raw_values().at(2)==50&&p.attributes()==original_attrs&&p.preset_links().dimmers.at(2)==original_links.dimmers.at(2));
 apply(p,"Fixture 1 At 30");assert(clear_world_programmer(*access,p,true).ok&&p.raw_values().count(1)==0);
 assert(p.raw_values().at(2)==50&&p.attributes()==original_attrs);
 assert(activate_world(pools,state,1,p,nullptr,false).ok&&state.selected_world==1);
 apply(p,"Fixture 2 At 98");assert(p.raw_values().at(2)==98);
 // Exact native numeric attributes: known names resolve; unknown names are
 // unresolved, not implicitly allowed or denied.
 assert(put_world(pools,8,"Native attr",{true,{},AttributeMembership{false,{72},{}}}).ok);
 state.selected_world=8;auto native=selected_world_policy(pools,state,{"DIM","COLORRGB2"},{70,72});
 assert(native&&native->parameter_allowed({ProgrammerParameterKind::Attribute,1,"COLORRGB2"})==true);
 assert(native->parameter_allowed({ProgrammerParameterKind::Dimmer,1,{}})==false);
 assert(!native->parameter_allowed({ProgrammerParameterKind::Attribute,1,"red"}));
 assert(!native->parameter_allowed({ProgrammerParameterKind::RawChannel,2,{}}));
 assert(!prepare_world_store_source(*native,p).ok);
 // Unresolved native world identity and raw-channel authored selection cannot
 // silently become Full or create guessed fixture membership.
 WorldPoolObject unknown;unknown.origin={0,42,68,true,0,0};unknown.diagnostic="opaque";
 pools.worlds.emplace(42,unknown);state.selected_world=42;assert(!selected_world_policy(pools,state));
 assert(!activate_world(pools,state,42,p,nullptr,true).ok);
 Programmer q;apply(q,"Channel 5 At 20");assert(!capture_authored_world(q).first.ok);
 q.clear_all();assert(!capture_authored_world(q).first.ok);auto [explicit_all,full]=capture_authored_world(q,true);
 assert(explicit_all.ok&&full&&full->all_fixtures&&full->attributes.all);
 std::cout<<"World adapter: actual authored selection/active attribute capture, guarded activation, exact edits/store/clear, denied links/values preserved, unresolved identity refusal pass\n";
}

#include "gma2port/selection_pools.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;

namespace {
void filter_actions(){
 auto pools=SelectionPools::factory();
 SelectionPoolState state;
 std::vector<ParameterIdentity> data{{1,4,ParameterLayer::Value},{2,9,ParameterLayer::ValueTimes},
    {2,7,ParameterLayer::Value},{3,4,ParameterLayer::Effect}};
 auto d=prepare_filter_use(pools,state,data,FilterUse::ProgrammerAction);
 assert(d.ok&&d.permitted.size()==4&&!d.one_use&&d.effective_filter==1);
 FilterDefinition authored{{false,{4,9}},5u};
 assert(put_filter(pools,8,"Value and effect",authored).ok);
 assert(!pools.filters.count(2)&&!pools.filters.count(7));
 assert(!put_filter(pools,8,"Overwrite",authored).ok);
 assert(!put_filter(pools,1,"Override All",authored,true).ok);
 assert(!begin_filter_edit(pools,1));
 auto draft=begin_filter_edit(pools,8),stale=begin_filter_edit(pools,8);
 assert(draft&&stale);draft->label="Edited";assert(finish_filter_edit(pools,*draft).ok);
 assert(!finish_filter_edit(pools,*stale).ok);
 auto fresh=begin_filter_edit(pools,12);assert(fresh&&!fresh->occupied);
 fresh->label="New";fresh->definition=authored;assert(finish_filter_edit(pools,*fresh).ok);
 auto cards=selection_pool_cards(pools,state,SelectionObjectKind::Filter);
 assert(cards.size()==3&&cards[0].slot==1&&cards[1].slot==8&&cards[2].slot==12);

 assert(call_filter(pools,state,8).ok);
 d=prepare_filter_use(pools,state,data,FilterUse::ProgrammerAction);
 assert(d.ok&&d.one_use&&d.effective_filter==8&&d.permitted==std::vector<std::size_t>({0,3}));
 finish_filter_use(state,d,false);assert(state.called_filter==8);
 // Playback filter requires an explicit assignment and ignores layers.
 auto pb=prepare_filter_use(pools,state,data,FilterUse::PlaybackAttributesOnly,8);
 assert(pb.ok&&!pb.one_use&&pb.permitted==std::vector<std::size_t>({0,1,3}));
 finish_filter_use(state,pb,true);assert(state.called_filter==8);
 assert(!prepare_filter_use(pools,state,data,FilterUse::PlaybackAttributesOnly).ok);
 assert(call_filter(pools,state,1).ok);finish_filter_use(state,d,true);assert(state.called_filter==1);
 d=prepare_filter_use(pools,state,data,FilterUse::ProgrammerAction);
 finish_filter_use(state,d,true);assert(!state.called_filter&&state.selected_filter==1);
 assert(select_filter(pools,state,8).ok);
 d=prepare_filter_use(pools,state,data,FilterUse::ProgrammerAction);
 assert(!d.one_use&&d.permitted==std::vector<std::size_t>({0,3}));
 finish_filter_use(state,d,true);assert(state.selected_filter==8);
 data.push_back({1,{},ParameterLayer::Value});
 assert(!prepare_filter_use(pools,state,data,FilterUse::ProgrammerAction).ok);
 assert(state.selected_filter==8);
 assert(select_filter(pools,state,1).ok&&prepare_filter_use(pools,state,data,FilterUse::ProgrammerAction).ok);
}
void programmer_adapters(){
 auto p=SelectionPools::factory();SelectionPoolState s;
 Programmer pg;
 auto run=[&](const std::string& c){return pg.apply(parse_command(c));};
 assert(run("Fixture 1 At 30").ok&&run("Fixture 1 At Red 70").ok&&run("Store Preset 4.1").ok);
 assert(run("Clear").ok&&run("Clear").ok&&run("Clear").ok&&run("Fixture 2").ok&&run("Preset 4.1").ok);
 FilterDefinition named{{false,{},{"RED"}},1u};
 assert(put_filter(p,4,"Own color name",named).ok&&call_filter(p,s,4).ok);
 auto q=prepare_programmer_value_filter(p,s,pg,{},{});
 assert(q.decision.ok&&q.decision.one_use&&q.dimmers.empty()&&q.channels.empty());
 assert(q.attributes.size()==1&&q.attributes.at({2,"red"})==70);
 assert(q.links.attributes.at({2,"red"})== (PresetLink{Programmer::preset_key(4,1),1,"red"}));
 assert(q.links.dimmers.empty()&&pg.raw_values().at(2)==30&&pg.attributes().at({2,"red"})==70);
 finish_filter_use(s,q.decision,false);assert(s.called_filter==4);
 finish_filter_use(s,q.decision,true);assert(!s.called_filter);
 FilterDefinition native_ids{{false,{8}},1u};
 assert(put_filter(p,8,"Native index",native_ids).ok&&select_filter(p,s,8).ok);
 q=prepare_programmer_value_filter(p,s,pg,{"DIM","Red"},{1,8});
 assert(q.decision.ok&&q.attributes.size()==1&&q.dimmers.empty());
 assert(!selection_attribute_index({"Red","RED"},{8,9},"red"));
 assert(run("Channel 10 At 17").ok);
 q=prepare_programmer_value_filter(p,s,pg,{"DIM","Red"},{1,8});
 assert(!q.decision.ok&&q.dimmers.empty()&&q.attributes.empty()&&q.channels.empty());
 assert(select_filter(p,s,1).ok);
 q=prepare_programmer_value_filter(p,s,pg,{},{});
 assert(q.decision.ok&&q.channels.at(10)==17&&q.dimmers.at(2)==30);
 // Actual active vs deactivated/released facts, separate from selection.
 assert(run("Fixture 2").ok);
 auto row=fixture_programmer_mask_facts(pg,2);
 assert(row.active==true&&row.in_programmer==true&&row.selected==true);
 auto a=attribute_programmer_mask_facts(pg,2,"RED",8);
 assert(a.active==true&&a.in_programmer==true&&a.attribute==8);
 assert(run("Clear").ok&&run("Clear").ok);
 a=attribute_programmer_mask_facts(pg,2,"red",8);
 assert(a.in_programmer==true&&a.active!=true); // raw channel means unassigned active fact is conservatively unavailable
 assert(run("Clear").ok);
 a=attribute_programmer_mask_facts(pg,2,"red",8);
 assert(a.in_programmer==false&&a.active==false);
}

void temporary_and_matricks(){
 auto pools=SelectionPools::factory();SelectionPoolState s;
 FilterDefinition d{{false,{},{"dim"}},1u};
 assert(set_temporary_filter(s,d).ok&&s.temporary_filter);
 auto decision=prepare_filter_use(pools,s,{{1,{},ParameterLayer::Value,"DIM"},{1,{},ParameterLayer::Value,"RED"}},FilterUse::ProgrammerAction);
 assert(decision.ok&&decision.temporary&&decision.one_use&&decision.permitted==std::vector<std::size_t>{0});
 finish_filter_use(s,decision,false);assert(s.temporary_filter);
 finish_filter_use(s,decision,true);assert(!s.temporary_filter&&s.selected_filter==1);
 assert(set_temporary_filter(s,d,true).ok);
 decision=prepare_filter_use(pools,s,{{1,{},ParameterLayer::Value,"DIM"}},FilterUse::ProgrammerAction);
 assert(decision.ok&&!decision.one_use);
 finish_filter_use(s,decision,true);assert(s.temporary_filter);
 clear_temporary_filter(s);assert(!s.temporary_filter);
 assert(set_temporary_filter(s,d).ok&&store_temporary_filter_and_select(pools,s,"Temp saved").ok);
 assert(s.selected_filter==2&&!s.temporary_filter&&pools.filters.at(2).definition==d);
 assert(put_matricks(pools,1,4,"Interval2",{2}).ok);
 assert(!select_matricks(pools,s,4,false).ok&&select_matricks(pools,s,4,true).ok);
 auto c=begin_matricks_selection(s.matricks,{8,1,7,3,9});
 assert(c&&move_matricks(*c,MatricksMove::Next).ok&&matricks_selection(*c)==std::vector<int>({8,7,9}));
 assert(move_matricks(*c,MatricksMove::Next).ok&&matricks_selection(*c)==std::vector<int>({1,3}));
 assert(!move_matricks(*c,MatricksMove::Next).ok);
 assert(move_matricks(*c,MatricksMove::Previous).ok&&matricks_selection(*c)==std::vector<int>({8,7,9}));
 assert(move_matricks(*c,MatricksMove::NextRow).ok&&matricks_selection(*c)==std::vector<int>({8}));
 assert(move_matricks(*c,MatricksMove::NextRow).ok&&matricks_selection(*c)==std::vector<int>({7}));
 assert(move_matricks(*c,MatricksMove::AllRows).ok&&matricks_selection(*c)==std::vector<int>({8,7,9}));
 assert(move_matricks(*c,MatricksMove::Toggle).ok&&matricks_selection(*c)==std::vector<int>({8,1,7,3,9}));
 assert(move_matricks(*c,MatricksMove::Toggle).ok&&matricks_selection(*c)==std::vector<int>({8,7,9}));
 assert(select_matricks_reset(pools,s,1).ok&&s.matricks.interleave==1);
 c=begin_matricks_selection(s.matricks,{8,1,7,3,9});
 assert(c&&move_matricks(*c,MatricksMove::Next).ok&&matricks_selection(*c)==std::vector<int>({8}));
 assert(move_matricks(*c,MatricksMove::Next).ok&&matricks_selection(*c)==std::vector<int>({1}));
 assert(move_matricks(*c,MatricksMove::All).ok&&matricks_selection(*c)==std::vector<int>({8,1,7,3,9}));
}

void mask_actions(){
 auto p=SelectionPools::factory();
 SelectionPoolState s;
 MaskDefinition mask;
 mask.fixtures[0].predicate=MaskPredicate::Selected;
 mask.fixtures[1].predicate=MaskPredicate::InProgrammer;
 mask.attributes[0].predicate=MaskPredicate::SavedAttributes;
 mask.attributes[0].attributes.indices={9};
 assert(put_mask(p,1,12,"Selected or programmed / color",mask).ok);
 assert(!p.profiles.at(1).masks.count(11)&&!put_mask(p,1,12,"Duplicate",mask).ok);
 assert(!put_mask(p,1,1,"Override None",mask,true).ok);
 auto draft=begin_mask_edit(p,1,12),stale=begin_mask_edit(p,1,12);
 assert(draft&&stale);draft->label="Edited mask";assert(finish_mask_edit(p,*draft).ok);
 assert(!finish_mask_edit(p,*stale).ok&&!begin_mask_edit(p,1,1));

 assert(select_mask(p,s,12).ok);
 MaskFacts a,b,c;a.fixture=1;a.selected=true;a.in_programmer=false;a.attribute=4;
 b.fixture=2;b.selected=false;b.in_programmer=true;b.attribute=9;
 c.fixture=3;c.selected=false;c.in_programmer=false;c.attribute=7;
 std::vector<MaskFacts> rows{a,b,c};
 auto r=apply_selected_mask(p,s,true,rows);assert(r.ok&&r.visible==std::vector<std::size_t>({0,1}));
 r=apply_selected_mask(p,s,false,rows);assert(r.ok&&r.visible==std::vector<std::size_t>({1}));
 // Mask evaluation is a pure view projection, not a mutation/filter of output.
 assert(rows[0].selected==true&&rows[1].in_programmer==true);
 rows[1].in_programmer.reset();
 assert(!apply_selected_mask(p,s,true,rows).ok);
 rows[1].in_programmer=true;
 rows[0].in_programmer.reset();
 assert(apply_selected_mask(p,s,true,rows).ok); // definite Selected makes unknown OR irrelevant
 rows[0].in_programmer=false;
 MaskDefinition hide;hide.fixtures[0].predicate=MaskPredicate::SavedSelection;
 hide.fixtures[0].fixture_ids={2};hide.fixtures[0].mode=MaskRuleMode::Hide;
 r=apply_mask_side(hide,true,rows);assert(r.ok&&r.visible==std::vector<std::size_t>({0,2}));
 hide.fixtures[0].invert=true;
 r=apply_mask_side(hide,true,rows);assert(r.ok&&r.visible==std::vector<std::size_t>({1}));
 hide.fixtures[1].predicate=MaskPredicate::Selected;
 r=apply_mask_side(hide,true,rows);assert(r.ok&&r.visible.empty());
 hide.fixtures[2].predicate=MaskPredicate::InProgrammer;hide.fixtures[2].mode=MaskRuleMode::Hide;
 assert(!apply_mask_side(hide,true,rows).ok);
 // Factory Seq- positively matches the original mixed Show/Hide tuple.
 assert(select_mask(p,s,6).ok);
 a.used_selected_sequence=true;a.in_programmer=false;a.at_nondefault=true;
 b.used_selected_sequence=false;b.in_programmer=true;b.at_nondefault=false;
 c.used_selected_sequence=false;c.in_programmer=false;c.at_nondefault.reset();
 r=apply_selected_mask(p,s,false,{a,b,c});assert(r.ok&&r.visible==std::vector<std::size_t>({0}));
 b.at_nondefault.reset();assert(!apply_selected_mask(p,s,false,{a,b,c}).ok);
 assert(select_mask(p,s,1).ok);r=apply_selected_mask(p,s,true,rows);assert(r.ok&&r.visible.size()==3);
 p.profiles.emplace(2,SelectionPools::factory(2).profiles.at(2));
 assert(change_selection_profile(p,s,2).ok&&s.selected_mask==1);
 assert(!select_mask(p,s,12).ok);
 assert(change_selection_profile(p,s,1).ok&&select_mask(p,s,12).ok);
}
void world_actions(){
 auto p=SelectionPools::factory();SelectionPoolState s;
 WorldDefinition restricted{false,{1,3},{false,{4,9}}};
 assert(put_world(p,6,"Bounded world",restricted).ok);
 assert(!select_world(p,s,6,false).ok&&s.selected_world==1);
 assert(select_world(p,s,6,true).ok);
 assert(world_permits(restricted,{1,4,ParameterLayer::Value})==true);
 assert(world_permits(restricted,{2,4,ParameterLayer::Value})==false);
 assert(world_permits(restricted,{3,7,ParameterLayer::Value})==false);
 assert(!world_permits(restricted,{1,{},ParameterLayer::Value}).has_value());
 assert(select_world(p,s,1,false).ok&&s.selected_world==1);
 assert(select_matricks_reset(p,s,1).ok&&!select_matricks_reset(p,s,5).ok);
}

struct Fixture{
 gma2::Container c{{3,9,63,11,false},{},false};
 Fixture(){for(char ch:std::string("MA DATA\0",8))c.bytes.push_back(static_cast<std::byte>(ch));u(0x03093f0b);}
 void u(unsigned v){for(int k=0;k<4;++k)c.bytes.push_back(static_cast<std::byte>((v>>(8*k))&255u));}
 void set(std::size_t p,std::uint32_t v){for(int k=0;k<4;++k)c.bytes[p+k]=static_cast<std::byte>((v>>(8*k))&255u);}
 void zero(unsigned n){c.bytes.resize(c.bytes.size()+n);}
 void name(const std::string&s){u(static_cast<unsigned>(s.size()));for(unsigned char ch:s)c.bytes.push_back(static_cast<std::byte>(ch));}
 std::size_t begin(unsigned cls,unsigned size=0){auto p=c.bytes.size();u(cls);u(0);u(0);zero(size);return p;}
 void end(std::size_t p){set(p+4,static_cast<std::uint32_t>(c.bytes.size()));}
 void filter(bool builtin,const std::string& n,unsigned bits=0,unsigned layers=7){
   auto p=begin(68,builtin?32:48);name(n);u(5);u(bits);u(0);u(layers);u(0);u(0);u(0);end(p);
 }
 void mask(const std::string& n,unsigned f,unsigned a,unsigned fixture_flags=0,unsigned attr_flags=0){
   auto p=begin(256,24);name(n);
   // Original controlled evidence proves ATTRIBUTE first, FIXTURE second.
   for(bool fixture_side:{false,true}){
     u(4);
     for(unsigned j=0;j<4;++j){
       u(12);u(j==0?(fixture_side?f:a)|((fixture_side?fixture_flags:attr_flags)<<8):0);u(0xffff0000u);u(0xffffffffu);
       u(0);u(0);if(fixture_side){u(0);u(0);}
     }
   }
   for(unsigned v:{0,4,0,0,0,0})u(v);
   end(p);
 }
 void matrix(const std::string& n,bool interleave=false,bool unknown=false){
   auto p=begin(238,24);name(n);
   const std::array<std::uint32_t,16> reset{48,0,0,0xffffffffu,0xffffffffu,1,1,1,1,1,1,0,0,0,0,0};
   auto v=reset;if(interleave){v[1]=128;v[2]=1;v[9]=2;}if(unknown)v[9]=6;
   for(auto item:v)u(item);
   end(p);
 }
};
Fixture native(bool bad=false){
 Fixture f;
 auto pool=f.begin(66,24);f.u(11);
 f.filter(true,"All");f.u(0);f.filter(false,"Times",31,2);f.filter(false,"Effect",31,4);f.u(0);f.u(0);
 f.filter(false,"Values",31,1);f.u(0);f.filter(false,"Dim only",1,7);f.u(0);f.filter(false,"Unverified flags",31,8);f.end(pool);
 pool=f.begin(67,24);f.u(3);f.filter(true,"Full");f.u(0);f.filter(false,"Restricted");f.end(pool);
 auto profiles=f.begin(116,28);f.u(1);
 auto profile=f.begin(117,24);f.name("Synthetic profile");f.zero(16);f.u(27);
 for(unsigned i=0;i<27;++i){
   if(i==23){
     auto p=f.begin(255,24);f.u(4);f.u(7);f.u(15); // marker, default = slot8
     f.mask("None",0,0);
     for(unsigned j=2;j<=6;++j)f.u(0);
     f.mask("Fixture selected",6,0);
     f.mask("Supported Active",1,1);
     f.mask("Attribute selected",0,6);f.u(0);
     f.mask("Hide fixture selected",6,0,1);f.u(0);
     f.mask("Invert fixture selected",6,0,0x100);f.u(0);
     if(bad){auto r=f.begin(257);f.end(r);}
     else f.mask("Unknown native",7,7,1);
     f.end(p);
   }else if(i==8){
     auto p=f.begin(239,24);f.u(5);f.matrix("Reset");f.u(0);f.matrix("Measured interval",true);f.u(0);f.matrix("Unknown native",false,true);f.end(p);
   }else f.u(0);
 }
 f.end(profile);f.end(profiles);return f;
}
void native_identity(){
 auto f=native();auto r=decode_native_selection_pools(f.c);
 if(r.status!=NativeSelectionPools::State::Ok)for(const auto& d:r.diagnostics)std::cerr<<d<<"\n";
 assert(r.status==NativeSelectionPools::State::Ok);
 auto&p=r.pools;assert(p.filters.size()==6&&p.filters.count(1)&&p.filters.count(3)&&p.filters.count(7)&&p.filters.count(9)&&!p.filters.count(2)&&!p.filters.count(5));
 assert(p.filters.at(1).locked&&p.filters.at(1).definition&&*p.filters.at(1).definition->layers==7);
 assert(p.filters.at(3).definition&&p.filters.at(3).definition->layers==2&&p.filters.at(3).native_layer_word==2);
 assert(p.filters.at(4).definition->layers==4&&p.filters.at(7).definition->layers==1);
 assert(p.filters.at(9).definition->layers==7&&p.filters.at(9).definition->attributes.indices==std::set<std::uint32_t>{0});
 assert(p.filters.at(11).definition&&!p.filters.at(11).definition->layers);
 assert(p.worlds.count(3)&&!p.worlds.at(3).definition);
 SelectionPoolState s;assert(!select_filter(p,s,11).ok&&s.selected_filter==1);
 assert(!begin_filter_edit(p,11)&&p.filters.at(3).origin.native_body_size>0);
 auto unknown_pb=prepare_filter_use(p,s,{{1,4,ParameterLayer::Effect}},FilterUse::PlaybackAttributesOnly,11);
 assert(unknown_pb.ok&&!unknown_pb.one_use&&unknown_pb.permitted.size()==1);
 assert(begin_filter_edit(p,9)&&select_filter(p,s,9).ok);
 auto d=prepare_filter_use(p,s,{{1,0,ParameterLayer::Value},{1,1,ParameterLayer::Value}},FilterUse::ProgrammerAction);
 assert(d.ok&&d.permitted==std::vector<std::size_t>({0}));
 assert(call_filter(p,s,3).ok);
 d=prepare_filter_use(p,s,{{1,0,ParameterLayer::Value},{1,1,ParameterLayer::ValueTimes},{1,1,ParameterLayer::Effect}},FilterUse::ProgrammerAction);
 assert(d.ok&&d.one_use&&d.permitted==std::vector<std::size_t>({1}));
 finish_filter_use(s,d,true);assert(!s.called_filter&&s.selected_filter==9);
 d=prepare_filter_use(p,s,{{1,2,ParameterLayer::Effect},{1,1,ParameterLayer::Value}},FilterUse::PlaybackAttributesOnly,3);
 assert(d.ok&&d.permitted==std::vector<std::size_t>({0,1}));
 assert(!select_world(p,s,3,true).ok);
 const auto& pr=p.profiles.at(1);
 assert(pr.default_mask_slot==8&&pr.masks.size()==7&&!pr.masks.count(10));
 assert(pr.masks.at(8).definition&&pr.masks.at(8).native_simple_rules);
 assert(pr.masks.at(7).definition&&pr.masks.at(7).definition->fixtures[0].predicate==MaskPredicate::Selected);
 assert(pr.masks.at(7).definition->attributes[0].predicate==MaskPredicate::None);
 assert(pr.masks.at(9).definition&&pr.masks.at(9).definition->attributes[0].predicate==MaskPredicate::Selected);
 assert(pr.masks.at(9).definition->fixtures[0].predicate==MaskPredicate::None);
 assert(pr.masks.at(11).definition&&pr.masks.at(11).definition->fixtures[0].mode==MaskRuleMode::Hide);
 assert(pr.masks.at(13).definition&&pr.masks.at(13).definition->fixtures[0].invert);
 assert(!pr.masks.at(15).definition&&pr.masks.at(15).native_simple_rules);
 assert(pr.matricks.count(5)&&!pr.matricks.count(2)&&pr.matricks.at(5).native_settings_present&&!pr.matricks.at(5).reset&&!pr.matricks.at(5).definition);
 assert(pr.matricks.at(3).definition&&pr.matricks.at(3).definition->interleave==2);
 assert(change_selection_profile(p,s,1).ok&&s.selected_mask==8);
 assert(!select_mask(p,s,15).ok&&s.selected_mask==8);
 MaskFacts a,b;a.active=true;b.active=false;
 auto projection=apply_selected_mask(p,s,true,{a,b});
 assert(projection.ok&&projection.visible==std::vector<std::size_t>({0}));
 a.selected=true;b.selected=false;
 assert(select_mask(p,s,7).ok);
 projection=apply_selected_mask(p,s,true,{a,b});assert(projection.ok&&projection.visible==std::vector<std::size_t>({0}));
 projection=apply_selected_mask(p,s,false,{a,b});assert(projection.ok&&projection.visible.size()==2);
 assert(select_mask(p,s,9).ok);
 projection=apply_selected_mask(p,s,false,{a,b});assert(projection.ok&&projection.visible==std::vector<std::size_t>({0}));
 assert(select_mask(p,s,11).ok);
 projection=apply_selected_mask(p,s,true,{a,b});assert(projection.ok&&projection.visible==std::vector<std::size_t>({1}));
 assert(select_mask(p,s,13).ok);
 projection=apply_selected_mask(p,s,true,{a,b});assert(projection.ok&&projection.visible==std::vector<std::size_t>({1}));
 assert(!select_matricks_reset(p,s,3).ok&&select_matricks_reset(p,s,1).ok);
 assert(!select_matricks(p,s,3,false).ok&&select_matricks(p,s,3,true).ok&&s.matricks.interleave==2);
 assert(!select_matricks(p,s,5,true).ok);
 auto invalid=decode_native_selection_pools(native(true).c);
 assert(invalid.status==NativeSelectionPools::State::Corrupt&&invalid.pools.filters.empty());
 f.c.bytes.pop_back();invalid=decode_native_selection_pools(f.c);
 assert(invalid.status==NativeSelectionPools::State::Corrupt);
}
} // namespace
int main(){filter_actions();programmer_adapters();temporary_and_matricks();mask_actions();world_actions();native_identity();std::cout<<"Selection pools: native sparse identity, typed Filter lifecycle, Mask visibility, World access refusal and MAtricks Reset pass\n";}

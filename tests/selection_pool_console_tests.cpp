#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
using namespace gma2port;
namespace {
Console::Result run(Console& c,Programmer& p,const std::string& text){
 const auto cmd=parse_command(text,{"dim","red","pan"});
 auto a=c.apply_programmer(cmd,p);auto r=c.apply(cmd,p);
 return r.message.empty()?Console::Result{a.ok,a.message}:r;
}
void yes(Console& c,Programmer& p,const std::string& text){auto r=run(c,p,text);if(!r.ok)std::cerr<<text<<": "<<r.message<<'\n';assert(r.ok);}
void no(Console& c,Programmer& p,const std::string& text){auto r=run(c,p,text);if(r.ok)std::cerr<<"unexpected success "<<text<<'\n';assert(!r.ok);}
}
int main(){
 Console c;Programmer p;
 auto& pools=c.selection_pools();auto& state=c.selection_pool_state();
 assert(put_filter(pools,7,"Dim",{AttributeMembership{false,{},{"DIM"}},1u}).ok);
 assert(put_filter(pools,9,"Red",{AttributeMembership{false,{},{"red"}},1u}).ok);
 assert(put_filter(pools,10,"Timing only",{AttributeMembership{true},2u}).ok);
 assert(put_world(pools,7,"Restricted",{false,{1},AttributeMembership{false,{},{"DIM"}}}).ok);
 assert(put_matricks(pools,1,7,"Interleave 2",{2}).ok);
 yes(c,p,"Fixture 1 At 50");yes(c,p,"Fixture 1 At Red 20");
 // One-use survives selection, refused edits and invalid Store.
 yes(c,p,"Filter 7");assert(state.called_filter==7);
 yes(c,p,"Fixture 1");assert(state.called_filter==7);
 no(c,p,"At Red 80");assert(state.called_filter==7&&p.attributes().at({1,"red"})==20);
 no(c,p,"Update Cue 999");assert(state.called_filter==7);
 yes(c,p,"Store Cue 1");assert(!state.called_filter&&c.find_cue(1,1)->values.at(1)==50&&c.find_cue(1,1)->attributes.empty());
 assert(p.raw_values().at(1)==50&&p.attributes().at({1,"red"})==20);
 // Persistent Filter restricts actual retrieved values. Red recalled from
 // typed preset retains exact source links; denied dimmer and its prior link survive.
 Programmer::Preset look;look.values[1]=80;look.attributes[{1,"red"}]=75;
 auto data=p.presets();auto key=Programmer::preset_key(0,1);data[key]=look;p.set_presets(data);
 yes(c,p,"At Preset 0.1");assert(p.raw_values().at(1)==80&&p.attributes().at({1,"red"})==75);
 auto links=p.preset_links();assert(links.dimmers.at(1).preset==key);
 Programmer::Preset other;other.values[1]=10;other.attributes[{1,"red"}]=35;
 auto key2=Programmer::preset_key(0,2);data[key2]=other;p.set_presets(data);
 yes(c,p,"Select Filter 9");assert(state.selected_filter==9);
 yes(c,p,"Fixture 1 At Preset 0.2");assert(p.raw_values().at(1)==80&&p.attributes().at({1,"red"})==35);
 assert(p.preset_links().dimmers.at(1)==links.dimmers.at(1)&&p.preset_links().attributes.at({1,"red"}).preset==key2);
 no(c,p,"At 20");assert(p.raw_values().at(1)==80);
 yes(c,p,"Store Cue 2");assert(c.find_cue(1,2)->values.empty()&&c.find_cue(1,2)->attributes.at({1,"red"})==35);
 assert(c.find_cue(1,2)->preset_links.attributes.at({1,"red"}).preset==key2);
 yes(c,p,"At Red 92");yes(c,p,"Update Cue 2");assert(c.find_cue(1,2)->attributes.at({1,"red"})==92&&c.find_cue(1,2)->values.empty());
 yes(c,p,"Store Preset 0.3");auto stored=p.presets().at(Programmer::preset_key(0,3));assert(stored.values.empty()&&stored.attributes.at({1,"red"})==92);
 assert(p.raw_values().at(1)==80&&p.preset_links().dimmers.at(1)==links.dimmers.at(1));
 no(c,p,"Store Preset 0.1");assert(p.presets().at(key).values.at(1)==80);
 yes(c,p,"Select Filter 1");
 // A restricted overwrite must not erase already stored denied content or
 // consume a call. Merge over the exact same cue is the supported operation.
 yes(c,p,"Filter 9");const auto original_cue=*c.find_cue(1,1);
 no(c,p,"Store Cue 1");assert(state.called_filter==9&&c.find_cue(1,1)->values==original_cue.values&&c.find_cue(1,1)->attributes==original_cue.attributes);
 no(c,p,"Store Cue 1 + 9");assert(state.called_filter==9&&!c.find_cue(1,9));
 yes(c,p,"Store Cue 1 Merge");assert(!state.called_filter&&c.find_cue(1,1)->values==original_cue.values&&c.find_cue(1,1)->attributes.at({1,"red"})==92);
 // Raw channels cannot be guessed a fixture attribute under a restricted filter.
 yes(c,p,"Channel 5 At 10");yes(c,p,"Filter 7");no(c,p,"Channel 5 At 20");assert(p.raw_channels().at(5)==10&&state.called_filter==7);
 yes(c,p,"Clear");assert(state.called_filter==7);yes(c,p,"Clear");assert(state.called_filter==7);yes(c,p,"Clear");assert(!state.called_filter);
 yes(c,p,"Filter 10");no(c,p,"Fixture 1 At 33");assert(state.called_filter==10);yes(c,p,"Select Filter 1");
 assert(set_temporary_filter(state,{AttributeMembership{false,{},{"red"}},1u},true).ok);
 yes(c,p,"Fixture 1 At Red 13");assert(state.temporary_filter);yes(c,p,"Clear");assert(state.temporary_filter);yes(c,p,"Clear");assert(state.temporary_filter);yes(c,p,"Clear");assert(!state.temporary_filter);
 no(c,p,"World 7");assert(state.selected_world==1);no(c,p,"MAtricks 7");assert(state.selected_matricks==1);
 yes(c,p,"Mask 3");assert(state.selected_mask==3);
 yes(c,p,"Select Filter 7");
 assert(!c.set_selection_profile(42).ok&&state.profile==42&&state.selected_mask==0&&state.selected_matricks==0&&state.selected_filter==7);
 assert(selection_pool_cards(pools,state,SelectionObjectKind::Mask).empty()&&selection_pool_cards(pools,state,SelectionObjectKind::Matricks).empty());
 assert(c.set_selection_profile(1).ok&&state.selected_mask==3&&state.selected_filter==7);
 auto path=std::filesystem::temp_directory_path()/"gma2port-selection-console-synthetic.show";
 yes(c,p,"Save \""+path.string()+"\"");
 Console d;Programmer pp;yes(d,pp,"Load \""+path.string()+"\"");
 assert(d.selection_pool_state().selected_mask==3&&d.selection_pool_state().selected_filter==7);
 assert(d.selection_pools().filters.at(7).definition==pools.filters.at(7).definition);
 assert(d.selection_pools().profiles.at(1).matricks.at(7).definition->interleave==2);
 std::filesystem::remove(path);
 // The actual held-Store UI adds this typed scope to the same parsed command.
 // Ensure it goes through the filtered Console route, not a bypassing direct
 // scoped-store call, and does not erase the excluded programmer value.
 Console scoped;Programmer sp;
 yes(scoped,sp,"Patch Fixture 11 At Universe 1 Address 11 Type RGBW");
 yes(scoped,sp,"Fixture 11 At 61");yes(scoped,sp,"Fixture 11 At Red 30");
 assert(put_filter(scoped.selection_pools(),7,"Only dim",{AttributeMembership{false,{},{"DIM"}},1u}).ok);
 yes(scoped,sp,"Filter 7");
 auto store_cmd=parse_command("Store Preset 0.5");store_cmd.preset_scope=PresetScope::Selective;
 assert(scoped.apply_programmer(store_cmd,sp).ok&&scoped.apply(store_cmd,sp).ok);
 const auto& scoped_preset=sp.presets().at(Programmer::preset_key(0,5));
 assert(scoped_preset.scope==PresetScope::Selective&&scoped_preset.values.at(11)==61&&scoped_preset.attributes.empty());
 assert(sp.attributes().at({11,"red"})==30&&!scoped.selection_pool_state().called_filter);
 std::cout<<"Selection Console entry: Filter Store/Update/At Preset, one-use/refusal, exact links, scope guard, scoped Store and own Save/Load passed\n";
}

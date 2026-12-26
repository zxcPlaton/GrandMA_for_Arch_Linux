#include "gma2port/world_access_router.hpp"
#include <algorithm>
#include <cctype>
namespace gma2port {
namespace {
WorldRouteResult fail(std::string msg){return {false,false,std::move(msg)};}
WorldRouteResult success(std::string msg={},bool changed=false){return {true,changed,std::move(msg)};}
using Key=ProgrammerParameterKey;
using Kind=ProgrammerParameterKind;
std::set<Key> active_keys(const Programmer&p){
 std::set<Key> keys;
 for(const auto&[k,v]:p.raw_values()){(void)v;keys.insert({Kind::Dimmer,k,{}});}
 for(const auto&[k,v]:p.raw_channels()){(void)v;keys.insert({Kind::RawChannel,k,{}});}
 for(const auto&[k,v]:p.attributes()){(void)v;keys.insert({Kind::Attribute,k.first,k.second});}
 return keys;
}
std::set<Key> all_keys(const Programmer&p){
 auto keys=active_keys(p);
 for(const auto&[k,v]:p.released_values()){(void)v;keys.insert({Kind::Dimmer,k,{}});}
 for(const auto&[k,v]:p.released_channels()){(void)v;keys.insert({Kind::RawChannel,k,{}});}
 for(const auto&[k,v]:p.released_attributes()){(void)v;keys.insert({Kind::Attribute,k.first,k.second});}
 return keys;
}
WorldRouteResult apply_selection(Programmer&p,const WorldSelectionProjection& projection,ObjectKind kind,const PatchTable* patch){
 if(!projection.ok)return fail(projection.diagnostic);
 if(projection.allowed==p.selection())return success();
 if(kind!=ObjectKind::Fixture&&kind!=ObjectKind::Channel)return fail("World selection namespace unavailable");
 if(kind==ObjectKind::Channel&&patch&&patch->has_authored_channel_ids())return fail("Raw Channel selection conflicts with authored logical IDs");
 Command select;select.kind=CommandKind::Select;select.target.kind=kind;
 for(int f:projection.allowed)select.target.ranges.push_back({f,f});
 auto r=p.apply(select,patch);
 if(!r.ok||p.selection()!=projection.allowed)return fail(r.ok?"World selection did not match resolved IDs":r.message);
 return success("World selection restricted",true);
}
}
std::optional<WorldAccessPolicy> selected_world_policy(const SelectionPools&p,const SelectionPoolState&s,
 const std::vector<std::string>& names,const std::vector<std::uint32_t>& indices){
 auto it=p.worlds.find(s.selected_world);
 if(it==p.worlds.end()||!it->second.definition||!it->second.definition->valid()||names.size()!=indices.size())return {};
 return WorldAccessPolicy{s.selected_world,*it->second.definition,names,indices};
}
std::optional<bool> WorldAccessPolicy::fixture_visible(int fixture)const{
 if(!definition.valid())return {};
 if(fixture<=0)return definition.all_fixtures?std::optional<bool>{true}:std::nullopt;
 return definition.all_fixtures||definition.fixtures.count(fixture)!=0;
}
std::optional<bool> WorldAccessPolicy::attribute_visible(const std::string& attr)const{
 if(!definition.valid())return {};
 return definition.attributes.matches(selection_attribute_index(native_attribute_names,native_attribute_indices,attr),attr);
}
std::optional<bool> WorldAccessPolicy::parameter_allowed(const ProgrammerParameterKey&k)const{
 if(!definition.valid()||k.number<=0)return {};
 if(k.kind==Kind::RawChannel)return unrestricted()?std::optional<bool>{true}:std::nullopt;
 std::string name=k.kind==Kind::Dimmer?"DIM":k.attribute;
 return world_permits(definition,{k.number,selection_attribute_index(native_attribute_names,native_attribute_indices,name),ParameterLayer::Value,std::move(name)});
}
WorldSelectionProjection project_world_selection(const WorldAccessPolicy&w,ObjectKind kind,const std::vector<int>& ordered){
 WorldSelectionProjection r;
 if(!w.definition.valid()||(!ordered.empty()&&kind!=ObjectKind::Fixture&&kind!=ObjectKind::Channel)){r.diagnostic="World selection namespace unavailable";return r;}
 for(int id:ordered){
   if(id<=0){r.diagnostic="Invalid selection ID";r.allowed.clear();return r;}
   auto allowed=kind==ObjectKind::Channel?(w.unrestricted()?std::optional<bool>{true}:std::nullopt):w.fixture_visible(id);
   if(!allowed){r.diagnostic="World cannot resolve raw Channel identity";r.allowed.clear();return r;}
   if(*allowed)r.allowed.push_back(id);
 }
 r.ok=true;return r;
}
std::pair<WorldRouteResult,std::optional<WorldDefinition>> capture_authored_world(const Programmer&p,bool all_fixtures){
 if(!p.raw_channels().empty())return {fail("Cannot capture World attribute membership from unresolved raw DMX"),{}};
 WorldDefinition d;d.all_fixtures=all_fixtures;
 if(!all_fixtures){
   if(p.selection_kind()!=ObjectKind::Fixture||p.selection().empty())return {fail("Select resolved fixtures or explicitly request all fixtures"),{}};
   d.fixtures.insert(p.selection().begin(),p.selection().end());
 }
 // Original World rows are selection; columns are active attributes.
 if(!p.raw_values().empty())d.attributes.names.insert("DIM");
 for(const auto&[key,level]:p.attributes()){(void)level;std::string attr=key.second;for(char& c:attr)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));d.attributes.names.insert(std::move(attr));}
 if(d.attributes.names.empty())d.attributes.all=true;
 if(!d.valid())return {fail("Invalid authored World membership"),{}};
 return {success("Captured World membership"),d};
}
WorldRouteResult store_authored_world(SelectionPools&p,const Programmer&programmer,unsigned slot,std::string label,bool all_fixtures){
 auto [r,definition]=capture_authored_world(programmer,all_fixtures);if(!r.ok||!definition)return r;
 auto stored=put_world(p,slot,std::move(label),std::move(*definition));
 return stored.ok?success("Stored World "+std::to_string(slot)):fail(stored.diagnostic);
}
WorldRouteResult activate_world(const SelectionPools&p,SelectionPoolState&s,unsigned slot,Programmer&programmer,
 const PatchTable* patch,bool ready,const std::vector<std::string>& names,const std::vector<std::uint32_t>& indices){
 auto st=s;auto choose=select_world(p,st,slot,ready);if(!choose.ok)return fail(choose.diagnostic);
 auto w=selected_world_policy(p,st,names,indices);if(!w)return fail("World membership unavailable");
 auto projection=project_world_selection(*w,programmer.selection_kind(),programmer.selection());
 if(!projection.ok)return fail(projection.diagnostic);
 Programmer candidate=programmer;auto changed=apply_selection(candidate,projection,programmer.selection_kind(),patch);if(!changed.ok)return changed;
 programmer=std::move(candidate);s=std::move(st);return success("World "+std::to_string(slot)+" selected",changed.changed);
}
WorldStoreSource prepare_world_store_source(const WorldAccessPolicy&w,const Programmer&p){
 WorldStoreSource out;out.programmer=p;std::set<Key> allowed;
 for(const auto& k:active_keys(p)){auto yes=w.parameter_allowed(k);if(!yes){out.diagnostic="World cannot resolve parameter identity";return out;}if(*yes)allowed.insert(k);}
 out.programmer.retain_active_parameters(allowed);
 auto selection=project_world_selection(w,p.selection_kind(),p.selection());auto selected=apply_selection(out.programmer,selection,p.selection_kind(),nullptr);
 if(!selected.ok){out.diagnostic=selected.message;return out;}out.ok=true;return out;
}
WorldRouteResult enforce_world_edit(const WorldAccessPolicy&w,Programmer& candidate,const Programmer& before,const PatchTable* patch){
 const auto changed=candidate.parameter_edits_since(before);std::set<Key> denied;
 for(const auto& k:changed){auto yes=w.parameter_allowed(k);if(!yes){candidate=before;return fail("World cannot resolve parameter identity");}if(!*yes)denied.insert(k);}
 if(!changed.empty()&&denied.size()==changed.size()){candidate=before;return fail("No edited parameters allowed in selected World");}
 candidate.restore_parameter_keys(before,denied);
 auto projection=project_world_selection(w,candidate.selection_kind(),candidate.selection());
 if(!projection.ok){candidate=before;return fail(projection.diagnostic);}
 auto r=apply_selection(candidate,projection,candidate.selection_kind(),patch);
 if(!r.ok){candidate=before;return r;}
 return success("World permitted "+std::to_string(changed.size()-denied.size())+" value edit(s)",r.changed||!changed.empty());
}
WorldRouteResult clear_world_programmer(const WorldAccessPolicy&w,Programmer&p,bool full_clear){
 // Clearing a subset must not use the existence of inaccessible active
 // records to decide which Clear step is currently applicable.
 Programmer accessible=p,empty;std::set<Key> denied;
 for(const auto& k:all_keys(p)){auto yes=w.parameter_allowed(k);if(!yes)return fail("World cannot resolve parameter identity during Clear");if(!*yes)denied.insert(k);}
 accessible.restore_parameter_keys(empty,denied);
 auto projection=project_world_selection(w,p.selection_kind(),p.selection());
 auto r=apply_selection(accessible,projection,p.selection_kind(),nullptr);if(!r.ok)return r;
 auto clear=full_clear?accessible.clear_all():accessible.apply(parse_command("Clear"));
 if(!clear.ok)return fail(clear.message);
 const bool finished=accessible.selection().empty()&&!accessible.has_clearable_content();
 accessible.restore_parameter_keys(p,denied);p=std::move(accessible);return {true,true,"Cleared accessible World programmer",finished};
}
} // namespace gma2port

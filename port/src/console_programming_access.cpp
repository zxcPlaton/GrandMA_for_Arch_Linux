#include "gma2port/console_programming_access.hpp"
#include <algorithm>
namespace gma2port {
namespace {
using Route=ProgrammingAccessRoute;
using Key=ProgrammerParameterKey;
using Kind=ProgrammerParameterKind;
Programmer::Result fail(std::string msg){return {false,std::move(msg)};}
Programmer::Result yes(std::string msg={}){return {true,std::move(msg)};}
bool value_namespace(ObjectKind k){return k==ObjectKind::Fixture||k==ObjectKind::Channel;}
ParameterIdentity identity(const ProgrammingAccessContext&ctx,const Key&k){
 const bool raw=k.kind==Kind::RawChannel;
 auto name=raw?std::string{}:k.kind==Kind::Dimmer?std::string("DIM"):k.attribute;
 return {raw?0:k.number,selection_attribute_index(ctx.attribute_names,ctx.attribute_indices,name),ParameterLayer::Value,std::move(name)};
}
std::set<Key> active_keys(const FilteredProgrammerValues& f){
 std::set<Key> keys;
 for(const auto&[n,v]:f.dimmers){(void)v;keys.insert({Kind::Dimmer,n,{}});}
 for(const auto&[n,v]:f.channels){(void)v;keys.insert({Kind::RawChannel,n,{}});}
 for(const auto&[k,v]:f.attributes){(void)v;keys.insert({Kind::Attribute,k.first,k.second});}
 return keys;
}
bool selected_programmer_route(Route r){
 switch(r){case Route::Selection:case Route::ValueEdit:case Route::Store:case Route::Update:case Route::ScopedClear:case Route::ProgrammerOff:return true;default:return false;}
}
bool independent_route(Route r){
 switch(r){case Route::ReadOnly:case Route::Playback:case Route::SafetyRelease:case Route::SelectionObject:case Route::ShowLifecycle:return true;default:return false;}
}
std::string operation_name(Route r){
 switch(r){
  case Route::DirectCueParameterEdit:return "direct cue parameter edit";
  case Route::WholeCueEdit:return "whole cue edit";
  case Route::PatchMutation:return "patch change";
  case Route::FixtureEdit:return "fixture editor";
  case Route::DmxTesterWrite:return "DMX tester write";
  case Route::LayoutMutation:return "Layout edit";
  case Route::EffectAuthoring:return "effect authoring";
  case Route::FormEffectEdit:return "Form effect edit";
  case Route::PreviewEdit:return "Preview Edit";
  case Route::Solo:return "Solo";
  case Route::WholePresetGroupEdit:return "whole preset/group edit";
  default:return "operation";
 }
}
Programmer::Result project_selection(const ProgrammingAccessContext& ctx,const WorldAccessPolicy&w,Programmer& p,bool allow_empty){
 const auto kind=p.selection_kind();
 auto projection=project_world_selection(w,kind,p.selection());
 if(!projection.ok)return fail(projection.diagnostic);
 if(!allow_empty&&!p.selection().empty()&&projection.allowed.empty())return fail("No selected fixtures allowed in the selected World");
 if(projection.allowed==p.selection())return yes();
 if(!value_namespace(kind))return fail("World selection namespace unavailable");
 if(kind==ObjectKind::Channel&&ctx.patch.has_authored_channel_ids())return fail("Raw Channel selection conflicts with authored logical IDs");
 Command select;select.kind=CommandKind::Select;select.target.kind=kind;
 for(int f:projection.allowed)select.target.ranges.push_back({f,f});
 auto r=p.apply(select,&ctx.patch);
 if(!r.ok||p.selection()!=projection.allowed)return fail(r.ok?"World selection failed exact projection":r.message);
 return yes("World restricted selection to "+std::to_string(projection.allowed.size())+" fixture(s)");
}
}
std::optional<WorldAccessPolicy> ConsoleProgrammingAccess::policy(const ProgrammingAccessView&ctx)const{
 return selected_world_policy(ctx.pools,ctx.selection,ctx.attribute_names,ctx.attribute_indices);
}
bool ConsoleProgrammingAccess::world_ready(const WorldAccessPolicy&w)const{
 if(w.unrestricted())return true;
 if(!w.definition.all_fixtures&&!readiness_.fixture_world)return false;
 if(!w.definition.attributes.all&&!readiness_.attribute_world)return false;
 return true;
}
bool ConsoleProgrammingAccess::unrestricted_scope(const ProgrammingAccessView&ctx)const{
 auto w=policy(ctx);auto filter=effective_command_filter(ctx.pools,ctx.selection);
 return w&&w->unrestricted()&&filter&&filter->attributes.all&&filter->layers==7u;
}
std::string ConsoleProgrammingAccess::matricks_error(const ProgrammingAccessView&ctx)const{
 const auto&s=ctx.selection;
 if(!s.matricks.valid())return "Invalid MAtricks settings; select Reset";
 if(s.selected_matricks){
   auto p=ctx.pools.profiles.find(s.profile);
   if(p==ctx.pools.profiles.end())return "MAtricks User Profile unavailable; select Reset";
   auto it=p->second.matricks.find(s.selected_matricks);
   if(it==p->second.matricks.end()||!it->second.definition||*it->second.definition!=s.matricks)return "Selected MAtricks settings unavailable; select Reset";
   if(!it->second.reset&&!readiness_.matricks)return "Selected MAtricks ordered selection not yet routed; select Reset";
 }else if(s.matricks.interleave>1&&!readiness_.matricks)return "MAtricks ordered routing not ready; select Reset";
 return {};
}
std::string ConsoleProgrammingAccess::guard(const ProgrammingAccessView&ctx,Route route)const{
 if(independent_route(route))return {};
 auto w=policy(ctx);
 if(!w)return "Selected World access unavailable; select Full";
 if(!world_ready(*w))return "Selected World is not enforced on all required routes; select Full";
 if(!w->unrestricted()&&!selected_programmer_route(route))return "Selected World: "+operation_name(route)+" not scoped yet; select Full";
 // Clearing/Off must still recover an unknown stored MAtricks selection.
 if(route==Route::Selection||route==Route::ValueEdit||route==Route::Store||route==Route::Update){
   if(auto e=matricks_error(ctx);!e.empty())return e;
 }
 return {};
}
Programmer::Result ConsoleProgrammingAccess::commit_external_selection(const ProgrammingAccessContext&ctx,Programmer& candidate,const Programmer& before,ObjectKind public_kind){
 auto reject=[&](std::string msg){candidate=before;return candidate.set_command_result(fail(std::move(msg)));};
 if(auto e=guard(ctx,Route::Selection);!e.empty())return reject(e);
 const auto w=policy(ctx);if(!w)return reject("World membership unavailable");
 auto result=project_selection(ctx,*w,candidate,false);if(!result.ok)return reject(result.message);
 auto next=router_;
 if(readiness_.matricks){auto adopted=next.adopt_external(candidate,ctx.pools,ctx.selection);if(!adopted.ok)return reject(adopted.message);}
 router_=std::move(next);public_kind_=value_namespace(public_kind)?public_kind:candidate.selection_kind();
 return candidate.set_command_result(yes(result.message.empty()?candidate.last_message():result.message));
}
Programmer::Result ConsoleProgrammingAccess::commit_value_edit(const ProgrammingAccessContext&ctx,Programmer& candidate,const Programmer& before,std::optional<ObjectKind> public_target,bool use_filter){
 auto reject=[&](std::string msg){candidate=before;return candidate.set_command_result(fail(std::move(msg)));};
 if(auto e=guard(ctx,Route::ValueEdit);!e.empty())return reject(e);
 const auto w=policy(ctx);if(!w)return reject("World membership unavailable");
 // Capture real edited identities exactly once. Projecting/restoring the
 // candidate may change its trace, so never recalculate a second time.
 const auto changed=candidate.parameter_edits_since(before);
 std::vector<Key> world_keys;std::vector<ParameterIdentity> data;
 for(const auto& k:changed){
   auto permitted=w->parameter_allowed(k);
   if(!permitted)return reject("World cannot resolve edited parameter identity");
   if(*permitted){world_keys.push_back(k);data.push_back(identity(ctx,k));}
 }
 if(!changed.empty()&&world_keys.empty())return reject("No edited parameters allowed in selected World");
 FilterDecision decision;
 std::set<Key> denied=changed;
 if(use_filter){
   decision=prepare_filter_use(ctx.pools,ctx.selection,data,FilterUse::ProgrammerAction);
   if(!decision.ok)return reject(decision.diagnostic);
   if(decision.permitted.empty()&&(!changed.empty()||!unrestricted_scope(ctx)))return reject("Filter permits no values for this operation");
   for(auto i:decision.permitted)denied.erase(world_keys.at(i));
 }else for(const auto& k:world_keys)denied.erase(k);
 candidate.restore_parameter_keys(before,denied);
 if(auto r=project_selection(ctx,*w,candidate,false);!r.ok)return reject(r.message);
 if(auto e=validate_imported_levels(ctx.patch,candidate.output_values(),candidate.output_attributes());!e.empty())return reject(e);
 // Rebase only a real external target or an actual recall that changes
 // selection, not the helper's private restoration of the same selection.
 const bool external=public_target.has_value()||candidate.selection()!=before.selection()||candidate.selection_kind()!=before.selection_kind();
 auto next=router_;
 if(external&&readiness_.matricks){
   auto adopted=next.adopt_external(candidate,ctx.pools,ctx.selection);if(!adopted.ok)return reject(adopted.message);
 }
 if(external){router_=std::move(next);public_kind_=public_target&&value_namespace(*public_target)?*public_target:candidate.selection_kind();}
 // The same pure validation is used by Console's ordinary sync, so actual
 // accepted value writes have now reached the candidate. A genuine no-op is
 // not a consuming operation.
 if(use_filter&&!changed.empty()&&!decision.permitted.empty())finish_filter_use(ctx.selection,decision,true);
 const auto message=denied.empty()?candidate.last_message():"World/Filter permitted "+std::to_string(changed.size()-denied.size())+" value(s)";
 return candidate.set_command_result(yes(message));
}
AccessStoreSource ConsoleProgrammingAccess::prepare_store(const ProgrammingAccessView&ctx,const Programmer&p,bool use_filter)const{
 AccessStoreSource out;out.uses_filter=use_filter;
 if(auto e=guard(ctx,Route::Store);!e.empty()){out.diagnostic=e;return out;}
 auto w=policy(ctx);if(!w){out.diagnostic="World membership unavailable";return out;}
 auto world=prepare_world_store_source(*w,p);
 if(!world.ok){out.diagnostic=world.diagnostic;return out;}
 out.programmer=std::move(world.programmer);
 if(use_filter){
   auto f=prepare_programmer_value_filter(ctx.pools,ctx.selection,out.programmer,ctx.attribute_names,ctx.attribute_indices);
   out.filter=std::move(f.decision);
   if(!out.filter.ok){out.diagnostic=out.filter.diagnostic;return out;}
   out.programmer.retain_active_parameters(active_keys(f));
 }
 out.ok=true;return out;
}
void ConsoleProgrammingAccess::finish_store(const ProgrammingAccessContext&ctx,const AccessStoreSource&prepared,bool actual_success)const{
 if(prepared.ok&&prepared.uses_filter)finish_filter_use(ctx.selection,prepared.filter,actual_success);
}
Programmer::Result ConsoleProgrammingAccess::activate_world(const ProgrammingAccessContext&ctx,unsigned slot,Programmer& pr){
 auto found=ctx.pools.worlds.find(slot);
 if(found==ctx.pools.worlds.end()||!found->second.definition)return fail("World definition unavailable");
 WorldAccessPolicy desired{slot,*found->second.definition,ctx.attribute_names,ctx.attribute_indices};
 if(!world_ready(desired))return fail("Restricted World requires enforcement on all relevant programming and display routes");
 auto state=ctx.selection;Programmer candidate=pr;
 auto applied=gma2port::activate_world(ctx.pools,state,slot,candidate,&ctx.patch,true,ctx.attribute_names,ctx.attribute_indices);
 if(!applied.ok)return fail(applied.message);
 auto next=router_;
 const bool changed_world=state.selected_world!=ctx.selection.selected_world;
 if(changed_world){
   next.discard_runtime();
   // An unknown prior MAtricks object must not prevent selecting Full for
   // recovery. Reset remains a separate explicit action.
   if(readiness_.matricks)(void)next.adopt_external(candidate,ctx.pools,state);
 }
 pr=std::move(candidate);ctx.selection=std::move(state);router_=std::move(next);return pr.set_command_result(yes(applied.message));
}
Programmer::Result ConsoleProgrammingAccess::select_matricks_pool(const ProgrammingAccessContext&ctx,unsigned slot,Programmer&pr){
 auto profile=ctx.pools.profiles.find(ctx.selection.profile);
 if(profile==ctx.pools.profiles.end())return fail("MAtricks profile unavailable");
 auto it=profile->second.matricks.find(slot);
 if(it==profile->second.matricks.end()||!it->second.definition)return fail("MAtricks definition unavailable");
 if(!it->second.reset&&!readiness_.matricks)return fail("MAtricks ordered selection routes not ready");
 auto w=policy(ctx);
 if(!w||!world_ready(*w)){
   if(!it->second.reset)return fail("Selected World access unavailable; select Full");
   router_.clear_all(ctx.pools,ctx.selection);return pr.set_command_result(yes("MAtricks Reset; selection unchanged"));
 }
 auto result=router_.select_pool(ctx.pools,ctx.selection,slot,pr,&ctx.patch);
 return pr.set_command_result({result.ok,result.message});
}
Programmer::Result ConsoleProgrammingAccess::matricks_action(const ProgrammingAccessContext&ctx,const MatricksRouteCommand&cmd,Programmer&pr,ObjectKind default_public,std::optional<MatricksDomain> raw){
 if(cmd.action!=MatricksRouteAction::Reset&&!readiness_.matricks)return fail("MAtricks ordered selection routes not ready");
 auto w=policy(ctx);
 if(!w||!world_ready(*w)){
   if(cmd.action!=MatricksRouteAction::Reset)return fail("Selected World access unavailable; select Full");
   router_.clear_all(ctx.pools,ctx.selection);return pr.set_command_result(yes("MAtricks Reset; selection unchanged"));
 }
 std::optional<std::set<int>> allowed;
 if(w&&!w->definition.all_fixtures)allowed=w->definition.fixtures;
 const auto public_kind=value_namespace(public_kind_)?public_kind_:default_public;
 auto domain=matricks_patch_domain(ctx.patch,public_kind,allowed);
 if(!domain&&raw&&(!w||w->unrestricted()))domain=std::move(raw);
 auto result=router_.execute(ctx.pools,ctx.selection,cmd,pr,&ctx.patch,domain);
 if(result.ok&&pr.selection_kind()!=ObjectKind::None&&value_namespace(public_kind))public_kind_=public_kind;
 return pr.set_command_result({result.ok,result.message});
}
Programmer::Result ConsoleProgrammingAccess::store_world(const ProgrammingAccessContext&ctx,const Programmer&pr,unsigned slot,std::string label,bool all_fixtures){
 auto prepared=prepare_store(ctx,pr,false);if(!prepared.ok)return fail(prepared.diagnostic);
 auto w=policy(ctx);
 if(all_fixtures&&(!w||!w->definition.all_fixtures))return fail("Cannot author All fixtures from a fixture-restricted World");
 // If a World restricts attributes, an empty active programmer cannot
 // silently produce an All-attributes World wider than access.
 if(w&&!w->definition.attributes.all&&prepared.programmer.empty())return fail("Cannot capture All attributes from a restricted World");
 auto result=store_authored_world(ctx.pools,prepared.programmer,slot,std::move(label),all_fixtures);
 return {result.ok,result.message};
}
Programmer::Result ConsoleProgrammingAccess::store_matricks(const ProgrammingAccessContext&ctx,unsigned slot,std::string label){
 if(!readiness_.matricks)return fail("MAtricks ordered selection routes not ready");
 auto result=router_.store_simple(ctx.pools,ctx.selection,slot,std::move(label));
 return {result.ok,result.message};
}
Programmer::Result ConsoleProgrammingAccess::clear(const ProgrammingAccessContext&ctx,Programmer& pr,bool full_clear){
 if(auto e=guard(ctx,Route::ScopedClear);!e.empty())return pr.set_command_result(fail(e));
 auto w=policy(ctx);if(!w)return pr.set_command_result(fail("World membership unavailable"));
 WorldRouteResult result;
 if(w->unrestricted()){
   auto r=full_clear?pr.clear_all():pr.apply(parse_command("Clear"),&ctx.patch);
   result={r.ok,r.ok,r.message,pr.selection().empty()&&!pr.has_clearable_content()};
 }else result=clear_world_programmer(*w,pr,full_clear);
 if(!result.ok)return pr.set_command_result(fail(result.message));
 if(result.scope_fully_cleared){clear_temporary_filter(ctx.selection);router_.clear_all(ctx.pools,ctx.selection);public_kind_=ObjectKind::None;}
 else if(pr.selection().empty()){router_.discard_runtime();if(readiness_.matricks)(void)router_.adopt_external(pr,ctx.pools,ctx.selection);public_kind_=ObjectKind::None;}
 return pr.set_command_result(yes(result.message));
}
Programmer::Result ConsoleProgrammingAccess::off(const ProgrammingAccessContext&ctx,Programmer& pr,const Command&cmd){
 if(auto e=guard(ctx,Route::ProgrammerOff);!e.empty())return pr.set_command_result(fail(e));
 auto w=policy(ctx);if(!w)return pr.set_command_result(fail("World membership unavailable"));
 if(w->unrestricted()){
   auto r=pr.apply(cmd,&ctx.patch);
   if(r.ok){router_.discard_runtime();public_kind_=ObjectKind::None;if(readiness_.matricks)(void)router_.adopt_external(pr,ctx.pools,ctx.selection);}
   return r;
 }
 if(cmd.target.empty()){
   auto r=clear_world_programmer(*w,pr,true);if(r.ok){router_.discard_runtime();public_kind_=ObjectKind::None;}
   return pr.set_command_result({r.ok,r.message});
 }
 if(cmd.target.kind!=ObjectKind::Fixture&&cmd.target.kind!=ObjectKind::Channel)return pr.set_command_result(fail("Off is not a programmer fixture/channel action"));
 // Verify explicit target selection against the actual logical Channel
 // translation before evaluating the real Off edits.
 Programmer explicit_target=pr;Command select=cmd;select.kind=CommandKind::Select;
 auto checked=explicit_target.apply(select,&ctx.patch);
 if(!checked.ok)return pr.set_command_result(checked);
 auto projected=project_world_selection(*w,explicit_target.selection_kind(),explicit_target.selection());
 if(!projected.ok||projected.allowed.empty())return pr.set_command_result(fail(projected.ok?"No Off targets allowed in selected World":projected.diagnostic));
 Programmer candidate=pr;
 auto r=candidate.apply(cmd,&ctx.patch);if(!r.ok)return pr.set_command_result(r);
 // Off isn't a Filter-consuming value retrieval/Store operation.
 const auto changed=candidate.parameter_edits_since(pr);std::set<Key> denied;
 for(const auto& k:changed){auto yes=w->parameter_allowed(k);if(!yes)return pr.set_command_result(fail("World cannot resolve Off parameter identity"));if(!*yes)denied.insert(k);}
 candidate.restore_parameter_keys(pr,denied);
 auto selection=project_selection(ctx,*w,candidate,true);if(!selection.ok)return pr.set_command_result(selection);
 pr=std::move(candidate);router_.discard_runtime();public_kind_=ObjectKind::None;
 if(readiness_.matricks)(void)router_.adopt_external(pr,ctx.pools,ctx.selection);
 return pr.set_command_result(yes("Off: permitted World programmer values released"));
}
} // namespace gma2port

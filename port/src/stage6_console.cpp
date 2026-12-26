#include "gma2port/console.hpp"
#include <cstdio>
#include <cmath>
namespace gma2port {
void Console::install_native_timer_states(){
    timers_.clear();selected_timer_=0;
    for(const auto& [slot,source]:stage6_.auxiliary.native_timers.objects){
        if(!source.supported()||!slot||slot>9999)continue;
        TimerState timer;timer.number=static_cast<int>(slot);timer.name=source.name;
        if(source.settings){timer.countdown=source.settings->countdown;timer.when_restarting_reset=source.settings->when_restarting_reset;timer.countdown_time=source.settings->countdown_time;}
        timers_.emplace(timer.number,std::move(timer));
    }
}
void Console::install_native_stage6(const gma2::Container& source){
    auto imported=stage6_.install_native(source,patch_);
    if(!imported.ok)stage6_.mark_native_unavailable();
    install_native_timer_states();
    const auto& a=stage6_.auxiliary;
    std::fprintf(stderr,"native-stage6: ok=%d images=%zu plugins=%zu timers-known=%zu timers-unavailable=%zu channel-pages=%zu native-master-targets=%zu\n",imported.ok?1:0,a.images.objects().size(),a.plugins.objects().size(),a.native_timers.known,a.native_timers.unavailable,stage6_.channel_pages.pages().size(),stage6_.native_masters.assignments.size());
}
void Console::mark_native_stage6_unavailable(){stage6_.mark_native_unavailable();install_native_timer_states();}
Console::Result Console::restore_stage6(const std::optional<SavedStage6Show>& source){
    Stage6ShowState staged;if(source){const auto r=staged.restore(*source);if(!r.ok)return {false,r.message};}
    stage6_=std::move(staged);return {true,"Window object stores restored; external runtime disabled"};
}
bool Console::group_master_group_change_allowed(const Programmer& before,const Programmer& after)const{
    for(const auto& [address,binding]:stage6_.group_masters.bindings()){
        (void)address;
        if(before.group_kind(binding.group)!=after.group_kind(binding.group)||before.group_fixtures(binding.group)!=after.group_fixtures(binding.group))return false;
    }return true;
}
bool Console::group_master_patch_change_allowed(const PatchTable& candidate)const{
    for(const auto& [address,binding]:stage6_.group_masters.bindings()){
        (void)address;
        for(int id:group_master_programmer_.group_fixtures(binding.group)){
            const auto* old=patch_.find(id);const auto* next=candidate.find(id);if(!old||!next)return false;
            const auto a=resolve_dimmer(patch_,id),b=resolve_dimmer(candidate,id);
            if(old->universe!=next->universe||old->address!=next->address||old->footprint!=next->footprint||patch_.type_of(id)!=candidate.type_of(id)||a.kind!=b.kind||a.kind==DimmerKind::Unavailable||a.offset!=b.offset||a.fine_offset!=b.fine_offset||a.ultra_offset!=b.ultra_offset)return false;
        }
    }return true;
}
void Console::group_master_sync_programmer(const Programmer& p){
    group_master_programmer_.set_groups(p.groups(),p.channel_groups());group_master_programmer_.set_group_labels(p.group_labels());
}
void Console::sync_group_master_bank(){
    if(!executors_)return;
    for(const auto&[address,binding]:stage6_.group_masters.bindings())if(const auto i=executors_->display_slot(address.page-1,static_cast<int>(address.executor));i){
        const auto card=stage6_.group_masters.card(*executors_,group_master_programmer_,address);
        if(card.available)(void)executors_->reserve_group_master(*i,binding.group,card.label,binding.level);
    }dirty_=true;
}
bool Console::restore_group_master_bank(const Programmer& p){
    group_master_sync_programmer(p);
    if(stage6_.group_masters.bindings().empty())return true;
    if(!executors_)return false;
    auto stage=*executors_;
    for(const auto&[a,b]:stage6_.group_masters.bindings()){
        if(!stage.make_physical_page_available(a.page-1))return false;
        const auto i=stage.display_slot(a.page-1,static_cast<int>(a.executor));const auto card=stage6_.group_masters.card(stage,p,a);
        if(!i||!card.available||!stage.reserve_group_master(*i,b.group,card.label,b.level))return false;
    }
    *executors_=std::move(stage);return true;
}
Console::Result Console::assign_group_master(GroupMasterAddress address,int group,Programmer& p){
    if(!source_show_.empty()||!executors_||!executors_->physical_addressing()||executors_->native_addressing())return {false,"Group Master requires an independent physical executor page"};
    if(const auto refusal=programming_access_guard(ProgrammingAccessRoute::WholePresetGroupEdit);!refusal.empty())return {false,refusal};
    const auto members=p.group_fixtures(group);
    if(p.group_kind(group)!=ObjectKind::Fixture||members.empty())return {false,"Group Master requires an actual fixture group"};
    for(int id:members)if(!patch_.find(id)||resolve_dimmer(patch_,id).kind==DimmerKind::Unavailable)return {false,"Group Master requires known patched fixture dimmers"};
    auto candidate=*executors_;if(!candidate.make_physical_page_available(address.page-1))return {false,"Group Master page unavailable"};
    auto authored=stage6_.group_masters;auto result=authored.assign(candidate,p,address,group,GroupMasterMode::Positive);if(!result.ok)return {false,result.message};
    const auto i=candidate.display_slot(address.page-1,static_cast<int>(address.executor));const auto c=authored.card(candidate,p,address);
    if(!i||!c.available||!candidate.reserve_group_master(*i,group,c.label,c.binding.level))return {false,"Group Master physical assignment unavailable"};
    *executors_=std::move(candidate);stage6_.group_masters=std::move(authored);group_master_sync_programmer(p);dirty_=true;
    return {true,"Assigned Group "+std::to_string(group)+" to local Group Master "+std::to_string(address.page)+"."+std::to_string(address.executor)+" (Positive, neutral)"};
}
Console::Result Console::set_physical_fader(std::size_t slot,double level){
    if(!executors_||slot>=executors_->size()||!std::isfinite(level)||level<0||level>1)return {false,"Physical fader unavailable"};
    if(executors_->executors()[slot].group_master>0){const GroupMasterAddress a{static_cast<unsigned>(slot/ExecutorBank::kPhysicalPageSize+1),static_cast<unsigned>(slot%ExecutorBank::kPhysicalPageSize+1)};const auto r=stage6_.group_masters.set_level(*executors_,group_master_programmer_,a,level);if(!r.ok)return {false,r.message};executors_->set_fader(slot,level);dirty_=true;return {true,r.message};}
    const int sequence=executors_->sequence_of(slot);if(sequence<=0)return {false,"Executor has no assigned sequence or local Group Master"};
    executors_->set_fader(slot,level);set_sequence_master(sequence,executors_->fader(slot));record_timecode_fader(slot);return {true,"Executor master changed"};
}
Console::Result Console::stage6_object_action(const Command& cmd,Programmer& p){
    if(!cmd.stage6_object)return {false,"Missing exact local object action"};
    const auto& a=*cmd.stage6_object;using V=Stage6ObjectVerb;
    if(a.verb==V::ChannelAssign){if(const auto refusal=programming_access_guard(ProgrammingAccessRoute::PatchMutation);!refusal.empty())return {false,refusal};}
    if(a.verb==V::GroupMasterAssign)return assign_group_master({a.page,a.position},static_cast<int>(a.slot),p);
    const auto result=[](const auto& r){return Result{r.ok,r.message};};
    switch(a.verb){
    case V::ChannelPageSelect:return result(stage6_.channel_pages.select(a.slot));
    case V::ChannelPageStore:return result(stage6_.channel_pages.store(a.slot));
    case V::ChannelPageLabel:return result(stage6_.channel_pages.label(a.slot,a.label));
    case V::ChannelAssign:return result(stage6_.channel_pages.assign(a.page,a.position,a.slot,patch_));
    case V::ImageLock:case V::ImageUnlock:return result(stage6_.auxiliary.images.set_locked(a.slot,a.verb==V::ImageLock));
    case V::GroupMasterAssign:break;
    }return {false,"Unsupported local object action"};
}

}

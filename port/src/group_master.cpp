#include "gma2port/group_master.hpp"
#include <algorithm>
#include <cmath>
#include <set>
namespace gma2port {
namespace {
GroupMasterResult ok(std::string text){return {true,std::move(text)};}
GroupMasterResult fail(std::string text){return {false,std::move(text)};}
bool address_valid(GroupMasterAddress a){return a.page>=1&&a.page<=999&&a.executor>=1&&a.executor<=30;}
bool mode_valid(GroupMasterMode mode){return mode==GroupMasterMode::Positive||mode==GroupMasterMode::Negative||mode==GroupMasterMode::Additive;}
bool level_valid(double v){return std::isfinite(v)&&v>=0&&v<=1;}
double neutral(GroupMasterMode m){return m==GroupMasterMode::Additive?0.:1.;}
std::optional<std::size_t> local_available(const ExecutorBank& bank,GroupMasterAddress a,int group=0){
    if(!address_valid(a)||!bank.physical_addressing())return {};
    auto index=bank.display_slot(a.page-1,static_cast<int>(a.executor));if(!index)return {};
    const auto& e=bank.executors().at(*index);
    if(bank.native_addressing()||e.native_occupied||e.sequence>0||e.native_record_present||(e.group_master>0&&e.group_master!=group))return {};
    return index;
}
std::vector<int> resolve_members(const Programmer& p,int group){
    if(p.group_kind(group)!=ObjectKind::Fixture)return {};
    auto m=p.group_fixtures(group);if(m.empty()||std::any_of(m.begin(),m.end(),[](int id){return id<=0;}))return {};
    std::set<int> unique;std::vector<int> out;
    for(int id:m)if(unique.insert(id).second)out.push_back(id);
    return out;
}
}
const char* group_master_mode_name(GroupMasterMode m){switch(m){case GroupMasterMode::Positive:return "Positive";case GroupMasterMode::Negative:return "Negative";case GroupMasterMode::Additive:return "Additive";}return "Unavailable";}
const GroupMasterBinding* GroupMasterStore::find(GroupMasterAddress a)const{auto p=bindings_.find(a);return p==bindings_.end()?nullptr:&p->second;}
GroupMasterResult GroupMasterStore::restore(std::map<GroupMasterAddress,GroupMasterBinding> b){
    if(b.size()>29970)return fail("Too many local Group Masters");
    for(const auto& [a,m]:b)if(a!=m.address||!address_valid(a)||m.group<=0||!mode_valid(m.mode)||!level_valid(m.level))return fail("Invalid Group Master definition");
    bindings_=std::move(b);return ok("Restored local Group Masters");
}
GroupMasterResult GroupMasterStore::assign(const ExecutorBank& bank,const Programmer& p,GroupMasterAddress a,int group,GroupMasterMode mode){
    if(!local_available(bank,a)||find(a))return fail("Group Master needs a verified empty physical fader");
    if(!mode_valid(mode)||resolve_members(p,group).empty())return fail("Group Master needs actual fixture Group membership");
    bindings_.emplace(a,GroupMasterBinding{a,group,mode,neutral(mode)});return ok("Assigned local Group Master (neutral)");
}
GroupMasterResult GroupMasterStore::erase(GroupMasterAddress a){if(!bindings_.erase(a))return fail("Group Master absent");return ok("Released local Group Master");}
GroupMasterCard GroupMasterStore::card(const ExecutorBank& bank,const Programmer& p,GroupMasterAddress a)const{
    GroupMasterCard out;const auto* m=find(a);if(!m){out.diagnostic="Group Master absent";return out;}out.binding=*m;out.label=p.group_label(m->group);if(out.label.empty())out.label="Group "+std::to_string(m->group);
    if(!local_available(bank,a,m->group)){out.diagnostic="Physical executor no longer reserved or local";return out;}
    out.members=resolve_members(p,m->group);if(out.members.empty()){out.diagnostic="Group fixture membership unavailable";return out;}out.available=true;return out;
}
GroupMasterResult GroupMasterStore::set_level(const ExecutorBank& bank,const Programmer& p,GroupMasterAddress a,double level){if(!level_valid(level)||!card(bank,p,a).available)return fail("Group Master unavailable or invalid level");bindings_.at(a).level=level;return ok("Set local Group Master level");}
GroupMasterResult GroupMasterStore::set_mode(const ExecutorBank& bank,const Programmer& p,GroupMasterAddress a,GroupMasterMode mode){if(!mode_valid(mode)||!card(bank,p,a).available)return fail("Group Master unavailable or invalid mode");auto& b=bindings_.at(a);b.mode=mode;b.level=neutral(mode);return ok("Changed Group Master mode at neutral level");}
GroupMasterResult GroupMasterStore::set_all(const ExecutorBank& bank,const Programmer& p,GroupMasterMode mode,double level){
    if(!mode_valid(mode)||!level_valid(level))return fail("Invalid Group Master mode or level");
    bool any=false;
    // Transactional bulk action: do not claim all changed when an actual
    // target failed validation.
    for(const auto&[a,b]:bindings_)if(b.mode==mode){if(!card(bank,p,a).available)return fail("A Group Master target is unavailable");any=true;}
    if(!any)return fail("No Group Masters of this mode");
    for(auto&[a,b]:bindings_){(void)a;if(b.mode==mode)b.level=level;}return ok("Set all local Group Masters of selected mode");
}
GroupMasterPicture GroupMasterStore::apply(const ExecutorBank& bank,const Programmer& p,const std::map<int,double>& input)const{
    GroupMasterPicture out;out.intensities=input;std::map<int,double> positive,negative;
    for(const auto&[a,b]:bindings_){const auto view=card(bank,p,a);if(!view.available){++out.unavailable;continue;}for(int id:view.members){
        if(b.mode==GroupMasterMode::Positive){auto[it,new_value]=positive.try_emplace(id,b.level);if(!new_value)it->second=std::max(it->second,b.level);}
        else if(b.mode==GroupMasterMode::Negative){auto[it,new_value]=negative.try_emplace(id,b.level);if(!new_value)it->second=std::min(it->second,b.level);}
        else {auto[it,new_value]=out.additive.try_emplace(id,b.level*100.);if(!new_value)it->second=std::max(it->second,b.level*100.);}
    }}
    for(const auto&[id,value]:out.additive)if(value>0){auto[it,new_value]=out.intensities.try_emplace(id,value);if(!new_value)it->second=std::max(it->second,value);}
    for(auto&[id,value]:out.intensities){const auto pos=positive.find(id),neg=negative.find(id);const double factor=std::min(pos==positive.end()?1.:pos->second,neg==negative.end()?1.:neg->second);if(factor<1.)out.factors[id]=factor;value=std::clamp(value*factor,0.,100.);}
    return out;
}
}

#include "gma2port/native_master_assignments.hpp"
#include "gma2port/native_executor_import.hpp"
#include <iomanip>
#include <istream>
#include <ostream>
#include <tuple>
#include <limits>
namespace gma2port {
namespace {
using namespace native_executor_detail;
struct Target {unsigned slot=0,family=0;std::string label;};
using TargetKey=std::tuple<std::uint32_t,std::uint32_t,std::uint32_t>;
using Targets=std::map<TargetKey,std::vector<Target>>;
void add(Targets& targets,const Reader& rd,const Record&r,unsigned slot,unsigned family,std::size_t label_at){
    const auto id=rd.field(r,0),aux=rd.field(r,4);
    if(!id||!aux||!*id||*id==0xffffffffu)return;
    // Duplicate raw tuples must remain ambiguous even if one record's body
    // is malformed, not allow the remaining body to appear uniquely valid.
    const auto name=rd.name(r,label_at);
    bool proved=false;
    if(name){
        if(r.class_id==75){const auto count_at=52+name->size();const auto count=rd.field(r,count_at);proved=count&&*count<=99999&&rd.size(r)==count_at+16+static_cast<std::size_t>(*count)*4;}
        else if(r.class_id==98){const auto base=36+name->size();proved=rd.size(r)==332+name->size()&&rd.is(r,base,12)&&rd.is(r,base+8,64)&&rd.is(r,base+12,0)&&rd.is(r,base+16,20)&&rd.is(r,base+20,0);}
    }
    targets[{r.class_id,*id,*aux}].push_back(proved?Target{slot,family,*name}:Target{});
}
constexpr std::size_t max_assignments=999u*ExecutorBank::kPhysicalPageSize;
bool address_ok(unsigned p,unsigned e){return p>0&&p<=999&&e>0&&e<=ExecutorBank::kPhysicalPageSize;}
bool target_ok(const NativeMasterAssignment& a){return (a.target_class==75||a.target_class==98)&&address_ok(a.page,a.executor)&&a.label.size()<=128&&std::none_of(a.label.begin(),a.label.end(),[](unsigned char c){return c<32||c==127;})&&(a.resolved?((a.target_class==75&&a.slot>0&&a.slot<=9999&&!a.family)||(a.target_class==98&&a.family>0&&a.family<=5&&a.slot>0&&a.slot<=1000)):a.slot==0&&a.family==0&&a.label.empty())&&(!a.raw_controls_present? a.raw_controls==decltype(a.raw_controls){}:true);}
}
NativeMasterAssignments decode_native_master_assignments(const gma2::Container& source){NativeMasterAssignments out;try{
    const auto roots=gma2::index_show_roots(source);const Record* pages=nullptr;const Record* groups=nullptr;const Record* special=nullptr;
    for(const auto&r:roots){const Record** dest=nullptr;switch(r.class_id){case 101:dest=&pages;break;case 73:dest=&groups;break;case 97:dest=&special;break;default:break;}if(dest){if(*dest){out.state=NativeMasterAssignments::State::Corrupt;out.diagnostic="Duplicate master assignment collection";return out;}*dest=&r;}}
    if(!pages)return out;
    const auto v=gma2::parse_header(source.bytes);if(v.legacy_encoding||v.major!=3||v.minor!=9||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38))){out.state=NativeMasterAssignments::State::Unsupported;out.diagnostic="Native master target framing unverified";return out;}
    Reader rd(source);Targets targets;
    if(groups){auto pools=rd.children(*groups,24,74,1);if(pools&&pools->size()==1&&(*pools)[0].class_id==74){if(auto records=rd.children((*pools)[0],32,75,9999))for(unsigned i=0;i<records->size();++i)if((*records)[i].class_id)add(targets,rd,(*records)[i],i+1,0,48);}}
    if(special){if(auto families=rd.children(*special,24,288,5);families&&families->size()==5)for(unsigned f=0;f<families->size();++f)if((*families)[f].class_id){if(auto records=rd.children((*families)[f],32,98,1000))for(unsigned i=0;i<records->size();++i)if((*records)[i].class_id)add(targets,rd,(*records)[i],i+1,f+1,32);}}
    auto pools=rd.children(*pages,24,103,32);if(!pools||pools->size()<2||(*pools)[1].class_id!=103){out.state=NativeMasterAssignments::State::Unsupported;out.diagnostic="Native physical assignment namespace missing";return out;}
    auto records=rd.children((*pools)[1],32,104,999);auto decoded=records?parse_pages(rd,*records,true):std::optional<Pages>{};if(!decoded){out.state=NativeMasterAssignments::State::Unsupported;out.diagnostic="Native physical assignment framing unverified";return out;}
    for(unsigned p=0;p<decoded->size();++p){if(!(*decoded)[p])continue;const auto& slots=(*decoded)[p]->records;for(unsigned i=0;i<slots.size();++i){const auto&r=slots[i];if(!r.class_id)continue;const auto kind=rd.field(r,32),id=rd.field(r,36),aux=rd.field(r,40);if(!kind||(*kind!=75&&*kind!=98))continue;
        NativeMasterAssignment a;a.page=p+1;a.executor=i+1;a.target_class=*kind;a.target_id=id.value_or(0u);a.target_aux=aux.value_or(0u);
        if(rd.has(r,44,52)){a.raw_controls_present=true;for(unsigned j=0;j<a.raw_controls.size();++j)a.raw_controls[j]=*rd.field(r,44+j*4);}
        if(id&&aux&&verified_physical(i)){const auto t=targets.find({*kind,*id,*aux});if(t!=targets.end()&&t->second.size()==1&&t->second.front().slot){const auto&o=t->second.front();a.slot=o.slot;a.family=o.family;a.label=o.label;a.resolved=true;}}
        out.assignments.emplace(GroupMasterAddress{a.page,a.executor},std::move(a));
    }}out.state=NativeMasterAssignments::State::Ok;out.diagnostic="Native master assignment identities retained; runtime/modes unverified. No native master was activated.";return out;
}catch(const std::exception&){out={};out.state=NativeMasterAssignments::State::Corrupt;out.diagnostic="Unreadable native master assignment collection";return out;}}
bool write_master_assignments(std::ostream& out,const GroupMasterStore& local,const NativeMasterAssignments& native){
    if(local.bindings().size()>29970||native.assignments.size()>max_assignments||native.diagnostic.size()>512||(!native.assignments.empty()&&native.state!=NativeMasterAssignments::State::Ok)||static_cast<unsigned>(native.state)>3)return false;
    out<<"gma2port-master-assignments 1 "<<local.bindings().size()<<' '<<static_cast<unsigned>(native.state)<<' '<<native.assignments.size()<<' '<<std::quoted(native.diagnostic)<<'\n'<<std::setprecision(std::numeric_limits<double>::max_digits10);
    for(const auto& [a,b]:local.bindings())out<<"groupmaster "<<a.page<<' '<<a.executor<<' '<<b.group<<' '<<static_cast<unsigned>(b.mode)<<' '<<b.level<<'\n';
    for(const auto& [key,a]:native.assignments){if(key!=GroupMasterAddress{a.page,a.executor}||!target_ok(a))return false;out<<"nativemaster "<<a.page<<' '<<a.executor<<' '<<a.target_class<<' '<<a.target_id<<' '<<a.target_aux<<' '<<a.slot<<' '<<a.family<<' '<<a.resolved<<' '<<a.raw_controls_present<<' '<<std::quoted(a.label);for(auto w:a.raw_controls)out<<' '<<w;out<<'\n';}
    out<<"end-master-assignments\n";return bool(out);
}
bool read_master_assignments(std::istream& in,GroupMasterStore& local,NativeMasterAssignments& native){
    std::string tag,diag;unsigned version=0,state=0;std::size_t count=0,native_count=0;
    if(!(in>>tag>>version>>count>>state>>native_count>>std::quoted(diag))||tag!="gma2port-master-assignments"||version!=1||count>29970||state>3||native_count>max_assignments||diag.size()>512||(state!=3&&native_count))return false;
    std::map<GroupMasterAddress,GroupMasterBinding> bindings;NativeMasterAssignments next;next.state=static_cast<NativeMasterAssignments::State>(state);next.diagnostic=std::move(diag);
    for(std::size_t i=0;i<count;++i){GroupMasterBinding b;unsigned mode=0;if(!(in>>tag>>b.address.page>>b.address.executor>>b.group>>mode>>b.level)||tag!="groupmaster"||mode>2)return false;b.mode=static_cast<GroupMasterMode>(mode);if(!bindings.emplace(b.address,b).second)return false;}
    for(std::size_t i=0;i<native_count;++i){NativeMasterAssignment a;unsigned res=0,raw=0;if(!(in>>tag>>a.page>>a.executor>>a.target_class>>a.target_id>>a.target_aux>>a.slot>>a.family>>res>>raw>>std::quoted(a.label))||tag!="nativemaster"||res>1||raw>1)return false;a.resolved=res!=0;a.raw_controls_present=raw!=0;for(auto& w:a.raw_controls)if(!(in>>w))return false;if(!target_ok(a)||!next.assignments.emplace(GroupMasterAddress{a.page,a.executor},std::move(a)).second)return false;}
    if(!(in>>tag)||tag!="end-master-assignments")return false;
    GroupMasterStore staged;
    if(!staged.restore(std::move(bindings)).ok)return false;
    local=std::move(staged);native=std::move(next);return true;
}
}

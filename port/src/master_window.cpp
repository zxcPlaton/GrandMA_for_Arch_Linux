#include "gma2port/master_window.hpp"
#include "gma2port/native_executor_import.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
namespace gma2port {
namespace {
using namespace native_executor_detail;
constexpr std::array<unsigned,5> factory_counts{11,6,16,16,50};
unsigned family_for(MasterWindowTab t){switch(t){case MasterWindowTab::Speed:return 3;case MasterWindowTab::Rate:return 4;case MasterWindowTab::Playback:return 5;default:return 0;}}
std::vector<const NativeMasterAssignment*> native_groups(const NativeMasterAssignments* source){std::vector<const NativeMasterAssignment*> result;if(source)for(const auto& [address,a]:source->assignments){(void)address;if(a.target_class==75)result.push_back(&a);}return result;}
std::size_t total_for(MasterWindowTab t,const GroupMasterStore& g,const SpecialMasterInventory& s,const NativeMasterAssignments* native){const auto f=family_for(t);return f?s.families[f-1].size():g.bindings().size()+native_groups(native).size();}
void tile(Surface&s,const Theme&t,Rect r,std::string text,std::uint32_t color=0){if(r.empty())return;s.fill_rect(r.x,r.y,r.w,r.h,t.panel);s.frame_rect(r.x,r.y,r.w,r.h,t.frame);while(!text.empty()&&stroke_text_width(text,10)>r.w-6)text.pop_back();if(r.h>=14)s.stroke_text_line(r.x+3,r.y+3,text,color?color:t.text,10);}
std::uint32_t factory_id(unsigned family,unsigned zero){
    switch(family){case 1:return zero<9?0x0000000bu+zero*0x02000000u:zero==9?0x0230000bu:0x0430000bu;case 2:return 0x1200000bu+zero*0x02000000u;case 3:return 0x1e00000bu+zero*0x02000000u;case 4:return zero==0?0x3e00000bu:0x0010000bu+(zero-1)*0x02000000u;case 5:return zero<17?0x1e10000bu+zero*0x02000000u:zero<49?0x0020000bu+(zero-17)*0x02000000u:0x0030000bu;default:return 0;}
}
std::string factory_name(unsigned family,unsigned zero){static const std::array<const char*,11> one{"Master","XFade","XFade A","XFade B","Rate","Fade","MFade","Temp","Speed","IFad","OFad"};static const std::array<const char*,6> two{"Grand","Program Time","Exec Time","Snd Out","Snd In","Snd Fade"};if(family==1)return one.at(zero);if(family==2)return two.at(zero);if(family==3)return zero==15?"BPM":"Speed "+std::to_string(zero+1);if(family==4)return "Rate "+std::to_string(zero+1);return "Playback "+std::to_string(zero+1);}
}
SpecialMasterInventory local_special_master_identities(){SpecialMasterInventory s;s.state=SpecialMasterInventory::State::Ok;for(unsigned f=1;f<=5;++f)for(unsigned i=0;i<factory_counts[f-1];++i)s.families[f-1].push_back({f,i+1,factory_id(f,i),factory_name(f,i),{},false,true});s.diagnostic="Measured standard identities; special master runtime unavailable";return s;}
SpecialMasterInventory decode_native_special_masters(const gma2::Container& data){SpecialMasterInventory out;try{
    const auto roots=gma2::index_show_roots(data);const Record* root=nullptr;for(const auto&r:roots)if(r.class_id==97){if(root){out.state=SpecialMasterInventory::State::Corrupt;out.diagnostic="Duplicate master collection";return out;}root=&r;}if(!root)return out;
    const auto v=gma2::parse_header(data.bytes);if(v.legacy_encoding||v.major!=3||v.minor!=9||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38))){out.state=SpecialMasterInventory::State::Unsupported;out.diagnostic="Native master version unverified";return out;}
    Reader rd(data);auto families=rd.children(*root,24,288,5);if(!families||families->size()!=5){out.state=SpecialMasterInventory::State::Unsupported;out.diagnostic="Native master family framing unverified";return out;}
    for(std::size_t f=0;f<5;++f){const auto& family=(*families)[f];if(!family.class_id)continue;auto records=rd.children(family,32,98,1000);if(!records){out.state=SpecialMasterInventory::State::Unsupported;out.diagnostic="Native master record framing unverified";return out;}
      for(std::size_t i=0;i<records->size();++i){const auto&r=(*records)[i];if(!r.class_id)continue;SpecialMasterRecord o;o.family=static_cast<unsigned>(f+1);o.slot=static_cast<unsigned>(i+1);o.native=true;o.native_id=rd.field(r,0).value_or(0);
        const auto name=rd.name(r,32);if(name&&rd.size(r)==332+name->size()){
            const auto base=36+name->size();const auto raw=rd.field(r,base+4);
            if(raw&&rd.is(r,base,12)&&rd.is(r,base+8,64)&&rd.is(r,base+12,0)&&rd.is(r,base+16,20)&&rd.is(r,base+20,0)&&std::isfinite(std::bit_cast<float>(*raw))){o.name=*name;o.raw_level=*raw;o.framing_verified=true;}
        }
        out.families[f].push_back(std::move(o));
      }
    }out.state=SpecialMasterInventory::State::Ok;out.diagnostic="Real source master identities; native values and special controls not interpreted";return out;
}catch(const std::exception&){out.state=SpecialMasterInventory::State::Corrupt;out.diagnostic="Unreadable native master collection";return out;}}
MasterWindowLayout master_window_layout(Rect frame,MasterWindowTab tab,std::size_t total){MasterWindowLayout l;l.pane=frame;if(frame.w<80||frame.h<65)return l;const int h=std::max(16,std::min(25,frame.h/8));l.header={frame.x,frame.y,frame.w,h};const int tw=(frame.w-2)/4;for(int n=0;n<4;++n)l.tabs[static_cast<std::size_t>(n)]={frame.x+n*tw,frame.y+h,tw,h};const int bottom=frame.y+frame.h-(tab==MasterWindowTab::Group?h:0);l.body={frame.x,frame.y+2*h,frame.w-16,std::max(0,bottom-frame.y-2*h)};l.up={frame.x+frame.w-16,l.body.y,16,h};l.down={frame.x+frame.w-16,std::max(l.body.y,bottom-h),16,h};if(tab==MasterWindowTab::Group){const int bw=frame.w/6;for(int n=0;n<6;++n)l.bulk[static_cast<std::size_t>(n)]={frame.x+n*bw,bottom,bw,h};}const int cols=std::max(1,l.body.w/92),rows=std::max(0,l.body.h/86),w=l.body.w/cols;for(std::size_t i=0;i<std::min(total,static_cast<std::size_t>(rows*cols));++i){const int x=l.body.x+static_cast<int>(i%static_cast<std::size_t>(cols))*w,y=l.body.y+static_cast<int>(i/static_cast<std::size_t>(cols))*86;const int cw=w-3;MasterCardGeometry c;c.frame={x+1,y+1,cw,83};c.title={x+1,y+1,cw,20};c.fader={x+3,y+22,cw/2-3,60};c.full={x+cw/2,y+22,cw-cw/2,29};c.zero={x+cw/2,y+52,cw-cw/2,29};l.cards.push_back(c);}return l;}
void render_master_window(Surface&s,const Theme&t,Rect frame,const GroupMasterStore& g,const ExecutorBank& bank,const Programmer&p,const SpecialMasterInventory& inventory,const MasterWindowState&st,const NativeMasterAssignments* native){
    const auto total=total_for(st.tab,g,inventory,native);const auto l=master_window_layout(frame,st.tab,total);
    s.fill_rect(frame.x,frame.y,frame.w,frame.h,t.well);tile(s,t,l.header,"Masters (local controls / native inventory)");
    static constexpr const char* names[]={"Group","Speed","Rate","Playback"};for(std::size_t i=0;i<4;++i)tile(s,t,l.tabs[i],names[i],i==static_cast<std::size_t>(st.tab)?t.accent:t.text);tile(s,t,l.up,"^");tile(s,t,l.down,"v");
    if(st.tab==MasterWindowTab::Group){static constexpr const char* labels[]={"Pos Full","Pos Zero","Neg Full","Neg Zero","Add Full","Add Zero"};for(std::size_t i=0;i<6;++i)tile(s,t,l.bulk[i],labels[i]);}
    if(!total){tile(s,t,l.body,st.tab==MasterWindowTab::Group?"No assigned Group Masters":"Native special master inventory unavailable");return;}
    const auto first=std::min(st.first,total-1);
    if(st.tab==MasterWindowTab::Group){
        const auto source=native_groups(native);const auto nl=g.bindings().size();
        auto it=g.bindings().begin();std::advance(it,static_cast<std::ptrdiff_t>(std::min(first,nl)));
        for(std::size_t n=0;n<l.cards.size()&&first+n<total;++n){const auto&r=l.cards[n];tile(s,t,r.frame,"");
            if(first+n>=nl){const auto& a=*source.at(first+n-nl);const std::string label=a.resolved?(a.label.empty()?"Group "+std::to_string(a.slot):a.label):"Unknown Group";tile(s,t,r.title,std::to_string(a.page)+"."+std::to_string(a.executor)+" "+label,t.warn);tile(s,t,{r.frame.x,r.frame.y+20,r.frame.w,r.frame.h-20},"Source only",t.warn);continue;}
            const auto c=g.card(bank,p,it->first);++it;tile(s,t,r.title,std::to_string(c.binding.address.page)+"."+std::to_string(c.binding.address.executor)+" "+c.label,c.available?t.text:t.warn);tile(s,t,r.full,"Full");tile(s,t,r.zero,"Zero");tile(s,t,r.fader,group_master_mode_name(c.binding.mode));
            if(c.available){const int y=r.fader.y+static_cast<int>(std::lround((1.-c.binding.level)*std::max(0,r.fader.h-5)));s.fill_rect(r.fader.x+4,y,std::max(1,r.fader.w-8),5,t.accent);}
        }
    }else{
        const auto& records=inventory.families.at(family_for(st.tab)-1);for(std::size_t n=0;n<l.cards.size()&&first+n<records.size();++n){const auto&o=records[first+n];const auto&r=l.cards[n];tile(s,t,r.frame,"");tile(s,t,r.title,o.name.empty()?"Source "+std::to_string(o.slot):o.name);tile(s,t,{r.frame.x,r.frame.y+20,r.frame.w,r.frame.h-20},"Unavailable",t.warn);
            if(native){std::string refs;for(const auto& [address,a]:native->assignments)if(a.resolved&&a.target_class==98&&a.family==o.family&&a.slot==o.slot){if(!refs.empty())refs+=", ";refs+=std::to_string(address.page)+"."+std::to_string(address.executor);if(refs.size()>80)break;}if(!refs.empty())tile(s,t,{r.frame.x,r.frame.y+58,r.frame.w,24},refs,t.text_muted);}
        }
    }
}
MasterWindowAction master_window_click(GroupMasterStore&g,const ExecutorBank& bank,const Programmer&p,const SpecialMasterInventory& inventory,MasterWindowState& st,Rect frame,int x,int y,int button,const NativeMasterAssignments* native){
    if(!frame.contains(x,y))return {};
    const auto total=total_for(st.tab,g,inventory,native);const auto l=master_window_layout(frame,st.tab,total);
    for(std::size_t i=0;i<4;++i)if(button==1&&l.tabs[i].contains(x,y)){st.tab=static_cast<MasterWindowTab>(i);st.first=0;return {true,true,{}, {}};}
    if(button==4||button==5||l.up.contains(x,y)||l.down.contains(x,y)){const bool up=button==4||l.up.contains(x,y);if(up&&st.first) --st.first;else if(!up&&st.first+1<total)++st.first;return {true,true,{}, {}};}
    if(button!=1&&button!=3)return {true,false,{},"Master operation unavailable"};
    if(st.tab!=MasterWindowTab::Group)return {true,false,{},"Special master runtime not implemented; source inventory only"};
    for(std::size_t i=0;i<6;++i)if(l.bulk[i].contains(x,y)){if(button!=1)return {true,false,{},"Bulk master change requires left click"};auto r=g.set_all(bank,p,static_cast<GroupMasterMode>(i/2),i%2?0.:1.);return {true,r.ok,{},r.message};}
    if(!total)return {true,false,{},"No assigned Group Master"};
    const auto nl=g.bindings().size(),first=std::min(st.first,total-1);auto it=g.bindings().begin();std::advance(it,static_cast<std::ptrdiff_t>(std::min(first,nl)));
    for(std::size_t n=0;n<l.cards.size()&&first+n<total;++n){const auto&r=l.cards[n];
        if(first+n>=nl){if(r.frame.contains(x,y))return {true,false,{},"Native Group Master mode/level unavailable; source assignment retained"};continue;}
        const auto a=it->first;++it;
        if(r.title.contains(x,y)){const auto card=g.card(bank,p,a);if(button==3){if(!card.available)return {true,false,{},card.diagnostic};const auto mode=static_cast<GroupMasterMode>((static_cast<unsigned>(card.binding.mode)+1)%3);const auto rmode=g.set_mode(bank,p,a,mode);return {true,rmode.ok,{},rmode.message};}return {true,card.available,card.available?std::optional{a}:std::nullopt,card.available?"Locate local Group Master (right-click title to change mode)":card.diagnostic};}
        if(r.fader.contains(x,y)||r.full.contains(x,y)||r.zero.contains(x,y)){if(button!=1)return {true,false,{},"Use left click to set local Group Master level"};auto value=r.full.contains(x,y)?1.:r.zero.contains(x,y)?0.:std::clamp(1.-static_cast<double>(y-r.fader.y)/std::max(1,r.fader.h-1),0.,1.);const auto result=g.set_level(bank,p,a,value);return {true,result.ok,{},result.message};}
    }return {true,true,{}, {}};
}
}

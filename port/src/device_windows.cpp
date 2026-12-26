#include "gma2port/device_windows.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <type_traits>

namespace gma2port {
namespace {
constexpr std::size_t kMaxDevices=4096,kMaxFields=256,kMaxItems=100000,kMaxLog=8192;
constexpr auto kRdmFilters=std::array{"All","Current Fixture Type","Selection","Alerts/Warnings","Unmatched Fixtures"};
constexpr auto kRdmSections=std::array{"Parameters and Sensors","Parameters","Sensors"};
constexpr auto kRdmColumns=std::array{"ID Fixture","ID Chan","Name","Universe","Address","UID","Device Model","Manufacturer","Device Label","Status"};
constexpr auto kNdpViews=std::array{"Normal View","Dimmer View","Log View"};
constexpr auto kNdpReadouts=std::array{"Status Readout","Error Readout","Property Readout","Consumption Readout"};
constexpr std::uint32_t kDark=0x1a1a1a,kBlue=0x00007f,kGold=0x987526,kGray=0xBBBBBB,kWarn=0xE2B622,kRed=0xED4040;

template<class E> bool enumeration(E e,std::size_t count){const int v=static_cast<int>(e);return v>=0&&static_cast<std::size_t>(v)<count;}
bool safe(std::string_view s,std::size_t size=256){
    if(s.size()>size)return false;
    for(std::size_t i=0;i<s.size();){
        const auto b=static_cast<unsigned char>(s[i++]);
        if(b<0x80){if(b<0x20||b==0x7f)return false;continue;}
        unsigned n=0,value=0,minimum=0;
        if(b>=0xc2&&b<=0xdf){n=1;value=b&31;minimum=0x80;}
        else if(b>=0xe0&&b<=0xef){n=2;value=b&15;minimum=0x800;}
        else if(b>=0xf0&&b<=0xf4){n=3;value=b&7;minimum=0x10000;}
        else return false;
        if(n>s.size()-i)return false;
        for(unsigned j=0;j<n;++j){const auto c=static_cast<unsigned char>(s[i++]);if((c&0xc0)!=0x80)return false;value=(value<<6)|(c&63);}
        if(value<minimum||value>0x10ffff||(value>=0xd800&&value<=0xdfff)||(value>=0x80&&value<0xa0))return false;
    }
    return true;
}
bool status_valid(DeviceStatus s){return enumeration(s,5);}
DeviceSnapshotResult yes(std::string s){return {true,std::move(s)};}
DeviceSnapshotResult no(std::string s){return {false,std::move(s)};}
std::string status_text(DeviceStatus s){
    switch(s){case DeviceStatus::Normal:return "Normal";case DeviceStatus::Warning:return "Warning";case DeviceStatus::Alert:return "Alert";case DeviceStatus::Offline:return "Offline";case DeviceStatus::Unknown:break;}
    return "Unknown";
}
std::uint32_t status_color(DeviceStatus s){return s==DeviceStatus::Warning?kWarn:s==DeviceStatus::Alert?kRed:s==DeviceStatus::Normal?0x00aa55:kGray;}
std::string number(double v){std::ostringstream s;s<<std::setprecision(7)<<v;return s.str();}
template<class T> std::string observed(const std::optional<T>& v){return v?std::to_string(*v):"Unknown";}
std::string source_text(const DeviceSource& source,std::string_view backend){
    std::string text;
    switch(source.availability){
      case DeviceAvailability::Unavailable:text=std::string(backend)+" backend unavailable; no verified device inventory";break;
      case DeviceAvailability::Disconnected:text=std::string(backend)+" disconnected; no verified current device inventory";break;
      case DeviceAvailability::Live:text="Live "+source.provider+" observation";break;
      case DeviceAvailability::ImportedSnapshot:text="Imported "+source.provider+" snapshot (not live)";break;
    }
    if(source.has_observation()){
        text+=" @ "+observed(source.observed_unix_seconds);
        if(!source.complete)text+=" / incomplete inventory";
    }
    if(!source.diagnostic.empty())text+=" / "+source.diagnostic;
    return text;
}
std::optional<bool> match(const RdmDeviceRecord& d,RdmFilter f,const RdmSelectionContext& ctx){
    switch(f){
    case RdmFilter::All:return true;
    case RdmFilter::CurrentFixtureType:
        if(!ctx.current_fixture_type||d.fixture_type.empty())return {};
        return d.fixture_type==*ctx.current_fixture_type;
    case RdmFilter::Selection:
        if(ctx.selected_fixtures.empty()&&ctx.selected_channels.empty())return false;
        if(d.match==RdmMatch::Unmatched)return false;
        if(d.match!=RdmMatch::Matched)return {};
        if(d.fixture&&std::find(ctx.selected_fixtures.begin(),ctx.selected_fixtures.end(),*d.fixture)!=ctx.selected_fixtures.end())return true;
        if(d.channel&&std::find(ctx.selected_channels.begin(),ctx.selected_channels.end(),*d.channel)!=ctx.selected_channels.end())return true;
        if((!ctx.selected_fixtures.empty()&&!d.fixture)||(!ctx.selected_channels.empty()&&!d.channel))return {};
        return false;
    case RdmFilter::AlertsWarnings:
        if(d.status==DeviceStatus::Unknown)return {};
        return d.status==DeviceStatus::Warning||d.status==DeviceStatus::Alert;
    case RdmFilter::Unmatched:
        if(d.match==RdmMatch::Unknown)return {};
        return d.match==RdmMatch::Unmatched;
    }
    return {};
}
std::string rdm_cell(const RdmDeviceRecord& d,RdmColumn c){
    switch(c){
    case RdmColumn::Universe:return observed(d.universe);
    case RdmColumn::Address:return observed(d.address);
    case RdmColumn::Fixture:return observed(d.fixture);
    case RdmColumn::Channel:return observed(d.channel);
    case RdmColumn::Name:return d.fixture_name.empty()?"Unknown":d.fixture_name;
    case RdmColumn::Uid:return rdm_uid_text(d.uid);
    case RdmColumn::Label:return d.label.empty()?"Unknown":d.label;
    case RdmColumn::Manufacturer:return d.manufacturer.empty()?"Unknown":d.manufacturer;
    case RdmColumn::Model:return d.model.empty()?"Unknown":d.model;
    case RdmColumn::Status:return status_text(d.status);
    }
    return {};
}
template<class T> int compare(const T& a,const T& b,bool asc){return a==b?0:(a<b)==asc?-1:1;}
template<class T> int compare_known(const std::optional<T>& a,const std::optional<T>& b,bool asc){
    if(a.has_value()!=b.has_value())return a?-1:1;
    return a?compare(*a,*b,asc):0;
}
int compare_text(const std::string& a,const std::string& b,bool asc){if(a.empty()!=b.empty())return a.empty()?1:-1;return compare(a,b,asc);}
int rdm_compare(const RdmDeviceRecord& a,const RdmDeviceRecord& b,RdmColumn c,bool asc){
    switch(c){
      case RdmColumn::Universe:return compare_known(a.universe,b.universe,asc);
      case RdmColumn::Address:return compare_known(a.address,b.address,asc);
      case RdmColumn::Fixture:return compare_known(a.fixture,b.fixture,asc);
      case RdmColumn::Channel:return compare_known(a.channel,b.channel,asc);
      case RdmColumn::Name:return compare_text(a.fixture_name,b.fixture_name,asc);
      case RdmColumn::Uid:return compare(a.uid,b.uid,asc);
      case RdmColumn::Label:return compare_text(a.label,b.label,asc);
      case RdmColumn::Manufacturer:return compare_text(a.manufacturer,b.manufacturer,asc);
      case RdmColumn::Model:return compare_text(a.model,b.model,asc);
      case RdmColumn::Status:return compare_known(a.status==DeviceStatus::Unknown?std::optional<DeviceStatus>{}:a.status,b.status==DeviceStatus::Unknown?std::optional<DeviceStatus>{}:b.status,asc);
    }
    return 0;
}
std::optional<ObservedValue> dynamic_value(const RdmDeviceRecord& d,RdmDynamicColumn key){
    if(key.kind==RdmDynamicColumn::Kind::Parameter){for(const auto& p:d.parameters)if(p.pid==key.primary&&p.subdevice==key.subdevice)return p.field.value;}
    else for(const auto& sensor:d.sensors)if(sensor.number==key.primary&&sensor.present)return *sensor.present;
    return {};
}
std::string dynamic_cell(const RdmDeviceRecord& d,RdmDynamicColumn key){
    if(key.kind==RdmDynamicColumn::Kind::Parameter){for(const auto& p:d.parameters)if(p.pid==key.primary&&p.subdevice==key.subdevice){
        auto value=device_field_text(p.field);return value.substr(p.field.name.size()+2);}}
    else for(const auto& q:d.sensors)if(q.number==key.primary&&q.present)return number(*q.present)+(q.unit.empty()?"":" "+q.unit);
    return "Unknown";
}
std::string pid_name(RdmDynamicColumn key){char b[12];std::snprintf(b,sizeof b,"%04X",static_cast<unsigned>(key.primary));
    return key.kind==RdmDynamicColumn::Kind::Parameter?"PID "+std::string(b)+" / "+std::to_string(key.subdevice):"Sensor "+std::to_string(key.primary);}
using Detail=std::pair<std::string,std::uint32_t>;
const RdmDeviceRecord* selected_rdm(const RdmSnapshot& snap,const RdmWindowModel& m,const RdmWindowState& st){
    if(st.selected)for(auto i:m.rows)if(snap.records[i].uid==*st.selected)return &snap.records[i];
    return nullptr;
}
std::vector<Detail> rdm_details(const RdmDeviceRecord* d,RdmSection section){
    if(!d)return {};
    std::vector<Detail> rows{{"UID "+rdm_uid_text(d->uid)+" / "+status_text(d->status),status_color(d->status)}};
    if(section!=RdmSection::Sensors){
        for(const auto& p:d->parameters){char pid[12];std::snprintf(pid,sizeof pid,"%04X",static_cast<unsigned>(p.pid));
            rows.emplace_back("PID "+std::string(pid)+" / sub "+std::to_string(p.subdevice)+"   "+device_field_text(p.field),kGray);}
        if(d->parameters.empty())rows.emplace_back("No parameter values supplied by the source",kGray);
    }
    if(section!=RdmSection::Parameters){
        for(const auto& q:d->sensors){std::string value="Sensor "+std::to_string(q.number)+" "+q.name+"   "+(q.present?number(*q.present):"Unknown")+" "+q.unit;
            if(q.lowest)value+="  Low "+number(*q.lowest);
            if(q.highest)value+="  High "+number(*q.highest);
            if(q.recorded)value+="  Recorded "+number(*q.recorded);
            rows.emplace_back(std::move(value),status_color(q.status));}
        if(d->sensors.empty())rows.emplace_back("No sensor values supplied by the source",kGray);
    }
    return rows;
}
Rect inset(Rect r,int n){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
Rect split(Rect r,std::size_t i,std::size_t n){if(!n||i>=n)return {};int a=static_cast<int>(static_cast<std::int64_t>(r.w)*static_cast<std::int64_t>(i)/static_cast<std::int64_t>(n));int b=static_cast<int>(static_cast<std::int64_t>(r.w)*static_cast<std::int64_t>(i+1)/static_cast<std::int64_t>(n));return {r.x+a,r.y,b-a,r.h};}
void caption(Surface& s,Rect r,std::string text,int font,std::uint32_t color,bool center=false){
    if(r.empty()||r.h<font||r.w<4)return;
    while(!text.empty()&&stroke_text_width(text,font)>r.w-4){
        auto n=text.size()-1;while(n&&(static_cast<unsigned char>(text[n])&0xc0)==0x80)--n;
        text.resize(n);
    }
    if(text.empty())return;
    s.stroke_text_line(r.x+(center?std::max(2,(r.w-stroke_text_width(text,font))/2):2),r.y+(r.h-font)/2,text,color,font);
}
void key(Surface& s,Rect r,const std::string& text,int font,bool selected=false,bool enabled=true){if(r.empty())return;s.rounded_rect(r.x,r.y,r.w,r.h,2,selected?0x545500:0x101010);s.rounded_frame(r.x,r.y,r.w,r.h,2,enabled?kGold:0x504420,1);caption(s,r,text,font,!enabled?0x777777:selected?0xffe445:kGray,true);}
std::size_t first(std::size_t i,std::size_t count,std::size_t capacity){return std::min(i,count>capacity?count-capacity:0);}
std::size_t move(std::size_t i,std::size_t count,std::size_t capacity,bool down){const auto a=first(i,count,capacity);return down?first(a+1,count,capacity):a-std::min<std::size_t>(a,1);}
DeviceWindowLayout layout_base(Rect frame,std::size_t buttons,bool detail,bool table){
    DeviceWindowLayout l;l.frame=frame;if(frame.w<40||frame.h<40)return l;
    const int th=std::clamp(frame.w*50/1600,18,std::max(18,std::min(50,frame.h/3)));
    l.font=std::clamp(th/3+2,9,16);l.row_height=l.font+6;
    const int keys=std::min(frame.w*58/100,static_cast<int>(buttons)*th*4);
    l.title={frame.x+1,frame.y+1,frame.w-keys-2,th-1};
    for(std::size_t i=0;i<buttons;++i)l.title_buttons[i]=inset(split({l.title.x+l.title.w,frame.y,keys,th},i,buttons),1);
    l.notice={frame.x+2,frame.y+frame.h-l.row_height,frame.w-4,l.row_height-1};
    l.body={frame.x+2,frame.y+th+2,frame.w-4,std::max(0,l.notice.y-(frame.y+th+2)-1)};
    const int arrow=std::min(28,std::max(12,th/2));
    const int detail_h=detail&&l.body.h>=l.row_height*4?l.body.h*38/100:0;
    const int header_h=table?std::min(th,l.body.h):0;
    l.header={l.body.x,l.body.y,std::max(0,l.body.w-arrow),header_h};
    const int rows_h=std::max(0,l.body.h-header_h-detail_h-(table?arrow:0));
    l.rows={l.body.x,l.body.y+header_h,std::max(0,l.body.w-arrow),rows_h};
    l.up={l.rows.x+l.rows.w,l.rows.y,arrow,std::min(arrow,rows_h/2)};l.down={l.up.x,l.rows.y+rows_h-l.up.h,l.up.w,l.up.h};
    l.row_capacity=static_cast<std::size_t>(rows_h/l.row_height);
    if(table){l.left={l.rows.x,l.rows.y+rows_h,arrow,arrow};l.right={l.rows.x+l.rows.w-arrow,l.left.y,arrow,arrow};}
    if(detail_h){l.details={l.body.x,l.body.y+l.body.h-detail_h,std::max(0,l.body.w-arrow),detail_h};l.detail_capacity=static_cast<std::size_t>(detail_h/l.row_height);
      l.detail_up={l.details.x+l.details.w,l.details.y,arrow,std::min(arrow,detail_h/2)};l.detail_down={l.detail_up.x,l.details.y+l.details.h-l.detail_up.h,arrow,l.detail_up.h};}
    return l;
}
void body_frame(Surface& s,const DeviceWindowLayout& l,std::string title){
    s.clear(kDark);s.frame_rect(0,0,s.width(),s.height(),kGold);
    s.rounded_rect(l.title.x,l.title.y,l.title.w,l.title.h,2,kBlue);s.rounded_frame(l.title.x,l.title.y,l.title.w,l.title.h,2,kGold,1);
    caption(s,inset(l.title,1),std::move(title),l.font+1,0xeeeeee,true);
    if(!l.body.empty())s.fill_rect(l.body.x,l.body.y,l.body.w,l.body.h,0);
}
void arrows(Surface& s,const DeviceWindowLayout& l){key(s,l.up,"^",l.font);key(s,l.down,"v",l.font);key(s,l.left,"<",l.font);key(s,l.right,">",l.font);key(s,l.detail_up,"^",l.font);key(s,l.detail_down,"v",l.font);}
void draw_details(Surface& s,const DeviceWindowLayout& l,const std::vector<Detail>& details,std::size_t from){
    from=first(from,details.size(),l.detail_capacity);
    for(std::size_t i=0;i<l.detail_capacity&&from+i<details.size();++i){auto r=l.detail_at(i);s.fill_rect(r.x,r.y,r.w,r.h,i%2?0x272727:0x1c1c1c);caption(s,r,details[i+from].first,l.font,details[i+from].second);}
}
void present(Surface& target,const Surface& s,Rect frame){for(int y=0;y<frame.h;++y)for(int x=0;x<frame.w;++x)target.put(frame.x+x,frame.y+y,s.at(x,y));}
bool related(NdpPath p,NdpPath child){return (!p.rack||p.rack==child.rack)&&(!p.crate||p.crate==child.crate)&&(!p.module||p.module==child.module)&&(!p.dimmer||p.dimmer==child.dimmer);}
const NdpRecord* find_ndp(const NdpSnapshot& snap,NdpPath p){auto i=std::find_if(snap.records.begin(),snap.records.end(),[&](const auto& r){return r.path==p;});return i==snap.records.end()?nullptr:&*i;}
std::string readout(const NdpRecord& r,NdpReadout kind){
    if(kind==NdpReadout::Status)return status_text(r.status);
    if(kind==NdpReadout::Error)return r.errors.empty()?"No error information":r.errors.front();
    const auto& fields=kind==NdpReadout::Property?r.properties:r.consumption;
    return fields.empty()?"No observed values":device_field_text(fields.front());
}
std::vector<Detail> ndp_details(const NdpSnapshot& snap,const NdpWindowModel& m,const NdpWindowState& st){
    std::vector<Detail> out;
    if(st.settings.view==NdpView::Log){for(auto i:m.logs){const auto& r=snap.log[i];out.emplace_back(std::to_string(r.unix_seconds)+"  "+ndp_path_text(r.path)+"  "+r.message,status_color(r.status));}return out;}
    if(st.settings.view==NdpView::Dimmer){for(auto i:m.details){const auto& r=snap.records[i];out.emplace_back(ndp_path_text(r.path)+"  "+r.name+"  "+readout(r,st.settings.readout),status_color(r.status));for(const auto& f:r.channel_configuration)out.emplace_back("   "+device_field_text(f),kGray);}return out;}
    const auto* r=find_ndp(snap,m.location);if(!r)return out;
    out.emplace_back(ndp_path_text(r->path)+"  "+r->name+"  "+status_text(r->status),status_color(r->status));
    const auto& fields=st.settings.readout==NdpReadout::Consumption?r->consumption:r->properties;
    if(st.settings.readout==NdpReadout::Error){for(const auto& e:r->errors)out.emplace_back(e,status_color(r->status));}
    else for(const auto& f:fields)out.emplace_back(device_field_text(f),kGray);
    if(out.size()==1)out.emplace_back("No additional observed values",kGray);
    return out;
}
} // namespace

bool DeviceSource::has_observation()const{return availability==DeviceAvailability::Live||availability==DeviceAvailability::ImportedSnapshot;}
bool DeviceSource::valid()const{
    if(!enumeration(availability,4)||!safe(provider,128)||!safe(diagnostic,512))return false;
    if(has_observation())return !provider.empty()&&observed_unix_seconds&&*observed_unix_seconds>=0&&*observed_unix_seconds<=253402300799LL;
    return !complete&&!observed_unix_seconds&&(availability!=DeviceAvailability::Disconnected||!provider.empty());
}
bool DeviceField::valid()const{
    if(name.empty()||!safe(name,128)||!safe(unit,32))return false;
    return std::visit([](const auto& v){using T=std::decay_t<decltype(v)>;if constexpr(std::is_same_v<T,double>)return std::isfinite(v);else if constexpr(std::is_same_v<T,std::string>)return safe(v,1024);else if constexpr(std::is_same_v<T,std::vector<std::uint8_t>>)return v.size()<=256;else return true;},value);
}
std::string device_field_text(const DeviceField& field){
    auto s=std::visit([](const auto& v)->std::string{using T=std::decay_t<decltype(v)>;
        if constexpr(std::is_same_v<T,double>)return number(v);
        else if constexpr(std::is_same_v<T,std::string>)return v;
        else if constexpr(std::is_same_v<T,std::vector<std::uint8_t>>){static constexpr char hex[]="0123456789ABCDEF";std::string out;for(auto b:v){out.push_back(hex[b>>4]);out.push_back(hex[b&15]);}return out;}
        else return std::to_string(v);},field.value);
    return field.name+": "+s+(field.unit.empty()?"":" "+field.unit);
}
bool RdmUid::valid()const{return manufacturer>0&&manufacturer!=0xffff&&device!=0xffffffff;}
std::string rdm_uid_text(RdmUid uid){char b[20];std::snprintf(b,sizeof b,"%04X:%08X",unsigned(uid.manufacturer),uid.device);return b;}
bool RdmDeviceRecord::valid()const{
    if(!uid.valid()||!safe(label)||!safe(manufacturer)||!safe(model)||!safe(fixture_type)||!safe(fixture_name)||!enumeration(match,3)||!status_valid(status)||
       (universe&&(*universe<1||*universe>32768))||(address&&(*address<1||*address>512))||(footprint&&*footprint>512)||
       (address&&footprint&&*footprint&&*address+*footprint-1>512)||(fixture&&*fixture<1)||(channel&&*channel<1)||
       parameters.size()>kMaxFields||sensors.size()>256)return false;
    if((match==RdmMatch::Matched&&!fixture&&!channel)||(match!=RdmMatch::Matched&&(fixture||channel)))return false;
    std::set<std::pair<std::uint16_t,std::uint16_t>> pp;
    for(const auto& p:parameters)if(!p.field.valid()||!pp.emplace(p.subdevice,p.pid).second)return false;
    std::set<std::uint8_t> ss;
    for(const auto& s:sensors){auto finite=[](const auto& v){return !v||std::isfinite(*v);};
        if(!safe(s.name,128)||!safe(s.unit,32)||!status_valid(s.status)||!ss.insert(s.number).second||!finite(s.present)||!finite(s.highest)||!finite(s.lowest)||!finite(s.recorded)||(s.lowest&&s.highest&&*s.lowest>*s.highest))return false;}
    return true;
}
unsigned NdpPath::depth()const{return dimmer?4:module?3:crate?2:rack?1:0;}
bool NdpPath::valid()const{return rack<=65535&&crate<=65535&&module<=3&&dimmer<=4&&(!crate||rack)&&(!module||crate)&&(!dimmer||module);}
NdpPath NdpPath::parent()const{auto p=*this;switch(depth()){case 4:p.dimmer=0;break;case 3:p.module=0;break;case 2:p.crate=0;break;case 1:p.rack=0;break;default:break;}return p;}
std::string ndp_path_text(NdpPath p){std::string text=p.rack?std::to_string(p.rack):"Racks";for(auto n:{p.crate,p.module,p.dimmer})if(n)text+=":"+std::to_string(n);return text;}
bool NdpRecord::valid()const{
    if(!path.valid()||!path.depth()||!safe(name)||!status_valid(status)||properties.size()>kMaxFields||consumption.size()>kMaxFields||channel_configuration.size()>kMaxFields||errors.size()>kMaxFields)return false;
    if(path.depth()!=4&&!channel_configuration.empty())return false;
    auto fields=[](const auto& rows){std::set<std::string> seen;for(const auto& f:rows)if(!f.valid()||!seen.insert(f.name).second)return false;return true;};
    return fields(properties)&&fields(consumption)&&fields(channel_configuration)&&std::all_of(errors.begin(),errors.end(),[](const auto& e){return !e.empty()&&safe(e,512);});
}
DeviceSnapshotResult DeviceSnapshotStore::replace_rdm(RdmSnapshot snap){
    if(!snap.source.valid()||snap.records.size()>kMaxDevices||(!snap.source.has_observation()&&!snap.records.empty()))return no("Invalid RDM observation/source");
    std::set<RdmUid> seen;std::size_t total=0;for(const auto& d:snap.records){total+=d.parameters.size()+d.sensors.size();if(total>kMaxItems||!d.valid()||!seen.insert(d.uid).second)return no("Invalid/duplicate RDM responder or bounded observation exceeded");}
    rdm_=std::move(snap);++revision_;return yes("RDM observation updated (read only)");
}
DeviceSnapshotResult DeviceSnapshotStore::replace_ndp(NdpSnapshot snap){
    if(!snap.source.valid()||snap.records.size()>16384||snap.log.size()>kMaxLog||(!snap.source.has_observation()&&(!snap.records.empty()||!snap.log.empty())))return no("Invalid MA NDP observation/source");
    std::set<NdpPath> seen;std::size_t total=0;for(const auto& r:snap.records){total+=r.properties.size()+r.consumption.size()+r.channel_configuration.size()+r.errors.size();if(total>kMaxItems||!r.valid()||!seen.insert(r.path).second)return no("Invalid/duplicate dimMA location or bounded observation exceeded");}
    for(const auto& r:snap.records)if(r.path.depth()>1&&!seen.count(r.path.parent()))return no("dimMA record has no observed parent");
    for(const auto& r:snap.log)if(!r.path.valid()||!r.path.depth()||r.unix_seconds<0||r.unix_seconds>253402300799LL||!status_valid(r.status)||r.message.empty()||!safe(r.message,1024))return no("Invalid dimMA log observation");
    ndp_=std::move(snap);++revision_;return yes("MA NDP observation updated (read only)");
}

bool RdmWindowSettings::valid()const{return enumeration(filter,kRdmFilters.size())&&enumeration(section,kRdmSections.size())&&enumeration(sort,kRdmColumns.size())&&
    (!dynamic_sort||(enumeration(dynamic_sort->kind,2)&&(dynamic_sort->kind==RdmDynamicColumn::Kind::Parameter||(dynamic_sort->primary<=255&&dynamic_sort->subdevice==0))));}
RdmWindowModel rdm_window_model(const RdmSnapshot& snap,const RdmWindowSettings& st,const RdmSelectionContext& ctx){
    RdmWindowModel out;out.notice=source_text(snap.source,"RDM");
    if(!snap.source.has_observation()||!st.valid())return out;
    std::map<RdmDynamicColumn,std::string> columns;
    // Use all observed responders to keep the horizontal schema stable through filtering.
    auto column=[&](RdmDynamicColumn key,std::string name){auto [it,inserted]=columns.try_emplace(key,name.empty()?pid_name(key):name);if(!inserted&&it->second!=name)it->second=pid_name(key);};
    for(std::size_t i=0;i<snap.records.size();++i){const auto& d=snap.records[i];auto m=match(d,st.filter,ctx);if(!m)++out.unknown_matches;else if(*m)out.rows.push_back(i);
        if(st.section!=RdmSection::Sensors)for(const auto& p:d.parameters)column({RdmDynamicColumn::Kind::Parameter,p.pid,p.subdevice},p.field.name);
        if(st.section!=RdmSection::Parameters)for(const auto& q:d.sensors)column({RdmDynamicColumn::Kind::Sensor,q.number,0},q.name);}
    for(auto& c:columns)out.dynamic_columns.push_back(c);
    const bool dyn=st.dynamic_sort&&columns.count(*st.dynamic_sort);
    std::stable_sort(out.rows.begin(),out.rows.end(),[&](auto x,auto y){const auto& a=snap.records[x];const auto& b=snap.records[y];const int n=dyn?compare_known(dynamic_value(a,*st.dynamic_sort),dynamic_value(b,*st.dynamic_sort),st.ascending):rdm_compare(a,b,st.sort,st.ascending);return n<0||(n==0&&a.uid<b.uid);});
    if(out.rows.empty())out.notice+=snap.source.complete&&out.unknown_matches==0?" / no matching observed responders":" / no proven matching responders";
    if(out.unknown_matches)out.notice+=" / omitted "+std::to_string(out.unknown_matches)+" unknown filter match(es)";
    return out;
}
Rect DeviceWindowLayout::row_at(std::size_t i)const{if(!cards.empty())return i<cards.size()?cards[i]:Rect{};return i<row_capacity?Rect{rows.x,rows.y+static_cast<int>(i)*row_height,rows.w,row_height}:Rect{};}
Rect DeviceWindowLayout::detail_at(std::size_t i)const{return i<detail_capacity?Rect{details.x,details.y+static_cast<int>(i)*row_height,details.w,row_height}:Rect{};}
DeviceWindowLayout rdm_window_layout(Rect frame,const RdmWindowState& st,std::size_t column_count){
    auto l=layout_base(frame,2,st.selected.has_value(),true);if(l.body.empty())return l;
    const int th=l.title.h+1;const int tw=frame.w*76/100;
    l.title={frame.x+1,frame.y+1,tw-2,th-1};
    for(std::size_t i=0;i<2;++i)l.title_buttons[i]=inset(split({frame.x+tw,frame.y,frame.w-tw,th},i,2),1);
    l.column_capacity=std::min<std::size_t>(std::max<std::size_t>(1,column_count),static_cast<std::size_t>(std::max(1,l.header.w/std::max(56,l.font*5))));
    for(std::size_t i=0;i<l.column_capacity;++i)l.headers.push_back(split(l.header,i,l.column_capacity));
    if(st.menu==0||st.menu==1){const std::size_t count=st.menu==0?kRdmFilters.size():kRdmSections.size();const int w=std::min(l.body.w,std::max(150,l.title_buttons[0].w+l.title_buttons[1].w));
      const int h=std::min(l.body.h,static_cast<int>(count)*l.row_height);l.menu={l.body.x+l.body.w-w,l.body.y,w,h};
      for(std::size_t i=0;i<count;++i){const int y=static_cast<int>(i)*h/static_cast<int>(count),end=static_cast<int>(i+1)*h/static_cast<int>(count);l.menu_rows.push_back({l.menu.x,l.menu.y+y,l.menu.w,end-y});}}
    return l;
}
void render_rdm_window(Surface& target,const Theme&,Rect frame,const DeviceSnapshotStore& store,const RdmWindowState& st,const RdmSelectionContext& ctx){
    if(frame.empty()||frame.w>8192||frame.h>8192)return;
    Surface s(frame.w,frame.h);const auto& snap=store.rdm();const auto m=rdm_window_model(snap,st.settings,ctx);
    const auto columns=kRdmColumns.size()+m.dynamic_columns.size();auto l=rdm_window_layout({0,0,frame.w,frame.h},st,columns);
    body_frame(s,l,"RDM");
    if(st.settings.valid()){
      key(s,l.title_buttons[0],kRdmFilters[static_cast<std::size_t>(st.settings.filter)],l.font,st.menu==0);
      key(s,l.title_buttons[1],kRdmSections[static_cast<std::size_t>(st.settings.section)],l.font,st.menu==1);
      const auto fromcol=first(st.first_column,columns,l.column_capacity),fromrow=first(st.first_row,m.rows.size(),l.row_capacity);
      for(std::size_t col=0;col<l.headers.size();++col){const auto index=fromcol+col;const bool fixed=index<kRdmColumns.size();
        key(s,l.headers[col],fixed?kRdmColumns[index]:m.dynamic_columns[index-kRdmColumns.size()].second,l.font,
            fixed?!st.settings.dynamic_sort&&index==static_cast<std::size_t>(st.settings.sort):st.settings.dynamic_sort&&*st.settings.dynamic_sort==m.dynamic_columns[index-kRdmColumns.size()].first);}
      for(std::size_t i=0;i<l.row_capacity&&fromrow+i<m.rows.size();++i){const auto& d=snap.records[m.rows[i+fromrow]];const auto r=l.row_at(i);const bool selected=st.selected&&*st.selected==d.uid;
        s.fill_rect(r.x,r.y,r.w,r.h,selected?0x514b23:i%2?0x242424:0x191919);
        for(std::size_t c=0;c<l.column_capacity;++c){const auto col=fromcol+c;const bool fixed=col<kRdmColumns.size();auto cell=split(r,c,l.column_capacity);s.frame_rect(cell.x,cell.y,cell.w,cell.h,0x383838);
          caption(s,cell,fixed?rdm_cell(d,static_cast<RdmColumn>(col)):dynamic_cell(d,m.dynamic_columns[col-kRdmColumns.size()].first),l.font,fixed&&static_cast<RdmColumn>(col)==RdmColumn::Status?status_color(d.status):kGray);}}
      draw_details(s,l,rdm_details(selected_rdm(snap,m,st),st.settings.section),st.first_detail);
    }
    if(!snap.source.has_observation()||m.rows.empty())caption(s,l.rows,m.notice,l.font,kWarn,true);
    caption(s,l.notice,m.notice,l.font,snap.source.has_observation()?kGray:kWarn);arrows(s,l);
    if(st.settings.valid()&&st.menu>=0&&st.menu<2)for(std::size_t i=0;i<l.menu_rows.size();++i)key(s,l.menu_rows[i],st.menu==0?kRdmFilters[i]:kRdmSections[i],l.font);
    present(target,s,frame);
}
DeviceWindowAction rdm_window_click(const DeviceSnapshotStore& store,RdmWindowState& st,const RdmSelectionContext& ctx,Rect frame,int x,int y,int button,PendingVerb pending){
    if(!frame.contains(x,y))return {};
    if(pending!=PendingVerb{})return {true,false,"RDM device writes/discovery unavailable; no command sent"};
    if(!st.settings.valid())return {true,false,"Invalid RDM display settings"};
    const auto& snap=store.rdm();const auto m=rdm_window_model(snap,st.settings,ctx);const auto columns=kRdmColumns.size()+m.dynamic_columns.size();auto l=rdm_window_layout(frame,st,columns);
    if(button==1&&st.menu>=0){for(std::size_t i=0;i<l.menu_rows.size();++i)if(l.menu_rows[i].contains(x,y)){
        if(st.menu==0)st.settings.filter=static_cast<RdmFilter>(i);else {st.settings.section=static_cast<RdmSection>(i);st.settings.dynamic_sort.reset();st.first_column=0;}st.menu=-1;st.first_row=st.first_detail=0;return {true,true,"RDM display filter changed"};}st.menu=-1;return {true,true,{}};}
    if(button==1)for(int i=0;i<2;++i)if(l.title_buttons[static_cast<std::size_t>(i)].contains(x,y)){st.menu=i;return {true,true,{}};}
    if((button==1||button==3))for(std::size_t i=0;i<l.headers.size();++i)if(l.headers[i].contains(x,y)){const auto index=first(st.first_column,columns,l.column_capacity)+i;
      if(index<kRdmColumns.size()){const auto col=static_cast<RdmColumn>(index);st.settings.ascending=!st.settings.dynamic_sort&&st.settings.sort==col?!st.settings.ascending:true;st.settings.sort=col;st.settings.dynamic_sort.reset();}
      else {const auto col=m.dynamic_columns[index-kRdmColumns.size()].first;st.settings.ascending=st.settings.dynamic_sort==col?!st.settings.ascending:true;st.settings.dynamic_sort=col;}
      st.first_row=0;return {true,true,"RDM column sort changed"};}
    if(button==1&&(l.left.contains(x,y)||l.right.contains(x,y))){st.first_column=move(st.first_column,columns,l.column_capacity,l.right.contains(x,y));return {true,true,{}};}
    if((button==1&&(l.up.contains(x,y)||l.down.contains(x,y)))||((button==4||button==5)&&l.rows.contains(x,y))){st.first_row=move(st.first_row,m.rows.size(),l.row_capacity,button==5||l.down.contains(x,y));return {true,true,{}};}
    if((button==1&&(l.detail_up.contains(x,y)||l.detail_down.contains(x,y)))||((button==4||button==5)&&l.details.contains(x,y))){st.first_detail=move(st.first_detail,rdm_details(selected_rdm(snap,m,st),st.settings.section).size(),l.detail_capacity,button==5||l.detail_down.contains(x,y));return {true,true,{}};}
    if((button==1||button==3)&&l.rows.contains(x,y)){
        if(button==3)return {true,false,"RDM parameter editing unavailable; read-only observation"};
        const auto visual=static_cast<std::size_t>((y-l.rows.y)/l.row_height);
        const auto i=first(st.first_row,m.rows.size(),l.row_capacity)+visual;
        if(visual<l.row_capacity&&i<m.rows.size()){st.selected=snap.records[m.rows[i]].uid;st.first_detail=0;return {true,true,"Inspecting RDM UID "+rdm_uid_text(*st.selected)};}
        return {true,false,m.notice};
    }
    if(button==3&&l.details.contains(x,y))return {true,false,"RDM parameter editing unavailable; read-only observation"};
    if(l.title.contains(x,y))return {};
    return {true,true,{}};
}

bool NdpWindowSettings::valid()const{return enumeration(view,kNdpViews.size())&&enumeration(readout,kNdpReadouts.size());}
NdpWindowModel ndp_window_model(const NdpSnapshot& snap,const NdpWindowState& st){
    NdpWindowModel out;out.notice=source_text(snap.source,"MA NDP / dimMA");if(!snap.source.has_observation()||!st.settings.valid())return out;
    out.location=st.location.valid()?st.location:NdpPath{};
    while(out.location.depth()&&!find_ndp(snap,out.location))out.location=out.location.parent();
    for(std::size_t i=0;i<snap.records.size();++i){const auto p=snap.records[i].path;if(p.parent()==out.location)out.children.push_back(i);if(p.depth()==4&&related(out.location,p))out.details.push_back(i);}
    auto by_path=[&](auto a,auto b){return snap.records[a].path<snap.records[b].path;};std::sort(out.children.begin(),out.children.end(),by_path);std::sort(out.details.begin(),out.details.end(),by_path);
    for(std::size_t i=0;i<snap.log.size();++i)if(related(out.location,snap.log[i].path))out.logs.push_back(i);
    std::stable_sort(out.logs.begin(),out.logs.end(),[&](auto a,auto b){return snap.log[a].unix_seconds<snap.log[b].unix_seconds;});
    if(out.children.empty()&&out.location.depth()<4)out.notice+=snap.source.complete?" / no observed child locations":" / child inventory unavailable";
    return out;
}
DeviceWindowLayout ndp_window_layout(Rect frame,const NdpWindowState& st){
    auto l=layout_base(frame,4,st.settings.view!=NdpView::Normal||st.location.depth()==4,false);if(l.body.empty())return l;
    const int th=l.title.h+1;const int tw=frame.w*57/100;
    l.title={frame.x+1,frame.y+1,tw-2,th-1};
    const std::array<int,5> edges{57,67,77,92,100};
    for(std::size_t i=0;i<4;++i){const int a=frame.w*edges[i]/100,b=frame.w*edges[i+1]/100;l.title_buttons[i]=inset({frame.x+a,frame.y,b-a,th},1);}
    const int cell=std::max(40,th*10/3),cols=std::max(1,l.rows.w/cell),rows=std::max(0,l.rows.h/cell);
    if(st.settings.view==NdpView::Normal&&rows>0){l.row_capacity=static_cast<std::size_t>(cols*rows);
        for(int i=0;i<cols*rows;++i)l.cards.push_back(inset({l.rows.x+(i%cols)*cell,l.rows.y+(i/cols)*cell,cell,cell},2));}
    return l;
}
void render_ndp_window(Surface& target,const Theme&,Rect frame,const DeviceSnapshotStore& store,const NdpWindowState& st){
    if(frame.empty()||frame.w>8192||frame.h>8192)return;
    Surface s(frame.w,frame.h);auto l=ndp_window_layout({0,0,frame.w,frame.h},st);const auto& snap=store.ndp();const auto m=ndp_window_model(snap,st);
    body_frame(s,l,m.location.depth()?"MA Dimmer Network / "+ndp_path_text(m.location):"MA Dimmer Network");
    if(st.settings.valid()){
      key(s,l.title_buttons[0],kNdpViews[static_cast<std::size_t>(st.settings.view)],l.font);
      key(s,l.title_buttons[1],"Confirm Errors",l.font,false,false);
      key(s,l.title_buttons[2],kNdpReadouts[static_cast<std::size_t>(st.settings.readout)],l.font);key(s,l.title_buttons[3],"Up",l.font);
      const auto from=first(st.first_row,m.children.size(),l.row_capacity);
      for(std::size_t i=0;i<l.row_capacity&&from+i<m.children.size();++i){const auto& d=snap.records[m.children[i+from]];const auto r=l.row_at(i);s.fill_rect(r.x,r.y,r.w,r.h,i%2?0x242424:0x191919);s.frame_rect(r.x,r.y,r.w,r.h,kGold);
          if(!l.cards.empty()){const int head=std::min(r.h/3,l.row_height);caption(s,{r.x,r.y,r.w,head},ndp_path_text(d.path)+" "+d.name,l.font,kGray,true);
              const auto content=inset({r.x,r.y+head,r.w,r.h-head},2);s.fill_rect(content.x,content.y,content.w,content.h,d.status==DeviceStatus::Normal?0x006600:d.status==DeviceStatus::Alert?0x6a1919:d.status==DeviceStatus::Warning?0x534600:0x202020);s.frame_rect(content.x,content.y,content.w,content.h,status_color(d.status));caption(s,content,readout(d,st.settings.readout),l.font,status_color(d.status),true);}
          else caption(s,r,ndp_path_text(d.path)+"  "+d.name+"   "+readout(d,st.settings.readout),l.font,status_color(d.status));}
      draw_details(s,l,ndp_details(snap,m,st),st.first_detail);
    }
    if(!snap.source.has_observation()||(!m.location.depth()&&m.children.empty()))caption(s,l.rows,m.notice,l.font,kWarn,true);
    caption(s,l.notice,m.notice,l.font,snap.source.has_observation()?kGray:kWarn);arrows(s,l);present(target,s,frame);
}
DeviceWindowAction ndp_window_click(const DeviceSnapshotStore& store,NdpWindowState& st,Rect frame,int x,int y,int button,PendingVerb pending){
    if(!frame.contains(x,y))return {};
    if(pending!=PendingVerb{})return {true,false,"MA NDP remote configuration unavailable; no command sent"};
    if(!st.settings.valid())return {true,false,"Invalid MA NDP display settings"};
    const auto l=ndp_window_layout(frame,st);const auto& snap=store.ndp();const auto m=ndp_window_model(snap,st);st.location=m.location;
    if(button==1){
       if(l.title_buttons[0].contains(x,y)){st.settings.view=static_cast<NdpView>((static_cast<int>(st.settings.view)+1)%3);st.first_detail=0;return {true,true,"MA Dimmer Network view changed"};}
       if(l.title_buttons[2].contains(x,y)){st.settings.readout=static_cast<NdpReadout>((static_cast<int>(st.settings.readout)+1)%4);st.first_detail=0;return {true,true,"MA Dimmer Network readout changed"};}
       if(l.title_buttons[1].contains(x,y))return {true,false,"Confirm Errors requires supported MA NDP connection; no command sent"};
       if(l.title_buttons[3].contains(x,y)){st.location=st.location.parent();st.first_row=st.first_detail=0;return {true,true,"MA Dimmer Network parent location"};}
    }
    if((button==1&&(l.up.contains(x,y)||l.down.contains(x,y)))||((button==4||button==5)&&l.rows.contains(x,y))){st.first_row=move(st.first_row,m.children.size(),l.row_capacity,button==5||l.down.contains(x,y));return {true,true,{}};}
    if((button==1&&(l.detail_up.contains(x,y)||l.detail_down.contains(x,y)))||((button==4||button==5)&&l.details.contains(x,y))){st.first_detail=move(st.first_detail,ndp_details(snap,m,st).size(),l.detail_capacity,button==5||l.detail_down.contains(x,y));return {true,true,{}};}
    if((button==1||button==3)&&l.rows.contains(x,y)){
       if(button==3)return {true,false,"MA NDP editing unavailable; read-only observation"};
       auto visual=static_cast<std::size_t>((y-l.rows.y)/l.row_height);
       if(!l.cards.empty()){visual=l.row_capacity;for(std::size_t j=0;j<l.cards.size();++j)if(l.cards[j].contains(x,y)){visual=j;break;}}
       const auto i=first(st.first_row,m.children.size(),l.row_capacity)+visual;
       if(visual<l.row_capacity&&i<m.children.size()){st.location=snap.records[m.children[i]].path;st.first_row=st.first_detail=0;return {true,true,"Inspecting dimMA location "+ndp_path_text(st.location)};}
       return {true,false,m.notice};
    }
    if(button==3&&l.details.contains(x,y))return {true,false,"MA NDP editing unavailable; read-only observation"};
    if(l.title.contains(x,y))return {};
    return {true,true,{}};
}
} // namespace gma2port

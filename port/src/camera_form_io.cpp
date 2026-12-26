#include "gma2port/camera_form_io.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <utility>
namespace gma2port {
namespace {
constexpr std::size_t max_records=262144,max_line=8192;
std::istringstream reader(std::string_view line){
    std::istringstream in{std::string(line)};in.imbue(std::locale::classic());return in;
}
bool finished(std::istringstream& in){in>>std::ws;return in.eof()&&!in.bad();}
bool quote(std::istringstream& in,std::string& value){
    in>>std::ws;if(in.peek()!='"')return false;
    return bool(in>>std::quoted(value));
}
bool bit(int n){return n==0||n==1;}
bool slot(int n,int max){return n>0&&n<=max;}
PoolRecordStatus reject(std::string& error,const char* why){error=why;return PoolRecordStatus::Rejected;}
bool fail(std::string& error,const char* why){error=why;return false;}
std::ostringstream writer(){
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(std::numeric_limits<float>::max_digits10);return o;
}
bool send(std::ostream& out,const std::ostringstream& lines,std::string& error){
    if(!lines.good())return fail(error,"Cannot format camera/form records");
    out<<lines.str();if(!out)return fail(error,"Cannot write camera/form records");error.clear();return true;
}
bool finite_segment(const gma2::EffectCurveSegment& s){
    if(!std::isfinite(s.start)||s.start<0||s.start>=1)return false;
    return std::all_of(s.coefficients.begin(),s.coefficients.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1000000.f;});
}
bool segment(std::istringstream& in,gma2::EffectCurveSegment& s){
    return bool(in>>s.start>>s.coefficients[0]>>s.coefficients[1]>>s.coefficients[2]>>s.coefficients[3])&&finite_segment(s);
}
void emit_segment(std::ostringstream& out,const gma2::EffectCurveSegment& s){
    out<<' '<<s.start;for(float c:s.coefficients)out<<' '<<c;
}
}
PoolRecordStatus CameraPoolRecords::read(std::string_view line,std::string& error){
    auto in=reader(line);std::string tag;if(!(in>>tag))return PoolRecordStatus::NotMine;
    if(tag!="camera-pool"&&tag!="camera-object")return PoolRecordStatus::NotMine;
    if(line.size()>max_line)return reject(error,"Camera record too long");
    if(tag=="camera-pool"){
        int n=0,c=0;
        if(seen||!(in>>n>>c)||!finished(in)||n<0||n>CameraStore::kMaxSlots||!bit(c))return reject(error,"Invalid camera pool header");
        seen=true;selected=n;complete=c!=0;return PoolRecordStatus::Accepted;
    }
    CameraObject o;int origin=0,has_type=0,step=0,has_pose=0;std::uint64_t type=0;
    if(!seen||!(in>>o.number>>origin>>has_type>>type>>step>>has_pose)||!slot(o.number,CameraStore::kMaxSlots)||objects.count(o.number)||
       origin<0||origin>static_cast<int>(CameraOrigin::PortFactoryUnavailable)||!bit(has_type)||!bit(has_pose)||
       type>std::numeric_limits<std::uint32_t>::max()||(!has_type&&type!=0)||step<-1||step>1||
       !quote(in,o.name)||!quote(in,o.diagnostic))return reject(error,"Invalid camera object fields");
    o.origin=static_cast<CameraOrigin>(origin);if(has_type)o.native_type=static_cast<std::uint32_t>(type);
    o.step_through=step<0?std::optional<bool>{}:std::optional<bool>{step!=0};
    if(has_pose){
        StageCamera camera;int wire=0;
        if(!(in>>camera.target.x>>camera.target.y>>camera.target.z>>camera.yaw>>camera.pitch>>camera.distance>>camera.roll>>camera.fov_radians>>wire)||!bit(wire))
            return reject(error,"Invalid camera pose fields");
        camera.wireframe=wire!=0;o.pose=camera;
    }
    if(!finished(in)||!o.valid())return reject(error,"Invalid camera object or pose");
    objects.emplace(o.number,std::move(o));return PoolRecordStatus::Accepted;
}
bool CameraPoolRecords::finish(std::string& error)const{
    if(!seen){if(!objects.empty())return fail(error,"Camera objects without pool header");error.clear();return true;}
    CameraStore checked;auto r=checked.replace(objects,selected,complete);
    if(!r.ok){error=r.message;return false;}error.clear();return true;
}
bool write_camera_pool_records(std::ostream& stream,const std::map<int,CameraObject>& objects,int selected,bool complete,std::string& error){
    CameraStore checked;auto r=checked.replace(objects,selected,complete);
    if(!r.ok){error=r.message;return false;}
    auto out=writer();out<<"camera-pool "<<selected<<' '<<int(complete)<<'\n';
    for(const auto& [n,o]:objects){
        out<<"camera-object "<<n<<' '<<static_cast<int>(o.origin)<<' '<<int(o.native_type.has_value())<<' '<<o.native_type.value_or(0)<<' '
           <<(o.step_through?(int(*o.step_through)):-1)<<' '<<int(o.pose.has_value())<<' '<<std::quoted(o.name)<<' '<<std::quoted(o.diagnostic);
        if(o.pose){
            const auto& c=*o.pose;out<<' '<<c.target.x<<' '<<c.target.y<<' '<<c.target.z<<' '<<c.yaw<<' '<<c.pitch<<' '<<c.distance<<' '<<c.roll<<' '<<c.fov_radians<<' '<<int(c.wireframe);
        }
        out<<'\n';
    }
    return send(stream,out,error);
}

PoolRecordStatus CameraProfilesRecords::read(std::string_view line,std::string& error){
    auto in=reader(line);std::string tag;if(!(in>>tag))return PoolRecordStatus::NotMine;
    const bool nested=tag=="camera-pool"||tag=="camera-object";
    const bool section=tag=="camera-profiles"||tag=="camera-profile"||tag=="camera-profile-end";
    if(!nested&&!section)return current_?reject(error,"Unexpected Camera profile record"):PoolRecordStatus::NotMine;
    if(line.size()>max_line)return reject(error,"Camera profile record too long");
    if(tag=="camera-profiles"){
        if(seen||current_||!(in>>data.active>>expected_)||!finished(in)||data.active>1024||expected_>1024||(!expected_&&data.active))
            return reject(error,"Invalid camera profiles header");
        seen=true;return PoolRecordStatus::Accepted;
    }
    if(!seen)return reject(error,"Camera profile without header");
    if(tag=="camera-profile"){
        unsigned n=0;if(current_||!(in>>n)||!finished(in)||n<1||n>1024||data.profiles.size()>=expected_||data.profiles.count(n))
            return reject(error,"Invalid camera profile slot");
        current_=n;camera_=CameraPoolRecords{};return PoolRecordStatus::Accepted;
    }
    if(tag=="camera-profile-end"){
        if(!current_||!finished(in)||!camera_.seen||!camera_.finish(error)||camera_.objects.size()>max_records-total_)
            return reject(error,"Incomplete Camera profile");
        total_+=camera_.objects.size();
        data.profiles.emplace(current_,SavedCameraPool{std::move(camera_.objects),camera_.selected,camera_.complete});
        current_=0;camera_=CameraPoolRecords{};return PoolRecordStatus::Accepted;
    }
    if(!current_)return reject(error,"Camera record outside profile");
    return camera_.read(line,error);
}
bool CameraProfilesRecords::finish(std::string& error)const{
    if(current_||data.profiles.size()!=expected_||(!data.profiles.empty()&&!data.profiles.count(data.active))||
       (data.profiles.empty()&&data.active))return fail(error,"Incomplete or invalid Camera profiles");
    error.clear();return true;
}
bool write_camera_profiles_records(std::ostream& stream,const SavedCameraProfiles& saved,std::string& error){
    if(saved.active>1024||saved.profiles.size()>1024||(!saved.profiles.empty()&&!saved.profiles.count(saved.active))||
       (saved.profiles.empty()&&saved.active))return fail(error,"Invalid Camera profile selection");
    auto out=writer();out<<"camera-profiles "<<saved.active<<' '<<saved.profiles.size()<<'\n';std::size_t total=0;
    for(const auto& [n,p]:saved.profiles){
        if(!n||n>1024||p.objects.size()>max_records-total)return fail(error,"Invalid Camera profile pool size");
        total+=p.objects.size();out<<"camera-profile "<<n<<'\n';
        if(!write_camera_pool_records(out,p.objects,p.selected,p.complete,error))return false;
        out<<"camera-profile-end\n";
    }
    return send(stream,out,error);
}

PoolRecordStatus FormPoolRecords::read(std::string_view line,std::string& error){
    auto in=reader(line);std::string tag;if(!(in>>tag))return PoolRecordStatus::NotMine;
    if(tag!="forms-pool"&&tag!="form-object"&&tag!="form-segment"&&tag!="form-point"&&tag!="form-native-graph"&&tag!="form-native-point")return PoolRecordStatus::NotMine;
    if(line.size()>max_line)return reject(error,"Form record too long");
    if(tag=="forms-pool"){
        int n=0,c=0;if(seen||!(in>>n>>c)||!finished(in)||n<0||n>FormStore::kMaxSlots||!bit(c))return reject(error,"Invalid Forms pool header");
        seen=true;selected=n;complete=c!=0;return PoolRecordStatus::Accepted;
    }
    if(!seen)return reject(error,"Form record before pool header");
    if(tag=="form-object"){
        FormObject o;int origin=0,mode=0;Counts count;
        if(!(in>>o.number>>origin>>mode>>count.segments>>count.points>>count.graphs)||!slot(o.number,FormStore::kMaxSlots)||
           objects.count(o.number)||origin<0||origin>static_cast<int>(FormOrigin::PortFactoryUnavailable)||mode<0||mode>static_cast<int>(FormPointMode::Step)||
           count.segments>FormStore::kMaxSegments||count.points>FormStore::kMaxPoints||count.graphs>64||
           count.segments>max_records-total_segments_||count.points>max_records-total_points_||
           !quote(in,o.name)||!quote(in,o.engine_alias)||!quote(in,o.diagnostic)||!finished(in))
            return reject(error,"Invalid Form object record");
        o.origin=static_cast<FormOrigin>(origin);o.point_mode=static_cast<FormPointMode>(mode);
        total_segments_+=count.segments;total_points_+=count.points;
        expected_.emplace(o.number,count);objects.emplace(o.number,std::move(o));return PoolRecordStatus::Accepted;
    }
    int number=0;std::size_t index=0;
    if(!(in>>number>>index)||!objects.count(number))return reject(error,"Form child without an object");
    auto& o=objects.at(number);auto& expected=expected_.at(number);
    if(tag=="form-segment"){
        gma2::EffectCurveSegment s;
        if(index!=o.curve.size()||o.curve.size()>=expected.segments||!segment(in,s)||!finished(in))return reject(error,"Invalid Form segment record");
        o.curve.push_back(s);return PoolRecordStatus::Accepted;
    }
    if(tag=="form-point"){
        FormPoint p;
        if(index!=o.points.size()||o.points.size()>=expected.points||!(in>>p.phase>>p.value)||!finished(in)||!std::isfinite(p.phase)||!std::isfinite(p.value)||p.phase<0||p.phase>1||p.value<0||p.value>1)
            return reject(error,"Invalid Form point record");
        o.points.push_back(p);return PoolRecordStatus::Accepted;
    }
    if(tag=="form-native-graph"){
        NativeFormGraph g;std::size_t n=0;
        if(index!=o.native_graphs.size()||index>=expected.graphs||!(in>>n)||n>1024||n>max_records-total_native_points_||!quote(in,g.name)||!finished(in))
            return reject(error,"Invalid native Form graph record");
        total_native_points_+=n;expected.native_points.push_back(n);o.native_graphs.push_back(std::move(g));return PoolRecordStatus::Accepted;
    }
    std::size_t p_index=0;NativeFormPoint p;std::uint64_t flag=0;
    if(index>=o.native_graphs.size()||!(in>>p_index>>p.x>>p.y>>flag)||!finished(in)||flag>std::numeric_limits<std::uint32_t>::max()||
       !std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0||p.x>1||p.y<0||p.y>1)
        return reject(error,"Invalid native Form point record");
    auto& points=o.native_graphs[index].points;
    if(p_index!=points.size()||points.size()>=expected.native_points[index])return reject(error,"Native Form point index/count mismatch");
    p.opaque_flag=static_cast<std::uint32_t>(flag);points.push_back(p);return PoolRecordStatus::Accepted;
}
bool FormPoolRecords::finish(std::string& error)const{
    if(!seen){if(!objects.empty())return fail(error,"Forms without pool header");error.clear();return true;}
    if(expected_.size()!=objects.size())return fail(error,"Invalid Form object framing");
    for(const auto& [n,o]:objects){
        auto it=expected_.find(n);if(it==expected_.end())return fail(error,"Form count missing");
        const auto& c=it->second;
        if(o.curve.size()!=c.segments||o.points.size()!=c.points||o.native_graphs.size()!=c.graphs||c.native_points.size()!=c.graphs)
            return fail(error,"Incomplete Form segment/graph records");
        for(std::size_t i=0;i<o.native_graphs.size();++i)if(o.native_graphs[i].points.size()!=c.native_points[i])return fail(error,"Incomplete native Form point records");
    }
    FormStore checked;auto r=checked.replace(objects,selected,complete);
    if(!r.ok){error=r.message;return false;}error.clear();return true;
}
bool write_form_pool_records(std::ostream& stream,const std::map<int,FormObject>& objects,int selected,bool complete,std::string& error){
    FormStore checked;auto r=checked.replace(objects,selected,complete);
    if(!r.ok){error=r.message;return false;}
    auto out=writer();out<<"forms-pool "<<selected<<' '<<int(complete)<<'\n';
    for(const auto& [n,o]:objects){
        out<<"form-object "<<n<<' '<<static_cast<int>(o.origin)<<' '<<static_cast<int>(o.point_mode)<<' '<<o.curve.size()<<' '<<o.points.size()<<' '<<o.native_graphs.size()
           <<' '<<std::quoted(o.name)<<' '<<std::quoted(o.engine_alias)<<' '<<std::quoted(o.diagnostic)<<'\n';
        for(std::size_t i=0;i<o.curve.size();++i){out<<"form-segment "<<n<<' '<<i;emit_segment(out,o.curve[i]);out<<'\n';}
        for(std::size_t i=0;i<o.points.size();++i)out<<"form-point "<<n<<' '<<i<<' '<<o.points[i].phase<<' '<<o.points[i].value<<'\n';
        for(std::size_t j=0;j<o.native_graphs.size();++j){
            const auto& g=o.native_graphs[j];out<<"form-native-graph "<<n<<' '<<j<<' '<<g.points.size()<<' '<<std::quoted(g.name)<<'\n';
            for(std::size_t i=0;i<g.points.size();++i){const auto& p=g.points[i];out<<"form-native-point "<<n<<' '<<j<<' '<<i<<' '<<p.x<<' '<<p.y<<' '<<p.opaque_flag<<'\n';}
        }
    }
    return send(stream,out,error);
}

bool StoredEffectCurve::operator==(const StoredEffectCurve& o)const{
    return source_form==o.source_form&&curve.size()==o.curve.size()&&std::equal(curve.begin(),curve.end(),o.curve.begin(),[](const auto& a,const auto& b){return a.start==b.start&&a.coefficients==b.coefficients;});
}
PoolRecordStatus EffectCurveRecords::read(std::string_view line,std::string& error){
    auto in=reader(line);std::string tag;if(!(in>>tag))return PoolRecordStatus::NotMine;
    if(tag!="effect-curve"&&tag!="effect-segment")return PoolRecordStatus::NotMine;
    if(line.size()>max_line)return reject(error,"Effect curve record too long");
    int n=0;if(!(in>>n)||n<=0)return reject(error,"Invalid Effect curve owner");
    if(tag=="effect-curve"){
        StoredEffectCurve c;std::size_t count=0;
        if(objects.count(n)||!(in>>c.source_form>>count)||!finished(in)||c.source_form<0||c.source_form>FormStore::kMaxSlots||
           count==0||count>FormStore::kMaxSegments||count>max_records-total_)
            return reject(error,"Invalid Effect curve header");
        total_+=count;expected_.emplace(n,count);objects.emplace(n,std::move(c));return PoolRecordStatus::Accepted;
    }
    std::size_t i=0;gma2::EffectCurveSegment s;
    if(!objects.count(n)||!(in>>i)||i!=objects.at(n).curve.size()||i>=expected_.at(n)||!segment(in,s)||!finished(in))
        return reject(error,"Invalid Effect segment record");
    objects.at(n).curve.push_back(s);return PoolRecordStatus::Accepted;
}
bool EffectCurveRecords::finish(std::string& error)const{
    if(expected_.size()!=objects.size())return fail(error,"Effect curve count mismatch");
    for(const auto& [n,o]:objects){
        auto it=expected_.find(n);
        if(n<=0||o.source_form<0||o.source_form>FormStore::kMaxSlots||it==expected_.end()||it->second!=o.curve.size()||!valid_form_curve(o.curve))
            return fail(error,"Incomplete or invalid Effect curve");
    }
    error.clear();return true;
}
bool write_effect_curve_records(std::ostream& stream,const std::map<int,StoredEffectCurve>& objects,std::string& error){
    auto out=writer();std::size_t total=0;
    for(const auto& [n,o]:objects){
        if(n<=0||o.source_form<0||o.source_form>FormStore::kMaxSlots||!valid_form_curve(o.curve)||o.curve.size()>max_records-total)
            return fail(error,"Invalid stored Effect curve");
        total+=o.curve.size();out<<"effect-curve "<<n<<' '<<o.source_form<<' '<<o.curve.size()<<'\n';
        for(std::size_t i=0;i<o.curve.size();++i){out<<"effect-segment "<<n<<' '<<i;emit_segment(out,o.curve[i]);out<<'\n';}
    }
    return send(stream,out,error);
}

} // namespace gma2port

#include "gma2port/camera_pool.hpp"
#include "gma2/record.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace gma2port {
namespace {
bool slot(int n){return n>0&&n<=CameraStore::kMaxSlots;}
bool safe_text(const std::string& value,std::size_t max=1024){
    return value.size()<=max&&std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32&&c!=127;});
}
CameraResult yes(std::string text={}){return {true,std::move(text)};}
CameraResult no(std::string text){return {false,std::move(text)};}
CameraPoolAction reply(CameraResult r,bool keep=false){return {true,r.ok,keep,std::move(r.message)};}
bool local(const CameraObject& o){return o.origin==CameraOrigin::Local;}
constexpr std::array<const char*,12> factory_names{{"Front","Front/Left","Left","Back/Left","Back","Back/Right","Right","Front/Right","Top","Front View (2D)","Side View (2D)","Top View (2D)"}};
std::string factory_caption(unsigned type){return std::string(factory_names.at(type))+" "+std::to_string(type+1);}
std::string label(const CameraObject& o){
    if(!o.name.empty())return o.name;
    if(o.native_type&&*o.native_type<factory_names.size())return factory_caption(*o.native_type);
    return "Camera "+std::to_string(o.number);
}
void text(Surface& s,Rect r,std::string value,std::uint32_t color){
    if(r.h<8||r.w<6)return;
    while(!value.empty()&&Surface::text_width(value,1)>r.w)value.pop_back();
    if(!value.empty())s.text_centered(r.x,r.y+(r.h-7)/2,r.w,value,color,1);
}
void wrap_name(Surface& s,Rect r,std::string value,std::uint32_t color){
    const int columns=r.w/6,rows=r.h/8;
    if(columns<1||rows<1)return;
    std::vector<std::string> lines;
    for(int row=0;row<rows&&!value.empty();++row){
        auto n=std::min(static_cast<std::size_t>(columns),value.size());
        if(n<value.size()){auto space=value.rfind(' ',n);if(space!=std::string::npos&&space>0)n=space;}
        lines.push_back(value.substr(0,n));value.erase(0,n);
        while(!value.empty()&&value.front()==' ')value.erase(0,1);
    }
    const int y=r.y+(r.h-static_cast<int>(lines.size())*8)/2;
    for(std::size_t i=0;i<lines.size();++i)s.text_centered(r.x,y+static_cast<int>(i)*8,r.w,lines[i],color,1);
}
void tile(Surface& s,const Theme& t,Rect r,const std::string& value,bool selected=false,bool available=true){
    if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,selected?t.tab_selected:t.panel_dark);
    s.frame_rect(r.x,r.y,r.w,r.h,selected?t.accent:t.frame);
    text(s,{r.x+2,r.y+1,std::max(0,r.w-4),std::max(0,r.h-2)},value,available?t.text:t.accent_dark);
}
struct Confirm {Rect box,replace,cancel;};
Confirm confirm(Rect body){
    Confirm c;const int w=std::min(body.w-8,300),h=std::min(body.h-8,85);
    if(w<90||h<50)return c;
    c.box={body.x+(body.w-w)/2,body.y+(body.h-h)/2,w,h};
    c.replace={c.box.x+4,c.box.y+h/2,w/2-6,h/2-4};
    c.cancel={c.box.x+w/2+2,c.box.y+h/2,w-w/2-6,h/2-4};
    return c;
}
using R=gma2::RootRecord;
using Records=std::vector<R>;
class Reader {
public:
    explicit Reader(const gma2::Container& source):b_(source.bytes){}
    bool valid(const R& r)const{return r.header_offset<=r.payload_offset&&r.payload_offset<=r.end_offset&&r.end_offset<=b_.size();}
    std::size_t size(const R& r)const{return valid(r)?r.end_offset-r.payload_offset:0;}
    bool has(const R& r,std::size_t offset,std::size_t n)const{return valid(r)&&offset<=size(r)&&n<=size(r)-offset;}
    std::optional<std::uint32_t> field(const R& r,std::size_t offset)const{
        if(!has(r,offset,4))return {};
        return static_cast<std::uint32_t>(value(r.payload_offset+offset,4));
    }
    std::optional<std::string> name(const R& r,std::size_t offset)const{
        auto n=field(r,offset);if(!n||*n>1024||!has(r,offset+4,*n))return {};
        std::string out;out.reserve(*n);
        for(std::size_t i=0;i<*n;++i){auto c=std::to_integer<unsigned char>(b_[r.payload_offset+offset+4+i]);if(c<32||c==127)return {};out.push_back(static_cast<char>(c));}
        return out;
    }
    std::optional<Records> children(const R& r,std::size_t offset,std::size_t max)const{
        auto n=field(r,offset);if(!n)return {};
        std::size_t p=r.payload_offset+offset+4;
        if(*n>max||*n>(r.end_offset-p)/4)return {};
        Records rows;rows.reserve(*n);
        for(std::uint32_t i=0;i<*n;++i){
            if(r.end_offset-p<4)return {};
            const auto header=p;const auto cls=static_cast<std::uint32_t>(value(p,4));p+=4;
            if(!cls){rows.push_back({0,header,p,p});continue;}
            if(r.end_offset-p<8)return {};
            const auto end=value(p,8);p+=8;
            if(end<p||end>r.end_offset)return {};
            rows.push_back({cls,header,p,static_cast<std::size_t>(end)});p=static_cast<std::size_t>(end);
        }
        if(p!=r.end_offset)return {};
        return rows;
    }
    std::span<const std::byte> payload(const R& r)const{
        if(!valid(r))return {};
        return std::span<const std::byte>(b_).subspan(r.payload_offset,size(r));
    }
private:
    const std::vector<std::byte>& b_;
    std::uint64_t value(std::size_t p,std::size_t n)const{
        std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::to_integer<std::uint64_t>(b_[p+i])<<(8*i);return v;
    }
};
void diagnostic(NativeCameraPool& out,std::string message){
    if(out.diagnostics.size()<4096)out.diagnostics.push_back(std::move(message));
    else if(out.diagnostics.size()==4096)out.diagnostics.emplace_back("Additional camera diagnostics suppressed");
}
CameraObject native_camera(const Reader& rd,const R& r,int n,NativeCameraPool& out){
    CameraObject o;o.number=n;o.origin=CameraOrigin::NativeUnavailable;o.step_through.reset();
    if(r.class_id!=61)o.diagnostic="Native camera pool child class unsupported";
    else if(auto name=rd.name(r,40);name&&rd.size(r)==116+name->size()){
        o.name=std::move(*name);o.native_type=rd.field(r,92+o.name.size());
        o.pose=decode_native_stage_camera(rd.payload(r));
        if(o.pose){
            o.origin=CameraOrigin::NativePerspective;
            // Decoded static viewpoint, not proof of live user-linked
            // controller/Step Through options or native write support.
            o.diagnostic="Saved perspective; native controller and Step Through unverified";
        }else if(o.native_type&&*o.native_type>=9&&*o.native_type<=11)o.diagnostic="Orthographic camera projection not implemented";
        else o.diagnostic="Native camera orientation/position/type unavailable";
    }else{
        if(auto name=rd.name(r,40))o.name=std::move(*name);
        o.diagnostic="Native camera payload framing unverified";
    }
    if(!o.valid()){
        o.name.clear();o.pose.reset();o.native_type.reset();o.origin=CameraOrigin::NativeUnavailable;
        o.diagnostic="Native camera failed model validation";
    }
    if(o.pose)++out.perspective_count;else ++out.unavailable_count;
    diagnostic(out,"Camera "+std::to_string(n)+": "+o.diagnostic);
    return o;
}
}

std::string camera_display_name(const CameraObject& o){return label(o);}
std::map<int,CameraObject> camera_factory_library(){
    // Controlled factory capture: eight equally spaced 45-degree azimuths,
    // elevation 15 degrees, common radius 15 m, center (0,.5,2.5),
    // ninth elevated 72 degrees, FOV pi/4. Reconstruct the analytic
    // geometry, not serialized vendor coefficient/quaternion tables.
    constexpr float pi=3.14159265358979323846f;
    std::map<int,CameraObject> out;
    for(unsigned type=0;type<factory_names.size();++type){
        CameraObject o;o.number=static_cast<int>(type+1);o.name=factory_caption(type);
        if(type<9){
            StageCamera c;c.target={0,.5f,2.5f};c.distance=15;c.fov_radians=pi/4;
            c.yaw=type<8?-45.f*static_cast<float>(type):0.f;
            if(c.yaw<-180)c.yaw+=360;
            c.pitch=type<8?15.f:72.f;c.roll=0;c.wireframe=false;o.pose=c;
        }else{
            o.origin=CameraOrigin::PortFactoryUnavailable;o.step_through.reset();
            o.native_type=type;o.diagnostic="Orthographic camera projection not implemented";
        }
        out.emplace(o.number,std::move(o));
    }
    return out;
}
bool CameraObject::valid()const{
    if(!slot(number)||!safe_text(name)||!safe_text(diagnostic,512)||(pose&&!valid_stage_camera(*pose)))return false;
    switch(origin){
        case CameraOrigin::Local:return pose.has_value()&&!native_type&&step_through.has_value()&&diagnostic.empty();
        case CameraOrigin::NativePerspective:return pose.has_value()&&native_type&&*native_type<=8&&!step_through&&!diagnostic.empty();
        case CameraOrigin::NativeUnavailable:return !pose&&!step_through&&!diagnostic.empty();
        case CameraOrigin::PortFactoryUnavailable:return !pose&&!step_through&&native_type&&*native_type>=9&&*native_type<=11&&!diagnostic.empty();
    }
    return false;
}
const CameraObject* CameraStore::find(int n)const{auto it=objects_.find(n);return it==objects_.end()?nullptr:&it->second;}
CameraResult CameraStore::replace(std::map<int,CameraObject> objects,int selected,bool complete){
    for(const auto& [n,o]:objects)if(n!=o.number||!o.valid())return no("Camera pool object invalid");
    if(selected!=0&&!objects.count(selected))return no("Default camera slot absent");
    objects_=std::move(objects);selected_=selected;pool_complete_=complete;++revision_;return yes("Camera pool replaced");
}
CameraResult CameraStore::select(int n){
    const auto* o=find(n);if(!o)return no(pool_complete_?"Camera slot empty":"Camera slot unavailable; native collection incomplete");
    if(!o->pose)return no(o->diagnostic);
    if(selected_!=n){selected_=n;++revision_;}
    return yes(local(*o)?"Camera "+std::to_string(n)+" selected":"Camera "+std::to_string(n)+" saved perspective selected (native live controller unverified)");
}
CameraResult CameraStore::store(int n,std::optional<StageCamera> pose,bool overwrite){
    if(!slot(n))return no("Invalid camera slot");
    const auto* current=find(n);
    if(!current&&!pool_complete_)return no("Cannot prove native camera destination empty");
    if(current&&!local(*current))return no("Native camera control data incomplete; Store requires an empty slot");
    if(current&&!overwrite)return no("Camera exists; choose overwrite");
    if(!pose){const auto* selected=find(selected_);if(selected)pose=selected->pose;}
    if(!pose||!valid_stage_camera(*pose))return no("No valid active Stage camera to store");
    // Camera identity is a pose, not per-window wireframe display style.
    pose->wireframe=false;
    CameraObject o;o.number=n;o.name=current?current->name:"Camera "+std::to_string(n);o.pose=*pose;
    if(current)o.step_through=current->step_through;
    if(!o.valid())return no("Invalid camera viewpoint");
    objects_.insert_or_assign(n,std::move(o));if(selected_==0)selected_=n;++revision_;
    return yes("Camera "+std::to_string(n)+" stored from virtual Stage pose");
}
CameraResult CameraStore::erase(int n){
    const auto* o=find(n);if(!o)return no("Camera slot absent");if(!local(*o))return no("Native camera fields incomplete; Delete refused");
    objects_.erase(n);
    if(selected_==n){
        selected_=0;
        for(const auto& [id,c]:objects_)if(c.pose){selected_=id;break;}
        if(!selected_&&!objects_.empty())selected_=objects_.begin()->first;
    }
    ++revision_;return yes("Camera deleted");
}
CameraResult CameraStore::copy(int from,int to,bool move){
    const auto* src=find(from);
    if(!src||!src->pose)return no("Camera source unavailable");
    if(!local(*src))return no("Native camera control data incomplete; Store its saved Stage pose in a new slot instead");
    if(!slot(to))return no("Invalid camera destination");
    if(from==to)return yes("Camera unchanged");
    if(find(to)||!pool_complete_)return no("Camera destination not confirmed empty");
    CameraObject c=*src;c.number=to;objects_.emplace(to,std::move(c));
    if(move){objects_.erase(from);if(selected_==from)selected_=to;}
    ++revision_;return yes(move?"Camera moved":"Camera copied");
}
CameraResult CameraStore::label(int n,std::string name){
    auto it=objects_.find(n);if(it==objects_.end()||!local(it->second)||!safe_text(name))return no("Cannot label missing/incomplete camera");
    it->second.name=std::move(name);++revision_;return yes("Camera label set");
}
CameraResult CameraStore::update_pose(int n,const StageCamera& pose){
    auto it=objects_.find(n);
    if(it==objects_.end()||!it->second.pose)return no("Camera viewpoint unavailable");
    if(!local(it->second))return no("Native camera controller state unverified; Store a local camera for editing");
    if(!valid_stage_camera(pose))return no("Invalid camera viewpoint");
    StageCamera next=pose;next.wireframe=false;
    if(next!=*it->second.pose){it->second.pose=next;++revision_;}
    return yes("Camera viewpoint updated");
}
CameraResult CameraStore::set_step_through(int n,bool enabled){
    auto it=objects_.find(n);if(it==objects_.end()||!local(it->second))return no("Native or unknown Step Through control unavailable");
    if(it->second.step_through!=enabled){it->second.step_through=enabled;++revision_;}
    return yes("Camera Step Through updated");
}
CameraResult CameraStore::step(int direction){
    if(direction!=1&&direction!=-1)return no("Invalid camera step direction");
    std::vector<int> choices;
    for(const auto& [n,o]:objects_)if(o.pose&&o.step_through.value_or(false))choices.push_back(n);
    if(choices.empty())return no("No camera with verified Step Through enabled");
    int n=0;
    if(direction>0){auto it=std::upper_bound(choices.begin(),choices.end(),selected_);n=it==choices.end()?choices.front():*it;}
    else{auto it=std::lower_bound(choices.begin(),choices.end(),selected_);n=it==choices.begin()?choices.back():*std::prev(it);}
    return select(n);
}

namespace {
NativeCameraPool decode_camera_profile(const Reader& rd,const R& profile){
    NativeCameraPool out;
    const auto name=rd.name(profile,24);if(!name){diagnostic(out,"Native camera profile label framing unverified");return out;}
    const auto ch=rd.children(profile,44+name->size(),128);
    if(!ch||ch->size()<=15||(*ch)[15].class_id!=60){diagnostic(out,"Native profile camera collection absent or unverified");return out;}
    const auto& pool=(*ch)[15];
    const auto selected=rd.field(pool,24);
    const auto cameras=rd.children(pool,28,4096);
    if(!selected||!cameras){diagnostic(out,"Native camera collection framing unverified");return out;}
    out.source_default_index=*selected;out.pool_complete=true;
    for(std::size_t i=0;i<cameras->size();++i){
        const auto& r=(*cameras)[i];if(r.class_id==0)continue;
        const int n=static_cast<int>(i+1);
        if(r.class_id!=61)out.pool_complete=false;
        out.objects.emplace(n,native_camera(rd,r,n,out));
    }
    if(*selected<cameras->size()&&out.objects.count(static_cast<int>(*selected)+1)){
        out.selected=static_cast<int>(*selected)+1;
        if(!out.objects.at(out.selected).pose)diagnostic(out,"Native profile default camera viewpoint unavailable");
    }else if(!out.objects.empty())diagnostic(out,"Native profile default camera index does not reference an occupied slot");
    // Source default index is stored profile data, not a claim about a
    // live remote session's currently selected camera.
    return out;
}
}
NativeCameraPool decode_native_camera_pool(const gma2::Container& source,unsigned profile_slot){
    NativeCameraPool out;
    try{
        const auto v=gma2::parse_header(source.bytes);
        // Same independently tested modern camera body and profile framing.
        const bool verified=!v.legacy_encoding&&v.major==3&&v.minor==9&&((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38));
        if(!verified){diagnostic(out,"Native camera format not verified for this version");return out;}
        if(profile_slot==0){diagnostic(out,"Choose a Native user profile for Camera Pool");return out;}
        const auto roots=gma2::index_show_roots(source);const R* root=nullptr;
        for(const auto& r:roots)if(r.class_id==116){if(root){diagnostic(out,"Duplicate Native user profiles");return out;}root=&r;}
        if(!root){diagnostic(out,"Native camera profile collection absent");return out;}
        Reader rd(source);
        const auto profiles=rd.children(*root,28,1024);
        if(!profiles||profile_slot>profiles->size()||(*profiles)[profile_slot-1].class_id!=117){diagnostic(out,"Native camera profile slot unavailable");return out;}
        out=decode_camera_profile(rd,(*profiles)[profile_slot-1]);
    }catch(const std::exception&){out.pool_complete=false;diagnostic(out,"Native camera profile/container unavailable");}
    return out;
}

NativeCameraProfiles decode_native_camera_profiles(const gma2::Container& source){
    NativeCameraProfiles out;
    try{
        const auto v=gma2::parse_header(source.bytes);
        if(v.legacy_encoding||v.major!=3||v.minor!=9||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38)))return out;
        const auto roots=gma2::index_show_roots(source);const R* root=nullptr;
        for(const auto& r:roots)if(r.class_id==116){if(root)return out;root=&r;}
        if(!root)return out;
        Reader rd(source);auto rows=rd.children(*root,28,1024);if(!rows)return out;
        out.complete=true;
        for(std::size_t i=0;i<rows->size();++i){
            const auto& row=(*rows)[i];if(!row.class_id)continue;
            if(row.class_id!=117){out.complete=false;continue;}
            out.profiles.emplace(static_cast<unsigned>(i+1),decode_camera_profile(rd,row));
        }
    }catch(const std::exception&){out.complete=false;}
    return out;
}

int camera_link_slot(const CameraStore& store,const CameraLinkSettings& link){
    if(!link.valid())return 0;
    return link.fixed_slot?link.fixed_slot:store.selected();
}
std::optional<StageCamera> camera_link_pose(const CameraStore& store,const CameraLinkSettings& link,bool wireframe){
    const auto* o=store.find(camera_link_slot(store,link));if(!o||!o->pose)return {};
    StageCamera camera=*o->pose;camera.wireframe=wireframe;return camera;
}
CameraResult camera_link_update(CameraStore& store,const CameraLinkSettings& link,const StageCamera& pose){
    const auto n=camera_link_slot(store,link);
    if(!n)return no("No linked Stage camera to update");
    return store.update_pose(n,pose);
}
std::vector<CameraLinkChoice> camera_link_choices(const CameraStore& store){
    const auto* selected=store.find(store.selected());
    std::vector<CameraLinkChoice> out{{0,"Link Selected",selected&&selected->pose.has_value()}};
    for(const auto& [n,o]:store.objects())out.push_back({n,std::to_string(n)+" "+label(o),o.pose.has_value()});
    return out;
}
CameraLinkMenuGeometry camera_link_menu_geometry(Rect frame,Rect anchor){
    CameraLinkMenuGeometry g;
    const int w=std::min(frame.w-4,240),top=std::max(frame.y+1,anchor.y+anchor.h+1),h=std::min(240,frame.y+frame.h-top-2);
    if(w<30||h<24)return g;
    const int x=std::clamp(anchor.x+anchor.w-w,frame.x+1,frame.x+frame.w-w-1);
    g.box={x,top,w,h};g.rows={x+1,top+1,w-2,h-2};return g;
}
void render_camera_link_menu(Surface& s,const Theme& t,Rect frame,Rect anchor,const CameraStore& store,const CameraLinkSettings& link,const CameraLinkMenuState& state){
    if(!state.open)return;
    const auto g=camera_link_menu_geometry(frame,anchor);if(g.box.empty())return;
    s.fill_rect(g.box.x,g.box.y,g.box.w,g.box.h,t.panel);s.frame_rect(g.box.x,g.box.y,g.box.w,g.box.h,t.accent_dark);
    const auto choices=camera_link_choices(store);const int rows=g.rows.h/g.row_height;
    const int at=std::clamp(state.scroll,0,std::max(0,static_cast<int>(choices.size())-rows));
    for(int i=0;i<rows&&static_cast<std::size_t>(at+i)<choices.size();++i){
        const auto& c=choices[static_cast<std::size_t>(at+i)];
        tile(s,t,{g.rows.x,g.rows.y+i*g.row_height,g.rows.w,g.row_height},c.label,c.slot==link.fixed_slot,c.available);
    }
}
CameraPoolAction camera_link_menu_click(const CameraStore& store,CameraLinkSettings& link,CameraLinkMenuState& st,Rect frame,Rect anchor,int x,int y,int button){
    if(!st.open)return {};
    const auto g=camera_link_menu_geometry(frame,anchor);
    const auto choices=camera_link_choices(store);const int rows=g.rows.h/g.row_height;
    const int max=std::max(0,static_cast<int>(choices.size())-rows);
    if(button==4||button==5){st.scroll=std::clamp(st.scroll+(button==5?1:-1),0,max);return {true,true,false,{}};}
    if(button!=1)return {true,true,false,{}};
    st.open=false;
    if(!g.rows.contains(x,y)||g.rows.empty())return {true,true,false,{}};
    const int index=std::clamp(st.scroll,0,max)+(y-g.rows.y)/g.row_height;
    if(index>=static_cast<int>(choices.size()))return {true,true,false,{}};
    const auto& c=choices[static_cast<std::size_t>(index)];
    if(!c.available)return {true,false,false,"Selected camera viewpoint unavailable"};
    link.fixed_slot=c.slot;return {true,true,false,c.slot?"Stage linked to Camera "+std::to_string(c.slot):"Stage follows selected Camera"};
}

int camera_pool_slot_at(Rect body,PoolGridShape shape,const CameraPoolState& st,int x,int y){
    const int cell=pool_grid_at(pool_grid_layout(body,shape),x,y),n=std::clamp(st.first_slot,1,CameraStore::kMaxSlots)+cell;
    return cell>=0&&slot(n)?n:0;
}
void render_camera_pool(Surface& s,const Theme& t,Rect body,const CameraStore& store,const CameraPoolState& st,PoolGridShape shape){
    if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);s.frame_rect(body.x,body.y,body.w,body.h,t.frame);
    const auto g=pool_grid_layout(body,shape);
    tile(s,t,pool_grid_header(g),store.pool_complete()?"Camera":"Camera ?",false,store.pool_complete());
    for(int i=0;i<g.slot_count();++i){
        const int n=std::clamp(st.first_slot,1,CameraStore::kMaxSlots)+i;if(!slot(n))break;
        const auto* o=store.find(n);const auto r=pool_grid_rect(g,i);if(r.empty())continue;
        s.fill_rect(r.x,r.y,r.w,r.h,o?t.panel_dark:t.well);
        s.frame_rect(r.x,r.y,r.w,r.h,st.copy_source==n?t.accent:o?t.text_dim:t.frame);
        if(o&&store.selected()==n)s.fill_rect(r.x+1,r.y+r.h/2,std::max(0,r.w-2),std::max(0,r.h-r.h/2-1),0x008f00);
        const auto c=o&&!o->pose?t.accent_dark:o?t.text:t.text_dim;
        text(s,{r.x+2,r.y+1,std::max(0,r.w-4),std::max(0,std::min(11,r.h-2))},std::to_string(n),c);
        if(o){
            wrap_name(s,{r.x+2,r.y+r.h/2,std::max(0,r.w-4),std::max(0,r.h-r.h/2-1)},label(*o),c);
            if(o->origin!=CameraOrigin::Local&&r.w>=18&&r.h>=14)
                text(s,{r.x+r.w-10,r.y+1,8,11},"?",t.accent_dark);
        }else if(!store.pool_complete())text(s,{r.x,r.y+r.h/2,r.w,r.h-r.h/2},"?",t.accent_dark);
    }
    if(st.pending_overwrite){
        auto c=confirm(body);if(!c.box.empty()){
            s.fill_rect(c.box.x,c.box.y,c.box.w,c.box.h,t.panel);s.frame_rect(c.box.x,c.box.y,c.box.w,c.box.h,t.accent_dark);
            text(s,{c.box.x+2,c.box.y+2,c.box.w-4,c.box.h/2-2},"Store Camera "+std::to_string(*st.pending_overwrite),t.text);
            tile(s,t,c.replace,"Overwrite");tile(s,t,c.cancel,"Cancel");
        }
    }
}
CameraPoolAction camera_pool_click(CameraStore& store,CameraPoolState& st,Rect body,PoolGridShape shape,int x,int y,int button,
                                   PendingVerb verb,std::optional<StageCamera> pose){
    if(!body.contains(x,y))return {};
    if(st.pending_overwrite){
        if(st.pending_revision!=store.revision()){st.cancel_transient();return {true,false,false,"Camera pool changed; Store canceled"};}
        if(button!=1)return {true,true,true,{}};
        const auto c=confirm(body);
        if(c.box.empty()||c.cancel.contains(x,y)){st.cancel_transient();return {true,true,false,"Camera Store canceled"};}
        if(!c.replace.contains(x,y))return {true,true,true,{}};
        const auto n=*st.pending_overwrite;auto snap=st.pending_pose;st.cancel_transient();
        return reply(store.store(n,snap,true));
    }
    if(button==4||button==5){
        const auto grid=pool_grid_layout(body,shape);
        st.first_slot=std::clamp(st.first_slot+(button==5?1:-1)*std::max(1,grid.columns),1,std::max(1,CameraStore::kMaxSlots-std::max(1,grid.slot_count())+1));
        return {true,true,st.copy_source.has_value(),{}};
    }
    if(button!=1&&button!=3)return {};
    const int n=camera_pool_slot_at(body,shape,st,x,y);if(!n)return {true,true,st.copy_source.has_value(),{}};
    if(button==3)return {true,false,false,"Camera property editor/controller controls not implemented; move a linked local Stage camera"};
    if(verb!=st.copy_verb){st.copy_source.reset();st.copy_verb=PendingVerb::None;}
    if(st.copy_source&&st.pending_revision!=store.revision()){st.cancel_transient();return {true,false,false,"Camera pool changed; Copy/Move canceled"};}
    switch(verb){
        case PendingVerb::None:case PendingVerb::Select:return reply(store.select(n));
        case PendingVerb::Store:
            if(auto o=store.find(n);o&&local(*o)){
                if(confirm(body).box.empty())return {true,false,false,"Camera Pool window too small for Store choices"};
                if(!pose){if(auto selected=store.find(store.selected()))pose=selected->pose;}
                if(!pose||!valid_stage_camera(*pose))return {true,false,false,"No valid active Stage camera"};
                st.pending_overwrite=n;st.pending_revision=store.revision();st.pending_pose=pose;
                return {true,true,true,"Confirm camera viewpoint overwrite"};
            }
            return reply(store.store(n,pose));
        case PendingVerb::Delete:return reply(store.erase(n));
        case PendingVerb::Copy:case PendingVerb::Move:
            if(!st.copy_source){
                auto o=store.find(n);if(!o||!local(*o))return {true,false,false,"Camera source unavailable/incomplete"};
                st.copy_source=n;st.copy_verb=verb;st.pending_revision=store.revision();return {true,true,true,"Select destination Camera"};
            }else{
                int source=*st.copy_source;st.cancel_transient();return reply(store.copy(source,n,verb==PendingVerb::Move));
            }
        case PendingVerb::Edit:return {true,false,false,"Camera property editor/controller controls not implemented; move a linked local Stage camera"};
        default:return {true,false,false,"Pending command unsupported on Camera Pool"};
    }
}

} // namespace gma2port

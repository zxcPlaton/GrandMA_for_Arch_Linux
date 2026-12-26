#include "gma2port/form_pool.hpp"
#include "gma2/record.hpp"
#include <algorithm>
#include <cmath>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace gma2port {
namespace {
bool slot(int n){return n>0&&n<=FormStore::kMaxSlots;}
bool text_ok(const std::string& value,std::size_t max=256){
    return value.size()<=max&&std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32&&c!=127;});
}
bool equal_curve(const std::vector<gma2::EffectCurveSegment>& a,const std::vector<gma2::EffectCurveSegment>& b){
    return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](const auto& x,const auto& y){return x.start==y.start&&x.coefficients==y.coefficients;});
}
FormResult yes(std::string s={}){return {true,std::move(s)};}
FormResult no(std::string s){return {false,std::move(s)};}
FormPoolAction reply(FormResult r,bool keep=false,int apply=0){return {true,r.ok,keep,apply,std::move(r.message)};}
bool local(const FormObject& f){return f.origin==FormOrigin::Local;}
const char* alias_name(const std::string& alias){
    const auto index=effect_form_index(alias);return index<effect_form_count()?effect_form_at(index):nullptr;
}
void text(Surface& s,Rect r,std::string value,std::uint32_t color){
    if(r.h<8||r.w<6)return;
    while(!value.empty()&&Surface::text_width(value,1)>r.w)value.pop_back();
    if(!value.empty())s.text_centered(r.x,r.y+(r.h-7)/2,r.w,value,color,1);
}
void button(Surface& s,const Theme& t,Rect r,const std::string& value,bool active=false){
    if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,active?t.tab_selected:t.panel_dark);s.frame_rect(r.x,r.y,r.w,r.h,active?t.accent:t.frame);
    text(s,{r.x+1,r.y+1,std::max(0,r.w-2),std::max(0,r.h-2)},value,t.text);
}
void graph(Surface& s,Rect r,const std::vector<gma2::EffectCurveSegment>& curve,std::uint32_t color){
    if(r.w<3||r.h<3||curve.empty())return;
    // Real recovered sample table; mini graph shows actual local engine
    // segment set (not a decorative shape guessed from the object name).
    const auto table=gma2::build_effect_curve_table(curve,1.f,FormStore::kMaxSegments);
    const auto y=[&](int i){
        const auto n=static_cast<std::size_t>(i)*(table.size()-1)/static_cast<std::size_t>(r.w-1);
        return r.y+r.h-1-static_cast<int>(std::lround(static_cast<double>(table[n])*(r.h-1)));
    };
    int last=y(0);
    for(int x=1;x<r.w;++x){
        const int next=y(x);
        s.fill_rect(r.x+x,std::min(last,next),1,std::abs(last-next)+1,color);last=next;
    }
}
std::vector<FormPoint> flat_points(){return {{0,.5f},{1,.5f}};}
}

bool valid_form_curve(const std::vector<gma2::EffectCurveSegment>& curve){
    if(curve.empty()||curve.size()>FormStore::kMaxSegments||curve.front().start!=0)return false;
    float previous=-1;
    for(const auto& seg:curve){
        if(!std::isfinite(seg.start)||seg.start<0||seg.start>=1||seg.start<=previous)return false;
        previous=seg.start;
        for(float c:seg.coefficients)if(!std::isfinite(c)||std::abs(c)>1000000.f)return false;
    }
    return true;
}
std::optional<std::vector<gma2::EffectCurveSegment>> form_curve_from_points(const std::vector<FormPoint>& points,FormPointMode mode){
    if(points.size()<2||points.size()>FormStore::kMaxPoints||points.front().phase!=0||points.back().phase!=1||
       (mode!=FormPointMode::Linear&&mode!=FormPointMode::Step))return {};
    float previous=-1;
    for(auto p:points){
        if(!std::isfinite(p.phase)||!std::isfinite(p.value)||p.phase<0||p.phase>1||p.value<0||p.value>1||p.phase<=previous||(previous>=0&&p.phase-previous<1.f/8192.f))return {};
        previous=p.phase;
    }
    std::vector<gma2::EffectCurveSegment> curve;curve.reserve(points.size()-1);
    try{
        for(std::size_t i=0;i+1<points.size();++i){
            const auto a=points[i],b=points[i+1];
            if(mode==FormPointMode::Step)curve.push_back({a.phase,{a.value,0,0,0}});
            else{
                const float slope=(b.value-a.value)/(b.phase-a.phase);
                curve.push_back(gma2::make_effect_curve_pair(a.phase,b.phase,a.value,b.value,slope,slope));
            }
        }
        if(!valid_form_curve(curve))return {};
        return curve;
    }catch(const std::exception&){return {};}
}
bool FormObject::valid()const{
    if(!slot(number)||!text_ok(name)||!text_ok(diagnostic,512)||!text_ok(engine_alias,32)||
       (point_mode!=FormPointMode::Linear&&point_mode!=FormPointMode::Step))return false;
    std::size_t native_points=0;
    for(const auto& g:native_graphs){
        native_points+=g.points.size();
        if(!text_ok(g.name)||g.points.size()>1024||native_points>65536)return false;
        for(auto p:g.points)if(!std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0||p.x>1||p.y<0||p.y>1)return false;
    }
    if(native_graphs.size()>64)return false;
    if(origin==FormOrigin::NativeUnavailable||origin==FormOrigin::PortFactoryUnavailable)
        return curve.empty()&&points.empty()&&engine_alias.empty()&&!diagnostic.empty()&&(origin==FormOrigin::NativeUnavailable||native_graphs.empty());
    if(origin!=FormOrigin::NativeFactoryApproximation&&!native_graphs.empty())return false;
    if(origin!=FormOrigin::Local&&origin!=FormOrigin::PortFactoryApproximation&&origin!=FormOrigin::NativeFactoryApproximation)return false;
    if(!valid_form_curve(curve))return false;
    if(!points.empty()){
        if(origin!=FormOrigin::Local)return false;
        auto built=form_curve_from_points(points,point_mode);if(!built||!equal_curve(*built,curve))return false;
    }
    if(!engine_alias.empty()){
        const auto factory=curve_for_form(engine_alias);
        if(!factory||!equal_curve(factory(),curve))return false;
    }
    if(origin!=FormOrigin::Local&&(engine_alias.empty()||diagnostic.empty()))return false;
    return true;
}
bool FormObject::operator==(const FormObject& o)const{
    return number==o.number&&name==o.name&&origin==o.origin&&equal_curve(curve,o.curve)&&points==o.points&&
        point_mode==o.point_mode&&engine_alias==o.engine_alias&&diagnostic==o.diagnostic&&native_graphs==o.native_graphs;
}
const FormObject* FormStore::find(int n)const{auto it=objects_.find(n);return it==objects_.end()?nullptr:&it->second;}
FormResult FormStore::replace(std::map<int,FormObject> objects,int selected,bool complete){
    std::size_t total=0,native_total=0;
    for(const auto& [n,o]:objects){
        if(n!=o.number||!o.valid())return no("Invalid Form object");
        total+=o.curve.size();for(const auto& g:o.native_graphs)native_total+=g.points.size();
        if(total>262144||native_total>262144)return no("Form curve/source point budget exceeded");
    }
    if(selected!=0&&!objects.count(selected))return no("Selected Form slot absent");
    objects_=std::move(objects);selected_=selected;pool_complete_=complete;++revision_;return yes("Forms Pool replaced");
}
FormResult FormStore::select(int n){
    const auto* o=find(n);if(!o)return no(pool_complete_?"Form slot empty":"Form slot unavailable; native pool incomplete");
    if(selected_!=n){selected_=n;++revision_;}
    return o->available()?yes("Form "+std::to_string(n)+" selected"):yes("Form "+std::to_string(n)+" selected; curve unavailable");
}
FormResult FormStore::store_points(int n,std::vector<FormPoint> points,FormPointMode mode,bool overwrite){
    auto curve=form_curve_from_points(points,mode);if(!curve)return no("Invalid Form graph points");
    auto r=store_curve(n,std::move(*curve),{},overwrite);if(!r.ok)return r;
    auto& o=objects_.at(n);o.points=std::move(points);o.point_mode=mode;
    return yes("Form graph stored");
}
FormResult FormStore::store_curve(int n,std::vector<gma2::EffectCurveSegment> curve,std::string alias,bool overwrite){
    if(!slot(n)||!valid_form_curve(curve))return no("Invalid Form slot or curve");
    const auto* prior=find(n);
    if(!prior&&!pool_complete_)return no("Native Form destination not confirmed empty");
    if(prior&&(!local(*prior)||!overwrite))return no("Form slot exists or is locked; Copy to an empty slot");
    FormObject o;o.number=n;o.name=prior?prior->name:"Form "+std::to_string(n);o.curve=std::move(curve);
    if(!alias.empty()){const auto* c=alias_name(alias);if(!c)return no("Invalid Form engine alias");o.engine_alias=c;}
    if(!o.valid())return no("Form curve is not the claimed engine waveform");
    std::size_t total=o.curve.size();for(const auto& [id,f]:objects_)if(id!=n)total+=f.curve.size();
    if(total>262144)return no("Form curve budget exceeded");
    objects_.insert_or_assign(n,std::move(o));++revision_;return yes("Form curve stored");
}
FormResult FormStore::erase(int n){
    const auto* o=find(n);if(!o||!local(*o))return no("Form absent or locked; Delete refused");
    objects_.erase(n);if(selected_==n)selected_=0;++revision_;return yes("Form deleted");
}
FormResult FormStore::copy(int from,int to,bool move){
    const auto* source=find(from);if(!source||!source->available())return no("Form source unavailable");
    if(move&&!local(*source))return no("Factory/native Form is locked");
    if(!slot(to))return no("Invalid Form destination");
    if(from==to)return yes("Form unchanged");
    if(find(to)||!pool_complete_)return no("Form destination not confirmed empty");
    FormObject o=*source;o.number=to;o.origin=FormOrigin::Local;o.native_graphs.clear();
    if(!local(*source))o.diagnostic="Local copy of supported scalar approximation; original native graph semantics not copied";
    // A native approximation copied to a local Form remains precisely the
    // port's scalar curve; it does not acquire unavailable native coefficients.
    std::size_t total=o.curve.size();for(const auto& [id,f]:objects_)if(!move||id!=from)total+=f.curve.size();
    if(total>262144)return no("Form curve budget exceeded");
    objects_.emplace(to,std::move(o));if(move){objects_.erase(from);if(selected_==from)selected_=to;}
    ++revision_;return yes(move?"Form moved":"Form curve copied");
}
FormResult FormStore::label(int n,std::string name){
    auto it=objects_.find(n);if(it==objects_.end()||!local(it->second)||!text_ok(name))return no("Cannot label missing/locked Form");
    it->second.name=std::move(name);++revision_;return yes("Form label set");
}
FormResult FormStore::apply_to_effect(EffectEngine& engine,int effect_number,int form_number,bool allow_custom){
    const auto* form=find(form_number);const auto* effect=engine.find(effect_number);
    if(!form||!form->available())return no("Form curve unavailable");
    if(!effect)return no("Select an authored scalar Effect first");
    if(form->engine_alias.empty()&&!allow_custom)return no("Custom Form needs exact effect curve persistence; recall refused");
    Effect next=*effect;next.curve=form->curve;next.form=form->engine_alias.empty()?"Custom":form->engine_alias;
    const bool running=engine.active(effect_number);
    engine.put(std::move(next));
    if(!running)(void)engine.set_active(effect_number,false);
    return yes("Form "+std::to_string(form_number)+" applied to Effect "+std::to_string(effect_number)+(form->diagnostic.empty()?"":" (scalar approximation)"));
}

FormEditorGeometry form_editor_geometry(Rect body){
    FormEditorGeometry g;
    const int w=std::min(body.w-8,520),h=std::min(body.h-8,320);
    if(w<180||h<125)return g;
    g.box={body.x+(body.w-w)/2,body.y+(body.h-h)/2,w,h};
    g.graph={g.box.x+6,g.box.y+25,w-12,h-65};
    auto row=g.box.y+h-36;const int cw=(w-8)/5;
    g.linear={g.box.x+4,row,cw-2,30};g.step={g.box.x+4+cw,row,cw-2,30};
    g.new_graph={g.box.x+4+2*cw,row,cw-2,30};g.apply={g.box.x+4+3*cw,row,cw-2,30};
    g.cancel={g.box.x+4+4*cw,row,w-8-4*cw,30};
    return g;
}
int form_pool_slot_at(Rect body,PoolGridShape shape,const FormPoolState& st,int x,int y){
    const int cell=pool_grid_at(pool_grid_layout(body,shape),x,y),n=std::clamp(st.first_slot,1,FormStore::kMaxSlots)+cell;
    return cell>=0&&slot(n)?n:0;
}
void render_form_pool(Surface& s,const Theme& t,Rect body,const FormStore& store,const FormPoolState& st,PoolGridShape shape){
    if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);s.frame_rect(body.x,body.y,body.w,body.h,t.frame);
    const auto grid=pool_grid_layout(body,shape);button(s,t,pool_grid_header(grid),store.pool_complete()?"Form":"Form ?");
    for(int i=0;i<grid.slot_count();++i){
        const int n=std::clamp(st.first_slot,1,FormStore::kMaxSlots)+i;if(!slot(n))break;
        const auto* o=store.find(n);const auto r=pool_grid_rect(grid,i);if(r.empty())continue;
        s.fill_rect(r.x,r.y,r.w,r.h,o?t.panel_dark:t.well);
        s.frame_rect(r.x,r.y,r.w,r.h,store.selected()==n||st.copy_source==n?t.accent:o?t.text_dim:t.frame);
        text(s,{r.x+1,r.y+1,std::max(0,r.w-2),std::min(10,r.h-2)},std::to_string(n),o?t.text:t.text_dim);
        if(o){
            // Controlled original Forms Pool tiles have a dark upper
            // strip (number/lock) and gray lower name, not a fake waveform
            // icon. Actual curves appear in the graph editor.
            s.fill_rect(r.x+1,r.y+r.h/2,std::max(0,r.w-2),std::max(0,r.h-r.h/2-1),t.panel);
            text(s,{r.x+2,r.y+r.h/2,std::max(0,r.w-4),std::max(0,r.h-r.h/2-1)},o->name.empty()?"Form":o->name,o->available()?t.text:t.accent_dark);
            if(!o->available()&&r.w>=22)text(s,{r.x+r.w-19,r.y+1,8,10},"?",t.accent_dark);
            if((o->origin==FormOrigin::PortFactoryApproximation||o->origin==FormOrigin::PortFactoryUnavailable||o->origin==FormOrigin::NativeFactoryApproximation)&&r.w>=18&&r.h>=12){
                const int lx=r.x+r.w-9,ly=r.y+3;
                s.frame_rect(lx+1,ly,5,5,0xf05050);s.fill_rect(lx,ly+4,7,5,0xf05050);
            }
        }else if(!store.pool_complete())text(s,{r.x,r.y+10,r.w,std::max(0,r.h-10)},"?",t.accent_dark);
    }
    if(!st.edit_slot)return;
    const auto g=form_editor_geometry(body);if(g.box.empty())return;
    s.fill_rect(g.box.x,g.box.y,g.box.w,g.box.h,t.panel_dark);s.frame_rect(g.box.x,g.box.y,g.box.w,g.box.h,t.accent_dark);
    text(s,{g.box.x+2,g.box.y+1,g.box.w-4,20},"Edit Form "+std::to_string(st.edit_slot)+" - scalar point graph",t.text);
    s.fill_rect(g.graph.x,g.graph.y,g.graph.w,g.graph.h,t.well);s.frame_rect(g.graph.x,g.graph.y,g.graph.w,g.graph.h,t.frame);
    for(int i=1;i<4;++i){
        s.fill_rect(g.graph.x+i*g.graph.w/4,g.graph.y,1,g.graph.h,0x303030);
        s.fill_rect(g.graph.x,g.graph.y+i*g.graph.h/4,g.graph.w,1,0x303030);
    }
    if(auto curve=form_curve_from_points(st.draft_points,st.draft_mode)){
        graph(s,g.graph,*curve,t.accent);
        for(auto p:st.draft_points){
            const int x=g.graph.x+static_cast<int>(std::lround(p.phase*static_cast<float>(g.graph.w-1)));
            const int y=g.graph.y+g.graph.h-1-static_cast<int>(std::lround(p.value*static_cast<float>(g.graph.h-1)));
            s.frame_rect(std::max(g.graph.x,x-2),std::max(g.graph.y,y-2),std::min(5,g.graph.x+g.graph.w-std::max(g.graph.x,x-2)),std::min(5,g.graph.y+g.graph.h-std::max(g.graph.y,y-2)),0xffffff);
        }
    }else if(const auto* o=store.find(st.edit_slot);o&&o->available()){
        graph(s,g.graph,o->curve,0x71cf71);text(s,{g.graph.x,g.graph.y+1,g.graph.w,14},"Exact existing curve; New Graph to replace",t.text);
    }
    button(s,t,g.linear,"Linear",st.draft_mode==FormPointMode::Linear);button(s,t,g.step,"Step",st.draft_mode==FormPointMode::Step);
    button(s,t,g.new_graph,"New Graph");button(s,t,g.apply,"Apply");button(s,t,g.cancel,"Cancel");
}
FormPoolAction form_pool_click(FormStore& store,FormPoolState& st,Rect body,PoolGridShape shape,int x,int y,int button,PendingVerb verb){
    if(!body.contains(x,y))return {};
    if(st.edit_slot){
        if(st.pending_revision!=store.revision()){st.cancel_transient();return {true,false,false,0,"Form changed; edit canceled"};}
        const auto g=form_editor_geometry(body);
        if(g.box.empty()||(button==1&&g.cancel.contains(x,y))){st.cancel_transient();return {true,true,false,0,"Form edit canceled"};}
        if(button==1&&g.new_graph.contains(x,y)){st.draft_points=flat_points();return {true,true,true,0,{}};}
        if(button==1&&(g.linear.contains(x,y)||g.step.contains(x,y))){
            if(st.draft_points.empty())return {true,false,true,0,"New Graph to replace an existing exact curve"};
            st.draft_mode=g.linear.contains(x,y)?FormPointMode::Linear:FormPointMode::Step;return {true,true,true,0,{}};
        }
        if(button==1&&g.apply.contains(x,y)){
            if(st.draft_points.empty()){st.cancel_transient();return {true,true,false,0,"Existing Form curve unchanged"};}
            const int n=st.edit_slot;auto points=st.draft_points;const auto mode=st.draft_mode;
            auto r=store.store_points(n,std::move(points),mode,store.find(n)!=nullptr);
            if(r.ok)st.cancel_transient();
            return reply(r,!r.ok);
        }
        if((button==1||button==3)&&g.graph.contains(x,y)){
            if(st.draft_points.empty())return {true,false,true,0,"New Graph to replace the exact existing curve"};
            auto points=st.draft_points;
            const float phase=static_cast<float>(x-g.graph.x)/static_cast<float>(std::max(1,g.graph.w-1));
            const float value=1.f-static_cast<float>(y-g.graph.y)/static_cast<float>(std::max(1,g.graph.h-1));
            auto closest=std::min_element(points.begin(),points.end(),[&](const auto& a,const auto& b){return std::abs(a.phase-phase)<std::abs(b.phase-phase);});
            bool existing=closest!=points.end()&&std::abs(closest->phase-phase)*static_cast<float>(g.graph.w-1)<=6.f;
            if(button==3){
                if(existing&&closest!=points.begin()&&std::next(closest)!=points.end())points.erase(closest);
                else return {true,false,true,0,"Only internal graph points can be deleted"};
            }else if(existing){closest->value=std::clamp(value,0.f,1.f);}
            else{
                if(points.size()>=FormStore::kMaxPoints)return {true,false,true,0,"Form graph point limit"};
                points.insert(std::upper_bound(points.begin(),points.end(),phase,[](float a,const FormPoint& b){return a<b.phase;}),{phase,std::clamp(value,0.f,1.f)});
            }
            if(!form_curve_from_points(points,st.draft_mode))return {true,false,true,0,"Invalid Form graph point"};
            st.draft_points=std::move(points);return {true,true,true,0,{}};
        }
        return {true,true,true,0,{}};
    }
    if(button==4||button==5){
        const auto grid=pool_grid_layout(body,shape);
        st.first_slot=std::clamp(st.first_slot+(button==5?1:-1)*std::max(1,grid.columns),1,std::max(1,FormStore::kMaxSlots-std::max(1,grid.slot_count())+1));
        return {true,true,st.copy_source.has_value(),0,{}};
    }
    if(button!=1&&button!=3)return {};
    const int n=form_pool_slot_at(body,shape,st,x,y);if(!n)return {true,true,st.copy_source.has_value(),0,{}};
    if(button==3)verb=PendingVerb::Edit;
    if(verb!=st.copy_verb){st.copy_source.reset();st.copy_verb=PendingVerb::None;}
    if(st.copy_source&&st.pending_revision!=store.revision()){st.cancel_transient();return {true,false,false,0,"Form pool changed; Copy/Move canceled"};}
    switch(verb){
        case PendingVerb::None:case PendingVerb::Select:{auto r=store.select(n);const auto* o=store.find(n);return reply(r,false,r.ok&&o&&o->available()?n:0);}
        case PendingVerb::Store:{
            const auto* chosen=store.find(store.selected());
            if(!chosen||!chosen->available())return {true,false,false,0,"Select a resolved Form to Store, or Edit an empty slot for a new graph"};
            return reply(store.store_curve(n,chosen->curve,chosen->engine_alias));
        }
        case PendingVerb::Delete:return reply(store.erase(n));
        case PendingVerb::Copy:case PendingVerb::Move:
            if(!st.copy_source){
                const auto* o=store.find(n);if(!o||!o->available()||(verb==PendingVerb::Move&&o->locked()))return {true,false,false,0,"Form source unavailable or locked against Move"};
                st.copy_source=n;st.copy_verb=verb;st.pending_revision=store.revision();return {true,true,true,0,"Select destination Form"};
            }else{const int from=*st.copy_source;st.cancel_transient();return reply(store.copy(from,n,verb==PendingVerb::Move));}
        case PendingVerb::Edit:{
            const auto* o=store.find(n);
            if((o&&o->locked())||(!o&&!store.pool_complete()))return {true,false,false,0,"Form locked or destination unknown; Copy to a confirmed empty slot"};
            if(form_editor_geometry(body).box.empty())return {true,false,false,0,"Forms Pool too small for graph editor"};
            st.edit_slot=n;st.pending_revision=store.revision();st.draft_mode=o?o->point_mode:FormPointMode::Linear;
            st.draft_points=o?o->points:flat_points();return {true,true,true,0,"Form scalar graph editor opened"};
        }
        default:return {true,false,false,0,"Pending command unsupported on Forms Pool"};
    }
}

namespace {
struct StockForm {const char* name;const char* approximation;};
constexpr std::array<StockForm,23> stock{{
    {"Stomp",nullptr},{"Release",nullptr},{"Random",nullptr},{"Pwm",nullptr},{"Chase",nullptr},
    {"Flat Low","FlatLow"},{"Flat High","FlatHigh"},{"Sin","Sin"},{"Cos","Cos"},
    {"Ramp Plus","Ramp"},{"Ramp Minus","RampMinus"},{"Ramp","Lfo"},
    {"Phase 1",nullptr},{"Phase 2",nullptr},{"Phase 3",nullptr},{"Bump",nullptr},{"Swing",nullptr},
    {"Ramp 50",nullptr},{"Circle",nullptr},{"Sound",nullptr},{"Flyout",nullptr},{"Wave",nullptr},{"Cross",nullptr}
}};
using R=gma2::RootRecord;
using Records=std::vector<R>;
class FormReader {
public:
    explicit FormReader(const gma2::Container& source):b_(source.bytes){}
    bool valid(const R& r)const{return r.header_offset<=r.payload_offset&&r.payload_offset<=r.end_offset&&r.end_offset<=b_.size();}
    std::size_t size(const R& r)const{return valid(r)?r.end_offset-r.payload_offset:0;}
    bool has(const R& r,std::size_t offset,std::size_t n)const{return valid(r)&&offset<=size(r)&&n<=size(r)-offset;}
    std::optional<std::uint32_t> field(const R& r,std::size_t offset)const{
        if(!has(r,offset,4))return {};
        return static_cast<std::uint32_t>(value(r.payload_offset+offset,4));
    }
    bool eq(const R& r,std::size_t off,std::uint32_t v)const{return field(r,off)==v;}
    std::optional<float> real(const R& r,std::size_t off)const{auto f=field(r,off);if(!f)return {};return std::bit_cast<float>(*f);}
    std::optional<std::string> name(const R& r,std::size_t offset)const{
        auto n=field(r,offset);if(!n||*n>256||!has(r,offset+4,*n))return {};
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
private:
    const std::vector<std::byte>& b_;
    std::uint64_t value(std::size_t p,std::size_t n)const{std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::to_integer<std::uint64_t>(b_[p+i])<<(8*i);return v;}
};
void form_diagnostic(NativeForms& out,std::string s){
    if(out.diagnostics.size()<4096)out.diagnostics.push_back(std::move(s));
    else if(out.diagnostics.size()==4096)out.diagnostics.emplace_back("Additional Form diagnostics suppressed");
}

std::optional<NativeFormGraph> native_graph(const FormReader& rd,const R& r){
    if(r.class_id!=253)return {};
    auto name=rd.name(r,32);if(!name)return {};
    const auto base=36+name->size();
    if(!rd.eq(r,base,0)||!rd.eq(r,base+4,0)||!rd.eq(r,base+8,12)||!rd.eq(r,base+20,0))return {};
    auto children=rd.children(r,base+24,1024);if(!children)return {};
    NativeFormGraph g;g.name=std::move(*name);
    for(const auto& p:*children){
        // No sorting: the original complex graph's source ordering can
        // wrap, and its opaque point mode is not a local spline coefficient.
        if(p.class_id!=254||rd.size(p)!=52||!rd.eq(p,32,12)||!rd.eq(p,48,0))return {};
        const auto x=rd.real(p,36),y=rd.real(p,40);const auto flag=rd.field(p,44);
        if(!x||!y||!flag||!std::isfinite(*x)||!std::isfinite(*y)||*x<0||*x>1||*y<0||*y>1)return {};
        g.points.push_back({*x,*y,*flag});
    }
    return g;
}

bool near(float a,double b){return std::abs(static_cast<double>(a)-b)<=2e-6;}
// Controlled factory coordinate evidence + exact slot/name AND scalar
// graph/point framing. This verifies only the independent analytic shape
// family; native spline/tail/algorithm/lock flags remain unverified. In
// particular Random and PWM can have identical stored points, yet very
// different runtime semantics, so neither is mapped by name or points.
bool stock_analytic_shape(int n,const NativeFormGraph& graph){
    if(!graph.name.empty())return false;
    const auto& p=graph.points;
    auto match=[&](std::size_t i,double x,double y,std::uint32_t opaque){
        return i<p.size()&&near(p[i].x,x)&&near(p[i].y,y)&&p[i].opaque_flag==opaque;
    };
    if(n==6||n==7)return p.size()==1&&match(0,0,n==6?0:1,0);
    if(n==8||n==9){
        if(p.size()!=8)return false;
        constexpr double pi=3.14159265358979323846;
        for(std::size_t i=0;i<8;++i){
            const double x=static_cast<double>(i)/8.,y=.5+.5*(n==8?std::sin(2*pi*x):std::cos(2*pi*x));
            if(!match(i,x,y,1))return false;
        }
        return true;
    }
    if(n==10||n==11)return p.size()==2&&match(0,0,n==10?0:1,0)&&match(1,1,n==10?1:0,0);
    if(n==12)return p.size()==2&&match(0,0,0,0)&&match(1,.5,1,0);
    return false;
}
}

std::map<int,FormObject> form_factory_library(){
    std::map<int,FormObject> out;
    for(std::size_t i=0;i<stock.size();++i){
        FormObject o;o.number=static_cast<int>(i+1);o.name=stock[i].name;
        if(stock[i].approximation){
            o.origin=FormOrigin::PortFactoryApproximation;o.engine_alias=stock[i].approximation;
            o.curve=curve_for_form(o.engine_alias)();
            o.diagnostic="Independent scalar approximation of the documented factory shape";
        }else{o.origin=FormOrigin::PortFactoryUnavailable;o.diagnostic="Original form semantics not implemented";}
        out.emplace(o.number,std::move(o));
    }
    return out;
}
NativeForms decode_native_forms(const gma2::Container& source){
    NativeForms out;
    try{
        const auto v=gma2::parse_header(source.bytes);
        if(v.legacy_encoding||v.major!=3||v.minor!=9||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38))){
            form_diagnostic(out,"Native Forms version unverified");return out;
        }
        const auto roots=gma2::index_show_roots(source);const R* root=nullptr;
        for(const auto& r:roots)if(r.class_id==77){if(root){form_diagnostic(out,"Duplicate native Forms pool");return out;}root=&r;}
        if(!root){form_diagnostic(out,"Native Forms pool absent; inventory unknown");return out;}
        FormReader rd(source);auto slots=rd.children(*root,24,FormStore::kMaxSlots);
        if(!slots){form_diagnostic(out,"Native Forms slot framing unverified");return out;}
        out.pool_complete=true;std::size_t points_total=0;
        for(std::size_t i=0;i<slots->size();++i){
            const auto& r=(*slots)[i];if(!r.class_id)continue;
            FormObject o;o.number=static_cast<int>(i+1);o.origin=FormOrigin::NativeUnavailable;
            bool exact=false,analytic_header=false;
            if(r.class_id==78){
                if(auto name=rd.name(r,32)){
                    o.name=std::move(*name);const auto base=36+o.name.size();
                    if(rd.eq(r,base,4)&&rd.eq(r,base+8,0)&&rd.eq(r,base+12,0)){
                        auto curves=rd.children(r,base+16,64);
                        if(curves){
                            exact=true;analytic_header=rd.eq(r,base+4,0);
                            for(const auto& c:*curves){
                                auto g=native_graph(rd,c);
                                if(!g||points_total+g->points.size()>262144){exact=false;continue;}
                                points_total+=g->points.size();o.native_graphs.push_back(std::move(*g));
                            }
                        }
                    }
                }
                if(exact&&analytic_header&&i<stock.size()&&stock[i].approximation&&o.name==stock[i].name&&
                   o.native_graphs.size()==1&&stock_analytic_shape(o.number,o.native_graphs.front())){
                    o.origin=FormOrigin::NativeFactoryApproximation;o.engine_alias=stock[i].approximation;
                    o.curve=curve_for_form(o.engine_alias)();
                    o.diagnostic="Controlled factory point shape matched; local scalar approximation, native interpolation/lock not decoded";
                }else o.diagnostic=exact?"Native point geometry retained; original evaluator not verified":"Native Form graph framing/variant incomplete";
            }else{
                out.pool_complete=false;o.diagnostic="Native Form pool slot class unverified";
            }
            if(!o.valid()){
                o.origin=FormOrigin::NativeUnavailable;o.curve.clear();o.engine_alias.clear();o.native_graphs.clear();
                o.diagnostic="Native Form model validation refused";
            }
            if(o.available())++out.approximated;else ++out.unavailable;
            if(out.diagnostics.size()<4096)form_diagnostic(out,"Form "+std::to_string(o.number)+": "+o.diagnostic);
            out.objects.emplace(o.number,std::move(o));
        }
    }catch(const std::exception&){out.pool_complete=false;form_diagnostic(out,"Native Forms container unavailable");}
    return out;
}

} // namespace gma2port

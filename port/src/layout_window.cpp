#include "gma2port/layout_window.hpp"
#include "gma2port/console.hpp"
#include "gma2port/image_pool.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace gma2port {
namespace {
constexpr double kCoordLimit=1000000.0,kMinExtent=.01,kMaxExtent=100000.0,kMinZoom=.0000001,kMaxZoom=100.0;
constexpr bool slot(int n){return n>0&&n<=LayoutStore::kMaxLayouts;}
bool coord(double v){return std::isfinite(v)&&std::abs(v)<=kCoordLimit;}
bool extent(double v){return std::isfinite(v)&&v>=kMinExtent&&v<=kMaxExtent;}
bool valid_string(const std::string& value,std::size_t max=256){
    return value.size()<=max&&std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32&&c!=127;});
}
LayoutResult no(std::string why){return {false,std::move(why)};}
LayoutResult yes(std::string why={}){return {true,std::move(why)};}
LayoutWindowAction action(const LayoutResult& result){return {true,result.ok,result.message};}
bool editable(const LayoutObject& o){return o.completeness==LayoutCompleteness::Complete;}
bool member(const LayoutElement& e){return e.kind==LayoutElementKind::Fixture||e.kind==LayoutElementKind::RawChannel;}
// A World is a programmer access scope, not a destructive Layout edit.
// Keep the original transform/decoration geometry; only resolved permitted
// fixture members participate in rendering, hit and lasso. Unresolved/raw
// references cannot be guessed under a restricted or unavailable scope.
bool world_layout_visible(const std::optional<WorldAccessPolicy>& world,const LayoutElement& e){
    if(world&&world->unrestricted())return true;
    if(e.kind==LayoutElementKind::RawChannel||e.kind==LayoutElementKind::Unresolved)return false;
    if(e.kind!=LayoutElementKind::Fixture)return true;
    return world&&world->definition.attributes.all&&world->fixture_visible(e.target).value_or(false);
}
std::optional<std::uint32_t> world_layout_hit(const LayoutObject& o,const LayoutTransform& tr,int x,int y,const std::optional<WorldAccessPolicy>& world){
    if(!tr.canvas.contains(x,y))return {};
    for(auto it=o.elements.rbegin();it!=o.elements.rend();++it)
        if(world_layout_visible(world,*it)&&tr.project(*it).contains(x,y))return it->element_id;
    return {};
}

const LayoutElement* element(const LayoutObject& o,std::uint32_t id){
    auto it=std::find_if(o.elements.begin(),o.elements.end(),[&](const auto& e){return e.element_id==id;});
    return it==o.elements.end()?nullptr:&*it;
}
std::optional<std::uint32_t> next_id(const LayoutObject& o){
    std::uint32_t max=0;
    for(const auto& e:o.elements)max=std::max(max,e.element_id);
    if(max==std::numeric_limits<std::uint32_t>::max())return {};
    return max+1;
}
bool ids_valid(const LayoutObject& o,const std::vector<std::uint32_t>& ids){
    std::set<std::uint32_t> seen;
    return !ids.empty()&&std::all_of(ids.begin(),ids.end(),[&](auto id){return seen.insert(id).second&&element(o,id);});
}
double snapped(double value,double step){return std::round(value/step)*step;}
Rect intersect(Rect a,Rect b){
    int x=std::max(a.x,b.x),y=std::max(a.y,b.y),r=std::min(a.x+a.w,b.x+b.w),d=std::min(a.y+a.h,b.y+b.h);
    return {x,y,std::max(0,r-x),std::max(0,d-y)};
}
Rect drag_box(int x1,int y1,int x2,int y2){return {std::min(x1,x2),std::min(y1,y2),std::abs(x2-x1)+1,std::abs(y2-y1)+1};}
bool overlaps(Rect a,Rect b){return !intersect(a,b).empty();}
std::vector<std::uint32_t> world_layout_lasso(const LayoutObject& o,const LayoutTransform& tr,Rect box,const std::optional<WorldAccessPolicy>& world){
    std::vector<std::uint32_t> ids;box=intersect(box,tr.canvas);if(box.empty())return ids;
    for(const auto& e:o.elements)if(world_layout_visible(world,e)&&overlaps(tr.project(e),box))ids.push_back(e.element_id);
    return ids;
}

int px(double n){return static_cast<int>(std::lround(std::clamp(n,-100000000.0,100000000.0)));}
void tile(Surface& s,const Theme& t,Rect r,const std::string& label,bool active=false){
    if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,active?t.tab_selected:t.panel_dark);
    s.frame_rect(r.x,r.y,r.w,r.h,active?t.accent:t.frame);
    if(r.h>=12&&r.w>=15){
        std::string text=label;
        while(!text.empty()&&Surface::text_width(text,1)>r.w-4)text.pop_back();
        if(!text.empty())s.text_centered(r.x,r.y+(r.h-7)/2,r.w,text,active?t.accent:t.text,1);
    }
}
void clipped_text(Surface& s,Rect r,const std::string& label,std::uint32_t rgb){
    if(r.h<8||r.w<6)return;
    std::string text=label;
    while(!text.empty()&&Surface::text_width(text,1)>r.w)text.pop_back();
    if(!text.empty())s.text_centered(r.x,r.y+(r.h-7)/2,r.w,text,rgb,1);
}
std::string member_label(const LayoutElement& e,const PatchTable& patch){
    if(e.display_id>0)return std::to_string(e.display_id);
    if(e.kind==LayoutElementKind::Fixture)if(auto p=patch.find(e.target);p&&p->fixture_id>0)return std::to_string(p->fixture_id);
    return std::to_string(e.target);
}
bool programmer_selected(const Programmer* p,const LayoutElement& e){
    if(!p||!member(e))return false;
    const auto kind=e.kind==LayoutElementKind::Fixture?ObjectKind::Fixture:ObjectKind::Channel;
    return p->selection_kind()==kind&&std::find(p->selection().begin(),p->selection().end(),e.target)!=p->selection().end();
}
using DmxCache=std::map<std::uint16_t,std::vector<std::uint8_t>>;
const std::vector<std::uint8_t>& frame_of(const Console& c,DmxCache& cache,std::uint16_t universe){
    auto it=cache.find(universe);if(it==cache.end())it=cache.emplace(universe,c.dmx_frame(universe)).first;
    return it->second;
}
std::optional<double> level(const Console& c,const LayoutElement& e,DmxCache& cache){
    if(e.kind==LayoutElementKind::Fixture){
        if(const auto* entry=c.patch().find(e.target)){
            const auto mapping=resolve_dimmer(c.patch(),e.target);
            if(mapping.kind==DimmerKind::Unavailable)return {};
            if(mapping.kind==DimmerKind::Physical){
                // Native cues can store a raw DMX override independently of
                // the Fixture output map; neither programmer nor pre-master
                // fixture percentages are a truthful DMX-layer gauge.
                const auto& raw=frame_of(c,cache,entry->universe);
                const auto byte_at=[&](int offset)->std::optional<unsigned>{
                    if(offset<0||offset>=entry->footprint||entry->address==0)return {};
                    const auto i=static_cast<std::size_t>(entry->address-1)+static_cast<std::size_t>(offset);
                    if(i>=raw.size())return {};
                    return raw[i];
                };
                auto coarse=byte_at(mapping.offset);if(!coarse)return {};
                double value=*coarse,denom=255;
                if(mapping.fine_offset>=0){
                    if(mapping.fine_offset==mapping.offset)return {};
                    auto fine=byte_at(mapping.fine_offset);if(!fine)return {};
                    value=value*256+*fine;denom=denom*256+255;
                }
                if(mapping.ultra_offset>=0){
                    if(mapping.fine_offset<0||mapping.ultra_offset==mapping.offset||mapping.ultra_offset==mapping.fine_offset)return {};
                    auto ultra=byte_at(mapping.ultra_offset);if(!ultra)return {};
                    value=value*256+*ultra;denom=denom*256+255;
                }
                return value*100/denom;
            }
        }
        // Virtual intensity or the existing local no-patch simulation. The
        // actual effective model value is not a fabricated default level.
        if(auto at=c.output_values().find(e.target);at!=c.output_values().end()&&std::isfinite(at->second))return std::clamp(at->second,0.0,100.0);
        return {};
    }
    if(e.kind==LayoutElementKind::RawChannel&&e.target>0){
        const auto& raw=frame_of(c,cache,1);
        if(static_cast<std::size_t>(e.target)<=raw.size())return static_cast<double>(raw[static_cast<std::size_t>(e.target-1)])*100.0/255.0;
    }
    return {};
}
void sync_layout(LayoutViewState& st,const LayoutStore& store){
    const int n=layout_view_number(store,st);
    if(n!=st.bound_layout){if(st.bound_layout!=0)st.settings.auto_fit=true;st.bound_layout=n;st.setup_selection.clear();st.drag=LayoutDragMode::None;st.pending_image_slot=0;st.pending_image_asset.reset();}
    if(st.bound_revision!=store.revision()){st.setup_selection.clear();st.bound_revision=store.revision();st.pending_image_slot=0;st.pending_image_asset.reset();}
    if(const auto* o=store.find(n)){
        std::erase_if(st.setup_selection,[&](auto id){return !element(*o,id);});
        if(!editable(*o))st.setup=false;
    }else{st.setup_selection.clear();st.setup=false;}
}
void commit_camera(LayoutViewState& st,const LayoutTransform& tr){
    st.settings.auto_fit=false;
    st.settings.center_x=std::clamp(tr.center_x,-kCoordLimit,kCoordLimit);
    st.settings.center_y=std::clamp(tr.center_y,-kCoordLimit,kCoordLimit);
    st.settings.zoom=std::clamp(tr.pixels_per_unit/std::max(1,std::min(tr.canvas.w,tr.canvas.h)),kMinZoom,kMaxZoom);
}
LayoutResult select_members(Console& c,Programmer& p,const LayoutObject& o,const std::vector<std::uint32_t>& ids,bool additive,bool toggle_single){
    ObjectKind kind=ObjectKind::None;
    std::vector<int> targets;
    for(auto id:ids){
        const auto* e=element(o,id);
        if(!e||e->kind==LayoutElementKind::Unresolved)return no("Layout: selection includes unresolved native element");
        if(!member(*e))continue;
        const auto this_kind=e->kind==LayoutElementKind::Fixture?ObjectKind::Fixture:ObjectKind::Channel;
        if(e->kind==LayoutElementKind::RawChannel&&c.patch().has_authored_channel_ids())
            return no("Layout: raw channel target conflicts with authored logical Channel namespace");
        if(kind!=ObjectKind::None&&kind!=this_kind)return no("Layout: mixed Fixture/raw Channel selection unavailable");
        kind=this_kind;
        if(std::find(targets.begin(),targets.end(),e->target)==targets.end())targets.push_back(e->target);
    }
    if(targets.empty())return no("Layout: no resolved fixture or channel selected");
    if(additive&&!p.selection().empty()&&p.selection_kind()!=kind)
        return no("Layout: mixed selection namespace unavailable");
    std::vector<int> ordered=additive?p.selection():std::vector<int>{};
    for(int id:targets){
        auto it=std::find(ordered.begin(),ordered.end(),id);
        if(it==ordered.end())ordered.push_back(id);
        else if(additive&&toggle_single&&targets.size()==1)ordered.erase(it);
    }
    Command cmd;cmd.kind=CommandKind::Select;cmd.target.kind=kind;
    for(int id:ordered)cmd.target.ranges.push_back({id,id});
    // Same command path as fixture/channel sheets. Never send or tick output.
    Programmer candidate=p;
    const auto result=c.apply_programmer(cmd,candidate);
    if(!result.ok)return no(result.message);
    const auto validation=validate_imported_levels(c.patch(),candidate.output_values(),candidate.output_attributes());
    if(!validation.empty())return no(validation);
    const auto applied=c.apply(cmd,candidate);
    if(!applied.ok)return no(applied.message);
    p=std::move(candidate);
    return yes(result.message);
}
std::vector<int> link_ids(const LayoutStore& store){
    std::vector<int> ids{0};
    for(const auto& [n,o]:store.objects()){(void)o;ids.push_back(n);}
    return ids;
}
void setup_pick(LayoutViewState& st,const std::vector<std::uint32_t>& ids,bool additive,bool single){
    if(!additive)st.setup_selection.clear();
    for(auto id:ids){
        auto it=std::find(st.setup_selection.begin(),st.setup_selection.end(),id);
        if(it==st.setup_selection.end())st.setup_selection.push_back(id);
        else if(additive&&single)st.setup_selection.erase(it);
    }
}
LayoutResult bounded_selection_object(const LayoutObject& o,std::vector<LayoutElement>& elements,
                                      const std::vector<std::uint32_t>& ids,double dx,double dy,bool resize){
    if(!editable(o))return no("Layout data incomplete; editing refused");
    if(!ids_valid(o,ids)||!coord(dx)||!coord(dy))return no("Layout: invalid element selection or transform");
    const auto* first=element(o,ids.front());
    if(o.snap){
        // Move all selected elements by one common snapped translation so
        // their relative geometry is not changed by individual rounding.
        const double a=resize?first->width:first->x,b=resize?first->height:first->y;
        if(dx!=0)dx=snapped(a+dx,o.snap_x)-a;
        if(dy!=0)dy=snapped(b+dy,o.snap_y)-b;
    }
    elements=o.elements;
    for(auto& e:elements)if(std::find(ids.begin(),ids.end(),e.element_id)!=ids.end()){
        if(resize){e.width+=dx;e.height+=dy;}else{e.x+=dx;e.y+=dy;}
        if(!e.valid())return no("Layout: transform exceeds safe bounds");
    }
    return yes();
}
struct StoreDialog {Rect box,merge,overwrite,cancel;};
StoreDialog store_dialog(Rect body){
    StoreDialog l;const int w=std::min(360,body.w-8),h=std::min(95,body.h-8);
    if(w<90||h<50)return l;
    l.box={body.x+(body.w-w)/2,body.y+(body.h-h)/2,w,h};
    const int row=l.box.y+h/2;
    l.merge={l.box.x+4,row,w/3-6,h/2-4};
    l.overwrite={l.box.x+w/3+2,row,w/3-4,h/2-4};
    l.cancel={l.box.x+2*w/3+1,row,w-w*2/3-5,h/2-4};
    return l;
}
enum class LayoutImagePaint {Unavailable,Painted,Reduced,Budget};
LayoutImagePaint draw_layout_image(Surface& s,Rect projected,Rect clip,const ImageAsset& image,std::size_t& budget){
    if(!image.width||!image.height||image.width>kImageMaxDimension||image.height>kImageMaxDimension||
       static_cast<std::size_t>(image.width)*image.height>kImageMaxPixels||
       image.rgba.size()!=static_cast<std::size_t>(image.width)*image.height*4||projected.empty())return LayoutImagePaint::Unavailable;
    const double scale=std::min(static_cast<double>(projected.w)/image.width,static_cast<double>(projected.h)/image.height);
    const int w=std::max(1,px(image.width*scale)),h=std::max(1,px(image.height*scale));
    const Rect dest{projected.x+(projected.w-w)/2,projected.y+(projected.h-h)/2,w,h};
    const auto visible=intersect(dest,clip);
    if(visible.empty())return LayoutImagePaint::Painted;
    if(!budget)return LayoutImagePaint::Budget;
    const auto area=static_cast<std::size_t>(visible.w)*static_cast<std::size_t>(visible.h);
    int step=1;
    if(area>budget)step=std::max(2,static_cast<int>(std::ceil(std::sqrt(static_cast<double>(area)/budget))));
    const auto samples=[&](){return static_cast<std::size_t>((visible.w+step-1)/step)*static_cast<std::size_t>((visible.h+step-1)/step);};
    while(samples()>budget)++step;
    budget-=samples();
    for(int y=visible.y;y<visible.y+visible.h;y+=step)for(int x=visible.x;x<visible.x+visible.w;x+=step){
        const auto sx=std::min(image.width-1,static_cast<unsigned>((static_cast<std::int64_t>(x-dest.x)*image.width)/w));
        const auto sy=std::min(image.height-1,static_cast<unsigned>((static_cast<std::int64_t>(y-dest.y)*image.height)/h));
        const auto i=(static_cast<std::size_t>(sy)*image.width+sx)*4;
        const auto alpha=static_cast<unsigned>(image.rgba[i+3]);const auto r=static_cast<unsigned>(image.rgba[i])*alpha/255,g=static_cast<unsigned>(image.rgba[i+1])*alpha/255,b=static_cast<unsigned>(image.rgba[i+2])*alpha/255;
        const auto color=(r<<16)|(g<<8)|b;
        if(step==1)s.set(x,y,color);else s.fill_rect(x,y,std::min(step,visible.x+visible.w-x),std::min(step,visible.y+visible.h-y),color);
    }
    return step==1?LayoutImagePaint::Painted:LayoutImagePaint::Reduced;
}

}

bool LayoutElement::valid()const{
    if(!element_id||!coord(x)||!coord(y)||!extent(width)||!extent(height)||
       fill>0xffffffu||outline>0xffffffu||text_color>0xffffffu||display_id<0||!valid_string(label))return false;
    switch(kind){
        case LayoutElementKind::Fixture:return target>0;
        case LayoutElementKind::RawChannel:return target>=1&&target<=512;
        case LayoutElementKind::Rectangle:case LayoutElementKind::Text:return target==0;
        case LayoutElementKind::Unresolved:return target==0&&!label.empty();
        case LayoutElementKind::Image:return target>0&&target<=static_cast<int>(ImagePoolStore::max_objects)&&display_id==0;
    }
    return false;
}
bool LayoutObject::valid()const{
    if(!slot(number)||!valid_string(name)||background>0xffffffu||
       !extent(grid_x)||!extent(grid_y)||!extent(snap_x)||!extent(snap_y)||
       elements.size()>LayoutStore::kMaxElements||unknown_items>1000000||!valid_string(diagnostic,512))return false;
    if(completeness!=LayoutCompleteness::Complete&&completeness!=LayoutCompleteness::Partial&&completeness!=LayoutCompleteness::Unavailable)return false;
    if(completeness==LayoutCompleteness::Complete&&(unknown_items||!diagnostic.empty()))return false;
    if(completeness!=LayoutCompleteness::Complete&&diagnostic.empty())return false;
    if(completeness==LayoutCompleteness::Unavailable&&!elements.empty())return false;
    std::set<std::uint32_t> keys;std::set<std::pair<LayoutElementKind,int>> refs;
    for(const auto& e:elements){
        if(!e.valid()||!keys.insert(e.element_id).second)return false;
        if(member(e)&&!refs.emplace(e.kind,e.target).second)return false;
        if(e.kind==LayoutElementKind::Unresolved&&completeness==LayoutCompleteness::Complete)return false;
    }
    return true;
}
const LayoutObject* LayoutStore::find(int n)const{
    auto it=objects_.find(n);return it==objects_.end()?nullptr:&it->second;
}
LayoutResult LayoutStore::replace(std::map<int,LayoutObject> objects,int selected,bool complete){
    std::size_t total=0;
    for(const auto& [id,o]:objects){
        if(id!=o.number||!o.valid())return no("Layout: invalid imported object");
        total+=o.elements.size();if(total>262144)return no("Layout: show geometry budget exceeded");
    }
    if(selected!=0&&!objects.count(selected))return no("Layout: selected slot not imported");
    objects_=std::move(objects);selected_=selected;pool_complete_=complete;++revision_;return yes("Layout pool replaced");
}
LayoutResult LayoutStore::select(int n){
    if(!find(n))return no(pool_complete_?"Layout slot empty":"Layout slot unavailable; native pool incomplete");
    if(selected_!=n){selected_=n;++revision_;}
    return yes("Layout "+std::to_string(n)+" selected");
}
LayoutResult LayoutStore::store(int n,const Programmer& p,const PatchTable& patch,LayoutStoreMethod method){
    if(!slot(n))return no("Layout: invalid pool slot");
    if(p.selection().empty()||(p.selection_kind()!=ObjectKind::Fixture&&p.selection_kind()!=ObjectKind::Channel))
        return no("Layout: select fixtures or channels first");
    if(p.selection_kind()==ObjectKind::Channel&&patch.has_authored_channel_ids())
        return no("Layout: unresolved raw Channel namespace");
    const auto* prior=find(n);
    if(!prior&&!pool_complete_)return no("Layout: cannot prove native destination slot empty");
    if(prior&&!editable(*prior))return no("Layout: native contents incomplete; no overwrite/merge");
    if(prior&&method==LayoutStoreMethod::CreateOnly)return no("Layout exists: choose Merge or Overwrite");
    LayoutObject candidate;
    candidate.number=n;
    if(prior){
        candidate=*prior;
        if(method==LayoutStoreMethod::Overwrite)candidate.elements.clear();
    }
    const auto kind=p.selection_kind()==ObjectKind::Fixture?LayoutElementKind::Fixture:LayoutElementKind::RawChannel;
    double x=0;
    if(!candidate.elements.empty()){
        for(const auto& e:candidate.elements)x=std::max(x,e.x+e.width/2+.5);
        if(candidate.snap)x=std::ceil(x/candidate.snap_x)*candidate.snap_x;
    }
    std::set<int> present;
    for(const auto& e:candidate.elements)if(e.kind==kind)present.insert(e.target);
    std::size_t added=0;
    for(int id:p.selection()){
        if(!present.insert(id).second)continue;
        if(candidate.elements.size()>=kMaxElements)return no("Layout: too many elements");
        const auto key=next_id(candidate);if(!key)return no("Layout: element ID limit");
        LayoutElement e;e.element_id=*key;e.kind=kind;e.target=id;e.x=x;
        if(kind==LayoutElementKind::Fixture)if(auto pe=patch.find(id);pe&&pe->fixture_id<=static_cast<unsigned>(std::numeric_limits<int>::max()))e.display_id=static_cast<int>(pe->fixture_id);
        if(!e.valid())return no("Layout: invalid member or coordinates");
        candidate.elements.push_back(std::move(e));x+=1;++added;
    }
    if(!candidate.valid())return no("Layout: invalid new layout");
    std::size_t total=candidate.elements.size();
    for(const auto& [id,o]:objects_)if(id!=n)total+=o.elements.size();
    if(total>262144)return no("Layout: show geometry budget exceeded");
    objects_.insert_or_assign(n,std::move(candidate));++revision_;
    return yes("Layout "+std::to_string(n)+": "+std::to_string(added)+" new member(s)");
}
LayoutResult LayoutStore::erase(int n){
    const auto* o=find(n);if(!o)return no("Layout slot absent");
    if(!editable(*o))return no("Layout incomplete; refusing to discard native contents");
    objects_.erase(n);if(selected_==n)selected_=0;++revision_;return yes("Layout deleted");
}
LayoutResult LayoutStore::copy(int from,int to,bool move){
    const auto* source=find(from);if(!source||!editable(*source))return no("Layout source absent or incomplete");
    if(!slot(to))return no("Layout: invalid destination");
    if(from==to)return yes("Layout unchanged");
    if(find(to)||!pool_complete_)return no("Layout: destination not confirmed empty");
    LayoutObject target=*source;target.number=to;
    std::size_t total=target.elements.size();for(const auto& [id,o]:objects_)if(!move||id!=from)total+=o.elements.size();
    if(total>262144)return no("Layout: show geometry budget exceeded");
    objects_.emplace(to,std::move(target));
    if(move){objects_.erase(from);if(selected_==from)selected_=to;}
    ++revision_;return yes(move?"Layout moved":"Layout copied");
}
LayoutResult LayoutStore::label(int n,std::string name){
    auto it=objects_.find(n);if(it==objects_.end()||!editable(it->second)||!valid_string(name))return no("Layout: cannot label object");
    it->second.name=std::move(name);++revision_;return yes("Layout label set");
}
LayoutResult LayoutStore::insert_element(int n,LayoutElement e){
    auto it=objects_.find(n);if(it==objects_.end()||!editable(it->second))return no("Layout unavailable or incomplete");
    if(it->second.elements.size()>=kMaxElements||e.kind==LayoutElementKind::Unresolved)return no("Layout: unsupported or too many elements");
    std::size_t total=0;for(const auto& [id,o]:objects_){(void)id;total+=o.elements.size();}
    if(total>=262144)return no("Layout: show geometry budget exceeded");
    auto candidate=it->second;auto id=next_id(candidate);if(!id)return no("Layout: element ID limit");
    e.element_id=*id;if(!e.valid())return no("Layout: invalid element");
    candidate.elements.push_back(std::move(e));if(!candidate.valid())return no("Layout: duplicate member or invalid element");
    it->second=std::move(candidate);++revision_;return yes("Layout element added");
}
LayoutResult LayoutStore::move_elements(int n,const std::vector<std::uint32_t>& ids,double dx,double dy){
    auto it=objects_.find(n);if(it==objects_.end())return no("Layout absent");
    std::vector<LayoutElement> candidate;
    auto r=bounded_selection_object(it->second,candidate,ids,dx,dy,false);if(!r.ok)return r;
    it->second.elements=std::move(candidate);++revision_;return yes("Layout position updated");
}
LayoutResult LayoutStore::resize_elements(int n,const std::vector<std::uint32_t>& ids,double dw,double dh){
    auto it=objects_.find(n);if(it==objects_.end())return no("Layout absent");
    std::vector<LayoutElement> candidate;
    auto r=bounded_selection_object(it->second,candidate,ids,dw,dh,true);if(!r.ok)return r;
    it->second.elements=std::move(candidate);++revision_;return yes("Layout size updated");
}
LayoutResult LayoutStore::erase_elements(int n,const std::vector<std::uint32_t>& ids){
    auto it=objects_.find(n);if(it==objects_.end()||!editable(it->second)||!ids_valid(it->second,ids))return no("Layout: invalid or unavailable elements");
    std::erase_if(it->second.elements,[&](const auto& e){return std::find(ids.begin(),ids.end(),e.element_id)!=ids.end();});
    ++revision_;return yes("Layout elements deleted");
}

bool LayoutViewSettings::valid()const{
    return linked_layout>=-1&&linked_layout<=LayoutStore::kMaxLayouts&&coord(center_x)&&coord(center_y)&&
        std::isfinite(zoom)&&zoom>=kMinZoom&&zoom<=kMaxZoom&&(tool==LayoutTool::Select||tool==LayoutTool::Move);
}
void LayoutViewState::cancel_transient(){
    setup=false;link_menu=false;link_scroll=0;bound_layout=0;bound_revision=0;setup_selection.clear();drag=LayoutDragMode::None;hit_at_press.reset();pending_image_slot=0;pending_image_asset.reset();
}
LayoutWindowGeometry layout_window_geometry(Rect frame,const LayoutViewState& st){
    LayoutWindowGeometry g;g.frame=frame;if(frame.w<20||frame.h<28)return g;
    const int th=std::min(32,std::max(18,frame.w/18));
    g.title={frame.x,frame.y,frame.w,th};
    // Original control order established by the synthetic native Layout View.
    // The title and controls remain separate from the real object canvas.
    const int title_w=std::max(1,frame.w/5),rest=frame.w-title_w;
    std::array<Rect*,7> buttons{&g.layer_label,&g.edit,&g.frame_tool,&g.move_select,&g.zoom_fit,&g.setup,&g.link};
    for(std::size_t i=0;i<buttons.size();++i){
        const int left=frame.x+title_w+static_cast<int>(i)*rest/7;
        const int right=frame.x+title_w+static_cast<int>(i+1)*rest/7;
        *buttons[i]={left,frame.y,right-left,th};
    }
    const int sh=std::min(16,std::max(10,frame.h/10));
    const int zw=std::min(25,std::max(14,frame.w/30));
    g.canvas={frame.x+1,frame.y+th+1,frame.w-zw-3,std::max(0,frame.h-th-sh-2)};
    g.notice={frame.x+1,frame.y+frame.h-sh,frame.w-zw-2,sh};
    g.zoom_bar={frame.x+frame.w-zw,frame.y+th,zw,frame.h-th};
    const int zh=std::min(zw,std::max(1,g.zoom_bar.h/2));
    g.zoom_in={g.zoom_bar.x,g.zoom_bar.y+g.zoom_bar.h-2*zh,g.zoom_bar.w,zh};
    g.zoom_out={g.zoom_bar.x,g.zoom_bar.y+g.zoom_bar.h-zh,g.zoom_bar.w,zh};
    if(st.link_menu){
        int mw=std::min(200,frame.w-4),mh=std::min(240,frame.h-th-5);
        if(mw>15&&mh>=g.menu_row_height){
            g.menu={frame.x+frame.w-mw-2,frame.y+th+2,mw,mh};
            g.menu_rows={g.menu.x+1,g.menu.y+1,g.menu.w-2,g.menu.h-2};
        }
    }
    return g;
}
int layout_view_number(const LayoutStore& store,const LayoutViewState& st){
    if(st.settings.linked_layout<0)return 0;
    return st.settings.linked_layout>0?st.settings.linked_layout:store.selected();
}
std::pair<double,double> LayoutTransform::world(int x,int y)const{
    // Original confirmed x increasing to the right. We use Cartesian y↑,
    // a documented local convention until asymmetric native evidence arrives.
    return {center_x+(x-(canvas.x+canvas.w*.5))/pixels_per_unit,
            center_y-((y-(canvas.y+canvas.h*.5))/pixels_per_unit)};
}
Rect LayoutTransform::project(const LayoutElement& e)const{
    const double cx=canvas.x+canvas.w*.5+(e.x-center_x)*pixels_per_unit;
    const double cy=canvas.y+canvas.h*.5-(e.y-center_y)*pixels_per_unit;
    const int x=px(cx-e.width*pixels_per_unit*.5),y=px(cy-e.height*pixels_per_unit*.5);
    const int r=px(cx+e.width*pixels_per_unit*.5),b=px(cy+e.height*pixels_per_unit*.5);
    return {x,y,std::max(1,r-x),std::max(1,b-y)};
}
LayoutTransform layout_transform(Rect canvas,const LayoutObject* o,const LayoutViewSettings& settings){
    const LayoutViewSettings st=settings.valid()?settings:LayoutViewSettings{};
    const int shorter=std::max(1,std::min(canvas.w,canvas.h));
    LayoutTransform tr{canvas,st.center_x,st.center_y,st.zoom*shorter};
    if(!st.auto_fit)return tr;
    tr.center_x=tr.center_y=0;tr.pixels_per_unit=static_cast<double>(shorter)/6;
    if(o&&!o->elements.empty()){
        const auto& first=o->elements.front();
        double min_x=first.x-first.width*.5,max_x=first.x+first.width*.5;
        double min_y=first.y-first.height*.5,max_y=first.y+first.height*.5;
        for(const auto& e:o->elements){
            min_x=std::min(min_x,e.x-e.width*.5);max_x=std::max(max_x,e.x+e.width*.5);
            min_y=std::min(min_y,e.y-e.height*.5);max_y=std::max(max_y,e.y+e.height*.5);
        }
        tr.center_x=(min_x+max_x)*.5;tr.center_y=(min_y+max_y)*.5;
        const double wx=std::max(1.0,max_x-min_x),wy=std::max(1.0,max_y-min_y);
        tr.pixels_per_unit=std::min(canvas.w*.8/wx,canvas.h*.8/wy);
    }
    tr.pixels_per_unit=std::clamp(tr.pixels_per_unit,kMinZoom*shorter,kMaxZoom*shorter);
    return tr;
}
std::optional<std::uint32_t> layout_hit(const LayoutObject& o,const LayoutTransform& tr,int x,int y){
    if(!tr.canvas.contains(x,y))return {};
    for(auto it=o.elements.rbegin();it!=o.elements.rend();++it)if(tr.project(*it).contains(x,y))return it->element_id;
    return {};
}
std::vector<std::uint32_t> layout_lasso(const LayoutObject& o,const LayoutTransform& tr,Rect box){
    std::vector<std::uint32_t> ids;
    box=intersect(box,tr.canvas);if(box.empty())return ids;
    for(const auto& e:o.elements)if(overlaps(tr.project(e),box))ids.push_back(e.element_id);
    return ids;
}
std::optional<double> layout_element_intensity(const Console& c,const LayoutElement& e){
    if(!world_layout_visible(c.programming_world_policy(),e))return {};
    DmxCache cache;return level(c,e,cache);
}

LayoutWindowAction layout_view_pointer(LayoutStore& store,Console& console,Programmer& p,LayoutViewState& st,Rect frame,
                                       LayoutPointerPhase phase,int x,int y,int button,bool additive,const ImagePoolStore* images){
    const auto g=layout_window_geometry(frame,st);
    const int n=layout_view_number(store,st);
    const auto world=console.programming_world_policy();
    const auto mutation_error=console.programming_access_guard(ProgrammingAccessRoute::LayoutMutation);
    if(!mutation_error.empty()&&(st.setup||st.pending_image_slot||st.drag==LayoutDragMode::SetupMove)){
        st.cancel_transient();
        if(phase==LayoutPointerPhase::Motion||phase==LayoutPointerPhase::Release)return {true,false,mutation_error};
    }
    // Stale cross-host edit (selection changed, object replaced, etc.): cancel
    // captured gesture rather than applying it to a different object.
    if(st.drag!=LayoutDragMode::None&&(st.drag_layout!=n||st.drag_revision!=store.revision())){
        st.drag=LayoutDragMode::None;sync_layout(st,store);
        return {true,false,"Layout changed during gesture; no edit applied"};
    }
    const bool stale_image=st.pending_image_slot&&(st.bound_layout!=n||st.bound_revision!=store.revision());
    sync_layout(st,store);
    if(stale_image&&phase==LayoutPointerPhase::Press)return {true,false,"Layout changed; image placement canceled"};
    const auto* o=store.find(n);
    const auto tr=layout_transform(g.canvas,o,st.settings);
    const LayoutWindowAction consumed{true,true,{}};
    auto zoom=[&](double factor,int mx,int my){
        if(g.canvas.empty())return;
        const int shorter=std::max(1,std::min(g.canvas.w,g.canvas.h));
        const auto [wx,wy]=tr.world(mx,my);
        LayoutTransform next=tr;
        next.pixels_per_unit=std::clamp(tr.pixels_per_unit*factor,kMinZoom*shorter,kMaxZoom*shorter);
        next.center_x=wx-(mx-(g.canvas.x+g.canvas.w*.5))/next.pixels_per_unit;
        next.center_y=wy+(my-(g.canvas.y+g.canvas.h*.5))/next.pixels_per_unit;
        commit_camera(st,next);
    };
    if(st.drag!=LayoutDragMode::None&&(phase==LayoutPointerPhase::Motion||phase==LayoutPointerPhase::Release)){
        st.last_x=x;st.last_y=y;
        const int dx=x-st.start_x,dy=y-st.start_y;
        if(st.drag==LayoutDragMode::Pan){
            LayoutTransform next=tr;next.center_x=st.drag_center_x-static_cast<double>(dx)/st.drag_scale;
            next.center_y=st.drag_center_y+static_cast<double>(dy)/st.drag_scale;next.pixels_per_unit=st.drag_scale;
            commit_camera(st,next);
        }
        if(phase==LayoutPointerPhase::Motion)return consumed;
        const auto mode=st.drag;st.drag=LayoutDragMode::None;
        if(mode==LayoutDragMode::Pan)return consumed;
        if(!o)return {true,false,"No Layout selected"};
        const bool dragged=std::abs(dx)>3||std::abs(dy)>3;
        if(mode==LayoutDragMode::SetupMove&&dragged){
            LayoutTransform original=tr;original.center_x=st.drag_center_x;original.center_y=st.drag_center_y;original.pixels_per_unit=st.drag_scale;
            auto r=store.move_elements(n,st.setup_selection,static_cast<double>(dx)/st.drag_scale,-static_cast<double>(dy)/st.drag_scale);
            if(r.ok){st.bound_revision=store.revision();commit_camera(st,original);}
            return action(r);
        }
        std::vector<std::uint32_t> ids;
        if(dragged)ids=world_layout_lasso(*o,tr,drag_box(st.start_x,st.start_y,x,y),world);
        else if(st.hit_at_press){const auto* pressed=element(*o,*st.hit_at_press);if(pressed&&world_layout_visible(world,*pressed))ids.push_back(*st.hit_at_press);}
        if(st.setup){
            // A setup press on an already-selected element keeps the group
            // until the release proves it was only a click (not a move).
            if(mode==LayoutDragMode::SetupMove&&!dragged&&!st.additive)setup_pick(st,ids,false,true);
            else if(mode!=LayoutDragMode::SetupMove)setup_pick(st,ids,st.additive,!dragged);
            return consumed;
        }
        if(ids.empty())return consumed; // blank canvas must not remove programmer values
        if(!dragged){const auto* e=element(*o,ids.front());if(!e||!member(*e))return {true,false,"Layout element has no resolved programmer target"};}
        return action(select_members(console,p,*o,ids,st.additive,!dragged));
    }
    if(!frame.contains(x,y))return {};
    if(st.link_menu){
        const auto ids=link_ids(store);
        const int visible=g.menu_rows.h/g.menu_row_height;
        if(phase==LayoutPointerPhase::WheelUp||phase==LayoutPointerPhase::WheelDown){
            st.link_scroll=std::clamp(st.link_scroll+(phase==LayoutPointerPhase::WheelDown?1:-1),0,std::max(0,static_cast<int>(ids.size())-visible));
            return consumed;
        }
        if(phase==LayoutPointerPhase::Press&&button==1){
            if(g.menu_rows.contains(x,y)){
                const int offset=std::clamp(st.link_scroll,0,std::max(0,static_cast<int>(ids.size())-visible));
                const auto row=static_cast<std::size_t>(offset+(y-g.menu_rows.y)/g.menu_row_height);
                if(row<ids.size()){st.settings.linked_layout=ids[row];st.settings.auto_fit=true;sync_layout(st,store);}
            }
            st.link_menu=false;
        }
        return consumed;
    }
    if(phase==LayoutPointerPhase::WheelUp||phase==LayoutPointerPhase::WheelDown){
        if(g.canvas.contains(x,y)||g.zoom_bar.contains(x,y)){
            if(!g.canvas.contains(x,y)){x=g.canvas.x+g.canvas.w/2;y=g.canvas.y+g.canvas.h/2;}
            zoom(phase==LayoutPointerPhase::WheelUp?1.25:.8,x,y);return consumed;
        }
        return {};
    }
    if(phase!=LayoutPointerPhase::Press)return {};
    if(button==1){
        if(g.link.contains(x,y)){st.pending_image_slot=0;st.pending_image_asset.reset();st.link_menu=true;st.link_scroll=0;return consumed;}
        if(g.setup.contains(x,y)){
            if(!mutation_error.empty())return {true,false,mutation_error};
            if(!o||!editable(*o))return {true,false,"Layout unavailable or incomplete; Setup refused"};
            st.setup=!st.setup;st.setup_selection.clear();st.pending_image_slot=0;st.pending_image_asset.reset();return consumed;
        }
        if(g.move_select.contains(x,y)){st.settings.tool=st.settings.tool==LayoutTool::Move?LayoutTool::Select:LayoutTool::Move;return consumed;}
        if(g.zoom_fit.contains(x,y)){st.settings.auto_fit=true;return consumed;}
        if(g.zoom_in.contains(x,y)||g.zoom_out.contains(x,y)){
            zoom(g.zoom_in.contains(x,y)?1.25:.8,g.canvas.x+g.canvas.w/2,g.canvas.y+g.canvas.h/2);return consumed;
        }
        if(g.layer_label.contains(x,y))return {true,false,"Layout: only live DMX/intensity visualization is implemented"};
        if(g.edit.contains(x,y)){
            if(!mutation_error.empty())return {true,false,mutation_error};
            if(!st.setup||!o||!editable(*o))return {true,false,"Enable Setup and select an editable Layout to place an Image"};
            if(st.pending_image_slot){st.pending_image_slot=0;st.pending_image_asset.reset();return {true,true,"Image placement canceled"};}
            const auto* im=images?images->find(images->selected()):nullptr;
            if(!im||!im->asset||!im->asset->width||!im->asset->height)return {true,false,"Select an available Image Pool object first"};
            st.pending_image_slot=im->slot;st.pending_image_asset=im->asset;
            return {true,true,"Place selected Image "+std::to_string(im->slot)+" on the Layout canvas"};
        }
        if(g.frame_tool.contains(x,y))return {true,false,"Layout: original Frame dialog is not implemented"};
    }
    if(!g.canvas.contains(x,y)||(button!=1&&button!=2))return {};
    if(st.settings.linked_layout<0)return {true,false,"Native Layout link unavailable; explicitly choose a Layout"};
    if(st.pending_image_slot&&button==1){
        const unsigned id=st.pending_image_slot;const auto asset=st.pending_image_asset;
        st.pending_image_slot=0;st.pending_image_asset.reset();
        const auto* im=images?images->find(id):nullptr;
        if(!st.setup||!o||!editable(*o)||!im||!asset||im->asset!=asset)return {true,false,"Selected Image or Layout changed; placement canceled"};
        const auto [wx,wy]=tr.world(x,y);
        LayoutElement image;image.kind=LayoutElementKind::Image;image.target=static_cast<int>(id);image.show_id=false;image.fill=0;
        image.x=o->snap?snapped(wx,o->snap_x):wx;image.y=o->snap?snapped(wy,o->snap_y):wy;
        const double ratio=static_cast<double>(asset->width)/asset->height;
        image.width=std::max(kMinExtent,std::min(1.0,ratio));image.height=std::max(kMinExtent,std::min(1.0,1.0/ratio));
        auto r=store.insert_element(n,std::move(image));if(r.ok){st.bound_revision=store.revision();st.setup_selection={store.find(n)->elements.back().element_id};commit_camera(st,tr);}
        return action(r);
    }
    st.start_x=st.last_x=x;st.start_y=st.last_y=y;st.drag_center_x=tr.center_x;st.drag_center_y=tr.center_y;
    st.drag_scale=tr.pixels_per_unit;st.drag_layout=n;st.drag_revision=store.revision();st.additive=additive;
    st.hit_at_press=o?world_layout_hit(*o,tr,x,y,world):std::nullopt;
    if(button==2||st.settings.tool==LayoutTool::Move){st.drag=LayoutDragMode::Pan;return consumed;}
    if(!o)return {true,false,store.pool_complete()?"No Layout selected":"Native Layout data unavailable"};
    if(st.setup&&st.hit_at_press&&!additive){
        if(!editable(*o))return {true,false,"Layout incomplete; Setup refused"};
        if(std::find(st.setup_selection.begin(),st.setup_selection.end(),*st.hit_at_press)==st.setup_selection.end())
            setup_pick(st,{*st.hit_at_press},false,true);
        st.drag=LayoutDragMode::SetupMove;
    }else st.drag=LayoutDragMode::SelectBox;
    return consumed;
}

void render_layout_view(Surface& s,const Theme& t,Rect frame,const LayoutStore& store,const Console& console,
                        const Programmer* p,const LayoutViewState& st,const ImagePoolStore* images){
    const auto g=layout_window_geometry(frame,st);
    if(frame.empty()||g.title.empty())return;
    s.fill_rect(frame.x,frame.y,frame.w,frame.h,t.well);s.frame_rect(frame.x,frame.y,frame.w,frame.h,t.frame);
    s.fill_rect(g.title.x,g.title.y,g.title.w,g.title.h,t.title_blue);
    const int n=layout_view_number(store,st);const auto* o=store.find(n);
    const auto world=console.programming_world_policy();
    const bool may_edit=console.programming_access_guard(ProgrammingAccessRoute::LayoutMutation).empty();
    const bool scoped=(!world||!world->unrestricted());
    Rect label={g.title.x+3,g.title.y,std::max(1,g.layer_label.x-g.title.x-5),g.title.h};
    clipped_text(s,label,o?("Layout "+std::to_string(n)+" "+o->name):"Layout View",t.title_blue_text);
    tile(s,t,g.layer_label,"DMX Layer");tile(s,t,g.edit,st.setup&&may_edit?"Place Image":"Edit",may_edit&&st.pending_image_slot!=0);tile(s,t,g.frame_tool,"Frame");
    tile(s,t,g.move_select,st.settings.tool==LayoutTool::Move?"Move":"Select");
    tile(s,t,g.zoom_fit,"Zoom Fit");tile(s,t,g.setup,"Setup",may_edit&&st.setup&&o&&editable(*o));
    tile(s,t,g.link,st.settings.linked_layout<0?"Link unavailable":st.settings.linked_layout>0?"Layout "+std::to_string(st.settings.linked_layout):"Link Selected");
    s.fill_rect(g.zoom_bar.x,g.zoom_bar.y,g.zoom_bar.w,g.zoom_bar.h,t.panel_dark);
    tile(s,t,g.zoom_in,"+");tile(s,t,g.zoom_out,"-");
    bool image_budget_limited=false;
    if(o&&!g.canvas.empty()){
        auto settings=st.settings;if(st.bound_layout!=0&&st.bound_layout!=n)settings.auto_fit=true;
        const auto tr=layout_transform(g.canvas,o,settings);
        s.fill_rect(g.canvas.x,g.canvas.y,g.canvas.w,g.canvas.h,o->background);
        if(o->marker_visible&&o->completeness!=LayoutCompleteness::Unavailable){
            const auto [lx,ty]=tr.world(g.canvas.x,g.canvas.y);
            const auto [rx,by]=tr.world(g.canvas.x+g.canvas.w,g.canvas.y+g.canvas.h);
            // Do not iterate invisible subpixel grid lines; preserve the
            // measured pitch whenever it has a drawable representation.
            if(o->grid_x*tr.pixels_per_unit>=4&&std::isfinite(lx)&&std::isfinite(rx))
                for(double wx=std::ceil(lx/o->grid_x)*o->grid_x;wx<=rx;wx+=o->grid_x){
                    const int x=px(g.canvas.x+g.canvas.w*.5+(wx-tr.center_x)*tr.pixels_per_unit);
                    if(x>=g.canvas.x&&x<g.canvas.x+g.canvas.w)s.fill_rect(x,g.canvas.y,1,g.canvas.h,0x444444);
                }
            if(o->grid_y*tr.pixels_per_unit>=4&&std::isfinite(by)&&std::isfinite(ty))
                for(double wy=std::ceil(by/o->grid_y)*o->grid_y;wy<=ty;wy+=o->grid_y){
                    const int y=px(g.canvas.y+g.canvas.h*.5-(wy-tr.center_y)*tr.pixels_per_unit);
                    if(y>=g.canvas.y&&y<g.canvas.y+g.canvas.h)s.fill_rect(g.canvas.x,y,g.canvas.w,1,0x444444);
                }
        }
        DmxCache dmx;
        std::size_t image_budget=4u*1024u*1024u;
        const bool setup_bound=may_edit&&st.bound_layout==n&&st.bound_revision==store.revision()&&st.setup;
        for(const auto& e:o->elements){
            if(!world_layout_visible(world,e))continue;
            const Rect projected=tr.project(e),r=intersect(projected,g.canvas);if(r.empty())continue;
            const bool sel=setup_bound?std::find(st.setup_selection.begin(),st.setup_selection.end(),e.element_id)!=st.setup_selection.end():programmer_selected(p,e);
            if(e.kind!=LayoutElementKind::Text)s.fill_rect(r.x,r.y,r.w,r.h,member(e)?0:e.fill);
            bool image_available=false,image_budget_skipped=false;
            if(e.kind==LayoutElementKind::Image){
                const auto* source=images?images->find(static_cast<unsigned>(e.target)):nullptr;
                if(source&&source->asset){
                    const auto painted=draw_layout_image(s,projected,g.canvas,*source->asset,image_budget);
                    image_available=painted==LayoutImagePaint::Painted||painted==LayoutImagePaint::Reduced;
                    image_budget_skipped=painted==LayoutImagePaint::Budget;
                    image_budget_limited|=image_budget_skipped||painted==LayoutImagePaint::Reduced;
                }
            }
            const auto border=sel?t.accent:((e.kind==LayoutElementKind::Unresolved||(e.kind==LayoutElementKind::Image&&!image_available))?t.accent_dark:e.outline);
            // Clip each actual edge, not the bounding intersection's outline:
            // a panned object must not acquire a false border at the viewport edge.
            for(const Rect edge:std::array<Rect,4>{{{projected.x,projected.y,projected.w,1},{projected.x,projected.y+projected.h-1,projected.w,1},{projected.x,projected.y,1,projected.h},{projected.x+projected.w-1,projected.y,1,projected.h}}}){
                const auto q=intersect(edge,g.canvas);s.fill_rect(q.x,q.y,q.w,q.h,border);
            }
            if(member(e)){
                const auto intensity=level(console,e,dmx);
                if(r.w>=15&&r.h>=25){
                    Rect gauge={projected.x+3,projected.y+13,std::clamp(projected.w/6,3,12),std::max(1,projected.h-26)};
                    const Rect visible=intersect(gauge,g.canvas);
                    if(!visible.empty()){
                        s.fill_rect(visible.x,visible.y,visible.w,visible.h,0x000000);s.frame_rect(visible.x,visible.y,visible.w,visible.h,0xb0b0b0);
                        if(intensity){const int amount=static_cast<int>(std::lround(std::max(0,gauge.h-2)*(*intensity/100)));
                            Rect fill={gauge.x+1,gauge.y+gauge.h-1-amount,std::max(0,gauge.w-2),amount};
                            fill=intersect(fill,g.canvas);s.fill_rect(fill.x,fill.y,fill.w,fill.h,sel?t.accent:0xffffff);
                        }
                    }
                    if(e.show_id)clipped_text(s,intersect({projected.x+1,projected.y+2,projected.w-2,9},g.canvas),member_label(e,console.patch()),sel?t.accent:e.text_color);
                    const std::string pct=intensity?std::to_string(static_cast<int>(std::lround(*intensity))):"?";
                    clipped_text(s,intersect({projected.x+1,projected.y+projected.h-11,projected.w-2,9},g.canvas),pct,e.text_color);
                }else if(e.show_id)clipped_text(s,r,member_label(e,console.patch()),sel?t.accent:e.text_color);
            }else if(e.kind==LayoutElementKind::Image&&!image_available)clipped_text(s,r,"Image "+std::to_string(e.target)+(image_budget_skipped?" preview budget":" unavailable"),t.accent_dark);
            else if(e.kind==LayoutElementKind::Text||e.kind==LayoutElementKind::Unresolved)clipped_text(s,r,e.label,e.kind==LayoutElementKind::Unresolved?t.accent_dark:e.text_color);
        }
        if(st.drag==LayoutDragMode::SelectBox&&st.drag_layout==n){
            auto r=intersect(drag_box(st.start_x,st.start_y,st.last_x,st.last_y),g.canvas);s.frame_rect(r.x,r.y,r.w,r.h,t.accent);
        }
        if(may_edit&&st.drag==LayoutDragMode::SetupMove&&st.drag_layout==n){
            for(auto id:st.setup_selection)if(auto e=element(*o,id)){
                auto r=tr.project(*e);r.x+=st.last_x-st.start_x;r.y+=st.last_y-st.start_y;
                r=intersect(r,g.canvas);s.frame_rect(r.x,r.y,r.w,r.h,t.accent);
            }
        }
    }
    std::string notice;
    if(st.settings.linked_layout<0)notice="Native Layout link unavailable; choose Layout";
    else if(!o)notice=store.pool_complete()?"No Layout selected":"Native Layout pool unavailable";
    else if(o->completeness!=LayoutCompleteness::Complete)notice=o->diagnostic;
    else if(!world||!world->definition.attributes.all)notice="World fixture/attribute access unavailable";
    else if(scoped)notice="Selected World: visible members only; Setup unavailable";
    else if(st.pending_image_slot)notice="Click canvas to place selected Image; Place Image again cancels";
    else if(image_budget_limited)notice="Local Image preview render budget; some pixels reduced";
    else if(st.setup)notice="Setup: select and drag elements; programmer unchanged";
    else if(o->elements.empty())notice="Empty Layout";
    clipped_text(s,g.notice,notice,(st.settings.linked_layout<0||(o&&o->completeness!=LayoutCompleteness::Complete))?t.accent_dark:t.text_dim);
    if(st.link_menu&&!g.menu.empty()){
        s.fill_rect(g.menu.x,g.menu.y,g.menu.w,g.menu.h,t.panel);s.frame_rect(g.menu.x,g.menu.y,g.menu.w,g.menu.h,t.accent_dark);
        auto ids=link_ids(store);const int rows=g.menu_rows.h/g.menu_row_height;
        const int offset=std::clamp(st.link_scroll,0,std::max(0,static_cast<int>(ids.size())-rows));
        for(int i=0;i<rows&&static_cast<std::size_t>(offset+i)<ids.size();++i){
            const int id=ids[static_cast<std::size_t>(offset+i)];const auto* layout=store.find(id);
            Rect r={g.menu_rows.x,g.menu_rows.y+i*g.menu_row_height,g.menu_rows.w,g.menu_row_height};
            tile(s,t,r,id==0?"Link Selected":"Layout "+std::to_string(id)+(layout?" "+layout->name:""),id==st.settings.linked_layout);
        }
    }
}

int layout_pool_slot_at(Rect body,PoolGridShape shape,const LayoutPoolState& st,int x,int y){
    const int cell=pool_grid_at(pool_grid_layout(body,shape),x,y);
    const int n=std::clamp(st.first_slot,1,LayoutStore::kMaxLayouts)+cell;
    return cell>=0&&slot(n)?n:0;
}
void render_layout_pool(Surface& s,const Theme& t,Rect body,const LayoutStore& store,const LayoutPoolState& state,PoolGridShape shape){
    if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);s.frame_rect(body.x,body.y,body.w,body.h,t.frame);
    auto grid=pool_grid_layout(body,shape);
    tile(s,t,pool_grid_header(grid),store.pool_complete()?"Layout Pool":"Layout Pool ?");
    for(int i=0;i<grid.slot_count();++i){
        const int n=std::clamp(state.first_slot,1,LayoutStore::kMaxLayouts)+i;if(!slot(n))break;
        const auto* o=store.find(n);auto r=pool_grid_rect(grid,i);
        s.fill_rect(r.x,r.y,r.w,r.h,o?t.panel_dark:t.well);
        s.frame_rect(r.x,r.y,r.w,r.h,state.copy_source==n?t.accent: o?t.text_dim:t.frame);
        if(o&&store.selected()==n)s.fill_rect(r.x+1,r.y+r.h/2,std::max(0,r.w-2),std::max(0,r.h-r.h/2-1),0x008f00);
        const auto c=o&&o->completeness!=LayoutCompleteness::Complete?t.accent_dark:t.text;
        if(r.h>=10&&r.w>=10)clipped_text(s,{r.x+2,r.y+1,r.w-4,std::min(11,r.h-2)},std::to_string(n),o?c:t.text_dim);
        if(r.h>=22&&o)clipped_text(s,{r.x+2,r.y+r.h/2,r.w-4,r.h-r.h/2-1},o->name,c);
        if(!o&&!store.pool_complete()&&r.h>=20)clipped_text(s,{r.x,r.y+r.h/2,r.w,r.h-r.h/2},"?",t.accent_dark);
    }
    if(state.pending_store){
        const auto l=store_dialog(body);if(!l.box.empty()){
            s.fill_rect(l.box.x,l.box.y,l.box.w,l.box.h,t.panel);s.frame_rect(l.box.x,l.box.y,l.box.w,l.box.h,t.accent_dark);
            clipped_text(s,{l.box.x+2,l.box.y+1,l.box.w-4,l.box.h/2-1},"Store Layout "+std::to_string(*state.pending_store),t.text);
            tile(s,t,l.merge,"Merge");tile(s,t,l.overwrite,"Overwrite");tile(s,t,l.cancel,"Cancel");
        }
    }
}
LayoutPoolAction layout_pool_click(LayoutStore& store,const Programmer& p,const PatchTable& patch,LayoutPoolState& st,
                                   Rect body,PoolGridShape shape,int x,int y,int button,PendingVerb verb,const Console* access){
    if(!body.contains(x,y))return {};
    if(access){
        const auto error=access->programming_access_guard(ProgrammingAccessRoute::LayoutMutation);
        const bool editing=st.pending_store.has_value()||st.copy_source.has_value()||(button==1&&verb!=PendingVerb::None&&verb!=PendingVerb::Select);
        if(!error.empty()&&editing){st.cancel_transient();return {true,false,false,error};}
    }
    auto respond=[](LayoutResult r,bool keep=false,bool setup=false){return LayoutPoolAction{true,r.ok,keep,std::move(r.message),setup};};
    if(st.pending_store){
        if(st.pending_revision!=store.revision()||st.pending_kind!=p.selection_kind()||st.pending_selection!=p.selection()){st.cancel_transient();return {true,false,false,"Layout or programmer selection changed; Store canceled"};}
        const auto l=store_dialog(body);if(button!=1)return {true,true,true,{}};
        if(l.box.empty()||l.cancel.contains(x,y)){st.cancel_transient();return {true,true,false,"Store Layout canceled"};}
        if(!l.merge.contains(x,y)&&!l.overwrite.contains(x,y))return {true,true,true,{}};
        const int n=*st.pending_store;st.cancel_transient();
        return respond(store.store(n,p,patch,l.merge.contains(x,y)?LayoutStoreMethod::Merge:LayoutStoreMethod::Overwrite));
    }
    if(button==4||button==5){
        const auto grid=pool_grid_layout(body,shape);
        st.first_slot=std::clamp(st.first_slot+(button==5?1:-1)*std::max(1,grid.columns),1,std::max(1,LayoutStore::kMaxLayouts-std::max(1,grid.slot_count())+1));
        return {true,true,st.copy_source.has_value(),{}};
    }
    if(button!=1)return {};
    const int n=layout_pool_slot_at(body,shape,st,x,y);if(!n)return {true,true,st.copy_source.has_value(),{}};
    if(verb!=st.copy_verb){st.copy_source.reset();st.copy_verb=PendingVerb::None;}
    if(st.copy_source&&st.pending_revision!=store.revision()){st.cancel_transient();return {true,false,false,"Layout pool changed; Copy/Move canceled"};}
    switch(verb){
        case PendingVerb::None:case PendingVerb::Select:return respond(store.select(n));
        case PendingVerb::Store:
            if(auto o=store.find(n);o&&editable(*o)){
                if(store_dialog(body).box.empty())return {true,false,false,"Layout Pool window too small for Store choices"};
                st.pending_store=n;st.pending_revision=store.revision();st.pending_kind=p.selection_kind();st.pending_selection=p.selection();return {true,true,true,"Choose Merge or Overwrite"};
            }
            return respond(store.store(n,p,patch));
        case PendingVerb::Delete:return respond(store.erase(n));
        case PendingVerb::Copy:case PendingVerb::Move:
            if(!st.copy_source){
                auto o=store.find(n);if(!o||!editable(*o))return {true,false,false,"Layout source absent or incomplete"};
                st.copy_source=n;st.copy_verb=verb;st.pending_revision=store.revision();return {true,true,true,"Select destination Layout"};
            }else{
                const int source=*st.copy_source;st.cancel_transient();
                return respond(store.copy(source,n,verb==PendingVerb::Move));
            }
        case PendingVerb::Edit:{const auto* o=store.find(n);if(!o||!editable(*o))return {true,false,false,"Layout absent or incomplete; Edit refused"};auto r=store.select(n);return respond(r,false,r.ok);}
        default:return {true,false,false,"Pending command is not supported on Layout Pool"};
    }
}

} // namespace gma2port

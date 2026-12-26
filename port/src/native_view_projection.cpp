#include "gma2port/native_view_projection.hpp"
#include <array>
#include <optional>
#include <set>
namespace gma2port {
namespace {
using WT=SessionState::WindowType;
using Arr=SessionState::UserViews::Arrangement;
using Screens=SessionState::UserViews::ScreenSet;
// Type suffixes can be nonprintable (e.g. PRE + numeric byte), so a
// diagnostic retains the exact discriminator instead of collapsing all to '?'.
std::string code(std::uint32_t c){
    const char* hex="0123456789ABCDEF";
    std::string s;
    for(int shift:{24,16,8,0}){
        auto v=static_cast<unsigned char>(c>>shift);
        if(v>=32&&v<127)s+=static_cast<char>(v);
        else{s+="\\x";s+=hex[v>>4];s+=hex[v&15];}
    }
    return s;
}
std::pair<WT,PoolKind> kind(std::uint32_t t){
    const auto* entry=basic_window_from_native_type(t);
    WT type;
    if(!entry||!entry->type||!Ui::window_type_from_name(entry->type,type))
        return {WT::UnsupportedImported,PoolKind::Preset};
    PoolKind pool=PoolKind::Preset;
    // The catalog's command route is also the route that creates a pool in
    // the live application. Native imports must use the exact same kind.
    if(type==WT::Pool&&!pool_kind_from_name(entry->type,pool))
        return {WT::UnsupportedImported,PoolKind::Preset};
    return {type,pool};
}
// Official Screen1 and Screen2/3/4 diagrams show these internal grid extents;
// external screens can be sized differently. See native-view-format-evidence.md.
std::optional<std::pair<int,int>> grid(unsigned display){if(display==0)return {{10,4}};if(display>=1&&display<=3)return {{16,8}};return {};}
std::optional<Screens> arrange(const NativeView& v,const NativeProfile& p,std::vector<std::string>& d,std::size_t& total){
    Screens out;std::string prefix="View "+std::to_string(v.slot)+": ";
    if(v.display_mask&~0xffu){d.push_back(prefix+"unknown display mask");return {};}
    for(unsigned display=0;display<8;++display)if(v.display_mask&(1u<<display)){
        if(!grid(display)){
            bool occupied=false;for(const auto& w:v.widgets)occupied=occupied||w.display==display;
            if(occupied){d.push_back(prefix+"display "+std::to_string(display)+" has unverified grid size");return {};}
            // Raw 6/7 can be explicitly empty reserved display records in
            // onPC profiles. They contain no window to restore and must not
            // manufacture nonexistent Screen7/8. Nonempty ones still refuse.
            if(display>=6)continue;
        }
        Arr a;a.windows.fill(WT::Empty);a.pools.fill(PoolKind::Preset);out.emplace(static_cast<int>(display+1),a);
    }
    if(out.empty()){
        if(v.display_mask!=0&&v.widgets.empty())return out; // explicit empty reserved displays only
        d.push_back(prefix+"empty or unmapped display mask");return {};
    }
    std::array<std::size_t,8> counts{};std::array<bool,8> ambiguous_focus{};std::size_t added=0;
    for(const auto& w:v.widgets){
        if(w.display>=8||!out.count(static_cast<int>(w.display+1))){d.push_back(prefix+"widget display outside View mask");return {};}
        const auto [cols,rows]=*grid(w.display);
        if(w.x<0||w.y<0||w.cols<=0||w.rows<=0||w.cols>cols||w.rows>rows||w.x>cols-w.cols||w.y>rows-w.rows){d.push_back(prefix+"widget geometry outside verified grid");return {};}
        auto& a=out.at(static_cast<int>(w.display+1));const auto i=counts[w.display]++;
        if(i>=a.windows.size()){d.push_back(prefix+"more windows than native port supports on one screen");return {};}
        const auto [type,pool]=kind(w.type);
        a.windows[i]=type;a.pools[i]=pool;
        if(type==WT::ViewPool||(type==WT::Pool&&is_grid_pool(pool)))a.pool_grids[i]={w.cols,w.rows};
        if(type==WT::StageView&&p.camera_collection_present){a.stage_3d=true;a.stage_scenery_visible=true;a.stage_wireframe=true;a.stage_camera=p.default_camera;}
        a.frames[i]={double(w.x)/cols,double(w.y)/rows,double(w.cols)/cols,double(w.rows)/rows};
        for(std::size_t j=0;j<i;++j){const auto& f=a.frames[j];const auto& g=a.frames[i];if(f.x<g.x+g.w-1e-9&&g.x<f.x+f.w-1e-9&&f.y<g.y+g.h-1e-9&&g.y<f.y+f.h-1e-9){d.push_back(prefix+"overlapping windows; cannot restore exactly");return {};}}
        if(w.focus&&!ambiguous_focus[w.display]){if(a.focus!=SessionState::UserViews::kNoFocus){d.push_back(prefix+"multiple focused widgets; no focus chosen");a.focus=SessionState::UserViews::kNoFocus;ambiguous_focus[w.display]=true;}else a.focus=i;}
        if(type==WT::UnsupportedImported){
            const auto* known=basic_window_from_native_type(w.type);
            d.push_back(prefix+"unsupported widget type "+code(w.type)+
                (known?" ("+std::string(known->label)+")":"")+" (geometry retained)");
        }
        ++added;
    }
    total+=added;return out;
}
}
NativeProjectedProfile project_native_profile(const NativeProfile& p,unsigned page){
    NativeProjectedProfile out;if(!p.camera_diagnostic.empty())out.diagnostics.push_back(p.camera_diagnostic);
    for(const auto& [slot,v]:p.displays){auto arr=arrange(v,p,out.diagnostics,out.windows);if(arr)for(const auto& [n,a]:*arr){if(!out.working.emplace(n,a).second)out.diagnostics.push_back("duplicate working display ignored: "+std::to_string(n));}}
    for(const auto& [slot,v]:p.views){std::size_t added=0;auto arr=arrange(v,p,out.diagnostics,added);if(!arr)continue;if(arr->empty()){out.diagnostics.push_back("View "+std::to_string(slot)+": only empty nonphysical displays; no restorable physical screen");continue;}if(!out.views.store_view(static_cast<int>(slot),v.name,std::move(*arr))){out.diagnostics.push_back("View slot or name unsupported: "+std::to_string(slot));continue;}out.windows+=added;}
    auto found=p.pages.find(page);if(found==p.pages.end()){out.diagnostics.push_back("Selected View Button page absent");return out;}
    if(page>=11){out.diagnostics.push_back("X-Key special page is not a standard View Button page");return out;}
    for(const auto& [slot,b]:found->second.buttons){if(slot<1||slot>50){out.diagnostics.push_back("Unsupported View Button slot "+std::to_string(slot));continue;}if(!b.view_slot){out.diagnostics.push_back("Non-View or dangling button at "+std::to_string(slot));continue;}int screen=2+static_cast<int>(slot-1)/10;int local=1+static_cast<int>(slot-1)%10;if(out.views.assign_button(screen,local,static_cast<int>(b.view_slot)))++out.buttons;else out.diagnostics.push_back("Button references unrestorable View at "+std::to_string(slot));}
    return out;
}
}

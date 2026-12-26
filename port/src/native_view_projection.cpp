#include "gma2port/native_view_projection.hpp"
#include <array>
#include <charconv>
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
std::pair<WT,PoolKind> kind(std::uint32_t t,bool physical){
    const auto* entry=basic_window_from_native_type(t);
    WT type;
    if(!entry||!entry->native_ready||!entry->type||!Ui::window_type_from_name(entry->type,type))
        return {WT::UnsupportedImported,PoolKind::Preset};
    if(!physical&&(type==WT::ActionButtons||type==WT::PlaybackBig||type==WT::PlaybackSmall))return {WT::UnsupportedImported,PoolKind::Preset};
    PoolKind pool=PoolKind::Preset;
    // The catalog's command route is also the route that creates a pool in
    // the live application. Native imports must use the exact same kind.
    if(type==WT::Pool&&!pool_kind_from_name(entry->type,pool))
        return {WT::UnsupportedImported,PoolKind::Preset};
    return {type,pool};
}
using Options=std::array<NativeGridSize,2>;
struct ProjectionCanvas {NativeGridSize dimensions;NativeCanvasAuthority authority=NativeCanvasAuthority::None;};
using CanvasSet=std::array<ProjectionCanvas,6>;
std::optional<Screens> arrange(const NativeView& v,const NativeProfile& p,const CanvasSet& canvases,std::vector<std::string>& d,std::size_t& total,bool physical){
    Screens out;std::string prefix="View "+std::to_string(v.slot)+": ";
    if(v.display_mask&~0xffu)d.push_back(prefix+"unknown display mask bits; preserving verified physical displays");
    if(v.display_mask==0){d.push_back(prefix+"empty display mask");return {};}
    for(const auto& w:v.widgets)if(w.display>=8||!(v.display_mask&(1u<<w.display)))d.push_back(prefix+"widget display outside View mask (not projected)");
    for(unsigned display=0;display<8;++display)if(v.display_mask&(1u<<display)){
        std::vector<const NativeViewWidget*> widgets;
        for(const auto& w:v.widgets)if(w.display==display)widgets.push_back(&w);
        if(display>=6){
            // Explicit empty reserved records do not represent unsupported windows.
            if(!widgets.empty())d.push_back(prefix+"display "+std::to_string(display)+" has unverified nonphysical destination ("+std::to_string(widgets.size())+" widgets not projected)");
            continue;
        }
        Arr a;a.windows.fill(WT::Empty);a.pools.fill(PoolKind::Preset);
        const auto canvas=canvases[display];const auto [cols,rows]=canvas.dimensions;
        std::vector<std::string> local;bool valid=true,ambiguous_focus=false;
        if(widgets.size()>a.windows.size()){d.push_back(prefix+"display "+std::to_string(display)+" has more windows than native port supports");continue;}
        for(std::size_t i=0;i<widgets.size();++i){const auto& w=*widgets[i];
            if(w.x<0||w.y<0||w.cols<=0||w.rows<=0||cols>128||rows>128||w.cols>cols||w.rows>rows||w.x>cols-w.cols||w.y>rows-w.rows){d.push_back(prefix+"display "+std::to_string(display)+" widget geometry outside bounded source canvas");valid=false;break;}
            const auto [type,pool]=kind(w.type,physical);
            a.windows[i]=type;a.pools[i]=pool;a.options[i].native_type=w.type;
            a.options[i].native_data=w.data_words;a.options[i].native_data_semantics_verified=w.data_semantics_verified&&w.data_words.has_value();
            const auto stage6_authority=stage6_native_settings_authority(w.type,w.data_words);
            if(stage6_authority!=Stage6NativeSettingsAuthority::NotStage6){
                // Data words retained verbatim; no controlled paired stage6
                // instance options mapping is established.
                a.options[i].native_data_semantics_verified=false;
                local.push_back(prefix+code(w.type)+": "+std::string(stage6_native_settings_notice(stage6_authority)));
            }
            if(type==WT::LayoutView){
                auto provenance=native_layout_presentation(w.layout_settings);
                a.options[i].stage6.native_layout=provenance;
                a.options[i].layout.linked_layout=provenance.initial_native_link();
                // The raw 4 Data words are different from class237 settings;
                // retain them, never infer an alternate link from them.
                a.options[i].native_data_semantics_verified=false;
                if(a.options[i].layout.linked_layout<0)local.push_back(prefix+"LAYO native link unavailable; explicitly choose a Layout");
            }
            if(type==WT::Info&&w.data_words&&w.data_semantics_verified){
                const auto& d=*w.data_words;
                // Controlled SINF Selected=(5,0,12,0), Fixed=(5,1,12,0),
                // Current Cue=(5,3,12,0). Fixed Preset/Cue widgets were
                // byte-identical apart from object ID: target not in this data.
                if(d[0]==5&&d[2]==12&&d[3]==0){
                    if(d[1]==0)a.options[i].info_link=InfoLink::Selected;
                    else if(d[1]==3)a.options[i].info_link=InfoLink::CurrentCue;
                    else if(d[1]==1){a.options[i].info_link=InfoLink::NotLinked;local.push_back(prefix+"Info fixed object reference unavailable; choose its target manually");}
                    else {a.options[i].info_link=InfoLink::NotLinked;local.push_back(prefix+"Info native link mode unverified; choose its target manually");}
                }else{a.options[i].info_link=InfoLink::NotLinked;local.push_back(prefix+"Info native link fields unverified; choose its target manually");}
            }

            a.options[i].native_geometry={w.x,w.y,w.cols,w.rows,cols,rows,canvas.authority};
            if(type==WT::ViewPool||type==WT::LayoutPool||is_stage5_grid_pool(type)||is_stage6_grid_pool(type)||(type==WT::Pool&&(is_grid_pool(pool)||pool==PoolKind::Timer)))a.pool_grids[i]={w.cols,w.rows};
            if(!a.pool_grids[i].valid()){d.push_back(prefix+"display "+std::to_string(display)+" pool grid exceeds bounded capacity");valid=false;break;}
            if(type==WT::StageView&&p.camera_collection_present){a.stage_3d=true;a.stage_scenery_visible=true;a.stage_wireframe=true;a.stage_camera=p.default_camera;}
            a.frames[i]={double(w.x)/cols,double(w.y)/rows,double(w.cols)/cols,double(w.rows)/rows};
            for(std::size_t j=0;j<i;++j){const auto& f=a.frames[j];const auto& g=a.frames[i];if(f.x<g.x+g.w-1e-9&&g.x<f.x+f.w-1e-9&&f.y<g.y+g.h-1e-9&&g.y<f.y+f.h-1e-9){d.push_back(prefix+"display "+std::to_string(display)+" overlapping windows; exact layout not projected");valid=false;break;}}
            if(!valid)break;
            if(w.focus&&!ambiguous_focus){if(a.focus!=SessionState::UserViews::kNoFocus){local.push_back(prefix+"multiple focused widgets; no focus chosen");a.focus=SessionState::UserViews::kNoFocus;ambiguous_focus=true;}else a.focus=i;}
            if(type==WT::UnsupportedImported){const auto* known=basic_window_from_native_type(w.type);local.push_back(prefix+"unsupported widget type "+code(w.type)+(known?" ("+std::string(known->label)+")":"")+" (geometry retained)");}
        }
        if(valid){total+=widgets.size();d.insert(d.end(),local.begin(),local.end());out.emplace(static_cast<int>(display+1),std::move(a));}
    }
    if(out.empty()&&!v.widgets.empty())return {};
    return out;
}
}
std::optional<NativeGridSize> parse_native_grid_size(std::string_view text){
    const auto sep=text.find_first_of("xX");if(sep==std::string_view::npos||sep==0||sep+1>=text.size())return {};
    NativeGridSize size;auto a=std::from_chars(text.data(),text.data()+sep,size.columns);auto b=std::from_chars(text.data()+sep+1,text.data()+text.size(),size.rows);
    if(a.ec!=std::errc{}||b.ec!=std::errc{}||a.ptr!=text.data()+sep||b.ptr!=text.data()+text.size()||size.columns<1||size.rows<1||size.columns>128||size.rows>128)return {};
    return size;
}
std::array<NativeGridSize,2> native_external_minimums(const NativeProfile& p){
    std::array<NativeGridSize,2> result{{{15,10},{15,10}}};
    const auto visit=[&](const auto& views){for(const auto& [slot,v]:views){(void)slot;for(const auto& w:v.widgets)if(w.display==4||w.display==5){auto& g=result[w.display-4];if(w.x>=0&&w.y>=0&&w.cols>0&&w.rows>0&&w.x<=4096&&w.y<=4096&&w.cols<=4096&&w.rows<=4096){g.columns=std::max(g.columns,w.x+w.cols);g.rows=std::max(g.rows,w.y+w.rows);}}}};
    visit(p.displays);visit(p.views);return result;
}
NativeProjectedProfile project_native_profile(const NativeProfile& p,unsigned page,const NativeProjectionOptions& options){
    NativeProjectedProfile out;if(!p.camera_diagnostic.empty())out.diagnostics.push_back(p.camera_diagnostic);
    CanvasSet canvases{{{{10,4},NativeCanvasAuthority::VerifiedInternal},{{16,8},NativeCanvasAuthority::VerifiedInternal},{{16,8},NativeCanvasAuthority::VerifiedInternal},{{16,8},NativeCanvasAuthority::VerifiedInternal},{}, {}}};
    const auto minimums=native_external_minimums(p);
    for(unsigned i=0;i<2;++i){
        const auto minimum=minimums[i];bool occupied=false;
        auto find_occupied=[&](const auto& views){for(const auto& [slot,v]:views){(void)slot;for(const auto& w:v.widgets)occupied=occupied||w.display==4+i;}};find_occupied(p.displays);find_occupied(p.views);
        if(options.external_grids[i]){
            const auto g=*options.external_grids[i];
            // A user-specified source grid need only contain actual occupied
            // extents; 15x10 is a virtual fallback baseline, not a minimum
            // requirement imposed on an independently measured small display.
            int right=1,bottom=1;auto extents=[&](const auto& views){for(const auto& [slot,v]:views){(void)slot;for(const auto& w:v.widgets)if(w.display==4+i&&w.x>=0&&w.y>=0&&w.cols>0&&w.rows>0&&w.x<=4096&&w.y<=4096&&w.cols<=4096&&w.rows<=4096){right=std::max(right,w.x+w.cols);bottom=std::max(bottom,w.y+w.rows);}}};extents(p.displays);extents(p.views);
            if(g.columns<right||g.rows<bottom||g.columns>128||g.rows>128){out.options_valid=false;out.diagnostics.push_back("Extern "+std::to_string(i+1)+": specified grid must contain all raw cells (minimum "+std::to_string(right)+"x"+std::to_string(bottom)+", maximum 128x128)");continue;}
            canvases[4+i]={g,NativeCanvasAuthority::Explicit};
        }else{
            canvases[4+i]={minimum,NativeCanvasAuthority::VirtualMinimum};
            if(occupied)out.geometry_notices.push_back("Extern "+std::to_string(i+1)+": virtual cell canvas "+std::to_string(minimum.columns)+"x"+std::to_string(minimum.rows)+" preserves raw positions; original external canvas not stored (specify known dimensions if available)");
        }
    }
    if(!out.options_valid)return out;
    for(const auto& [slot,v]:p.displays){auto arr=arrange(v,p,canvases,out.diagnostics,out.windows,options.native_physical_available);if(arr)for(const auto& [n,a]:*arr){if(!out.working.emplace(n,a).second)out.diagnostics.push_back("duplicate working display ignored: "+std::to_string(n));}}
    for(const auto& [slot,v]:p.views){std::size_t added=0;auto arr=arrange(v,p,canvases,out.diagnostics,added,options.native_physical_available);if(!arr)continue;if(arr->empty()){out.diagnostics.push_back("View "+std::to_string(slot)+": only empty nonphysical displays; no restorable physical screen");continue;}if(!out.views.store_view(static_cast<int>(slot),v.name,std::move(*arr))){out.diagnostics.push_back("View slot or name unsupported: "+std::to_string(slot));continue;}out.windows+=added;}
    auto found=p.pages.find(page);if(found==p.pages.end()){out.diagnostics.push_back("Selected View Button page absent");return out;}
    if(page>=11){out.diagnostics.push_back("X-Key special page is not a standard View Button page");return out;}
    for(const auto& [slot,b]:found->second.buttons){if(slot<1||slot>50){out.diagnostics.push_back("Unsupported View Button slot "+std::to_string(slot));continue;}if(!b.view_slot){out.diagnostics.push_back("Non-View or dangling button at "+std::to_string(slot));continue;}int screen=2+static_cast<int>(slot-1)/10;int local=1+static_cast<int>(slot-1)%10;if(out.views.assign_button(screen,local,static_cast<int>(b.view_slot)))++out.buttons;else out.diagnostics.push_back("Button references unrestorable View at "+std::to_string(slot));}
    return out;
}
}

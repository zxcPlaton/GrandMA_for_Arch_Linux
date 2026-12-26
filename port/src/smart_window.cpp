#include "gma2port/smart_window.hpp"
#include "gma2port/attribute_columns.hpp"
#include "gma2port/font.hpp"
#include "gma2port/workspace.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <map>
#include <set>

namespace gma2port {
namespace {
constexpr std::array<const char*,3> kSymbols{"No Symbols","Small Symbols","Big Symbols"};
std::string upper(std::string s){
    for(auto& c:s)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string first_text(const std::string& a,const std::string& b){return a.empty()?b:a;}
std::optional<std::size_t> tab_for(const AttributeSlot& slot,const FixtureChannelFunction* f){
    const auto preset=f?first_text(f->preset,slot.semantics.preset):slot.semantics.preset;
    if(!preset.empty()){
        const auto name=upper(preset);
        for(std::size_t i=0;i<8;++i)if(upper(Workspace::tab_label(i))==name)return i;
        // An unknown declared preset must not be silently categorized.
        return {};
    }
    if(is_dimmer_attribute(slot.name))return 0;
    const auto feature=feature_of_attribute(slot.name);
    if(feature=="Position")return 1;
    if(feature.starts_with("Gob"))return 2;
    if(feature=="Color1"||feature=="MixColor")return 3;
    if(feature=="Shutter"||feature=="Zoom"||feature=="Beam")return 4;
    if(feature=="Focus")return 5;
    return {};
}
SmartAttributeKey attribute_key(const AttributeSlot& slot,const FixtureChannelFunction* f){
    auto feature=f?first_text(f->feature,slot.semantics.feature):slot.semantics.feature;
    if(feature.empty())feature=is_dimmer_attribute(slot.name)?"Dimmer":feature_of_attribute(slot.name);
    if(feature.empty())feature="Unspecified feature";
    return {std::move(feature),upper(slot.name),f?f->subattribute:std::string{}};
}
bool known_mapping(const PatchTable& patch,int fixture,const FixtureProfile& profile){
    const auto* entry=patch.find(fixture);
    if(!entry||entry->footprint<profile.footprint())return false;
    if(profile.imported)return imported_mapping_valid(patch,fixture);
    const auto at=patch.channel_attributes().lower_bound({fixture,0});
    return at==patch.channel_attributes().end()||at->first.first!=fixture;
}
const AttributeSlot* slot_of(const FixtureProfile& profile,const std::string& attribute){
    const auto canonical=profile.canonical_attribute(attribute);
    const auto slot=std::find_if(profile.slots.begin(),profile.slots.end(),[&](const auto& a){return a.name==canonical;});
    return slot==profile.slots.end()?nullptr:&*slot;
}
std::optional<SmartAttributeKey> range_key(const NamedAttributeRange& r,std::size_t tab){
    const auto* profile=find_profile(r.profile);if(!profile)return {};
    const auto* slot=slot_of(*profile,r.attribute);if(!slot)return {};
    const auto f=std::find_if(slot->semantics.functions.begin(),slot->semantics.functions.end(),[&](const auto& a){return a.index==r.function_index;});
    if(f==slot->semantics.functions.end()||tab_for(*slot,&*f)!=tab)return {};
    return attribute_key(*slot,&*f);
}
std::optional<double> staged_level(const NamedAttributeRange& range,const std::map<int,double>& levels,
                                   const AttributeLevels& attributes){
    if(is_dimmer_attribute(range.attribute)){
        auto it=levels.find(range.fixture);if(it!=levels.end())return it->second;
    }else{
        auto it=attributes.find({range.fixture,range.attribute});if(it!=attributes.end())return it->second;
    }
    return {};
}
bool staged_in_range(const NamedAttributeRange& range,const std::map<int,double>& levels,const AttributeLevels& attrs){
    const auto level=staged_level(range,levels,attrs);
    if(!level||!std::isfinite(*level)||*level<0||*level>100||!range.native_max)return false;
    const auto raw=static_cast<std::uint32_t>(std::llround(*level*static_cast<double>(range.native_max)/100.));
    return raw>=range.from_dmx&&raw<=range.to_dmx;
}
std::size_t clamp_first(std::size_t first,std::size_t count,std::size_t visible){
    return std::min(first,count>visible?count-visible:0);
}
Rect inset(Rect r,int n){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
Rect split(Rect r,std::size_t i,std::size_t n,bool horiz=true){
    if(!n||i>=n||r.empty())return {};
    const int a=static_cast<int>(static_cast<std::size_t>(horiz?r.w:r.h)*i/n);
    const int b=static_cast<int>(static_cast<std::size_t>(horiz?r.w:r.h)*(i+1)/n);
    return horiz?Rect{r.x+a,r.y,b-a,r.h}:Rect{r.x,r.y+a,r.w,b-a};
}
Rect sub(Rect r,int x,int y,int w,int h){
    const int a=std::clamp(x,0,std::max(0,r.w)),b=std::clamp(y,0,std::max(0,r.h)),
              c=std::clamp(x+w,0,std::max(0,r.w)),d=std::clamp(y+h,0,std::max(0,r.h));
    return {r.x+a,r.y+b,std::max(0,c-a),std::max(0,d-b)};
}
void caption(Surface& s,Rect r,std::string text,int font,std::uint32_t color,bool center=true){
    if(r.w<4||r.h<3)return;
    const int f=std::min(font,std::max(2,r.h-3));
    while(!text.empty()&&stroke_text_width(text,f)>r.w-4)text.pop_back();
    stroke_text(s,r.x+(center?std::max(2,(r.w-stroke_text_width(text,f))/2):2),r.y+std::max(1,(r.h-f)/2),text,color,f);
}
void key(Surface& s,const Theme& t,Rect r,const std::string& text,int font,bool selected=false,bool enabled=true){
    if(r.empty())return;
    s.rounded_rect(r.x,r.y,r.w,r.h,2,selected?t.key_face_lit:t.key_face);
    s.rounded_frame(r.x,r.y,r.w,r.h,2,t.accent_dim,1);
    caption(s,r,text,font,selected?t.accent:enabled?t.text:t.text_muted);
}
std::string attribute_label(const SmartAttributeKey& key){
    return key.subattribute.empty()?key.attribute:key.subattribute;
}
SmartWindowAction reply(SmartWindowState& state,bool ok,std::string message={},bool remove=false){
    state.notice=message;state.notice_ok=ok;return {true,ok,remove,std::move(message)};
}
void reset_scroll(SmartWindowState& state){state.tile_first=state.feature_first=state.attribute_first=0;}
} // namespace

bool SmartWindowSettings::valid()const{
    const int symbols_value=static_cast<int>(symbols);
    return symbols_value>=0&&symbols_value<=2&&fixture_semantic_text_ok(preferred.feature)&&
           fixture_semantic_text_ok(preferred.attribute)&&fixture_semantic_text_ok(preferred.subattribute);
}
SmartWindowModel smart_window_model(const Console& console,const Programmer& p,const SmartWindowSettings& settings,std::size_t tab){
    SmartWindowModel m;m.preset_tab=tab;m.selected_fixture_count=p.selection().size();
    if(p.selection_kind()!=ObjectKind::Fixture||p.selection().empty()){m.diagnostic="Select fixtures first";return m;}
    if(tab>=8){m.diagnostic="Select a preset type first";return m;}
    if(p.selection().size()>1024){m.diagnostic="Smart selection exceeds 1024 fixtures";return m;}
    std::set<std::string> visited_profiles;
    std::set<SmartAttributeKey> declared;
    std::size_t budget=200000;
    const auto& patch=console.patch();
    for(const int fixture:p.selection()){
        const auto* profile=find_profile(patch.type_of(fixture));
        if(!profile||!known_mapping(patch,fixture,*profile)||!visited_profiles.insert(profile->name).second)continue;
        // Enumerate each actual profile at most once. The shared calculator
        // independently verifies the complete per-fixture application.
        for(const auto& slot:profile->slots){
            const auto need=std::max<std::size_t>(1,slot.semantics.functions.size());
            if(need>budget){m.diagnostic="Fixture metadata too large for Smart enumeration";return m;}
            budget-=need;
            if(slot.semantics.functions.empty()){
                if(tab_for(slot,nullptr)==tab)declared.insert(attribute_key(slot,nullptr));
            }else for(const auto& f:slot.semantics.functions)
                if(tab_for(slot,&f)==tab)declared.insert(attribute_key(slot,&f));
            if(declared.size()>4096){m.diagnostic="Too many declared Smart attribute contexts";return m;}
        }
    }
    if(declared.empty()){
        m.diagnostic=visited_profiles.empty()?"No verified fixture-profile mapping":"No declared attributes for the selected preset type";
        return m;
    }
    for(const auto& a:declared)if(m.features.empty()||m.features.back()!=a.feature)m.features.push_back(a.feature);
    const auto feature=std::find(m.features.begin(),m.features.end(),settings.preferred.feature)!=m.features.end()?
        settings.preferred.feature:m.features.front();
    for(const auto& a:declared)if(a.feature==feature)m.attributes.push_back(a);
    const auto chosen=std::find(m.attributes.begin(),m.attributes.end(),settings.preferred);
    m.chosen=chosen==m.attributes.end()?m.attributes.front():*chosen;
    m.calculator=named_attribute_calculator(patch,p,m.chosen->attribute);
    const auto levels=p.output_values();const auto attrs=p.output_attributes();
    for(std::size_t i=0;i<m.calculator.choices.size();++i){
        const auto& row=m.calculator.choices[i];
        bool any=false,all=true,same_index=true,staged=true;
        const int fn=row.ranges.empty()?-1:row.ranges.front().function_index;
        const int sn=row.ranges.empty()?-1:row.ranges.front().set_index;
        std::string detail;
        for(const auto& r:row.ranges){
            const auto key=range_key(r,tab);const bool belongs=key&&*key==*m.chosen;
            any=any||belongs;all=all&&belongs;
            same_index=same_index&&r.function_index==fn&&r.set_index==sn;
            staged=staged&&staged_in_range(r,levels,attrs);
            if(detail.empty()&&!r.reason.empty())detail=r.reason;
        }
        if(!any)continue;
        const bool applicable=row.applicable&&all;
        if(!applicable&&detail.empty())detail="Set not safely available on all selected fixtures";
        if(applicable&&!row.ranges.empty()){
            const auto& r=row.ranges.front();
            detail="Declared raw "+std::to_string(r.from_dmx)+".."+std::to_string(r.to_dmx);
            if(row.ranges.size()>1)detail+=" (per-fixture ranges)";
        }
        const auto index=same_index&&fn>=0&&sn>=0?"F"+std::to_string(fn)+" / S"+std::to_string(sn):"Mixed IDs";
        m.tiles.push_back({i,row.key.set_name,index,std::move(detail),applicable,applicable&&staged});
    }
    if(m.tiles.empty())m.diagnostic=m.calculator.diagnostic.empty()?"No named channel sets for this attribute":m.calculator.diagnostic;
    else if(std::none_of(m.tiles.begin(),m.tiles.end(),[](const auto& t){return t.applicable;}))
        m.diagnostic="Named sets unavailable on the complete selection";
    return m;
}
Console::Result apply_smart_tile(Console& console,Programmer& pr,const SmartWindowModel& m,std::size_t tile){
    if(tile>=m.tiles.size()||!m.chosen)return {false,"Named Smart channel set does not exist"};
    const auto& t=m.tiles[tile];
    if(!t.applicable||t.calculator_row>=m.calculator.choices.size())return {false,"Smart set not safely available on all selected fixtures"};
    // Revalidate the chosen grouping as well as calculator's raw range
    // identity. A feature/preset/subattribute change must not leave the old
    // tile actionable merely because one slot's DMX offsets are unchanged.
    SmartWindowSettings settings;settings.preferred=*m.chosen;
    const auto live=smart_window_model(console,pr,settings,m.preset_tab);
    if(live.chosen!=m.chosen||live.calculator.fixtures!=m.calculator.fixtures)
        return {false,"Smart selection or fixture mapping changed"};
    const auto& requested=m.calculator.choices[t.calculator_row];
    const auto match=std::find_if(live.tiles.begin(),live.tiles.end(),[&](const auto& row){
        return row.applicable&&row.calculator_row<live.calculator.choices.size()&&
               live.calculator.choices[row.calculator_row]==requested;
    });
    if(match==live.tiles.end())return {false,"Smart channel set mapping changed"};
    auto candidate=pr;
    const auto result=apply_named_attribute_choice(candidate,console.patch(),live.calculator,match->calculator_row);
    if(!result.ok)return {false,result.message};
    // The same active/one-use Command Filter and access guard as typed At.
    // The calculator verifies the whole selection's physical mapping first;
    // only explicitly permitted parameter edits survive the actual filter.
    candidate.set_command_result(result);
    const auto filtered=console.filter_programmer_edit(candidate,pr);
    if(!filtered.ok)return {false,filtered.message};
    Command sync;sync.kind=CommandKind::Select;
    const auto synced=console.apply(sync,candidate);
    if(!synced.ok)return synced;
    pr=std::move(candidate);return {true,filtered.message.starts_with("Filter permitted")?filtered.message:result.message};
}
SmartWindowLayout smart_window_layout(Rect frame,const SmartWindowModel& model,const SmartWindowState& state){
    SmartWindowLayout l;l.frame=frame;if(frame.w<40||frame.h<40)return l;
    const int title_h=std::clamp(frame.w*29/600,16,std::max(16,std::min(50,frame.h/3)));
    l.font=std::clamp(title_h/3,8,15);
    l.title=inset(sub(frame,0,0,frame.w,title_h),1);
    l.options=inset(sub(l.title,0,0,l.title.h,l.title.h),1);
    auto body=inset(sub(frame,0,title_h,frame.w,frame.h-title_h),2);
    const int status_h=std::min(body.h/5,std::max(12,l.font+5));
    const int bars_h=std::min(std::max(0,body.h-status_h)/3,std::max(18,title_h));
    const int tile_h=std::max(0,body.h-status_h-bars_h*2);
    l.tile_area=sub(body,0,0,body.w,tile_h);
    l.status=sub(body,0,tile_h,body.w,status_h);
    l.feature_area=sub(body,0,tile_h+status_h,body.w,bars_h);
    l.attribute_area=sub(body,0,tile_h+status_h+bars_h,body.w,bars_h);
    const auto strip=[&](Rect area,std::size_t total,std::size_t first,Rect& prev,Rect& next,std::vector<Rect>& rects,std::size_t& start,std::size_t& visible){
        if(!total||area.empty())return;
        const auto capacity=static_cast<std::size_t>(std::max(1,area.w/std::max(60,l.font*7)));
        const bool scroll=total>capacity;
        if(scroll){
            const int arrow=std::min(area.h,std::max(1,area.w/4));
            prev=inset(sub(area,0,0,arrow,area.h),1);next=inset(sub(area,area.w-arrow,0,arrow,area.h),1);
            area=sub(area,arrow,0,area.w-2*arrow,area.h);
        }
        visible=std::min(total,static_cast<std::size_t>(std::max(1,area.w/std::max(60,l.font*7))));
        start=clamp_first(first,total,visible);
        for(std::size_t i=0;i<visible;++i)rects.push_back(inset(split(area,i,visible),1));
    };
    strip(l.feature_area,model.features.size(),state.feature_first,l.feature_prev,l.feature_next,l.features,l.feature_first,l.feature_visible);
    strip(l.attribute_area,model.attributes.size(),state.attribute_first,l.attribute_prev,l.attribute_next,l.attributes,l.attribute_first,l.attribute_visible);
    Rect grid=l.tile_area;
    const auto tile_size=std::max(42,l.font*5);
    const auto rows=static_cast<std::size_t>(std::max(1,grid.h/std::max(36,l.font*4)));
    l.tile_columns=static_cast<std::size_t>(std::clamp(grid.w/tile_size,1,16));
    // One trailing empty position is real UI space, not a fictional set.
    const std::size_t total=model.tiles.size()+(model.chosen?1u:0u);
    if(total>rows*l.tile_columns){
        const int w=std::min(grid.w/4,std::max(18,l.font+4)),h=std::min(grid.h/2,std::max(18,l.font+4));
        l.tile_up=inset(sub(grid,grid.w-w,0,w,h),1);l.tile_down=inset(sub(grid,grid.w-w,grid.h-h,w,h),1);
        grid.w=std::max(0,grid.w-w);
        l.tile_columns=static_cast<std::size_t>(std::clamp(grid.w/tile_size,1,16));
    }
    l.tile_visible=std::min(total,rows*l.tile_columns);
    l.tile_first=clamp_first(state.tile_first,total,l.tile_visible);
    for(std::size_t i=0;i<l.tile_visible;++i){
        const auto row=split(grid,i/l.tile_columns,rows,false);
        const auto cell=inset(split(row,i%l.tile_columns,l.tile_columns),1);
        if(l.tile_first+i<model.tiles.size())l.tiles.push_back(cell);
        else l.empty_tile=cell;
    }
    if(state.menu!=SmartMenu::Closed){
        const int a=std::min(l.title.w/4,std::max(42,l.title.h*2));
        l.menu_close=inset(sub(l.title,l.title.w-a,0,a,l.title.h),1);
        l.menu_delete=inset(sub(l.title,l.title.w-2*a,0,a,l.title.h),1);
        const int mh=std::min(body.h/4,std::max(20,title_h));
        l.menu_symbols=inset(sub(body,3,3,std::min(body.w-6,std::max(100,title_h*4)),mh),1);
        if(state.menu==SmartMenu::Symbols)for(std::size_t i=0;i<3;++i)
            l.symbol_choices[i]=inset(sub(body,3,3+mh*(static_cast<int>(i)+1),std::min(body.w-6,std::max(100,title_h*4)),mh),1);
    }
    return l;
}
void render_smart_window(Surface& target,const Theme& t,Rect frame,const Console& console,const Programmer& p,
                         const SmartWindowState& state,std::size_t tab){
    if(frame.empty()||frame.w>8192||frame.h>8192)return;
    const auto model=smart_window_model(console,p,state.settings,tab);
    const auto l=smart_window_layout({0,0,frame.w,frame.h},model,state);
    Surface s(frame.w,frame.h);s.clear(t.background);
    s.frame_rect(0,0,frame.w,frame.h,t.accent_dim);
    s.rounded_rect(l.title.x,l.title.y,l.title.w,l.title.h,2,t.title_blue);
    s.rounded_frame(l.title.x,l.title.y,l.title.w,l.title.h,2,t.frame,1);
    if(!l.options.empty()){
        const float cx=static_cast<float>(l.options.x)+static_cast<float>(l.options.w)*.5f,
                    cy=static_cast<float>(l.options.y)+static_cast<float>(l.options.h)*.5f,
                    radius=.42f*static_cast<float>(std::min(l.options.w,l.options.h));
        for(int i=10;i>=1;--i)s.disc(cx,cy,radius*static_cast<float>(i)/10.f,blend(0x664900,t.trackball,255-i*20));
        s.disc(cx-radius*.25f,cy-radius*.28f,radius*.21f,0xFFEB72);
    }
    caption(s,{l.options.x+l.options.w,l.title.y,std::max(0,l.title.w-l.options.w),l.title.h},
            "Smart",l.font+2,t.title_blue_text);
    if(state.menu==SmartMenu::Closed){
        for(std::size_t i=0;i<l.tiles.size();++i){
            const auto idx=l.tile_first+i;if(idx>=model.tiles.size())break;
            const auto& tile=model.tiles[idx];const auto rect=l.tiles[i];
            if(rect.empty())continue;
            s.rounded_rect(rect.x,rect.y,rect.w,rect.h,3,t.key_face);
            const int h=std::max(1,rect.h*47/100);
            const auto top=sub(rect,1,1,rect.w-2,h-1);
            const auto lower=sub(rect,1,h,rect.w-2,rect.h-h-1);
            s.fill_rect(lower.x,lower.y,lower.w,lower.h,tile.applicable?0x393939:0x252525);
            s.fill_rect(lower.x,lower.y,lower.w,1,tile.applicable?0x00A000:0x6B4218);
            caption(s,top,tile.index_label,std::max(7,l.font-1),t.text_dim,false);
            caption(s,lower,tile.label,l.font,tile.applicable?t.text:t.text_muted);
            s.rounded_frame(rect.x,rect.y,rect.w,rect.h,3,tile.staged?t.accent:t.accent_dim,tile.staged?2:1);
        }
        if(!l.empty_tile.empty()){
            const auto r=l.empty_tile;
            s.rounded_rect(r.x,r.y,r.w,r.h,3,t.key_face);
            s.rounded_frame(r.x,r.y,r.w,r.h,3,t.accent_dim,1);
        }
        key(s,t,l.tile_up,"^",l.font);key(s,t,l.tile_down,"v",l.font);
        for(std::size_t i=0;i<l.features.size();++i){
            const auto idx=l.feature_first+i;if(idx>=model.features.size())break;
            key(s,t,l.features[i],model.features[idx],l.font,model.chosen&&model.chosen->feature==model.features[idx]);
        }
        for(std::size_t i=0;i<l.attributes.size();++i){
            const auto idx=l.attribute_first+i;if(idx>=model.attributes.size())break;
            key(s,t,l.attributes[i],attribute_label(model.attributes[idx]),l.font,model.chosen==model.attributes[idx]);
        }
        key(s,t,l.feature_prev,"<",l.font);key(s,t,l.feature_next,">",l.font);
        key(s,t,l.attribute_prev,"<",l.font);key(s,t,l.attribute_next,">",l.font);
        const auto text=!state.notice.empty()?state.notice:model.diagnostic;
        caption(s,l.status,text,l.font,state.notice_ok?t.text_dim:0xFF6868,false);
        if(model.chosen&&model.tiles.empty())caption(s,l.tile_area,"No named channel sets",l.font,t.text_dim);
        if(!model.chosen)caption(s,l.tile_area,model.diagnostic,l.font,t.text_dim);
    }else{
        const Rect title={l.title.x,l.title.y,std::max(0,l.title.w-l.menu_delete.w-l.menu_close.w-2),l.title.h};
        s.fill_rect(title.x,title.y,title.w,title.h,t.title_blue);
        caption(s,title,"Smart Options",l.font+2,t.title_blue_text,false);
        key(s,t,l.menu_delete,"Delete Window",l.font);
        key(s,t,l.menu_close,"X",l.font);
        const auto mode=static_cast<std::size_t>(std::clamp(static_cast<int>(state.settings.symbols),0,2));
        key(s,t,l.menu_symbols,kSymbols[mode],l.font,state.menu==SmartMenu::Symbols);
        if(state.menu==SmartMenu::Symbols)for(std::size_t i=0;i<l.symbol_choices.size();++i)
            key(s,t,l.symbol_choices[i],kSymbols[i],l.font,i==mode);
        const int y=state.menu==SmartMenu::Symbols?l.menu_symbols.y+l.menu_symbols.h*4+10:l.menu_symbols.y+l.menu_symbols.h+6;
        caption(s,{l.frame.x+4,y,std::max(0,l.frame.w-8),std::max(0,std::min(l.font+6,l.frame.h-y))},
                "No verified fixture symbol images loaded; names remain visible.",l.font,t.text_dim,false);
    }
    for(int y=2;y<10&&y<frame.h;y+=3)for(int x=2;x<=y&&x<frame.w;x+=3)
        s.put(frame.w-x-1,frame.h+y-11,t.accent_dim);
    for(int y=0;y<frame.h;++y)for(int x=0;x<frame.w;++x)target.put(frame.x+x,frame.y+y,s.at(x,y));
}
SmartWindowAction smart_window_click(Console& console,Programmer& pr,SmartWindowState& state,Rect frame,std::size_t tab,
                                     int x,int y,int button,SmartPending pending){
    if(!frame.contains(x,y))return {};
    const auto model=smart_window_model(console,pr,state.settings,tab);
    const auto l=smart_window_layout(frame,model,state);
    if(state.menu!=SmartMenu::Closed){
        if(button!=1)return {true,true,false,{}};
        if(l.menu_close.contains(x,y)){state.menu=SmartMenu::Closed;return reply(state,true);}
        if(l.menu_delete.contains(x,y)){state.menu=SmartMenu::Closed;return reply(state,true,"Delete Smart window",true);}
        if(l.menu_symbols.contains(x,y)){state.menu=state.menu==SmartMenu::Symbols?SmartMenu::Options:SmartMenu::Symbols;return reply(state,true);}
        for(std::size_t i=0;i<l.symbol_choices.size();++i)if(l.symbol_choices[i].contains(x,y)){
            state.settings.symbols=static_cast<SmartSymbols>(i);state.menu=SmartMenu::Options;
            return reply(state,true,"Symbol setting saved; no verified fixture symbol images loaded");
        }
        return {true,true,false,{}};
    }
    if(l.title.contains(x,y)&&!l.options.contains(x,y))return {};
    if(button==1&&l.options.contains(x,y)){state.menu=SmartMenu::Options;return reply(state,true);}
    if(button==4||button==5||button==1){
        const bool prev=button==4,next=button==5;
        auto move=[&](std::size_t& first,std::size_t base,std::size_t count,std::size_t visible,std::size_t step,bool back){
            first=back?(base>=step?base-step:0):clamp_first(base+step,count,visible);
            return SmartWindowAction{true,true,false,{}};
        };
        if((button==1&&(l.tile_up.contains(x,y)||l.tile_down.contains(x,y)))||
           ((prev||next)&&l.tile_area.contains(x,y)))
            return move(state.tile_first,l.tile_first,model.tiles.size()+(model.chosen?1u:0u),l.tile_visible,l.tile_columns,prev||l.tile_up.contains(x,y));
        if((button==1&&(l.feature_prev.contains(x,y)||l.feature_next.contains(x,y)))||
           ((prev||next)&&l.feature_area.contains(x,y)))
            return move(state.feature_first,l.feature_first,model.features.size(),l.feature_visible,1,prev||l.feature_prev.contains(x,y));
        if((button==1&&(l.attribute_prev.contains(x,y)||l.attribute_next.contains(x,y)))||
           ((prev||next)&&l.attribute_area.contains(x,y)))
            return move(state.attribute_first,l.attribute_first,model.attributes.size(),l.attribute_visible,1,prev||l.attribute_prev.contains(x,y));
    }
    if(button!=1)return {true,true,false,{}};
    for(std::size_t i=0;i<l.features.size();++i)if(l.features[i].contains(x,y)){
        const auto& feature=model.features[l.feature_first+i];
        if(!model.chosen||model.chosen->feature!=feature){
            state.settings.preferred={feature,{},{}};
            state.attribute_first=state.tile_first=0;
        }
        return reply(state,true);
    }
    for(std::size_t i=0;i<l.attributes.size();++i)if(l.attributes[i].contains(x,y)){
        state.settings.preferred=model.attributes[l.attribute_first+i];state.tile_first=0;
        return reply(state,true);
    }
    if(l.tile_area.contains(x,y)&&pending!=SmartPending::None)
        return reply(state,false,pending==SmartPending::Store?
            "Editing a fixture-type channel set is unavailable; no definition changed":
            "Finish or clear pending command before recalling a Smart set");
    for(std::size_t i=0;i<l.tiles.size();++i)if(l.tiles[i].contains(x,y)){
        const auto tile=l.tile_first+i;
        const auto result=apply_smart_tile(console,pr,model,tile);
        if(result.ok&&model.chosen)state.settings.preferred=*model.chosen;
        return reply(state,result.ok,result.message);
    }
    if(l.empty_tile.contains(x,y))return reply(state,false,"Empty channel-set position");
    return {true,true,false,{}};
}
void smart_window_cancel_transient(SmartWindowState& state){
    reset_scroll(state);state.menu=SmartMenu::Closed;state.notice.clear();state.notice_ok=true;
}
} // namespace gma2port

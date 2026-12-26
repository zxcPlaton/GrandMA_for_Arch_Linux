#include "gma2port/color_picker_window.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>

namespace gma2port {
namespace {
constexpr std::array<const char*,5> kPages{"HSB","Swatch Book","Raw Faders","Predefined Colors","Faders"};
constexpr std::array<const char*,4> kLinks{"No Linked Encoders","Link HSB","Link CMY","Link RGB"};
constexpr std::array<const char*,3> kEngines{"Prefer MixColor","MixColor only","ColorWheel only"};
constexpr std::array<const char*,9> kFaders{"Hue","Sat.","Bright.","Cyan","Magenta","Yellow","Red","Green","Blue"};
constexpr std::uint32_t kGold=0xE8A901,kBlue=0x00007F,kBody=0x1A1A1A;
bool mix_attribute(std::string name){
    using namespace color_picker_detail;name=uppercase(std::move(name));
    if(name=="RED"||name=="GREEN"||name=="BLUE"||name=="CYAN"||name=="MAGENTA"||name=="YELLOW")return true;
    if(name=="COLORRGB1"||name=="COLORRGB2"||name=="COLORRGB3")return true;
    return extra_primary_name(name);
}
bool valid_raw_profile(const PatchTable& patch,const PatchEntry& entry,const FixtureProfile& profile){
    if(entry.footprint<profile.footprint())return false;
    if(profile.imported)return imported_mapping_valid(patch,entry.fixture);
    const auto at=patch.channel_attributes().lower_bound({entry.fixture,0});
    return at==patch.channel_attributes().end()||at->first.first!=entry.fixture;
}
std::vector<int> selected(const Programmer& p){return p.selection_kind()==ObjectKind::Fixture?p.selection():std::vector<int>{};}
std::optional<ColorPickerHsb> uniform_hsb(const ColorPickerSelection& selection,const Programmer& p){
    if(!selection.applicable)return {};
    const auto staged=p.output_attributes();std::optional<ColorPickerRgb> first;
    for(const auto& target:selection.targets){
        std::array<double,3> levels{};
        for(std::size_t i=0;i<3;++i){
            const auto it=staged.find({target.fixture,target.attributes[i]});
            if(it==staged.end())return {};
            levels[i]=target.mix==ColorPickerMix::Rgb?it->second/100.:1.-it->second/100.;
        }
        const ColorPickerRgb rgb{levels[0],levels[1],levels[2]};
        if(!rgb.valid())return {};
        if(first&&(std::abs(first->red-rgb.red)>1e-8||std::abs(first->green-rgb.green)>1e-8||std::abs(first->blue-rgb.blue)>1e-8))return {};
        first=rgb;
    }
    return first?color_picker_to_hsb(*first):std::nullopt;
}
Rect inset(Rect r,int n){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
Rect split(Rect r,int i,int n,bool h=true){
    if(n<=0)return {};
    if(h){int a=r.w*i/n,b=r.w*(i+1)/n;return {r.x+a,r.y,b-a,r.h};}
    int a=r.h*i/n,b=r.h*(i+1)/n;return {r.x,r.y+a,r.w,b-a};
}
Rect sub(Rect r,int x,int y,int w,int h){
    int a=std::clamp(x,0,std::max(0,r.w)),b=std::clamp(y,0,std::max(0,r.h));
    int c=std::clamp(x+w,0,std::max(0,r.w)),d=std::clamp(y+h,0,std::max(0,r.h));
    return {r.x+a,r.y+b,std::max(0,c-a),std::max(0,d-b)};
}
void caption(Surface& s,Rect r,std::string text,int height,std::uint32_t color=0xDDDDDD,bool center=true){
    if(r.w<3||r.h<3)return;
    const auto font=std::min(height,std::max(2,r.h-3));
    while(!text.empty()&&stroke_text_width(text,font)>r.w-4)text.pop_back();
    stroke_text(s,r.x+(center?std::max(1,(r.w-stroke_text_width(text,font))/2):2),r.y+std::max(1,(r.h-font)/2),text,color,font);
}
void button(Surface& s,Rect r,std::string label,int font,bool on=false){
    if(r.empty())return;
    s.rounded_rect(r.x,r.y,r.w,r.h,3,0);
    s.rounded_frame(r.x,r.y,r.w,r.h,3,0x2317A0,1);
    auto mid=label.find(' ');
    if(mid!=std::string::npos&&stroke_text_width(label,font)>r.w-4&&r.h>=font*2+2){
        caption(s,split(r,0,2,false),label.substr(0,mid),font,on?0xFFFF00:0xEEEEEE);
        caption(s,split(r,1,2,false),label.substr(mid+1),font,on?0xFFFF00:0xEEEEEE);
    }else caption(s,r,label,font,on?0xFFFF00:0xEEEEEE);
}
ColorPickerHsb display_hsb(const ColorWindowModel& model,const ColorWindowState& state,std::uint64_t revision){
    const auto actual=model.uniform.value_or(ColorPickerHsb{0,0,1});
    if(model.uniform&&state.last_request&&state.request_revision==revision&&state.request_targets==model.primary){
        const auto requested=color_picker_from_hsb(*state.last_request),shown=color_picker_from_hsb(actual);
        if(requested&&shown&&std::abs(requested->red-shown->red)<1e-8&&
           std::abs(requested->green-shown->green)<1e-8&&std::abs(requested->blue-shown->blue)<1e-8)
            return *state.last_request;
    }
    return actual;
}
std::optional<PickerFaderSpace> linked_space(ColorWindowLink link){
    switch(link){
    case ColorWindowLink::None:return {};
    case ColorWindowLink::Hsb:return PickerFaderSpace::Hsb;
    case ColorWindowLink::Cmy:return PickerFaderSpace::Cmy;
    case ColorWindowLink::Rgb:return PickerFaderSpace::Rgb;
    }
    return {};
}
std::string optical_readout(double normalized,bool hue){
    return std::to_string(static_cast<int>(std::lround(normalized*(hue?360.:100.))))+(hue?" deg":"%");
}
std::array<double,9> fader_values(ColorPickerHsb h){
    auto a=picker_fader_values(h,PickerFaderSpace::Hsb),b=picker_fader_values(h,PickerFaderSpace::Cmy),c=picker_fader_values(h,PickerFaderSpace::Rgb);
    return {a[0],a[1],a[2],b[0],b[1],b[2],c[0],c[1],c[2]};
}
std::optional<ColorPickerHsb> edit_fader(ColorPickerHsb old,std::size_t index,double level){
    if(index>=9)return {};
    const auto space=index<3?PickerFaderSpace::Hsb:index<6?PickerFaderSpace::Cmy:PickerFaderSpace::Rgb;
    return picker_fader_edit(old,space,index%3,level);
}
std::size_t page_count(const ColorWindowState& state){
    switch(state.menu){case ColorWindowMenu::Options:return 5;case ColorWindowMenu::Linked:return 4;
        case ColorWindowMenu::Page:return 5;case ColorWindowMenu::Engine:return 3;default:return 0;}
}
std::size_t max_raw_first(std::size_t total,std::size_t visible){return total>visible?total-visible:0;}
std::size_t raw_first(const ColorWindowState& state,const ColorWindowModel& model,const ColorWindowLayout& l){
    return std::min(state.raw_first,max_raw_first(model.raw.size(),static_cast<std::size_t>(l.raw_visible)));
}
ColorWindowAction answer(ColorWindowState& state,bool ok,std::string message={}){
    state.notice=message;state.notice_ok=ok;return {true,ok,std::move(message)};
}
ColorWindowAction apply_primary(Console& c,Programmer& pr,ColorWindowState& state,const ColorPickerSelection& snapshot,ColorPickerHsb h){
    if(state.settings.engine==ColorWindowEngine::WheelOnly)return answer(state,false,"ColorWheel-only engine unavailable; no color changed");
    const auto rgb=color_picker_from_hsb(h);if(!rgb)return answer(state,false,"Invalid color");
    auto candidate=pr;
    auto result=apply_color_picker_rgb(candidate,c.patch(),snapshot,*rgb);
    if(!result.ok)return answer(state,false,result.message);
    candidate.set_command_result(result);
    const auto filtered=c.filter_programmer_edit(candidate,pr);if(!filtered.ok)return answer(state,false,filtered.message);
    Command sync;sync.kind=CommandKind::Select;
    const auto synced=c.apply(sync,candidate);
    if(!synced.ok)return answer(state,false,synced.message);
    pr=std::move(candidate);
    state.last_request=h;state.request_targets=snapshot;state.request_revision=c.load_revision();
    return answer(state,true,filtered.message.empty()?result.message:filtered.message);
}
ColorWindowAction apply_raw(Console& c,Programmer& pr,ColorWindowState& state,const std::vector<int>& selection,
                            const std::string& attribute,const std::vector<RawColorTarget>& targets,double percent){
    if(!std::isfinite(percent)||percent<0||percent>100)return answer(state,false,"Invalid raw level");
    if(selection!=selected(pr))return answer(state,false,"Fixture selection changed; start a new drag");
    const auto model=color_window_model(c,pr);
    const auto row=std::find_if(model.raw.begin(),model.raw.end(),[&](const auto& r){return r.name==attribute;});
    if(row==model.raw.end()||!row->writable||row->targets!=targets||targets.empty())return answer(state,false,"Raw fixture mapping changed; no color changed");
    auto candidate=pr;
    for(const auto& t:targets){
        Command cmd;cmd.kind=CommandKind::SetAt;cmd.target.kind=ObjectKind::Fixture;cmd.target.ranges={{t.fixture,t.fixture}};
        cmd.attribute=t.slot.name;cmd.at={AtMode::Absolute,percent};
        if(auto r=candidate.apply(cmd,&c.patch());!r.ok)return answer(state,false,r.message);
    }
    Command select_cmd;select_cmd.kind=CommandKind::Select;select_cmd.target.kind=ObjectKind::Fixture;
    for(int id:selection)select_cmd.target.ranges.push_back({id,id});
    if(auto r=candidate.apply(select_cmd,&c.patch());!r.ok)return answer(state,false,r.message);
    const auto filtered=c.filter_programmer_edit(candidate,pr);if(!filtered.ok)return answer(state,false,filtered.message);
    Command sync;sync.kind=CommandKind::Select;
    const auto synced=c.apply(sync,candidate);if(!synced.ok)return answer(state,false,synced.message);
    pr=std::move(candidate);return answer(state,true,filtered.message.empty()?"Set raw "+attribute+" on "+std::to_string(targets.size())+" selected fixture(s)":filtered.message);
}
std::uint32_t raw_color(std::string attr){
    using color_picker_detail::uppercase;attr=uppercase(std::move(attr));
    if(attr=="RED")return 0xFF2020;
    if(attr=="GREEN")return 0x20FF20;
    if(attr=="BLUE")return 0x2020FF;
    if(attr=="CYAN")return 0x00FFFF;
    if(attr=="MAGENTA")return 0xFF00FF;
    if(attr=="YELLOW")return 0xFFFF00;
    // ColorRGB indices do not assert calibrated optical color in Raw Faders.
    return 0xBEBEBE;
}
void gradient_fader(Surface& s,Rect r,const std::function<std::uint32_t(double)>& rgb,
                    std::optional<double> value,bool enabled,int font,bool hide){
    if(r.empty())return;
    for(int yy=0;yy<r.h;++yy){
        const auto color=rgb(1.-picker_fraction(yy,0,r.h));
        s.fill_rect(r.x,r.y+yy,r.w,1,enabled?color:blend(0x191919,color,80));
    }
    s.frame_rect(r.x,r.y,r.w,r.h,enabled?kGold:0x5C5C5C);
    if(value){
        const int center=r.y+static_cast<int>(std::lround((1.-std::clamp(*value,0.,1.))*std::max(1,r.h-1)));
        const int top=std::clamp(center-font/2,r.y,std::max(r.y,r.y+r.h-font-4));
        const Rect knob{r.x+1,top,std::max(0,r.w-2),std::min(r.h,font+4)};
        s.blend_rect(knob.x,knob.y,knob.w,knob.h,0,130);s.frame_rect(knob.x,knob.y,knob.w,knob.h,0xEEEEEE);
        if(!hide)caption(s,knob,std::to_string(static_cast<int>(std::lround(*value*100)))+"%",font,0xFFFFFF);
    }else if(!hide)caption(s,r,"--",font,0xFFFFFF);
}
} // namespace

ColorWindowModel color_window_model(const Console& console,const Programmer& programmer){
    ColorWindowModel result;
    result.primary=color_picker_selection(console.patch(),programmer);
    result.uniform=uniform_hsb(result.primary,programmer);
    const auto selection=selected(programmer);
    const std::set<int> selected_ids(selection.begin(),selection.end());
    const auto staged=programmer.output_attributes();
    struct RawBuild {RawColorFader row;bool ambiguous=false,mixed=false,known=true;std::optional<double> first;};
    std::map<std::string,RawBuild> rows;
    for(const auto& e:console.patch().entries()){
        const auto* profile=find_profile(console.patch().type_of(e.fixture));if(!profile)continue;
        const bool valid=valid_raw_profile(console.patch(),e,*profile);
        std::set<std::string> seen;
        for(const auto& slot:profile->slots){
            if(!mix_attribute(slot.name))continue;
            // Group by exact declared normalized attribute name, never
            // substitute Red for ColorRGB1 without calibrated mapping.
            auto attr=color_picker_detail::uppercase(slot.name);
            auto& build=rows[attr];auto& row=build.row;row.name=attr;
            if(!selected_ids.count(e.fixture))continue;
            if(!seen.insert(attr).second){build.ambiguous=true;continue;}
            ++row.selected_count;
            if(!valid||!color_picker_detail::explicit_continuous(slot)){build.ambiguous=true;continue;}
            row.targets.push_back({e.fixture,profile->name,slot});
            const auto value=staged.find({e.fixture,slot.name});
            if(value==staged.end()){build.known=false;continue;}
            if(build.first&&std::abs(*build.first-value->second)>1e-8)build.mixed=true;
            if(!build.first)build.first=value->second;
        }
    }
    for(auto& [key,build]:rows){
        static_cast<void>(key);
        auto& row=build.row;
        row.writable=!build.ambiguous&&!row.targets.empty()&&selection.size()<=1024;
        if(row.writable&&build.known&&!build.mixed)row.percent=build.first;
        result.raw.push_back(std::move(row));
    }
    return result;
}
ColorPickerHsb color_window_predefined(std::size_t row,std::size_t column){
    // Official 3.9 screenshot displays a 12-hue × 4 saturation rod grid.
    // Mathematically generated primary HSB colors, NOT calibrated gel IDs.
    return {30.*static_cast<double>(std::min<std::size_t>(row,11)),.25*static_cast<double>(std::min<std::size_t>(column,3)+1),1.};
}
Rect ColorWindowLayout::raw_fader(std::size_t i)const{
    if(i>=static_cast<std::size_t>(raw_visible))return {};
    auto cell=split(raw_rows,static_cast<int>(i),raw_visible);
    return sub(cell,cell.w/4,font*3,std::max(2,cell.w/2),cell.h-font*3-2);
}
Rect ColorWindowLayout::raw_label(std::size_t i)const{
    if(i>=static_cast<std::size_t>(raw_visible))return {};
    auto cell=split(raw_rows,static_cast<int>(i),raw_visible);
    return sub(cell,1,0,cell.w-2,font*3);
}
ColorWindowLayout color_window_layout(Rect frame,const ColorWindowState& state){
    ColorWindowLayout l;l.frame=frame;if(frame.w<45||frame.h<35)return l;
    const int th=std::clamp(frame.w*28/600,16,std::max(16,std::min(40,frame.h/3)));
    l.font=std::clamp(th/3,8,13);
    const Rect top=sub(frame,0,0,frame.w,th);
    const int title_w=frame.w*383/600;
    l.title=inset(sub(top,0,0,title_w,th),1);
    l.options=inset(sub(l.title,1,0,std::min(th,l.title.w),th),2);
    const Rect buttons=sub(top,title_w,0,frame.w-title_w,th);
    l.linked=inset(split(buttons,0,3),1);l.page=inset(split(buttons,1,3),1);l.engine=inset(split(buttons,2,3),1);
    l.body=inset(sub(frame,0,th,frame.w,frame.h-th),1);
    auto area=inset(l.body,2);const int notice_h=std::max(11,l.font+4);
    l.notice=sub(area,0,std::max(0,area.h-notice_h),area.w,notice_h);
    auto content=sub(area,0,0,area.w,std::max(0,area.h-notice_h));
    if(state.settings.page==ColorWindowPage::Hsb&&!state.settings.hide_labels){
        const int fields_h=std::min(content.h/4,l.font*2+5);
        auto fields=sub(content,0,content.h-fields_h,content.w,fields_h);
        for(int i=0;i<10;++i)l.readouts[static_cast<std::size_t>(i)]=inset(split(fields,i,10),1);
        content.h-=fields_h;
    }
    const int label_h=std::min(content.h/4,l.font+6);
    Rect controls=sub(content,0,label_h,content.w,content.h-label_h);
    l.palette=inset(sub(controls,0,0,controls.w*79/100,controls.h),2);
    l.brightness=inset(sub(controls,controls.w*79/100,0,controls.w*10/100,controls.h),2);
    l.q=inset(sub(controls,controls.w*89/100,0,controls.w-controls.w*89/100,controls.h),2);
    // 9 simultaneous optical faders in 3 groups; Q is separate.
    Rect fader_area=sub(controls,0,0,controls.w*89/100,controls.h);
    for(int i=0;i<9;++i){
        auto col=split(fader_area,i,9);
        l.faders[static_cast<std::size_t>(i)]=inset(col,std::min(4,col.w/5));
        l.fader_labels[static_cast<std::size_t>(i)]={col.x,content.y,col.w,label_h};
    }
    for(int row=0;row<12;++row){
        auto strip=split(content,row,12,false);
        for(int col=0;col<4;++col)l.predefined[static_cast<std::size_t>(row)][static_cast<std::size_t>(col)]=inset(split(strip,col,4),std::max(1,std::min(strip.h/4,3)));
    }
    const int arrows=std::min(26,std::max(8,content.w/14));
    l.raw_prev=sub(content,0,0,arrows,content.h);
    l.raw_next=sub(content,content.w-arrows,0,arrows,content.h);
    l.raw_rows=sub(content,arrows,0,content.w-2*arrows,content.h);
    l.raw_visible=std::max(1,std::min(16,l.raw_rows.w/std::max(38,l.font*5)));
    const std::size_t count=page_count(state);
    if(count){
        const int mw=std::min(area.w,std::max(110,buttons.w*2/3));
        Rect menu=state.menu==ColorWindowMenu::Options?area:sub(area,area.w-mw,0,mw,std::min(area.h,static_cast<int>(count)*std::max(22,th)));
        for(std::size_t i=0;i<count;++i)l.menu_items[i]=inset(split(menu,static_cast<int>(i),static_cast<int>(count),false),1);
    }
    return l;
}

std::optional<std::array<ColorLinkedEncoder,4>> color_picker_linked_encoders(
    const Console& console,const Programmer& programmer,const ColorWindowState& state){
    const auto space=linked_space(state.settings.linked);
    if(!space)return {};
    std::array<ColorLinkedEncoder,4> result{};
    const auto model=color_window_model(console,programmer);
    if(!model.primary.applicable||state.settings.engine==ColorWindowEngine::WheelOnly)return result;
    const auto hsb=display_hsb(model,state,console.load_revision());
    const auto values=picker_fader_values(hsb,*space);
    const auto& names=picker_fader_names[static_cast<std::size_t>(*space)];
    for(std::size_t i=0;i<3;++i){
        auto& e=result[i];e.attribute=names[i];e.available=true;
        if(model.uniform){
            e.normalized=values[i];
            e.value_text=optical_readout(values[i],*space==PickerFaderSpace::Hsb&&i==0);
        }else e.value_text="--";
    }
    return result;
}
void render_color_picker_window(Surface& target,const Theme& theme,Rect frame,const Console& console,const Programmer& programmer,
                                const ColorWindowState& state){
    if(frame.empty()||frame.w>8192||frame.h>8192)return;
    const auto l=color_window_layout({0,0,frame.w,frame.h},state);
    Surface s(frame.w,frame.h);s.clear(theme.background);
    const auto model=color_window_model(console,programmer);
    const auto& settings=state.settings;
    const auto enabled=model.primary.applicable&&settings.engine!=ColorWindowEngine::WheelOnly;
    const auto hsb=display_hsb(model,state,console.load_revision());
    const auto values=fader_values(hsb);
    s.rounded_rect(l.title.x,l.title.y,l.title.w,l.title.h,3,kBlue);
    s.rounded_frame(l.title.x,l.title.y,l.title.w,l.title.h,3,0x2317A0,1);
    if(!l.options.empty()){
        const float cx=static_cast<float>(l.options.x)+static_cast<float>(l.options.w)*.5f,
                    cy=static_cast<float>(l.options.y)+static_cast<float>(l.options.h)*.5f,
                    r=static_cast<float>(std::min(l.options.w,l.options.h))*.44f;
        for(int i=10;i>=1;--i)s.disc(cx,cy,r*static_cast<float>(i)/10.f,blend(0x664900,0xFFD21B,255-i*20));
        s.disc(cx-r*.22f,cy-r*.28f,r*.22f,0xFFF27E);
    }
    caption(s,{l.options.x+l.options.w+2,l.title.y,std::max(0,l.title.w-l.options.w-3),l.title.h},"Color Picker",l.font,0xFFFFFF,false);
    button(s,l.linked,kLinks[static_cast<std::size_t>(std::clamp(static_cast<int>(settings.linked),0,3))],l.font,state.menu==ColorWindowMenu::Linked);
    button(s,l.page,kPages[static_cast<std::size_t>(std::clamp(static_cast<int>(settings.page),0,4))],l.font,state.menu==ColorWindowMenu::Page);
    button(s,l.engine,kEngines[static_cast<std::size_t>(std::clamp(static_cast<int>(settings.engine),0,2))],l.font,state.menu==ColorWindowMenu::Engine);
    s.rounded_rect(l.body.x,l.body.y,l.body.w,l.body.h,3,kBody);
    s.rounded_frame(l.body.x,l.body.y,l.body.w,l.body.h,3,kGold,1);
    auto label_above=[&](Rect r,std::string label){caption(s,{r.x,l.body.y+1,r.w,std::max(0,r.y-l.body.y-1)},std::move(label),l.font);};
    if(settings.page==ColorWindowPage::Hsb){
        // Hue horizontally, saturation vertically; brightness independent.
        // Generate the 360 degree primary plane from the canonical HSB
        // engine, not a captured image. This remains a visible chooser even
        // when no color-capable fixture is selected.
        const auto palette=l.palette;
        for(int x=0;x<palette.w;++x){
            const auto peak=*color_picker_from_hsb({360.*picker_fraction(x,0,palette.w),1,1});
            for(int y=0;y<palette.h;++y){
                const auto sat=1.-picker_fraction(y,0,palette.h);
                s.put(palette.x+x,palette.y+y,picker_pixel({1.-sat+sat*peak.red,1.-sat+sat*peak.green,1.-sat+sat*peak.blue}));
            }
        }
        s.frame_rect(palette.x,palette.y,palette.w,palette.h,kGold);
        const int tick_h=std::max(0,palette.y-l.body.y-2);
        for(int i=0;i<7;++i){
            const int xx=palette.x+palette.w*i/6;
            caption(s,{std::clamp(xx-16,palette.x,palette.x+std::max(0,palette.w-32)),l.body.y+1,32,tick_h},std::to_string(i*60),l.font);
        }
        if(model.uniform&&enabled&&!palette.empty()){
            const float xx=static_cast<float>(palette.x)+static_cast<float>(hsb.hue/360.*std::max(0,palette.w-1));
            const float yy=static_cast<float>(palette.y)+static_cast<float>((1.-hsb.saturation)*std::max(0,palette.h-1));
            const float k=5.f;s.thick_line(xx-k,yy,xx+k,yy,3.f,0);s.thick_line(xx,yy-k,xx,yy+k,3.f,0);
            s.thick_line(xx-k,yy,xx+k,yy,1.f,0xFFFFFF);s.thick_line(xx,yy-k,xx,yy+k,1.f,0xFFFFFF);
        }
        label_above(l.brightness,"Brightness");label_above(l.q,"Q");
        gradient_fader(s,l.brightness,[](double v){return picker_pixel({v,v,v});},model.uniform?std::optional<double>{hsb.brightness}:std::nullopt,enabled,l.font,settings.hide_labels);
        s.fill_rect(l.q.x,l.q.y,l.q.w,l.q.h,0);s.frame_rect(l.q.x,l.q.y,l.q.w,l.q.h,0x727272);
        for(int i=0;i<3;++i)caption(s,split(l.q,i,3,false),i==0?"Primary":i==1?"Max":"Pure",l.font,0x777777);
        for(std::size_t i=0;i<l.readouts.size();++i)if(!l.readouts[i].empty()){
            auto r=l.readouts[i];s.fill_rect(r.x,r.y,r.w,r.h,0x101010);s.frame_rect(r.x,r.y,r.w,r.h,0x766118);
            caption(s,split(r,0,2,false),i<9?kFaders[i]:"Q",l.font);
            std::string value="--";
            if(i<9&&model.uniform)value=optical_readout(values[i],i==0);
            caption(s,split(r,1,2,false),value,l.font,0x22C922);
        }
    }else if(settings.page==ColorWindowPage::Faders){
        for(std::size_t i=0;i<l.faders.size();++i){
            caption(s,l.fader_labels[i],kFaders[i],l.font);
            gradient_fader(s,l.faders[i],[&](double v){
                const auto h=edit_fader(hsb,i,v);return h?picker_pixel(*color_picker_from_hsb(*h)):0u;
            },model.uniform?std::optional<double>{values[i]}:std::nullopt,enabled,l.font,settings.hide_labels);
        }
        label_above(l.q,"Q");s.fill_rect(l.q.x,l.q.y,l.q.w,l.q.h,0);s.frame_rect(l.q.x,l.q.y,l.q.w,l.q.h,0x727272);
        caption(s,l.q,"Primary",l.font,0x777777);
    }else if(settings.page==ColorWindowPage::Predefined){
        for(std::size_t y=0;y<12;++y)for(std::size_t x=0;x<4;++x){
            const auto r=l.predefined[y][x];const auto c=color_window_predefined(y,x);
            s.fill_rect(r.x,r.y,r.w,r.h,picker_pixel(*color_picker_from_hsb(c)));
            s.frame_rect(r.x,r.y,r.w,r.h,0);
        }
    }else if(settings.page==ColorWindowPage::RawFaders){
        button(s,l.raw_prev,"<",l.font);button(s,l.raw_next,">",l.font);
        const auto first=raw_first(state,model,l);
        if(model.raw.empty())caption(s,l.raw_rows,"No declared MixColor attributes in patch",l.font,0xC0C0C0);
        for(std::size_t i=0;i<static_cast<std::size_t>(l.raw_visible)&&i+first<model.raw.size();++i){
            const auto& row=model.raw[i+first];auto r=l.raw_label(i),track=l.raw_fader(i);
            caption(s,split(r,0,2,false),row.name,l.font,0xEEEEEE);
            caption(s,split(r,1,2,false),std::to_string(row.targets.size())+"/"+std::to_string(selected(programmer).size()),l.font,row.writable?0x22C922:0x888888);
            gradient_fader(s,track,[&](double v){return blend(0,raw_color(row.name),static_cast<int>(std::lround(v*255)));},
                           row.percent?std::optional<double>{*row.percent/100.}:std::nullopt,row.writable,l.font,settings.hide_labels);
        }
    }else caption(s,l.body,"Swatch Book: verified gel catalog unavailable",l.font,0xBDBDBD);
    std::string message=state.notice;
    auto color=state.notice_ok?0xC7C7C7u:0xFF5151u;
    if(message.empty()){
        if(settings.page==ColorWindowPage::RawFaders)message="Raw levels act on declared continuous selected channels only";
        else if(settings.page==ColorWindowPage::SwatchBook)message="No vendor gel data loaded";
        else if(settings.engine==ColorWindowEngine::WheelOnly){message="ColorWheel-only mapping unavailable";color=0xFF5151;}
        else if(!enabled){message=model.primary.diagnostic;color=0xFF5151;}
        else if(!model.uniform){message="Mixed or unstaged; an edit sets one primary MixColor";color=0xF5C45A;}
        else if(std::any_of(model.primary.targets.begin(),model.primary.targets.end(),[](const auto& t){return !t.neutral_additive.empty();}))message="Primary mixing only; Q Max/Pure calibration unavailable";
    }
    if(!message.empty())caption(s,l.notice,message,l.font,color,false);
    if(state.menu!=ColorWindowMenu::Closed){
        const auto n=page_count(state);
        for(std::size_t i=0;i<n;++i){
            std::string name;bool on=false;
            switch(state.menu){
                case ColorWindowMenu::Options:
                    name=i==0?"Linked Encoders":i==1?"Preferable Engine":i==2?"Active Page":i==3?"Hide Labels":"Close";
                    on=i==3&&settings.hide_labels;break;
                case ColorWindowMenu::Linked:name=kLinks[i];on=i==static_cast<std::size_t>(settings.linked);break;
                case ColorWindowMenu::Page:name=kPages[i];on=i==static_cast<std::size_t>(settings.page);break;
                case ColorWindowMenu::Engine:name=kEngines[i];on=i==static_cast<std::size_t>(settings.engine);break;
                default:break;
            }
            button(s,l.menu_items[i],std::move(name),l.font,on);
        }
    }
    if(l.frame.w>=12&&l.frame.h>=12)for(int y=2;y<10;y+=3)for(int x=2;x<=y;x+=3)s.put(s.width()-x-1,s.height()+y-11,0xCE9B00);
    for(int y=0;y<frame.h;++y)for(int x=0;x<frame.w;++x)target.put(frame.x+x,frame.y+y,s.at(x,y));
}

void color_picker_window_release(ColorWindowState& state){state.drag={};}
void color_picker_window_cancel_transient(ColorWindowState& state){state.menu=ColorWindowMenu::Closed;state.drag={};state.last_request.reset();state.request_targets={};state.notice.clear();state.notice_ok=true;}
ColorWindowAction color_picker_window_drag(Console& console,Programmer& pr,ColorWindowState& state,Rect frame,int x,int y){
    const auto drag=state.drag;
    if(drag.kind==ColorWindowDragKind::Idle)return {};
    if(drag.load_revision!=console.load_revision()){color_picker_window_release(state);return answer(state,false,"Show changed; color drag canceled");}
    const auto l=color_window_layout(frame,state);auto model=color_window_model(console,pr);
    if(drag.kind==ColorWindowDragKind::Raw){
        const auto first=raw_first(state,model,l);
        if(first+drag.index>=model.raw.size()){color_picker_window_release(state);return answer(state,false,"Raw channel is no longer visible");}
        const auto& row=model.raw[first+drag.index];
        if(row.name!=drag.attribute){color_picker_window_release(state);return answer(state,false,"Raw channel order changed; drag canceled");}
        const auto r=l.raw_fader(drag.index);
        return apply_raw(console,pr,state,drag.selection,drag.attribute,drag.targets,100.*(1.-picker_fraction(y,r.y,r.h)));
    }
    if(drag.primary!=model.primary){color_picker_window_release(state);return answer(state,false,"Fixture selection or mapping changed; drag canceled");}
    const auto hsb=display_hsb(model,state,console.load_revision());
    auto next=hsb;
    if(drag.kind==ColorWindowDragKind::Palette)next=picker_palette_value(l.palette,x,y,hsb.brightness);
    else if(drag.kind==ColorWindowDragKind::Brightness)next.brightness=1.-picker_fraction(y,l.brightness.y,l.brightness.h);
    else if(drag.kind==ColorWindowDragKind::Fader){
        if(drag.index>=l.faders.size())return answer(state,false,"Invalid color fader");
        const auto rect=l.faders[drag.index];const auto edited=edit_fader(hsb,drag.index,1.-picker_fraction(y,rect.y,rect.h));
        if(!edited)return answer(state,false,"Invalid color fader");
        next=*edited;
    }
    return apply_primary(console,pr,state,drag.primary,next);
}
ColorWindowAction color_picker_window_click(Console& c,Programmer& p,ColorWindowState& state,Rect frame,int x,int y,int button_number){
    if(!frame.contains(x,y))return {};
    const auto l=color_window_layout(frame,state);auto& settings=state.settings;
    const auto ok=ColorWindowAction{true,true,{}};
    color_picker_window_release(state);
    const auto open=[&](ColorWindowMenu menu){state.menu=state.menu==menu?ColorWindowMenu::Closed:menu;state.notice.clear();return ok;};
    if(button_number==1){
        if(l.options.contains(x,y))return open(ColorWindowMenu::Options);
        if(l.linked.contains(x,y))return open(ColorWindowMenu::Linked);
        if(l.page.contains(x,y))return open(ColorWindowMenu::Page);
        if(l.engine.contains(x,y))return open(ColorWindowMenu::Engine);
    }
    if(state.menu!=ColorWindowMenu::Closed){
        if(button_number!=1)return ok;
        for(std::size_t i=0;i<page_count(state);++i)if(l.menu_items[i].contains(x,y)){
            switch(state.menu){
                case ColorWindowMenu::Options:
                    if(i==0)state.menu=ColorWindowMenu::Linked;
                    else if(i==1)state.menu=ColorWindowMenu::Engine;
                    else if(i==2)state.menu=ColorWindowMenu::Page;
                    else if(i==3)settings.hide_labels=!settings.hide_labels;
                    else state.menu=ColorWindowMenu::Closed;
                    return ok;
                case ColorWindowMenu::Linked:settings.linked=static_cast<ColorWindowLink>(i);break;
                case ColorWindowMenu::Page:settings.page=static_cast<ColorWindowPage>(i);state.raw_first=0;break;
                case ColorWindowMenu::Engine:settings.engine=static_cast<ColorWindowEngine>(i);break;
                default:break;
            }
            state.menu=ColorWindowMenu::Closed;state.notice.clear();return ok;
        }
        state.menu=ColorWindowMenu::Closed;return ok;
    }
    if(l.title.contains(x,y))return {};
    auto model=color_window_model(c,p);
    if(settings.page==ColorWindowPage::RawFaders){
        const auto first=raw_first(state,model,l),max=max_raw_first(model.raw.size(),static_cast<std::size_t>(l.raw_visible));
        if(button_number==4||l.raw_prev.contains(x,y)){state.raw_first=first>0?first-1:0;return ok;}
        if(button_number==5||l.raw_next.contains(x,y)){state.raw_first=std::min(max,first+1);return ok;}
        if(button_number!=1)return ok;
        for(std::size_t i=0;i<static_cast<std::size_t>(l.raw_visible)&&first+i<model.raw.size();++i)if(l.raw_fader(i).contains(x,y)){
            const auto& row=model.raw[first+i];
            if(!row.writable)return answer(state,false,"Raw "+row.name+" has no unambiguous selected continuous target");
            state.drag={ColorWindowDragKind::Raw,i,{},row.name,row.targets,selected(p),c.load_revision()};
            return color_picker_window_drag(c,p,state,frame,x,y);
        }
        return ok;
    }
    if(button_number!=1)return ok;
    if(settings.page==ColorWindowPage::SwatchBook)return answer(state,false,"No verified gel catalog; no color changed");
    if((settings.page==ColorWindowPage::Hsb||settings.page==ColorWindowPage::Faders)&&l.q.contains(x,y))
        return answer(state,false,"Q Max/Pure calibration unavailable; primary mixing only");
    if(settings.page==ColorWindowPage::Predefined){
        for(std::size_t row=0;row<12;++row)for(std::size_t col=0;col<4;++col)if(l.predefined[row][col].contains(x,y))
            return apply_primary(c,p,state,model.primary,color_window_predefined(row,col));
        return ok;
    }
    ColorWindowDragKind kind=ColorWindowDragKind::Idle;std::size_t index=0;
    if(settings.page==ColorWindowPage::Hsb){
        if(l.palette.contains(x,y))kind=ColorWindowDragKind::Palette;
        else if(l.brightness.contains(x,y))kind=ColorWindowDragKind::Brightness;
    }else if(settings.page==ColorWindowPage::Faders){
        for(std::size_t i=0;i<l.faders.size();++i)if(l.faders[i].contains(x,y)){kind=ColorWindowDragKind::Fader;index=i;break;}
    }
    if(kind==ColorWindowDragKind::Idle)return ok;
    if(!model.primary.applicable)return answer(state,false,model.primary.diagnostic);
    if(settings.engine==ColorWindowEngine::WheelOnly)return answer(state,false,"ColorWheel-only engine unavailable; no color changed");
    state.drag={kind,index,model.primary,{}, {},selected(p),c.load_revision()};
    return color_picker_window_drag(c,p,state,frame,x,y);
}
ColorWindowAction color_picker_window_encoder_turn(Console& c,Programmer& p,ColorWindowState& state,std::size_t encoder,double delta){
    const auto space=linked_space(state.settings.linked);
    if(!space||encoder>2)return {};
    if(!std::isfinite(delta))return answer(state,false,"Invalid encoder delta");
    auto model=color_window_model(c,p);
    const auto hsb=display_hsb(model,state,c.load_revision());
    const auto values=picker_fader_values(hsb,*space);
    const auto next=picker_fader_edit(hsb,*space,encoder,std::clamp(values[encoder]+delta,0.,1.));
    if(!next)return answer(state,false,"Invalid encoder value");
    return apply_primary(c,p,state,model.primary,*next);
}
} // namespace gma2port

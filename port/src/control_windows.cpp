#include "gma2port/control_windows.hpp"
#include "gma2port/attribute_columns.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <set>

namespace gma2port {
namespace {
constexpr std::uint32_t kBlue=0x00007F,kGold=0xD6A700;
constexpr std::array<const char*,8> kLayers{"Value Layer","Eff. Layer 1 of 3","Value","Fade","Delay","Align Off","MAtricks","Special Dialog"};
constexpr std::array<ControlAction,6> kSelectedActions{ControlAction::SelectedOff,ControlAction::SelectedOn,ControlAction::SelectedGo,
    ControlAction::SelectedSelect,ControlAction::SelectedGoBack,ControlAction::SelectedGo};
constexpr std::array<const char*,6> kSelectedNames{"Off","On","Go","Select","GoBack","Go"};
constexpr std::array<ControlAction,10> kTransportActions{ControlAction::SelectedEditor,ControlAction::UnsupportedFastPlayback,ControlAction::SelectedGoBack,ControlAction::SelectedPause,
    ControlAction::SelectedOff,ControlAction::SelectedGo,ControlAction::UnsupportedFastPlayback,ControlAction::SelectedMaster,
    ControlAction::UnsupportedRate,ControlAction::UnsupportedOffTime};
constexpr std::array<const char*,10> kTransportNames{"Edit Sequence","<<<","<","||","Off",">",">>>","Master","Rate","OFF Time"};
Rect inset(Rect r,int n){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
Rect split(Rect r,int i,int count,bool horizontal=true){
    if(count<=0)return {};
    if(horizontal){int a=r.w*i/count,b=r.w*(i+1)/count;return {r.x+a,r.y,b-a,r.h};}
    int a=r.h*i/count,b=r.h*(i+1)/count;return {r.x,r.y+a,r.w,b-a};
}
Rect sub(Rect r,int x,int y,int w,int h){
    int a=std::clamp(x,0,std::max(0,r.w)),b=std::clamp(y,0,std::max(0,r.h));
    int c=std::clamp(x+w,0,std::max(0,r.w)),d=std::clamp(y+h,0,std::max(0,r.h));
    return {r.x+a,r.y+b,std::max(0,c-a),std::max(0,d-b)};
}
void caption(Surface& s,Rect r,std::string label,int font,std::uint32_t color=0xDDDDDD,bool center=true){
    if(r.w<3||r.h<3)return;
    const auto h=std::min(font,std::max(2,r.h-3));
    while(!label.empty()&&stroke_text_width(label,h)>r.w-4)label.pop_back();
    stroke_text(s,r.x+(center?std::max(1,(r.w-stroke_text_width(label,h))/2):2),r.y+std::max(1,(r.h-h)/2),label,color,h);
}
void button(Surface& s,Rect rect,std::string label,int font,bool on=false,bool unavailable=false,std::uint32_t frame=kGold){
    if(rect.empty())return;
    s.rounded_rect(rect.x,rect.y,rect.w,rect.h,3,on?0x545500:0);
    s.rounded_frame(rect.x,rect.y,rect.w,rect.h,3,unavailable?0x4D4D4D:frame,1);
    auto mid=label.find(' ');
    const auto fg=unavailable?0x777777u:on?0xFFFF00u:0xEEEEEEu;
    if(mid!=std::string::npos&&stroke_text_width(label,font)>rect.w-4&&rect.h>=font*2+2){
        caption(s,split(rect,0,2,false),label.substr(0,mid),font,fg);
        caption(s,split(rect,1,2,false),label.substr(mid+1),font,fg);
    }else caption(s,rect,label,font,fg);
}
std::string pct(double value){return std::to_string(static_cast<int>(std::lround(100.*std::clamp(value,0.,1.))))+"%";}
void fader(Surface& s,Rect r,int font,std::string label,std::optional<double> level){
    if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,0);
    const int th=std::min(r.h/3,font+6);
    auto name=sub(r,0,0,r.w,th),track=sub(r,2,th+1,r.w-4,r.h-th*2-2),footer=sub(r,0,r.h-th,r.w,th);
    caption(s,name,label,font,0xA8A8A8);
    s.frame_rect(track.x,track.y,track.w,track.h,0x565656);
    if(level){
        const auto h=static_cast<int>(std::lround(std::clamp(*level,0.,1.)*track.h));
        s.fill_rect(track.x,track.y+track.h-h,track.w,h,0x354B00);
        s.fill_rect(track.x,track.y+track.h-h,std::max(0,track.w),std::min(h,2),0xE2B400);
        caption(s,footer,pct(*level),font,0x22C922);
    }else caption(s,footer,"--",font,0x888888);
    s.frame_rect(r.x,r.y,r.w,r.h,0xA1A1A1);
}
double level_at(Rect r,int y,int font){
    const int th=std::min(r.h/3,font+6);
    const int top=r.y+th+1,height=std::max(1,r.h-th*2-2);
    return 1.-std::clamp(static_cast<double>(y-top)/std::max(1,height-1),0.,1.);
}
void selected_layout(ControlWindowLayout& l,Rect host,bool time){
    Rect left=host;
    if(time)left.w=host.w*60/100;
    const int cue_h=left.h*(time?33:40)/100;
    l.selected_cues=inset(sub(left,0,0,left.w,cue_h),1);
    auto bottom=sub(left,0,cue_h,left.w,left.h-cue_h);
    auto master=split(bottom,0,2),xfade=split(bottom,1,2);
    const auto split_control=[&](Rect col,Rect& f,std::size_t first){
        const int half=col.w*52/100;
        f=inset(sub(col,0,0,half,col.h),1);
        auto keys=sub(col,half,0,col.w-half,col.h);
        for(std::size_t i=0;i<3;++i)l.selected_keys[first+i]=inset(split(keys,static_cast<int>(i),3,false),1);
    };
    split_control(master,l.selected_master,0);split_control(xfade,l.selected_xfade,3);
    if(time){
        auto right=sub(host,left.w,0,host.w-left.w,host.h);
        l.program_time=inset(split(right,0,2),1);l.exec_time=inset(split(right,1,2),1);
    }
}
void encoder_layout(ControlWindowLayout& l,Rect host,const std::vector<std::size_t>& tabs,bool transport){
    l.encoder_area=host;const int tab_h=host.h*31/100;
    const auto tab= sub(host,0,0,host.w,tab_h);
    std::set<std::size_t> valid;for(auto id:tabs)if(id<8)valid.insert(id);
    int serial=0;for(auto id:valid)l.tabs[id]=inset(split(tab,serial++,static_cast<int>(valid.size())),1);
    auto remaining=sub(host,0,tab_h,host.w,host.h-tab_h);
    if(transport){
        const auto upper=sub(remaining,0,0,remaining.w,remaining.h*57/100);
        for(int i=0;i<7;++i)l.wing_transport[static_cast<std::size_t>(i)]=inset(split(upper,i,7),1);
        auto lower=sub(remaining,0,upper.h,remaining.w,remaining.h-upper.h);
        for(int i=0;i<3;++i)l.wing_transport[static_cast<std::size_t>(7+i)]=inset(split(lower,i,3),1);
        return;
    }
    const auto row=sub(remaining,0,0,remaining.w,remaining.h*51/100);
    const int name_w=row.w*17/100;l.feature_name=inset(sub(row,0,0,name_w,row.h),1);
    const auto modes=sub(row,name_w,0,row.w-name_w,row.h);
    for(int i=0;i<8;++i)l.layers[static_cast<std::size_t>(i)]=inset(split(modes,i,8),1);
    auto fields=sub(remaining,0,row.h,remaining.w,remaining.h-row.h);
    for(int i=0;i<4;++i){
        auto f=split(fields,i,4);
        const int attr=f.w*73/100;
        l.encoder_fields[static_cast<std::size_t>(i)]=inset(sub(f,0,0,attr,f.h),1);
        l.encoder_precision[static_cast<std::size_t>(i)]=inset(sub(f,attr,0,f.w-attr,f.h),1);
    }
}
void mini(Surface& s,const WingExecutorLayout& l,const WingExecutorPresentation& m,int font){
    auto r=l.frame;if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,0x1A1A1A);s.frame_rect(r.x,r.y,r.w,r.h,kGold);
    std::uint32_t bg=0x373737,fg=0xBBBBBB;
    if(m.selected)Workspace::executor_title_colours(Workspace::ExecutorState::Selected,bg,fg);
    if(!m.slot){bg=0x292929;fg=0x777777;}
    auto t=l.title;s.fill_rect(t.x,t.y,t.w,t.h,bg);
    caption(s,t,std::to_string(m.number)+(!m.name.empty()?" "+m.name:""),font,fg,false);
    if(!m.slot){caption(s,l.middle,"Unavailable",font,0x969696);return;}
    if(m.sequence>0||m.group_master>0){
        caption(s,l.middle,m.cue?("Cue "+std::to_string(m.cue)+" "+m.cue_label):m.name,font,m.running?0xFFFF00:0xDDDDDD);
        if(m.fader){
            const int h=static_cast<int>(std::lround(*m.fader*l.fader.h));
            s.fill_rect(l.fader.x,l.fader.y,l.fader.w,l.fader.h,0);
            s.fill_rect(l.fader.x,l.fader.y+l.fader.h-h,l.fader.w,h,0xD5A400);
            s.frame_rect(l.fader.x,l.fader.y,l.fader.w,l.fader.h,0x626262);
        }
        button(s,l.key,m.key_label,font,m.running);
    }else if(m.native_occupied){
        // A decoded class/id is a real occupied object, even when this local
        // engine cannot interpret its target. Never paint it as an empty key.
        caption(s,l.middle,m.cue_label,font,0xF5C45A);
        button(s,l.key,"Unavailable",font,false,true);
    }else{
        s.frame_rect(l.middle.x,l.middle.y,l.middle.w,l.middle.h,0x3E3E3E);
        if(m.native_record_present)caption(s,l.middle,"Unassigned",font,0xC0C0C0);
        button(s,l.key,m.native_record_present?"Local controls":"Empty",font,false,true);
    }
}
void title(Surface& s,const ControlWindowLayout& l,std::string label){
    auto r=l.title;s.rounded_rect(r.x,r.y,r.w,r.h,3,kBlue);s.rounded_frame(r.x,r.y,r.w,r.h,3,0x2016A0,1);
    if(!l.options.empty()){
        const float cx=static_cast<float>(l.options.x)+static_cast<float>(l.options.w)*.5f,
                    cy=static_cast<float>(l.options.y)+static_cast<float>(l.options.h)*.5f,
                    radius=.44f*static_cast<float>(std::min(l.options.w,l.options.h));
        for(int i=10;i>=1;--i)s.disc(cx,cy,radius*static_cast<float>(i)/10.f,blend(0x664900,0xFFD21B,255-i*20));
        s.disc(cx-radius*.22f,cy-radius*.28f,radius*.22f,0xFFEB72);
    }
    caption(s,{l.options.x+l.options.w+2,r.y,std::max(0,r.x+r.w-l.options.x-l.options.w-3),r.h},std::move(label),l.font+2,0xFFFFFF);
}
std::string upper(std::string v){for(auto& ch:v)ch=static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));return v;}
std::optional<std::size_t> tab_for(std::string attribute,const std::string& preset){
    if(!preset.empty()){
        const auto name=upper(preset);
        for(std::size_t i=0;i<8;++i)if(upper(Workspace::tab_label(i))==name)return i;
    }
    if(is_dimmer_attribute(attribute))return 0;
    const auto feature=feature_of_attribute(attribute);
    if(feature=="Position")return 1;
    if(feature.rfind("Gob",0)==0)return 2;
    if(feature=="Color1"||feature=="MixColor")return 3;
    if(feature=="Shutter"||feature=="Zoom"||feature=="Beam")return 4;
    if(feature=="Focus")return 5;
    return {};
}
std::vector<std::size_t> enabled_tabs(const Console& console){
    std::set<std::size_t> tabs;
    for(const auto& entry:console.patch().entries()){
        if(resolve_dimmer(console.patch(),entry.fixture).kind!=DimmerKind::Unavailable)tabs.insert(0);
        const auto* profile=find_profile(console.patch().type_of(entry.fixture));if(!profile)continue;
        if(profile->imported&&!imported_mapping_valid(console.patch(),entry.fixture))continue;
        for(const auto& slot:profile->slots)if(auto tab=tab_for(slot.name,slot.semantics.preset))tabs.insert(*tab);
    }
    for(const auto& [key,attribute]:console.patch().channel_attributes()){
        if(console.patch().find(key.first))if(auto tab=tab_for(attribute,{}))tabs.insert(*tab);
    }
    return {tabs.begin(),tabs.end()};
}
bool field_available(const Console& console,const Programmer* pr,const ControlWindowContext& ctx,const Workspace::EncoderView& v){
    if(!v.attribute||!*v.attribute)return false;
    if(ctx.linked_toolbar)return true;
    if(!pr||pr->selection().empty())return false;
    if(ctx.active_layer==1)return !console.effects().effects().empty()&&
        (console.selected_effect()==0||console.effects().find(console.selected_effect())!=nullptr);
    if(pr->selection_kind()==ObjectKind::Channel)return ctx.active_tab==0&&is_dimmer_attribute(v.attribute);
    if(pr->selection_kind()!=ObjectKind::Fixture)return false;
    for(int id:pr->selection()){
        if(is_dimmer_attribute(v.attribute)&&resolve_dimmer(console.patch(),id).kind!=DimmerKind::Unavailable)return true;
        const auto* p=find_profile(console.patch().type_of(id));
        if(p&&!p->canonical_attribute(v.attribute).empty())return true;
    }
    return false;
}
} // namespace

SelectedControlModel control_selected_model(const Console& c){
    SelectedControlModel m;
    auto* bank=c.executors();
    const auto slot=c.selected_executor_slot();
    if(!bank||!slot||*slot>=bank->size())return m;
    m.slot=slot;m.sequence=bank->sequence_of(*slot);const auto& e=bank->executors()[*slot];
    if(m.sequence<=0){if(e.group_master>0){m.group_master=e.group_master;m.caption="Local Group Master / "+e.label;m.master=bank->fader(*slot);}return m;}
    m.caption="Exec "+std::to_string(bank->command_number(*slot))+" / "+(e.label.empty()?"Sequence "+std::to_string(m.sequence):e.label);
    m.master=bank->fader(*slot);m.active=c.sequence_active(m.sequence);m.paused=c.sequence_paused(m.sequence);
    const int current=m.active?c.current_cue_of(m.sequence):0;
    const std::array<int,3> ids{current?c.adjacent_cue(m.sequence,current,false):0,current,c.adjacent_cue(m.sequence,current,true)};
    for(std::size_t i=0;i<ids.size();++i)if(ids[i]>0)if(const auto* cue=c.find_cue(m.sequence,ids[i]))m.cues[i]={cue->number,cue->label,i==1&&m.active};
    return m;
}
WingExecutorPresentation wing_executor_model(const Console& c,std::size_t page,int printed){
    WingExecutorPresentation m;m.number=printed;
    auto* bank=c.executors();if(!bank)return m;
    m.slot=bank->display_slot(page,printed);if(!m.slot)return m;
    m.sequence=bank->sequence_of(*m.slot);m.selected=c.selected_executor_slot()==m.slot;
    const auto& e=bank->executors()[*m.slot];
    m.native_record_present=e.native_record_present;m.native_occupied=e.native_occupied;
    m.native_controls_verified=e.native_controls_verified;m.native_target_class=e.native_target_class;
    m.native_target_id=e.native_target_id;
    if(m.sequence<=0){
        if(e.group_master>0){m.group_master=e.group_master;m.name=e.label.empty()?"Group "+std::to_string(e.group_master):e.label;m.key_label="Master";m.fader=bank->fader(*m.slot);}
        else if(m.native_occupied){
            m.name="Native target unavailable";
            m.cue_label="Class "+std::to_string(e.native_target_class)+" #"+std::to_string(e.native_target_id);
            m.key_label="Unavailable";
        }else if(m.native_record_present){m.name="Unassigned";m.key_label="Local controls";}
        return m;
    }
    m.name=e.label.empty()?"Sequence "+std::to_string(m.sequence):e.label;
    m.key_label=(bank->addressing()==ExecutorAddressing::NativeButtons||(e.native_record_present&&!e.native_controls_verified))
        ?"Local Go":button_function_name(e.button_function);
    if(printed>=1&&printed<=6)m.fader=bank->fader(*m.slot);
    m.running=c.sequence_active(m.sequence);m.paused=c.sequence_paused(m.sequence);
    m.cue=m.running?c.current_cue_of(m.sequence):0;
    if(const auto* cue=c.find_cue(m.sequence,m.cue))m.cue_label=cue->label;
    return m;
}
std::vector<std::size_t> control_encoder_tabs(const Console& c){return enabled_tabs(c);}

ControlWindowLayout control_window_layout(Rect frame,ControlWindowKind kind,const std::vector<std::size_t>& tabs,bool wing_executor_toolbar){
    ControlWindowLayout l;l.frame=frame;if(frame.w<45||frame.h<35)return l;
    const int th=std::clamp(frame.h*(kind==ControlWindowKind::CommandSection?13:16)/100,16,std::max(16,std::min(54,frame.h/3)));
    l.font=std::clamp(th/3,8,13);
    const auto top=sub(frame,0,0,frame.w,th);
    l.title=inset(top,1);
    if(kind==ControlWindowKind::CommandSection)selected_layout(l,inset(sub(frame,0,th,frame.w,frame.h-th),1),true);
    else if(kind==ControlWindowKind::EncoderBar)encoder_layout(l,inset(sub(frame,0,th,frame.w,frame.h-th),1),tabs,false);
    else{
        // Observed 600 x 164: 197px left six physical faders/buttons,
        // 89px selected executor controls, right command/encoder toolbar.
        const int left_w=frame.w*197/600;
        const int selected_w=frame.w*89/600;
        const auto left=sub(frame,0,0,left_w,frame.h);
        const int fh=std::max(9,left.h*8/100),half=left.h*55/100;
        l.fader_row_title=inset(sub(left,0,0,left.w,fh),1);l.button_row_title=inset(sub(left,0,half,left.w,fh),1);
        const Rect fader_row=sub(left,0,fh,left.w,half-fh),button_row=sub(left,0,half+fh,left.w,left.h-half-fh);
        for(std::size_t i=0;i<12;++i){
            auto& cell=l.wing_slots[i];cell.is_fader=i<6;
            cell.printed=cell.is_fader?1+static_cast<int>(i):101+static_cast<int>(i-6);
            const auto card=inset(split(cell.is_fader?fader_row:button_row,static_cast<int>(i%6),6),1);cell.frame=card;
            const int header_h=std::max(9,card.h/5),key_h=std::max(9,card.h/5);
            cell.title=inset(sub(card,0,0,card.w,header_h),1);
            auto content=sub(card,0,header_h,card.w,card.h-header_h-key_h);
            if(cell.is_fader){const int track=std::max(3,content.w/5);cell.fader=inset(sub(content,content.w-track,0,track,content.h),1);content.w-=track;}
            cell.middle=inset(content,1);cell.key=inset(sub(card,0,card.h-key_h,card.w,key_h),1);
        }
        const int right_x=left_w+selected_w;
        const int title_w=frame.w*135/600;
        l.title=inset(sub(top,left_w,0,title_w,th),1);
        l.command=inset(sub(top,left_w+title_w,0,frame.w-left_w-title_w,th),1);
        l.command_status=inset(sub(l.command,std::max(0,l.command.w-th),0,std::min(th,l.command.w),l.command.h),1);
        l.command_text=sub(l.command,2,1,l.command.w-l.command_status.w-5,l.command.h-2);
        selected_layout(l,inset(sub(frame,left_w,th,selected_w,frame.h-th),1),false);
        encoder_layout(l,inset(sub(frame,right_x,th,frame.w-right_x,frame.h-th),1),tabs,wing_executor_toolbar);
    }
    l.options=inset(sub(l.title,1,0,std::min(th,l.title.w),l.title.h),2);
    return l;
}

ControlHit control_window_hit(const ControlWindowLayout& l,ControlWindowKind kind,const Console& console,const Programmer* pr,const ControlWindowContext& ctx,int x,int y,int button_number){
    if(!l.frame.contains(x,y))return {};
    const auto hit=[](ControlAction a,int index=-1,int mode=-1,int direction=0,double level=0.){ControlHit h;h.action=a;h.index=index;h.mode=mode;h.direction=direction;h.level=level;return h;};
    if(button_number==1){
        if(l.options.contains(x,y))return hit(ControlAction::Options);
        if(l.title.contains(x,y))return hit(ControlAction::Title);
        if(l.command_status.contains(x,y))return hit(ControlAction::CommandStatus);
        if(l.command_text.contains(x,y)){
            const std::string prompt=ctx.fixture_keyword?"[Fixture]> ":"[Channel]> ";
            const int pos=std::max(0,x-l.command_text.x-2-stroke_text_width(prompt,l.font));
            std::size_t caret=0;
            while(caret<ctx.command_text.size()){
                auto next=caret+1;
                while(next<ctx.command_text.size()&&(static_cast<unsigned char>(ctx.command_text[next])&0xc0)==0x80)++next;
                if(stroke_text_width(ctx.command_text.substr(0,next),l.font)>pos)break;
                caret=next;
            }
            auto h=hit(ControlAction::CommandLine);h.caret=caret;return h;
        }
        if(l.selected_cues.contains(x,y))return hit(ControlAction::SelectedEditor);
        if(l.selected_master.contains(x,y)){
            const int th=std::min(l.selected_master.h/3,l.font+6);
            const auto track=sub(l.selected_master,2,th+1,l.selected_master.w-4,l.selected_master.h-th*2-2);
            if(track.contains(x,y))return hit(ControlAction::SelectedMaster,-1,-1,0,level_at(l.selected_master,y,l.font));
        }
        if(l.selected_xfade.contains(x,y))return hit(ControlAction::UnsupportedXFade);
        if(l.program_time.contains(x,y))return hit(ControlAction::UnsupportedProgramTime);
        if(l.exec_time.contains(x,y))return hit(ControlAction::UnsupportedExecTime);
        for(std::size_t i=0;i<l.selected_keys.size();++i)if(l.selected_keys[i].contains(x,y))return hit(kSelectedActions[i]);
        for(std::size_t i=0;i<8;++i){
            if(l.tabs[i].contains(x,y))return hit(ControlAction::AttributeTab,static_cast<int>(i));
            if(l.layers[i].contains(x,y))return hit(i==7&&ctx.active_tab!=3?ControlAction::UnavailableEncoder:ControlAction::Layer,static_cast<int>(i));
        }
        for(std::size_t i=0;i<4;++i){
            if(l.encoder_fields[i].contains(x,y))return hit(field_available(console,pr,ctx,ctx.encoders[i])?ControlAction::EncoderValue:ControlAction::UnavailableEncoder,static_cast<int>(i));
            if(l.encoder_precision[i].contains(x,y)){
                const auto r=l.encoder_precision[i];
                return hit(ControlAction::EncoderPrecision,static_cast<int>(i),std::clamp((y-r.y)*3/std::max(1,r.h),0,2));
            }
        }
        for(std::size_t i=0;i<kTransportActions.size();++i)if(l.wing_transport[i].contains(x,y)){
            if(i==7){
                const auto track=split(l.wing_transport[i],1,2,false);
                if(!track.contains(x,y))return {};
                return hit(ControlAction::SelectedMaster,-1,-1,0,
                    std::clamp(static_cast<double>(x-track.x)/std::max(1,track.w-1),0.,1.));
            }
            return hit(kTransportActions[i]);
        }
        if(kind==ControlWindowKind::CommandWingBar)for(std::size_t i=0;i<l.wing_slots.size();++i){
            const auto& cell=l.wing_slots[i];if(!cell.frame.contains(x,y))continue;
            auto h=hit(ControlAction::PhysicalExecutor);auto& e=h.executor;
            e.index=static_cast<int>(i);e.number=cell.printed;e.fader=cell.is_fader;
            using Zone=Workspace::ExecutorZone;
            if(cell.title.contains(x,y))e.zone=Zone::Title;
            else if(cell.is_fader&&cell.fader.contains(x,y)){
                e.zone=Zone::Fader;e.level=1.-std::clamp(static_cast<double>(y-cell.fader.y)/std::max(1,cell.fader.h-1),0.,1.);
            }else if(cell.key.contains(x,y)){e.zone=Zone::Key;e.key=0;}
            else if(cell.middle.contains(x,y))e.zone=Zone::Middle;
            else return {};
            return h;
        }
    }
    if(button_number==4||button_number==5){
        const int direction=button_number==4?1:-1;
        for(std::size_t i=0;i<4;++i)if(l.encoder_fields[i].contains(x,y))return hit(field_available(console,pr,ctx,ctx.encoders[i])?ControlAction::EncoderTurn:ControlAction::UnavailableEncoder,static_cast<int>(i),-1,direction);
        if(l.wing_transport[7].contains(x,y))return hit(ControlAction::SelectedMaster,-1,-1,direction);
    }
    return {};
}

void render_control_window(Surface& target,const Theme& theme,Rect frame,ControlWindowKind kind,const Console& console,
                           const Programmer* pr,const ControlWindowContext& ctx){
    if(frame.empty()||frame.w>8192||frame.h>8192)return;
    const auto l=control_window_layout({0,0,frame.w,frame.h},kind,control_encoder_tabs(console),ctx.wing_executor_toolbar);
    Surface s(frame.w,frame.h);s.clear(theme.background);
    title(s,l,kind==ControlWindowKind::CommandSection?"CMD Section":kind==ControlWindowKind::CommandWingBar?"Cmd Wing Bar":"Encoder Bar");
    auto selected=control_selected_model(console);
    if(!l.selected_cues.empty()){
        const auto r=l.selected_cues;
        s.fill_rect(r.x,r.y,r.w,r.h,0x1A1A1A);s.frame_rect(r.x,r.y,r.w,r.h,kGold);
        for(std::size_t i=0;i<selected.cues.size();++i){
            auto cell=inset(split(r,static_cast<int>(i),3,false),1);
            const auto& cue=selected.cues[i];
            s.fill_rect(cell.x,cell.y,cell.w,cell.h,cue.active?0x0000A3:0x303030);
            if(cue.number>0)caption(s,cell,std::to_string(cue.number)+" "+cue.label,l.font,cue.active?0xFFFF00:0xDDDDDD,false);
        }
        if(selected.sequence<=0)caption(s,r,selected.group_master>0?selected.caption:"No assigned sequence",l.font,0x999999);
    }
    if(!l.selected_master.empty())fader(s,l.selected_master,l.font,"Master",selected.master);
    if(!l.selected_xfade.empty())fader(s,l.selected_xfade,l.font,"XFade",{});
    for(std::size_t i=0;i<l.selected_keys.size();++i)if(!l.selected_keys[i].empty())
        button(s,l.selected_keys[i],kSelectedNames[i],l.font,i==1&&selected.active,i!=3&&(!selected.slot.has_value()||selected.group_master>0));
    const auto timing=[&](Rect r,const char* name){
        if(r.empty())return;
        const int th=std::min(r.h/3,l.font+8);
        caption(s,sub(r,0,0,r.w,th),name,l.font,0xAAAAAA);
        const auto below=sub(r,0,th,r.w,r.h-th);
        fader(s,inset(split(below,0,2),1),l.font,"Time",{});
        auto keys=split(below,1,2);
        button(s,inset(split(keys,0,2,false),1),"Manual XFade",l.font,false,true);
        button(s,inset(split(keys,1,2,false),1),"Set Time",l.font,false,true);
    };
    timing(l.program_time,"Program Time");timing(l.exec_time,"Exec Time");
    if(kind==ControlWindowKind::CommandWingBar){
        caption(s,l.fader_row_title,"Fader "+std::to_string(ctx.fader_page+1)+" (1 .. 6)",l.font);
        caption(s,l.button_row_title,"Button "+std::to_string(ctx.button_page+1)+" (101 .. 106)",l.font);
        for(const auto& slot:l.wing_slots)mini(s,slot,wing_executor_model(console,slot.is_fader?ctx.fader_page:ctx.button_page,slot.printed),l.font);
        if(!l.command.empty()){
            s.gradient_rect(l.command.x,l.command.y,l.command.w,l.command.h,0x014F49,0x006159);
            s.frame_rect(l.command.x,l.command.y,l.command.w,l.command.h,kGold);
            const auto prompt=std::string(ctx.fixture_keyword?"[Fixture]> ":"[Channel]> ");
            const auto visible=prompt+ctx.command_text;
            caption(s,l.command_text,visible,l.font,0xDADADA,false);
            const int caret=l.command_text.x+2+stroke_text_width(prompt+ctx.command_text.substr(0,std::min(ctx.command_caret,ctx.command_text.size())),l.font);
            if(caret<l.command_text.x+l.command_text.w-1)s.fill_rect(caret,l.command_text.y+3,1,std::max(0,l.command_text.h-6),0xFFFF00);
            if(ctx.command_text.empty()&&!ctx.response.empty()){
                const int start=l.command_text.x+l.command_text.w/2;
                caption(s,{start,l.command_text.y,std::max(0,l.command_text.x+l.command_text.w-start),l.command_text.h},ctx.response,l.font,ctx.response_ok?0x8ABF00:0xFF4040,false);
            }
            button(s,l.command_status,"+",l.font+2,true);
        }
    }
    for(std::size_t i=0;i<8;++i)if(!l.tabs[i].empty())
        button(s,l.tabs[i],std::to_string(i+1)+" "+Workspace::tab_label(i),l.font,i==ctx.active_tab,false,0x7BAA7B);
    if(!l.feature_name.empty()){
        const bool real=pr&&!pr->selection().empty()&&ctx.active_tab<8;
        button(s,l.feature_name,real?Workspace::tab_label(ctx.active_tab):"NO FEATURES",l.font,false,!real);
    }
    for(std::size_t i=0;i<8;++i)if(!l.layers[i].empty()){
        const bool on=i==ctx.active_layer||(ctx.active_layer==0&&i==2);
        button(s,l.layers[i],kLayers[i],l.font,on,(i==7&&ctx.active_tab!=3),i==1?0x9B4ABC:i==3?0x65AB55:kGold);
    }
    for(std::size_t i=0;i<4;++i){
        const auto rect=l.encoder_fields[i];if(rect.empty())continue;
        const auto& view=ctx.encoders[i];const bool available=field_available(console,pr,ctx,view);
        auto upper=split(rect,0,2,false),lower=split(rect,1,2,false);
        s.fill_rect(upper.x,upper.y,upper.w,upper.h,0x424242);
        s.fill_rect(lower.x,lower.y,lower.w,lower.h,0x242424);
        s.frame_rect(rect.x,rect.y,rect.w,rect.h,kGold);
        if(available){caption(s,upper,view.attribute?view.attribute:"",l.font,0xFFFF00);caption(s,lower,Workspace::encoder_value_text(view),l.font,view.mixed?0xFFA000:0xDDDDDD);}
        auto precision=l.encoder_precision[i];
        const char* names[]{"Normal","Fine","Ultra"};
        for(std::size_t m=0;m<3;++m)button(s,inset(split(precision,static_cast<int>(m),3,false),1),names[m],l.font,static_cast<int>(m)==ctx.encoder_precision);
    }
    for(std::size_t i=0;i<kTransportActions.size();++i)if(!l.wing_transport[i].empty()){
        auto r=l.wing_transport[i];const bool unavailable=i==1||i==6||i==8||i==9||(selected.sequence<=0&&i!=0);
        if(i==7){
            const auto name=sub(r,0,0,r.w,r.h/2),value=sub(r,0,r.h/2,r.w,r.h-r.h/2);
            button(s,name,"Master",l.font,false,!selected.master);
            if(selected.master){
                s.fill_rect(value.x,value.y,value.w,value.h,0);s.fill_rect(value.x,value.y,static_cast<int>(std::lround(*selected.master*value.w)),value.h,0x545500);
                s.frame_rect(value.x,value.y,value.w,value.h,kGold);caption(s,value,pct(*selected.master),l.font,0xEEEEEE);
            }else button(s,value,"--",l.font,false,true);
        }else button(s,r,kTransportNames[i],l.font,i==3&&selected.paused,unavailable);
    }
    if(l.frame.w>=12&&l.frame.h>=12)for(int y=2;y<10;y+=3)for(int x=2;x<=y;x+=3)s.put(s.width()-x-1,s.height()+y-11,0xC4970B);
    for(int y=0;y<frame.h;++y)for(int x=0;x<frame.w;++x)target.put(frame.x+x,frame.y+y,s.at(x,y));
}

ControlResult apply_control_window_action(Console& console,Programmer& pr,CommandLine& line,const ControlHit& hit){
    static_cast<void>(pr);
    using A=ControlAction;
    switch(hit.action){
        case A::CommandLine:{
            line.move_home();while(line.cursor()<std::min(hit.caret,line.text().size()))line.move_right();
            return {true,true,{}};
        }
        case A::CommandStatus:return {true,false,"Command status menu is not implemented"};
        case A::SelectedSelect:line.set_text("Select ");return {true,true,"Select an executor"};
        case A::UnsupportedXFade:return {true,false,"Manual XFade not implemented"};
        case A::UnsupportedProgramTime:return {true,false,"Program Time not implemented"};
        case A::UnsupportedExecTime:return {true,false,"Exec Time not implemented"};
        case A::UnsupportedRate:return {true,false,"Rate Master not implemented"};
        case A::UnsupportedOffTime:return {true,false,"Off Time not implemented"};
        case A::UnsupportedFastPlayback:return {true,false,"Fast playback not implemented"};
        case A::UnavailableEncoder:return {true,false,"No available attribute or encoder function in this context"};
        case A::SelectedMaster:case A::SelectedGo:case A::SelectedGoBack:case A::SelectedOff:case A::SelectedOn:case A::SelectedPause:break;
        default:return {}; // richer semantic caller owns PhysicalExecutor, encoder, editor, options etc.
    }
    auto* bank=console.executors();auto slot=console.selected_executor_slot();
    if(!bank||!slot||*slot>=bank->size())return {true,false,"Selected executor unavailable"};
    const auto seq=bank->sequence_of(*slot);
    if(hit.action==A::SelectedMaster){
        double level=hit.direction?bank->authored_fader(*slot)+hit.direction*.05:hit.level;
        if(!std::isfinite(level))return {true,false,"Invalid master level"};
        const auto result=console.set_physical_fader(*slot,std::clamp(level,0.,1.));return {true,result.ok,result.message};
    }
    if(seq<=0)return {true,false,"Selected executor has no assigned sequence"};
    ButtonFunction function=ButtonFunction::Go;
    int switch_state=-1;
    if(hit.action==A::SelectedGoBack)function=ButtonFunction::GoBack;
    else if(hit.action==A::SelectedOff)function=ButtonFunction::Off;
    else if(hit.action==A::SelectedOn){function=ButtonFunction::Toggle;switch_state=1;}
    else if(hit.action==A::SelectedPause)function=ButtonFunction::Pause;
    const auto result=console.executor_action(*slot,function,switch_state);
    return {true,result.ok,result.message};
}
} // namespace gma2port

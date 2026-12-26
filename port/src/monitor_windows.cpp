#include "gma2port/monitor_windows.hpp"
#include "gma2port/font.hpp"
#include "gma2port/command.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
#include <sstream>

namespace gma2port {
namespace {
constexpr std::uint32_t kBlue=0x000075,kGold=0xD6A700,kDark=0x1A1A1A,kGray=0xD0D0D0;
constexpr std::array<const char*,8> kPlaybackTabs{"All","Sequence","Chaser","Effect","Macro","Timecode","Timer","Plugin"};
constexpr std::array<const char*,4> kEffectColumns{"Executor","Pool","Programmer","Sequence"};
constexpr std::array<const char*,5> kReadoutNames{"Digital 24h","Digital AM/PM","Analog","Date DD-MM-YYYY","Date MM-DD-YYYY"};
std::string named(const MonitorMetadata& meta,int sequence){
    const auto it=meta.sequence_names.find(sequence);
    return it!=meta.sequence_names.end()&&!it->second.empty()?it->second:"Sequence "+std::to_string(sequence);
}
std::string executor_name(const ExecutorBank& bank,std::size_t index) {
    const auto physical=bank.addressing()==ExecutorAddressing::Physical;
    const auto page_size=physical?ExecutorBank::kPhysicalPageSize:std::size_t{30};
    const int number=static_cast<int>(index%page_size)+(physical?1:201);
    return std::to_string(index/page_size+1)+"."+std::to_string(number);
}
std::optional<std::tm> shifted_time(std::time_t now,const MonitorWindowSettings& settings){
    const auto minutes=std::clamp(settings.clock_offset_minutes,-1439,1439);
    std::tm local{};
    if(localtime_r(&now,&local)==nullptr)return {};
    // The offset is measured against local displayed clock (not against UTC).
    // Convert that broken down calendar to epoch in UTC, then add offset.
    const std::time_t base=timegm(&local);
    const auto delta=static_cast<std::time_t>(minutes)*60;
    if((delta>0&&base>std::numeric_limits<std::time_t>::max()-delta)||
       (delta<0&&base<std::numeric_limits<std::time_t>::min()-delta))return {};
    const std::time_t shifted=base+delta;
    std::tm out{};if(gmtime_r(&shifted,&out)==nullptr)return {};
    return out;
}
std::string timer_text(double seconds){
    // Use real display precision of a tenth, and do not wrap long timers.
    const auto tenths=static_cast<long long>(std::floor(std::clamp(std::isfinite(seconds)?seconds:0.,0.,3599999999.)*10+1e-8));
    char b[64]{};
    std::snprintf(b,sizeof b,"%02lld:%02lld:%02lld.%lld",tenths/36000,(tenths/600)%60,(tenths/10)%60,tenths%10);
    return b;
}
std::string number_text(double value,int decimals=1){
    if(!std::isfinite(value))return "-";
    char b[64]{};std::snprintf(b,sizeof b,"%.*f",decimals,value);return b;
}
bool is_tab(MonitorPlaybackTab tab,MonitorPlaybackKind kind){
    if(tab==MonitorPlaybackTab::All)return true;
    return (kind==MonitorPlaybackKind::Sequence&&tab==MonitorPlaybackTab::Sequence)||
           (kind==MonitorPlaybackKind::Effect&&tab==MonitorPlaybackTab::Effect)||
           (kind==MonitorPlaybackKind::Timer&&tab==MonitorPlaybackTab::Timer);
}
std::string first_line(std::string_view text){return std::string(text.substr(0,text.find('\n')));}
std::vector<std::string> lines(std::string_view note){
    std::vector<std::string> out;std::size_t at=0;
    for(;;){auto end=note.find('\n',at);out.emplace_back(note.substr(at,end==note.npos?note.size()-at:end-at));if(end==note.npos)break;at=end+1;}
    return out;
}
Rect inset(Rect r,int n){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
Rect split(Rect r,int index,int count,bool horizontal=true){
    if(count<=0)return {};
    if(horizontal){int a=r.w*index/count,b=r.w*(index+1)/count;return {r.x+a,r.y,b-a,r.h};}
    int a=r.h*index/count,b=r.h*(index+1)/count;return {r.x,r.y+a,r.w,b-a};
}
Rect sub(Rect rect,int x,int y,int w,int h){
    if(rect.empty())return {};
    const int x0=std::clamp(x,0,rect.w),y0=std::clamp(y,0,rect.h);
    const int x1=std::clamp(x+w,0,rect.w),y1=std::clamp(y+h,0,rect.h);
    return {rect.x+x0,rect.y+y0,std::max(0,x1-x0),std::max(0,y1-y0)};
}
std::size_t max_scroll(std::size_t count,std::size_t visible){return count>visible?count-visible:0;}
std::size_t move_scroll(std::size_t old,std::size_t max,int delta){
    old=std::min(old,max);
    if(delta<0)return old>static_cast<std::size_t>(-delta)?old+delta:0;
    return old+std::min(max-old,static_cast<std::size_t>(delta));
}
std::size_t visible_rows(const MonitorWindowLayout& l){return static_cast<std::size_t>(std::max(0,l.table_rows.h/std::max(1,l.row_height)));}
std::string fit_text(std::string_view text,int width,int h){
    std::string result;
    for(std::size_t i=0;i<text.size();){
        const unsigned char c=text[i];std::size_t n=1;
        if(c>=0xc2&&c<=0xdf)n=2;else if(c>=0xe0&&c<=0xef)n=3;else if(c>=0xf0&&c<=0xf4)n=4;
        n=std::min(n,text.size()-i);
        // Current shared stroke font accepts ASCII; use one visible missing
        // glyph per Unicode scalar, never corrupt the stored UTF-8 note.
        const char ch=c<128?static_cast<char>(c):static_cast<char>(127);
        if(ch=='\n')break;
        result+=ch=='\t'?' ':ch;
        if(stroke_text_width(result,h)>width){result.pop_back();return result;}
        i+=n;
    }
    return result;
}
void caption(Surface& s,Rect r,std::string_view label,int font,std::uint32_t color=kGray,bool centered=true){
    if(r.w<3||r.h<3)return;
    const int h=std::min(font,std::max(2,r.h-3));
    const auto text=fit_text(label,r.w-4,h);
    const auto x=centered?r.x+std::max(1,(r.w-stroke_text_width(text,h))/2):r.x+2;
    stroke_text(s,x,r.y+std::max(1,(r.h-h)/2),text,color,h);
}
void button(Surface& s,Rect r,std::string_view label,int font,bool on=false,std::uint32_t frame=kGold){
    if(r.empty())return;
    s.rounded_rect(r.x,r.y,r.w,r.h,3,0);
    s.rounded_frame(r.x,r.y,r.w,r.h,3,frame,1);
    const auto line=label.find('\n');
    const auto color=on?0xFFFF00:kGray;
    if(line!=label.npos&&r.h>=font*2+2){
        caption(s,split(r,0,2,false),label.substr(0,line),font,color);
        caption(s,split(r,1,2,false),label.substr(line+1),font,color);
    }else if(line!=label.npos)caption(s,r,std::string(label.substr(0,line))+" "+std::string(label.substr(line+1)),font,color);
    else caption(s,r,label,font,color);
}
void bar(Surface& s,Rect r,std::size_t total,std::size_t visible,std::size_t scroll){
    if(r.empty())return;
    s.rounded_rect(r.x,r.y,r.w,r.h,2,0x353535);
    s.rounded_frame(r.x,r.y,r.w,r.h,2,0x6E5710,1);
    const auto max=max_scroll(total,visible);
    const int h=std::max(3,static_cast<int>((static_cast<double>(std::min(visible,total))*r.h)/static_cast<double>(std::max<std::size_t>(total,1))));
    const int y=r.y+(max?static_cast<int>(static_cast<double>(std::min(scroll,max))*std::max(0,r.h-h)/static_cast<double>(max)):0);
    s.fill_rect(r.x+1,y+1,std::max(0,r.w-2),std::max(0,std::min(r.h,h)-2),0x6D6D6D);
}
void title(Surface& s,const MonitorWindowLayout& l,std::string_view label){
    const auto r=l.title;
    s.rounded_rect(r.x,r.y,r.w,r.h,3,kBlue);s.rounded_frame(r.x,r.y,r.w,r.h,3,0x2016A0,1);
    if(!l.options.empty()){
        const float cx=static_cast<float>(l.options.x)+static_cast<float>(l.options.w)*.5f,
                    cy=static_cast<float>(l.options.y)+static_cast<float>(l.options.h)*.5f,
                    radius=.45f*static_cast<float>(std::min(l.options.w,l.options.h));
        for(int i=10;i>=1;--i)s.disc(cx,cy,radius*static_cast<float>(i)/10.f,blend(0x664900,0xFFD21B,255-i*20));
        s.disc(cx-radius*.22f,cy-radius*.28f,radius*.22f,0xFFEB72);
    }
    caption(s,{l.options.x+l.options.w+2,r.y,std::max(0,r.x+r.w-l.options.x-l.options.w-3),r.h},label,std::min(17,l.font+2),0xFFFFFF);
}
std::string kind_title(MonitorWindowKind kind){
    switch(kind){case MonitorWindowKind::Clock:return "Clock";case MonitorWindowKind::RunningPlaybacks:return "Running Playbacks";
        case MonitorWindowKind::RunningEffects:return "Running Effects";case MonitorWindowKind::SequenceInfo:return "Sequence Info";}
    return {};
}
struct SeqLine {InfoObjectKey key;std::string text;bool heading=false,active=false,note_known=true;};
std::vector<SeqLine> seq_lines(const MonitorSequenceModel& model){
    std::vector<SeqLine> rows;
    for(const auto& item:model.entries){
        rows.push_back({item.key,item.label,true,item.active,item.note_known});
        if(!item.note_known)rows.push_back({item.key,"Native cue Info not decoded",false,item.active,false});
        else if(!item.note.empty())for(auto& line:lines(item.note))rows.push_back({item.key,std::move(line),false,item.active,true});
    }return rows;
}
std::size_t seq_scroll(const MonitorWindowState& state,const std::vector<SeqLine>& rows,std::size_t visible){
    auto start=std::min(state.scroll,max_scroll(rows.size(),visible));
    if(state.settings.auto_scroll&&visible){
        const auto active=std::find_if(rows.begin(),rows.end(),[](auto& row){return row.heading&&row.active;});
        if(active!=rows.end()){
            const auto idx=static_cast<std::size_t>(active-rows.begin());
            if(idx<start||idx>=start+visible)start=std::min(idx,max_scroll(rows.size(),visible));
        }
    }return start;
}
Rect options_box(const MonitorWindowLayout& l){return inset(l.body,2);}
std::vector<std::string> option_labels(const MonitorWindowState& state,MonitorWindowKind kind){
    const auto& st=state.settings;
    switch(kind){
        case MonitorWindowKind::Clock:return {"Readout: "+std::string(kReadoutNames[static_cast<std::size_t>(std::clamp(static_cast<int>(st.clock_readout),0,4))]),"Offset: "+std::to_string(st.clock_offset_minutes)+" min","Label: "+st.clock_label,"Close"};
        case MonitorWindowKind::RunningPlaybacks:return {"Only My Playbacks","Only Preview Playbacks","Link Encoders","Off Mode","Show Info","Font: "+std::to_string(st.font_size),"Close"};
        case MonitorWindowKind::RunningEffects:return {"From Executor","From Pool","Follow Selection","Close"};
        case MonitorWindowKind::SequenceInfo:return {"Font: "+std::to_string(st.font_size),"Close"};
    }return {};
}
Rect option_rect(const MonitorWindowLayout& l,std::size_t i,std::size_t count){
    const auto box=options_box(l);
    return inset(split(box,static_cast<int>(i),static_cast<int>(count),false),1);
}
bool option_on(const MonitorWindowState& s,MonitorWindowKind kind,std::size_t i){
    const auto& st=s.settings;
    if(kind==MonitorWindowKind::RunningPlaybacks){const bool f[]{st.my_playbacks,st.preview_playbacks,st.link_encoders,st.off_mode,st.show_info};return i<5&&f[i];}
    if(kind==MonitorWindowKind::RunningEffects){const bool f[]{st.show_executor_effects,st.show_pool_effects,st.follow_selection};return i<3&&f[i];}
    return false;
}
InfoWindowLayout editor_layout(const MonitorWindowLayout& l){
    // The 3.9 Edit Info popup uses a blue Edit Info header, black multiline
    // body, scrollbars. Embed a clipped popup in this very window; no effects
    // can be fired by clicks underneath the editor.
    Rect frame=inset(l.body,2);
    return info_window_layout(frame);
}
InfoPresentation draft_target(const MonitorWindowState& state){
    return {state.editing_cue,"Edit Info",state.editing_cue.has_value(),true,true,{}};
}
bool valid_edit(const Console& console,const MonitorWindowState& state){
    return state.editor!=MonitorEditor::Closed&&state.editing_load_revision==console.load_revision();
}
void draw_digits(Surface& s,Rect r,std::string_view text,std::uint32_t active){
    // Proportional beveled seven-segment face drawn from scratch, no image
    // assets. Separate colon/dot/AM-PM width; scale down intact on narrow panes.
    if(r.empty()||text.empty())return;
    static constexpr unsigned mask[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    double units=0;for(char c:text)units+=(c==':'||c=='.')?.35:1.;
    const double height=std::min<double>(r.h-4,(r.w-4)/std::max(1.,units*.51));
    if(height<8){caption(s,r,text,10,active);return;}
    // Distinct straight beveled segments, as in the actual 3.9 Clock,
    // with an inter-digit gutter greater than the segment thickness.
    // Rounded thick strokes touched each other when a Clock filled a large
    // window, making e.g. 00 look like a single connected graphic.
    const double pitch=height*.51,w=pitch*.78,t=std::max(1.,height*.071);
    double x=r.x+(r.w-units*pitch)/2.+t*.55;const double y=r.y+(r.h-height)/2.,mid=height*.5;
    using Point=std::pair<double,double>;
    const auto polygon=[&](const std::array<Point,6>& shape){
        double lo=shape.front().second,hi=lo;
        for(const auto& p:shape){lo=std::min(lo,p.second);hi=std::max(hi,p.second);}
        for(int yy=static_cast<int>(std::floor(lo));yy<=static_cast<int>(std::ceil(hi));++yy){
            const double scan=static_cast<double>(yy)+.5;
            double left=1e20,right=-1e20;
            for(std::size_t i=0;i<shape.size();++i){
                const auto a=shape[i],b=shape[(i+1)%shape.size()];
                if((scan<a.second&&scan<b.second)||(scan>=a.second&&scan>=b.second)||a.second==b.second)continue;
                const auto cross=a.first+(b.first-a.first)*(scan-a.second)/(b.second-a.second);
                left=std::min(left,cross);right=std::max(right,cross);
            }
            if(left<=right){const int a=static_cast<int>(std::ceil(left-.5)),b=static_cast<int>(std::floor(right-.5));
                if(b>=a)s.fill_rect(a,yy,b-a+1,1,active);}
        }
    };
    const auto horizontal=[&](double xx,double yy){
        const double a=xx+t*.16,b=xx+w-t*.16,bevel=t*.50;
        if(b-a<2*bevel)return;
        polygon({Point{a,yy},Point{a+bevel,yy-t*.50},Point{b-bevel,yy-t*.50},
                 Point{b,yy},Point{b-bevel,yy+t*.50},Point{a+bevel,yy+t*.50}});
    };
    const auto vertical=[&](double xx,double y0,double y1){
        const double a=y0+t*.16,b=y1-t*.16,bevel=t*.50;
        if(b-a<2*bevel)return;
        polygon({Point{xx,a},Point{xx+t*.50,a+bevel},Point{xx+t*.50,b-bevel},
                 Point{xx,b},Point{xx-t*.50,b-bevel},Point{xx-t*.50,a+bevel}});
    };
    for(char c:text){
        if(c==':'||c=='.'){
            if(c==':')s.disc(float(x+.175*pitch),float(y+height*.4),float(t*.52),active);
            s.disc(float(x+.175*pitch),float(y+height*(c==':'?.58:.93)),float(t*.52),active);
            x+=pitch*.35;continue;
        }
        if(c>='0'&&c<='9'){
            auto bits=mask[c-'0'];const double top=y+t*.55,bottom=y+height-t*.55;
            if(bits&1)horizontal(x,top);
            if(bits&2)vertical(x+w,top,y+mid);
            if(bits&4)vertical(x+w,y+mid,bottom);
            if(bits&8)horizontal(x,bottom);
            if(bits&16)vertical(x,y+mid,bottom);
            if(bits&32)vertical(x,top,y+mid);
            if(bits&64)horizontal(x,y+mid);
        }else if(c=='-')horizontal(x,y+mid);
        else if(c!=' ')caption(s,{int(x),int(y+height*.55),int(pitch),int(height*.4)},std::string(1,c),int(height*.28),active);
        x+=pitch;
    }
}
void draw_analog(Surface& s,Rect r,const std::tm& time){
    const float radius=std::max(0.f,static_cast<float>(std::min(r.w,r.h))*.46f),
                cx=static_cast<float>(r.x)+static_cast<float>(r.w)*.5f,
                cy=static_cast<float>(r.y)+static_cast<float>(r.h)*.5f;
    if(radius<6)return;
    constexpr double pi=3.14159265358979323846;
    s.disc(cx,cy,radius,0xE2B400);s.disc(cx,cy,radius*.96f,0);
    for(int i=0;i<60;++i){
        const double a=i*pi/30.;const float x=float(std::sin(a)),y=float(-std::cos(a));
        const float inner=i%5?radius*.88f:radius*.78f;
        s.thick_line(cx+x*inner,cy+y*inner,cx+x*radius*.94f,cy+y*radius*.94f,i%5?1.f:2.f,0xFFD800);
    }
    const auto hand=[&](double turn,float length,float width,std::uint32_t c){
        const double a=turn*2*pi;s.thick_line(cx,cy,cx+float(std::sin(a))*radius*length,cy-float(std::cos(a))*radius*length,width,c);
    };
    hand((time.tm_hour%12+time.tm_min/60.)/12.,.55f,std::max(2.f,radius*.055f),0xFFDB00);
    hand((time.tm_min+time.tm_sec/60.)/60.,.78f,std::max(1.f,radius*.035f),0xFFDB00);
    hand(time.tm_sec/60.,.87f,1.f,0xEFB212);s.disc(cx,cy,3.f,0xFFDB00);
}
MonitorWindowAction answer(Console::Result result){return {true,result.ok,std::move(result.message)};}
MonitorWindowAction command(Console& console,Programmer& programmer,const std::string& line){
    return answer(console.apply(parse_command(line),programmer));
}
MonitorWindowAction playback_action(Console& console,Programmer& programmer,MonitorPlaybackId id,ButtonFunction action){
    if(id.kind==MonitorPlaybackKind::Sequence){
        if(!console.sequence_active(id.number))return {true,false,"Playback is no longer active"};
        // Use the owning physical slot when known; do not activate any other
        // slot merely because its assignment refers to the same sequence.
        if(auto slot=console.playback_executor_of(id.number))return answer(console.executor_action(*slot,action));
        if(action==ButtonFunction::Off)return command(console,programmer,"Off Sequence "+std::to_string(id.number));
        if(action==ButtonFunction::Pause)return command(console,programmer,"Pause Sequence "+std::to_string(id.number));
        if(action==ButtonFunction::Go)return command(console,programmer,"Go Sequence "+std::to_string(id.number));
        if(action==ButtonFunction::GoBack){const auto previous=console.adjacent_cue(id.number,console.current_cue_of(id.number),false);
            if(previous>0)return command(console,programmer,"Goto Sequence "+std::to_string(id.number)+" Cue "+std::to_string(previous));}
        return {true,false,"No adjacent cue"};
    }
    if(id.kind==MonitorPlaybackKind::Timer){
        const auto n=std::to_string(id.number);
        if(!console.timer_exists(id.number))return {true,false,"Timer no longer exists"};
        if(action==ButtonFunction::Off)return command(console,programmer,"Off Timer "+n);
        if(action==ButtonFunction::Pause)return command(console,programmer,"Pause Timer "+n);
        if(action==ButtonFunction::Go)return command(console,programmer,"Go Timer "+n);
        return {true,false,"Go- is not a Timer function"};
    }
    if(action==ButtonFunction::Off)return answer(console.stop_effects({id.number}));
    return {true,false,"Local effect is already active; use the Effect editor"};
}
} // namespace

int monitor_clock_timer(const Console& console,const MonitorWindowSettings& st){
    return st.timer_number>0?st.timer_number:(console.selected_timer()>0?console.selected_timer():1);
}
std::string monitor_clock_text(const Console& console,const MonitorWindowSettings& st,std::time_t now){
    if(st.clock_mode==MonitorClockMode::Timecode){
        const auto& timecode=console.timecode_store();
        const auto* clock=timecode.clock(timecode.selected_slot());
        return clock&&clock->generated?timecode_text(clock->tick):"Timecode unavailable";
    }
    if(st.clock_mode==MonitorClockMode::Timer){
        const int n=monitor_clock_timer(console,st);
        return console.timer_exists(n)?timer_text(console.timer_value(n)):"No Timer";
    }
    auto tm=shifted_time(now,st);
    if(!tm)return "Clock unavailable";
    const char* format="%H:%M:%S";
    if(st.clock_readout==MonitorClockReadout::Digital12)format="%I:%M:%S %p";
    else if(st.clock_readout==MonitorClockReadout::DateDMY)format="%d-%m-%Y";
    else if(st.clock_readout==MonitorClockReadout::DateMDY)format="%m-%d-%Y";
    char b[64]{};return std::strftime(b,sizeof b,format,&*tm)?b:"Clock unavailable";
}
std::vector<MonitorPlaybackRow> monitor_playback_rows(const Console& console,const MonitorWindowSettings& st,const MonitorMetadata& meta){
    // The current Preview editor is read-only inspection, not a Preview
    // playback. Never display a live sequence when the Preview filter is on.
    if(st.preview_playbacks)return {};
    std::vector<MonitorPlaybackRow> rows;
    if(is_tab(st.playback_tab,MonitorPlaybackKind::Sequence)){
        std::set<int> seen;
        for(const auto& cue:console.cues()){
            if(!seen.insert(cue.sequence).second||!console.sequence_active(cue.sequence))continue;
            MonitorPlaybackRow row;row.id={MonitorPlaybackKind::Sequence,cue.sequence};
            row.executor=console.playback_executor_of(cue.sequence);
            if(row.executor&&console.executors()){
                row.executor_name=executor_name(*console.executors(),*row.executor);
                row.priority=executor_priority_name(console.executors()->executors()[*row.executor].priority);
            }
            row.name=named(meta,cue.sequence);
            row.cue=console.current_cue_of(cue.sequence);
            if(const auto* current=console.find_cue(cue.sequence,row.cue))row.cue_name=current->label;
            row.paused=console.sequence_paused(cue.sequence);row.master=console.playback_master_of(cue.sequence);
            const InfoObjectKey key{InfoObjectKind::Cue,cue.sequence,row.cue};
            row.info=console.info_note_known(key)?first_line(console.info_notes().text(key)):"Info unavailable";
            rows.push_back(std::move(row));
        }
    }
    if(is_tab(st.playback_tab,MonitorPlaybackKind::Effect)){
        for(const auto& effect:console.effects().effects()){
            if(effect.fixtures.empty()||!console.effects().active(effect.number))continue;
            MonitorPlaybackRow row;row.id={MonitorPlaybackKind::Effect,effect.number};
            row.name=effect.name.empty()?"Effect "+std::to_string(effect.number):effect.name;
            const InfoObjectKey key{InfoObjectKind::Effect,effect.number,0};
            row.info=console.info_note_known(key)?first_line(console.info_notes().text(key)):"Info unavailable";
            rows.push_back(std::move(row));
        }
    }
    if(is_tab(st.playback_tab,MonitorPlaybackKind::Timer)){
        for(const auto& [n,t]:console.timers()){
            if(!t.running&&!t.paused)continue;
            MonitorPlaybackRow row;row.id={MonitorPlaybackKind::Timer,n};
            row.name=t.name.empty()?"Timer "+std::to_string(n):t.name;
            row.paused=t.paused;row.cue_name=timer_text(console.timer_value(n));
            const InfoObjectKey key{InfoObjectKind::Timer,n,0};
            row.info=console.info_note_known(key)?first_line(console.info_notes().text(key)):"Info unavailable";
            rows.push_back(std::move(row));
        }
    }
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return std::tie(a.id.kind,a.id.number)<std::tie(b.id.kind,b.id.number);});
    return rows;
}
std::vector<MonitorEffectRow> monitor_effect_rows(const Console& console,const Programmer* programmer,const MonitorWindowSettings& st){
    std::vector<MonitorEffectRow> out;
    for(const auto& e:console.effects().effects()){
        if(e.fixtures.empty()||!console.effects().active(e.number))continue;
        std::size_t count=e.fixtures.size();
        if(st.follow_selection){
            if(!programmer||programmer->selection_kind()!=ObjectKind::Fixture)continue;
            count=static_cast<std::size_t>(std::count_if(e.fixtures.begin(),e.fixtures.end(),[&](int fixture){
                const auto& selected=programmer->selection();return std::find(selected.begin(),selected.end(),fixture)!=selected.end();
            }));
            if(!count)continue;
        }
        const double cycle=e.period>0?console.effect_clock()/e.period+e.phase:0.;
        out.push_back({e.number,e.name.empty()?"Effect "+std::to_string(e.number):e.name,e.form,count,
                       e.period>0?60.*console.effect_speed()/e.period:0.,cycle-std::floor(cycle),EffectEngine::sample(e,console.effect_clock())});
    }
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.number<b.number;});
    return out;
}
MonitorSequenceModel monitor_sequence_model(const Console& console,const MonitorWindowSettings& st,const MonitorMetadata& meta){
    MonitorSequenceModel model;
    if(st.sequence_link==MonitorSequenceLink::LastGo){
        if(auto last=console.last_started_info_object()){
            model.sequence=last->primary;
            const auto index=console.last_go_executor();
            if(index>=0&&console.executors()&&console.executors()->sequence_of(static_cast<std::size_t>(index))==model.sequence)
                model.executor=static_cast<std::size_t>(index);
        }
    }else{
        model.sequence=console.selected_sequence();
        if(model.sequence>0)model.executor=console.selected_executor_slot();
    }
    if(model.sequence<=0){model.title="Sequence Info";return model;}
    model.title=(model.executor&&console.executors()?"Info E: "+executor_name(*console.executors(),*model.executor)+" ":"Info ")+named(meta,model.sequence);
    const int active=console.sequence_active(model.sequence)?console.current_cue_of(model.sequence):0;
    for(const auto& cue:console.cues()){
        if(cue.sequence!=model.sequence)continue;
        InfoObjectKey key{InfoObjectKind::Cue,cue.sequence,cue.number};
        const bool known=console.info_note_known(key);
        model.notes_available=model.notes_available&&known;
        auto note=known?std::string(console.info_notes().text(key)):std::string{};
        if(!st.show_empty&&known&&note.empty())continue;
        model.entries.push_back({key,std::to_string(cue.number)+": "+(cue.label.empty()?"Cue":cue.label),std::move(note),cue.number==active,known});
    }
    std::sort(model.entries.begin(),model.entries.end(),[](const auto& a,const auto& b){return a.key.secondary<b.key.secondary;});
    return model;
}

Rect MonitorWindowLayout::row_rect(std::size_t row) const {
    if(row>=visible_rows(*this))return {};
    return {table_rows.x,table_rows.y+static_cast<int>(row)*row_height,table_rows.w,row_height};
}

MonitorWindowLayout monitor_window_layout(Rect frame,MonitorWindowKind kind,const MonitorWindowState& state){
    MonitorWindowLayout l;l.frame=frame;
    if(frame.w<20||frame.h<20)return l;
    const auto& st=state.settings;
    l.font=std::clamp(st.font_size,10,22);
    const int title_h=std::clamp(std::min(frame.h/4,frame.w/5),18,38);
    const Rect top=sub(frame,0,0,frame.w,title_h);
    l.title=top;
    const int buttons=kind==MonitorWindowKind::Clock?(st.clock_mode==MonitorClockMode::Timer?4:1):4;
    int title_w=frame.w;
    if(kind==MonitorWindowKind::Clock)title_w=buttons==4?frame.w*52/100:frame.w*88/100;
    else if(kind==MonitorWindowKind::RunningPlaybacks)title_w=frame.w*40/100;
    else if(kind==MonitorWindowKind::RunningEffects)title_w=frame.w*40/100;
    else title_w=frame.w*39/100;
    title_w=std::clamp(title_w,1,frame.w);
    l.title={top.x,top.y,title_w,title_h};
    l.options=inset({l.title.x,l.title.y,std::min(title_h,l.title.w),title_h},std::max(1,title_h/9));
    const Rect controls{top.x+title_w,top.y,frame.w-title_w,title_h};
    if(kind==MonitorWindowKind::Clock&&buttons==1)l.title_buttons[3]=inset(controls,1);
    else for(int i=0;i<buttons;++i)l.title_buttons[static_cast<std::size_t>(i)]=inset(split(controls,i,buttons),1);
    l.body=inset(sub(frame,0,title_h,frame.w,frame.h-title_h),1);
    l.row_height=std::max(l.font+5,16);
    if(kind==MonitorWindowKind::RunningPlaybacks){
        const int tabs_h=std::min(l.body.h/3,std::max(title_h,18));
        const int first=std::clamp(static_cast<int>(std::min<std::size_t>(state.tab_first,7)),0,7);
        const int count=std::min(8-first,std::max(1,l.body.w/std::max(54,l.font*5)));
        Rect tabbar=sub(l.body,1,1,l.body.w-2,tabs_h-1);
        if(first>0||first+count<8){
            const int arrow_w=std::min(tabbar.w/4,title_h);
            l.status={tabbar.x+tabbar.w-arrow_w,tabbar.y,arrow_w,tabbar.h};
            tabbar.w-=arrow_w;
        }
        for(int i=0;i<count;++i)l.tabs[static_cast<std::size_t>(first+i)]=inset(split(tabbar,i,count),1);
        l.table_header=sub(l.body,2,tabs_h,l.body.w-10,l.row_height);
        const int controls_h=st.link_encoders?std::min(l.body.h/4,title_h):0;
        l.table_rows=sub(l.body,2,tabs_h+l.row_height,l.body.w-10,l.body.h-tabs_h-l.row_height-controls_h-2);
        l.scrollbar=sub(l.body,l.body.w-7,tabs_h+l.row_height,5,l.table_rows.h);
        if(controls_h){
            l.linked_controls=sub(l.body,2,l.body.h-controls_h,l.body.w-4,controls_h-1);
            for(int i=0;i<4;++i)l.playback_actions[static_cast<std::size_t>(i)]=inset(split(l.linked_controls,i,4),1);
        }
        // MA's Type column belongs only to All. Info is optional.
        static constexpr std::array<int,9> widths{11,11,18,10,8,11,17,14,20};
        int total=0;std::array<bool,9> enabled{true,true,true,st.playback_tab==MonitorPlaybackTab::All,true,true,true,true,st.show_info};
        if(st.playback_tab!=MonitorPlaybackTab::All&&st.playback_tab!=MonitorPlaybackTab::Sequence&&st.playback_tab!=MonitorPlaybackTab::Chaser){enabled[0]=enabled[1]=enabled[5]=false;}
        for(std::size_t i=0;i<enabled.size();++i)if(enabled[i])total+=widths[i];
        int used=0;for(std::size_t i=0;i<enabled.size();++i)if(enabled[i]){
            const int x0=l.table_header.w*used/total;
            used+=widths[i];
            const int x1=l.table_header.w*used/total;
            l.columns[i]={l.table_header.x+x0,l.table_header.y,x1-x0,l.table_header.h};
        }
    }else if(kind==MonitorWindowKind::RunningEffects){
        const int actions_h=std::min(l.body.h/3,2*std::max(16,title_h*2/3));
        const int column_h=std::max(0,l.body.h-actions_h);
        Rect columns=sub(l.body,0,0,l.body.w,column_h);
        std::array<bool,4> shown{st.show_executor_effects,st.show_pool_effects,true,true};
        const int count=static_cast<int>(std::count(shown.begin(),shown.end(),true));
        int n=0;
        for(std::size_t i=0;i<shown.size();++i)if(shown[i]){
            l.effect_columns[i]=inset(split(columns,n,count),1);
            auto lower=split(sub(l.body,0,column_h,l.body.w,actions_h),n,count);
            auto first=split(lower,0,2,false),second=split(lower,1,2,false);
            l.effect_actions[i][0]=inset(split(first,0,2),1);
            l.effect_actions[i][1]=inset(split(first,1,2),1);
            l.effect_actions[i][2]=inset(split(second,0,2),1);++n;
        }
        // Local independent effects aren't executor/pool/sequence playback.
        // Show an explicitly labeled local section only when active.
        const int head_h=std::min(title_h,column_h);
        l.local_effects=inset(sub(l.body,1,head_h,l.body.w-2,column_h-head_h),2);
        l.local_all_off=sub(l.local_effects,std::max(0,l.local_effects.w-title_h*2),0,std::min(l.local_effects.w,title_h*2),std::min(title_h,l.local_effects.h));
        l.table_rows=sub(l.local_effects,2,std::min(title_h,l.local_effects.h),l.local_effects.w-8,std::max(0,l.local_effects.h-title_h-2));
        l.scrollbar=sub(l.local_effects,l.local_effects.w-6,std::min(title_h,l.local_effects.h),5,l.table_rows.h);
    }else if(kind==MonitorWindowKind::SequenceInfo){
        l.row_height=std::max(13,l.font+3);
        l.table_rows=sub(l.body,1,1,l.body.w-9,l.body.h-2);
        l.scrollbar=sub(l.body,l.body.w-7,3,5,l.body.h-6);
    }
    return l;
}

void render_monitor_window(Surface& target,const Theme& theme,Rect frame,const Console& console,const Programmer* programmer,
                           const MonitorWindowState& state,MonitorWindowKind kind,const MonitorMetadata& meta,std::time_t now){
    if(frame.empty()||frame.w>8192||frame.h>8192)return;
    const Rect local{0,0,frame.w,frame.h};auto l=monitor_window_layout(local,kind,state);
    Surface s(frame.w,frame.h);s.clear(theme.background);
    const auto& st=state.settings;
    std::string heading=kind_title(kind);
    if(kind==MonitorWindowKind::Clock){
        if(st.clock_mode==MonitorClockMode::Timer){
            const int n=monitor_clock_timer(console,st);
            if(auto timer=console.timer(n))heading=(timer->countdown?"Countdown ":"Stopwatch ")+std::to_string(n)+" "+timer->name;
            else heading="No Timer";
        }else if(st.clock_mode==MonitorClockMode::Timecode){
            const auto& timecode=console.timecode_store();
            const auto* clock=timecode.clock(timecode.selected_slot());
            heading="Timecode Slot "+std::to_string(timecode.selected_slot())+(clock&&clock->generated?" (Local)":" (No signal)");
        }else if(st.clock_mode==MonitorClockMode::System&&!st.clock_label.empty())heading=st.clock_label;
    }
    MonitorSequenceModel seq;
    if(kind==MonitorWindowKind::SequenceInfo){seq=monitor_sequence_model(console,st,meta);heading=seq.title;}
    title(s,l,heading);
    if(!l.body.empty()){
        s.rounded_rect(l.body.x,l.body.y,l.body.w,l.body.h,3,kind==MonitorWindowKind::Clock?0:kDark);
        s.rounded_frame(l.body.x,l.body.y,l.body.w,l.body.h,3,kGold,1);
    }
    if(kind==MonitorWindowKind::Clock){
        const auto mode=st.clock_mode==MonitorClockMode::System?"System\nClock":st.clock_mode==MonitorClockMode::Timer?"Timer":"Timecode";
        button(s,l.title_buttons[3],mode,l.font);
        if(st.clock_mode==MonitorClockMode::Timer){
            button(s,l.title_buttons[0],"Start/\nStop",l.font,console.timer(monitor_clock_timer(console,st))&&console.timer(monitor_clock_timer(console,st))->running);
            button(s,l.title_buttons[1],"Reset",l.font);
            button(s,l.title_buttons[2],st.timer_number?"Timer "+std::to_string(st.timer_number):"Link\nSelected",l.font,state.chooser_open);
        }
        const auto value=monitor_clock_text(console,st,now);
        const auto body=inset(l.body,3);
        if(value=="Timecode unavailable"||value=="No Timer"||value=="Clock unavailable")caption(s,body,value,std::max(l.font,14),0xBBBBBB);
        else if(st.clock_mode==MonitorClockMode::System&&st.clock_readout==MonitorClockReadout::Analog){
            if(const auto current=shifted_time(now,st))draw_analog(s,body,*current);
        }else draw_digits(s,body,value,st.clock_mode==MonitorClockMode::Timer?0x8179FF:0xF5C300);
        if(state.chooser_open&&st.clock_mode==MonitorClockMode::Timer){
            s.fill_rect(body.x,body.y,body.w,body.h,0);
            const int row_h=std::max(14,l.font+5);
            std::vector<std::pair<int,std::string>> timers{{0,"Link Selected"}};
            for(const auto& [n,t]:console.timers())timers.push_back({n,"Timer "+std::to_string(n)+" "+t.name});
            const auto count=static_cast<std::size_t>(body.h/row_h);
            const auto offset=std::min(state.scroll,max_scroll(timers.size(),count));
            for(std::size_t i=0;i<count&&offset+i<timers.size();++i){
                auto r=sub(body,2,static_cast<int>(i)*row_h,body.w-4,row_h);
                button(s,r,timers[offset+i].second,l.font,timers[offset+i].first==st.timer_number);
            }
        }
    }else if(kind==MonitorWindowKind::RunningPlaybacks){
        const std::array<bool,4> active{st.my_playbacks,st.preview_playbacks,st.link_encoders,st.off_mode};
        const std::array<const char*,4> names{"Only My\nPlaybacks","Only Preview\nPlaybacks","Link\nEncoders","Off\nMode"};
        for(std::size_t i=0;i<names.size();++i)button(s,l.title_buttons[i],names[i],l.font,active[i],0x2119A2);
        auto all_settings=st;all_settings.playback_tab=MonitorPlaybackTab::All;
        const auto all=monitor_playback_rows(console,all_settings,meta);
        const auto rows=monitor_playback_rows(console,st,meta);
        for(std::size_t i=0;i<l.tabs.size();++i)if(!l.tabs[i].empty()){
            const auto tab=static_cast<MonitorPlaybackTab>(i);
            const auto n=std::count_if(all.begin(),all.end(),[&](const auto& r){return is_tab(tab,r.id.kind);});
            button(s,l.tabs[i],std::string(kPlaybackTabs[i])+(n?" ("+std::to_string(n)+")":""),l.font,st.playback_tab==tab);
        }
        if(!l.status.empty())button(s,l.status,l.tabs.back().empty()? ">" : "<",l.font,true);
        const std::array<const char*,9> labels{"Exec","Priority","Name","Type","No.","Cue Number","Cue Name","Master","Info"};
        for(std::size_t i=0;i<l.columns.size();++i)if(!l.columns[i].empty()){
            const auto r=l.columns[i];s.frame_rect(r.x,r.y,r.w,r.h,kGold);caption(s,r,labels[i],l.font);
        }
        const auto count=visible_rows(l),scroll=std::min(state.scroll,max_scroll(rows.size(),count));
        for(std::size_t i=0;i<count&&i+scroll<rows.size();++i){
            const auto& row=rows[i+scroll];auto rect=l.row_rect(i);
            const auto color=row.id.kind==MonitorPlaybackKind::Sequence?0x626000:row.id.kind==MonitorPlaybackKind::Effect?0x63306A:0x4A4A4A;
            s.fill_rect(rect.x,rect.y,rect.w,rect.h,color);
            const std::array<std::string,9> cells{row.executor_name,row.priority,row.name,row.id.kind==MonitorPlaybackKind::Sequence?"Sequence":row.id.kind==MonitorPlaybackKind::Effect?"Local Effect":"Timer",std::to_string(row.id.number),row.cue?std::to_string(row.cue):"",row.cue_name+(row.paused?" [Paused]":""),row.master?number_text(*row.master*100,0)+"%":"",row.info};
            for(std::size_t col=0;col<l.columns.size();++col)if(!l.columns[col].empty()){
                const Rect r{l.columns[col].x,rect.y,l.columns[col].w,rect.h};s.frame_rect(r.x,r.y,r.w,r.h,kGold);caption(s,r,cells[col],l.font,0xF0F0F0);
            }
            if(state.selected_playback==row.id)s.frame_rect(rect.x,rect.y,rect.w,rect.h,0xFFFFFF);
        }
        bar(s,l.scrollbar,rows.size(),count,scroll);
        if(st.link_encoders){
            const std::array<const char*,4> keys{"Go-","Go+","Pause","Off"};
            for(std::size_t i=0;i<keys.size();++i)button(s,l.playback_actions[i],keys[i],l.font,state.selected_playback.has_value());
        }
    }else if(kind==MonitorWindowKind::RunningEffects){
        button(s,l.title_buttons[0],"Follow Selection",l.font,st.follow_selection,0x2119A2);
        button(s,l.title_buttons[1],"Release Mode",l.font,st.effect_mode==MonitorEffectMode::Release,0x2119A2);
        button(s,l.title_buttons[2],"Stomp Mode",l.font,st.effect_mode==MonitorEffectMode::Stomp,0x2119A2);
        button(s,l.title_buttons[3],"Off Mode",l.font,st.effect_mode==MonitorEffectMode::Off,0x2119A2);
        for(std::size_t i=0;i<l.effect_columns.size();++i)if(!l.effect_columns[i].empty()){
            const auto r=l.effect_columns[i];
            s.rounded_frame(r.x,r.y,r.w,r.h,3,kGold,1);
            auto head=sub(r,0,0,r.w,std::min(l.title.h,r.h));
            s.rounded_rect(head.x,head.y,head.w,head.h,3,kBlue);caption(s,head,kEffectColumns[i],l.font);
            const std::array<const char*,3> verbs{"All Off","All Stomp","All Release"};
            for(std::size_t a=0;a<3;++a)button(s,l.effect_actions[i][a],std::string(kEffectColumns[i])+"\n"+verbs[a],l.font);
        }
        const auto rows=monitor_effect_rows(console,programmer,st);
        if(!rows.empty()||meta.unexecutable_effect_count>0){
            auto r=l.local_effects;
            s.fill_rect(r.x,r.y,r.w,r.h,0x252229);s.frame_rect(r.x,r.y,r.w,r.h,0xA279B3);
            Rect header=sub(r,0,0,std::max(0,r.w-l.local_all_off.w),std::min(l.title.h,r.h));
            caption(s,header,"Local active effects ("+std::to_string(rows.size())+")",l.font,0xF0D8FF,false);
            if(!rows.empty())button(s,l.local_all_off,"Local All Off",l.font);
            const auto visible=visible_rows(l),scroll=std::min(state.scroll,max_scroll(rows.size(),visible));
            for(std::size_t i=0;i<visible&&i+scroll<rows.size();++i){
                const auto& row=rows[i+scroll];auto rect=l.row_rect(i);s.fill_rect(rect.x,rect.y,rect.w,rect.h,0x513459);s.frame_rect(rect.x,rect.y,rect.w,rect.h,kGold);
                caption(s,rect,std::to_string(row.number)+" "+row.name+" "+row.form+" | "+number_text(row.bpm)+" BPM | "+std::to_string(row.fixture_count)+" fixtures | "+number_text(row.phase*360,0)+" deg | "+number_text(row.sample)+"%",l.font,0xEEDDFF,false);
            }
            if(meta.unexecutable_effect_count>0&&rows.size()<visible){
                auto rect=l.row_rect(rows.size());caption(s,rect,std::to_string(meta.unexecutable_effect_count)+" native effect definitions not executable",l.font,0xF2B84A,false);
            }
            bar(s,l.scrollbar,rows.size(),visible,scroll);
        }
    }else{
        button(s,l.title_buttons[0],st.sequence_link==MonitorSequenceLink::Selected?"Link\nSelected":"Link\nLast Go",l.font, false,0x2119A2);
        button(s,l.title_buttons[1],"Auto\nScroll",l.font,st.auto_scroll,0x2119A2);
        button(s,l.title_buttons[2],"Show\nEmpty",l.font,st.show_empty,0x2119A2);
        button(s,l.title_buttons[3],"Edit",l.font,state.sequence_edit,0x2119A2);
        {
            const auto lines=seq_lines(seq);const auto visible=visible_rows(l),scroll=seq_scroll(state,lines,visible);
            for(std::size_t i=0;i<visible&&i+scroll<lines.size();++i){
                const auto& line=lines[scroll+i];auto rect=l.row_rect(i);
                if(line.heading)caption(s,rect,line.text,l.font,line.active?0xFFFF00:0x00DC00,false);
                else{
                    s.disc(static_cast<float>(rect.x)+std::min(7.f,static_cast<float>(rect.w)*.1f),static_cast<float>(rect.y)+static_cast<float>(rect.h)*.5f,3.0f,0xE5BC29);
                    caption(s,{rect.x+20,rect.y,std::max(0,rect.w-20),rect.h},line.text,l.font,line.note_known?0xEEEEEE:0xF2B84A,false);
                }
                if(line.heading&&state.sequence_edit&&line.note_known){
                    s.disc(static_cast<float>(rect.x+rect.w-10),static_cast<float>(rect.y)+static_cast<float>(rect.h)*.5f,3.f,0xFFCE29);
                    s.disc(static_cast<float>(rect.x+rect.w-4),static_cast<float>(rect.y)+static_cast<float>(rect.h)*.5f,1.8f,0xFFFFFF);
                }
            }
            bar(s,l.scrollbar,lines.size(),visible,scroll);
        }
    }
    if(state.options_open){
        const auto box=options_box(l);if(!box.empty()){
            s.fill_rect(box.x,box.y,box.w,box.h,0x111111);s.frame_rect(box.x,box.y,box.w,box.h,kGold);
            const auto labels=option_labels(state,kind);
            for(std::size_t i=0;i<labels.size();++i)button(s,option_rect(l,i,labels.size()),labels[i],l.font,option_on(state,kind,i));
        }
    }
    if(valid_edit(console,state)){
        const auto geometry=editor_layout(l);
        if(state.editor==MonitorEditor::CueInfo){
            render_info_window(s,theme,geometry,state.draft_state,draft_target(state),state.draft);
            const Rect all_title{geometry.frame.x,geometry.frame.y,geometry.frame.w,geometry.title.h};
            s.fill_rect(all_title.x,all_title.y,all_title.w,all_title.h,kBlue);
            caption(s,all_title,"Edit Info (Enter / Shift+Enter)",l.font,0xFFFFFF);
            button(s,{all_title.x+all_title.w-all_title.h,all_title.y,all_title.h,all_title.h},"X",l.font,true);
        }else{
            const auto box=options_box(l);s.fill_rect(box.x,box.y,box.w,box.h,0);s.frame_rect(box.x,box.y,box.w,box.h,kGold);
            caption(s,split(box,0,3,false),state.editor==MonitorEditor::ClockOffset?"Offset minutes (-1439 .. 1439)":"Label of System Clock",l.font,0xEEEEEE);
            caption(s,split(box,1,3,false),state.edit_buffer+"|",l.font,0xFFFFFF);
            caption(s,split(box,2,3,false),"Enter = Apply   Esc = Cancel",l.font,0xD6A700);
        }
    }
    if(l.frame.w>=12&&l.frame.h>=12)for(int y=2;y<10;y+=3)for(int x=2;x<=y;x+=3)s.put(s.width()-x-1,s.height()+y-11,0xC4970B);
    for(int y=0;y<frame.h;++y)for(int x=0;x<frame.w;++x)target.put(frame.x+x,frame.y+y,s.at(x,y));
}

void monitor_cancel_transient(MonitorWindowState& state){
    state.options_open=false;state.chooser_open=false;state.sequence_edit=false;state.selected_playback={};
    state.editor=MonitorEditor::Closed;state.editing_cue={};state.draft.clear();state.draft_state={};
    state.original_note.clear();state.edit_buffer.clear();state.caret=0;state.scroll=0;
}

MonitorWindowAction monitor_window_click(Console& console,Programmer& programmer,MonitorWindowState& state,MonitorWindowKind kind,
                                        Rect frame,int x,int y,int button_number,const MonitorMetadata& meta){
    if(!frame.contains(x,y))return {};
    auto l=monitor_window_layout(frame,kind,state);
    auto& st=state.settings;
    const auto consumed=MonitorWindowAction{true,true,{}};
    const int delta=button_number==4?-3:button_number==5?3:0;
    const auto font_cycle=[&]{st.font_size=st.font_size>=22?10:st.font_size+2;};
    if(state.editor!=MonitorEditor::Closed){
        if(!valid_edit(console,state)){monitor_cancel_transient(state);return {true,false,"Show changed; editor canceled"};}
        if(state.editor!=MonitorEditor::CueInfo)return consumed;
        auto geo=editor_layout(l);
        const auto top=geo.title;
        Rect close{geo.frame.x+geo.frame.w-top.h,geo.frame.y,top.h,top.h};
        if(close.contains(x,y)&&button_number==1){state.editor=MonitorEditor::Closed;state.editing_cue={};state.draft.clear();return consumed;}
        auto note=state.editing_cue?state.draft.text(*state.editing_cue):std::string_view{};
        if(delta){info_scroll(state.draft_state,geo,note,delta);return consumed;}
        const auto hit=info_window_hit(geo,state.draft_state,note,x,y);
        if(hit.kind==InfoHitKind::Text)static_cast<void>(info_focus_editor(state.draft_state,state.draft,draft_target(state),geo,hit.caret));
        else if(hit.kind==InfoHitKind::VerticalScroll||hit.kind==InfoHitKind::HorizontalScroll)
            info_scroll_to(state.draft_state,geo,note,hit.kind,hit.fraction);
        return consumed; // no click-through to underlying windows
    }
    if(l.options.contains(x,y)&&button_number==1){
        state.options_open=!state.options_open;state.chooser_open=false;return consumed;
    }
    if(state.options_open){
        if(button_number!=1)return consumed;
        const auto labels=option_labels(state,kind);
        for(std::size_t i=0;i<labels.size();++i)if(option_rect(l,i,labels.size()).contains(x,y)){
            if(i==labels.size()-1){state.options_open=false;return consumed;}
            if(kind==MonitorWindowKind::Clock){
                if(i==0){st.clock_readout=static_cast<MonitorClockReadout>((static_cast<int>(st.clock_readout)+1)%5);return consumed;}
                state.editor=i==1?MonitorEditor::ClockOffset:MonitorEditor::ClockLabel;state.editing_load_revision=console.load_revision();
                state.edit_buffer=i==1?std::to_string(st.clock_offset_minutes):st.clock_label;state.caret=state.edit_buffer.size();return consumed;
            }
            if(kind==MonitorWindowKind::RunningPlaybacks){
                if(i==0)st.my_playbacks=!st.my_playbacks;
                if(i==1)st.preview_playbacks=!st.preview_playbacks;
                if(i==2){st.link_encoders=!st.link_encoders;if(st.link_encoders)st.off_mode=false;}
                if(i==3){st.off_mode=!st.off_mode;if(st.off_mode)st.link_encoders=false;}
                if(i==4)st.show_info=!st.show_info;
                if(i==5)font_cycle();
                state.scroll=0;return consumed;
            }
            if(kind==MonitorWindowKind::RunningEffects){
                if(i==0)st.show_executor_effects=!st.show_executor_effects;
                if(i==1)st.show_pool_effects=!st.show_pool_effects;
                if(i==2)st.follow_selection=!st.follow_selection;
                state.scroll=0;return consumed;
            }
            if(kind==MonitorWindowKind::SequenceInfo&&i==0){font_cycle();return consumed;}
        }
        return consumed;
    }
    if(kind==MonitorWindowKind::Clock){
        if(l.title_buttons[3].contains(x,y)&&button_number==1){
            st.clock_mode=static_cast<MonitorClockMode>((static_cast<int>(st.clock_mode)+1)%3);state.chooser_open=false;state.scroll=0;
            return consumed;
        }
        if(st.clock_mode!=MonitorClockMode::Timer)return l.title.contains(x,y)?MonitorWindowAction{}:consumed;
        const int n=monitor_clock_timer(console,st);const std::string number=std::to_string(n);
        const auto* timer=console.timer(n);
        if(l.title_buttons[2].contains(x,y)&&button_number==1){state.chooser_open=!state.chooser_open;state.scroll=0;return consumed;}
        if(l.title_buttons[0].contains(x,y)&&button_number==1){
            if(!timer)return {true,false,"No Timer"};
            return command(console,programmer,(timer->running?"Pause Timer ":"Go Timer ")+number);
        }
        if(l.title_buttons[1].contains(x,y)&&button_number==1){
            if(!timer)return {true,false,"No Timer"};
            return command(console,programmer,"Top Timer "+number);
        }
        if(state.chooser_open){
            const auto body=inset(l.body,3);const int row_h=std::max(14,l.font+5);
            std::vector<int> choices{0};for(const auto& [id,t]:console.timers()){static_cast<void>(t);choices.push_back(id);}
            const auto visible=static_cast<std::size_t>(body.h/row_h),max=max_scroll(choices.size(),visible);
            state.scroll=std::min(state.scroll,max);
            if(delta){state.scroll=move_scroll(state.scroll,max,delta);return consumed;}
            if(body.contains(x,y)&&button_number==1){
                const auto row=static_cast<std::size_t>((y-body.y)/row_h);
                if(row<visible&&state.scroll+row<choices.size()){
                    st.timer_number=choices[state.scroll+row];state.chooser_open=false;state.scroll=0;
                }
            }return consumed;
        }
    }else if(kind==MonitorWindowKind::RunningPlaybacks){
        if(button_number==1){
            for(std::size_t i=0;i<4;++i)if(l.title_buttons[i].contains(x,y)){
                if(i==0)st.my_playbacks=!st.my_playbacks;
                else if(i==1)st.preview_playbacks=!st.preview_playbacks;
                else if(i==2){st.link_encoders=!st.link_encoders;if(st.link_encoders)st.off_mode=false;}
                else{st.off_mode=!st.off_mode;if(st.off_mode)st.link_encoders=false;}
                state.scroll=0;state.selected_playback.reset();return consumed;
            }
            if(l.status.contains(x,y)){
                if(!l.tabs.back().empty())state.tab_first=0;
                else {std::size_t next=state.tab_first;for(auto tab:l.tabs)if(!tab.empty())++next;state.tab_first=std::min<std::size_t>(next,7);}
                return consumed;
            }
            for(std::size_t i=0;i<8;++i)if(l.tabs[i].contains(x,y)){
                st.playback_tab=static_cast<MonitorPlaybackTab>(i);state.scroll=0;state.selected_playback.reset();return consumed;
            }
            for(std::size_t i=0;i<4;++i)if(l.playback_actions[i].contains(x,y)){
                if(!state.selected_playback)return {true,false,"Select a running playback"};
                const auto current=monitor_playback_rows(console,st,meta);
                if(std::none_of(current.begin(),current.end(),[&](const auto& row){return row.id==state.selected_playback;}))
                    return {true,false,"Playback is no longer visible or active"};
                constexpr ButtonFunction actions[]{ButtonFunction::GoBack,ButtonFunction::Go,ButtonFunction::Pause,ButtonFunction::Off};
                return playback_action(console,programmer,*state.selected_playback,actions[i]);
            }
        }
        const auto rows=monitor_playback_rows(console,st,meta);
        const auto visible=visible_rows(l),max=max_scroll(rows.size(),visible);
        state.scroll=std::min(state.scroll,max);
        if(delta){state.scroll=move_scroll(state.scroll,max,delta);return consumed;}
        if(l.scrollbar.contains(x,y)&&button_number==1){
            state.scroll=static_cast<std::size_t>(std::llround(static_cast<double>(max)*(y-l.scrollbar.y)/std::max(1,l.scrollbar.h-1)));return consumed;
        }
        if(l.table_rows.contains(x,y)&&button_number==1){
            const auto index=static_cast<std::size_t>((y-l.table_rows.y)/l.row_height);
            if(index>=visible||index+state.scroll>=rows.size())return consumed;
            const auto id=rows[index+state.scroll].id;
            if(st.off_mode){state.selected_playback.reset();return playback_action(console,programmer,id,ButtonFunction::Off);}
            state.selected_playback=id;
            return consumed; // inspection never starts, selects, or releases a sequence
        }
    }else if(kind==MonitorWindowKind::RunningEffects){
        if(button_number==1)for(std::size_t i=0;i<4;++i)if(l.title_buttons[i].contains(x,y)){
            if(i==0){st.follow_selection=!st.follow_selection;state.scroll=0;return consumed;}
            const auto mode=static_cast<MonitorEffectMode>(i);
            st.effect_mode=st.effect_mode==mode?MonitorEffectMode::Observe:mode;
            return consumed;
        }
        const auto rows=monitor_effect_rows(console,&programmer,st);
        const auto visible=visible_rows(l),max=max_scroll(rows.size(),visible);
        state.scroll=std::min(state.scroll,max);
        const auto stop=[&](const std::vector<MonitorEffectRow>& selected)->MonitorWindowAction{
            std::vector<int> ids;
            for(const auto& r:selected){
                const auto* effect=console.effects().find(r.number);
                if(!effect||!console.effects().active(r.number)||r.fixture_count!=effect->fixtures.size())
                    return {true,false,"Follow Selection: partial local effect Stop is unsupported; no effect changed"};
                ids.push_back(r.number);
            }
            if(ids.empty())return {true,false,"No active local effect"};
            return answer(console.stop_effects(ids));
        };
        if(!rows.empty()||meta.unexecutable_effect_count){
            if(delta){state.scroll=move_scroll(state.scroll,max,delta);return consumed;}
            if(button_number==1&&l.local_all_off.contains(x,y)&&!rows.empty())return stop(rows);
            if(button_number==1&&l.scrollbar.contains(x,y)){
                state.scroll=static_cast<std::size_t>(std::llround(static_cast<double>(max)*(y-l.scrollbar.y)/std::max(1,l.scrollbar.h-1)));return consumed;
            }
            if(button_number==1&&l.table_rows.contains(x,y)){
                const auto index=static_cast<std::size_t>((y-l.table_rows.y)/l.row_height);
                if(index>=visible||index+state.scroll>=rows.size())return consumed;
                if(st.effect_mode==MonitorEffectMode::Off)return stop({rows[index+state.scroll]});
                if(st.effect_mode!=MonitorEffectMode::Observe)
                    return {true,false,"Stomp / Release require native effect programmer layers; no output changed"};
                console.set_selected_effect(rows[index+state.scroll].number);
                return {true,true,"Selected local effect "+std::to_string(rows[index+state.scroll].number)};
            }
        }
        if(button_number==1)for(const auto& column:l.effect_actions)for(const auto& action:column)if(action.contains(x,y))
            return {true,false,"No executable effects in this playback class; no output changed"};
    }else if(kind==MonitorWindowKind::SequenceInfo){
        if(button_number==1)for(std::size_t i=0;i<4;++i)if(l.title_buttons[i].contains(x,y)){
            if(i==0){st.sequence_link=st.sequence_link==MonitorSequenceLink::Selected?MonitorSequenceLink::LastGo:MonitorSequenceLink::Selected;state.scroll=0;}
            if(i==1)st.auto_scroll=!st.auto_scroll;
            if(i==2){st.show_empty=!st.show_empty;state.scroll=0;}
            if(i==3){
                const auto model=monitor_sequence_model(console,st,meta);
                if(!state.sequence_edit&&!model.entries.empty()&&std::none_of(model.entries.begin(),model.entries.end(),[](const auto& entry){return entry.note_known;}))
                    return {true,false,"Native cue Info not decoded; editing refused"};
                state.sequence_edit=!state.sequence_edit;
            }
            return consumed;
        }
        const auto model=monitor_sequence_model(console,st,meta);
        auto rows=seq_lines(model);const auto visible=visible_rows(l),max=max_scroll(rows.size(),visible);
        state.scroll=seq_scroll(state,rows,visible);
        if(delta){state.scroll=move_scroll(state.scroll,max,delta);st.auto_scroll=false;return consumed;}
        if(l.scrollbar.contains(x,y)&&button_number==1){
            state.scroll=static_cast<std::size_t>(std::llround(static_cast<double>(max)*(y-l.scrollbar.y)/std::max(1,l.scrollbar.h-1)));st.auto_scroll=false;return consumed;
        }
        if(l.table_rows.contains(x,y)&&state.sequence_edit&&button_number==1){
            const auto row=static_cast<std::size_t>((y-l.table_rows.y)/l.row_height);
            if(row>=visible||row+state.scroll>=rows.size())return consumed;
            const auto key=rows[row+state.scroll].key;
            if(!console.info_note_known(key))return {true,false,"Native cue Info not decoded; editing refused"};
            if(!console.find_cue(key.primary,key.secondary))return {true,false,"Cue no longer exists"};
            state.editing_cue=key;state.editing_load_revision=console.load_revision();
            state.original_note=std::string(console.info_notes().text(key));state.draft.clear();state.draft_state={};
            std::string error;
            if(!state.draft.set(key,state.original_note,error)){state.editing_cue.reset();return {true,false,error};}
            state.editor=MonitorEditor::CueInfo;
            const auto ok=info_focus_editor(state.draft_state,state.draft,draft_target(state),editor_layout(l),state.original_note.size());
            if(!ok){state.editor=MonitorEditor::Closed;state.editing_cue.reset();return {true,false,"Cue Info editor does not fit"};}
            return consumed;
        }
    }
    return l.title.contains(x,y)?MonitorWindowAction{}:consumed;
}

MonitorWindowAction monitor_window_edit_key(Console& console,MonitorWindowState& state,MonitorWindowKind kind,Rect frame,InfoEditKey action,std::string_view text,bool shift){
    if(state.editor==MonitorEditor::Closed)return {};
    if(!valid_edit(console,state)){monitor_cancel_transient(state);return {true,false,"Show changed; editor canceled"};}
    const auto close=[&]{state.editor=MonitorEditor::Closed;state.editing_cue.reset();state.draft.clear();state.draft_state={};state.edit_buffer.clear();state.original_note.clear();};
    if(action==InfoEditKey::Escape){close();return {true,true,"Edit canceled"};}
    if(state.editor==MonitorEditor::CueInfo){
        if(!state.editing_cue||!console.info_note_known(*state.editing_cue)||!console.find_cue(state.editing_cue->primary,state.editing_cue->secondary)){
            close();return {true,false,"Cue Info is no longer available"};
        }
        if(action==InfoEditKey::Enter&&!shift){
            const auto key=*state.editing_cue;
            if(console.info_notes().text(key)!=state.original_note){close();return {true,false,"Cue Info changed elsewhere; reopen editor"};}
            std::string error;
            if(!console.info_notes().set(key,state.draft.text(key),error))return {true,false,error};
            close();return {true,true,"Cue Info updated"};
        }
        const auto result=info_edit_key(state.draft_state,state.draft,draft_target(state),editor_layout(monitor_window_layout(frame,kind,state)),action,text,shift);
        return {true,result.ok,result.message};
    }
    if(action==InfoEditKey::Enter){
        if(state.editor==MonitorEditor::ClockOffset){
            int minutes=0;auto first=state.edit_buffer.data();auto last=first+state.edit_buffer.size();
            if(first!=last&&*first=='+')++first;
            const auto [end,ec]=std::from_chars(first,last,minutes);
            if(ec!=std::errc{}||end!=last||minutes<-1439||minutes>1439)return {true,false,"Clock offset must be -1439 through 1439 minutes"};
            state.settings.clock_offset_minutes=minutes;
        }else{
            std::string normalized,error;
            if(!normalize_info_note(state.edit_buffer,normalized,error)||normalized.find_first_of("\n\t")!=std::string::npos||normalized.size()>128)
                return {true,false,"Clock label must be a single UTF-8 line (128 bytes maximum)"};
            state.settings.clock_label=std::move(normalized);
        }
        close();return {true,true,"Clock settings updated"};
    }
    if(action==InfoEditKey::Insert){
        if(state.edit_buffer.size()+text.size()>128)return {true,false,"Text too long"};
        std::string normalized,error;if(!normalize_info_note(text,normalized,error)||normalized.find_first_of("\n\t")!=std::string::npos)return {true,false,"Single line text required"};
        if(state.editor==MonitorEditor::ClockOffset&&normalized.find_first_not_of("0123456789-+")!=std::string::npos)return {true,false,"Enter an offset in minutes"};
        state.edit_buffer.insert(state.caret,normalized);state.caret+=normalized.size();
    }else if(action==InfoEditKey::Backspace&&state.caret>0){
        auto start=state.caret-1;while(start>0&&(static_cast<unsigned char>(state.edit_buffer[start])&0xc0)==0x80)--start;
        state.edit_buffer.erase(start,state.caret-start);state.caret=start;
    }else if(action==InfoEditKey::Delete&&state.caret<state.edit_buffer.size()){
        auto end=state.caret+1;while(end<state.edit_buffer.size()&&(static_cast<unsigned char>(state.edit_buffer[end])&0xc0)==0x80)++end;
        state.edit_buffer.erase(state.caret,end-state.caret);
    }else if(action==InfoEditKey::Left&&state.caret){
        --state.caret;while(state.caret>0&&(static_cast<unsigned char>(state.edit_buffer[state.caret])&0xc0)==0x80)--state.caret;
    }else if(action==InfoEditKey::Right&&state.caret<state.edit_buffer.size()){
        ++state.caret;while(state.caret<state.edit_buffer.size()&&(static_cast<unsigned char>(state.edit_buffer[state.caret])&0xc0)==0x80)++state.caret;
    }else if(action==InfoEditKey::Home)state.caret=0;
    else if(action==InfoEditKey::End)state.caret=state.edit_buffer.size();
    else if(action==InfoEditKey::SelectAll){state.edit_buffer.clear();state.caret=0;}
    return {true,true,{}};
}
} // namespace gma2port

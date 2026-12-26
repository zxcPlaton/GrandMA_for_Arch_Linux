#include "gma2port/timer_pool_window.hpp"
#include "gma2port/console.hpp"
#include "gma2port/font.hpp"
#include "gma2port/ui.hpp"
#include <algorithm>
#include <cmath>
#include <charconv>
#include <iomanip>
#include <locale>
#include <sstream>
namespace gma2port {
namespace {
constexpr unsigned kMaxTimer=9999;
Rect inset(Rect r,int n){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
void clip_text(Surface& s,Rect r,std::string text,std::uint32_t color,int font=10,bool center=false){
    if(r.empty()||r.w<4||r.h<font)return;
    while(!text.empty()&&stroke_text_width(text,font)>r.w-4){auto n=text.size()-1;while(n&&(static_cast<unsigned char>(text[n])&0xc0)==0x80)--n;text.resize(n);}
    if(!text.empty())s.stroke_text_line(r.x+(center?std::max(2,(r.w-stroke_text_width(text,font))/2):2),r.y+(r.h-font)/2,text,color,font);
}
void key(Surface& s,const Theme& t,Rect r,std::string label,bool active=false){
    if(r.empty())return;
    s.rounded_rect(r.x,r.y,r.w,r.h,2,active?t.tab_selected:t.key_face);s.rounded_frame(r.x,r.y,r.w,r.h,2,t.accent_dim,1);
    clip_text(s,r,std::move(label),active?t.accent:t.text,10,true);
}
std::string secs(double v){char b[64]{};const auto [end,error]=std::to_chars(b,b+sizeof b,v);return error==std::errc{}?std::string(b,end):std::string{};}
std::string clock_text(double v,bool countdown){
    if(!std::isfinite(v))return "--:--";
    const auto ticks=static_cast<long long>(std::llround(std::clamp(std::abs(v),0.,99999999.)*100.));
    const auto sec=ticks/100;std::ostringstream s;s.imbue(std::locale::classic());
    if(!countdown)s<<'+';else if(v<0)s<<'-';
    if(sec>=3600)s<<sec/3600<<':';
    s<<std::setfill('0')<<std::setw(2)<<(sec/60)%60<<':'<<std::setw(2)<<sec%60<<'.'<<std::setw(2)<<ticks%100;
    return s.str();
}
TimerGridAction fail(std::string msg,unsigned slot=0){return {true,false,slot,{},std::move(msg),false,false};}
TimerGridAction yes(std::string msg={},unsigned slot=0){return {true,true,slot,{},std::move(msg),false,false};}
TimerGridAction command(unsigned slot,std::string cmd,std::string msg={}){return {true,true,slot,std::move(cmd),std::move(msg),false,false};}
const NativeTimerObject* native_object(const SessionState& session,unsigned slot){
    if(!session.console)return nullptr;
    const auto& objects=session.console->stage6().auxiliary.native_timers.objects;const auto it=objects.find(slot);return it==objects.end()?nullptr:&it->second;
}
bool label_ok(std::string_view value){
    if(value.empty()||value.size()>128)return false;
    for(std::size_t i=0;i<value.size();){const auto b=static_cast<unsigned char>(value[i++]);
        if(b<0x80){if(b<0x20||b==0x7f||b=='"'||b=='\\')return false;continue;}
        unsigned n=0,v=0,lo=0;if(b>=0xc2&&b<=0xdf){n=1;v=b&31;lo=0x80;}else if(b>=0xe0&&b<=0xef){n=2;v=b&15;lo=0x800;}else if(b>=0xf0&&b<=0xf4){n=3;v=b&7;lo=0x10000;}else return false;
        if(n>value.size()-i)return false;
        for(unsigned j=0;j<n;++j){const auto c=static_cast<unsigned char>(value[i++]);if((c&0xc0)!=0x80)return false;v=(v<<6)|(c&63);}
        if(v<lo||v>0x10ffff||(v>=0xd800&&v<=0xdfff)||(v>=0x80&&v<0xa0))return false;
    }return true;
}
std::optional<double> parse_seconds(const std::string& value){
    if(value.empty()||value.size()>16||!std::all_of(value.begin(),value.end(),[](char c){return (c>='0'&&c<='9')||c=='.';}))return {};
    try{std::size_t consumed=0;double v=std::stod(value,&consumed);if(consumed==value.size()&&std::isfinite(v)&&v>=.01&&v<=86399.99)return v;}catch(const std::exception&){}
    return {};
}
std::size_t prev(const std::string& s,std::size_t p){if(p==0)return 0;--p;while(p&&(static_cast<unsigned char>(s[p])&0xc0)==0x80)--p;return p;}
std::size_t next(const std::string& s,std::size_t p){if(p>=s.size())return s.size();++p;while(p<s.size()&&(static_cast<unsigned char>(s[p])&0xc0)==0x80)++p;return p;}
std::string& edit_value(TimerPoolEditor& d){return d.field==TimerPoolEditor::Field::Seconds?d.seconds:d.name;}
void focus(TimerPoolEditor& d,TimerPoolEditor::Field f){d.field=f;d.caret=edit_value(d).size();d.select_all=true;}
TimerGridAction open_editor(const SessionState& session,TimerPoolWindowState& st,unsigned slot){
    if(!session.console||!slot||slot>kMaxTimer)return fail("Timer inventory unavailable",slot);
    const auto item=timer_grid_slot(session,slot);if(!item.known||(!item.available&&item.occupied))return fail("Native Timer settings unavailable; cannot edit this slot",slot);
    if(slot==1||item.locked||native_object(session,slot))return fail("Stock/native Timer settings are read only",slot);
    const auto* source=session.console->timer(static_cast<int>(slot));
    if(source&&(source->running||source->paused))return fail("Off Timer before editing its settings",slot);
    TimerPoolEditor d;d.slot=slot;d.load_revision=session.console->load_revision();d.existed=source!=nullptr;
    if(source){d.original_name=source->name;d.original_countdown=source->countdown;d.original_reset=source->when_restarting_reset;d.original_seconds=source->countdown_time;
        d.name=source->name;d.countdown=source->countdown;d.restart_reset=source->when_restarting_reset;if(source->countdown_time>0)d.seconds=secs(source->countdown_time);}
    else d.name="Timer "+std::to_string(slot);
    st.editor=std::move(d);st.options=false;return yes("Edit local supported Timer settings",slot);
}
TimerGridAction prepare_commit(const SessionState& session,TimerPoolWindowState& st){
    if(!st.editor)return fail("No Timer editor");
    auto& d=*st.editor;
    auto refuse=[&](std::string m){d.notice=m;return fail(std::move(m),d.slot);};
    if(!session.console||session.console->load_revision()!=d.load_revision)return refuse("Show changed; reopen Timer editor");
    const auto item=timer_grid_slot(session,d.slot);const auto* now=session.console->timer(static_cast<int>(d.slot));
    if(!item.known||item.locked||native_object(session,d.slot)||(now!=nullptr)!=d.existed||
       (now&&(now->running||now->paused||now->name!=d.original_name||now->countdown!=d.original_countdown||now->when_restarting_reset!=d.original_reset||now->countdown_time!=d.original_seconds)))return refuse("Timer changed or is read only; reopen editor");
    if((!d.existed||d.name!=d.original_name)&&!label_ok(d.name))return refuse("Name must be 1–128 printable UTF-8 bytes without quotes or backslash");
    const auto duration=d.countdown?parse_seconds(d.seconds):std::optional<double>{};
    if(d.countdown&&!duration)return refuse("Countdown must be 0.01..86399.99 seconds");
    std::ostringstream cmd;cmd.imbue(std::locale::classic());cmd<<"Assign Timer "<<d.slot;bool changed=false;
    if(!d.existed||d.name!=d.original_name){cmd<<" /name = "<<std::quoted(d.name);changed=true;}
    if(!d.existed||d.countdown!=d.original_countdown){cmd<<" /timermode = "<<(d.countdown?"Countdown":"Stopwatch");changed=true;}
    if(!d.existed||d.restart_reset!=d.original_reset){cmd<<" /whenrestarting = "<<(d.restart_reset?"Reset":"Continue");changed=true;}
    if(duration&&(!d.existed||!d.original_countdown||std::abs(*duration-d.original_seconds)>1e-8)){cmd<<" /countdowntime = "<<d.seconds;changed=true;}
    if(!changed){const auto slot=d.slot;st.editor.reset();return yes("Timer settings unchanged",slot);}
    auto out=command(d.slot,cmd.str(),"Apply supported Timer settings");out.commit_editor=true;return out;
}
} // namespace
TimerGridLayout timer_grid_layout(Rect body,PoolGridShape shape,const TimerPoolWindowState& st){
    TimerGridLayout l;if(!shape.valid()||body.w<20||body.h<34)return l;
    if(!shape.columns){const int c=std::clamp(body.w/86,1,128),r=std::min(std::clamp(body.h/78,1,128),4096/c);shape={c,r};}
    l.grid=pool_grid_layout(body,shape);l.header=pool_grid_header(l.grid);
    l.first_slot=std::clamp(st.first_slot,1,std::max(1,static_cast<int>(kMaxTimer)-std::max(1,l.grid.slot_count())+1));
    if(st.options||st.editor){const int w=std::min(480,body.w-12),h=std::min(st.editor?240:130,body.h-8);
        if(w<150||h<(st.editor?160:80))return l;
        l.dialog={body.x+(body.w-w)/2,body.y+(body.h-h)/2,w,h};
        const int title=std::clamp(h/7,20,30);l.close={l.dialog.x+w-title,l.dialog.y,title,title};
        if(st.editor){const int rh=(h-2*title-8)/5;const int x=l.dialog.x+5,y=l.dialog.y+title+3,gw=w-10;
            l.name={x,y,gw,rh-2};l.mode={x,y+rh,gw,rh-2};l.restart={x,y+2*rh,gw,rh-2};l.seconds={x,y+3*rh,gw,rh-2};l.notice={x,y+4*rh,gw,rh};
            l.cancel={x,l.dialog.y+h-title,gw/2-2,title-2};l.accept={x+gw/2,l.cancel.y,gw-gw/2,title-2};
        }else{l.action_mode={l.dialog.x+5,l.dialog.y+title+5,w-10,std::max(20,(h-title-16)/2)};l.delete_window={l.dialog.x+5,l.action_mode.y+l.action_mode.h+4,w-10,std::max(20,h-title-l.action_mode.h-15)};}
    }return l;
}
unsigned timer_grid_slot_at(const TimerGridLayout& l,int x,int y){const int i=pool_grid_at(l.grid,x,y);const int n=l.first_slot+i;return i>=0&&n>0&&n<=static_cast<int>(kMaxTimer)?static_cast<unsigned>(n):0;}
TimerGridSlot timer_grid_slot(const SessionState& session,unsigned slot){
    TimerGridSlot out;out.slot=slot;out.known=timer_pool_inventory_known(session);
    if(!slot||slot>kMaxTimer||!session.console)return out;
    const auto& c=*session.console;
    if(const auto* raw=native_object(session,slot)){out.known=true;out.occupied=true;out.locked=true;out.name=raw->name.empty()?"Native Timer "+std::to_string(slot):raw->name;}
    if(const auto* actual=c.timer(static_cast<int>(slot))){out.known=out.occupied=out.available=true;out.locked=out.locked||slot==1;
        out.name=actual->name.empty()?"Timer "+std::to_string(slot):actual->name;out.countdown=actual->countdown;out.running=actual->running;out.paused=actual->paused;
        out.selected=c.selected_timer()==static_cast<int>(slot);const auto value=c.timer_value(static_cast<int>(slot));if(std::isfinite(value))out.seconds=value;}
    return out;
}
void render_timer_pool(Surface& s,const Theme& t,Rect body,const SessionState& session,const TimerPoolWindowState& st,PoolGridShape shape){
    const auto l=timer_grid_layout(body,shape,st);if(body.empty())return;s.fill_rect(body.x,body.y,body.w,body.h,t.well);
    if(!l.header.empty()){
        s.rounded_rect(l.header.x,l.header.y,l.header.w,l.header.h,4,t.title_blue);s.rounded_frame(l.header.x,l.header.y,l.header.w,l.header.h,4,t.frame,1);
        const auto cx=static_cast<float>(l.header.x)+static_cast<float>(l.header.w)*.5f,cy=static_cast<float>(l.header.y)+static_cast<float>(l.header.h)*.31f;
        const auto radius=.19f*static_cast<float>(std::min(l.header.w,l.header.h));for(int i=10;i>=1;--i)s.disc(cx,cy,radius*static_cast<float>(i)/10.f,blend(0x664900,t.trackball,255-i*20));
        s.disc(cx-radius*.25f,cy-radius*.28f,radius*.21f,0xFFEB72);
        const int half=l.header.h/2;clip_text(s,{l.header.x,l.header.y+half,l.header.w,l.header.h-half},st.start_stop?"Timer Start/Stop":"Timer",t.title_blue_text,11,true);
    }
    for(int i=0;i<l.grid.slot_count();++i){const auto r=pool_grid_rect(l.grid,i);const int number=l.first_slot+i;if(r.empty()||number>static_cast<int>(kMaxTimer))continue;
        const auto item=timer_grid_slot(session,static_cast<unsigned>(number));
        s.rounded_rect(r.x,r.y,r.w,r.h,3,item.occupied?0x101010:0x1a1a1a);s.rounded_frame(r.x,r.y,r.w,r.h,3,item.selected?t.accent:0x575757,item.selected?2:1);
        const int index_h=std::min(13,std::max(8,r.h/4));clip_text(s,{r.x+1,r.y,r.w-2,index_h},std::to_string(number),t.text_dim,9);
        if(!item.known){clip_text(s,inset(r,3),"Unknown",t.warn,10,true);continue;}
        if(!item.occupied)continue;
        const auto lower=Rect{r.x+1,r.y+r.h/2,r.w-2,std::max(0,r.h-r.h/2-1)};
        s.fill_rect(lower.x,lower.y,lower.w,lower.h,item.available?0x393939:0x272727);
        if(item.available){const std::string indicators=std::string(item.countdown?"C":"S")+(item.locked?" L":"")+(item.running?" >":item.paused?" II":"");
            clip_text(s,{r.x+r.w/2,r.y,std::max(0,r.w-r.w/2-1),index_h},indicators,item.locked?t.warn:t.text,9,true);
            if(item.seconds)clip_text(s,{r.x+1,r.y+index_h,r.w-2,std::max(0,r.h/2-index_h)},clock_text(*item.seconds,item.countdown),item.countdown?0xff4545:0x00dc00,9,true);}
        else clip_text(s,{r.x+1,r.y+index_h,r.w-2,std::max(0,r.h/2-index_h)},"Unavailable",t.warn,9,true);
        clip_text(s,lower,item.name,item.available?t.text:t.text_muted,10,true);
    }
    if(l.dialog.empty())return;
    s.rounded_rect(l.dialog.x,l.dialog.y,l.dialog.w,l.dialog.h,3,0x191919);s.rounded_frame(l.dialog.x,l.dialog.y,l.dialog.w,l.dialog.h,3,t.accent_dim,1);
    const int th=l.close.h;s.fill_rect(l.dialog.x+1,l.dialog.y+1,l.dialog.w-2,th,t.title_blue);
    clip_text(s,{l.dialog.x,l.dialog.y,l.dialog.w-th,th},st.editor?"Edit Timer "+std::to_string(st.editor->slot):"Timer Options",t.title_blue_text,11,true);key(s,t,l.close,"X");
    if(st.editor){const auto& d=*st.editor;
        key(s,t,l.name,"Name: "+d.name,d.field==TimerPoolEditor::Field::Name);key(s,t,l.mode,d.countdown?"TimerMode: Countdown":"TimerMode: Stopwatch");
        key(s,t,l.restart,d.restart_reset?"When Restarting: Reset":"When Restarting: Continue");
        key(s,t,l.seconds,d.countdown?"Countdown Time: "+d.seconds+" s":"Countdown Time: --",d.field==TimerPoolEditor::Field::Seconds);
        clip_text(s,l.notice,d.notice.empty()?"Alert / Exec Trigger unavailable":d.notice,d.notice.empty()?t.text_dim:t.warn,9,true);
        key(s,t,l.cancel,"Cancel");key(s,t,l.accept,"Apply");
    }else{key(s,t,l.action_mode,st.start_stop?"Start/Stop":"Select",true);key(s,t,l.delete_window,"Delete Window");}
}
TimerGridAction timer_grid_click(const SessionState& session,TimerPoolWindowState& st,Rect body,PoolGridShape shape,int x,int y,int button,PendingVerb verb){
    const auto l=timer_grid_layout(body,shape,st);
    if(st.editor){if(button!=1)return yes();if(l.close.contains(x,y)||l.cancel.contains(x,y)){st.editor.reset();return yes("Timer edit cancelled");}
        auto& d=*st.editor;
        if(l.accept.contains(x,y))return prepare_commit(session,st);
        if(l.name.contains(x,y)){focus(d,TimerPoolEditor::Field::Name);return yes();}
        if(l.mode.contains(x,y)){d.countdown=!d.countdown;d.field.reset();return yes();}
        if(l.restart.contains(x,y)){d.restart_reset=!d.restart_reset;d.field.reset();return yes();}
        if(l.seconds.contains(x,y)){if(!d.countdown)return fail("Countdown time requires Countdown mode",d.slot);focus(d,TimerPoolEditor::Field::Seconds);return yes();}
        if(l.dialog.empty()){st.editor.reset();return fail("Timer editor needs a larger pane");}return yes();}
    if(st.options){if(button!=1)return yes();if(l.close.contains(x,y)||l.dialog.empty()){st.options=false;return yes();}
        if(l.action_mode.contains(x,y)){st.start_stop=!st.start_stop;return yes(st.start_stop?"Timer pool Start/Stop":"Timer pool Select");}
        if(l.delete_window.contains(x,y)){st.options=false;auto a=yes("Delete Timer window");a.delete_window=true;return a;}return yes();}
    if(!body.contains(x,y))return {};
    if(button==4||button==5){st.first_slot=std::clamp(l.first_slot+(button==5?1:-1)*std::max(1,l.grid.columns),1,std::max(1,static_cast<int>(kMaxTimer)-std::max(1,l.grid.slot_count())+1));return yes("Timer pool scrolled");}
    if(l.header.contains(x,y)&&button==1&&verb==PendingVerb::None){st.options=true;if(timer_grid_layout(body,shape,st).dialog.empty()){st.options=false;return fail("Timer options need a larger pane");}return yes("Timer pool options");}
    const auto slot=timer_grid_slot_at(l,x,y);if(!slot)return yes();
    if(button==3||verb==PendingVerb::Edit){auto action=open_editor(session,st,slot);
        if(action.ok&&timer_grid_layout(body,shape,st).dialog.empty()){st.editor.reset();return fail("Timer editor needs a larger pane",slot);}return action;}
    if(button!=1)return yes();
    const auto item=timer_grid_slot(session,slot);if(!item.known||(item.occupied&&!item.available))return fail("Native Timer settings unavailable",slot);
    if(!item.occupied)return fail("Empty Timer slot; Edit to create a local Timer",slot);
    const auto id=std::to_string(slot);
    if(verb==PendingVerb::Select||(!st.start_stop&&verb==PendingVerb::None))return command(slot,"Timer "+id);
    if(verb==PendingVerb::None)return command(slot,std::string(item.running?"Pause Timer ":"Go Timer ")+id);
    if(verb==PendingVerb::Off)return command(slot,"Off Timer "+id);
    return fail("Unsupported Timer pool operation; no object changed",slot);
}
TimerGridAction timer_grid_key(const SessionState& session,TimerPoolWindowState& st,InfoEditKey action,std::string_view text){
    if(!st.editor){if(st.options&&action==InfoEditKey::Escape){st.options=false;return yes();}return {};}
    auto& d=*st.editor;
    if(action==InfoEditKey::Escape){st.editor.reset();return yes("Timer edit cancelled");}
    if(!d.field)return action==InfoEditKey::Enter?prepare_commit(session,st):yes();
    auto& v=edit_value(d);d.caret=std::min(d.caret,v.size());
    auto erase=[&](){if(d.select_all){v.clear();d.caret=0;d.select_all=false;return true;}return false;};
    switch(action){
    case InfoEditKey::Insert:{auto candidate=v;auto caret=d.caret;if(d.select_all){candidate.clear();caret=0;}if(text.size()>128||candidate.size()+text.size()>(d.field==TimerPoolEditor::Field::Name?128u:16u))return fail("Timer editor field too long",d.slot);
        candidate.insert(caret,text);if(d.field==TimerPoolEditor::Field::Name?(!candidate.empty()&&!label_ok(candidate)):!std::all_of(candidate.begin(),candidate.end(),[](char c){return (c>='0'&&c<='9')||c=='.';}))return fail("Invalid Timer editor text",d.slot);
        v=std::move(candidate);d.caret=caret+text.size();d.select_all=false;return yes();}
    case InfoEditKey::Backspace:if(!erase()&&d.caret){const auto p=prev(v,d.caret);v.erase(p,d.caret-p);d.caret=p;}return yes();
    case InfoEditKey::Delete:if(!erase()&&d.caret<v.size())v.erase(d.caret,next(v,d.caret)-d.caret);return yes();
    case InfoEditKey::Left:d.select_all=false;d.caret=prev(v,d.caret);return yes();
    case InfoEditKey::Right:d.select_all=false;d.caret=next(v,d.caret);return yes();
    case InfoEditKey::Home:d.select_all=false;d.caret=0;return yes();
    case InfoEditKey::End:d.select_all=false;d.caret=v.size();return yes();
    case InfoEditKey::SelectAll:d.select_all=true;return yes();
    case InfoEditKey::Enter:d.field.reset();d.select_all=false;return yes();
    default:return yes();
    }
}
void timer_grid_finish_editor(TimerPoolWindowState& state,bool ok,std::string_view result){if(ok)state.editor.reset();else if(state.editor)state.editor->notice=std::string(result);}
} // namespace gma2port

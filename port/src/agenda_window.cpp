#include "gma2port/agenda_window.hpp"
#include "gma2port/native_executor_import.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace gma2port {
namespace {
using namespace std::chrono;
AgendaResult yes(std::string s={}){return {true,std::move(s)};}
AgendaResult no(std::string s){return {false,std::move(s)};}
AgendaWindowAction reply(AgendaResult r){return {true,r.ok,{},std::move(r.message)};}
constexpr std::array<const char*,5> repeat_names={"None","Daily","Weekly","Monthly","Annually"};
constexpr std::array<const char*,6> action_names={"Go","GoBack","Off","Pause","Goto","Fader"};
constexpr std::array<const char*,4> mode_names={"Week","Month","Year","Day"};
constexpr std::array<const char*,7> weekdays={"Mon","Tue","Wed","Thu","Fri","Sat","Sun"};
constexpr std::array<const char*,12> months={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
constexpr std::array<const char*,9> field_names={"First","Last","Time (Absolute)","Repeat","Executor Page","Executor","Action","Cue / Fader","Info"};
year_month_day ymd(AgendaDate d){return year{d.year}/month{static_cast<unsigned>(d.month)}/day{static_cast<unsigned>(d.day)};}
AgendaDate date(sys_days d){auto a=year_month_day{d};return {int(a.year()),int(unsigned(a.month())),int(unsigned(a.day()))};}
std::int64_t serial(AgendaDate d){return sys_days{ymd(d)}.time_since_epoch().count();}
AgendaDate shift_days(AgendaDate d,int offset){auto v=date(sys_days{ymd(d)}+days{offset});return agenda_date_valid(v)?v:d;}
AgendaDate shift_months(AgendaDate d,int offset){auto a=ymd(d)+std::chrono::months{offset};if(!a.ok())a=a.year()/a.month()/last;AgendaDate v{int(a.year()),int(unsigned(a.month())),int(unsigned(a.day()))};return agenda_date_valid(v)?v:d;}
AgendaDate monday(AgendaDate d){const int weekday=std::chrono::weekday{sys_days{ymd(d)}}.iso_encoding();return shift_days(d,1-weekday);}
bool valid_clock(AgendaClock c){return agenda_date_valid(c.date)&&c.second>=0&&c.second<86400;}
std::int64_t stamp(AgendaClock c){return serial(c.date)*86400+c.second;}
bool safe_text(std::string_view s){return s.size()<=256&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
AgendaDate focus(const AgendaWindowState& st,AgendaClock c){return st.date&&agenda_date_valid(*st.date)?*st.date:agenda_date_valid(c.date)?c.date:AgendaDate{};}
void text(Surface&s,Rect r,std::string value,std::uint32_t color,bool centered=false){
    if(r.h<8||r.w<6)return;
    while(!value.empty()&&Surface::text_width(value,1)>r.w)value.pop_back();
    if(value.empty())return;
    if(centered)s.text_centered(r.x,r.y+(r.h-7)/2,r.w,value,color,1);
    else s.text(r.x+1,r.y+(r.h-7)/2,value,color,1);
}
void key(Surface&s,const Theme&t,Rect r,std::string value,bool enabled=true,bool selected=false){
    if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,selected?t.tab_selected:t.panel_dark);s.frame_rect(r.x,r.y,r.w,r.h,t.frame);
    text(s,{r.x+2,r.y+1,std::max(0,r.w-4),std::max(0,r.h-2)},std::move(value),enabled?t.text:t.text_muted,true);
}
Rect split(Rect r,int n,int count){int x=r.x+r.w*n/count,x2=r.x+r.w*(n+1)/count;return {x,r.y,std::max(0,x2-x-1),r.h};}
std::string event_label(const TimecodeEvent& e){
    std::string v=action_names[static_cast<std::size_t>(e.action)];v+=" Exec "+std::to_string(e.page)+"."+std::to_string(e.executor);
    if(e.action==TimecodeAction::Goto)v+=" Cue "+std::to_string(e.cue);
    if(e.action==TimecodeAction::Fader)v+=" "+std::to_string(static_cast<int>(std::lround(e.fader*100)))+"%";
    return v;
}
std::string value_text(const AgendaDefinition& d,AgendaField f){
    switch(f){
      case AgendaField::First:return agenda_date_text(d.first);
      case AgendaField::Last:return agenda_date_text(d.last);
      case AgendaField::Time:return agenda_time_text(d.second);
      case AgendaField::Repeat:return repeat_names.at(static_cast<std::size_t>(d.repeat));
      case AgendaField::Page:return std::to_string(d.event.page);
      case AgendaField::Executor:return std::to_string(d.event.executor);
      case AgendaField::Action:return action_names.at(static_cast<std::size_t>(d.event.action));
      case AgendaField::Value:return d.event.action==TimecodeAction::Goto?std::to_string(d.event.cue):d.event.action==TimecodeAction::Fader?std::to_string(static_cast<int>(std::lround(d.event.fader*100))):"-";
      case AgendaField::Info:return d.info;
      default:return {};
    }
}
bool integer(std::string_view text,int& value){if(text.empty())return false;auto r=std::from_chars(text.data(),text.data()+text.size(),value);return r.ec==std::errc{}&&r.ptr==text.data()+text.size();}
std::optional<AgendaDate> parse_date(std::string_view s){
    AgendaDate d;if(s.size()!=10||s[4]!='-'||s[7]!='-'||!integer(s.substr(0,4),d.year)||!integer(s.substr(5,2),d.month)||!integer(s.substr(8,2),d.day)||!agenda_date_valid(d))return {};
    return d;
}
std::optional<int> parse_time(std::string_view s){
    int h=0,m=0,sec=0;if(s.size()!=8||s[2]!=':'||s[5]!=':'||!integer(s.substr(0,2),h)||!integer(s.substr(3,2),m)||!integer(s.substr(6,2),sec)||h<0||h>=24||m<0||m>=60||sec<0||sec>=60)return {};
    return h*3600+m*60+sec;
}
void action_default(TimecodeEvent& e){e.cue=e.action==TimecodeAction::Goto?1:0;e.fader=0;}
void step_field(AgendaDefinition& d,AgendaField f,int dir){
    switch(f){
      case AgendaField::First:d.first=shift_days(d.first,dir);if(serial(d.last)<serial(d.first))d.last=d.first;break;
      case AgendaField::Last:d.last=shift_days(d.last,dir);if(serial(d.last)<serial(d.first))d.first=d.last;break;
      case AgendaField::Time:d.second=(d.second+dir*60+86400)%86400;break;
      case AgendaField::Repeat:d.repeat=static_cast<AgendaRepeat>((static_cast<int>(d.repeat)+dir+5)%5);break;
      case AgendaField::Page:d.event.page=static_cast<unsigned>(std::clamp(static_cast<int>(d.event.page)+dir,1,999));break;
      case AgendaField::Executor:{int n=static_cast<int>(d.event.executor);
        do{n+=dir;if(n<1)n=220;if(n>220)n=1;}while(!((n>=1&&n<=30)||(n>=101&&n<=130)||(n>=201&&n<=220)));
        d.event.executor=static_cast<unsigned>(n);break;}
      case AgendaField::Action:d.event.action=static_cast<TimecodeAction>((static_cast<int>(d.event.action)+dir+6)%6);action_default(d.event);break;
      case AgendaField::Value:if(d.event.action==TimecodeAction::Goto)d.event.cue=std::clamp(d.event.cue+dir,1,100000);else if(d.event.action==TimecodeAction::Fader)d.event.fader=std::clamp(d.event.fader+dir*.01,0.,1.);break;
      default:break;
    }
}
}
bool agenda_date_valid(AgendaDate d){return d.year>=1900&&d.year<=9999&&d.month>=1&&d.month<=12&&d.day>=1&&d.day<=31&&ymd(d).ok();}
std::string agenda_date_text(AgendaDate d){char b[16];if(!agenda_date_valid(d))return "?";std::snprintf(b,sizeof b,"%04d-%02d-%02d",d.year,d.month,d.day);return b;}
std::string agenda_time_text(int sec){if(sec<0||sec>=86400)return "?";char b[16];std::snprintf(b,sizeof b,"%02d:%02d:%02d",sec/3600,(sec/60)%60,sec%60);return b;}
bool valid_agenda_definition(const AgendaDefinition& d){
    return agenda_date_valid(d.first)&&agenda_date_valid(d.last)&&serial(d.first)<=serial(d.last)&&d.second>=0&&d.second<86400&&
           static_cast<unsigned>(d.repeat)<repeat_names.size()&&d.event.tick==0&&valid_timecode_event(d.event)&&safe_text(d.info);
}
bool agenda_occurs(const AgendaDefinition& d,AgendaDate day){
    if(!valid_agenda_definition(d)||!agenda_date_valid(day))return false;
    const auto offset=serial(day)-serial(d.first);if(offset<0||serial(day)>serial(d.last))return false;
    switch(d.repeat){
      case AgendaRepeat::None:return offset==0;
      case AgendaRepeat::Daily:return true;
      case AgendaRepeat::Weekly:return offset%7==0;
      case AgendaRepeat::Monthly:return day.day==d.first.day;
      case AgendaRepeat::Annually:return day.month==d.first.month&&day.day==d.first.day;
    }
    return false;
}
NativeAgenda decode_native_agenda(const gma2::Container& source){
    using namespace native_executor_detail;NativeAgenda out;
    try{
        const auto v=gma2::parse_header(source.bytes);
        if(v.major!=3||v.minor!=9||v.legacy_encoding||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38))){out.diagnostic="Native Agenda version unavailable";return out;}
        const auto roots=gma2::index_show_roots(source);const Record* root=nullptr;
        for(const auto&r:roots)if(r.class_id==109){if(root){out.diagnostic="Duplicate native Agenda root";return out;}root=&r;}
        if(!root){out.diagnostic="Native Agenda pool missing";return out;}
        Reader rd(source);const auto records=rd.children(*root,24,110,AgendaStore::max_objects);
        if(!records){out.diagnostic="Native Agenda slot framing unavailable";return out;}
        for(std::size_t i=0;i<records->size();++i)if((*records)[i].class_id){
            unsigned n=static_cast<unsigned>(i+1);out.objects.emplace(n,AgendaObject{n,{}});
        }
        out.complete=true;if(!out.objects.empty())out.diagnostic="Native appointment dates/CMD unverified; occupied slots retained, never executed";
    }catch(const std::exception&){out.complete=false;out.diagnostic="Unreadable native Agenda";}
    return out;
}
const AgendaObject* AgendaStore::find(unsigned n)const{auto p=objects_.find(n);return p==objects_.end()?nullptr:&p->second;}
AgendaResult AgendaStore::replace(std::map<unsigned,AgendaObject> objects,bool complete){
    for(const auto& [n,o]:objects)if(!n||n>max_objects||o.slot!=n||(o.local&&!valid_agenda_definition(*o.local)))return no("Invalid Agenda object");
    objects_=std::move(objects);complete_=complete;running_=false;highwater_.reset();diagnostic_.clear();++revision_;return yes("Agenda restored stopped");
}
AgendaResult AgendaStore::add(AgendaDefinition d,unsigned n){
    if(running_)return no("Stop Agenda before editing");
    if(!complete_||!valid_agenda_definition(d))return no("Agenda destination or structured appointment unavailable");
    if(!n){n=1;while(n<=max_objects&&find(n))++n;}
    if(!n||n>max_objects||find(n))return no("Agenda slot unavailable");
    objects_.emplace(n,AgendaObject{n,std::move(d)});++revision_;return yes("Added Agenda "+std::to_string(n));
}
AgendaResult AgendaStore::edit(unsigned n,AgendaDefinition d){
    auto it=objects_.find(n);if(running_||it==objects_.end()||!it->second.local||!valid_agenda_definition(d))return no("Stop Agenda; only local structured appointments are editable");
    it->second.local=std::move(d);++revision_;return yes("Edited Agenda "+std::to_string(n));
}
AgendaResult AgendaStore::erase(unsigned n){
    if(running_||!find(n)||!find(n)->local)return no("Only stopped local appointments can be deleted");
    objects_.erase(n);++revision_;return yes("Deleted Agenda "+std::to_string(n));
}
AgendaResult AgendaStore::start(AgendaClock now){
    if(!valid_clock(now))return no("Invalid local clock");
    if((!complete_||!objects_.empty())&&std::none_of(objects_.begin(),objects_.end(),[](const auto& pair){return pair.second.local.has_value();}))return no("No executable locally authored Agenda appointments");
    const auto t=stamp(now);highwater_=highwater_?std::max(t,*highwater_):t;running_=true;diagnostic_.clear();return yes("Agenda running (local authored appointments only)");
}
AgendaResult AgendaStore::stop(){running_=false;return yes("Agenda stopped");}
std::optional<TimecodeEvent> AgendaStore::test(unsigned n)const{const auto*o=find(n);return o&&o->local?std::optional<TimecodeEvent>{o->local->event}:std::nullopt;}
void AgendaStore::observe(AgendaClock now,const Dispatch& dispatch){
    if(!running_||!valid_clock(now))return;
    const auto t=stamp(now);if(highwater_&&t<=*highwater_)return;highwater_=t;
    // No catch-up, no double firing after repeated/rolled-back civil times.
    // Dispatch only an exactly observed due local second; failed dispatch
    // stops the Agenda rather than attempting an implicit retry.
    for(const auto& [n,o]:objects_){
        if(!o.local||o.local->second!=now.second||!agenda_occurs(*o.local,now.date))continue;
        if(!dispatch){running_=false;diagnostic_="No structured Agenda dispatcher";break;}
        auto result=dispatch(o.local->event);if(!result.ok){running_=false;diagnostic_="Agenda "+std::to_string(n)+": "+result.message;break;}
    }
}

AgendaRecordStatus AgendaRecords::read(std::string_view line,std::string& error){
    auto bad=[&](std::string why){error=std::move(why);return AgendaRecordStatus::Rejected;};
    if(line.size()>4096){if(line.starts_with("agenda-"))return bad("Agenda record too long");return AgendaRecordStatus::NotMine;}
    std::istringstream in{std::string(line)};in.imbue(std::locale::classic());std::string tag;in>>tag;
    if(tag!="agenda-pool"&&tag!="agenda-object")return AgendaRecordStatus::NotMine;
    auto done=[&](){in>>std::ws;return in.eof()&&!in.bad();};
    if(tag=="agenda-pool"){int c=0;if(seen||!(in>>c>>expected_)||(c!=0&&c!=1)||expected_>AgendaStore::max_objects||!done())return bad("Invalid Agenda header");seen=true;data.complete=c!=0;return AgendaRecordStatus::Accepted;}
    unsigned n=0;int known=0;if(!seen||data.objects.size()>=expected_||!(in>>n>>known)||!n||n>AgendaStore::max_objects||data.objects.count(n)||(known!=0&&known!=1))return bad("Invalid Agenda slot");
    AgendaObject o{n,{}};
    if(known){
        AgendaDefinition d;std::string first,last;int repeat=0,action=0;
        if(!(in>>first>>last>>d.second>>repeat>>d.event.page>>d.event.executor>>action>>d.event.cue>>d.event.fader))return bad("Invalid Agenda definition");
        in>>std::ws;if(in.peek()!='"'||!(in>>std::quoted(d.info)))return bad("Invalid Agenda note");
        const auto a=parse_date(first),b=parse_date(last);if(!a||!b||repeat<0||repeat>4||action<0||action>5)return bad("Invalid Agenda date/action");
        d.first=*a;d.last=*b;d.repeat=static_cast<AgendaRepeat>(repeat);d.event.action=static_cast<TimecodeAction>(action);
        if(!valid_agenda_definition(d))return bad("Invalid Agenda definition");
        o.local=std::move(d);
    }
    if(!done())return bad("Extra Agenda data");
    data.objects.emplace(n,std::move(o));return AgendaRecordStatus::Accepted;
}
bool AgendaRecords::finish(std::string& error)const{if(data.objects.size()!=expected_){error="Truncated Agenda collection";return false;}AgendaStore checked;auto r=checked.replace(data.objects,data.complete);error=r.ok?std::string{}:r.message;return r.ok;}
bool write_agenda_records(std::ostream& out,const SavedAgenda& data,std::string& error){
    AgendaStore checked;auto r=checked.replace(data.objects,data.complete);if(!r.ok){error=r.message;return false;}
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(std::numeric_limits<double>::max_digits10)<<"agenda-pool "<<int(data.complete)<<' '<<data.objects.size()<<'\n';
    for(const auto& [n,o]:data.objects){s<<"agenda-object "<<n<<' '<<int(o.local.has_value());
        if(o.local){const auto& d=*o.local;s<<' '<<agenda_date_text(d.first)<<' '<<agenda_date_text(d.last)<<' '<<d.second<<' '<<int(d.repeat)<<' '<<d.event.page<<' '<<d.event.executor<<' '<<int(d.event.action)<<' '<<d.event.cue<<' '<<d.event.fader<<' '<<std::quoted(d.info);}s<<'\n';}
    out<<s.str();if(!out){error="Failed writing Agenda";return false;}error.clear();return true;
}
AgendaWindowLayout agenda_window_layout(Rect frame,const AgendaWindowState& st,AgendaClock clock){
    AgendaWindowLayout l;l.frame=frame;if(frame.w<180||frame.h<100)return l;
    const auto d=focus(st,clock);
    const int h=22;Rect head{frame.x+1,frame.y+1,frame.w-2,h};l.header=head;
    const int b=std::min(72,std::max(28,frame.w/8));
    l.list_button={head.x,head.y,22,h};l.prev={head.x+23,head.y,22,h};l.next={head.x+46,head.y,22,h};
    l.today={head.x+69,head.y,b,h};l.running={head.x+head.w-b,head.y,b,h};l.mode={l.running.x-b,head.y,b-1,h};
    l.caption={l.today.x+l.today.w,head.y,std::max(0,l.mode.x-l.today.x-l.today.w),h};
    Rect body{frame.x+1,head.y+h+2,frame.w-2,frame.h-h-4};
    if(st.mode==AgendaMode::Day||st.all){
        const int left=std::min(100,std::max(48,body.w/5)),keyh=std::min(36,std::max(12,body.h/4));
        l.add={body.x,body.y,left,keyh};l.erase={body.x,body.y+keyh,left,keyh};l.edit={body.x,body.y+2*keyh,left,keyh};l.test={body.x,body.y+3*keyh,left,keyh};
        l.rows={body.x+left+2,body.y,body.w-left-2,body.h};l.row_h=22;
    }else{
        l.calendar=body;
        if(st.mode==AgendaMode::Year){
            for(int i=0;i<12;++i){
                const int c=i%4,r=i/4;const int x=body.x+c*body.w/4,y=body.y+r*body.h/3;
                l.days.push_back({{x,y,body.x+(c+1)*body.w/4-x-1,body.y+(r+1)*body.h/3-y-1},{d.year,i+1,1}});
            }
        }else{
            body.y+=18;body.h-=18;
            const int rows=st.mode==AgendaMode::Week?1:6;auto first=monday(st.mode==AgendaMode::Week?d:AgendaDate{d.year,d.month,1});
            for(int i=0;i<rows*7;++i){
                const int c=i%7,r=i/7,x=body.x+c*body.w/7,y=body.y+r*body.h/rows;
                const auto day=date(sys_days{ymd(first)}+std::chrono::days{i});
                if(agenda_date_valid(day))l.days.push_back({{x,y,body.x+(c+1)*body.w/7-x-1,body.y+(r+1)*body.h/rows-y-1},day});
            }
        }
    }
    if(st.editing){
        const int w=std::min(frame.w-8,470),height=std::min(frame.h-8,300);
        if(w>=180&&height>=190){
            l.editor={frame.x+(frame.w-w)/2,frame.y+(frame.h-height)/2,w,height};
            const int fh=(height-48)/9;
            for(int i=0;i<9;++i)l.fields.push_back({l.editor.x+4,l.editor.y+20+i*fh,w-8,fh-1});
            l.accept={l.editor.x+4,l.editor.y+height-26,w/2-6,22};l.cancel={l.editor.x+w/2+2,l.editor.y+height-26,w-w/2-6,22};
        }
    }
    return l;
}
std::vector<unsigned> agenda_visible_appointments(const AgendaStore& store,const AgendaWindowState& st,AgendaClock clock){
    std::vector<unsigned> ids;const auto d=focus(st,clock);
    for(const auto& [n,o]:store.objects())if(st.all||(o.local&&agenda_occurs(*o.local,d)))ids.push_back(n);
    std::stable_sort(ids.begin(),ids.end(),[&](unsigned a,unsigned b){const auto& x=store.find(a)->local;const auto& y=store.find(b)->local;return (x?x->second:86400)<(y?y->second:86400);});
    return ids;
}
void render_agenda_window(Surface& s,const Theme&t,Rect frame,const AgendaStore& store,const AgendaWindowState& st,AgendaClock clock){
    if(frame.empty())return;
    s.fill_rect(frame.x,frame.y,frame.w,frame.h,t.well);s.frame_rect(frame.x,frame.y,frame.w,frame.h,t.frame);
    const auto l=agenda_window_layout(frame,st,clock);if(l.header.empty()){text(s,frame,"Agenda window too small",t.text_dim,true);return;}
    const auto d=focus(st,clock);s.fill_rect(l.header.x,l.header.y,l.header.w,l.header.h,t.panel_dark);
    key(s,t,l.list_button,"",true,st.all);
    // Yellow list ball from the documented Agenda title bar. The same
    // rectangle is the actual All appointments hit target.
    const int cx=l.list_button.x+l.list_button.w/2,cy=l.list_button.y+l.list_button.h/2;
    for(int y=-7;y<=7;++y)for(int x=-7;x<=7;++x)if(x*x+y*y<=49)s.fill_rect(cx+x,cy+y,1,1,(x+y<-4)?t.accent:0xb79400);
    key(s,t,l.prev,"<");key(s,t,l.next,">");key(s,t,l.today,"Today");
    key(s,t,l.mode,mode_names.at(static_cast<std::size_t>(st.mode)));key(s,t,l.running,store.running()?"Running":"Stopped",true,store.running());
    const auto caption=store.diagnostic().empty()?(st.all?"Agenda - All":agenda_date_text(d)+(store.complete()?"":" ?")):store.diagnostic();
    text(s,l.caption,caption,store.diagnostic().empty()?t.text:t.accent,true);
    if(!l.calendar.empty()){
        if(st.mode!=AgendaMode::Year)for(int c=0;c<7;++c)text(s,split({l.calendar.x,l.calendar.y,l.calendar.w,18},c,7),weekdays[static_cast<std::size_t>(c)],t.text,true);
        // Precompute visible dates once, never enumerate thousands of
        // repeated records for every day of a full year.
        for(const auto& cell:l.days){
            const auto dt=cell.date;const bool today=st.mode==AgendaMode::Year?dt.year==clock.date.year&&dt.month==clock.date.month:clock.date==dt;
            const bool focus_day=d==dt;
            s.fill_rect(cell.rect.x,cell.rect.y,cell.rect.w,cell.rect.h,today?t.tab_selected:t.panel_dark);
            s.frame_rect(cell.rect.x,cell.rect.y,cell.rect.w,cell.rect.h,focus_day?t.accent_dark:t.frame);
            const auto title=st.mode==AgendaMode::Year?std::string(months.at(static_cast<std::size_t>(dt.month-1))):std::to_string(dt.day);
            text(s,{cell.rect.x+2,cell.rect.y+1,std::max(0,cell.rect.w-4),std::min(18,cell.rect.h-2)},title,today?t.accent:(st.mode==AgendaMode::Month&&dt.month!=d.month?t.text_muted:t.text));
            if(st.mode==AgendaMode::Year){
                const auto month_last=date(sys_days{ymd(dt).year()/ymd(dt).month()/last});
                std::size_t count=0;
                for(const auto& [n,o]:store.objects()){
                    (void)n;if(!o.local)continue;const auto& a=*o.local;
                    const auto from=std::max(serial(dt),serial(a.first)),to=std::min(serial(month_last),serial(a.last));
                    if(from>to)continue;
                    if(a.repeat==AgendaRepeat::Daily)count+=static_cast<std::size_t>(to-from+1);
                    else if(a.repeat==AgendaRepeat::Weekly){const auto first=from+(7-(from-serial(a.first))%7)%7;if(first<=to)count+=static_cast<std::size_t>((to-first)/7+1);}
                    else if(a.repeat==AgendaRepeat::None)count+=serial(a.first)>=from&&serial(a.first)<=to;
                    else if(a.repeat==AgendaRepeat::Monthly||a.repeat==AgendaRepeat::Annually)count+=agenda_occurs(a,{dt.year,dt.month,a.first.day});
                }
                if(count)text(s,{cell.rect.x+2,cell.rect.y+18,cell.rect.w-4,cell.rect.h-18},std::to_string(count)+" scheduled",t.text_dim);
            }else{
                int y=cell.rect.y+18,remaining=0;for(const auto& [n,o]:store.objects())if(o.local&&agenda_occurs(*o.local,dt)){
                    if(y+11<=cell.rect.y+cell.rect.h-1){const auto label=agenda_time_text(o.local->second)+" "+(o.local->info.empty()?event_label(o.local->event):o.local->info);text(s,{cell.rect.x+2,y,cell.rect.w-4,11},label,t.text);y+=11;}else ++remaining;
                    (void)n;
                }
                (void)remaining;
            }
        }
    }else{
        const auto* chosen=store.find(st.selected);const bool editable=chosen&&chosen->local&&!store.running();
        key(s,t,l.add,"Add",store.complete()&&!store.running());key(s,t,l.erase,"Delete",editable);key(s,t,l.edit,"Edit",editable);key(s,t,l.test,"Test",chosen&&chosen->local);
        const auto ids=agenda_visible_appointments(store,st,clock);
        const auto rows=std::max(0,l.rows.h/l.row_h);int start=std::clamp(st.scroll,0,std::max(0,static_cast<int>(ids.size())-rows));
        for(int i=0;i<rows&&start+i<static_cast<int>(ids.size());++i){
            const auto id=ids[static_cast<std::size_t>(start+i)];const auto*o=store.find(id);const Rect r{l.rows.x,l.rows.y+i*l.row_h,l.rows.w,l.row_h-1};
            key(s,t,r,"",true,st.selected==id);
            auto caption=std::to_string(id)+" ";
            if(o->local)caption+=agenda_date_text(o->local->first)+" "+agenda_time_text(o->local->second)+" "+event_label(o->local->event)+" "+o->local->info;
            else caption+="Native appointment: date/CMD unavailable";
            text(s,{r.x+2,r.y+1,r.w-4,r.h-2},caption,o->local?t.text:t.accent_dark);
        }
        if(ids.empty())text(s,{l.rows.x+2,l.rows.y+2,l.rows.w-4,18},store.complete()?"No appointments":"Agenda appointments unavailable",t.text_dim);
    }
    if(st.editing&&!l.editor.empty()){
        s.fill_rect(l.editor.x,l.editor.y,l.editor.w,l.editor.h,t.panel);s.frame_rect(l.editor.x,l.editor.y,l.editor.w,l.editor.h,t.accent_dark);
        text(s,{l.editor.x+3,l.editor.y+1,l.editor.w-6,18},st.edit_slot?"Edit local appointment":"Add local appointment",t.text,true);
        for(std::size_t i=0;i<l.fields.size();++i){
            auto r=l.fields[i];const auto f=static_cast<AgendaField>(i);const int step=20;
            key(s,t,{r.x,r.y,step,r.h},"-");key(s,t,{r.x+r.w-step,r.y,step,r.h},"+");
            const auto main=Rect{r.x+step+1,r.y,r.w-2*step-2,r.h};
            key(s,t,main,"",true,st.input_field==f);
            const auto value=st.input_field==f?st.input:value_text(st.draft,f);
            text(s,{main.x+2,main.y+1,main.w-4,main.h-2},std::string(field_names[i])+": "+value,t.text);
        }
        key(s,t,l.accept,"Apply (1s)");key(s,t,l.cancel,"Cancel");
    }
}
AgendaResult agenda_editor_set(AgendaWindowState& st,AgendaField f,std::string_view value){
    if(!st.editing)return no("Agenda editor not open");
    auto d=st.draft;int n=0;
    switch(f){
      case AgendaField::First:case AgendaField::Last:{auto v=parse_date(value);if(!v)return no("Enter date YYYY-MM-DD");if(f==AgendaField::First)d.first=*v;else d.last=*v;break;}
      case AgendaField::Time:{auto v=parse_time(value);if(!v)return no("Enter time HH:MM:SS");d.second=*v;break;}
      case AgendaField::Repeat:{auto it=std::find(repeat_names.begin(),repeat_names.end(),value);if(it==repeat_names.end())return no("Unsupported repeat mode");d.repeat=static_cast<AgendaRepeat>(it-repeat_names.begin());break;}
      case AgendaField::Page:if(!integer(value,n)||n<1||n>999)return no("Invalid executor page");d.event.page=static_cast<unsigned>(n);break;
      case AgendaField::Executor:if(!integer(value,n)||n<1||n>220)return no("Invalid executor");d.event.executor=static_cast<unsigned>(n);break;
      case AgendaField::Action:{auto it=std::find(action_names.begin(),action_names.end(),value);if(it==action_names.end())return no("Unsupported executor action");d.event.action=static_cast<TimecodeAction>(it-action_names.begin());action_default(d.event);break;}
      case AgendaField::Value:if(!integer(value,n))return no("Invalid cue or fader percent");if(d.event.action==TimecodeAction::Goto)d.event.cue=n;else if(d.event.action==TimecodeAction::Fader)d.event.fader=n/100.;else return no("Action has no numeric value");break;
      case AgendaField::Info:if(!safe_text(value))return no("Info too long or contains controls");d.info=std::string(value);break;
      default:return no("Invalid Agenda field");
    }
    // A user editing dates may need to enter First or Last in either order;
    // the complete date-range invariant is enforced at Apply, not by
    // silently changing the other date on typed edits.
    if(!valid_timecode_event(d.event))return no("Invalid structured executor address/value");
    st.draft=std::move(d);return yes();
}
AgendaWindowAction agenda_window_input(AgendaWindowState& st,std::string_view text_value,bool backspace,bool commit,bool cancel){
    if(!st.editing||!st.input_field)return {};
    if(cancel){st.input_field.reset();st.input.clear();return {true,true,{},"Input canceled"};}
    if(backspace&&!st.input.empty())st.input.pop_back();
    if(!text_value.empty()){if(!safe_text(text_value)||st.input.size()+text_value.size()>256)return {true,false,{},"Invalid text"};st.input+=text_value;}
    if(commit){auto r=agenda_editor_set(st,*st.input_field,st.input);if(r.ok){st.input_field.reset();st.input.clear();}return reply(r);}
    return {true,true,{},{}};
}
AgendaWindowAction agenda_window_click(AgendaStore& store,AgendaWindowState& st,Rect frame,AgendaClock clock,int x,int y,int button){
    if(!frame.contains(x,y))return {};
    const auto l=agenda_window_layout(frame,st,clock);const auto d=focus(st,clock);
    if(st.editing){
        if(st.edit_revision!=store.revision()||store.running()){st.cancel_transient();return reply(no("Agenda changed; editor canceled"));}
        if(button!=1&&button!=3)return {true,true,{},{}};
        if(l.editor.empty()||l.cancel.contains(x,y)){st.cancel_transient();return reply(yes("Agenda edit canceled"));}
        if(l.accept.contains(x,y)){
            if(st.input_field){auto r=agenda_window_input(st,{},false,true,false);if(!r.ok)return r;}
            const auto r=st.edit_slot?store.edit(st.edit_slot,st.draft):store.add(st.draft);
            if(r.ok)st.cancel_transient();
            return reply(r);
        }
        for(std::size_t i=0;i<l.fields.size();++i)if(l.fields[i].contains(x,y)){
            const auto r=l.fields[i];const auto f=static_cast<AgendaField>(i);
            if(st.input_field&&*st.input_field!=f){auto res=agenda_window_input(st,{},false,true,false);if(!res.ok)return res;}
            if(x<r.x+20||x>=r.x+r.w-20){st.input_field.reset();st.input.clear();step_field(st.draft,f,x<r.x+20?-1:1);return {true,true,{},{}};}
            st.input_field=f;st.input=button==3?value_text(st.draft,f):std::string{};return {true,true,{},{}};
        }
        return {true,true,{},{}};
    }
    if(button==4||button==5){
        if(!l.rows.empty()){const auto ids=agenda_visible_appointments(store,st,clock);const int max=std::max(0,static_cast<int>(ids.size())-l.rows.h/l.row_h);st.scroll=std::clamp(st.scroll+(button==5?1:-1),0,max);}
        return {true,true,{},{}};
    }
    if(button!=1)return {};
    if(l.running.contains(x,y))return reply(store.running()?store.stop():store.start(clock));
    if(l.list_button.contains(x,y)){st.all=!st.all;st.scroll=0;st.selected=0;return {true,true,{},{}};}
    if(l.mode.contains(x,y)){st.mode=static_cast<AgendaMode>((static_cast<int>(st.mode)+1)%4);st.all=false;st.scroll=0;return {true,true,{},{}};}
    if(l.today.contains(x,y)){st.date=clock.date;st.scroll=0;st.selected=0;return {true,true,{},{}};}
    if(l.prev.contains(x,y)||l.next.contains(x,y)){
        const int dir=l.prev.contains(x,y)?-1:1;
        st.date=st.mode==AgendaMode::Month?shift_months(d,dir):st.mode==AgendaMode::Year?shift_months(d,dir*12):shift_days(d,dir*(st.mode==AgendaMode::Week?7:1));st.selected=0;st.scroll=0;return {true,true,{},{}};
    }
    for(const auto& c:l.days)if(c.rect.contains(x,y)){
        st.date=c.date;st.mode=st.mode==AgendaMode::Year?AgendaMode::Month:AgendaMode::Day;st.selected=0;st.scroll=0;return {true,true,{},{}};
    }
    if(l.add.contains(x,y)||l.edit.contains(x,y)){
        const bool edit=l.edit.contains(x,y);const auto*o=store.find(st.selected);
        if(store.running()||(edit&&(!o||!o->local))||(!edit&&!store.complete()))return reply(no("Stop Agenda and select an editable local appointment"));
        st.draft=edit?*o->local:AgendaDefinition{d,d,clock.second,AgendaRepeat::None,TimecodeEvent{},""};
        st.editing=true;st.edit_revision=store.revision();st.edit_slot=edit?st.selected:0;
        if(agenda_window_layout(frame,st,clock).editor.empty()){st.cancel_transient();return reply(no("Agenda window too small for editor"));}
        return reply(yes());
    }
    if(l.erase.contains(x,y)){auto r=store.erase(st.selected);if(r.ok)st.selected=0;return reply(r);}
    if(l.test.contains(x,y)){auto e=store.test(st.selected);return {true,e.has_value(),e,e?"Test explicit local executor action":"Native / unknown appointment cannot be tested"};}
    if(l.rows.contains(x,y)){
        const auto ids=agenda_visible_appointments(store,st,clock);const int rows=l.rows.h/l.row_h;
        const int index=std::clamp(st.scroll,0,std::max(0,static_cast<int>(ids.size())-rows))+(y-l.rows.y)/l.row_h;
        st.selected=index>=0&&index<static_cast<int>(ids.size())?ids[static_cast<std::size_t>(index)]:0;return {true,true,{},{}};
    }
    return {true,true,{},{}};
}
} // namespace gma2port

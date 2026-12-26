#include "gma2port/system_windows.hpp"
#include "gma2port/console.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/statvfs.h>
#endif

namespace gma2port {
namespace {
std::string bounded(std::string_view in,std::size_t max,bool multiline=false){
    std::string out;
    out.reserve(std::min(max,in.size()));
    for(unsigned char c:in){
        if(out.size()>=max)break;
        if(c=='\n'&&multiline)out.push_back('\n');
        else if(c<32||c==127)out.push_back(' ');
        else out.push_back(static_cast<char>(c));
    }
    // Never leave an incomplete UTF-8 suffix when truncating valid text.
    if(out.size()<in.size()&&!out.empty()){
        std::size_t start=out.size()-1;
        while(start>0&&(static_cast<unsigned char>(out[start])&0xc0)==0x80)--start;
        const auto c=static_cast<unsigned char>(out[start]);
        const std::size_t want=c<0x80?1:(c&0xe0)==0xc0?2:(c&0xf0)==0xe0?3:(c&0xf8)==0xf0?4:1;
        if(out.size()-start<want)out.resize(start);
    }
    return out;
}
std::size_t entry_bytes(const SystemMessage& m){return m.category.size()+m.subcategory.size()+m.sender.size()+m.text.size();}
std::string severity_name(SystemSeverity s){
    switch(s){case SystemSeverity::Info:return "Info";case SystemSeverity::Warning:return "Warning";case SystemSeverity::Error:return "Error";}
    return "Unknown";
}
std::string filter_value(const SystemMessage& m,std::size_t i){
    switch(i){case 0:return m.category;case 1:return m.subcategory;case 2:return severity_name(m.severity);case 3:return m.sender;default:return {};}
}
std::string time_label(std::time_t t,bool date){
    std::tm tm{};
#if defined(_WIN32)
    if(localtime_s(&tm,&t)!=0)return "--";
#else
    if(!localtime_r(&t,&tm))return "--";
#endif
    char buf[64]{};
    return std::strftime(buf,sizeof(buf),date?"%d.%m.%Y %H:%M:%S":"%H:%M:%S",&tm)?buf:"--";
}
std::optional<std::uint64_t> scale_bytes(std::uint64_t n,std::uint64_t scale){
    if(scale==0||n>std::numeric_limits<std::uint64_t>::max()/scale)return {};
    return n*scale;
}
#if defined(__linux__)
std::optional<std::uint64_t> proc_kib(const std::filesystem::path& path,std::string_view key){
    std::ifstream f(path);
    for(std::string line;std::getline(f,line);){
        if(!line.starts_with(key))continue;
        std::istringstream s(line.substr(key.size()));
        std::uint64_t n=0;std::string unit;
        if(s>>n>>unit&&unit=="kB")return scale_bytes(n,1024);
        return {};
    }
    return {};
}
#endif
std::optional<SystemResourceUsage> memory_usage(){
#if defined(__linux__)
    // Host kernel's own memory accounting, not an MA station's installed RAM.
    const auto total=proc_kib("/proc/meminfo","MemTotal:"),available=proc_kib("/proc/meminfo","MemAvailable:");
    if(total&&available&&*total>0&&*available<=*total)return SystemResourceUsage{*total,*available,*total-*available};
#endif
    return {};
}
std::optional<std::uint64_t> resident_bytes(){
#if defined(__linux__)
    return proc_kib("/proc/self/status","VmRSS:");
#else
    return {};
#endif
}
std::optional<SystemResourceUsage> disk_usage(std::filesystem::path path){
#if defined(__unix__) || defined(__APPLE__)
    std::error_code ec;
    if(path.empty())path=std::filesystem::current_path(ec);
    if(ec)return {};
    if(!std::filesystem::is_directory(path,ec)){
        path=path.parent_path();
        if(path.empty())path=".";
    }
    struct statvfs st{};
    if(::statvfs(path.c_str(),&st)!=0)return {};
    const auto total=scale_bytes(st.f_blocks,st.f_frsize),free=scale_bytes(st.f_bfree,st.f_frsize);
    if(total&&free&&*total>0&&*free<=*total)return SystemResourceUsage{*total,*free,*total-*free};
#else
    (void)path;
#endif
    return {};
}
std::size_t scroll_limit(std::size_t count,std::size_t visible){return count>visible?count-visible:0;}
std::size_t row_start(std::size_t count,std::size_t visible,std::size_t scroll){
    const auto end=count-std::min(scroll,scroll_limit(count,visible));
    return end>visible?end-visible:0;
}
std::string number(double v,int precision=1){std::ostringstream o;o<<std::fixed<<std::setprecision(precision)<<v;return o.str();}
std::string gigabytes(std::uint64_t v){return number(static_cast<double>(v)/1073741824.,2)+" GiB";}
std::string percent(double v){return number(v)+"%";}
void fill(Surface& s,Rect r,std::uint32_t c){if(!r.empty())s.fill_rect(r.x,r.y,r.w,r.h,c);}
void frame(Surface& s,Rect r,std::uint32_t c){if(!r.empty())s.frame_rect(r.x,r.y,r.w,r.h,c);}
std::string clipped(std::string value,int width,int font){
    if(width<=0)return {};
    if(stroke_text_width(value,font)<=width)return value;
    while(!value.empty()){
        value.pop_back();
        while(!value.empty()&&(static_cast<unsigned char>(value.back())&0xc0)==0x80)value.pop_back();
        if(stroke_text_width(value+"...",font)<=width)return value+"...";
    }
    return {};
}
void label(Surface& s,Rect r,std::string text,int font,std::uint32_t color,bool center=false){
    if(r.empty()||font<1||r.h<font)return;
    text=clipped(std::move(text),r.w-6,font);
    const int x=center?r.x+(r.w-stroke_text_width(text,font))/2:r.x+3;
    s.stroke_text_line(x,r.y+(r.h-font)/2,text,color,font);
}
void key(Surface& s,const Theme& t,Rect r,const std::string& text,int font,bool active=false){
    fill(s,r,t.key_face);frame(s,r,t.accent_dim);
    label(s,r,text,font,active?t.accent:t.key_text,true);
}
std::string status_title(SystemWindowKind k){
    switch(k){case SystemWindowKind::DeskStatus:return "Status";case SystemWindowKind::SystemMonitor:return "System Monitor";
    case SystemWindowKind::MessageCenter:return "Message Center View";case SystemWindowKind::Performance:return "Realtime Performance";}
    return {};
}
void paint_title(Surface& s,const Theme& t,const SystemWindowLayout& l,SystemWindowKind kind){
    fill(s,l.title,t.title_blue);
    frame(s,l.title,t.frame);
    if(!l.options.empty()){
        const float radius=static_cast<float>(std::min(l.options.w,l.options.h))*.30f;
        s.disc(static_cast<float>(l.options.x)+static_cast<float>(l.options.w)*.5f,
               static_cast<float>(l.options.y)+static_cast<float>(l.options.h)*.5f,radius,t.trackball);
    }
    Rect title=l.title;
    title.x+=l.options.w;title.w-=l.options.w;
    if(kind==SystemWindowKind::Performance)title.w-=l.pause.w+l.mode.w;
    label(s,title,status_title(kind),std::min(l.title.h-2,l.font+3),t.title_blue_text,kind!=SystemWindowKind::MessageCenter);
}
void scrollbars(Surface& s,const Theme& t,const SystemWindowLayout& l,std::size_t n,std::size_t scroll){
    key(s,t,l.scroll_up,"^",l.font,true);key(s,t,l.scroll_down,"v",l.font,true);
    fill(s,l.scroll_track,t.background);frame(s,l.scroll_track,t.accent_dim);
    if(!l.scroll_track.empty()&&n){
        const auto visible=l.visible_rows();
        const int thumb=std::clamp(static_cast<int>(l.scroll_track.h*std::min(1.,static_cast<double>(visible)/static_cast<double>(n))),1,l.scroll_track.h);
        const auto lim=scroll_limit(n,visible);
        const double ratio=lim?1.-static_cast<double>(std::min(scroll,lim))/static_cast<double>(lim):1.;
        fill(s,{l.scroll_track.x+1,l.scroll_track.y+static_cast<int>(ratio*(l.scroll_track.h-thumb)),std::max(0,l.scroll_track.w-2),thumb},t.panel);
    }
    key(s,t,l.horizontal_left,"<",l.font,true);key(s,t,l.horizontal_right,">",l.font,true);
    fill(s,l.horizontal_track,t.background);frame(s,l.horizontal_track,t.accent_dim);
}
std::string flat_text(std::string text){std::replace(text.begin(),text.end(),'\n',' ');return text;}
std::vector<std::string> detail_lines(std::string_view text,int width,int font){
    std::vector<std::string> lines;
    std::string line;
    for(char c:text){
        if(c=='\n'){lines.push_back(std::move(line));line.clear();continue;}
        line.push_back(c);
        if(stroke_text_width(line,font)>width&&line.size()>1){
            line.pop_back();lines.push_back(std::move(line));line=std::string(1,c);
        }
    }
    lines.push_back(std::move(line));return lines;
}
constexpr auto history_span=std::chrono::seconds(5);
double millis(SystemSteadyClock::duration d){return std::chrono::duration<double,std::milli>(d).count();}
} // namespace

SystemDeskCounts system_desk_counts(const Console& console){
    SystemDeskCounts counts;
    if(const auto* bank=console.executors()){
        counts.assigned_executors=0;counts.running_executors=0;
        for(const auto& e:bank->executors())if(e.sequence>0||e.native_occupied)++*counts.assigned_executors;
    }
    std::set<int> sequences;
    counts.cues=console.cues().size();
    for(const auto& cue:console.cues())sequences.insert(cue.sequence);
    counts.sequences=sequences.size();
    for(int sequence:sequences)if(console.sequence_active(sequence)){
        ++counts.active_sequences;
        if(counts.running_executors&&console.playback_executor_of(sequence))++*counts.running_executors;
    }
    counts.fixtures=console.patch().size();
    for(const auto& p:console.patch().entries())counts.patched_dmx_slots+=p.footprint;
    counts.active_effects=console.effects().running_count();
    for(const auto& [id,t]:console.timers()){(void)id;if(t.running)++counts.active_timers;}
    return counts;
}
void SystemDiagnostics::record_message(SystemSeverity severity,std::string_view category,std::string_view subcategory,
    std::string_view sender,std::string_view text,std::time_t wall){
    SystemMessage m{next_id_++,wall,severity,bounded(category,96),bounded(subcategory,96),bounded(sender,96),bounded(text,max_message_bytes,true)};
    if(m.category.empty())m.category="Local";
    if(m.subcategory.empty())m.subcategory="General";
    if(m.sender.empty())m.sender="Local application";
    journal_bytes_+=entry_bytes(m);messages_.push_back(std::move(m));
    while(messages_.size()>max_messages||journal_bytes_>max_journal_bytes){
        journal_bytes_-=entry_bytes(messages_.front());messages_.pop_front();
    }
}
void SystemDiagnostics::record_feedback(std::string_view command,std::string_view result,bool ok,std::time_t wall){
    std::string text=bounded(command,max_message_bytes/2,true);
    if(!text.empty()&&!result.empty())text+=" -> ";
    text+=bounded(result,max_message_bytes-text.size(),true);
    record_message(ok?SystemSeverity::Info:SystemSeverity::Warning,"Command","Feedback","Local application",text,wall);
}
void SystemDiagnostics::record_timing(SystemTimingLane lane,double elapsed,SystemSteadyClock::time_point ended){
    const int n=static_cast<int>(lane);
    if(n<0||n>6||!std::isfinite(elapsed)||elapsed<0||(!timings_.empty()&&ended<timings_.back().ended))return;
    timings_.push_back({lane,ended,elapsed});
    while(timings_.size()>max_timings)timings_.pop_front();
}
bool SystemDiagnostics::sample_status(const Console& console,const std::filesystem::path& path,
    std::optional<bool> output,std::string_view version,SystemSteadyClock::time_point now){
    if(status_.sampled&&now-status_.sampled_at<std::chrono::seconds(1))return false;
    SystemStatusSnapshot snapshot;
    snapshot.sampled=true;snapshot.sampled_at=now;snapshot.app_version=bounded(version,128);
    snapshot.counts=system_desk_counts(console);
    snapshot.memory=memory_usage();snapshot.resident_bytes=resident_bytes();snapshot.disk=disk_usage(path);
    const auto ticks=std::clock();
    if(ticks!=static_cast<std::clock_t>(-1)){
        const double seconds=static_cast<double>(ticks)/CLOCKS_PER_SEC;
        const double elapsed=millis(now-status_.sampled_at)/1000.;
        if(status_.sampled&&previous_cpu_seconds_&&elapsed>0&&seconds>=*previous_cpu_seconds_)
            snapshot.process_cpu_percent=(seconds-*previous_cpu_seconds_)/elapsed*100.;
        previous_cpu_seconds_=seconds;
    }else previous_cpu_seconds_.reset();
    snapshot.output_enabled=output;
    if(output&&*output)snapshot.frames_sent=console.frames_sent();
    status_=std::move(snapshot);return true;
}
bool SystemWindowSettings::valid()const{
    for(const auto& f:filters)if(f.size()>96||std::any_of(f.begin(),f.end(),[](unsigned char c){return c<32||c==127;}))return false;
    return filters[2].empty()||filters[2]=="Info"||filters[2]=="Warning"||filters[2]=="Error";
}
std::vector<const SystemMessage*> system_filtered_messages(const SystemDiagnostics& d,const SystemWindowSettings& settings){
    std::vector<const SystemMessage*> result;
    for(const auto& m:d.messages()){
        bool accept=true;
        for(std::size_t i=0;i<settings.filters.size();++i)
            if(!settings.filters[i].empty()&&settings.filters[i]!=filter_value(m,i)){accept=false;break;}
        if(accept)result.push_back(&m);
    }
    return result;
}
std::vector<std::string> system_filter_choices(const SystemDiagnostics& d,const SystemWindowSettings& settings,std::size_t filter){
    if(filter>=settings.filters.size())return {};
    std::set<std::string> values;
    if(filter==2)values={"Info","Warning","Error"};
    else for(const auto& m:d.messages())values.insert(filter_value(m,filter));
    if(!settings.filters[filter].empty())values.insert(settings.filters[filter]);
    std::vector<std::string> out{""};
    out.insert(out.end(),values.begin(),values.end());return out;
}
std::optional<SystemPerformanceStats> system_performance_stats(const std::deque<SystemTimingSample>& samples,
    SystemTimingLane lane,SystemSteadyClock::time_point now){
    SystemPerformanceStats out;
    double sum=0,busy=0;
    for(const auto& x:samples){
        if(x.lane!=lane||x.ended>now||x.ended<now-history_span||!std::isfinite(x.elapsed_ms)||x.elapsed_ms<0)continue;
        const double age=millis(now-x.ended);
        // No guessed tick rate: actual recorded wall-duration only.
        busy+=std::min(x.elapsed_ms,5000.-age);
        out.last_ms=x.elapsed_ms;out.peak_ms=std::max(out.peak_ms,x.elapsed_ms);sum+=x.elapsed_ms;++out.samples;
    }
    if(!out.samples)return {};
    out.mean_ms=sum/static_cast<double>(out.samples);
    out.busy_percentage=std::clamp(busy/5000.*100.,0.,100.);
    return out;
}
std::size_t SystemWindowLayout::visible_rows()const{return rows.empty()?0:static_cast<std::size_t>(rows.h/std::max(1,row_height));}
Rect SystemWindowLayout::row_rect(std::size_t row)const{
    if(row>=visible_rows())return {};
    return {rows.x,rows.y+static_cast<int>(row)*row_height,rows.w,row_height};
}
Rect SystemWindowLayout::filter_row_rect(std::size_t row)const{
    if(filter_menu.empty()||row>=static_cast<std::size_t>(filter_menu.h/std::max(1,row_height)))return {};
    return {filter_menu.x,filter_menu.y+static_cast<int>(row)*row_height,filter_menu.w,row_height};
}
SystemWindowLayout system_window_layout(Rect frame_rect,SystemWindowKind kind,const SystemWindowState& state){
    SystemWindowLayout l;l.frame=frame_rect;
    if(frame_rect.empty())return l;
    l.font=std::clamp(frame_rect.h/24,10,16);l.row_height=l.font+5;
    const auto r=frame_rect;
    const int hh=std::clamp(r.w/16,22,50);
    l.title={r.x,r.y,r.w,std::min(r.h,hh)};l.options={r.x,r.y,std::min(r.w,l.title.h),l.title.h};
    l.body={r.x+2,r.y+l.title.h+2,std::max(0,r.w-4),std::max(0,r.h-l.title.h-4)};
    if(kind==SystemWindowKind::Performance){
        const int bw=std::min(r.w/4,std::max(54,r.w/9));
        l.pause={r.x+r.w-2*bw,r.y,bw,l.title.h};l.mode={r.x+r.w-bw,r.y,bw,l.title.h};
        return l;
    }
    if(l.body.empty())return l;
    const int sw=std::min(l.body.w/5,std::clamp(r.w/20,16,34));
    const int sh=std::min(l.body.h/5,std::clamp(r.h/14,18,34));
    int y=l.body.y, bottom=l.body.y+l.body.h;
    if(kind==SystemWindowKind::DeskStatus){
        l.rows={l.body.x,y,std::max(0,l.body.w-sw-1),l.body.h};
        const int sx=l.body.x+l.body.w-sw;
        l.scroll_up={sx,y,sw,std::min(sh,l.rows.h)};
        l.scroll_down={sx,y+std::max(0,l.rows.h-sh),sw,std::min(sh,l.rows.h)};
        l.scroll_track={sx,y+l.scroll_up.h,sw,std::max(0,l.rows.h-l.scroll_up.h-l.scroll_down.h)};
        return l;
    }
    if(kind==SystemWindowKind::MessageCenter){
        const int fh=std::min(std::max(0,l.body.h/5),l.row_height+5);
        for(int i=0;i<4;++i){
            const int a=l.body.x+l.body.w*i/4,b=l.body.x+l.body.w*(i+1)/4;
            l.filters[static_cast<std::size_t>(i)]={a,y,b-a-1,fh};
        }
        y+=fh+1;
        l.table_header={l.body.x,y,std::max(0,l.body.w-sw),std::min(l.row_height,std::max(0,bottom-y))};
        y+=l.table_header.h;
        const auto detail_h=std::min(std::max(0,bottom-y)/4,r.h/5);
        l.detail={l.body.x,bottom-detail_h,l.body.w,detail_h};
        bottom-=detail_h+2;
        const int cuts[]{0,21,40,75,84,92,100};
        for(std::size_t i=0;i<6;++i){
            const int a=l.table_header.w*cuts[i]/100,b=l.table_header.w*cuts[i+1]/100;
            l.columns[i]={l.table_header.x+a,l.table_header.y,b-a,l.table_header.h};
        }
    }
    l.rows={l.body.x,y,std::max(0,l.body.w-sw-1),std::max(0,bottom-y-sh-1)};
    const int sx=l.body.x+l.body.w-sw;
    l.scroll_up={sx,y,sw,std::min(sh,l.rows.h)};
    l.scroll_down={sx,y+std::max(0,l.rows.h-sh),sw,std::min(sh,l.rows.h)};
    l.scroll_track={sx,y+l.scroll_up.h,sw,std::max(0,l.rows.h-l.scroll_up.h-l.scroll_down.h)};
    const int hbar_y=y+l.rows.h+1;
    l.horizontal_left={l.body.x,hbar_y,std::min(sw,l.rows.w),sh};
    l.horizontal_right={l.body.x+std::max(0,l.rows.w-sw),hbar_y,std::min(sw,l.rows.w),sh};
    l.horizontal_track={l.body.x+sw,hbar_y,std::max(0,l.rows.w-2*sw),sh};
    if(kind==SystemWindowKind::MessageCenter&&state.open_filter>=0&&state.open_filter<4){
        Rect a=l.filters[static_cast<std::size_t>(state.open_filter)];
        const int width=std::min(l.body.w,std::max(135,a.w));
        const int top=a.y+a.h+1;
        l.filter_menu={std::clamp(a.x,l.body.x,l.body.x+l.body.w-width),top,width,std::max(0,(l.body.y+l.body.h-top)/l.row_height*l.row_height)};
    }
    return l;
}
namespace {
struct StatusRow {std::string text;bool heading=false;std::optional<double> bar;};
std::vector<StatusRow> desk_status_rows(const SystemStatusSnapshot& snap,
                                       const std::deque<SystemTimingSample>& timings,SystemSteadyClock::time_point now){
    std::vector<StatusRow> rows;
    auto header=[&](std::string text){rows.push_back({std::move(text),true,{}});};
    auto line=[&](std::string text,std::optional<double> bar={}){rows.push_back({std::move(text),false,bar});};
    header("Version");
    line("Local grandMA2 port");
    line(snap.app_version.empty()?"Version/build not supplied":snap.app_version);
    const auto usage=[&](std::string title,const std::optional<SystemResourceUsage>& r){
        header(std::move(title));
        if(!r||!r->total_bytes){line("Unavailable");return;}
        const auto frac=static_cast<double>(r->used_bytes)/static_cast<double>(r->total_bytes);
        line("Total: "+gigabytes(r->total_bytes),frac);
        line("Free:  "+gigabytes(r->available_bytes)+" ("+percent((1.-frac)*100.)+")",frac);
        line("Used:  "+gigabytes(r->used_bytes)+" ("+percent(frac*100.)+")",frac);
    };
    usage("Memory (host)",snap.memory);
    line(snap.resident_bytes?"Process RSS: "+gigabytes(*snap.resident_bytes):"Process RSS: unavailable");
    usage("Disk (show filesystem)",snap.disk);
    header("Executor");
    if(!snap.sampled){line("Waiting for status sample");}
    else{
        const auto count=[](const std::optional<std::size_t>& n){return n?std::to_string(*n):"Unavailable";};
        line(count(snap.counts.assigned_executors)+" assigned sequence executors");
        line(count(snap.counts.running_executors)+" running executor-owned sequences");
        line(std::to_string(snap.counts.active_sequences)+" active sequences (all)");
    }
    header("Sequence");
    line(snap.sampled?std::to_string(snap.counts.cues)+" decoded cues, "+std::to_string(snap.counts.sequences)+" sequences":"Unavailable");
    line("Cue parts: unavailable");
    header("Parameter");
    line(snap.sampled?std::to_string(snap.counts.fixtures)+" fixtures, "+std::to_string(snap.counts.patched_dmx_slots)+" patched DMX slots":"Unavailable");
    line("MA unlocked parameter capacity: unavailable");
    header("Work Load");
    line(snap.process_cpu_percent?"Process CPU: "+percent(*snap.process_cpu_percent)+" (one core = 100%)":"Process CPU: waiting for two samples",
        snap.process_cpu_percent?std::optional<double>{std::clamp(*snap.process_cpu_percent/100.,0.,1.)}:std::nullopt);
    const auto tick=system_performance_stats(timings,SystemTimingLane::Tick,now);
    line(tick?"Engine tick: "+number(tick->last_ms,2)+" ms; peak "+number(tick->peak_ms,2)+" ms":"Engine timing: unavailable");
    if(snap.sampled)line(std::to_string(snap.counts.active_effects)+" local effects, "+std::to_string(snap.counts.active_timers)+" running timers");
    header("Network");
    line("MA-Net session telemetry unavailable");
    line(!snap.output_enabled?"Local output: unknown":!*snap.output_enabled?"Local output: disabled":
        snap.frames_sent?"Sink frames sent: "+std::to_string(*snap.frames_sent):"Local output enabled; counter unavailable");
    header("Remotes and Telnet Sessions");
    line("MA remote/session telemetry unavailable");
    header("Graphic");
    double total_frames=0;
    for(int i=1;i<=6;++i)if(const auto stats=system_performance_stats(timings,static_cast<SystemTimingLane>(i),now))
        total_frames+=static_cast<double>(stats->samples);
    line(total_frames>0?"Local redraws in preceding 5 s: "+number(total_frames,0):"Local redraw timing: no recent samples");
    line("GPU and vendor image-cache telemetry unavailable");
    return rows;
}
void paint_desk_status(Surface& s,const Theme& t,const SystemWindowLayout& l,const SystemDiagnostics& d,
                       const SystemWindowState& state,SystemSteadyClock::time_point now){
    const auto rows=desk_status_rows(d.status(),d.timings(),now);
    const auto visible=l.visible_rows(),offset=std::min(state.scroll,scroll_limit(rows.size(),visible));
    // Status's permanent headings start from top, unlike appended logs.
    for(std::size_t i=0;i<visible&&i+offset<rows.size();++i){
        const auto& row=rows[i+offset];const auto rect=l.row_rect(i);
        if(row.heading){frame(s,rect,t.accent_dim);label(s,rect,row.text,l.font,t.text,true);}
        else{
            if(row.bar){
                const auto f=std::clamp(*row.bar,0.,1.);
                fill(s,{rect.x,rect.y,static_cast<int>(f*rect.w),rect.h},f>.85?0x802000:0x502020);
            }
            label(s,rect,row.text,l.font,t.text_dim);
        }
    }
    scrollbars(s,t,l,rows.size(),scroll_limit(rows.size(),visible)-offset);
}
void horizontal_label(Surface& s,Rect r,const std::string& value,std::size_t offset,int font,std::uint32_t color){
    // Offset in displayed source bytes; ensure the fallback font sees a complete UTF-8 start.
    offset=std::min(offset,value.size());
    while(offset<value.size()&&(static_cast<unsigned char>(value[offset])&0xc0)==0x80)++offset;
    label(s,r,value.substr(offset),font,color);
}
void paint_messages(Surface& s,const Theme& t,const SystemWindowLayout& l,SystemWindowKind kind,
                    const SystemDiagnostics& d,const SystemWindowState& state){
    std::vector<const SystemMessage*> messages;
    if(kind==SystemWindowKind::MessageCenter)messages=system_filtered_messages(d,state.settings);
    else for(const auto& m:d.messages())messages.push_back(&m);
    if(kind==SystemWindowKind::MessageCenter){
        static const std::array<std::string,4> names{"Cat","Subcat","Type","Sender"};
        for(std::size_t i=0;i<names.size();++i)key(s,t,l.filters[i],names[i]+": "+(state.settings.filters[i].empty()?"<Any>":state.settings.filters[i]),l.font);
        static const std::array<std::string,6> cols{"Time","Sender","Message","Type","Category","Subcategory"};
        for(std::size_t i=0;i<cols.size();++i){fill(s,l.columns[i],t.panel);frame(s,l.columns[i],t.accent_dim);label(s,l.columns[i],cols[i],l.font,t.text,true);}
    }
    const auto first=row_start(messages.size(),l.visible_rows(),state.scroll);
    const auto last=std::min(messages.size(),first+l.visible_rows());
    for(std::size_t i=first;i<last;++i){
        const auto& msg=*messages[i];const Rect rect=l.row_rect(i-first);
        if(kind==SystemWindowKind::SystemMonitor){
            horizontal_label(s,rect,time_label(msg.timestamp,false)+" : "+msg.category+"/"+msg.subcategory+" : "+flat_text(msg.text),
                             state.horizontal,l.font,t.text_dim);
            continue;
        }
        const bool current=state.scroll==0&&msg.id>state.seen_through;
        const auto color=msg.severity==SystemSeverity::Error?0xF04040:msg.severity==SystemSeverity::Warning?t.warn:
                         current?0x32C432:t.text_dim;
        if(msg.id==state.selected_id)fill(s,rect,0x514010);
        const std::array<std::string,6> data{time_label(msg.timestamp,true),msg.sender,flat_text(msg.text),
                                             severity_name(msg.severity),msg.category,msg.subcategory};
        for(std::size_t c=0;c<data.size();++c){
            Rect cell=l.columns[c];cell.y=rect.y;cell.h=rect.h;
            frame(s,cell,t.frame);
            if(c==2)horizontal_label(s,cell,data[c],state.horizontal,l.font,color);
            else label(s,cell,data[c],l.font,color);
        }
    }
    if(messages.empty())label(s,{l.rows.x,l.rows.y,l.rows.w,std::max(l.row_height,0)}, "No matching local messages",l.font,t.text_dim);
    scrollbars(s,t,l,messages.size(),state.scroll);
    if(kind==SystemWindowKind::MessageCenter){
        if(!l.detail.empty()){
        fill(s,l.detail,t.background);frame(s,l.detail,t.accent_dim);
        const auto found=std::find_if(messages.begin(),messages.end(),[&](const auto* m){return m->id==state.selected_id;});
        if(found!=messages.end()){
            const auto& m=**found;
            const auto lines=detail_lines(time_label(m.timestamp,true)+" "+m.sender+" "+severity_name(m.severity)+"\n"+m.text,l.detail.w-6,l.font);
            const auto visible=static_cast<std::size_t>(l.detail.h/std::max(1,l.row_height));
            const auto start=std::min(state.detail_scroll,scroll_limit(lines.size(),visible));
            for(std::size_t i=0;i<visible&&start+i<lines.size();++i)
                label(s,{l.detail.x,l.detail.y+static_cast<int>(i)*l.row_height,l.detail.w,l.row_height},lines[start+i],l.font,t.text);
        }
        }
        if(!l.filter_menu.empty()&&state.open_filter>=0){
            const auto choices=system_filter_choices(d,state.settings,static_cast<std::size_t>(state.open_filter));
            const auto capacity=static_cast<std::size_t>(l.filter_menu.h/l.row_height);
            const auto offset=std::min(state.filter_scroll,scroll_limit(choices.size(),capacity));
            const auto count=std::min(capacity,choices.size()-std::min(offset,choices.size()));
            fill(s,{l.filter_menu.x,l.filter_menu.y,l.filter_menu.w,static_cast<int>(count)*l.row_height},t.key_face);
            for(std::size_t i=0;i<count;++i)key(s,t,l.filter_row_rect(i),choices[offset+i].empty()?"<Any>":choices[offset+i],l.font,
                choices[offset+i]==state.settings.filters[static_cast<std::size_t>(state.open_filter)]);
        }
    }
}
void paint_performance(Surface& s,const Theme& t,const SystemWindowLayout& l,const SystemDiagnostics& d,
                       const SystemWindowState& state,SystemSteadyClock::time_point now){
    key(s,t,l.pause,"Pause",l.font,state.paused);
    key(s,t,l.mode,state.settings.performance_draw?"Draw":"Realtime",l.font);
    if(l.body.empty())return;
    if(state.paused)now=state.frozen_now;
    const auto& samples=state.paused?state.frozen_timings:d.timings();
    const int lanes=state.settings.performance_draw?6:1;
    const int graph_height=std::max(0,l.body.h-l.row_height);
    const int graph_x=l.body.x+std::min(l.body.w/3,120);
    const int graph_width=std::max(0,l.body.x+l.body.w-graph_x);
    for(int i=0;i<=25;++i){
        const int x=graph_x+graph_width*i/25;
        if(i<25)fill(s,{x,l.body.y,1,graph_height},0x18185F);
    }
    for(int i=0;i<lanes;++i){
        const auto lane=static_cast<SystemTimingLane>(state.settings.performance_draw?i+1:0);
        const int y=l.body.y+graph_height*i/lanes,next=l.body.y+graph_height*(i+1)/lanes;
        const Rect row{l.body.x,y,l.body.w,next-y};
        fill(s,{row.x,row.y,row.w,1},0x18185F);
        for(const auto& sample:samples){
            if(sample.lane!=lane||sample.ended>now||sample.ended<now-history_span||sample.elapsed_ms<0||!std::isfinite(sample.elapsed_ms))continue;
            const double right=5000.-millis(now-sample.ended);
            const double left=std::max(0.,right-sample.elapsed_ms);
            const int a=graph_x+static_cast<int>(left/5000.*graph_width),
                      b=graph_x+static_cast<int>(right/5000.*graph_width);
            fill(s,{a,row.y+1,std::min(graph_x+graph_width-a,std::max(1,b-a)),std::max(0,row.h-2)},state.settings.performance_draw?0xA00000:0xAA2020);
        }
        label(s,{row.x,row.y,graph_x-row.x,row.h},state.settings.performance_draw?"Screen "+std::to_string(i+1):"Engine tick",l.font,t.text);
        const auto stats=system_performance_stats(samples,lane,now);
        const std::string value=stats?number(stats->last_ms,2)+" ms / "+percent(stats->busy_percentage):"No samples";
        const int w=std::min(row.w,stroke_text_width(value,l.font)+8);
        Rect v{row.x+row.w-w,row.y,w,row.h};s.blend_rect(v.x,v.y,v.w,v.h,t.well,190);label(s,v,value,l.font,t.text);
    }
    label(s,{l.body.x,l.body.y+graph_height,l.body.w,l.row_height},
          state.settings.performance_draw?"Local draw durations / recorded last 5 s":"Local tick durations / MA-Net and USB task telemetry unavailable",l.font,t.text_dim);
}
} // namespace

void render_system_window(Surface& s,const Theme& t,Rect r,SystemWindowKind kind,
    const SystemDiagnostics& d,const SystemWindowState& state,SystemSteadyClock::time_point now){
    if(r.empty())return;
    // Render in its own viewport. Even an oversized message, small cell or
    // filter menu cannot paint into a neighboring window.
    s.push_viewport(r.x,r.y,r.w,r.h);
    const auto l=system_window_layout({0,0,r.w,r.h},kind,state);
    fill(s,l.frame,t.well);paint_title(s,t,l,kind);
    if(kind==SystemWindowKind::DeskStatus)paint_desk_status(s,t,l,d,state,now);
    else if(kind==SystemWindowKind::Performance)paint_performance(s,t,l,d,state,now);
    else paint_messages(s,t,l,kind,d,state);
    frame(s,l.frame,t.accent_dim);
    s.pop_viewport(r.x,r.y,r.w,r.h);
}
SystemWindowAction system_window_click(const SystemDiagnostics& d,SystemWindowState& state,SystemWindowKind kind,
    Rect r,int x,int y,int button,SystemSteadyClock::time_point now){
    if(!r.contains(x,y))return {};
    const auto l=system_window_layout(r,kind,state);
    if(l.options.contains(x,y))return {};
    if(kind==SystemWindowKind::Performance){
        if(button!=1)return {true,false,"Performance display is read-only"};
        if(l.pause.contains(x,y)){
            state.paused=!state.paused;
            if(state.paused){state.frozen_timings=d.timings();state.frozen_now=now;}
            else state.frozen_timings.clear();
            return {true,true,state.paused?"Performance display paused":"Performance display resumed"};
        }
        if(l.mode.contains(x,y)){state.settings.performance_draw=!state.settings.performance_draw;return {true,true,state.settings.performance_draw?"Draw performance":"Realtime performance"};}
        if(l.title.contains(x,y))return {};
        return {true,false,"Local measured timings only"};
    }
    if(kind==SystemWindowKind::MessageCenter&&state.open_filter>=0&&state.open_filter<4){
        const auto index=static_cast<std::size_t>(state.open_filter);
        const auto choices=system_filter_choices(d,state.settings,index);
        const auto capacity=l.filter_menu.empty()?0:static_cast<std::size_t>(l.filter_menu.h/l.row_height);
        const auto max=scroll_limit(choices.size(),capacity);
        state.filter_scroll=std::min(state.filter_scroll,max);
        if(l.filter_menu.contains(x,y)){
            if(button==4&&state.filter_scroll>0)--state.filter_scroll;
            if(button==5&&state.filter_scroll<max)++state.filter_scroll;
            if(button==1){
                const auto i=static_cast<std::size_t>((y-l.filter_menu.y)/l.row_height)+state.filter_scroll;
                if(i<choices.size()){
                    state.settings.filters[index]=choices[i];state.scroll=state.horizontal=state.detail_scroll=0;state.selected_id=0;
                    state.open_filter=-1;
                    return {true,true,"Message filter changed"};
                }
            }
            return {true,true,"Message filter list"};
        }
        state.open_filter=-1;
        return {true,true,"Message filter closed"};
    }
    if(kind==SystemWindowKind::MessageCenter&&button==1){
        for(std::size_t i=0;i<l.filters.size();++i)if(l.filters[i].contains(x,y)){
            state.open_filter=static_cast<int>(i);state.filter_scroll=0;return {true,true,"Message filter options"};
        }
    }
    if(l.title.contains(x,y))return {};
    std::vector<const SystemMessage*> messages;
    std::size_t count=0;
    if(kind==SystemWindowKind::DeskStatus)count=desk_status_rows(d.status(),d.timings(),now).size();
    else{
        if(kind==SystemWindowKind::MessageCenter)messages=system_filtered_messages(d,state.settings);
        else for(const auto& m:d.messages())messages.push_back(&m);
        count=messages.size();
    }
    const auto visible=l.visible_rows(),max=scroll_limit(count,visible);
    state.scroll=std::min(state.scroll,max);
    if(kind==SystemWindowKind::MessageCenter&&l.detail.contains(x,y)&&(button==4||button==5)){
        if(button==4&&state.detail_scroll>0)--state.detail_scroll;
        else if(button==5)state.detail_scroll=std::min(state.detail_scroll+1,SystemDiagnostics::max_message_bytes);
        return {true,true,"Message detail scrolled"};
    }
    const bool up=button==4||(button==1&&l.scroll_up.contains(x,y));
    const bool down=button==5||(button==1&&l.scroll_down.contains(x,y));
    if(up||down){
        if(kind==SystemWindowKind::DeskStatus){
            if(down)state.scroll=std::min(state.scroll+1,max);else if(state.scroll>0)--state.scroll;
        }else{
            if(up)state.scroll=std::min(state.scroll+1,max);else if(state.scroll>0)--state.scroll;
            if(state.scroll>0)state.seen_through=d.latest_message_id();
        }
        return {true,true,"Window scrolled"};
    }
    if(button==1&&l.scroll_track.contains(x,y)&&l.scroll_track.h>0){
        const double f=static_cast<double>(y-l.scroll_track.y)/std::max(1,l.scroll_track.h-1);
        state.scroll=static_cast<std::size_t>(std::llround((kind==SystemWindowKind::DeskStatus?f:1.-f)*static_cast<double>(max)));
        if(kind!=SystemWindowKind::DeskStatus&&state.scroll>0)state.seen_through=d.latest_message_id();
        return {true,true,"Window scrolled"};
    }
    if(button==1&&l.horizontal_left.contains(x,y)){state.horizontal=state.horizontal>=8?state.horizontal-8:0;return {true,true,"Log scrolled left"};}
    if(button==1&&l.horizontal_right.contains(x,y)){state.horizontal=std::min(state.horizontal+8,SystemDiagnostics::max_message_bytes);return {true,true,"Log scrolled right"};}
    if(kind==SystemWindowKind::MessageCenter&&button==1&&l.rows.contains(x,y)&&l.row_height>0){
        const auto row=static_cast<std::size_t>((y-l.rows.y)/l.row_height);
        const auto i=row_start(messages.size(),visible,state.scroll)+row;
        if(row<visible&&i<messages.size()){
            state.selected_id=messages[i]->id;state.detail_scroll=0;
            return {true,true,"Message detail selected"};
        }
    }
    return {true,false,"Read-only local diagnostics"};
}
void system_window_cancel_transient(SystemWindowState& state){
    state.scroll=state.horizontal=state.detail_scroll=state.filter_scroll=0;state.selected_id=state.seen_through=0;
    state.open_filter=-1;state.paused=false;state.frozen_timings.clear();state.frozen_now={};
}
} // namespace gma2port

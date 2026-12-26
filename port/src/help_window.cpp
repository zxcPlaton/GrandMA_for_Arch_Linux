#include "gma2port/help_window.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace gma2port {
namespace {
std::string folded(std::string_view text){
    std::string out(text);for(auto& c:out)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return out;
}
std::string trim(std::string_view text){
    while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.front())))text.remove_prefix(1);
    while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.back())))text.remove_suffix(1);
    return std::string(text);
}
std::string clean_query(std::string_view text){
    std::string out;out.reserve(std::min<std::size_t>(128,text.size()));
    for(unsigned char c:text){if(out.size()>=128)break;if(c>=32&&c!=127)out.push_back(static_cast<char>(c));}
    if(out.size()==128&&text.size()>128){
        std::size_t start=out.size()-1;
        while(start>0&&(static_cast<unsigned char>(out[start])&0xc0)==0x80)--start;
        const auto c=static_cast<unsigned char>(out[start]);
        const std::size_t want=c<0x80?1:(c&0xe0)==0xc0?2:(c&0xf0)==0xe0?3:(c&0xf8)==0xf0?4:1;
        if(out.size()-start<want)out.resize(start);
    }
    return out;
}
std::size_t topic_index(std::string_view id){
    const auto& topics=local_help_topics();
    for(std::size_t i=0;i<topics.size();++i)if(topics[i].id==id)return i;
    return 0;
}
std::size_t scroll_limit(std::size_t count,std::size_t shown){return count>shown?count-shown:0;}
void initialize_history(HelpWindowState& state){
    if(state.history.empty()){state.history.push_back(topic_index(state.settings.topic));state.history_position=0;}
    else state.history_position=std::min(state.history_position,state.history.size()-1);
}
void open(HelpWindowState& state,std::size_t index,bool record=true){
    if(index>=local_help_topics().size())return;
    initialize_history(state);
    if(record&&state.history[state.history_position]!=index){
        state.history.resize(state.history_position+1);state.history.push_back(index);
        if(state.history.size()>64)state.history.erase(state.history.begin());
        state.history_position=state.history.size()-1;
    }
    state.settings.topic=std::string(local_help_topics()[index].id);
    state.body_scroll=0;
    state.notice.clear();
}
Rect inset(Rect r,int n){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
void label(Surface& s,Rect r,std::string text,int font,std::uint32_t color,bool center=false){
    if(r.empty()||r.h<font)return;
    while(!text.empty()&&stroke_text_width(text,font)>r.w-4)text.pop_back();
    stroke_text(s,r.x+(center?std::max(2,(r.w-stroke_text_width(text,font))/2):2),r.y+(r.h-font)/2,text,color,font);
}
void key(Surface& s,const Theme& t,Rect r,const std::string& text,int font,bool enabled=true,bool active=false){
    if(r.empty())return;
    s.rounded_rect(r.x,r.y,r.w,r.h,2,active?t.key_face_lit:t.key_face);
    s.rounded_frame(r.x,r.y,r.w,r.h,2,t.frame,1);
    label(s,r,text,font,enabled?t.accent:t.text_muted,true);
}
std::vector<std::string> article_lines(const HelpWindowState& state,int width,int font){
    const auto& topic=local_help_topics()[topic_index(state.settings.topic)];
    std::string content=std::string(topic.title)+"\n\n"+std::string(topic.body);
    std::vector<std::string> result;
    std::istringstream lines(content);
    for(std::string raw;std::getline(lines,raw);){
        if(raw.empty()){result.emplace_back();continue;}
        std::istringstream words(raw);std::string line;
        for(std::string word;words>>word;){
            std::string candidate=line.empty()?word:line+" "+word;
            if(!line.empty()&&stroke_text_width(candidate,font)>width){result.push_back(line);line=word;}
            else line=std::move(candidate);
            // Long local path/URL, wrap rather than let it bleed outside its pane.
            while(line.size()>1&&stroke_text_width(line,font)>width){
                std::size_t n=1;while(n+1<line.size()&&stroke_text_width(line.substr(0,n+1),font)<=width)++n;
                result.push_back(line.substr(0,n));line.erase(0,n);
            }
        }
        result.push_back(std::move(line));
    }
    return result;
}
void reset_query_scroll(HelpWindowState& state){state.tree_scroll=0;state.notice.clear();}
std::size_t previous_character(std::string_view s,std::size_t pos){
    pos=std::min(pos,s.size());if(pos==0)return 0;--pos;
    while(pos>0&&(static_cast<unsigned char>(s[pos])&0xc0)==0x80)--pos;
    return pos;
}
std::size_t next_character(std::string_view s,std::size_t pos){
    pos=std::min(pos,s.size());if(pos==s.size())return pos;++pos;
    while(pos<s.size()&&(static_cast<unsigned char>(s[pos])&0xc0)==0x80)++pos;
    return pos;
}
} // namespace

const std::vector<HelpTopic>& local_help_topics(){
    // Newly written project-local notes, based on the implemented parser and
    // tested workflows. Examples are display-only and never sent to the desk.
    static const std::vector<HelpTopic> topics{
        {"start","Getting started","GrandMA for Arch Linux","help manual about",
         "This is the independent Linux port's local help, not the MA Lighting manual. It documents implemented controls and known limits.\n\n"
         "A normal start opens a clean personal workspace. The six display windows share one console and programmer. Output is disabled on ordinary launches.\n"
         "Choose a topic at left, or use Search. Up/down moves between topics; back/forward visits previously opened topics. Examples are for reading only.\n\n"
         "The full original vendor documentation is available separately at https://help2.malighting.com/grandMA2/en/help/."},
        {"workspace","Getting started","Screens and workspace","screen extern view overlay windows",
         "Screen 2 through Screen 6 open separate native clients. Each retains its own arrangement. Click an unused part of the workspace to open Create Basic Window.\n"
         "The Command Overlay is a temporary moveable panel over one screen; it uses the shared command line. The navigation key or its X closes it."},
        {"backup","Getting started","Backup, Save and Load","new save load show backup",
         "Backup offers New Show, Load Show and Save Show. Use separate copies of native input shows; the independent show format records supported objects.\n"
         "Save example.show\nLoad example.show\n"
         "Native import is a supported subset. Unknown data and unsupported objects are not reconstructed."},
        {"fixture-library","Patch","Fixture type library","fixture xml catalog importer diagnostics gdtf",
         "Place your exported MA2 Fixture Type XML files in the fixtures directory beside bin, or use the --fixtures path at launch.\n"
         "Setup > Patch & Fixture Schedule > Add Fixture > From Library opens real registered profiles. The Diagnostic area reports refused mappings and unknown records. Fixture-instance exports are not Fixture Type definitions."},
        {"patch","Patch","Patch","fixture universe address dimmer type",
         "Patch establishes the fixture's DMX route and declared type. Check universe, start address and footprint before applying.\n\n"
         "Patch Fixture 1 At Universe 1 Address 1 Type Dimmer\n"
         "The fixture number is not itself a DMX address."},
        {"selection","Programmer","Fixture, Channel and At","fixture channel at full zero thru selection programmer",
         "Fixture selects fixture identifiers. Channel selects logical or raw channel routes according to the actual patch. At supplies a level to the selection.\n\n"
         "Fixture 1 Thru 4 At 50\nFixture 2 At Pan 30\n"
         "Only attributes declared by a supported fixture profile can be addressed with a named attribute."},
        {"clear","Programmer","Clear","clear selection values programmer release",
         "Clear is staged: the first clear removes selection; later stages deactivate and remove programmer values. Clearing the programmer is not the same as Off on every playback. The physical Clear hold completes the remaining stages."},
        {"groups","Programmer","Group","store group recall fixtures",
         "Store a current selection in a group, then recall its selection later.\n\n"
         "Fixture 1 Thru 4\nStore Group 1\nGroup 1"},
        {"presets","Programmer","Preset","store preset recall at preset typed",
         "Presets store supported programmer attributes separately from cue numbers. Typed slots use a preset type and slot address. A preset recall uses the current eligible selection.\n\n"
         "Fixture 1 At 50\nStore Preset 1.2\nPreset 1.2"},
        {"color","Programmer","Color Picker and encoders","color mix RGB HSB CMY link faders",
         "The permanent Color Picker applies primary RGB or CMY mixing to supported selected fixture profiles. HSB, optical faders and declared raw channels are distinct views. Link HSB, CMY or RGB connects the shared encoders.\n"
         "Unverified ColorWheel ranges, Q calibration and vendor gel swatches do not invent output. A mixed unsupported fixture selection refuses the complete color edit."},
        {"smart","Programmer","Smart channel sets","smart set named attribute gobo fixture function",
         "Smart recalls named channel sets from verified fixture type metadata for the active preset type. Choose its feature and subattribute, then a set available on the complete selection. Different fixture types can have different physical DMX ranges for the same declared set.\n"
         "Unverified or overlapping mappings are refused; proprietary symbols and fixture-definition writeback require additional verified support."},
        {"store","Playback","Store, Cue and Sequence","store sequence cue fade timing",
         "Store records active programmer values. Sequence identifies an ordered set of cues. Fade and Delay configure timing of a new Store.\n\n"
         "Fixture 1 At 50\nFade 2\nStore Sequence 12 Cue 1\n"
         "Use the sequence sheets to inspect real stored values."},
        {"assign","Playback","Assign and Select Executor","assign executor sequence select fader button",
         "Assign connects a sequence to a physical executor. Select changes the target without implicitly playing a cue. Physical fader 1 and button 101 are distinct.\n\n"
         "Assign Executor 1 Sequence 12\nSelect Executor 1\n"
         "Imported occupied but undecoded assignments are not blank slots."},
        {"go","Playback","Go, GoBack, Pause and Off","go executor sequence play pause off cue",
         "Go advances an assigned sequence. GoBack visits the preceding cue; Pause changes the playback's paused state; Off releases that playback while preserving stored cues and assignment.\n\n"
         "Go Executor 1\nPause Executor 1\nOff Executor 1\n"
         "Several sequences may hold independent playback contributions."},
        {"control-windows","Playback","Control windows","command section wing encoder bar master xfade",
         "Command Section shows the selected executor's real cue strip and Master. Command Wing Bar combines six faders and buttons with command and encoder controls. Encoder Bar uses the shared active attribute context.\n"
         "Manual XFade, Program/Exec Time and unsupported Rate controls explicitly refuse until actual engine support exists."},
        {"effects","Playback","Effects and timers","effect timer clock running playback",
         "Running Effects and Running Playbacks inspect actual local active state. Stopping a local effect does not delete its definition. Native effect bodies that cannot be executed remain unavailable.\n\n"
         "Go Timer 1\nPause Timer 1\n"
         "Clock can show actual system time or supported local timers."},
        {"layout","Views","Layout and Stage","layout store object stage camera preview",
         "Layout Pool holds named fixture layouts; Layout View displays the selected layout and its real fixture objects. Stage uses the supported simulated fixture geometry and local DMX state.\n\n"
         "Fixture 1 Thru 4\nStore Layout 3\nLabel Layout 3 \"Rig A\"\n"
         "Unknown native geometry or assets are not replaced with fictional user objects."},
        {"views","Views","Named Views","view button store recall workspace profile",
         "Create windows first. To save their arrangement, use Store and the chosen View button, select target screens and name the View. Recall restores that named arrangement.\n"
         "The current working layout and saved View definitions are separate profiles."},
        {"info","Views","Info and Sequence Info","information note linked cue sequence info",
         "Info displays notes owned by the linked or manually selected object. Sequence Info shows cue notes in its linked sequence. Notes share the same underlying object identity; native unreadable notes remain unknown rather than being presented as empty."},
        {"system","System","Local system diagnostics","desk status system monitor message center performance",
         "Desk Status displays actual local OS and playback counts. System Monitor records local runtime messages. Message Center filters genuine entries and shows details. Performance charts instrumented engine and redraw durations. Pause freezes that graph only.\n"
         "Vendor MA-Net, licensing, hardware task and remote-session telemetry are unavailable unless genuinely instrumented."},
        {"limitations","System","Compatibility limits","native hardware unsupported license network safety output",
         "This project is not the original onPC executable. Independent data can be authored and saved, and verified parts of native shows can be imported. Unsupported native object bodies, hardware protocols and undocumented geometry are reported rather than invented.\n"
         "A normal independent session computes its local state without sending physical lighting output. Do not treat this project's simulation as evidence of real equipment compatibility."},
    };
    return topics;
}
std::vector<std::size_t> local_help_search(std::string_view query){
    std::istringstream terms(folded(trim(clean_query(query))));std::vector<std::string> tokens;
    for(std::string token;terms>>token;)tokens.push_back(std::move(token));
    const auto& topics=local_help_topics();std::vector<std::size_t> matches;
    for(std::size_t i=0;i<topics.size();++i){
        const auto& topic=topics[i];
        const auto hay=folded(std::string(topic.id)+" "+std::string(topic.title)+" "+std::string(topic.keywords)+" "+std::string(topic.body));
        if(std::all_of(tokens.begin(),tokens.end(),[&](const auto& t){return hay.find(t)!=std::string::npos;}))matches.push_back(i);
    }
    return matches;
}
bool HelpWindowSettings::valid()const{
    const auto& topics=local_help_topics();
    return std::any_of(topics.begin(),topics.end(),[&](const auto& t){return t.id==topic;});
}
std::size_t help_window_current_topic(const HelpWindowState& state){return topic_index(state.settings.topic);}
void help_window_open_query(HelpWindowState& state,std::string_view raw){
    std::string query=trim(clean_query(raw));const auto lower=folded(query);
    if(lower=="help"||lower=="?")query.clear();
    else if(lower.starts_with("help "))query=trim(std::string_view(query).substr(5));
    else if(query.ends_with("/?"))query=trim(std::string_view(query).substr(0,query.size()-2));
    if(query.size()>=2&&query.front()=='"'&&query.back()=='"')query=query.substr(1,query.size()-2);
    state.query.clear();state.search_open=state.search_focus=state.select_all=false;state.caret=0;state.tree_scroll=0;
    if(query.empty()){open(state,0);return;}
    const auto q=folded(query);const auto& topics=local_help_topics();
    static constexpr std::array<std::pair<std::string_view,std::string_view>,16> aliases{{
        {"fixture","selection"},{"channel","selection"},{"at","selection"},{"full","selection"},
        {"cue","store"},{"sequence","store"},{"fade","store"},{"delay","store"},
        {"executor","assign"},{"select","assign"},{"pause","go"},{"off","go"},
        {"group","groups"},{"preset","presets"},{"save","backup"},{"load","backup"}
    }};
    for(const auto& [alias,id]:aliases)if(q==alias){open(state,topic_index(id));return;}
    for(std::size_t i=0;i<topics.size();++i)if(q==topics[i].id||q==folded(topics[i].title)){open(state,i);return;}
    state.query=clean_query(query);state.caret=state.query.size();state.search_open=true;
    const auto results=local_help_search(state.query);
    if(!results.empty())open(state,results.front());
    else state.notice="No matching local topic";
}
std::size_t HelpWindowLayout::tree_rows()const{return tree.empty()?0:static_cast<std::size_t>(tree.h/std::max(1,row_height));}
std::size_t HelpWindowLayout::article_rows()const{return article.empty()?0:static_cast<std::size_t>(article.h/std::max(1,row_height));}
Rect HelpWindowLayout::tree_row(std::size_t i)const{
    return i<tree_rows()?Rect{tree.x,tree.y+static_cast<int>(i)*row_height,tree.w,row_height}:Rect{};
}
Rect HelpWindowLayout::article_row(std::size_t i)const{
    return i<article_rows()?Rect{article.x,article.y+static_cast<int>(i)*row_height,article.w,row_height}:Rect{};
}
HelpWindowLayout help_window_layout(Rect frame,const HelpWindowState& state){
    HelpWindowLayout l;l.frame=frame;if(frame.w<=0||frame.h<=0)return l;
    const int th=std::min(frame.h,std::clamp(frame.w*27/600,18,50));
    l.font=std::clamp(th/3+2,9,16);l.row_height=l.font+5;
    const int button_w=std::min(std::max(1,frame.w/8),std::max(1,th*4/3));
    l.title={frame.x,frame.y,std::max(0,frame.w-6*button_w),th};
    l.options=inset({l.title.x,l.title.y,std::min(l.title.w,th),th},1);
    for(std::size_t i=0;i<6;++i)l.toolbar[i]=inset({frame.x+l.title.w+static_cast<int>(i)*button_w,frame.y,button_w,th},1);
    int top=frame.y+th+2;const int bottom=frame.y+frame.h-2;
    if(state.search_open){
        const int sw=std::min(frame.w/4,th);
        l.search={frame.x+2,top,std::max(0,frame.w-sw-5),std::min(th,std::max(0,bottom-top))};
        l.search_close={frame.x+frame.w-sw-2,top,sw,l.search.h};top+=l.search.h+2;
    }
    const int tree_width=frame.w*24/100,scroll_w=std::min(std::max(1,tree_width/5),std::max(12,th/2));
    const int body_h=std::max(0,bottom-top);
    l.tree={frame.x+2,top,std::max(0,tree_width-scroll_w-3),body_h};
    l.article={frame.x+tree_width+2,top,std::max(0,frame.w-tree_width-scroll_w-5),body_h};
    const int key_h=std::min(th,body_h/2);
    l.tree_up={frame.x+tree_width-scroll_w,top,scroll_w,key_h};
    l.tree_down={frame.x+tree_width-scroll_w,bottom-key_h,scroll_w,key_h};
    l.article_up={frame.x+frame.w-scroll_w-2,top,scroll_w,key_h};
    l.article_down={frame.x+frame.w-scroll_w-2,bottom-key_h,scroll_w,key_h};
    return l;
}
void render_help_window(Surface& target,const Theme& t,Rect frame,const HelpWindowState& state){
    if(frame.empty()||frame.w>8192||frame.h>8192)return;
    const auto l=help_window_layout({0,0,frame.w,frame.h},state);
    Surface s(frame.w,frame.h);s.clear(t.background);
    s.frame_rect(0,0,frame.w,frame.h,t.accent_dim);
    s.rounded_rect(l.title.x,l.title.y,l.title.w,l.title.h,2,t.title_blue);
    s.rounded_frame(l.title.x,l.title.y,l.title.w,l.title.h,2,t.frame,1);
    if(!l.options.empty()){
        const float cx=static_cast<float>(l.options.x)+static_cast<float>(l.options.w)*.5f,
                    cy=static_cast<float>(l.options.y)+static_cast<float>(l.options.h)*.5f,
                    radius=.42f*static_cast<float>(std::min(l.options.w,l.options.h));
        for(int i=10;i>=1;--i)s.disc(cx,cy,radius*static_cast<float>(i)/10.f,blend(0x664900,t.trackball,255-i*20));
        s.disc(cx-radius*.24f,cy-radius*.28f,radius*.20f,0xFFEB72);
    }
    label(s,{l.options.x+l.options.w,l.title.y,std::max(0,l.title.w-l.options.w),l.title.h},"Help",l.font+2,t.title_blue_text,true);
    const auto current=help_window_current_topic(state);
    key(s,t,l.toolbar[0],"",l.font,true,state.search_open);
    if(!l.toolbar[0].empty()){
        const Rect r=l.toolbar[0];
        const float cx=static_cast<float>(r.x)+static_cast<float>(r.w)*.43f,
                    cy=static_cast<float>(r.y)+static_cast<float>(r.h)*.43f,
                    radius=static_cast<float>(std::min(r.w,r.h))*.20f;
        s.ring(cx,cy,radius,std::max(1.0f,radius*.28f),t.accent);
        s.thick_line(cx+radius*.67f,cy+radius*.67f,cx+radius*1.65f,cy+radius*1.65f,std::max(1.f,radius*.35f),t.accent);
    }
    key(s,t,l.toolbar[1],"English",l.font,true);
    key(s,t,l.toolbar[2],"^",l.font,current>0);
    key(s,t,l.toolbar[3],"v",l.font,current+1<local_help_topics().size());
    key(s,t,l.toolbar[4],"<",l.font,!state.history.empty()&&state.history_position>0);
    key(s,t,l.toolbar[5],">",l.font,!state.history.empty()&&state.history_position+1<state.history.size());
    if(state.search_open){
        s.fill_rect(l.search.x,l.search.y,l.search.w,l.search.h,t.well);
        s.frame_rect(l.search.x,l.search.y,l.search.w,l.search.h,state.search_focus?t.accent:t.accent_dim);
        const std::string prefix="Search: ";
        label(s,l.search,prefix+state.query,l.font,t.text);
        if(state.search_focus&&!l.search.empty()){
            const auto caret=std::min(state.caret,state.query.size());
            const int pos=std::min(l.search.x+l.search.w-2,l.search.x+2+stroke_text_width(prefix+state.query.substr(0,caret),l.font));
            s.fill_rect(pos,l.search.y+3,1,std::max(1,l.search.h-6),t.accent);
        }
        key(s,t,l.search_close,"X",l.font);
    }
    const auto matches=local_help_search(state.search_open?state.query:std::string{});
    const auto first=std::min(state.tree_scroll,scroll_limit(matches.size(),l.tree_rows()));
    s.frame_rect(l.tree.x,l.tree.y,l.tree.w,l.tree.h,t.accent_dim);
    s.frame_rect(l.article.x,l.article.y,l.article.w,l.article.h,t.accent_dim);
    for(std::size_t i=0;i<l.tree_rows()&&first+i<matches.size();++i){
        const auto topic=matches[first+i];const auto row=l.tree_row(i);
        if(topic==current)s.fill_rect(row.x+1,row.y+1,std::max(0,row.w-2),std::max(0,row.h-2),t.gold_face);
        label(s,row,"- "+std::string(local_help_topics()[topic].title),l.font,topic==current?t.accent:0xC5AC3F);
    }
    if(matches.empty())label(s,l.tree_row(0),"No local matches",l.font,t.text_dim);
    const auto lines=article_lines(state,std::max(1,l.article.w-6),l.font);
    const auto start=std::min(state.body_scroll,scroll_limit(lines.size(),l.article_rows()));
    for(std::size_t i=0;i<l.article_rows()&&start+i<lines.size();++i){
        auto row=l.article_row(i);
        label(s,row,lines[start+i],l.font,start+i==0?t.accent:t.text_dim);
    }
    key(s,t,l.tree_up,"^",l.font,first>0);key(s,t,l.tree_down,"v",l.font,first<scroll_limit(matches.size(),l.tree_rows()));
    key(s,t,l.article_up,"^",l.font,start>0);key(s,t,l.article_down,"v",l.font,start<scroll_limit(lines.size(),l.article_rows()));
    if(!state.notice.empty()){
        Rect r=l.article_row(l.article_rows()?l.article_rows()-1:0);
        if(!r.empty()){s.fill_rect(r.x,r.y,r.w,r.h,t.panel_dark);label(s,r,state.notice,l.font,t.accent);}
    }
    for(int y=2;y<10&&y<frame.h;y+=3)for(int x=2;x<=y&&x<frame.w;x+=3)s.put(frame.w-x-1,frame.h+y-11,t.accent_dim);
    for(int y=0;y<frame.h;++y)for(int x=0;x<frame.w;++x)target.put(frame.x+x,frame.y+y,s.at(x,y));
}
HelpWindowAction help_window_click(HelpWindowState& state,Rect frame,int x,int y,int button){
    if(!frame.contains(x,y))return {};
    const auto l=help_window_layout(frame,state);
    if(button==1){
        if(l.toolbar[0].contains(x,y)){
            state.search_open=true;state.search_focus=true;state.caret=state.query.size();state.select_all=false;
            return {true,true,"Search the local help"};
        }
        if(l.toolbar[1].contains(x,y)){state.notice="Local reference is English";return {true,true,state.notice};}
        if(l.toolbar[2].contains(x,y)||l.toolbar[3].contains(x,y)){
            const auto current=help_window_current_topic(state);
            if(l.toolbar[2].contains(x,y)&&current>0)open(state,current-1);
            if(l.toolbar[3].contains(x,y)&&current+1<local_help_topics().size())open(state,current+1);
            state.search_focus=false;return {true,true,{}};
        }
        if(l.toolbar[4].contains(x,y)||l.toolbar[5].contains(x,y)){
            initialize_history(state);
            if(l.toolbar[4].contains(x,y)&&state.history_position>0)--state.history_position;
            if(l.toolbar[5].contains(x,y)&&state.history_position+1<state.history.size())++state.history_position;
            open(state,state.history[state.history_position],false);
            state.search_focus=false;return {true,true,{}};
        }
        if(l.search_close.contains(x,y)){
            state.search_open=state.search_focus=state.select_all=false;state.query.clear();state.caret=0;reset_query_scroll(state);
            return {true,true,{}};
        }
        if(l.search.contains(x,y)){
            state.search_focus=true;state.select_all=false;
            const int px=x-l.search.x-2-stroke_text_width("Search: ",l.font);
            std::size_t caret=0;
            while(caret<state.query.size()){
                const auto next=next_character(state.query,caret);
                if(stroke_text_width(state.query.substr(0,next),l.font)>px)break;
                caret=next;
            }
            state.caret=caret;return {true,true,{}};
        }
    }
    if(l.title.contains(x,y))return {};
    const auto matches=local_help_search(state.search_open?state.query:std::string{});
    const auto tree_max=scroll_limit(matches.size(),l.tree_rows());
    const auto lines=article_lines(state,std::max(1,l.article.w-6),l.font);
    const auto article_max=scroll_limit(lines.size(),l.article_rows());
    const bool tree=l.tree.contains(x,y)||l.tree_up.contains(x,y)||l.tree_down.contains(x,y);
    const bool article=l.article.contains(x,y)||l.article_up.contains(x,y)||l.article_down.contains(x,y);
    if(tree||article){
        auto& scroll=tree?state.tree_scroll:state.body_scroll;const auto max=tree?tree_max:article_max;
        scroll=std::min(scroll,max);
        const bool up=button==4||(button==1&&(tree?l.tree_up.contains(x,y):l.article_up.contains(x,y)));
        const bool down=button==5||(button==1&&(tree?l.tree_down.contains(x,y):l.article_down.contains(x,y)));
        if(up||down){if(up&&scroll>0)--scroll;if(down&&scroll<max)++scroll;return {true,true,{}};}
        if(button==1&&tree&&l.tree.contains(x,y)){
            const auto row=static_cast<std::size_t>((y-l.tree.y)/std::max(1,l.row_height));
            if(row<l.tree_rows()&&scroll+row<matches.size()){open(state,matches[scroll+row]);state.search_focus=false;return {true,true,{}};}
        }
        if(button==1)state.search_focus=false;
    }
    return {true,true,{}}; // display-only, never execute a command shown in a topic
}
HelpWindowAction help_window_edit_key(HelpWindowState& state,InfoEditKey key_code,std::string_view text){
    if(!state.search_focus)return {};
    state.caret=std::min(state.caret,state.query.size());
    const auto erase_selection=[&]{
        if(state.select_all){state.query.clear();state.caret=0;state.select_all=false;return true;}return false;
    };
    switch(key_code){
    case InfoEditKey::Insert:{
        auto insert=clean_query(text);
        const auto prior=state.select_all?0u:state.query.size();
        if(text.size()>128||prior>128||insert.size()>128-prior){
            state.notice="Search text is limited to 128 bytes";return {true,false,state.notice};
        }
        erase_selection();
        state.query.insert(state.caret,insert);state.caret+=insert.size();reset_query_scroll(state);return {true,true,{}};
    }
    case InfoEditKey::Backspace:
        if(!erase_selection()&&state.caret){const auto previous=previous_character(state.query,state.caret);state.query.erase(previous,state.caret-previous);state.caret=previous;}
        reset_query_scroll(state);return {true,true,{}};
    case InfoEditKey::Delete:
        if(!erase_selection()&&state.caret<state.query.size())state.query.erase(state.caret,next_character(state.query,state.caret)-state.caret);
        reset_query_scroll(state);return {true,true,{}};
    case InfoEditKey::Left:state.select_all=false;state.caret=previous_character(state.query,state.caret);return {true,true,{}};
    case InfoEditKey::Right:state.select_all=false;state.caret=next_character(state.query,state.caret);return {true,true,{}};
    case InfoEditKey::Home:state.select_all=false;state.caret=0;return {true,true,{}};
    case InfoEditKey::End:state.select_all=false;state.caret=state.query.size();return {true,true,{}};
    case InfoEditKey::SelectAll:state.select_all=true;return {true,true,{}};
    case InfoEditKey::Enter:{
        const auto matches=local_help_search(state.query);
        if(matches.empty()){state.notice="No matching local topic";return {true,false,state.notice};}
        open(state,matches.front());state.search_focus=false;state.select_all=false;return {true,true,{}};
    }
    case InfoEditKey::Escape:
        state.search_open=state.search_focus=state.select_all=false;state.query.clear();state.caret=0;reset_query_scroll(state);return {true,true,{}};
    default:return {true,true,{}};
    }
}
void help_window_cancel_transient(HelpWindowState& state){
    state.query.clear();state.notice.clear();state.caret=state.tree_scroll=state.body_scroll=state.history_position=0;
    state.search_open=state.search_focus=state.select_all=false;state.history.clear();
}
} // namespace gma2port

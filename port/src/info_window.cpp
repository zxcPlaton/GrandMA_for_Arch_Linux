#include "gma2port/info_window.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <istream>
#include <locale>
#include <ostream>
#include <sstream>
#include <utility>
#include <vector>

namespace gma2port {
namespace {
using K=InfoObjectKind;
constexpr std::array<std::pair<K,const char*>,25> kKinds{{
    {K::Fixture,"fixture"},{K::Channel,"channel"},{K::Group,"group"},
    {K::Preset,"preset"},{K::Sequence,"sequence"},{K::Cue,"cue"},
    {K::Macro,"macro"},{K::Effect,"effect"},{K::Timer,"timer"},
    {K::Executor,"executor"},{K::View,"view"},{K::ExecutorPage,"executor-page"},
    {K::ChannelPage,"channel-page"},{K::Camera,"camera"},{K::Filter,"filter"},
    {K::Form,"form"},{K::Image,"image"},{K::Layout,"layout"},{K::Mask,"mask"},
    {K::Matricks,"matricks"},{K::Timecode,"timecode"},{K::TimecodeSlot,"timecode-slot"},
    {K::Universe,"universe"},{K::World,"world"},{K::Plugin,"plugin"}
}};
constexpr std::array<InfoLink,5> kLinks{InfoLink::Selected,InfoLink::LastGo,
    InfoLink::CurrentCue,InfoLink::NextCue,InfoLink::NotLinked};

struct Rune{std::uint32_t code=0;std::size_t length=0;bool valid=false;};
Rune decode(std::string_view s,std::size_t at){
    if(at>=s.size())return {};
    const auto b=[&](std::size_t n){return static_cast<unsigned char>(s[n]);};
    const auto c=b(at);
    if(c<0x80)return {c,1,true};
    unsigned n=0;std::uint32_t cp=0,min=0;
    if(c>=0xC2&&c<=0xDF){n=2;cp=c&0x1F;min=0x80;}
    else if(c>=0xE0&&c<=0xEF){n=3;cp=c&0x0F;min=0x800;}
    else if(c>=0xF0&&c<=0xF4){n=4;cp=c&7;min=0x10000;}
    else return {0xFFFD,1,false};
    if(n>s.size()-at)return {0xFFFD,1,false};
    for(unsigned i=1;i<n;++i){
        unsigned x=b(at+i);if((x&0xC0)!=0x80)return {0xFFFD,1,false};
        cp=(cp<<6)|(x&0x3F);
    }
    if(cp<min||cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF))return {0xFFFD,1,false};
    return {cp,n,true};
}
bool forbidden(std::uint32_t cp){
    return (cp<32&&cp!='\n'&&cp!='\t')||(cp>=0x7F&&cp<=0x9F);
}
std::size_t boundary(std::string_view s,std::size_t at){
    at=std::min(at,s.size());
    while(at>0&&at<s.size()&&(static_cast<unsigned char>(s[at])&0xC0)==0x80)--at;
    return at;
}
std::size_t previous(std::string_view s,std::size_t at){
    at=boundary(s,at);return at?boundary(s,at-1):0;
}
std::size_t following(std::string_view s,std::size_t at){
    at=boundary(s,at);if(at>=s.size())return s.size();
    return std::min(s.size(),at+std::max<std::size_t>(1,decode(s,at).length));
}
bool parse_int(std::string_view s,int& n){
    if(s.empty())return false;
    auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    return r.ec==std::errc{}&&r.ptr==s.data()+s.size();
}
int hex_value(char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}

struct TextLine{std::size_t begin=0,end=0,columns=0;};
struct TextTable{std::vector<TextLine> lines;std::size_t max_columns=0;};
std::size_t rune_width(std::uint32_t cp,std::size_t col){
    return cp=='\t'?4-col%4:1;
}
TextTable text_table(std::string_view text){
    TextTable t;
    std::size_t start=0,col=0;
    for(std::size_t pos=0;pos<text.size();){
        auto r=decode(text,pos);const auto n=std::max<std::size_t>(1,r.length);
        if(r.code=='\n'){
            t.lines.push_back({start,pos,col});t.max_columns=std::max(t.max_columns,col);
            start=pos+n;col=0;
        }else col+=rune_width(r.code,col);
        pos+=n;
    }
    t.lines.push_back({start,text.size(),col});
    t.max_columns=std::max(t.max_columns,col);
    return t;
}
struct Position{std::size_t row=0,col=0;};
Position position_of(std::string_view text,const TextTable& table,std::size_t caret){
    caret=boundary(text,caret);
    std::size_t row=0;
    while(row+1<table.lines.size()&&caret>table.lines[row].end)++row;
    const auto& line=table.lines[row];
    std::size_t col=0;
    for(std::size_t pos=line.begin;pos<caret&&pos<line.end;){
        auto r=decode(text,pos);col+=rune_width(r.code,col);
        pos+=std::max<std::size_t>(1,r.length);
    }
    return {row,col};
}
std::size_t offset_at(std::string_view text,const TextTable& table,std::size_t row,std::size_t col){
    row=std::min(row,table.lines.size()-1);
    const auto& line=table.lines[row];
    std::size_t left=0;
    for(std::size_t pos=line.begin;pos<line.end;){
        auto r=decode(text,pos);const auto len=std::max<std::size_t>(1,r.length);
        const auto cells=rune_width(r.code,left);
        if(col<=left)return pos;
        if(col<left+cells)return col-left<(cells+1)/2?pos:pos+len;
        left+=cells;pos+=len;
    }
    return line.end;
}
std::size_t max_scroll(std::size_t content,std::size_t visible){
    return content>visible?content-visible:0;
}
std::size_t adjust(std::size_t value,int delta,std::size_t hi){
    value=std::min(value,hi);
    if(delta>=0)return value+std::min(static_cast<std::size_t>(delta),hi-value);
    auto n=static_cast<std::size_t>(-static_cast<long long>(delta));return n>value?0:value-n;
}
void clamp_scroll(InfoWindowState& state,const InfoWindowLayout& l,const TextTable& t){
    state.scroll_row=std::min(state.scroll_row,max_scroll(t.lines.size(),std::max<std::size_t>(1,l.visible_rows)));
    // Include a caret column at the end of the longest line.
    state.scroll_column=std::min(state.scroll_column,max_scroll(t.max_columns+1,std::max<std::size_t>(1,l.visible_columns)));
}
void reveal_caret(InfoWindowState& state,const InfoWindowLayout& l,std::string_view text){
    const auto table=text_table(text);
    const auto p=position_of(text,table,state.caret);
    const auto rows=std::max<std::size_t>(1,l.visible_rows),cols=std::max<std::size_t>(1,l.visible_columns);
    if(p.row<state.scroll_row)state.scroll_row=p.row;
    else if(p.row>=state.scroll_row+rows)state.scroll_row=p.row-rows+1;
    if(p.col<state.scroll_column)state.scroll_column=p.col;
    else if(p.col>=state.scroll_column+cols)state.scroll_column=p.col-cols+1;
    clamp_scroll(state,l,table);
}
std::pair<std::size_t,std::size_t> selection(const InfoWindowState& st,std::string_view text){
    auto a=boundary(text,st.caret),b=boundary(text,st.selection_anchor.value_or(a));
    return {std::min(a,b),std::max(a,b)};
}
double clamped(double f){return std::isfinite(f)?std::clamp(f,0.,1.):0.;}
std::optional<InfoObjectKey> key_if(InfoObjectKey k){return k.valid()?std::optional{k}:std::nullopt;}

} // namespace

bool InfoObjectKey::valid()const{
    if(!std::any_of(kKinds.begin(),kKinds.end(),[&](auto v){return v.first==kind;}))return false;
    if(kind==K::Preset)return primary>=0&&secondary>0;
    if(kind==K::Cue||kind==K::Executor||kind==K::View)return primary>0&&secondary>0;
    return primary>0&&secondary==0;
}
const char* info_object_kind_name(InfoObjectKind kind){
    for(auto [k,name]:kKinds)if(k==kind)return name;
    return "";
}
std::optional<InfoObjectKind> info_object_kind_from_name(std::string_view name){
    for(auto [k,label]:kKinds)if(name==label)return k;
    return {};
}
bool normalize_info_note(std::string_view text,std::string& normalized,std::string& error){
    error.clear();
    if(text.size()>2*kMaxInfoNoteBytes){error="Info note too long";return false;}
    std::string result;result.reserve(std::min(text.size(),kMaxInfoNoteBytes));
    for(std::size_t pos=0;pos<text.size();){
        if(text[pos]=='\r'){
            if(pos+1>=text.size()||text[pos+1]!='\n'){error="Info note contains lone carriage return";return false;}
            result.push_back('\n');pos+=2;
        }else{
            auto r=decode(text,pos);
            if(!r.valid){error="Info note is not valid UTF-8";return false;}
            if(forbidden(r.code)){error="Info note contains a forbidden control character";return false;}
            result.append(text.substr(pos,r.length));pos+=r.length;
        }
        if(result.size()>kMaxInfoNoteBytes){error="Info note too long";return false;}
    }
    normalized=std::move(result);return true;
}
const std::string* InfoNoteStore::find(const InfoObjectKey& key)const{
    auto i=notes_.find(key);return i==notes_.end()?nullptr:&i->second;
}
std::string_view InfoNoteStore::text(const InfoObjectKey& key)const{
    const auto* p=find(key);return p?std::string_view(*p):std::string_view{};
}
bool InfoNoteStore::erase(const InfoObjectKey& key){
    auto i=notes_.find(key);if(i==notes_.end())return false;
    bytes_-=i->second.size();notes_.erase(i);return true;
}
std::size_t InfoNoteStore::erase_primary(InfoObjectKind kind,int primary){
    std::size_t n=0;
    for(auto i=notes_.begin();i!=notes_.end();){
        if(i->first.kind==kind&&i->first.primary==primary){
            bytes_-=i->second.size();i=notes_.erase(i);++n;
        }else ++i;
    }
    return n;
}
bool InfoNoteStore::set(const InfoObjectKey& key,std::string_view note,std::string& error){
    error.clear();
    if(!key.valid()){error="Invalid Info object address";return false;}
    std::string normalized;
    if(!normalize_info_note(note,normalized,error))return false;
    if(normalized.empty()){erase(key);return true;}
    const auto* old=find(key);
    const std::size_t before=old?old->size():0;
    if(!old&&notes_.size()>=kMaxInfoNotes){error="Too many Info notes";return false;}
    if(bytes_-before+normalized.size()>kMaxInfoTotalBytes){error="Info total size exceeds limit";return false;}
    const auto after=normalized.size();notes_.insert_or_assign(key,std::move(normalized));
    bytes_=bytes_-before+after;return true;
}
bool InfoNoteStore::copy_note(const InfoObjectKey& from,const InfoObjectKey& to,bool replace,std::string& error){
    error.clear();
    if(!from.valid()||!to.valid()||from.kind!=to.kind){error="Invalid typed Info copy";return false;}
    if(from==to)return true;
    if(!replace&&contains(to)){error="Target Info already exists";return false;}
    if(const auto* note=find(from))return set(to,*note,error);
    // Replacing an unannotated source must not retain an unrelated target note.
    if(replace)erase(to);
    return true;
}
bool InfoNoteStore::move_note(const InfoObjectKey& from,const InfoObjectKey& to,bool replace,std::string& error){
    error.clear();
    if(!from.valid()||!to.valid()||from.kind!=to.kind){error="Invalid typed Info move";return false;}
    if(from==to)return true;
    if(!replace&&contains(to)){error="Target Info already exists";return false;}
    auto node=notes_.extract(from);
    if(replace)erase(to);
    if(!node.empty()){node.key()=to;notes_.insert(std::move(node));}
    return true;
}
bool write_info_notes(std::ostream& out,const InfoNoteStore& store,std::string& error){
    error.clear();
    constexpr char digits[]="0123456789abcdef";
    for(const auto& [key,body]:store.notes()){
        if(!key.valid()||body.empty()){error="Invalid Info data";return false;}
        out<<"info-note "<<info_object_kind_name(key.kind)<<' '<<std::to_string(key.primary)
           <<' '<<std::to_string(key.secondary)<<' ';
        for(unsigned char c:body)out<<digits[c>>4]<<digits[c&15];
        out<<'\n';
        if(!out){error="Could not write Info notes";return false;}
    }
    return true;
}
bool read_info_note_record(std::string_view line,InfoNoteStore& store,std::string& error){
    error.clear();
    if(line.size()>2*kMaxInfoNoteBytes+100){error="Info record too large";return false;}
    std::istringstream in{std::string(line)};in.imbue(std::locale::classic());
    std::string tag,kind,primary,secondary,hex,extra;
    if(!(in>>tag>>kind>>primary>>secondary>>hex)||tag!="info-note"||(in>>extra)){
        error="Malformed Info record";return false;
    }
    auto type=info_object_kind_from_name(kind);
    InfoObjectKey key{type.value_or(K::Invalid)};
    if(!type||!parse_int(primary,key.primary)||!parse_int(secondary,key.secondary)||!key.valid()){
        error="Invalid Info identity";return false;
    }
    if(store.contains(key)){error="Duplicate Info note";return false;}
    if(hex.empty()||hex.size()%2||hex.size()>2*kMaxInfoNoteBytes){error="Invalid Info hex length";return false;}
    std::string body;body.reserve(hex.size()/2);
    for(std::size_t i=0;i<hex.size();i+=2){
        int a=hex_value(hex[i]),b=hex_value(hex[i+1]);
        if(a<0||b<0){error="Invalid Info hex";return false;}
        body.push_back(static_cast<char>((a<<4)|b));
    }
    return store.set(key,body,error);
}
const char* info_link_label(InfoLink link){
    switch(link){
    case InfoLink::Selected:return "Link Selected";
    case InfoLink::LastGo:return "Link Last Go";
    case InfoLink::CurrentCue:return "Link Current Cue";
    case InfoLink::NextCue:return "Link Next Cue";
    case InfoLink::NotLinked:return "Not Linked";
    }
    return "";
}
std::optional<InfoObjectKey> resolve_info_target(const InfoWindowState& state,const InfoContext& c){
    switch(state.link){
    case InfoLink::Selected:return key_if({K::Sequence,c.selected_sequence,0});
    case InfoLink::CurrentCue:return key_if({K::Cue,c.selected_sequence,c.current_cue});
    case InfoLink::NextCue:return key_if({K::Cue,c.selected_sequence,c.next_cue});
    case InfoLink::LastGo:
        if(c.last_go_object&&(c.last_go_object->kind==K::Sequence||c.last_go_object->kind==K::Cue))
            return key_if(*c.last_go_object);
        return {};
    case InfoLink::NotLinked:return state.manual_target?key_if(*state.manual_target):std::nullopt;
    }
    return {};
}
void info_blur_editor(InfoWindowState& s){
    s.editor_focused=false;s.editing_target.reset();s.selection_anchor.reset();
}
void info_sync_target(InfoWindowState& s,std::optional<InfoObjectKey> actual){
    if(actual&&!actual->valid())actual.reset();
    if(s.observed_target!=actual){
        s.observed_target=actual;info_blur_editor(s);s.caret=s.scroll_row=s.scroll_column=0;
    }
    if(s.editing_target&&s.editing_target!=actual)info_blur_editor(s);
}
void info_set_link(InfoWindowState& s,InfoLink link){
    if(link==InfoLink::NotLinked&&s.link!=InfoLink::NotLinked)s.manual_target=s.observed_target;
    s.link=link;s.pick_armed=false;s.link_menu_open=false;
    info_blur_editor(s);s.observed_target.reset();s.caret=s.scroll_row=s.scroll_column=0;
}
void info_arm_pick(InfoWindowState& s){
    if(s.link!=InfoLink::NotLinked||s.observed_target)s.manual_target=s.observed_target;
    s.link=InfoLink::NotLinked;s.pick_armed=true;s.link_menu_open=false;info_blur_editor(s);
}
void info_cancel_pick(InfoWindowState& s){s.pick_armed=false;info_blur_editor(s);}
bool info_accept_pick(InfoWindowState& s,const InfoObjectKey& key){
    if(!s.pick_armed||!key.valid())return false;
    s.manual_target=key;s.link=InfoLink::NotLinked;s.pick_armed=false;s.link_menu_open=false;
    info_sync_target(s,key);info_blur_editor(s);s.caret=s.scroll_row=s.scroll_column=0;
    return true;
}

InfoWindowLayout info_window_layout(Rect frame){
    InfoWindowLayout l;l.frame=frame;
    if(frame.w<70||frame.h<45)return l;
    // Observed 600x200 panel: title 32 high, then a 2px gap. Width-based
    // chrome sizing matches that reference while leaving space in short panes.
    int th=std::clamp(frame.w*32/600,16,std::max(16,std::min(32,frame.h/3)));
    int x0=frame.x,y0=frame.y,divider=std::max(1,frame.w/300);
    int info_x=x0+frame.w*408/600,link_x=x0+frame.w*504/600;
    l.title={x0,y0,std::max(0,info_x-x0-divider),th};
    l.info={info_x,y0,std::max(0,link_x-info_x-divider),th};
    l.link={link_x,y0,frame.x+frame.w-link_x,th};
    int ball=std::max(5,std::min(24,th-6));
    l.options_ball={x0+2,y0+(th-ball)/2,ball,ball};
    l.body={x0,y0+th+divider,frame.w,frame.h-th-divider};
    int bar=std::clamp(frame.w*7/600,5,10);
    int bx=l.body.x,by=l.body.y,bw=l.body.w,bh=l.body.h;
    int pad=bar;
    l.text={bx+3,by+3,std::max(0,bw-bar-2*pad-3),std::max(0,bh-bar-2*pad-3)};
    l.vscroll={bx+bw-bar-pad,by+pad,bar,std::max(0,bh-bar-3*pad-4)};
    l.hscroll={bx+pad,by+bh-bar-pad-2,std::max(0,bw-bar-3*pad+1),bar};
    const int grip=bar*3-1;
    l.resize_grip={bx+bw-grip,by+bh-grip,grip,grip};
    l.font_height=std::clamp(th/3,8,13);
    l.char_width=std::max(5,int(std::lround(l.font_height*.68)));
    l.line_height=l.font_height+2;
    l.visible_columns=l.text.w>0?static_cast<std::size_t>(l.text.w/l.char_width):0;
    l.visible_rows=l.text.h>0?static_cast<std::size_t>(l.text.h/l.line_height):0;
    // Standard selectable drop-down approximation for the official swipe
    // Link Mode button. The five choices are functional, not fake indicators.
    int mw=std::min(bw-4,std::max(l.link.w,th*6)),rh=std::min(th,std::max(1,(bh-4)/5));
    int left=bx+bw-mw-2,top=by+2;
    for(std::size_t i=0;i<kLinks.size();++i)l.link_choices[i]={left,top+int(i)*rh,mw,rh};
    return l;
}
InfoWindowHit info_window_hit(const InfoWindowLayout& l,const InfoWindowState& s,
                              std::string_view note,int x,int y){
    if(!l.frame.contains(x,y))return {};
    if(s.link_menu_open)for(std::size_t i=0;i<l.link_choices.size();++i)
        if(l.link_choices[i].contains(x,y))return {InfoHitKind::LinkChoice,int(i)};
    if(l.resize_grip.contains(x,y))return {InfoHitKind::Resize};
    if(l.options_ball.contains(x,y))return {InfoHitKind::Options};
    if(l.info.contains(x,y))return {InfoHitKind::Pick};
    if(l.link.contains(x,y))return {InfoHitKind::Link};
    if(l.title.contains(x,y))return {InfoHitKind::Title};
    if(l.vscroll.contains(x,y))return {InfoHitKind::VerticalScroll,-1,0,
        clamped(double(y-l.vscroll.y)/std::max(1,l.vscroll.h-1))};
    if(l.hscroll.contains(x,y))return {InfoHitKind::HorizontalScroll,-1,0,
        clamped(double(x-l.hscroll.x)/std::max(1,l.hscroll.w-1))};
    if(l.text.contains(x,y)){
        const auto t=text_table(note);
        auto copy=s;clamp_scroll(copy,l,t);
        auto row=copy.scroll_row+std::size_t(std::max(0,(y-l.text.y)/std::max(1,l.line_height)));
        auto col=copy.scroll_column+std::size_t(std::max(0,(x-l.text.x+l.char_width/2)/std::max(1,l.char_width)));
        return {InfoHitKind::Text,-1,offset_at(note,t,row,col)};
    }
    return {};
}
void info_scroll(InfoWindowState& s,const InfoWindowLayout& l,std::string_view note,int rows,int columns){
    auto t=text_table(note);
    s.scroll_row=adjust(s.scroll_row,rows,max_scroll(t.lines.size(),std::max<std::size_t>(1,l.visible_rows)));
    s.scroll_column=adjust(s.scroll_column,columns,max_scroll(t.max_columns+1,std::max<std::size_t>(1,l.visible_columns)));
}
void info_scroll_to(InfoWindowState& s,const InfoWindowLayout& l,std::string_view note,InfoHitKind kind,double f){
    auto t=text_table(note);f=clamped(f);
    if(kind==InfoHitKind::VerticalScroll)
        s.scroll_row=static_cast<std::size_t>(std::llround(f*max_scroll(t.lines.size(),std::max<std::size_t>(1,l.visible_rows))));
    else if(kind==InfoHitKind::HorizontalScroll)
        s.scroll_column=static_cast<std::size_t>(std::llround(f*max_scroll(t.max_columns+1,std::max<std::size_t>(1,l.visible_columns))));
}
bool info_focus_editor(InfoWindowState& s,const InfoNoteStore& notes,const InfoPresentation& target,
                       const InfoWindowLayout& l,std::size_t caret){
    if(!target.writable()||s.pick_armed){info_blur_editor(s);return false;}
    info_sync_target(s,target.key);
    auto text=notes.text(*target.key);
    s.editor_focused=true;s.editing_target=target.key;s.link_menu_open=false;
    s.selection_anchor.reset();s.caret=boundary(text,caret);reveal_caret(s,l,text);return true;
}
InfoEditResult info_edit_key(InfoWindowState& s,InfoNoteStore& notes,const InfoPresentation& target,
                             const InfoWindowLayout& l,InfoEditKey action,std::string_view text,bool extend){
    if(!s.editor_focused)return {};
    if(action==InfoEditKey::Escape){info_blur_editor(s);return {true,false,true,{}};}
    if(!target.writable()||s.pick_armed||s.editing_target!=target.key){
        info_blur_editor(s);return {true,false,false,"Info target no longer editable"};
    }
    const auto key=*target.key;const std::string old(notes.text(key));
    s.caret=boundary(old,s.caret);
    auto [first,last]=selection(s,old);
    const bool selected=first!=last;
    const bool mutation=action==InfoEditKey::Insert||action==InfoEditKey::Enter||
                        action==InfoEditKey::Backspace||action==InfoEditKey::Delete;
    if(mutation){
        std::string inserted,error;
        if(action==InfoEditKey::Insert&&text.empty())return {true,false,true,{}};
        if(action==InfoEditKey::Insert&&!normalize_info_note(text,inserted,error))
            return {true,false,false,error};
        if(action==InfoEditKey::Enter)inserted="\n";
        if(!selected){
            first=last=s.caret;
            if(action==InfoEditKey::Backspace)first=previous(old,first);
            if(action==InfoEditKey::Delete)last=following(old,last);
        }
        std::string next=old;next.replace(first,last-first,inserted);
        if(next!=old&&!notes.set(key,next,error))return {true,false,false,error};
        s.caret=first+inserted.size();s.selection_anchor.reset();reveal_caret(s,l,next);
        return {true,next!=old,true,next!=old?"Info updated":""};
    }
    if(action==InfoEditKey::SelectAll){
        s.selection_anchor=0;s.caret=old.size();reveal_caret(s,l,old);return {true,false,true,{}};
    }
    const auto t=text_table(old);const auto p=position_of(old,t,s.caret);std::size_t next=s.caret;
    switch(action){
    case InfoEditKey::Left:next=selected&&!extend?first:previous(old,s.caret);break;
    case InfoEditKey::Right:next=selected&&!extend?last:following(old,s.caret);break;
    case InfoEditKey::Home:next=t.lines[p.row].begin;break;
    case InfoEditKey::End:next=t.lines[p.row].end;break;
    case InfoEditKey::Up:next=offset_at(old,t,p.row?p.row-1:0,p.col);break;
    case InfoEditKey::Down:next=offset_at(old,t,std::min(t.lines.size()-1,p.row+1),p.col);break;
    case InfoEditKey::PageUp:next=offset_at(old,t,p.row>l.visible_rows?p.row-l.visible_rows:0,p.col);break;
    case InfoEditKey::PageDown:next=offset_at(old,t,std::min(t.lines.size()-1,p.row+std::max<std::size_t>(1,l.visible_rows)),p.col);break;
    default:break;
    }
    if(extend){if(!s.selection_anchor)s.selection_anchor=s.caret;}
    else s.selection_anchor.reset();
    s.caret=next;reveal_caret(s,l,old);return {true,false,true,{}};
}

namespace {
// The Info editor is fixed-column, as shown by the original's horizontal
// scrollbar. Unicode text is preserved by the store and editor. Reuse the
// existing stroke font for ASCII, and add readable Cyrillic letter strokes
// locally (no font assets/vendor images). Other unimplemented glyphs draw one
// visible replacement box per code point, never one box per encoded byte.
void draw_rune(Surface& s,int x,int y,int cw,int height,std::uint32_t color,std::uint32_t cp){
    if(cw<2||height<3||cp==' '||cp=='\t')return;
    if(cp>=32&&cp<127){
        int fs=height;std::string ch(1,char(cp));
        while(fs>3&&stroke_text_width(ch,fs)>cw)--fs;
        stroke_text(s,x+std::max(0,(cw-stroke_text_width(ch,fs))/2),y+(height-fs)/2,ch,color,fs);
        return;
    }
    const bool lower=cp>=0x430&&cp<=0x44f;
    const auto upper=lower?cp-0x20:cp;
    char latin=0;
    switch(upper){
    case 0x410:latin=lower?'a':'A';break;
    case 0x412:latin=lower?'B':'B';break;
    case 0x415:latin=lower?'e':'E';break;
    case 0x417:latin='3';break;
    case 0x41a:latin=lower?'k':'K';break;
    case 0x41c:latin='M';break;
    case 0x41d:latin='H';break;
    case 0x41e:latin=lower?'o':'O';break;
    case 0x420:latin=lower?'p':'P';break;
    case 0x421:latin=lower?'c':'C';break;
    case 0x422:latin='T';break;
    case 0x423:latin=lower?'y':'Y';break;
    case 0x425:latin=lower?'x':'X';break;
    default:break;
    }
    if(latin){
        int hh=lower&&((latin>='A'&&latin<='Z')||latin=='3')?height*3/4:height;
        draw_rune(s,x,y+height-hh,cw,hh,color,static_cast<unsigned char>(latin));return;
    }
    if(upper==0x401||cp==0x451){
        const int hh=std::max(3,height-3);
        draw_rune(s,x,y+height-hh,cw,hh,color,upper==0x401?'E':'e');
        s.put(x+cw/3,y+1,color);s.put(x+2*cw/3,y+1,color);return;
    }
    // Normalized simple strokes for the remaining Cyrillic letters.
    // Lowercase retains distinct reduced height rather than modifying the
    // stored text or transliterating to a different character.
    int yy=y,hh=height;
    if(lower){hh=std::max(3,height*3/4);yy=y+height-hh;}
    const float left=float(x+1),top=float(yy+1),ww=std::max(1,cw-2),h=std::max(1,hh-2);
    const auto line=[&](float a,float b,float c,float d){
        s.thick_line(left+a*ww,top+b*h,left+c*ww,top+d*h,std::max(.75f,hh/10.f),color);
    };
    const auto path=[&](std::initializer_list<std::pair<float,float>> pts){
        if(pts.size()<2)return;
        auto it=pts.begin();auto prev=*it++;
        for(;it!=pts.end();++it){line(prev.first,prev.second,it->first,it->second);prev=*it;}
    };
    switch(upper){
    case 0x411: // Б
        path({{.9f,0},{.1f,0},{.1f,1},{.7f,1},{.9f,.85f},{.9f,.65f},{.7f,.5f},{.1f,.5f}});return;
    case 0x413: path({{.1f,1},{.1f,0},{.9f,0}});return; // Г
    case 0x414: // Д
        path({{.18f,.85f},{.34f,.05f},{.72f,.05f},{.85f,.85f}});
        path({{0,1},{0,.85f},{1,.85f},{1,1}});return;
    case 0x416: // Ж
        line(.5f,0,.5f,1);line(0,0,.5f,.5f);line(1,0,.5f,.5f);
        line(.5f,.5f,0,1);line(.5f,.5f,1,1);return;
    case 0x418: path({{.1f,0},{.1f,1},{.9f,0},{.9f,1}});return; // И
    case 0x419: // Й
        path({{.1f,.2f},{.1f,1},{.9f,.2f},{.9f,1}});
        path({{.3f,0},{.5f,.12f},{.7f,0}});return;
    case 0x41b: path({{.05f,1},{.5f,0},{.95f,1}});return; // Л
    case 0x41f: path({{.1f,1},{.1f,0},{.9f,0},{.9f,1}});return; // П
    case 0x424: // Ф
        line(.5f,0,.5f,1);
        path({{.5f,.22f},{.15f,.28f},{.03f,.5f},{.15f,.72f},{.5f,.78f},{.85f,.72f},{.97f,.5f},{.85f,.28f},{.5f,.22f}});return;
    case 0x426: path({{.08f,0},{.08f,.85f},{.83f,.85f},{.83f,0}});path({{.83f,.85f},{1,.85f},{1,1}});return; // Ц
    case 0x427: path({{.08f,0},{.08f,.35f},{.23f,.48f},{.9f,.48f}});line(.9f,0,.9f,1);return; // Ч
    case 0x428: case 0x429: // Ш Щ
        path({{.04f,0},{.04f,.86f},{.92f,.86f},{.92f,0}});line(.48f,0,.48f,.86f);
        if(upper==0x429)path({{.92f,.86f},{1,.86f},{1,1}});
        return;
    case 0x42a: // Ъ
        path({{.03f,0},{.28f,0},{.28f,1},{.75f,1},{.95f,.84f},{.95f,.68f},{.75f,.5f},{.28f,.5f}});return;
    case 0x42b: // Ы
        path({{.02f,0},{.02f,1},{.48f,1},{.65f,.85f},{.65f,.65f},{.48f,.5f},{.02f,.5f}});
        line(.95f,0,.95f,1);return;
    case 0x42c: // Ь
        path({{.1f,0},{.1f,1},{.7f,1},{.9f,.85f},{.9f,.65f},{.7f,.5f},{.1f,.5f}});return;
    case 0x42d: // Э
        path({{.12f,.1f},{.45f,0},{.8f,.14f},{.95f,.5f},{.8f,.86f},{.45f,1},{.12f,.9f}});
        line(.35f,.5f,.92f,.5f);return;
    case 0x42e: // Ю
        line(.04f,0,.04f,1);line(.04f,.5f,.35f,.5f);
        path({{.65f,0},{.9f,.13f},{.98f,.5f},{.9f,.87f},{.65f,1},{.4f,.87f},{.33f,.5f},{.4f,.13f},{.65f,0}});return;
    case 0x42f: // Я
        path({{.92f,1},{.92f,0},{.3f,0},{.1f,.14f},{.1f,.38f},{.3f,.5f},{.92f,.5f}});
        line(.45f,.5f,.06f,1);return;
    default:break;
    }
    // Clearly visible unsupported glyph; source UTF-8 is never lost.
    s.frame_rect(x+1,y+1,std::max(1,cw-2),std::max(1,height-2),color);
}
void mono_caption(Surface& s,Rect box,std::string_view text,int font,std::uint32_t color,bool center=true){
    if(box.empty())return;
    font=std::max(4,std::min(font,box.h));
    int cw=std::max(3,int(std::lround(font*.68)));
    const std::size_t fit=box.w>4?static_cast<std::size_t>((box.w-4)/cw):0;
    if(!fit)return;
    std::vector<std::uint32_t> glyphs;
    for(std::size_t i=0;i<text.size();){
        auto r=decode(text,i);i+=std::max<std::size_t>(1,r.length);
        if(r.code=='\n'||r.code=='\r')break;
        glyphs.push_back(r.code);
    }
    if(glyphs.size()>fit){
        glyphs.resize(fit);
        if(fit>=3)for(std::size_t i=fit-3;i<fit;++i)glyphs[i]='.';
    }
    int x=center?box.x+(box.w-int(glyphs.size())*cw)/2:box.x+2;
    const int y=box.y+(box.h-font)/2;
    for(auto g:glyphs){draw_rune(s,x,y,cw,font,color,g);x+=cw;}
}
void bar(Surface& s,Rect q,std::size_t total,std::size_t visible,std::size_t start,bool vertical){
    if(q.empty())return;
    s.rounded_rect(q.x,q.y,q.w,q.h,2,0x1B1B1B);
    s.rounded_frame(q.x,q.y,q.w,q.h,2,0x66501B,1);
    const int span=vertical?q.h:q.w;
    const int thumb=std::clamp(int(static_cast<long double>(span)*std::min(total,visible)/
                                   std::max<std::size_t>(1,total)),std::min(5,span),span);
    int offset=total>visible?int(static_cast<long double>(span-thumb)*
                                  std::min(start,total-visible)/(total-visible)):0;
    if(vertical)s.rounded_rect(q.x+2,q.y+offset,q.w-4,thumb,2,0x7C7054);
    else s.rounded_rect(q.x+offset,q.y+2,thumb,q.h-4,2,0x7C7054);
}
void button(Surface& s,Rect q,const Theme& t,bool lit){
    if(q.empty())return;
    s.rounded_rect(q.x,q.y,q.w,q.h,3,t.well);
    s.rounded_frame(q.x,q.y,q.w,q.h,3,lit?t.accent:0x2016A0,1);
}
} // namespace

void render_info_window(Surface& destination,const Theme& theme,const InfoWindowLayout& geometry,
                        const InfoWindowState& state,const InfoPresentation& target,
                        const InfoNoteStore& notes){
    if(!geometry.valid())return;
    // Anti-aliased strokes/rims may cover an adjacent pixel. Render inside a
    // clipped local widget surface, so even a title glyph cannot damage the
    // neighbouring workspace. Info itself is opaque, as in the actual panel.
    const Rect frame=geometry.frame;
    auto l=geometry;
    const auto local=[&](Rect& r){r.x-=frame.x;r.y-=frame.y;};
    for(auto* q:{&l.frame,&l.title,&l.options_ball,&l.info,&l.link,&l.body,&l.text,
                 &l.vscroll,&l.hscroll,&l.resize_grip})local(*q);
    for(auto& q:l.link_choices)local(q);
    Surface s(frame.w,frame.h);s.clear(theme.background);
    auto view=state;
    // Rendering a passive linked window cannot mutate focus or note state.
    if(view.observed_target!=target.key){
        view.scroll_row=view.scroll_column=0;view.editor_focused=false;
    }
    s.rounded_rect(l.title.x,l.title.y,l.title.w,l.title.h,3,0x00007F);
    s.rounded_frame(l.title.x,l.title.y,l.title.w,l.title.h,3,0x2016A0,1);
    auto ball=l.options_ball;
    if(!ball.empty()){
        const float cx=ball.x+ball.w*.5f,cy=ball.y+ball.h*.5f,r=ball.w*.5f;
        for(int i=10;i>=1;--i)s.disc(cx,cy,r*i/10.f,blend(0x664900,0xFFD21B,255-i*20));
        s.disc(cx-r*.22f,cy-r*.28f,r*.22f,0xFFEB72);
    }
    const bool has=target.key&&target.key->valid()&&target.object_exists;
    std::string title=has?target.title:"No Info";
    if(has&&title.empty()){
        title="Info for "+std::string(info_object_kind_name(target.key->kind))+" "+std::to_string(target.key->primary);
        if(target.key->secondary)title+="."+std::to_string(target.key->secondary);
    }
    Rect title_text{ball.x+ball.w+3,l.title.y,std::max(0,l.title.x+l.title.w-(ball.x+ball.w+3)),l.title.h};
    mono_caption(s,title_text,title,std::min(15,l.title.h/2),0xEEEEEE);
    button(s,l.info,theme,view.pick_armed);
    mono_caption(s,l.info,"Info",std::min(13,l.info.h/2),view.pick_armed?theme.accent:theme.text);
    button(s,l.link,theme,view.link_menu_open);
    const std::string link=info_link_label(view.link);const auto space=link.find(' ');
    const int half=l.link.h/2;
    if(space!=std::string::npos&&half>=6){
        mono_caption(s,{l.link.x,l.link.y,l.link.w,half},link.substr(0,space),std::min(12,half-1),theme.text);
        mono_caption(s,{l.link.x,l.link.y+half,l.link.w,l.link.h-half},link.substr(space+1),
                     std::min(12,half-1),theme.text);
    }else mono_caption(s,l.link,link,std::min(12,l.link.h),theme.text);
    // Small lower-right mark indicates the Link Mode selector. It does not
    // substitute for a control: the full button and popup share hit geometry.
    s.fill_rect(l.link.x+l.link.w-6,l.link.y+l.link.h-3,3,1,theme.accent_dark);

    s.rounded_rect(l.body.x,l.body.y,l.body.w,l.body.h,4,0x191717);
    s.rounded_frame(l.body.x,l.body.y,l.body.w,l.body.h,4,0xE8A901,1);
    std::string_view text=has&&target.notes_available?notes.text(*target.key):std::string_view{};
    auto table=text_table(text);clamp_scroll(view,l,table);
    if(view.pick_armed){
        mono_caption(s,l.text,"Select something",std::min(26,std::max(12,l.text.h/5)),0xFF2020);
    }else if(!has&&!target.notice.empty()){
        mono_caption(s,l.text,target.notice,std::min(14,std::max(9,l.text.h/5)),theme.warn);
    }else if(has&&!target.notes_available){
        mono_caption(s,l.text,"Native Info not decoded",std::min(14,std::max(9,l.text.h/5)),theme.warn);
    }else if(has){
        const auto sel=selection(view,text);
        const bool selected=view.editor_focused&&view.editing_target==target.key&&sel.first!=sel.second;
        for(std::size_t row=0;row<l.visible_rows&&view.scroll_row+row<table.lines.size();++row){
            const auto& line=table.lines[view.scroll_row+row];
            std::size_t col=0;
            const int yy=l.text.y+int(row)*l.line_height;
            for(std::size_t pos=line.begin;pos<line.end;){
                auto r=decode(text,pos);const auto len=std::max<std::size_t>(1,r.length);
                const auto cells=rune_width(r.code,col);
                const std::size_t lo=std::max(col,view.scroll_column),hi=std::min(col+cells,view.scroll_column+l.visible_columns);
                if(lo<hi){
                    const int xx=l.text.x+int(lo-view.scroll_column)*l.char_width;
                    if(selected&&pos<sel.second&&pos+len>sel.first)
                        s.fill_rect(xx,yy,int(hi-lo)*l.char_width,l.line_height,0x3A5342);
                    if(r.code!='\t'&&col>=view.scroll_column)
                        draw_rune(s,xx,yy,l.char_width,l.font_height,theme.text,r.code);
                }
                col+=cells;pos+=len;
            }
        }
        if(view.editor_focused&&view.editing_target==target.key){
            const auto p=position_of(text,table,view.caret);
            if(p.row>=view.scroll_row&&p.row<view.scroll_row+l.visible_rows&&
               p.col>=view.scroll_column&&p.col<=view.scroll_column+l.visible_columns){
                const int xx=l.text.x+int(p.col-view.scroll_column)*l.char_width;
                const int yy=l.text.y+int(p.row-view.scroll_row)*l.line_height;
                if(xx<l.text.x+l.text.w)s.fill_rect(xx,yy,1,l.font_height,0xEEEEEE);
            }
        }
    }
    bar(s,l.vscroll,table.lines.size(),std::max<std::size_t>(1,l.visible_rows),view.scroll_row,true);
    bar(s,l.hscroll,table.max_columns+1,std::max<std::size_t>(1,l.visible_columns),view.scroll_column,false);
    for(int y=2;y<l.resize_grip.h;y+=3)for(int x=2;x<=y&&x<l.resize_grip.w;x+=3)
        s.put(l.resize_grip.x+l.resize_grip.w-x,l.resize_grip.y+l.resize_grip.h-(l.resize_grip.h-y),0xB68C00);
    if(view.link_menu_open)for(std::size_t i=0;i<kLinks.size();++i){
        auto q=l.link_choices[i];button(s,q,theme,view.link==kLinks[i]);
        mono_caption(s,q,info_link_label(kLinks[i]),std::min(12,q.h-2),
                     view.link==kLinks[i]?theme.accent:theme.text);
    }
    const auto* pixels=s.data();
    for(int y=0;y<frame.h;++y)for(int x=0;x<frame.w;++x)
        destination.put(frame.x+x,frame.y+y,pixels[static_cast<std::size_t>(y)*frame.w+x]);
}
} // namespace gma2port

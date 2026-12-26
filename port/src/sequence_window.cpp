#include "gma2port/sequence_window.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <set>
namespace gma2port {
namespace {
using K=CueParameterKind;
const StoredCue* find(const Console& console,int sequence,int cue){
    const auto& cues=console.cues();const auto i=std::find_if(cues.begin(),cues.end(),[&](const auto& c){return c.sequence==sequence&&c.number==cue;});
    return i==cues.end()?nullptr:&*i;
}
std::vector<const StoredCue*> sequence_cues(const Console& console,int sequence){std::vector<const StoredCue*> result;for(const auto& c:console.cues())if(c.sequence==sequence)result.push_back(&c);std::sort(result.begin(),result.end(),[](auto a,auto b){return a->number<b->number;});return result;}
template<class P> std::set<CueParameterKey> keys(const P& p){
    std::set<CueParameterKey> out;
    for(auto& [id,v]:p.values){(void)v;out.insert({K::FixtureDimmer,id,{}});}
    for(auto& [id,v]:p.channels){(void)v;out.insert({K::RawDmx,id,{}});}
    for(auto& [key,v]:p.attributes){(void)v;out.insert({K::FixtureAttribute,key.first,key.second});}
    return out;
}
CuePicture direct(const StoredCue& c){return {c.values,c.channels,c.attributes};}
template<class P> std::optional<double> lookup(const P& p,const CueParameterKey& key){
    if(key.kind==K::FixtureDimmer){auto it=p.values.find(key.id);if(it!=p.values.end())return it->second;}
    else if(key.kind==K::RawDmx){auto it=p.channels.find(key.id);if(it!=p.channels.end())return it->second;}
    else{auto it=p.attributes.find({key.id,key.attribute});if(it!=p.attributes.end())return it->second;}
    return {};
}
std::string fixture_label(const Console& c,int id,bool raw){
    if(raw)return "U1."+std::to_string(id);
    const auto* p=c.patch().find(id);if(!p)return "Fixture "+std::to_string(id);
    std::string s=p->fixture_id?"F "+std::to_string(p->fixture_id):"Key "+std::to_string(id);
    if(!p->name.empty())s+=" "+p->name;
    return s;
}
std::string attr_label(const CueParameterKey& k){return k.kind==K::FixtureDimmer?"Dimmer":k.kind==K::RawDmx?"DMX":k.attribute;}
struct DisplayParameter{bool raw=false;int id=0;std::string attribute;};
DisplayParameter display_parameter(const Console& console,const CueParameterKey& key){
    if(key.kind!=K::RawDmx)return {false,key.id,attr_label(key)};
    // The native loader retains its verified U1 address as the stored key.
    // Present it under a fixture/attribute only when the real PatchTable
    // proves unique ownership AND its decoded channel-to-attribute relation.
    const PatchEntry* owner=nullptr;int offset=-1;
    for(const auto& p:console.patch().entries())if(p.universe==1&&key.id>=p.address&&key.id<p.address+p.footprint){
        if(owner)return {true,key.id,"DMX"};
        owner=&p;offset=key.id-p.address;
    }
    if(!owner)return {true,key.id,"DMX"};
    auto attr=console.patch().channel_attribute_of(owner->fixture,offset);
    if(attr.empty())return {true,key.id,"DMX"};
    int matches=0;for(int n=0;n<owner->footprint;++n)if(console.patch().channel_attribute_of(owner->fixture,n)==attr)++matches;
    if(attr=="DIM"||attr=="DIMMER"||attr=="Dim"||attr=="Dimmer")attr="Dimmer";
    if(matches!=1)attr+=" [U1."+std::to_string(key.id)+"]";
    return {false,owner->fixture,std::move(attr)};
}
// Raw stored U1 values may be displayed in a fixture's World only when the
// existing exact patch attribution proved the owner. Never re-key the cue or
// invent a membership for a raw/ambiguous channel. Unknown/attribute scope is
// deliberately unavailable until attribute-level display paths are ready.
bool sequence_world_visible(const Console& console,const std::optional<WorldAccessPolicy>& world,const CueParameterKey& key){
    if(!world)return false;
    if(world->unrestricted())return true;
    if(!world->definition.attributes.all)return false;
    const auto shown=display_parameter(console,key);
    return !shown.raw&&console.patch().find(shown.id)&&world->fixture_visible(shown.id).value_or(false);
}
bool selected(const Console& console,const Programmer* prog,const CueParameterKey& key){
    if(!prog)return false;
    const auto includes=[&](ObjectKind k,int id){return prog->selection_kind()==k&&std::find(prog->selection().begin(),prog->selection().end(),id)!=prog->selection().end();};
    if(key.kind!=K::RawDmx)return includes(ObjectKind::Fixture,key.id);
    const auto shown=display_parameter(console,key);
    return includes(ObjectKind::Channel,key.id)||(!shown.raw&&includes(ObjectKind::Fixture,shown.id));
}
int linked_executor(const Console& c,const SequenceSheetSettings& settings){
    int id=-1;
    switch(settings.link){
    case SequenceSheetLink::Selected:if(auto i=c.selected_executor_slot())id=static_cast<int>(*i);break;
    case SequenceSheetLink::NotLinked:id=settings.executor_slot;break;
    case SequenceSheetLink::LastGo:id=c.last_go_executor();break;
    }
    return c.executors()&&id>=0&&static_cast<std::size_t>(id)<c.executors()->size()?id:-1;
}
std::string fit(std::string text,int width,int font){while(!text.empty()&&stroke_text_width(text,font)>width)text.pop_back();return text;}
void text(Surface& s,Rect r,const std::string& str,std::uint32_t color,int font=11){if(r.w>4&&r.h>=font)s.stroke_text_line(r.x+3,r.y+std::max(0,(r.h-font)/2),fit(str,r.w-5,font),color,font);}
void tile(Surface& s,Rect r,const Theme& t,const std::string& caption,bool lit=false){if(r.empty())return;s.fill_rect(r.x,r.y,r.w,r.h,t.panel_dark);s.frame_rect(r.x,r.y,r.w,r.h,lit?t.accent:t.frame);text(s,r,caption,lit?t.accent:t.text_dim,10);}
const char* link_name(SequenceSheetLink link){switch(link){case SequenceSheetLink::Selected:return "Link Selected";case SequenceSheetLink::NotLinked:return "Not Linked";case SequenceSheetLink::LastGo:return "Link Last Go";}return "Link";}
const char* cue_name(SequenceCueMode mode){switch(mode){case SequenceCueMode::Current:return "Current Cue";case SequenceCueMode::Previous:return "Previous Cue";case SequenceCueMode::Next:return "Next Cue";case SequenceCueMode::Manual:return "Manual";}return "Cue";}
std::pair<std::size_t,std::size_t> scroll_pos(const SequenceMatrix& m,const SequenceSheetState& st,const SequenceSheetGeometry& g){
    auto clamp=[](std::size_t offset,std::size_t size,int shown){return std::min(offset,size>static_cast<std::size_t>(std::max(0,shown))?size-static_cast<std::size_t>(std::max(0,shown)):0);};
    std::size_t row=clamp(st.row,m.rows.size(),g.visible_rows);
    if(m.kind==SequenceWindowKind::Tracking&&st.settings.auto_scroll&&m.active_cue>0){auto i=std::find_if(m.rows.begin(),m.rows.end(),[&](const auto& r){return r.cue==m.active_cue;});if(i!=m.rows.end()){
        const auto n=static_cast<std::size_t>(i-m.rows.begin());if(n<row||n>=row+static_cast<std::size_t>(std::max(1,g.visible_rows)))row=clamp(n,m.rows.size(),g.visible_rows);
    }}
    return {row,clamp(st.column,m.columns.size(),g.visible_columns)};
}
std::string value_text(double percent){char s[32];std::snprintf(s,sizeof(s),"%.1f",percent);return s;}
}
std::optional<SequenceCellTarget> SequenceMatrix::target(std::size_t row,std::size_t column)const{
    if(row>=rows.size()||column>=columns.size()||sequence<=0)return {};
    if(kind==SequenceWindowKind::Tracking)return SequenceCellTarget{sequence,rows[row].cue,columns[column].parameter};
    if(cue<=0)return {};
    if(auto it=content_targets.find({row,column});it!=content_targets.end())return SequenceCellTarget{sequence,cue,it->second};
    if(content_exact_only)return {};
    const auto& fixture_axis=vertical?columns[column]:rows[row];const auto& attr_axis=vertical?rows[row]:columns[column];
    if(fixture_axis.fixture<=0)return {};
    const auto& attr=attr_axis.attribute;
    if(fixture_axis.raw){if(attr!="DMX")return {};return SequenceCellTarget{sequence,cue,{K::RawDmx,fixture_axis.fixture,{}}};}
    if(attr=="DMX")return {};
    if(attr=="Dimmer")return SequenceCellTarget{sequence,cue,{K::FixtureDimmer,fixture_axis.fixture,{}}};
    if(attr.empty())return {};
    return SequenceCellTarget{sequence,cue,{K::FixtureAttribute,fixture_axis.fixture,attr}};
}
SequenceMatrix sequence_matrix(const Console& console,const Programmer* prog,const SequenceSheetState& st,SequenceWindowKind kind){
    SequenceMatrix m;m.kind=kind;m.vertical=st.settings.vertical;m.include_tracking=kind==SequenceWindowKind::Tracking||st.settings.tracking;
    m.executor=linked_executor(console,st.settings);
    if(console.executors())for(std::size_t i=0;i<console.executors()->size();++i)if(console.executors()->sequence_of(i)>0)m.assigned_executors.push_back(static_cast<int>(i));
    if(m.executor>=0)m.sequence=console.executors()->sequence_of(static_cast<std::size_t>(m.executor));
    if(m.sequence<=0){m.notice="No linked executor / sequence";return m;}
    const auto& exec=console.executors()->executors()[static_cast<std::size_t>(m.executor)];
    m.title="E: "+std::to_string(console.executors()->command_number(static_cast<std::size_t>(m.executor)))+"  S: "+std::to_string(m.sequence)+(exec.label.empty()?"":" "+exec.label);
    m.active_cue=console.current_cue_of(m.sequence);
    const auto cues=sequence_cues(console,m.sequence);
    const auto world=console.programming_world_policy();const bool scoped=!world||!world->unrestricted();
    const std::string world_notice=!world||!world->definition.attributes.all?"World fixture/attribute access unavailable":"No stored values in selected World";
    if(kind==SequenceWindowKind::Tracking){
        std::set<CueParameterKey> parameters;
        for(const auto* c:cues){const auto ks=keys(*c);bool has_selected=false;for(const auto& k:ks){if(sequence_world_visible(console,world,k)&&(!st.settings.selection_only||selected(console,prog,k))){parameters.insert(k);has_selected=true;}}
            if(!st.settings.selection_only||has_selected){SequenceAxis row;row.cue=c->number;row.label=std::to_string(c->number)+" "+c->label;m.rows.push_back(std::move(row));}}
        for(const auto& k:parameters){SequenceAxis col;col.parameter=k;const auto shown=display_parameter(console,k);col.label=fixture_label(console,shown.id,shown.raw)+" / "+shown.attribute;if(k.kind==K::RawDmx&&!shown.raw)col.label+=" [U1."+std::to_string(k.id)+"]";m.columns.push_back(std::move(col));}
        if(m.rows.empty()||m.columns.empty())m.notice=scoped?world_notice:st.settings.selection_only?"No stored values for selection":"No cue values in linked sequence";
        return m;
    }
    switch(st.settings.cue_mode){
    case SequenceCueMode::Current:m.cue=m.active_cue;break;
    case SequenceCueMode::Previous:m.cue=console.previous_cue_of(m.sequence);break;
    case SequenceCueMode::Next:m.cue=console.adjacent_cue(m.sequence,m.active_cue,true);break;
    case SequenceCueMode::Manual:m.cue=st.settings.manual_cue;break;
    }
    const auto* cue=find(console,m.sequence,m.cue);
    if(!cue){m.notice="No cue for selected Cue Mode";return m;}
    m.title+="  showing: "+std::to_string(cue->number)+(cue->label.empty()?"":" "+cue->label);
    const auto pic=m.include_tracking?tracked_picture(console.cues(),m.sequence,m.cue):direct(*cue);const auto ks=keys(pic);
    std::set<std::pair<bool,int>> fixtures;
    std::set<std::string> attributes;
    using DisplayKey=std::tuple<bool,int,std::string>;
    std::map<DisplayKey,CueParameterKey> targets;
    for(const auto& k:ks){
        if(!sequence_world_visible(console,world,k))continue;
        auto shown=display_parameter(console,k);
        // Keep two genuinely different stored parameters distinct even if a
        // raw and an explicit attribute share a displayed fixture/attribute.
        DisplayKey label{shown.raw,shown.id,shown.attribute};
        if(targets.count(label))shown.attribute+=k.kind==K::RawDmx?" [U1."+std::to_string(k.id)+"]":" [stored "+k.attribute+"]";
        label={shown.raw,shown.id,shown.attribute};
        targets.emplace(label,k);fixtures.emplace(shown.raw,shown.id);attributes.insert(shown.attribute);
        if(k.kind==K::RawDmx)m.content_exact_only=true;
    }
    m.content_exact_only=m.content_exact_only||scoped||!console.source_show().empty();
    std::vector<SequenceAxis> fixture_axes,attr_axes;
    std::map<std::pair<bool,int>,std::size_t> fixture_index;
    std::map<std::string,std::size_t> attr_index;
    for(const auto& [raw,id]:fixtures){fixture_index[{raw,id}]=fixture_axes.size();SequenceAxis a;a.fixture=id;a.raw=raw;a.label=fixture_label(console,id,raw);fixture_axes.push_back(std::move(a));}
    const auto add_attr=[&](const std::string& attr){attr_index[attr]=attr_axes.size();SequenceAxis a;a.attribute=attr;a.label=attr;attr_axes.push_back(std::move(a));};
    if(attributes.erase("Dimmer"))add_attr("Dimmer");
    for(const auto& attr:attributes)add_attr(attr);
    for(const auto& [shown,key]:targets){const auto& [raw,id,attr]=shown;const auto fi=fixture_index.at({raw,id}),ai=attr_index.at(attr);m.content_targets.emplace(m.vertical?std::pair{ai,fi}:std::pair{fi,ai},key);}
    if(m.vertical){m.rows=std::move(attr_axes);m.columns=std::move(fixture_axes);}else{m.rows=std::move(fixture_axes);m.columns=std::move(attr_axes);}
    if(m.rows.empty()||m.columns.empty())m.notice=scoped?world_notice:"No stored values in cue";
    return m;
}
SequenceCellValue sequence_cell_value(const Console& console,const SequenceMatrix& matrix,const SequenceCellTarget& target,const CuePicture& pic){
    if(!sequence_world_visible(console,console.programming_world_policy(),target.parameter))return {};
    const auto* c=find(console,target.sequence,target.cue);if(!c)return {};
    const auto d=lookup(*c,target.parameter);if(d)return {d,c->block?SequenceValueOrigin::Blocked:SequenceValueOrigin::Stored};
    if(matrix.include_tracking)if(auto v=lookup(pic,target.parameter))return {v,SequenceValueOrigin::Tracked};
    return {};
}
Rect SequenceSheetGeometry::cell(int row,int column)const{
    if(row<0||column<0||row>=visible_rows||column>=visible_columns)return {};
    const auto x=rows.x+label_width+column*column_width;const auto y=rows.y+row*row_height;
    return {x,y,std::min(column_width,std::max(0,rows.x+rows.w-x)),row_height};
}
SequenceSheetGeometry sequence_sheet_geometry(Rect body){
    SequenceSheetGeometry g;g.body=body;if(body.w<45||body.h<35)return g;
    g.caption={body.x,body.y,body.w,18};const int toolbar_y=body.y+18;
    for(int i=0;i<8;++i){const int a=body.w*i/8,b=body.w*(i+1)/8;g.controls[i]={body.x+a,toolbar_y,std::max(0,b-a-1),22};}
    g.header={body.x,body.y+40,body.w,std::clamp(body.h-40,0,18)};g.rows={body.x,body.y+58,body.w,std::max(0,body.h-58)};
    g.label_width=std::clamp(body.w/4,54,170);g.column_width=std::clamp(body.w/7,45,95);
    g.visible_rows=g.rows.h/g.row_height;g.visible_columns=std::max(0,(body.w-g.label_width+g.column_width-1)/g.column_width);return g;
}
void render_sequence_window(Surface& s,const Theme& t,Rect body,const Console& console,const Programmer* prog,const SequenceSheetState& st,SequenceWindowKind kind){
    const auto g=sequence_sheet_geometry(body);if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);if(g.caption.empty())return;
    const auto m=sequence_matrix(console,prog,st,kind);s.fill_rect(g.caption.x,g.caption.y,g.caption.w,g.caption.h,t.panel);text(s,g.caption,m.title.empty()?m.notice:m.title,t.text,11);
    tile(s,g.controls[0],t,link_name(st.settings.link),st.settings.link!=SequenceSheetLink::Selected);tile(s,g.controls[1],t,"Assign Exec",st.choosing_executor);
    if(kind==SequenceWindowKind::Content){tile(s,g.controls[2],t,cue_name(st.settings.cue_mode));tile(s,g.controls[3],t,"< Cue");tile(s,g.controls[4],t,"Cue >");tile(s,g.controls[5],t,"Tracking",st.settings.tracking);tile(s,g.controls[6],t,"Edit CueOnly",st.settings.cue_only);tile(s,g.controls[7],t,"Vertical",st.settings.vertical);}
    else{tile(s,g.controls[2],t,"Selection Only",st.settings.selection_only);tile(s,g.controls[3],t,"Auto Scroll",st.settings.auto_scroll);tile(s,g.controls[4],t,"Edit CueOnly",st.settings.cue_only);tile(s,g.controls[5],t,"< Columns");tile(s,g.controls[6],t,"Columns >");}
    const bool chooser=st.settings.link==SequenceSheetLink::NotLinked&&(st.choosing_executor||st.settings.executor_slot<0);
    if(chooser){text(s,g.header,"Assign Executor",t.accent);if(m.assigned_executors.empty()){text(s,g.rows,"No assigned executors",t.text_dim);return;}
        const auto first=std::min(st.row,m.assigned_executors.size()-1);
        for(int r=0;r<g.visible_rows&&first+static_cast<std::size_t>(r)<m.assigned_executors.size();++r){const auto index=static_cast<std::size_t>(m.assigned_executors[first+r]);const auto& e=console.executors()->executors()[index];Rect q{g.rows.x,g.rows.y+r*g.row_height,g.rows.w,g.row_height};s.frame_rect(q.x,q.y,q.w,q.h,t.frame);text(s,q,"Exec "+std::to_string(console.executors()->command_number(index))+"  Seq "+std::to_string(e.sequence)+" "+e.label,t.text);}
        return;}
    if(m.rows.empty()||m.columns.empty()){text(s,g.header,m.notice,t.text_dim);return;}
    const auto [row,col]=scroll_pos(m,st,g);s.fill_rect(g.header.x,g.header.y,g.header.w,g.header.h,t.panel);
    text(s,{g.header.x,g.header.y,g.label_width,g.header.h},kind==SequenceWindowKind::Tracking?"Number / Name":"Fixture",t.text_dim,10);
    for(int c=0;c<g.visible_columns&&col+static_cast<std::size_t>(c)<m.columns.size();++c){auto q=g.cell(0,c);q.y=g.header.y;q.h=g.header.h;s.frame_rect(q.x,q.y,q.w,q.h,t.frame);text(s,q,m.columns[col+c].label,t.text_dim,9);}
    CuePicture content;if(kind==SequenceWindowKind::Content&&m.cue>0&&m.include_tracking)content=tracked_picture(console.cues(),m.sequence,m.cue);
    for(int r=0;r<g.visible_rows&&row+static_cast<std::size_t>(r)<m.rows.size();++r){const auto ri=row+r;const int y=g.rows.y+r*g.row_height;Rect label{g.rows.x,y,g.label_width,g.row_height};s.fill_rect(label.x,label.y,label.w,label.h,t.panel_dark);text(s,label,m.rows[ri].label,t.text,10);
        CuePicture tracked;if(kind==SequenceWindowKind::Tracking)tracked=tracked_picture(console.cues(),m.sequence,m.rows[ri].cue);
        for(int c=0;c<g.visible_columns&&col+static_cast<std::size_t>(c)<m.columns.size();++c){auto q=g.cell(r,c);const auto target=m.target(ri,col+c);if(!target)continue;
            const bool sel=st.selected&&*target==*st.selected;if(sel)s.fill_rect(q.x,q.y,q.w,q.h,t.tab_selected);
            s.frame_rect(q.x,q.y,q.w,q.h,t.frame);const auto value=sequence_cell_value(console,m,*target,kind==SequenceWindowKind::Tracking?tracked:content);
            if(st.editing&&*target==*st.editing&&console.programming_access_guard(ProgrammingAccessRoute::DirectCueParameterEdit).empty()){s.fill_rect(q.x+1,q.y+1,std::max(1,q.w-2),q.h-2,t.panel);s.frame_rect(q.x,q.y,q.w,q.h,t.warn);text(s,q,st.edit_buffer,t.accent,11);}
            else if(value.percent){const auto color=value.origin==SequenceValueOrigin::Tracked?0xc571d9u:value.origin==SequenceValueOrigin::Blocked?0xffffffu:t.text;text(s,q,value_text(*value.percent),color,11);}}
        if(kind==SequenceWindowKind::Tracking&&m.rows[ri].cue==m.active_cue)s.frame_rect(g.rows.x,y,g.rows.w,g.row_height,t.warn);
        if(kind==SequenceWindowKind::Tracking&&console.preview_loaded()&&console.preview_sequence()==m.sequence&&console.preview_cue()==m.rows[ri].cue)s.frame_rect(g.rows.x,y,g.rows.w,g.row_height,0xe64635);
    }
}
SequenceSheetAction sequence_window_click(Console& console,const Programmer* prog,SequenceSheetState& st,SequenceWindowKind kind,Rect body,int x,int y,int button,bool horizontal,unsigned long stamp){
    SequenceSheetAction ok{true,true,{}};const auto g=sequence_sheet_geometry(body);const auto m=sequence_matrix(console,prog,st,kind);if(!body.contains(x,y))return {};
    auto scroll=[&](bool side,int dir){auto& v=side?st.column:st.row;if(v>0&&dir<0)--v;else if(dir>0&&v<100000)++v;if(!side)st.settings.auto_scroll=false;};
    if(button==4||button==5){scroll(horizontal,button==4?-1:1);return ok;}
    if(button!=1&&button!=3)return ok;
    if(button==1)for(int i=0;i<8;++i)if(g.controls[i].contains(x,y)){
        if(i==0){st.settings.link=static_cast<SequenceSheetLink>((static_cast<int>(st.settings.link)+1)%3);st.choosing_executor=st.settings.link==SequenceSheetLink::NotLinked&&st.settings.executor_slot<0;st.row=st.column=0;}
        else if(i==1){st.settings.link=SequenceSheetLink::NotLinked;st.choosing_executor=true;st.row=0;}
        else if(kind==SequenceWindowKind::Content){
            if(i==2){st.settings.cue_mode=static_cast<SequenceCueMode>((static_cast<int>(st.settings.cue_mode)+1)%4);if(st.settings.cue_mode==SequenceCueMode::Manual&&st.settings.manual_cue<=0)st.settings.manual_cue=m.cue>0?m.cue:console.adjacent_cue(m.sequence,0,true);}
            if(i==3||i==4){const int current=m.cue>0?m.cue:st.settings.manual_cue;const int next=console.adjacent_cue(m.sequence,current,i==4);if(next>0){st.settings.manual_cue=next;st.settings.cue_mode=SequenceCueMode::Manual;}else return {true,false,"No adjacent cue"};}
            if(i==5)st.settings.tracking=!st.settings.tracking;
            if(i==6)st.settings.cue_only=!st.settings.cue_only;
            if(i==7){st.settings.vertical=!st.settings.vertical;st.row=st.column=0;}
        }else{if(i==2)st.settings.selection_only=!st.settings.selection_only;if(i==3)st.settings.auto_scroll=!st.settings.auto_scroll;if(i==4)st.settings.cue_only=!st.settings.cue_only;if(i==5||i==6)scroll(true,i==5?-1:1);}
        st.selected.reset();st.editing.reset();return ok;
    }
    if(st.settings.link==SequenceSheetLink::NotLinked&&(st.choosing_executor||st.settings.executor_slot<0)){
        if(g.rows.contains(x,y)&&!m.assigned_executors.empty()){const auto first=std::min(st.row,m.assigned_executors.size()-1);const auto i=first+static_cast<std::size_t>((y-g.rows.y)/g.row_height);if(i<m.assigned_executors.size()){st.settings.executor_slot=m.assigned_executors[i];st.choosing_executor=false;st.row=st.column=0;}}
        return ok;
    }
    if(!g.rows.contains(x,y)||x<g.rows.x+g.label_width)return ok;
    const auto [row,col]=scroll_pos(m,st,g);const auto ri=row+static_cast<std::size_t>((y-g.rows.y)/g.row_height),ci=col+static_cast<std::size_t>((x-g.rows.x-g.label_width)/g.column_width);
    auto target=m.target(ri,ci);if(!target)return ok;
    const bool double_click=st.selected&&*target==*st.selected&&stamp>=st.previous_click&&stamp-st.previous_click<400;
    st.selected=target;st.previous_click=stamp;
    if(button==3||double_click){if(auto error=console.programming_access_guard(ProgrammingAccessRoute::DirectCueParameterEdit);!error.empty()){st.editing.reset();st.edit_buffer.clear();return {true,false,error};}const auto picture=tracked_picture(console.cues(),target->sequence,target->cue);const auto v=sequence_cell_value(console,m,*target,picture);st.editing=target;st.edit_buffer=v.percent?value_text(*v.percent):"";st.replace_edit=true;}
    return ok;
}
SequenceSheetAction sequence_window_edit_key(Console& console,SequenceSheetState& st,SequenceEditKey key,std::string_view text_){
    if(!st.editing)return {};
    if(key==SequenceEditKey::Escape){st.editing.reset();st.edit_buffer.clear();return {true,true,"Cue cell edit cancelled"};}
    if(auto error=console.programming_access_guard(ProgrammingAccessRoute::DirectCueParameterEdit);!error.empty()){st.editing.reset();st.edit_buffer.clear();return {true,false,error};}
    if(key==SequenceEditKey::Enter){double value=0;const char* first=st.edit_buffer.data();const char* last=first+st.edit_buffer.size();const auto p=std::from_chars(first,last,value);if(p.ec!=std::errc{}||p.ptr!=last||!std::isfinite(value)||value<0||value>100)return {true,false,"Cue cell edit: enter percent 0..100"};
        const auto& target=*st.editing;const auto result=console.edit_cue_parameter(target.sequence,target.cue,target.parameter,value,st.settings.cue_only);if(result.ok){st.editing.reset();st.edit_buffer.clear();}return {true,result.ok,result.message};}
    if(key==SequenceEditKey::Delete){st.edit_buffer.clear();st.replace_edit=false;return {true,true,{}};}
    if(key==SequenceEditKey::Backspace){if(st.replace_edit)st.edit_buffer.clear();else if(!st.edit_buffer.empty())st.edit_buffer.pop_back();st.replace_edit=false;return {true,true,{}};}
    if(key==SequenceEditKey::Insert){if(std::any_of(text_.begin(),text_.end(),[](char c){return !(c>='0'&&c<='9')&&c!='.';}))return {true,false,"Cue cell edit: numeric input only"};if(st.replace_edit)st.edit_buffer.clear();st.replace_edit=false;if(st.edit_buffer.size()+text_.size()<=12)st.edit_buffer+=text_;return {true,true,{}};}
    return {true,true,{}};
}
}

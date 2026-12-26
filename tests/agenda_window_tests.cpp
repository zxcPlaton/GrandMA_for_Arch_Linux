#include "gma2port/agenda_window.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
#include <vector>
using namespace gma2port;
namespace {
using Bytes=std::vector<std::byte>;
void put(Bytes&b,std::uint64_t v,int n=4){for(int i=0;i<n;++i)b.push_back(std::byte((v>>(i*8))&255U));}
void set(Bytes&b,std::size_t at,std::uint64_t v,int n=4){for(int i=0;i<n;++i)b.at(at+i)=std::byte((v>>(i*8))&255U);}
struct Node{int cls;Bytes body;std::vector<Node> children;bool counted=false;};
void append(Bytes&b,const Node&n){put(b,n.cls);if(!n.cls)return;auto pos=b.size();put(b,0,8);b.insert(b.end(),n.body.begin(),n.body.end());if(n.counted){put(b,n.children.size());for(auto&c:n.children)append(b,c);}set(b,pos,b.size(),8);}
gma2::Container source(std::vector<Node> nodes,std::uint32_t version=0x03093f0b){
    Bytes b;for(char c:std::string("MA DATA"))b.push_back(std::byte(c));b.push_back(std::byte{0});put(b,version);
    for(auto&n:nodes)append(b,n);
    return {gma2::parse_header(b),std::move(b),false};
}
AgendaWindowAction click(AgendaStore& s,AgendaWindowState& st,Rect frame,AgendaClock now,Rect r){assert(!r.empty());return agenda_window_click(s,st,frame,now,r.x+r.w/2,r.y+r.h/2,1);}
}
int main(){
    AgendaDefinition d{{2024,2,29},{2029,12,31},3600,AgendaRepeat::Annually,{0,2,103,TimecodeAction::Goto,7,0},"Leap"};
    assert(valid_agenda_definition(d)&&agenda_occurs(d,{2024,2,29})&&agenda_occurs(d,{2028,2,29})&&!agenda_occurs(d,{2025,2,28}));
    auto m=d;m.first={2024,1,31};m.repeat=AgendaRepeat::Monthly;assert(agenda_occurs(m,{2024,3,31})&&!agenda_occurs(m,{2024,2,29}));
    auto w=d;w.repeat=AgendaRepeat::Weekly;assert(agenda_occurs(w,{2024,3,7})&&!agenda_occurs(w,{2024,3,8}));
    auto bad=d;bad.event.tick=1;assert(!valid_agenda_definition(bad));bad=d;bad.event.executor=31;assert(!valid_agenda_definition(bad));
    auto native=source({{109,Bytes(24),{{110,Bytes(16),{},false},{0,{},{}},{110,Bytes(1),{},false}},true}});
    const auto original=native.bytes;auto parsed=decode_native_agenda(native);assert(parsed.complete&&parsed.objects.size()==2&&parsed.objects.count(1)&&parsed.objects.count(3)&&!parsed.objects.at(1).local&&native.bytes==original);
    assert(decode_native_agenda(source({{109,Bytes(24),{},true}})).complete);
    assert(!decode_native_agenda(source({{109,Bytes(24),{},true}},0x03093e0b)).complete);
    assert(!decode_native_agenda(source({{109,Bytes(24),{{111,Bytes(8),{},false}},true}})).complete);
    AgendaStore store;assert(store.replace(parsed.objects,true).ok&&!store.start({d.first,3599}).ok);
    assert(!store.test(1)&&!store.erase(1).ok&&store.add(d,8).ok);
    auto daily=d;daily.repeat=AgendaRepeat::Daily;daily.event={0,1,1,TimecodeAction::Off,0,0};assert(store.add(daily,9).ok);
    std::vector<TimecodeEvent> fired;auto dispatch=[&](const TimecodeEvent& e){fired.push_back(e);return TimecodeResult{true,"ok"};};
    assert(store.start({d.first,3599}).ok&&!store.erase(8).ok);
    store.observe({d.first,3600},dispatch);assert(fired.size()==2&&fired[0]==d.event&&fired[1]==daily.event);
    store.observe({d.first,3600},dispatch);store.observe({d.first,3500},dispatch);store.observe({d.first,3600},dispatch);assert(fired.size()==2);
    store.observe({{2024,3,1},3601},dispatch);assert(fired.size()==2); // skip overdue, no catchup
    assert(store.stop().ok&&store.start({{2024,2,29},3599}).ok);
    store.observe({{2024,2,29},3600},dispatch);assert(fired.size()==2); // no duplicate across explicit restart
    store.observe({{2024,3,2},3600},dispatch);assert(fired.size()==3&&fired.back()==daily.event);
    store.observe({{2024,3,3},3600},[](const TimecodeEvent&){return TimecodeResult{false,"unavailable executor"};});
    assert(!store.running()&&store.diagnostic().find("unavailable executor")!=std::string::npos);
    SavedAgenda save{store.objects(),store.complete()};std::string error;std::ostringstream out;assert(write_agenda_records(out,save,error));
    AgendaRecords rec;std::istringstream in(out.str());std::string line;while(std::getline(in,line))assert(rec.read(line,error)==AgendaRecordStatus::Accepted);
    assert(rec.finish(error)&&rec.seen&&rec.data==save);
    AgendaRecords broken;assert(broken.read("agenda-object 5 0",error)==AgendaRecordStatus::Rejected);
    AgendaRecords truncated;assert(truncated.read("agenda-pool 1 1",error)==AgendaRecordStatus::Accepted&&!truncated.finish(error));
    assert(store.replace(save.objects,save.complete).ok&&!store.running());
    // Real calendar geometry and Add/Edit/Test hit routes, including all
    // unknown native slots (displayed as unavailable, never executable).
    AgendaWindowState st;AgendaClock now{{2024,2,29},3601};Rect frame{0,0,660,420};Surface surf(660,420);Theme theme;
    auto layout=agenda_window_layout(frame,st,now);assert(layout.days.size()==7&&layout.days[0].date==AgendaDate({2024,2,26}));
    render_agenda_window(surf,theme,frame,store,st,now);
    assert(click(store,st,frame,now,layout.days[3].rect).ok&&st.mode==AgendaMode::Day);
    layout=agenda_window_layout(frame,st,now);assert(click(store,st,frame,now,layout.add).ok&&st.editing);
    assert(agenda_editor_set(st,AgendaField::First,"2024-03-04").ok&&agenda_editor_set(st,AgendaField::Last,"2024-03-06").ok);
    assert(agenda_editor_set(st,AgendaField::Time,"01:02:03").ok&&agenda_editor_set(st,AgendaField::Repeat,"Daily").ok);
    assert(agenda_editor_set(st,AgendaField::Page,"7").ok&&agenda_editor_set(st,AgendaField::Executor,"105").ok);
    assert(agenda_editor_set(st,AgendaField::Action,"Goto").ok&&agenda_editor_set(st,AgendaField::Value,"42").ok);
    assert(!agenda_editor_set(st,AgendaField::Executor,"999").ok&&!agenda_editor_set(st,AgendaField::Time,"Sunset").ok);
    layout=agenda_window_layout(frame,st,now);assert(click(store,st,frame,now,layout.fields[8]).ok&&st.input_field==AgendaField::Info);
    assert(agenda_window_input(st,"Synthetic note",false,true,false).ok);render_agenda_window(surf,theme,frame,store,st,now);
    assert(click(store,st,frame,now,layout.accept).ok&&!st.editing&&store.find(2)->local->event.cue==42);
    st.date=AgendaDate{2024,3,4};layout=agenda_window_layout(frame,st,now);
    auto ids=agenda_visible_appointments(store,st,now);assert(ids.size()==2&&ids[0]==9&&ids[1]==2);
    Rect row{layout.rows.x,layout.rows.y+layout.row_h,layout.rows.w,layout.row_h};assert(click(store,st,frame,now,row).ok&&st.selected==2);
    auto tested=click(store,st,frame,now,layout.test);assert(tested.ok&&tested.test_event&&tested.test_event->page==7&&tested.test_event->cue==42);
    assert(click(store,st,frame,now,layout.edit).ok&&st.editing);layout=agenda_window_layout(frame,st,now);
    assert(agenda_editor_set(st,AgendaField::Action,"Pause").ok&&click(store,st,frame,now,layout.accept).ok&&store.find(2)->local->event.action==TimecodeAction::Pause);
    layout=agenda_window_layout(frame,st,now);assert(click(store,st,frame,now,layout.erase).ok&&!store.find(2));
    assert(click(store,st,frame,now,layout.list_button).ok&&st.all);
    st.selected=1;auto refused=click(store,st,frame,now,agenda_window_layout(frame,st,now).test);assert(!refused.ok&&!refused.test_event);
    AgendaStore empty;assert(empty.start(now).ok&&empty.running()&&empty.stop().ok);
    std::cout<<"Agenda: Gregorian repeat, exact-second/no catch-up or rollback replay, strict native/own slots, real calendar/editor/Test hit paths PASS\n";
}

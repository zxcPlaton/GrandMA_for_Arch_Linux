#include "gma2port/info_window.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace gma2port;
using K=InfoObjectKind;
namespace {
InfoObjectKey seq(int n){return {K::Sequence,n,0};}
InfoObjectKey cue(int s,int c){return {K::Cue,s,c};}
InfoObjectKey preset(int t,int n){return {K::Preset,t,n};}
InfoPresentation target(InfoObjectKey k){return {k,"Info for object",true,true,true};}

void note_model(){
    InfoNoteStore notes;std::string error;
    assert(seq(7).valid()&&cue(7,2).valid()&&preset(0,7).valid());
    assert((!InfoObjectKey{K::Sequence,7,2}.valid()));
    assert((!InfoObjectKey{K::Cue,7,0}.valid()));
    assert((!InfoObjectKey{K::Preset,-1,7}.valid()));
    assert((!InfoObjectKey{K::View,2,0}.valid()));
    assert((InfoObjectKey{K::View,2,7}.valid()));
    assert((InfoObjectKey{K::Executor,1,7}.valid()));
    const InfoObjectKey group{K::Group,7,0};
    assert(notes.set(seq(7),"One line\r\nTwo lines\nПривет\tмир 😀",error));
    assert(notes.text(seq(7))=="One line\nTwo lines\nПривет\tмир 😀");
    assert(notes.set(group,"group info",error));
    assert(notes.set(cue(7,2),"cue note",error));
    assert(notes.set(cue(8,2),"separate sequence",error));
    assert(notes.set(preset(0,7),"All preset",error));
    assert(notes.set(preset(4,7),"Color preset",error));
    assert(notes.size()==6&&notes.text(group)=="group info");
    auto original=notes;
    for(const std::string& bad:{std::string("abc\0def",7),std::string("bad\x1b"),std::string("bad\r"),
                                std::string("\xc0\xaf",2),std::string("\xed\xa0\x80",3),
                                std::string("\xf4\x90\x80\x80",4),std::string("\x80",1),
                                std::string("\xe2\x82",2),std::string(kMaxInfoNoteBytes+1,'x')}){
        assert(!notes.set(seq(7),bad,error)&&!error.empty()&&notes==original);
    }
    assert(!notes.set({K::Invalid,1,0},"x",error)&&notes==original);
    assert(notes.copy_note(cue(7,2),cue(7,3),false,error)&&notes.text(cue(7,3))=="cue note");
    assert(!notes.copy_note(seq(7),group,true,error));
    assert(!notes.copy_note(cue(7,2),cue(8,2),false,error));
    assert(notes.move_note(cue(7,3),cue(8,2),true,error));
    assert(!notes.contains(cue(7,3))&&notes.text(cue(8,2))=="cue note");
    assert(notes.erase_primary(K::Cue,7)==1);
    assert(notes.contains(seq(7))&&notes.contains(group)&&notes.contains(cue(8,2)));
    assert(notes.copy_note(cue(99,1),cue(8,2),true,error)&&!notes.contains(cue(8,2)));
    assert(notes.set(group,"",error)&&!notes.contains(group));
    std::size_t sum=0;for(auto& x:notes.notes())sum+=x.second.size();
    assert(notes.total_bytes()==sum);
    // Capacity and transactionality; no giant allocation on untrusted input.
    InfoNoteStore full;
    const std::string large(kMaxInfoNoteBytes,'z');
    for(std::size_t i=0;i<kMaxInfoTotalBytes/kMaxInfoNoteBytes;++i)
        assert(full.set(seq(int(i+1)),large,error));
    assert(full.total_bytes()==kMaxInfoTotalBytes);
    assert(!full.set(seq(9999),"another",error)&&!full.contains(seq(9999)));
    assert(full.move_note(seq(1),seq(9999),false,error)&&full.total_bytes()==kMaxInfoTotalBytes);
    assert(full.set(seq(9999),"small",error));
    assert(full.set(seq(1),"another",error));
    full.clear();assert(full.size()==0&&full.total_bytes()==0);
}

void own_codec(){
    InfoNoteStore source;std::string error;
    assert(source.set(seq(1),"quote \" and LF\ncue 9 10\ninfo-note fake 1 0 00\nПривет",error));
    assert(source.set(preset(0,4),"left\nright\tend",error));
    assert(source.set(cue(1,2),"second cue",error));
    std::ostringstream out;assert(write_info_notes(out,source,error));
    const auto encoded=out.str();
    assert(encoded.find("cue 9 10")==std::string::npos);
    assert(encoded.find("quote")==std::string::npos);
    std::size_t lines=0;InfoNoteStore loaded;
    std::istringstream input(encoded);std::string line;
    while(std::getline(input,line)){++lines;assert(read_info_note_record(line,loaded,error));}
    assert(lines==3&&loaded==source);
    std::ostringstream second;assert(write_info_notes(second,loaded,error)&&out.str()==second.str());
    auto before=loaded;
    for(const char* bad:{"info-note sequence 1 0 41","info-note bogus 1 0 41",
                         "info-note sequence 99 0 4","info-note sequence 99 0 ZZ",
                         "info-note cue 99 0 41","info-note preset -1 1 41",
                         "info-note sequence 99 1 41","info-note sequence 99 0 00",
                         "info-note sequence 99 0 c0af","info-note sequence 99 0 41 extra",
                         "cue 9 1","info-note sequence 99 0"}){
        assert(!read_info_note_record(bad,loaded,error)&&!error.empty()&&loaded==before);
    }
}

void links(){
    InfoWindowState s;InfoContext c{42,3,7,cue(11,2)};
    assert(resolve_info_target(s,c)==seq(42));
    s.link=InfoLink::CurrentCue;assert(resolve_info_target(s,c)==cue(42,3));
    s.link=InfoLink::NextCue;assert(resolve_info_target(s,c)==cue(42,7));
    s.link=InfoLink::LastGo;assert(resolve_info_target(s,c)==cue(11,2));
    c.last_go_object=InfoObjectKey{K::Macro,9,0};
    assert(!resolve_info_target(s,c));
    c.last_go_object=seq(11);assert(resolve_info_target(s,c)==seq(11));
    s.link=InfoLink::Selected;c.selected_sequence=0;
    assert(!resolve_info_target(s,c));
    s.link=InfoLink::CurrentCue;assert(!resolve_info_target(s,c));
    s.link=InfoLink::Selected;info_sync_target(s,seq(12));
    info_arm_pick(s);assert(s.pick_armed&&s.link==InfoLink::NotLinked&&s.manual_target==seq(12));
    assert(!info_accept_pick(s,{K::Invalid,2,0})&&s.pick_armed);
    assert(info_accept_pick(s,{K::Group,5,0})&&!s.pick_armed);
    assert((resolve_info_target(s,c)==InfoObjectKey{K::Group,5,0}));
    info_set_link(s,InfoLink::Selected);info_sync_target(s,std::nullopt);
    info_arm_pick(s);assert(!s.manual_target&&s.pick_armed);
    info_cancel_pick(s);assert(!s.pick_armed);
}

void geometry_and_editor(){
    InfoWindowLayout l=info_window_layout({15,22,600,200});
    assert(l.valid()&&l.title.h==32&&l.info.x==423&&l.link.x==519&&l.body.y==56);
    assert(l.vscroll.x==601&&l.hscroll.x==22);
    InfoWindowState s;InfoNoteStore notes;std::string error;
    const auto p=target(seq(1));info_sync_target(s,p.key);
    const auto hit=[&](Rect q){return info_window_hit(l,s,notes.text(*p.key),q.x+q.w/2,q.y+q.h/2);};
    assert(hit(l.info).kind==InfoHitKind::Pick);
    assert(hit(l.link).kind==InfoHitKind::Link);
    assert(hit(l.options_ball).kind==InfoHitKind::Options);
    assert(hit(l.vscroll).kind==InfoHitKind::VerticalScroll);
    assert(hit(l.hscroll).kind==InfoHitKind::HorizontalScroll);
    assert(hit(l.resize_grip).kind==InfoHitKind::Resize);
    assert(info_window_hit(l,s,"",0,0).kind==InfoHitKind::None);
    s.link_menu_open=true;
    for(std::size_t i=0;i<l.link_choices.size();++i){
        auto h=hit(l.link_choices[i]);assert(h.kind==InfoHitKind::LinkChoice&&h.link_choice==int(i));
    }
    s.link_menu_open=false;
    assert(info_focus_editor(s,notes,p,l,0));
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Insert,"aЖб").changed);
    assert(notes.text(*p.key)=="aЖб");
    const auto size=notes.text(*p.key).size();assert(size==5&&s.caret==5);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Left).consumed&&s.caret==3);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Backspace).changed&&notes.text(*p.key)=="aб"&&s.caret==1);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Right).consumed&&s.caret==3);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Enter).changed);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Insert,"next").changed);
    assert(notes.text(*p.key)=="aб\nnext");
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Home).consumed&&s.caret==4);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Up).consumed&&s.caret==0);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::SelectAll).consumed);
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Insert,"новая строка").changed);
    assert(notes.text(*p.key)=="новая строка");
    auto prior=notes;
    auto wrong=target(seq(2));
    auto r=info_edit_key(s,notes,wrong,l,InfoEditKey::Insert,"must not migrate");
    assert(r.consumed&&!r.ok&&notes==prior&&!s.editor_focused);
    auto native=p;native.notes_available=false;
    assert(!info_focus_editor(s,notes,native,l,0)&&notes==prior);
    s.pick_armed=true;assert(!info_focus_editor(s,notes,p,l,0));s.pick_armed=false;
    assert(info_focus_editor(s,notes,p,l,0));
    assert(info_edit_key(s,notes,p,l,InfoEditKey::Escape).consumed&&!s.editor_focused);
    // Actual multiline/horizontal scroll follows the content, not fake bars.
    std::string many;
    for(int i=0;i<90;++i)many+=std::string(200,'x')+"\n";
    assert(many.size()>kMaxInfoNoteBytes);many.resize(kMaxInfoNoteBytes-1);
    assert(notes.set(*p.key,many,error));
    info_scroll_to(s,l,notes.text(*p.key),InfoHitKind::VerticalScroll,1.0);
    info_scroll_to(s,l,notes.text(*p.key),InfoHitKind::HorizontalScroll,1.0);
    assert(s.scroll_row>0&&s.scroll_column>0);
    info_scroll(s,l,notes.text(*p.key),std::numeric_limits<int>::min(),std::numeric_limits<int>::min());
    assert(s.scroll_row==0&&s.scroll_column==0);
    for(auto bounds:{Rect{0,0,120,105},Rect{7,9,289,160},Rect{0,0,1920,1080}}){
        auto q=info_window_layout(bounds);assert(q.valid());
        for(auto r:{q.title,q.info,q.link,q.body,q.text,q.vscroll,q.hscroll,q.resize_grip})
            assert(r.empty()||(r.x>=bounds.x&&r.y>=bounds.y&&r.x+r.w<=bounds.x+bounds.w&&r.y+r.h<=bounds.y+bounds.h));
    }
    assert(!info_window_layout({0,0,30,30}).valid());
}

void genuine_pixels(){
    Theme t;t.set_reference_chrome(true);
    Surface a(680,250),b(680,250),c(680,250);a.clear(0x123456);b.clear(0x123456);c.clear(0x123456);
    auto layout=info_window_layout({20,20,600,200});InfoNoteStore notes;std::string error;
    InfoWindowState state;auto p=target(seq(4));info_sync_target(state,p.key);
    render_info_window(a,t,layout,state,p,notes);
    assert(notes.set(*p.key,"Привет\nReal note",error));
    render_info_window(b,t,layout,state,p,notes);
    bool different=false;
    for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){
        if(!layout.frame.contains(x,y))assert(a.at(x,y)==0x123456&&b.at(x,y)==0x123456);
        if(layout.text.contains(x,y)&&a.at(x,y)!=b.at(x,y))different=true;
    }
    assert(different); // actual authored text appears, not an inert empty panel
    info_arm_pick(state);render_info_window(c,t,layout,state,p,notes);bool red=false;
    for(int y=layout.text.y;y<layout.text.y+layout.text.h;++y)
        for(int x=layout.text.x;x<layout.text.x+layout.text.w;++x){
            auto px=c.at(x,y);if((px>>16)>180&&((px>>8)&255)<90&&(px&255)<90)red=true;
        }
    assert(red&&notes.text(*p.key)=="Привет\nReal note");
}
}
int main(){
    note_model();own_codec();links();geometry_and_editor();genuine_pixels();
    std::puts("Info note identity/UTF8/codec/link/edit/geometry/real pixels PASS");
}

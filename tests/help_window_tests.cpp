#include "gma2port/help_window.hpp"
#include <cassert>
#include <iostream>
#include <set>

using namespace gma2port;
namespace {
HelpWindowAction click(HelpWindowState& state,Rect frame,Rect r,int button=1){
    assert(!r.empty());return help_window_click(state,frame,r.x+r.w/2,r.y+r.h/2,button);
}
void reference_search(){
    const auto& topics=local_help_topics();std::set<std::string_view> ids;
    assert(topics.size()>=18);
    for(const auto& t:topics)assert(!t.id.empty()&&!t.section.empty()&&!t.title.empty()&&!t.body.empty()&&ids.insert(t.id).second);
    const auto results=local_help_search("tImEr clock");
    assert(std::find_if(results.begin(),results.end(),[&](std::size_t i){return topics[i].id=="effects";})!=results.end());
    assert(local_help_search("nonexistent synthetic phrase xyz").empty());
    HelpWindowState state;assert(state.settings.valid()&&state.settings.topic=="start");
    help_window_open_query(state,"Help Fixture");assert(state.settings.topic=="selection"&&!state.search_open);
    help_window_open_query(state,"Store /?");assert(state.settings.topic=="store");
    help_window_open_query(state,"Help \"Timer Clock\"");assert(state.search_open&&state.query=="Timer Clock");
    assert(state.settings.topic=="effects");
    help_window_open_query(state,"Help nonexistent synthetic phrase xyz");
    assert(state.search_open&&!state.notice.empty()); // no fabricated topic
    help_window_open_query(state,"Help");assert(state.settings.topic=="start"&&!state.search_open);
    assert(!HelpWindowSettings{"unknown-native-topic"}.valid());
    std::cout<<"ok: own local topic content, keyword/context aliases and case-insensitive exact multiword search, unknown query explicit\n";
}
void interaction(){
    HelpWindowState state;const Rect frame{9,12,700,400};
    auto l=help_window_layout(frame,state);assert(click(state,frame,l.toolbar[0]).ok&&state.search_focus);
    assert(help_window_edit_key(state,InfoEditKey::Insert,"executor").ok&&state.query=="executor");
    l=help_window_layout(frame,state);
    assert(help_window_edit_key(state,InfoEditKey::SelectAll).ok);
    assert(help_window_edit_key(state,InfoEditKey::Insert,"Timer clock").ok);
    assert(state.query=="Timer clock");
    assert(help_window_edit_key(state,InfoEditKey::Enter).ok&&!state.search_focus&&state.settings.topic=="effects");
    l=help_window_layout(frame,state);
    assert(click(state,frame,l.toolbar[4]).ok&&state.settings.topic=="start");
    assert(click(state,frame,l.toolbar[5]).ok&&state.settings.topic=="effects");
    assert(click(state,frame,l.toolbar[3]).ok&&state.settings.topic=="layout");
    assert(click(state,frame,l.toolbar[2]).ok&&state.settings.topic=="effects");
    l=help_window_layout(frame,state);
    assert(click(state,frame,l.search_close).ok&&!state.search_open&&state.query.empty());
    l=help_window_layout(frame,state);
    const auto old=state.tree_scroll;
    assert(click(state,frame,l.tree_down).ok&&state.tree_scroll>=old);
    assert(click(state,frame,l.toolbar[0]).ok&&state.search_focus);
    assert(help_window_edit_key(state,InfoEditKey::Insert,"abc").ok);
    assert(help_window_edit_key(state,InfoEditKey::Left).ok&&state.caret==2);
    assert(help_window_edit_key(state,InfoEditKey::Backspace).ok&&state.query=="ac");
    assert(help_window_edit_key(state,InfoEditKey::Delete).ok&&state.query=="a");
    const auto before=state.query;
    assert(!help_window_edit_key(state,InfoEditKey::Insert,std::string(200,'x')).ok&&state.query==before);
    assert(help_window_edit_key(state,InfoEditKey::Escape).ok&&!state.search_focus&&!state.search_open);
    assert(!help_window_edit_key(state,InfoEditKey::Insert,"not captured").consumed);
    const auto saved=state.settings;help_window_cancel_transient(state);
    assert(state.settings==saved&&state.history.empty()&&state.query.empty());
    Theme t;
    for(Rect pane:{Rect{10,12,700,400},Rect{7,9,180,90},Rect{2,3,35,20}})for(bool search:{false,true}){
        state.search_open=search;state.search_focus=search;state.query=search?"fixture":"";
        Surface s(pane.w+30,pane.h+30);s.clear(0x123456);
        render_help_window(s,t,pane,state);
        for(int y=0;y<s.height();++y)for(int x=0;x<s.width();++x)if(!pane.contains(x,y))assert(s.at(x,y)==0x123456);
        assert(!help_window_click(state,pane,0,0,1).consumed);
    }
    std::cout<<"ok: actual navigation history, topic search editing/bounds, independent persistent topic and clipped rendering\n";
}
}
int main(){reference_search();interaction();std::cout<<"all Help window tests passed\n";}

#include "gma2port/timecode_store.hpp"
#include "gma2port/timecode_store_io.hpp"
#include <sstream>
#include <cassert>
#include <iostream>
using namespace gma2port;
int main(){TimecodeStore t;assert(t.objects().empty()&&t.selected()==0&&t.selected_slot()==1);
    for(unsigned n=1;n<=8;++n)assert(t.clock(n)&&!t.clock(n)->generated&&t.clock(n)->tick==0);
    assert(!t.clock(9)&&timecode_text(372345)=="1:02:03.45"&&!t.play(1).ok);
    assert(t.store(2,"Synthetic Timecode").ok&&t.select(2).ok&&!t.store(2,"Other").ok);
    TimecodeEvent a{0,1,1,TimecodeAction::Go,0,0};TimecodeEvent b{10,1,101,TimecodeAction::Fader,0,0.5};TimecodeEvent c{20,289,220,TimecodeAction::Goto,2,0};
    assert(t.author(2,TimecodeSource::Internal,0,20,{a,b,c}).ok);
    std::vector<TimecodeEvent> sent;auto dispatch=[&](const auto&e){sent.push_back(e);return TimecodeResult{true,{}};};
    t.advance(100,dispatch);assert(sent.empty());assert(t.play(2).ok);t.advance(1,dispatch);assert(sent.size()==1&&sent[0]==a);assert(t.pause(2).ok);t.advance(8,dispatch);assert(sent.size()==1);assert(t.play(2).ok);t.advance(9,dispatch);assert(sent.size()==2&&sent.back()==b);t.advance(10,dispatch);assert(sent.size()==3&&sent.back()==c&&t.runtime(2)->transport==TimecodeTransport::Paused);assert(t.stop(2).ok);
    assert(t.seek(2,15).ok&&t.play(2).ok);t.advance(5,dispatch);assert(sent.size()==4&&sent.back()==c);assert(t.stop(2).ok);
    assert(t.copy(2,9).ok&&t.label(9,"Copy").ok);assert(t.author(9,TimecodeSource::FixedSlot,3,20,{a,b,c}).ok);assert(!t.play(9).ok);
    assert(t.start_clock(3).ok&&t.play(9).ok);t.advance(1,dispatch);assert(sent.size()==5);assert(t.pause(9).ok&&t.play(9).ok);t.advance(1,dispatch);assert(sent.size()==5);assert(!t.seek_clock(3,18).ok);assert(t.stop_clock(3).ok);t.advance(100,dispatch);assert(t.runtime(9)->transport==TimecodeTransport::Paused&&sent.size()==5);assert(t.stop(9).ok);
    assert(t.store(4,"Record").ok&&t.record(4).ok&&t.record_event(a).ok);t.advance(30,dispatch);assert(t.record_event(b).ok&&t.stop(4).ok);assert(t.find(4)->duration==30&&t.find(4)->events[1].tick==30&&sent.size()==5);assert(t.play(4).ok);t.advance(1,[](const auto&){return TimecodeResult{false,"Refused"};});assert(t.runtime(4)->transport==TimecodeTransport::Stopped&&t.runtime(4)->error=="Refused");
    auto objs=t.objects();TimecodeObject native;native.slot=100;native.native=true;native.events_known=false;objs.emplace(100,native);assert(t.restore(objs,true,100).ok&&!t.play(100).ok&&!t.erase(100).ok&&!t.copy(100,99).ok);assert(t.runtime(2)->transport==TimecodeTransport::Stopped&&!t.clock(3)->generated);assert(t.erase(9).ok);
    std::stringstream stream;std::string error;assert(t.start_clock(1).ok&&write_timecode_store(stream,t,error));stream<<"next own-show record\n";
    TimecodeStore reload;assert(read_timecode_store(stream,reload,error)&&reload.selected()==100&&reload.find(2)->events==t.find(2)->events&&!reload.clock(1)->generated&&reload.runtime(2)->transport==TimecodeTransport::Stopped);std::string trailing;assert(std::getline(stream,trailing)&&trailing=="next own-show record");
    std::stringstream malformed("TIMECODE_STORE 1 1 1 1 1\ntimecode 1 \"bad\" 0 1 0 0 1 1\nevent 0 1 31 0 0 0\nEND_TIMECODE_STORE\n");assert(!read_timecode_store(malformed,reload,error)&&reload.selected()==100&&reload.find(100));
    auto invalid=objs;invalid.at(2).events[0].executor=31;assert(!t.restore(invalid,true).ok&&t.find(100));
    assert(t.restore({},false).ok&&!t.store(1,"Unknown").ok);std::cout<<"Local Timecode authored event playback, recording, slot clock, no implicit output and native unknown guard PASS\n";
}

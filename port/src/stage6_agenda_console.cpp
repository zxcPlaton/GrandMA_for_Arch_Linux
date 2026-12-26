#include "gma2port/console.hpp"
#include "gma2port/stage6_show_state.hpp"
#include "gma2port/timecode_console.hpp"
#include <cstdio>
#include <exception>
#include <string_view>

namespace gma2port {
namespace {
// Scheduled and explicit Agenda Test actions use the existing exact typed
// physical executor route. Never pass an imported CMD body to the parser,
// never guess a native button function, and never directly emit a frame.
TimecodeResult dispatch_agenda_typed(Console& console,ExecutorBank* bank,Programmer& programmer,const TimecodeEvent& event){
    if(!bank)return {false,"Agenda has no active executor bank"};
    try{
        auto result=dispatch_timecode_event(console,*bank,programmer,event);
        constexpr std::string_view prefix="Local Timecode: ";
        if(result.message.starts_with(prefix))result.message.erase(0,prefix.size());
        return result;
    }catch(const std::exception&){return {false,"Agenda typed executor action failed"};}
}
// Agenda playback is not manual Timecode recording. Preserve any outer
// dispatcher guard rather than altering unrelated transport state.
struct PlaybackDispatchGuard {
    bool& flag;bool previous;
    explicit PlaybackDispatchGuard(bool& b):flag(b),previous(b){flag=true;}
    ~PlaybackDispatchGuard(){flag=previous;}
};
}
void Console::advance_agenda(AgendaClock now,Programmer& programmer){
    if(!stage6_.agenda_media.needs_tick())return;
    PlaybackDispatchGuard guard(timecode_dispatching_);
    stage6_.agenda_media.observe(now,[&](const TimecodeEvent& e){
        const auto result=dispatch_agenda_typed(*this,executors_,programmer,e);
        std::fprintf(stderr,"agenda-event: page=%u executor=%u action=%d ok=%d\n",
                     e.page,e.executor,static_cast<int>(e.action),result.ok?1:0);
        if(result.ok){last_message_="Agenda: "+result.message;dirty_=true;}
        return result;
    });
    const auto& agenda=stage6_.agenda_media.agenda();
    if(!agenda.running()&&!agenda.diagnostic().empty()){
        last_message_=agenda.diagnostic();dirty_=true;
        std::fprintf(stderr,"agenda: stopped on refused typed action\n");
    }
}
Console::Result Console::agenda_test(unsigned slot,Programmer& programmer){
    PlaybackDispatchGuard guard(timecode_dispatching_);
    const auto result=stage6_.agenda_media.test(slot,[&](const TimecodeEvent& e){
        const auto typed=dispatch_agenda_typed(*this,executors_,programmer,e);
        std::fprintf(stderr,"agenda-test: slot=%u page=%u executor=%u action=%d ok=%d\n",
                     slot,e.page,e.executor,static_cast<int>(e.action),typed.ok?1:0);
        return typed;
    });
    last_message_="Agenda Test: "+result.message;
    if(result.ok)dirty_=true;
    return {result.ok,last_message_};
}
} // namespace gma2port

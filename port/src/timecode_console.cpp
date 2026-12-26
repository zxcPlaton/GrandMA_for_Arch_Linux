#include "gma2port/timecode_console.hpp"
#include <cmath>
#include <limits>
#include <utility>
namespace gma2port {
namespace {
TimecodeResult error(std::string why){return {false,"Local Timecode: "+std::move(why)};}
TimecodeResult result(Console::Result r){return {r.ok,"Local Timecode: "+std::move(r.message)};}
bool physical_number(int n){
    return (n>=1&&n<=30)||(n>=101&&n<=130)||(n>=201&&n<=220);
}
bool resolved(const ExecutorBank& bank,std::size_t index){
    if(!bank.physical_addressing()||index>=bank.size()||
       index>=static_cast<std::size_t>(std::numeric_limits<int>::max()))return false;
    const auto& e=bank.executors()[index];
    if(e.number!=static_cast<int>(index+1)||e.sequence<=0)return false;
    if(e.native_record_present){
        // NativePhysical has independently verified positional assignment
        // identity. A typed operator-authored local action does NOT depend
        // on native_controls_verified, but cannot execute an opaque target.
        if(bank.addressing()!=ExecutorAddressing::NativePhysical||!e.native_occupied||e.native_target_class!=93)return false;
    }else if(e.native_occupied||e.native_target_class||e.native_target_id)return false;
    return true;
}
bool shared_flash(const ExecutorBank& bank,int sequence){
    // A held Flash owns the shared sequence's effective master. Recording
    // or playing a Fader while that unsupported transient exists would
    // otherwise store a value whose immediate playback has another effect.
    for(std::size_t i=0;i<bank.size();++i)
        if(bank.sequence_of(i)==sequence&&bank.flashing(i))return true;
    return false;
}
std::optional<TimecodeEvent> address(const ExecutorBank& bank,std::size_t slot,TimecodeAction action){
    if(!resolved(bank,slot))return {};
    const auto page=slot/ExecutorBank::kPhysicalPageSize;
    const int printed=static_cast<int>(slot%ExecutorBank::kPhysicalPageSize)+1;
    if(page>=999||!physical_number(printed)||bank.display_slot(page,printed)!=slot)return {};
    return TimecodeEvent{0,static_cast<unsigned>(page+1),static_cast<unsigned>(printed),action,0,0.};
}
}
TimecodeResult dispatch_timecode_event(Console& console,ExecutorBank& bank,Programmer& programmer,
                                       const TimecodeEvent& event){
    if(console.executors()!=&bank)return error("executor bank is not the active Console bank");
    if(!valid_timecode_event(event))return error("invalid typed event");
    if(!bank.physical_addressing())return error("physical executor namespace unavailable in this show");
    const auto slot=bank.display_slot(static_cast<std::size_t>(event.page-1),static_cast<int>(event.executor));
    if(!slot)return error("physical page/executor unavailable");
    if(!resolved(bank,*slot))return error("executor has no verified assigned sequence");
    const int seq=bank.sequence_of(*slot);
    // Never call a generic key press: an explicit Go is a Go even if an
    // authored button is Flash or an imported button function is unknown.
    switch(event.action){
        case TimecodeAction::Go:return result(console.executor_action(*slot,ButtonFunction::Go));
        case TimecodeAction::GoBack:return result(console.executor_action(*slot,ButtonFunction::GoBack));
        case TimecodeAction::Off:return result(console.executor_action(*slot,ButtonFunction::Off));
        case TimecodeAction::Pause:return result(console.executor_action(*slot,ButtonFunction::Pause,-1));
        case TimecodeAction::Goto:{
            if(!console.find_cue(seq,event.cue))return error("cue missing from the assigned sequence");
            // Goto's public typed Console route retains actual executor
            // identity, master and Last-Go bookkeeping. Address resolution
            // above came ONLY from display_slot. Convert that exact index to
            // the existing typed command number and prove its round trip.
            const int number=bank.command_number(*slot);
            if(number<=0||bank.command_slot(number)!=*slot)return error("executor address cannot be represented");
            Command cmd;cmd.kind=CommandKind::Goto;
            cmd.target.kind=ObjectKind::Cue;cmd.target.ranges.push_back({event.cue,event.cue});
            cmd.executor.kind=ObjectKind::Executor;cmd.executor.ranges.push_back({number,number});
            return result(console.apply(cmd,programmer));
        }
        case TimecodeAction::Fader:{
            if(event.executor>30)return error("Fader event requires physical fader 1–30");
            if(shared_flash(bank,seq))return error("Fader event refused during shared Flash");
            bank.set_fader(*slot,event.fader);
            console.set_sequence_master(seq,bank.fader(*slot));
            return {true,"Local Timecode: Executor "+std::to_string(event.page)+"."+std::to_string(event.executor)+" fader changed"};
        }
    }
    return error("unsupported typed event");
}
std::optional<TimecodeEvent> timecode_record_button(const ExecutorBank& bank,std::size_t slot,
                                                 ButtonFunction function,bool succeeded,int switch_state){
    if(!succeeded||switch_state==0||(switch_state!=-1&&switch_state!=1))return {};
    TimecodeAction action;
    switch(function){
        case ButtonFunction::Go:action=TimecodeAction::Go;break;
        case ButtonFunction::GoBack:action=TimecodeAction::GoBack;break;
        case ButtonFunction::Off:action=TimecodeAction::Off;break;
        case ButtonFunction::Pause:
            if(switch_state!=-1)return {}; // current event grammar is a physical Pause toggle
            action=TimecodeAction::Pause;break;
        case ButtonFunction::Flash:case ButtonFunction::Toggle:return {};
        default:return {};
    }
    auto e=address(bank,slot,action);
    if(!e||!valid_timecode_event(*e))return {};
    return e;
}
std::optional<TimecodeEvent> timecode_record_goto(const ExecutorBank& bank,std::size_t slot,
                                                int cue,bool succeeded,bool snap){
    if(!succeeded||snap)return {};
    auto e=address(bank,slot,TimecodeAction::Goto);
    if(!e)return {};
    e->cue=cue;
    return valid_timecode_event(*e)?e:std::nullopt;
}
std::optional<TimecodeEvent> timecode_record_fader(const ExecutorBank& bank,std::size_t slot,
                                                 double level,bool succeeded){
    if(!succeeded||!std::isfinite(level))return {};
    auto e=address(bank,slot,TimecodeAction::Fader);
    if(!e||e->executor>30||shared_flash(bank,bank.sequence_of(slot)))return {};
    // The local handler has already applied this exact authored value. Do
    // not silently record a clamped, rejected or virtual Flash level.
    if(std::abs(bank.authored_fader(slot)-level)>1e-9)return {};
    e->fader=level;
    return valid_timecode_event(*e)?e:std::nullopt;
}
} // namespace gma2port


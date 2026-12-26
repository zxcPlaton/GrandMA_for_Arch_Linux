#pragma once
#include "gma2/container.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {
// An independent local timecode clock and typed executor event model. Native
// imported event bodies are deliberately not executed or fabricated. Incoming
// SMPTE/MTC and network distribution require a real decoder/session; no local
// test starts an external signal or output sink.
enum class TimecodeAction { Go, GoBack, Off, Pause, Goto, Fader };
struct TimecodeEvent {
    std::int64_t tick=0; // 1/100 s; display can be changed independently
    unsigned page=1,executor=1;
    TimecodeAction action=TimecodeAction::Go;
    int cue=0;
    double fader=0;
    bool operator==(const TimecodeEvent&)const=default;
};
enum class TimecodeSource { Internal, SelectedSlot, FixedSlot };
enum class TimecodeTransport { Stopped, Playing, Paused, Recording };
struct TimecodeObject {
    unsigned slot=0;
    std::string name;
    bool native=false,events_known=true;
    TimecodeSource source=TimecodeSource::Internal;
    unsigned source_slot=0;
    std::int64_t duration=0;
    std::vector<TimecodeEvent> events;
    bool operator==(const TimecodeObject&)const=default;
};
struct TimecodeRuntime {
    TimecodeTransport transport=TimecodeTransport::Stopped;
    std::int64_t tick=0;
    std::size_t next_event=0;
    std::string error;
};
struct TimecodeSlotClock {
    bool generated=false;
    std::int64_t tick=0;
};
struct TimecodeResult {bool ok=false;std::string message;};
struct NativeTimecodePool {
    enum class State { Missing, Unsupported, Corrupt, Ok } state=State::Missing;
    std::map<unsigned,TimecodeObject> objects;
    std::string diagnostic;
};
[[nodiscard]] NativeTimecodePool decode_native_timecode_pool(const gma2::Container& source);
[[nodiscard]] bool valid_timecode_event(const TimecodeEvent&);
[[nodiscard]] std::string timecode_text(std::int64_t tick);

class TimecodeStore {
public:
    static constexpr unsigned max_objects=1000,slot_count=8;
    static constexpr std::int64_t max_tick=100LL*60*60*24;
    [[nodiscard]] const std::map<unsigned,TimecodeObject>& objects()const{return objects_;}
    [[nodiscard]] const TimecodeObject* find(unsigned slot)const;
    [[nodiscard]] unsigned selected()const{return selected_;}
    [[nodiscard]] unsigned selected_slot()const{return selected_clock_;}
    [[nodiscard]] const TimecodeRuntime* runtime(unsigned slot)const;
    [[nodiscard]] const TimecodeSlotClock* clock(unsigned slot)const;
    [[nodiscard]] bool native_pool_complete()const{return native_pool_complete_;}
    void reset();
    [[nodiscard]] TimecodeResult restore(std::map<unsigned,TimecodeObject>,bool pool_complete,unsigned selected=0,unsigned selected_clock=1);
    [[nodiscard]] TimecodeResult store(unsigned slot,std::string name);
    [[nodiscard]] TimecodeResult select(unsigned slot);
    [[nodiscard]] TimecodeResult label(unsigned slot,std::string name);
    [[nodiscard]] TimecodeResult erase(unsigned slot);
    [[nodiscard]] TimecodeResult copy(unsigned from,unsigned to);
    [[nodiscard]] TimecodeResult author(unsigned slot,TimecodeSource source,unsigned fixed_slot,std::int64_t duration,std::vector<TimecodeEvent> events);
    [[nodiscard]] TimecodeResult select_clock(unsigned slot);
    [[nodiscard]] TimecodeResult start_clock(unsigned slot);
    [[nodiscard]] TimecodeResult stop_clock(unsigned slot);
    [[nodiscard]] TimecodeResult seek_clock(unsigned slot,std::int64_t tick);
    [[nodiscard]] TimecodeResult play(unsigned slot);
    [[nodiscard]] TimecodeResult pause(unsigned slot);
    [[nodiscard]] TimecodeResult stop(unsigned slot);
    [[nodiscard]] TimecodeResult seek(unsigned slot,std::int64_t tick);
    [[nodiscard]] TimecodeResult record(unsigned slot);
    // Record ONLY already successful, explicitly authored physical executor
    // actions. Imported cue commands and other scripts are not replayed here.
    [[nodiscard]] TimecodeResult record_event(TimecodeEvent event);
    // Injected monotonic positive centiseconds. Executes structured actions via
    // the same caller dispatcher as hardware; a failed action stops that show.
    // A disconnected external clock is not silently replaced by internal time.
    using Dispatch=std::function<TimecodeResult(const TimecodeEvent&)>;
    void advance(std::int64_t delta,const Dispatch& dispatch);
private:
    bool editable(unsigned slot)const;
    [[nodiscard]] unsigned source_clock(const TimecodeObject&)const;
    std::map<unsigned,TimecodeObject> objects_;
    std::map<unsigned,TimecodeRuntime> runtime_;
    std::array<TimecodeSlotClock,slot_count> clocks_{};
    unsigned selected_=0,selected_clock_=1;
    bool native_pool_complete_=true;
};
}

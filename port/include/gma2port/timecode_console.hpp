#pragma once
#include "gma2port/console.hpp"
#include "gma2port/timecode_store.hpp"
#include <cstddef>
#include <optional>

namespace gma2port {
// Exact typed local playback. The event names a physical page and printed
// executor, never a packed legacy index, arbitrary script, or a native
// button-function guess. This only changes the existing Console model; its
// already configured output loop remains the caller's responsibility.
[[nodiscard]] TimecodeResult dispatch_timecode_event(Console&,ExecutorBank&,Programmer&,
                                                     const TimecodeEvent&);
// Recording helpers must be called only after the actual manual action
// succeeded. The supplied function is the one the operator really invoked
// in the local port, not inferred from unverified native record fields.
// Returned tick=0 is a placeholder for TimecodeStore::record_event's clock.
// Unsupported switch/snap modes, Flash/Toggle/release and unavailable
// positions are refused instead of recording a different action.
[[nodiscard]] std::optional<TimecodeEvent> timecode_record_button(const ExecutorBank&,std::size_t actual_slot,
                                               ButtonFunction actual_function,bool succeeded,int switch_state=-1);
[[nodiscard]] std::optional<TimecodeEvent> timecode_record_goto(const ExecutorBank&,std::size_t actual_slot,
                                                int cue,bool succeeded,bool snap=false);
[[nodiscard]] std::optional<TimecodeEvent> timecode_record_fader(const ExecutorBank&,std::size_t actual_slot,
                                                 double level,bool succeeded);
} // namespace gma2port


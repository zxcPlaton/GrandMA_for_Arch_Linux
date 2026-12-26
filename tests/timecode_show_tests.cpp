#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>
using namespace gma2port;
int main(){
  Console c;Programmer p;ExecutorBank bank;bank.new_show();c.set_executors(&bank);
  assert(bank.assign_sequence(0,2));
  StoredCue cue;cue.sequence=2;cue.number=1;cue.values[1]=40;c.put_cue(cue);cue.number=2;cue.values[1]=80;c.put_cue(cue);
  auto& t=c.timecode_store();assert(t.store(3,"Synthetic recording").ok&&t.select(3).ok);
  c.advance_timecode(0,p);assert(t.record(3).ok);
  assert(c.executor_action(0,ButtonFunction::Go).ok);c.advance_timecode(.1,p);
  bank.set_fader(0,.5);c.set_sequence_master(2,bank.fader(0));c.record_timecode_fader(0);
  assert(c.apply(parse_command("Goto Cue 2 Executor 1"),p).ok);
  c.advance_timecode(.2,p);assert(t.stop(3).ok&&t.find(3)->events.size()==3);
  const auto events=t.find(3)->events;assert(events[0].action==TimecodeAction::Go&&events[1].action==TimecodeAction::Fader&&events[1].fader==.5&&events[2].action==TimecodeAction::Goto&&events[2].cue==2);
  assert(t.select_clock(3).ok&&t.start_clock(3).ok);
  const auto path=(std::filesystem::temp_directory_path()/("gma2port-timecode-"+std::to_string(getpid())+".show")).string();
  assert(c.apply(parse_command("Save "+path),p).ok);SavedShow saved;std::string error;assert(load_show(path,saved,error));assert(saved.timecodes&&saved.timecodes->find(3)->events==events&&saved.timecodes->selected_slot()==3&&!saved.timecodes->clock(3)->generated);
  assert(c.apply(parse_command("Load "+path),p).ok&&c.timecode_store().find(3)->events==events&&c.timecode_store().runtime(3)->transport==TimecodeTransport::Stopped&&!c.timecode_store().clock(3)->generated);
  c.advance_timecode(10,p);assert(c.timecode_store().play(3).ok);c.advance_timecode(10.03,p);assert(c.current_cue_of(2)==1);c.advance_timecode(10.15,p);assert(c.current_cue_of(2)==2&&bank.fader(0)==.5);
  c.advance_timecode(10.3,p);assert(c.timecode_store().runtime(3)->transport==TimecodeTransport::Paused);
  assert(c.timecode_store().stop(3).ok&&c.timecode_store().play(3).ok);c.advance_timecode(20,p);assert(c.timecode_store().runtime(3)->transport==TimecodeTransport::Paused&&c.frames_sent()==0);
  std::filesystem::remove(path);
  c.set_source_show("Synthetic source.show.gz");assert(!c.timecode_store().native_pool_complete()&&!c.timecode_store().store(1,"Cannot guess").ok);
  std::cout<<"Actual Console Timecode record/play/save/load, paused clock discontinuity and native unavailable guard PASS\n";
}

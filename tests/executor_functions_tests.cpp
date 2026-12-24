#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include "gma2port/command_dialogs.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <unistd.h>

namespace {
using namespace gma2port;
struct Desk {
  Console c;
  Programmer p;
  ExecutorBank bank;
  Desk() {
    bank.assign_sequences({"Front", "Auxiliary", "Third"});
    c.set_executors(&bank);
    c.tick(0, false);
  }
  void run(const std::string& line) {
    auto command = parse_command(line);
    if (!command.error.empty())
      std::cerr << "Parse " << line << ": " << command.error << "\n";
    assert(command.error.empty());
    const auto pr = p.apply(command);
    const auto result = c.apply(command, p);
    const bool success = result.message.empty() ? pr.ok : result.ok;
    if (!success)
      std::cerr << "Failed " << line << ": " << result.message << "\n";
    assert(success);
  }
  int channel(int address) const {
    return c.dmx_frame(1)[static_cast<std::size_t>(address - 1)];
  }
  void put(int seq, int n, int address, double level, double fade = 0, double delay = 0,
           CueTrigger trigger = CueTrigger::Go, double trigger_time = 0, bool block = false) {
    StoredCue cue;
    cue.sequence = seq; cue.number = n;
    cue.channels[address] = level;
    cue.timing.fade = fade; cue.timing.delay = delay;
    cue.timing.trigger = trigger;
    if (trigger != CueTrigger::Go)
      cue.timing.trigger_time = trigger_time;
    cue.block = block;
    c.put_cue(cue);
  }
};

void tracking_order_and_keys() {
  Desk d;
  d.put(1, 9, 2, 60);
  d.put(1, 2, 1, 80); // deliberately inserted out of cue order
  d.put(1, 30, 3, 100, 0, 0, CueTrigger::Go, 0, true);
  d.run("Go Executor 201");
  d.c.tick(0, false);
  assert(d.c.current_cue_of(1) == 2 && d.channel(1) == 204 && d.channel(2) == 0);
  d.run("Go Executor 201");
  d.c.tick(1, false);
  assert(d.c.current_cue_of(1) == 9 && d.channel(1) == 204 && d.channel(2) == 153);
  d.run("Assign GoBack Executor 201");
  assert(d.c.press_executor(0, true).ok);
  d.c.tick(2, false);
  assert(d.c.current_cue_of(1) == 2 && d.channel(2) == 0);
  d.run("Goto Cue 30 Executor 201");
  d.c.tick(3, false);
  assert(d.channel(1) == 0 && d.channel(2) == 0 && d.channel(3) == 255);
  d.run("Off Executor 201");
  d.run("Goto Cue 9 Executor 201");
  d.c.tick(4, false);
  assert(d.channel(1) == 204 && d.channel(2) == 153 && d.channel(3) == 0);
  d.run("Preview Cue 9");
  assert(d.c.preview_channels().at(1) == 80 && d.c.preview_channels().at(2) == 60 &&
         !d.c.preview_channels().count(3));
  d.run("Top Executor 201");
  d.c.tick(5, false);
  assert(d.c.current_cue_of(1) == 2);
  std::cout << "ok: sparse sequence navigation, backwards tracking, own-format Block and preview\n";
}

void pause_and_follow() {
  Desk d;
  d.put(1, 3, 1, 100, 2, 1);
  d.put(1, 20, 1, 20, 0, 0, CueTrigger::Follow, 1);
  d.put(2, 5, 2, 100, 4);
  d.run("Go Executor 201");
  d.run("Go Executor 202");
  d.c.tick(.5, false);
  assert(d.channel(1) == 0);
  d.run("Assign Pause Executor 201");
  assert(d.c.press_executor(0, true).ok && d.c.sequence_paused(1));
  d.c.tick(4.5, false);
  assert(d.channel(1) == 0 && d.channel(2) == 255 && d.c.current_cue_of(1) == 3);
  assert(!d.c.trigger_pending());
  d.run("Pause Off Executor 201");
  d.c.tick(5.5, false); // 4 seconds pause -> logical t=1.5
  assert(std::abs(d.channel(1) - 64) <= 1);
  d.run("Pause On Sequence 1");
  d.c.tick(7.5, false);
  assert(std::abs(d.channel(1) - 64) <= 1);
  d.run("Pause Off Sequence 1");
  d.c.tick(9.0, false); // logical t=3
  assert(d.channel(1) == 255 && d.c.current_cue_of(1) == 3);
  d.c.tick(10.0, false); // logical t=4: Follow after first finished plus 1 s
  assert(d.c.current_cue_of(1) == 20 && d.channel(1) == 51);
  std::cout << "ok: pause freezes delay, fade and sparse Follow; unrelated executor continues\n";
}

void flash_and_toggle() {
  Desk d;
  d.put(1, 9, 1, 100, 4, 2);
  d.put(1, 30, 1, 20, 0, 0, CueTrigger::Time, 1);
  d.put(2, 1, 2, 100);
  d.bank.set_fader(0, .35);
  d.run("Go Executor 202");
  d.run("Assign Flash Executor 201");
  assert(d.c.press_executor(0, true).ok);
  d.c.tick(0, false);
  assert(d.channel(1) == 255 && d.channel(2) == 255 && d.bank.flashing(0));
  d.c.tick(2, false); // held Flash from Off never triggers a later cue
  assert(d.c.current_cue_of(1) == 9 && d.channel(1) == 255);
  assert(d.c.press_executor(0, false).ok);
  d.c.tick(2, false);
  assert(d.channel(1) == 0 && d.channel(2) == 255 && !d.c.sequence_active(1));
  assert(d.bank.fader(0) == .35);
  // A Flash on an already-running sequence restores exactly the authored master.
  d.put(1, 9, 1, 100); d.put(1, 30, 1, 20);
  d.run("Go Executor 201");
  d.c.tick(3, false);
  assert(std::abs(d.channel(1) - 89) <= 1);
  d.run("Flash On Executor 201");
  d.c.tick(3, false);
  assert(d.channel(1) == 255);
  d.bank.set_fader(0, .5);
  d.c.set_sequence_master(1, d.bank.fader(0)); // GUI fader motion while held
  d.run("Flash Off Executor 201");
  d.c.tick(4, false);
  assert(std::abs(d.channel(1) - 128) <= 1 && d.c.sequence_active(1));
  d.run("Assign Toggle Executor 201");
  assert(d.c.press_executor(0, true).ok);
  d.c.tick(4, false);
  assert(d.channel(1) == 0 && d.channel(2) == 255);
  assert(d.c.press_executor(0, true).ok);
  d.c.tick(5, false);
  assert(d.c.current_cue_of(1) == 9 && std::abs(d.channel(1) - 128) <= 1);
  d.run("Assign Off Executor 201");
  assert(d.c.press_executor(0, true).ok);
  d.c.tick(5, false);
  assert(!d.c.sequence_active(1) && d.channel(2) == 255);
  std::cout << "ok: Flash from Off is zero time and temporary; active Flash restores master; Toggle/Off isolate sequences\n";
}

void persistence_and_dialog() {
  Desk d;
  d.put(1, 3, 1, 100);
  d.run("Assign GoBack Executor 201");
  d.run("Assign Pause Executor 202");
  d.run("Copy Executor 201 At Executor 203");
  assert(d.bank.executors()[2].button_function == ButtonFunction::GoBack);
  d.run("Assign Empty Executor 203");
  assert(d.bank.sequence_of(2) == 0);
  const auto rows = dialog_rows(DialogKind::Assign, &d.c, &d.p, {}, {}, AssignType::Sequence, 0);
  bool found = false;
  for (const auto& row : rows)
    if (row.button_function == ButtonFunction::GoBack && row.selected)
      found = true;
  assert(found);
  char pattern[] = "/tmp/gma2port-exec-functions-XXXXXX";
  const auto dir = ::mkdtemp(pattern);
  assert(dir);
  const auto file = std::string(dir) + "/show";
  d.run("Save " + file);
  Desk fresh;
  fresh.run("Load " + file);
  assert(fresh.bank.executors()[0].button_function == ButtonFunction::GoBack);
  assert(fresh.bank.executors()[1].button_function == ButtonFunction::Pause);
  assert(fresh.bank.sequence_of(2) == 0);
  std::filesystem::remove_all(dir);
  std::cout << "ok: key assignment persists in own show and is exposed by the Assign Menu model\n";
}
} // namespace

int main() {
  tracking_order_and_keys();
  pause_and_follow();
  flash_and_toggle();
  persistence_and_dialog();
}

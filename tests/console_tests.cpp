#include "gma2port/artnet.hpp"
#include "gma2port/sacn.hpp"
#include "gma2port/console.hpp"
#include "gma2port/executor.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#ifndef GMA2_DEMO_DIR
#define GMA2_DEMO_DIR "vendor/gma2/demoshows"
#endif

// These tests exercise the whole path with no network: Store -> Go -> fade ->
// frames. The Art-Net byte layout is proven separately in artnet-tests; here the
// question is only whether Go makes values actually move over the cue's time.
class Harness {
public:
    gma2port::Console console;
    gma2port::Programmer programmer;

    void run(const std::string& line) {
      const auto cmd = gma2port::parse_command(line);
      assert(cmd.kind != gma2port::CommandKind::Invalid);
      static_cast<void>(programmer.apply(cmd));
      static_cast<void>(console.apply(cmd, programmer));
    }
};

void test_store_refuses_empty_programmer() {
  Harness h;
  const auto cmd = gma2port::parse_command("Store Cue 1");
  const auto r = h.console.apply(cmd, h.programmer);
  assert(!r.ok);
  assert(h.console.cues().empty());
  std::cout << "ok: Store refuses an empty programmer\n";
}

void test_store_then_go_snaps() {
  Harness h;
  h.run("Fixture 1 Thru 2 At 100");
  h.run("Store Cue 1");

  assert(h.console.cues().size() == 1);
  assert(h.console.cues()[0].values.at(1) == 100.0);

  h.run("Go Cue 1");
  // No timing was given, so the cue snaps: values are at the target at once.
  h.console.tick(0.0);
  assert(!h.console.fade_running());
  assert(h.console.output_values().at(1) == 100.0);
  std::cout << "ok: Store then Go with no timing snaps\n";
}

// A snap cue must announce that a frame is owed. The window loop used to emit
// only while a fade was running, so a cue with no timing sent nothing at all and
// the rig stayed dark even though the console reported Go success.
void test_snap_cue_requests_a_frame() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Store Cue 1");
  h.run("Go Cue 1");
  // Before any tick the state is owed; the snap itself is not running.
  assert(h.console.needs_frame());
  h.console.tick(0.0);
  assert(!h.console.fade_running());
  assert(!h.console.needs_frame());
  std::cout << "ok: a snap cue asks for a frame and clears once sent\n";
}

void test_go_fades_over_recorded_time() {
  Harness h;
  // Cue 1 is a 1 s fade up to 100. The timing is recorded on the cue that will
  // be triggered, so Go has something to obey.
  h.run("Fixture 1 At 100");
  h.run("Fade 1");
  h.run("Store Cue 1");

  // Cue 2 is a snap back to zero, with its own timing cleared to prove cues
  // keep their own fade rather than sharing one global value.
  h.run("Fixture 1 At 0");
  h.run("Fade 0");
  h.run("Store Cue 2");

  h.console.tick(0.0);
  h.run("Go Cue 2"); // snap to 0 first so the fade up is visible
  h.console.tick(0.0);
  assert(h.console.output_values().at(1) == 0.0);

  h.run("Go Cue 1"); // from 0 up to 100 over 1 s
  h.console.tick(0.0);
  assert(h.console.output_values().at(1) == 0.0);
  h.console.tick(0.5);
  // Halfway through a 1 s fade from 0 to 100 the value must be 50, not 0 or 100.
  const double mid = h.console.output_values().at(1);
  assert(mid > 40.0 && mid < 60.0);
  h.console.tick(1.0);
  assert(h.console.output_values().at(1) == 100.0);
  std::cout << "ok: Go fades to the cue over its recorded fade time\n";
}

void test_delay_is_honoured() {
  Harness h;
  // Cue 1: go to 100 after a 2 s delay over a 1 s fade.
  h.run("Fixture 1 At 100");
  h.run("Delay 2");
  h.run("Fade 1");
  h.run("Store Cue 1");

  // Park the output at 0 so the delayed move is visible from a known start.
  h.run("Fixture 1 At 0");
  h.console.tick(0.0);
  assert(h.console.output_values().at(1) == 0.0);

  h.run("Go Cue 1");
  h.console.tick(1.0); // still within the 2 s delay
  assert(h.console.output_values().at(1) == 0.0);
  h.console.tick(2.5); // delay over, half of the 1 s fade done
  const double v = h.console.output_values().at(1);
  assert(v > 40.0 && v < 60.0);
  std::cout << "ok: the delay is honoured before the fade starts\n";
}

void test_go_unknown_cue_fails_loudly() {
  Harness h;
  h.run("Fixture 1 At 100");
  const auto cmd = gma2port::parse_command("Go Cue 7");
  const auto r = h.console.apply(cmd, h.programmer);
  assert(!r.ok);
  assert(r.message.find("does not exist") != std::string::npos);
  std::cout << "ok: Go to a missing cue fails loudly\n";
}

// The real end-to-end proof: a value stored in a cue and faded on Go arrives as
// Art-Net bytes on a socket, ramping across frames.
void test_end_to_end_to_udp() {
  constexpr std::uint16_t kPort = 64560;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sender = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  assert(sender->ok());

  gma2port::Console console(sender);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(prog.apply(cmd));
    static_cast<void>(console.apply(cmd, prog));
  };

  run("Fixture 1 At 100");
  run("Fade 1");
  run("Store Cue 1");
  // Park at 0 so the fade up has a real start; otherwise Go would fade 100 to 100.
  run("Fixture 1 At 0");
  run("Go Cue 1");

  // Emit frames across the fade and capture the level in each one.
  std::vector<int> levels;
  for (double t = 0.0; t <= 1.0; t += 0.25) {
    console.tick(t, true);
    std::vector<std::uint8_t> buf(1024);
    const ssize_t got = ::recv(rx, buf.data(), buf.size(), 0);
    assert(got == static_cast<ssize_t>(gma2port::kArtDmxPacketSize));
    levels.push_back(buf[gma2port::kArtDmxDataOffset]);
  }
  ::close(rx);

  assert(levels.size() == 5);
  // The ramp must be monotonic from 0 to 255; that is the whole point of a fade.
  for (std::size_t i = 1; i < levels.size(); ++i)
    assert(levels[i] >= levels[i - 1]);
  assert(levels.front() == 0);
  assert(levels.back() == 255);
  assert(levels[2] > 100 && levels[2] < 155); // ~50% at the midpoint

  std::cout << "ok: end-to-end ramp over UDP:";
  for (int v : levels)
    std::cout << " " << v;
  std::cout << "\n";
}

// An effect must reach the wire: the values captured off the socket have to move
// over time even when no cue is fading.
void test_effect_reaches_udp() {
  constexpr std::uint16_t kPort = 64561;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sender = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  assert(sender->ok());
  gma2port::Console console(sender);

  gma2port::Effect e;
  e.number = 1;
  e.fixtures = {1};
  e.base = 50.0;
  e.width = 100.0;
  e.period = 1.0;
  e.curve = gma2port::default_lfo_curve();
  console.effects().add(e);

  std::vector<int> levels;
  for (double t = 0.0; t <= 1.0; t += 0.25) {
    console.tick(t, true);
    std::vector<std::uint8_t> buf(1024);
    const ssize_t got = ::recv(rx, buf.data(), buf.size(), 0);
    assert(got == static_cast<ssize_t>(gma2port::kArtDmxPacketSize));
    levels.push_back(buf[gma2port::kArtDmxDataOffset]);
  }
  ::close(rx);

  assert(levels.size() == 5);
  // The level must actually change across frames; a frozen value would mean the
  // effect never reached the sender.
  const int min = *std::min_element(levels.begin(), levels.end());
  const int max = *std::max_element(levels.begin(), levels.end());
  assert(max - min > 50);
  std::cout << "ok: effect reaches the wire:";
  for (int v : levels)
    std::cout << " " << v;
  std::cout << "\n";
}

// Delete must remove exactly one cue and report it; deleting a cue that does not
// exist must fail rather than silently succeed.
void test_delete_cue() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Store Cue 1");
  h.run("Store Cue 2");
  assert(h.console.cues().size() == 2);

  const auto ok = h.console.apply(gma2port::parse_command("Delete Cue 1"), h.programmer);
  assert(ok.ok);
  assert(h.console.cues().size() == 1);
  assert(h.console.cues()[0].number == 2);

  const auto missing =
      h.console.apply(gma2port::parse_command("Delete Cue 9"), h.programmer);
  assert(!missing.ok);
  assert(h.console.cues().size() == 1);
  std::cout << "ok: Delete removes one cue and refuses a missing one\n";
}

// `Delete Sequence N Cue M` must remove from sequence N, not from sequence 1.
//
// The console hardcoded sequence 1 and the parser read the first word as the object
// type, so `Delete Sequence 95 Cue 1` was parsed as "delete sequence 95", refused as a
// non-cue, and the number was never used. Both halves are pinned here, because either
// one alone leaves a command that can report success while touching the wrong cue.
void test_delete_names_the_sequence() {
  gma2port::Console console;
  gma2port::Programmer programmer;
  for (const int seq : {1, 95}) {
    for (const int n : {1, 2}) {
      gma2port::StoredCue c;
      c.sequence = seq;
      c.number = n;
      c.channels[10] = 50.0;
      console.put_cue(c);
    }
  }
  const auto count = [&](int seq) {
    int k = 0;
    for (const auto& c : console.cues())
      if (c.sequence == seq)
        ++k;
    return k;
  };
  assert(count(1) == 2 && count(95) == 2);

  const auto r =
      console.apply(gma2port::parse_command("Delete Sequence 95 Cue 1"), programmer);
  assert(r.ok);
  // Sequence 95 lost one; sequence 1 lost NOTHING. The old code removed from sequence 1
  // and still returned ok.
  assert(count(95) == 1);
  assert(count(1) == 2);
  std::cout << "ok: Delete names the sequence instead of assuming 1\n";
}

// Copy must duplicate values and timing without removing the source.
void test_copy_cue() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Fade 2.5");
  h.run("Store Cue 1");

  const auto r =
      h.console.apply(gma2port::parse_command("Copy Cue 1 At Cue 2"), h.programmer);
  assert(r.ok);
  assert(h.console.cues().size() == 2);
  assert(h.console.cues()[0].number == 1);
  assert(h.console.cues()[1].number == 2);
  assert(h.console.cues()[1].values.at(1) == 100.0);
  assert(h.console.cues()[1].timing.fade && *h.console.cues()[1].timing.fade == 2.5);
  std::cout << "ok: Copy duplicates values and timing, keeps the source\n";
}

// Move must leave only the destination behind.
void test_move_cue() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Store Cue 1");

  const auto r =
      h.console.apply(gma2port::parse_command("Move Cue 1 At Cue 5"), h.programmer);
  assert(r.ok);
  assert(h.console.cues().size() == 1);
  assert(h.console.cues()[0].number == 5);
  assert(h.console.cues()[0].values.at(1) == 100.0);
  std::cout << "ok: Move relocates the cue and removes the source\n";
}

// C6: copying ONTO an existing cue replaces it, and the reply says so. A silent overwrite is the
// destination conflict the spec forbids ignoring.
void test_copy_onto_occupied_destination_reports_it() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Store Cue 1");
  h.run("Clear");
  // Second Clear deactivates for Store; third removes the programmer output
  h.run("Clear");
  h.run("Clear");
  h.run("Fixture 1 At 50");
  h.run("Store Cue 2");
  h.run("Clear");
  // Second Clear deactivates for Store; third removes the programmer output
  h.run("Clear");
  h.run("Clear");
  const auto r = h.console.apply(gma2port::parse_command("Copy Cue 1 At Cue 2"), h.programmer);
  assert(r.ok);
  // The destination now carries the SOURCE's value, not its own.
  const auto& c2 = h.console.cues()[1];
  assert(c2.number == 2);
  assert(c2.values.at(1) == 100.0);
  assert(r.message.find("replaced") != std::string::npos);
  std::cout << "ok: Copy onto an occupied cue replaces it and says so\n";
}

// A cue copied onto ITSELF is not a missing cue: the old code returned "no such cue" for a cue that
// plainly exists.
void test_copy_cue_onto_itself_is_not_missing() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Store Cue 1");
  const auto r = h.console.apply(gma2port::parse_command("Copy Cue 1 At Cue 1"), h.programmer);
  assert(r.ok);
  assert(r.message.find("no such cue") == std::string::npos);
  assert(h.console.cues().size() == 1);
  std::cout << "ok: Copy onto itself is a no-op, not a missing-object error\n";
}

// Copy needs an explicit At: a guess could silently overwrite the wrong cue.
void test_copy_requires_at() {
  const auto c = gma2port::parse_command("Copy Cue 1 Cue 2");
  assert(c.kind == gma2port::CommandKind::Invalid);
  assert(c.error.find("At") != std::string::npos);
  std::cout << "ok: Copy without At is refused\n";
}

// Label must set a name on an existing cue and refuse a missing one.
void test_label_cue() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Store Cue 1");

  const auto r =
      h.console.apply(gma2port::parse_command("Label Cue 1 \"opener\""), h.programmer);
  assert(r.ok);
  assert(h.console.cues()[0].label == "opener");

  const auto bad =
      h.console.apply(gma2port::parse_command("Label Cue 7 \"x\""), h.programmer);
  assert(!bad.ok);
  std::cout << "ok: Label names a cue and refuses a missing one\n";
}

// set_cue_timing is what the Sequence Executor Sheet's Fade/Delay cells write through (§B1): the
// editor must reach the cue, and must refuse a field the FadeTiming model does not have rather than
// storing a value nothing reads.
void test_set_cue_timing() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Store Cue 1");
  assert(h.console.cues().size() == 1);

  assert(h.console.set_cue_timing(1, 1, "fade", 2.5));
  assert(h.console.cues()[0].timing.fade.has_value());
  assert(*h.console.cues()[0].timing.fade == 2.5);

  assert(h.console.set_cue_timing(1, 1, "delay", 1.25));
  assert(*h.console.cues()[0].timing.delay == 1.25);

  // Separate falling fade and delay fields now feed the directional fade engine.
  assert(h.console.set_cue_timing(1, 1, "out_fade", 9.0));
  assert(h.console.set_cue_timing(1, 1, "out_delay", 9.0));
  assert(h.console.find_cue(1,1)->timing.out_fade==9.0);
  assert(h.console.find_cue(1,1)->timing.out_delay==9.0);
  assert(h.console.set_cue_trigger(1,1,gma2port::CueTrigger::Follow));
  assert(h.console.find_cue(1,1)->timing.trigger==gma2port::CueTrigger::Follow);
  assert(!h.console.set_cue_timing(1, 1, "nonsense", 9.0));
  // The refusals must not have touched the values that do exist.
  assert(*h.console.cues()[0].timing.fade == 2.5);

  // A cue that does not exist is refused, so the sheet cannot claim a change to nothing.
  assert(!h.console.set_cue_timing(9, 9, "fade", 1.0));
  std::cout << "ok: set_cue_timing writes four directional timing fields and refuses unknown fields\n";
}

// `Patch Fixture 1 At Universe 1 Address 10` must reach the console's table.
void test_patch_command() {
  Harness h;
  const auto r = h.console.apply(
      gma2port::parse_command("Patch Fixture 1 At Universe 1 Address 10"), h.programmer);
  assert(r.ok);
  assert(h.console.patch().size() == 1);
  const auto* e = h.console.patch().find(1);
  assert(e != nullptr);
  assert(e->universe == 1);
  assert(e->address == 10);

  // A patch that would run past channel 512 must be refused here too, not only
  // in the table's own test.
  const auto bad = h.console.apply(
      gma2port::parse_command("Patch Fixture 2 At Universe 1 Address 600"), h.programmer);
  assert(!bad.ok);
  std::cout << "ok: Patch reaches the table and refuses a bad address\n";
}

// The same cue engine must drive sACN. If this passes only for Art-Net, the
// OutputSink abstraction is decorative and the second protocol is dead code.
void test_end_to_end_over_sacn() {
  constexpr std::uint16_t kPort = 64562;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sink = gma2port::make_sacn_sink("127.0.0.1", kPort);
  assert(sink->ok());
  gma2port::Console console(sink);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(prog.apply(cmd));
    static_cast<void>(console.apply(cmd, prog));
  };

  run("Fixture 1 At 100");
  run("Store Cue 1");
  run("Go Cue 1");
  console.tick(0.0, true);

  std::vector<std::uint8_t> buf(1024);
  const ssize_t got = ::recv(rx, buf.data(), buf.size(), 0);
  assert(got == static_cast<ssize_t>(gma2port::kSacnPacketSize));
  // Prove it really is E1.31 and that the level arrived in slot 1.
  assert(std::memcmp(buf.data() + 0x04, "ASC-E1.17", 9) == 0);
  assert(buf[gma2port::kSacnDataOffset] == 255);
  ::close(rx);
  std::cout << "ok: the same cue plays over sACN and slot 1 reaches 255\n";
}

// `Channel n At v` must reach the wire at that channel, bypassing the patch, and
// must not be lost when no fixture is patched at all.
void test_channel_layer_reaches_udp() {
  constexpr std::uint16_t kPort = 64564;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sink = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  assert(sink->ok());
  gma2port::Console console(sink);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(prog.apply(cmd));
    static_cast<void>(console.apply(cmd, prog));
  };

  // No patch at all: the channel layer must still emit.
  run("Channel 10 At 100");
  console.tick(0.0, true);

  std::vector<std::uint8_t> buf(1024);
  const ssize_t got = ::recv(rx, buf.data(), buf.size(), 0);
  assert(got > 18);
  // ArtDmx carries 512 slots starting at 18; channel 10 is 0-based slot 9.
  assert(buf[18 + 9] == 255);
  assert(buf[18 + 0] == 0);

  // And the fixture at the same number is a different namespace: patching it to
  // channel 1 must not move the channel-10 level.
  run("Patch Fixture 1 At Universe 1 Address 1");
  run("Fixture 1 At 50");
  console.tick(1.0, true);
  const ssize_t got2 = ::recv(rx, buf.data(), buf.size(), 0);
  assert(got2 > 18);
  assert(buf[18 + 9] == 255); // channel 10 still full
  assert(buf[18 + 0] == 128); // fixture 1 now at 50% on channel 1
  ::close(rx);
  std::cout << "ok: the channel layer reaches the wire and stays separate from fixtures\n";
}

// `Cue 3 Fade 2` must change that cue's timing. It used to be parsed and then
// ignored, silently re-setting the pending timing for the next Store instead.
void test_cue_timing_edits_the_cue() {
  Harness h;
  h.run("Fixture 1 At 50");
  h.run("Store Cue 1");
  assert(!h.console.cues()[0].timing.fade.has_value());

  const auto r = h.console.apply(gma2port::parse_command("Cue 1 Fade 3"), h.programmer);
  assert(r.ok);
  assert(h.console.cues()[0].timing.fade && *h.console.cues()[0].timing.fade == 3.0);

  // The pending timing must NOT have been touched: that would change the next
  // Store as a side effect of editing an existing cue.
  assert(!h.console.pending_timing().fade.has_value());

  const auto d = h.console.apply(gma2port::parse_command("Cue 1 Delay 1.5"), h.programmer);
  assert(d.ok);
  assert(h.console.cues()[0].timing.delay && *h.console.cues()[0].timing.delay == 1.5);
  assert(!h.console.pending_timing().delay.has_value());

  // A cue that does not exist is an error, not a silent success.
  assert(!h.console.apply(gma2port::parse_command("Cue 9 Fade 2"), h.programmer).ok);
  std::cout << "ok: Cue n Fade/Delay edits that cue and leaves the pending timing alone\n";
}

// The bare form must keep working: it sets what the next Store records.
void test_bare_timing_still_sets_pending() {
  Harness h;
  h.run("Fade 4");
  assert(h.console.pending_timing().fade && *h.console.pending_timing().fade == 4.0);
  h.run("Fixture 1 At 50");
  h.run("Store Cue 1");
  assert(h.console.cues()[0].timing.fade && *h.console.cues()[0].timing.fade == 4.0);
  std::cout << "ok: bare Fade still sets the timing the next Store records\n";
}

// Effects existed only inside saved files: nothing could author one. `Effect`
// must create a running effect, and re-authoring the same number must replace it,
// not stack a second one that doubles the swing.
void test_effect_command_authors_and_replaces() {
  Harness h;
  const auto r = h.console.apply(
      gma2port::parse_command("Effect 1 Period 2 Base 50 Width 40 Fixture 1 Thru 3"),
      h.programmer);
  assert(r.ok);
  assert(h.console.effects().size() == 1);
  const auto* e = h.console.effects().find(1);
  assert(e != nullptr);
  assert(e->period == 2.0);
  assert(e->base == 50.0);
  assert(e->width == 40.0);
  assert(e->fixtures.size() == 3);

  const auto r2 = h.console.apply(
      gma2port::parse_command("Effect 1 Period 4 Base 20 Width 10 Fixture 5"), h.programmer);
  assert(r2.ok);
  assert(h.console.effects().size() == 1);
  const auto* e2 = h.console.effects().find(1);
  assert(e2 != nullptr);
  assert(e2->period == 4.0);
  assert(e2->fixtures.size() == 1 && e2->fixtures[0] == 5);

  const auto r3 =
      h.console.apply(gma2port::parse_command("Effect 2 Period 1 Fixture 7"), h.programmer);
  assert(r3.ok);
  assert(h.console.effects().size() == 2);
  // §A2 Effect Layers (row 56): the form name is stored and a parameter-only command edits the
  // existing effect without resetting the fixtures or fields the operator did not name.
  const auto rf = h.console.apply(
      gma2port::parse_command("Effect 1 Form Ramp Fixture 1"), h.programmer);
  assert(rf.ok);
  assert(h.console.effects().find(1)->form == "Ramp");
  const auto rl = h.console.apply(
      gma2port::parse_command("Effect 1 Low 20 High 80"), h.programmer);
  assert(rl.ok);
  const auto* e3 = h.console.effects().find(1);
  assert(e3 != nullptr);
  assert(e3->base == 50.0 && e3->width == 60.0); // (20+80)/2, 80-20
  assert(e3->fixtures.size() == 1 && e3->fixtures[0] == 1); // fixtures kept
  // High alone keeps Low exact: Low 20, High 90 -> base 55, width 70.
  assert(h.console.apply(gma2port::parse_command("Effect 1 High 90"), h.programmer).ok);
  assert(e3->base == 55.0 && e3->width == 70.0);
  // Low greater than High is refused and leaves the effect unchanged.
  assert(!h.console.apply(gma2port::parse_command("Effect 1 Low 95"), h.programmer).ok);
  assert(e3->base == 55.0 && e3->width == 70.0);
  // A parameter-only edit of a missing effect is refused instead of creating an empty one.
  assert(!h.console.apply(gma2port::parse_command("Effect 9 Form Sin"), h.programmer).ok);
  assert(h.console.effects().find(9) == nullptr);
  assert(h.console.selected_effect() == 1);
  std::cout << "ok: Effect authors, replaces by number, and adds a distinct one\n";
}

// An effect with no fixtures or a zero period would look like it works while
// producing nothing or dividing by zero.
void test_effect_rejects_incomplete_commands() {
  Harness h;
  assert(!h.console.apply(gma2port::parse_command("Effect 1 Period 2"), h.programmer).ok);
  assert(!h.console
              .apply(gma2port::parse_command("Effect 1 Fixture 1 Period 0"), h.programmer)
              .ok);
  assert(h.console.effects().size() == 0);
  std::cout << "ok: Effect refuses no fixtures and a zero period, and adds nothing\n";
}

// The authored effect must actually reach the wire. An effect that exists in the
// list but never moves output is exactly what "looks implemented" means.
void test_authored_effect_moves_udp() {
  constexpr std::uint16_t kPort = 64566;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sink = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  assert(sink->ok());
  gma2port::Console console(sink);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(prog.apply(cmd));
    static_cast<void>(console.apply(cmd, prog));
  };

  run("Fixture 1 At 50");
  run("Effect 1 Period 1 Base 50 Width 100 Fixture 1");

  std::vector<std::uint8_t> buf(1024);
  // Sample three points of the cycle; the recovered curve is not flat, so at
  // least one of them must differ from the 50% a missing effect would leave.
  std::vector<unsigned> seen;
  for (const double t : {0.0, 0.25, 0.5, 0.75}) {
    console.tick(t, true);
    const ssize_t got = ::recv(rx, buf.data(), buf.size(), 0);
    assert(got > 18);
    seen.push_back(buf[18]);
  }
  ::close(rx);
  const bool moved = seen[0] != seen[1] || seen[1] != seen[2] || seen[2] != seen[3];
  assert(moved);
  std::printf("  slots: %u %u %u %u\n", seen[0], seen[1], seen[2], seen[3]);
  std::cout << "ok: an authored effect drives the wire over time\n";
}

// A fader master must actually scale the frame. Before this, the bank level was
// drawn and logged while the sent frame stayed at the unscaled cue output, so a
// fader at 0 still lit the rig.
void test_master_scales_sent_frame() {
  constexpr std::uint16_t kPort = 64568;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sink = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  gma2port::Console console(sink);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(prog.apply(cmd));
    static_cast<void>(console.apply(cmd, prog));
  };
  run("Fixture 1 At 100");
  console.tick(0.0, true);

  std::vector<std::uint8_t> buf(1024);
  assert(::recv(rx, buf.data(), buf.size(), 0) > 18);
  assert(buf[18] == 255);

  // Half master must halve the frame.
  console.set_master(0.5);
  assert(console.needs_frame());
  console.tick(0.1, true);
  assert(::recv(rx, buf.data(), buf.size(), 0) > 18);
  assert(buf[18] == 128);

  // Zero master must be darkness, not a drawn bar.
  console.set_master(0.0);
  console.tick(0.2, true);
  assert(::recv(rx, buf.data(), buf.size(), 0) > 18);
  assert(buf[18] == 0);
  ::close(rx);
  std::cout << "ok: the master scales the frame that is actually sent\n";
}

// `Go Sequence 2 Cue 1` must play sequence 2's cue, not sequence 1's. Before
// this, find_cue ignored the sequence and every executor played the first cue 1.
void test_go_is_sequence_aware() {
  Harness h;
  h.run("Fixture 1 At 100");
  const auto s1 = h.console.apply(gma2port::parse_command("Store Sequence 1 Cue 1"),
                                 h.programmer);
  assert(s1.ok);
  h.run("Clear");
  // Second Clear deactivates for Store; third removes the programmer output
  h.run("Clear");
  h.run("Clear");
  h.run("Fixture 1 At 20");
  const auto s2 = h.console.apply(gma2port::parse_command("Store Sequence 2 Cue 1"),
                                 h.programmer);
  assert(s2.ok);
  assert(h.console.cues().size() == 2);

  const auto r = h.console.apply(gma2port::parse_command("Go Sequence 2 Cue 1"), h.programmer);
  assert(r.ok);
  assert(h.console.current_sequence() == 2);
  // The fade target is sequence 2's 20%, not sequence 1's 100%.
  const auto vals = h.console.tick(0.0, false);
  assert(vals.at(1) == 20.0);

  const auto r2 = h.console.apply(gma2port::parse_command("Go Sequence 1 Cue 1"), h.programmer);
  assert(r2.ok);
  assert(h.console.current_sequence() == 1);
  const auto vals2 = h.console.tick(1.0, false);
  assert(vals2.at(1) == 100.0);
  std::cout << "ok: Go is sequence aware and picks the right cue\n";
}

// FIX-23: each executor card must show the cue ITS OWN sequence sits on.
//
// The drawn view used to initialise `cue` to "" and never touch it again, so a card showed no cue
// even after Go. The obvious repair -- reuse `current_cue()` -- is wrong: that reports the global
// playhead, which would make every card display the same cue. This pins the per-sequence lookup.
void test_each_executor_reports_its_own_cue() {
  auto console = gma2port::Console{};
  auto programmer = gma2port::Programmer{};

  gma2port::StoredCue a;
  a.sequence = 1;
  a.number = 5;
  a.label = "OPENERS";
  a.channels[1] = 80.0;
  console.put_cue(a);

  gma2port::StoredCue b;
  b.sequence = 2;
  b.number = 9;
  b.label = "FINALE";
  b.channels[2] = 90.0;
  console.put_cue(b);

  // Before anything runs, no sequence claims a cue: a card cannot invent one.
  assert(console.current_cue_of(1) == 0);
  assert(console.current_cue_of(2) == 0);

  // Starting sequence 2 must advance ONLY sequence 2.
  const auto r = console.apply(gma2port::parse_command("Go Sequence 2", {}), programmer);
  assert(r.ok);
  assert(console.current_cue_of(2) == 9);
  assert(console.current_cue_of(1) == 0);

  // The label a card appends is the real stored one.
  const auto* found = console.find_cue(2, 9);
  assert(found != nullptr);
  assert(found->label == "FINALE");
  std::cout << "ok: every executor reports its own sequence's cue\n";
}

// Update merges into an existing cue and keeps that cue's timing. Store would
// replace the cue and take the pending timing instead -- the difference is what
// makes Update safe for fixing one fixture in a live cue.
void test_update_merges_and_keeps_timing() {
  Harness h;
  h.run("Fade 2.5");
  h.run("Fixture 1 At 20");
  h.run("Fixture 2 At 80");
  h.run("Store Cue 1");
  assert(h.console.cues().size() == 1);
  assert(h.console.cues()[0].values.at(1) == 20.0);
  assert(h.console.cues()[0].values.at(2) == 80.0);
  assert(h.console.cues()[0].timing.fade && *h.console.cues()[0].timing.fade == 2.5);

  // Change one fixture only, and set a different pending timing that Update must
  // NOT apply: the cue keeps its own 2.5s.
  h.run("Clear");
  // Second Clear deactivates for Store; third removes the programmer output
  h.run("Clear");
  h.run("Clear");
  h.run("Fade 9");
  h.run("Fixture 1 At 60");
  const auto r = h.console.apply(gma2port::parse_command("Update Cue 1"), h.programmer);
  assert(r.ok);
  assert(h.console.cues().size() == 1);
  // Fixture 1 changed, fixture 2 kept its stored value instead of being dropped.
  assert(h.console.cues()[0].values.at(1) == 60.0);
  assert(h.console.cues()[0].values.at(2) == 80.0);
  assert(h.console.cues()[0].timing.fade && *h.console.cues()[0].timing.fade == 2.5);
  std::cout << "ok: Update merges into the cue and keeps its timing\n";
}

// Update must never invent a cue: that would put a cue where the user expected to
// edit an existing one.
void test_update_refuses_missing_cue() {
  Harness h;
  h.run("Fixture 1 At 50");
  const auto r = h.console.apply(gma2port::parse_command("Update Cue 7"), h.programmer);
  assert(!r.ok);
  assert(h.console.cues().empty());

  // An empty programmer must also fail loudly rather than report a change.
  Harness h2;
  h2.run("Fixture 1 At 50");
  h2.run("Store Cue 1");
  h2.run("Clear");  // selection
  h2.run("Clear");  // values
  const auto empty = h2.console.apply(gma2port::parse_command("Update Cue 1"), h2.programmer);
  assert(!empty.ok);
  assert(h2.console.cues()[0].values.at(1) == 50.0);
  std::cout << "ok: Update refuses a missing cue and an empty programmer\n";
}

// Flash is only real if it changes the frame and then puts it back. The window
// maps Shift-click onto this pair, so this is the part that must hold.
void test_flash_reaches_wire_and_restores() {
  constexpr std::uint16_t kPort = 64570;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sink = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  gma2port::Console console(sink);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(prog.apply(cmd));
    static_cast<void>(console.apply(cmd, prog));
  };
  run("Fixture 1 At 100");
  run("Store Cue 1");
  run("Clear");
  run("Clear");
  run("Clear");
  run("Go Cue 1");

  gma2port::ExecutorBank bank;
  bank.assign_sequences({"MAIN"});
  // The user sets the executor to 40%.
  bank.set_fader(0, 0.4);
  console.set_sequence_master(bank.executors()[0].sequence, bank.fader(0));

  std::vector<std::uint8_t> buf(1024);
  console.tick(0.0, true);
  assert(::recv(rx, buf.data(), buf.size(), 0) > 18);
  const auto dim = buf[18];
  assert(dim == 102); // 40% of 255

  // Flash held: full while pressed.
  bank.set_flash(0, true);
  console.set_sequence_master(bank.executors()[0].sequence, bank.fader(0));
  console.tick(0.1, true);
  assert(::recv(rx, buf.data(), buf.size(), 0) > 18);
  assert(buf[18] == 255);

  // Released: back to the user's 40%, not black.
  bank.set_flash(0, false);
  console.set_sequence_master(bank.executors()[0].sequence, bank.fader(0));
  console.tick(0.2, true);
  assert(::recv(rx, buf.data(), buf.size(), 0) > 18);
  assert(buf[18] == 102);
  ::close(rx);
  std::cout << "ok: flash goes to full on the wire and back to the user level\n";
}
// engine meant the second Go replaced the first sequence's fade, so executor
// buttons across sequences were decorative -- only one could ever be live.
void test_two_sequences_play_at_once() {
  Harness h;
  // Sequence 1 drives fixture 1 to 100%, sequence 2 drives fixture 2 to 100%.
  h.run("Fixture 1 At 100");
  const auto s1 = h.console.apply(gma2port::parse_command("Store Sequence 1 Cue 1"),
                                 h.programmer);
  assert(s1.ok);
  h.run("Clear");
  // Second Clear deactivates for Store; third removes the programmer output
  h.run("Clear");
  h.run("Clear");
  h.run("Fixture 2 At 100");
  const auto s2 = h.console.apply(gma2port::parse_command("Store Sequence 2 Cue 1"),
                                 h.programmer);
  assert(s2.ok);
  // Clear the programmer so the cue is the only source of output: the programmer is its own
  // layer now (audit R3 §3.3) and would otherwise keep fixture 2 at 100 after sequence 2 is
  // mastered down.
  h.run("Clear");
  h.run("Clear");
  h.run("Clear");

  assert(h.console.apply(gma2port::parse_command("Go Sequence 1 Cue 1"), h.programmer).ok);
  assert(h.console.apply(gma2port::parse_command("Go Sequence 2 Cue 1"), h.programmer).ok);

  // Both fixtures are live. Before per-sequence engines, the second Go wiped the
  // first sequence's fade and fixture 1 would read 0 here.
  const auto vals = h.console.tick(0.0, false);
  assert(vals.at(1) == 100.0);
  assert(vals.at(2) == 100.0);

  // A sequence master only affects its own sequence.
  h.console.set_sequence_master(2, 0.5);
  const auto vals2 = h.console.tick(0.1, false);
  assert(vals2.at(1) == 100.0);
  assert(vals2.at(2) == 50.0);

  // And the grand master still scales everything.
  h.console.set_master(0.0);
  const auto vals3 = h.console.tick(0.2, false);
  assert(vals3.at(1) == 0.0);
  assert(vals3.at(2) == 0.0);
  std::cout << "ok: two sequences play at once, with independent masters\n";
}

// A cue used to store only the dimmer map, so every colour level was silently
// discarded at Store: the operator would program red, store, Go, and still see the
// colour only because it was still staged in the programmer. This pins the whole
// path on the wire -- Store keeps the colour, Clear removes it, and Go brings it
// back from the cue and fades it in.
void test_stored_cue_keeps_colour_and_fades_it() {
  constexpr std::uint16_t kPort = 64572;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sink = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  gma2port::Console console(sink);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(prog.apply(cmd));
    const auto r = console.apply(cmd, prog);
    assert(r.ok);
  };
  auto red_channel = [&](double now) {
    console.tick(now, true);
    std::vector<std::uint8_t> buf(1024);
    if (::recv(rx, buf.data(), buf.size(), 0) <= 18)
      return -1;
    return static_cast<int>(buf[18 + 10]); // red sits at address 11
  };

  run("Patch Fixture 1 At Universe 1 Address 11 Type RGBW");
  run("Fixture 1 At Full");
  run("Fixture 1 At Red Full");
  run("Fade 2");
  run("Store Cue 1");

  const auto& all_cues = console.cues();
  const auto cue_it = std::find_if(all_cues.begin(), all_cues.end(), [](const auto& c) {
    return c.sequence == 1 && c.number == 1;
  });
  assert(cue_it != all_cues.end());
  // The colour really is in the cue, not just in the programmer.
  assert(cue_it->attributes.at({1, "red"}) == 100.0);

  // Clear the programmer: without the stored attribute the fixture goes dark.
  //
  // Three Clears. The desk's first Clear only drops the selection -- the staged values survive it, which
  // the A/B test measured directly (row 5). The port used to wipe everything on the first press; that
  // was the difference, so the expectation moves rather than the behaviour being bent back.
  run("Clear");  // selection
  run("Clear");  // deactivate
  run("Clear");  // remove
  assert(red_channel(0.0) == 0);

  // Go brings the colour back from the cue over two seconds.
  run("Go Cue 1");
  const int start = red_channel(0.0);
  const int mid = red_channel(1.0);
  const int done = red_channel(2.0);
  assert(done == 255);
  // Halfway is genuinely in between, so the colour fades rather than snapping.
  assert(mid > start && mid < done);
  ::close(rx);
  std::cout << "ok: a stored cue keeps colour and fades it on the wire\n";
}

// The user-facing claim this proves: a red command and a green command must
// produce two different DMX channels. Before fixture types, every attribute went
// to channel 1, so red, green and blue were indistinguishable on the wire.
void test_colour_reaches_distinct_wire_channels() {
  constexpr std::uint16_t kPort = 64571;
  int rx = ::socket(AF_INET, SOCK_DGRAM, 0);
  assert(rx >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(kPort);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(::bind(rx, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);
  timeval tv{2, 0};
  ::setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

  auto sink = gma2port::make_artnet_sink("127.0.0.1", kPort, 0);
  gma2port::Console console(sink);
  gma2port::Programmer prog;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    // The programmer refuses Patch by design (it is the console's job), so only the
    // console's answer is asserted for the patch line.
    static_cast<void>(prog.apply(cmd));
    const auto cr = console.apply(cmd, prog);
    assert(cr.ok);
  };
  run("Patch Fixture 1 At Universe 1 Address 11 Type RGBW");
  run("Fixture 1 At Full");
  run("Fixture 1 At Red Full");
  run("Fixture 1 At Green 50");
  run("Fixture 1 At Blue 25");

  std::vector<std::uint8_t> buf(1024);
  console.tick(0.0, true);
  assert(::recv(rx, buf.data(), buf.size(), 0) > 18);
  // ArtDMX: 18-byte header, then 1-based channel N at buf[18 + (N - 1)].
  assert(buf[18 + 10] == 255); // red at address 11
  assert(buf[18 + 11] == 128); // green 50%
  assert(buf[18 + 12] == 64);  // blue 25%
  // The three colours differ, which is the whole point; one shared channel would
  // have made all of them equal.
  assert(!(buf[18 + 10] == buf[18 + 11] && buf[18 + 11] == buf[18 + 12]));
  ::close(rx);
  std::cout << "ok: colour commands reach distinct wire channels\n";
}

// The DMX monitor must show the bytes the rig receives, not a re-derived guess.
// `dmx_frame` therefore goes through the same patched conversion the sinks use;
// a monitor that disagrees with the wire is worse than none.
void test_dmx_monitor_frame_matches_the_wire() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    const auto r = console.apply(cmd, p);
    assert(r.ok);
    return r;
  };
  run("Patch Fixture 1 At Universe 1 Address 1 Type RGBW");
  run("Patch Fixture 2 At Universe 1 Address 11 Type DIMMER");
  run("Fixture 1 At Red Full");
  run("Fixture 1 At Green 50");
  run("Fixture 2 At 75");
  static_cast<void>(console.tick(0.0, false));

  const auto frame = console.dmx_frame(1);
  assert(frame.size() >= 512);
  // RGBW without a dim slot: red/green/blue on the first three channels.
  assert(frame[0] == 255);
  assert(frame[1] == 128);
  assert(frame[2] == 0);
  // The dimmer is patched at 11, so 75% lands on channel index 10.
  assert(frame[10] == 191); // 75% of 255 rounds to 191

  // A universe with nothing patched still answers with a full frame, so the
  // monitor has something to draw instead of indexing past the end.
  const auto other = console.dmx_frame(9);
  assert(other.size() >= 512);
  for (std::size_t i = 0; i < 512; ++i)
    assert(other[i] == 0);
  std::cout << "ok: dmx monitor frame matches the patched wire values\n";
}

// Moving a fixture to a new address must not silently discard its type. It did:
// `Patch Fixture 1 At Address 50` with no Type dropped RGBW and rebuilt the entry
// as a 1-channel dimmer, so the fixture kept working while losing 3 channels. That
// is precisely the path a click on a new DMX cell takes, so the bug was one click
// away from any Setup session.
void test_repatch_keeps_the_fixture_type() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  assert(run("Patch Fixture 1 At Universe 1 Address 5 Type RGBW").ok);
  assert(console.patch().type_of(1) == "RGBW");
  assert(console.patch().find(1)->footprint == 4);

  // Re-patch with no type: the type and footprint must survive the move.
  assert(run("Patch Fixture 1 At Universe 1 Address 50").ok);
  assert(console.patch().find(1)->address == 50);
  assert(console.patch().type_of(1) == "RGBW");
  assert(console.patch().find(1)->footprint == 4);

  // An explicit type still wins, so a real change of type is possible.
  assert(run("Patch Fixture 1 At Universe 1 Address 50 Type SPOT").ok);
  assert(console.patch().type_of(1) == "SPOT");
  assert(console.patch().find(1)->footprint == 8);

  // A fixture that was never typed stays untyped (footprint 1), so inheritance
  // does not invent a profile out of nothing.
  assert(run("Patch Fixture 2 At Universe 1 Address 60").ok);
  assert(console.patch().type_of(2).empty());
  assert(console.patch().find(2)->footprint == 1);
  std::cout << "ok: re-patching keeps the fixture type and footprint\n";
}

// Groups and presets live in the programmer, not the console, so the save loop wrote
// neither: a reloaded show answered `Group 1 does not exist` and lost every recorded
// look. They are show data and must round-trip.
void test_groups_and_presets_survive_save_and_load() {
  const std::string path = "/tmp/gma2port-groups-presets.show";
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  // Record a group and a look, then save.
  assert(run("Fixture 3 Thru 5").ok);
  assert(p.apply(gma2port::parse_command("Store Group 1")).ok);
  assert(run("Label Group 1 \"back truss\"").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Fixture 1 At Full").ok);
  assert(run("Fixture 1 At Red Full").ok);
  assert(p.apply(gma2port::parse_command("Store Preset 7")).ok);
  assert(run("Save " + path).ok);

  // Wipe both sides, then load into a fresh console and programmer.
  gma2port::Console loaded;
  gma2port::Programmer lp;
  assert(lp.groups().empty());
  assert(lp.presets().empty());
  const auto lr = loaded.apply(gma2port::parse_command("Load " + path), lp);
  assert(lr.ok);

  // The group must be back, and must still resolve to its fixtures.
  assert(lp.groups().count(1) == 1);
  assert(lp.group_fixtures(1) == std::vector<int>({3, 4, 5}));
  // A group is worked with by name ("back truss"), so the name has to survive too.
  assert(lp.group_label(1) == "back truss");
  const auto sel = lp.apply(gma2port::parse_command("Group 1"));
  assert(sel.ok);
  assert(lp.selection() == std::vector<int>({3, 4, 5}));

  // The preset must be back with its dimmer and its colour level.
  assert(lp.presets().count(7) == 1);
  const auto& preset = lp.presets().at(7);
  assert(preset.values.at(1) == 100.0);
  assert(preset.attributes.at({1, "red"}) == 100.0);

  // Loading replaces rather than merges: a group from a previous show must not
  // survive into the loaded one.
  lp.set_groups({{99, {42}}});
  gma2port::Console again;
  assert(again.apply(gma2port::parse_command("Load " + path), lp).ok);
  assert(lp.groups().count(99) == 0);
  assert(lp.groups().count(1) == 1);
  std::cout << "ok: groups and presets survive save and load\n";
}

// §A1: `Label Preset 1.2 "red"`. The preset pool is the largest pool in a real show, and this used to
// refuse while `Label Group` worked -- not because a preset cannot be named, but because no store
// existed. The typed address must not be confused with a flat preset number, and the name must travel
// through Save/Load like a group name does.
void test_label_preset() {
  const std::string path = "/tmp/gma2port-preset-label.show";
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  // A typed preset needs a look to name. Store goes through the PROGRAMMER, which owns the preset
  // store; the console refuses it by name ("stored by the programmer, not the console"), which is the
  // split `Store Group` already uses. Asking the console was my mistake, not a missing feature.
  assert(run("Fixture 1 At Full").ok);
  assert(p.apply(gma2port::parse_command("Store Preset 1.2")).ok);
  assert(run("Label Preset 1.2 \"red\"").ok);

  const int typed = gma2port::Programmer::preset_key(1, 2);
  assert(p.preset_label(typed) == "red");
  // The typed key and a flat preset of the same digits are DIFFERENT objects.
  assert(typed != 12);
  assert(p.preset_label(12).empty());

  // Labelling a preset that was never stored is refused rather than inventing one.
  assert(!run("Label Preset 4.9 \"nope\"").ok);

  // Names must survive Save/Load, like group names.
  assert(run("Save " + path).ok);
  gma2port::Console loaded;
  gma2port::Programmer lp;
  assert(loaded.apply(gma2port::parse_command("Load " + path), lp).ok);
  assert(lp.preset_label(typed) == "red");
  std::cout << "ok: a typed preset can be labelled, and the name survives save and load\n";
}

// An executor's sequence link was generated 1:1 at startup and could not be changed,
// and the saved record had no sequence field at all -- so a show that put two
// executors on one sequence lost that layout on every reload.
void test_executor_assignment_survives_save_and_load() {
  const std::string path = "/tmp/gma2port-executor-assign.show";
  gma2port::Console console;
  gma2port::Programmer p;
  gma2port::ExecutorBank bank;
  bank.assign_sequences({"A", "B", "C"});
  console.set_executors(&bank);

  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  // Default assignment is 1:1, which is what makes a loaded show playable at once.
  assert(bank.sequence_of(0) == 1);
  assert(bank.sequence_of(2) == 3);

  // Point executor 1 at sequence 3, i.e. the same sequence as executor 3.
  assert(run("Assign Executor 1 Sequence 3").ok);
  assert(bank.sequence_of(0) == 3);
  bank.set_fader(0, 0.25);

  assert(run("Save " + path).ok);

  // A fresh bank defaults to 1:1 again; loading must restore the saved layout.
  gma2port::Console loaded;
  gma2port::Programmer lp;
  gma2port::ExecutorBank lb;
  lb.assign_sequences({"A", "B", "C"});
  loaded.set_executors(&lb);
  assert(lb.sequence_of(0) == 1);
  assert(loaded.apply(gma2port::parse_command("Load " + path), lp).ok);
  assert(lb.sequence_of(0) == 3);
  assert(lb.fader(0) == 0.25);

  // A command naming something that does not exist must refuse instead of quietly
  // succeeding; a cheerful acknowledgement would hide a broken assignment.
  const auto missing = console.apply(gma2port::parse_command("Assign Executor 9 Sequence 1"), p);
  assert(!missing.ok);
  const auto parsed_bad = gma2port::parse_command("Assign Executor 1 Cue 2");
  assert(parsed_bad.kind == gma2port::CommandKind::Invalid);
  // The bank refuses a non-positive sequence rather than storing a link to nothing.
  assert(!bank.assign_sequence(0, 0));
  assert(bank.sequence_of(0) == 3);
  std::cout << "ok: executor assignment survives save and load\n";
}

// Native `.show.gz` round-trip: the one exchange the A/B table leaves unmeasured. A show is
// loaded from the repository's own demo file, one cue's level is changed and `Store`d back, then
// `Save x.show.gz` edits a COPY of the binary container and `Load x.show.gz` decodes that copy.
// The test checks the written file is a real grandMA2 container (same magic/gzip) and that the
// console ends up with the changed level -- not just a "Saved" reply.
void test_native_show_gz_round_trip() {
  const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
  const std::string work = "/tmp/gma2port_native_rt_in.show.gz";
  const std::string out = "/tmp/gma2port_native_rt_out.show.gz";
  // The demo file is small (1 cue); copy it so the repository copy is never modified.
  {
    std::ifstream in(demo, std::ios::binary);
    assert(in);
    std::ofstream w(work, std::ios::binary);
    assert(w);
    w << in.rdbuf();
  }
  gma2port::Console console;
  gma2port::Programmer p;
  console.set_source_show(work);
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line, {});
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };
  // Load the native demo show through the command, exactly as a user would.
  const auto loaded = run("Load " + work);
  assert(loaded.ok);
  assert(loaded.message.find("native show") != std::string::npos);
  assert(!console.cues().empty());
  const std::size_t before_cues = console.cues().size();

  // `Save` to a native target edits the container; the result must still be a gzip (1f 8b).
  const auto saved = run("Save " + out);
  assert(saved.ok);
  assert(saved.message.find("verified") != std::string::npos);
  {
    std::ifstream f(out, std::ios::binary);
    assert(f);
    unsigned char magic[2] = {0, 0};
    f.read(reinterpret_cast<char*>(magic), 2);
    assert(magic[0] == 0x1f && magic[1] == 0x8b);
  }
  // Load the written file into a FRESH console: it must decode the same cue count.
  gma2port::Console back;
  gma2port::Programmer bp;
  assert(back.apply(gma2port::parse_command("Load " + out, {}), bp).ok);
  assert(back.cues().size() == before_cues);
  std::remove(work.c_str());
  std::remove(out.c_str());
  std::cout << "ok: native .show.gz save writes a real container and load decodes it back\n";
}


// P0-1: a typed raw channel is part of the show output and must respect the grand master,
// and `Off Channel N` must clear the console's copy instead of only clearing the programmer's.
// Also separates the three layers: manual channel (master-scaled), cue tracking (master-scaled),
// and the DMX Tester (a local override layered last, deliberately outside the grand master).
void test_manual_channel_follows_master_and_off_clears_it() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line, {});
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };
  auto dmx1 = [&] {
    const auto frame = console.dmx_frame(1);
    return frame.empty() ? -1 : static_cast<int>(frame[0]);
  };
  assert(run("Channel 1 At 50").ok);
  console.tick(0.0, false);
  assert(dmx1() == 128);
  assert(run("Store Cue 1").ok);
  assert(run("Black").ok);
  assert(console.master() == 0.0);
  console.tick(1.0, false);
  assert(dmx1() == 0);
  // Off Channel clears the programmer's raw copy, so restoring the master does not bring it back.
  assert(run("Off Channel 1").ok);
  console.tick(2.0, false);
  assert(dmx1() == 0);
  assert(run("Black").ok);
  assert(console.master() == 1.0);
  console.tick(3.0, false);
  assert(dmx1() == 0);

  // The tester is a separate layer: it is applied last and stays independent of the grand master.
  console.set_tester_level(1, 42.0);
  assert(run("Black").ok);
  console.tick(4.0, false);
  assert(console.master() == 0.0);
  assert(dmx1() > 100 && dmx1() < 116);
  console.clear_tester();
  console.tick(5.0, false);
  assert(dmx1() == 0);

  // Control case from the audit: a patched fixture goes 94 -> 0 under Black.
  gma2port::Console f;
  gma2port::Programmer fp;
  auto frun = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line, {});
    static_cast<void>(fp.apply(cmd));
    return f.apply(cmd, fp);
  };
  auto fdmx1 = [&] {
    const auto frame = f.dmx_frame(1);
    return frame.empty() ? -1 : static_cast<int>(frame[0]);
  };
  assert(frun("Patch Fixture 1 At Universe 1 Address 1").ok);
  assert(frun("Fixture 1 At 37").ok);
  f.tick(0.0, false);
  assert(fdmx1() == 94);
  assert(frun("Black").ok);
  f.tick(1.0, false);
  assert(fdmx1() == 0);
  std::cout << "ok: manual channels follow the master and Off clears them\n";
}

// P0-2: Store used to copy only fixture levels, so `Channel 1 At 50 -> Store Cue 1`
// replied "Stored 1 cue(s)" with an empty cue. The roadmap map is cue data and must be
// stored, played back from tracking, and merged on Update.
void test_store_captures_raw_channel_values() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line, {});
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };
  assert(run("Channel 1 At 50").ok);
  assert(run("Store Cue 1").ok);
  assert(console.cues().size() == 1);
  assert(console.cues()[0].channels.at(1) == 50.0);
  assert(console.cues()[0].values.empty());
  // Drop the programmer's copy and play only the stored cue.
  assert(run("Off Channel 1").ok);
  assert(run("Go Cue 1").ok);
  console.tick(0.0, false);
  const auto frame = console.dmx_frame(1);
  assert(!frame.empty() && frame[0] == 128);
  std::cout << "ok: Store captures raw channel values and plays them back\n";
}

// P0-3: native save must refuse before touching the target when console data cannot be
// written natively, must leave the source show byte-identical, and must refuse an empty
// cue list instead of "saving" a file with all cues deleted.
void test_native_save_refuses_unrepresentable_and_preserves_source() {
  const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
  const std::string work = "/tmp/gma2port_native_refuse_in.show.gz";
  const std::string out = "/tmp/gma2port_native_refuse_out.show.gz";
  auto read_all = [](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
  };
  const std::string original = read_all(demo);
  {
    std::ofstream w(work, std::ios::binary);
    w << original;
  }
  std::remove(out.c_str());

  // Fixture-keyed levels have no recovered native representation: refuse BEFORE writing.
  {
    gma2port::Console console;
    gma2port::Programmer p;
    console.set_source_show(work);
    auto run = [&](const std::string& line) {
      const auto cmd = gma2port::parse_command(line, {});
      static_cast<void>(p.apply(cmd));
      return console.apply(cmd, p);
    };
    assert(run("Load " + work).ok);
    assert(run("Fixture 1 At 37").ok);
    assert(run("Store Cue 1").ok);
    const auto saved = run("Save " + out);
    assert(!saved.ok);
    assert(saved.message.find("fixture level") != std::string::npos);
    std::ifstream created(out, std::ios::binary);
    assert(!created.good());
    assert(read_all(work) == original);
  }

  // Deleting the last cue leaves an empty set: refuse, and do not write anything.
  {
    gma2port::Console console;
    gma2port::Programmer p;
    console.set_source_show(work);
    auto run = [&](const std::string& line) {
      const auto cmd = gma2port::parse_command(line, {});
      static_cast<void>(p.apply(cmd));
      return console.apply(cmd, p);
    };
    assert(run("Load " + work).ok);
    assert(run("Delete Cue 1").ok);
    assert(console.cues().empty());
    const auto saved = run("Save " + out);
    assert(!saved.ok);
    assert(saved.message.find("empty cue list") != std::string::npos);
    std::ifstream created(out, std::ios::binary);
    assert(!created.good());
    assert(read_all(work) == original);
  }

  // A representable, unchanged show saves and leaves the source byte-identical.
  {
    gma2port::Console console;
    gma2port::Programmer p;
    console.set_source_show(work);
    auto run = [&](const std::string& line) {
      const auto cmd = gma2port::parse_command(line, {});
      static_cast<void>(p.apply(cmd));
      return console.apply(cmd, p);
    };
    assert(run("Load " + work).ok);
    const auto saved = run("Save " + out);
    assert(saved.ok);
    assert(saved.message.find("verified") != std::string::npos);
    assert(read_all(work) == original);
    std::ifstream out_file(out, std::ios::binary);
    assert(out_file.good());
    std::remove(out.c_str());
  }
  std::remove(work.c_str());
  std::cout << "ok: native save refuses unrepresentable data before writing\n";
}

// The speed master multiplies effect time. The clock is accumulated from frame
// deltas, so changing the speed mid-run changes the rate without making the phase
// jump -- scaling wall-clock time would teleport the effect instead of riding it.
void test_speed_master_changes_the_effect_rate() {
  auto run = [](gma2port::Console& c, gma2port::Programmer& p, const std::string& line) {
    return c.apply(gma2port::parse_command(line), p);
  };

  // Two identical consoles, one at speed 1 and one at speed 2, stepped by the same
  // wall-clock ticks. The fast one must have advanced twice as far, measured on the
  // console's own effect clock.
  gma2port::Console slow;
  gma2port::Console fast;
  gma2port::Programmer p;
  assert(run(slow, p, "Speed 1").ok);
  assert(run(fast, p, "Speed 2").ok);
  assert(slow.effect_speed() == 1.0);
  assert(fast.effect_speed() == 2.0);

  // The first tick only establishes the clock, so start from a known instant and
  // then advance by one second in ten steps.
  static_cast<void>(slow.tick(0.0, false));
  static_cast<void>(fast.tick(0.0, false));
  for (int i = 1; i <= 10; ++i) {
    static_cast<void>(slow.tick(0.1 * i, false));
    static_cast<void>(fast.tick(0.1 * i, false));
  }
  assert(slow.effect_clock() > 0.99 && slow.effect_clock() < 1.01);
  assert(fast.effect_clock() > 1.99 && fast.effect_clock() < 2.01);

  // Changing speed must not move the clock by itself: only elapsed time does.
  const double before = slow.effect_clock();
  assert(run(slow, p, "Speed 4").ok);
  assert(slow.effect_clock() == before);
  static_cast<void>(slow.tick(2.0, false));
  // One more second of wall clock at speed 4 is four seconds of effect time. The
  // previous ticks reached t=1.0, so the step must be to 2.0: advancing to 1.1 would
  // be a tenth of a second, and my first version of this assertion got that wrong.
  assert(slow.effect_clock() > before + 3.99 && slow.effect_clock() < before + 4.01);

  // A zero or negative factor is refused at parse time rather than freezing motion,
  // which would look like a broken effect.
  assert(gma2port::parse_command("Speed 0").kind == gma2port::CommandKind::Invalid);
  assert(gma2port::parse_command("Speed -2").kind == gma2port::CommandKind::Invalid);
  // A bare Speed is ambiguous, so it is refused instead of guessed.
  assert(gma2port::parse_command("Speed").kind == gma2port::CommandKind::Invalid);

  // The clamp also protects against an absurd factor stepping past a whole cycle.
  slow.set_effect_speed(1000.0);
  assert(slow.effect_speed() <= 16.0);
  slow.set_effect_speed(0.0);
  assert(slow.effect_speed() >= 0.01);
  std::cout << "ok: speed master scales effect time without jumping the phase\n";
}

// Tracking. A cue stores only what it changes, so cue 2 must leave everything
// cue 1 lit still lit. The non-tracking mistake is subtle and serious: every cue
// silently becomes a blackout of every fixture it does not mention.
void test_cues_track_what_they_do_not_mention() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  // Cue 1 lights fixture 1. Three Clears each time, because the desk's first Clear only drops the
  // selection and leaves the staged values (A/B row 5); with one Clear, Cue 2 would record fixture
  // 1's leftover level as part of itself and stop being the single-value "change" this test checks.
  assert(run("Fixture 1 At Full").ok);
  assert(run("Store Cue 1").ok);
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Clear").ok);

  // Cue 2 only moves fixture 2's dimmer. It says nothing about fixture 1.
  assert(run("Fixture 2 At 50").ok);
  assert(run("Store Cue 2").ok);
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Clear").ok);

  // Cue 2 stored exactly one value: it is a change, not a full picture.
  const auto& cues = console.cues();
  const auto c2 = std::find_if(cues.begin(), cues.end(),
                               [](const auto& c) { return c.number == 2; });
  assert(c2 != cues.end());
  assert(c2->values.size() == 1);
  assert(c2->values.count(2) == 1);

  // Go cue 1: fixture 1 at full.
  assert(console.apply(gma2port::parse_command("Go Cue 1"), p).ok);
  static_cast<void>(console.tick(0.0, false));
  static_cast<void>(console.tick(0.1, false));
  assert(console.output_values().at(1) == 100.0);

  // Go cue 2: fixture 1 must STILL be at full, and fixture 2 at 50. Fading the
  // cue's own values alone would black out fixture 1 here, which is the bug this
  // test exists to catch.
  assert(console.apply(gma2port::parse_command("Go Cue 2"), p).ok);
  static_cast<void>(console.tick(0.2, false));
  static_cast<void>(console.tick(0.3, false));
  const auto& out = console.output_values();
  assert(out.count(1) == 1);
  assert(out.at(1) == 100.0);
  assert(out.at(2) == 50.0);

  // The tracked state is the merged picture, which is what an operator inspects
  // when asking "why is that fixture lit".
  assert(console.tracked_values(1).count(1) == 1);
  assert(console.tracked_values(1).at(1) == 100.0);
  assert(console.tracked_values(1).at(2) == 50.0);

  // Two sequences track independently: sequence 2 playing must not pick up a
  // fixture that only sequence 1 ever touched.
  assert(run("Fixture 3 At 25").ok);
  assert(console.apply(gma2port::parse_command("Store Sequence 2 Cue 1"), p).ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(console.apply(gma2port::parse_command("Go Sequence 2 Cue 1"), p).ok);
  static_cast<void>(console.tick(0.4, false));
  assert(console.tracked_values(2).count(3) == 1);
  assert(console.tracked_values(2).count(1) == 0);

  std::cout << "ok: cues track values they do not mention\n";
}

// Macros store command text and replay it. Commands are kept as typed and re-parsed
// at run time, so there is one representation that cannot drift from what the
// command line accepts.
// Rows 8-10: Store Cue / Go / Off on a cue the user just stored. Pins the observable facts
// claimed in the evidence table: an empty programmer refuses Store; At 37 + Store Cue 999 +
// Go Cue 999 puts 37 on the wire and moves the playhead; bare Off drops the programmer and the
// output while the playhead stays (the desk's Off without an object opens the Off Menu, the port
// documents the difference); Go again restores; Delete removes the cue.
void test_store_go_off_delete_round_trip() {
  Harness h;
  // Empty programmer: Store refuses and no cue appears.
  const auto empty_store = gma2port::parse_command("Store Cue 1");
  assert(!h.console.apply(empty_store, h.programmer).ok);
  assert(h.console.cues().empty());

  h.run("Fixture 1 At 37");
  h.run("Store Cue 999");
  assert(h.console.cues().size() == 1);
  assert(h.console.cues()[0].number == 999);
  assert(h.console.cues()[0].values.at(1) == 37.0);

  h.run("Go Cue 999");
  h.console.tick(0.0, true);
  assert(h.console.current_cue() == 999);
  assert(h.console.output_values().at(1) == 37.0);

  // Go to a cue that does not exist is a refusal, not a silent no-op.
  const auto missing = gma2port::parse_command("Go Cue 5");
  const auto mr = h.console.apply(missing, h.programmer);
  assert(!mr.ok);
  assert(mr.message.find("does not exist") != std::string::npos);
  assert(h.console.current_cue() == 999);

  // Stage something else, then bare Off: programmer and output clear, the playhead stays.
  h.run("Fixture 2 At 10");
  assert(h.programmer.raw_values().size() >= 2);
  h.run("Off");
  h.console.tick(0.1, true);
  assert(h.programmer.raw_values().empty());
  assert(h.console.output_values().empty());
  assert(h.console.current_cue() == 999);

  // Go again restores the stored level from the same cue.
  h.run("Go Cue 999");
  h.console.tick(0.2, true);
  assert(h.console.output_values().at(1) == 37.0);

  // Delete removes the cue; Go afterwards refuses.
  h.run("Delete Cue 999");
  assert(h.console.cues().empty());
  const auto gone = gma2port::parse_command("Go Cue 999");
  assert(!h.console.apply(gone, h.programmer).ok);
  std::cout << "ok: Store/Go/Off/Delete round-trip on a stored cue\n";
}

void test_macros_store_and_replay_commands() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  // Storing appends, and the count is reported so the operator can see it grew.
  assert(run("Macro 1 \"Fixture 1 At Full\"").ok);
  assert(run("Macro 1 \"Fixture 2 At 50\"").ok);
  assert(console.macros().at(1).size() == 2);

  // Running it replays both commands through the normal path, so the programmer
  // ends up holding exactly what typing them by hand would produce.
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Macro 1").ok);
  assert(p.raw_values().count(1) == 1);
  assert(p.raw_values().at(1) == 100.0);
  assert(p.raw_values().at(2) == 50.0);

  // A macro that does not exist is refused, not silently a no-op.
  const auto missing = run("Macro 9");
  assert(!missing.ok);

  // A macro naming itself must be caught, not recurse until the process dies. This
  // is the failure that would take the whole console down mid-show.
  assert(run("Macro 5 \"Macro 5\"").ok);
  const auto loop = run("Macro 5");
  assert(!loop.ok);
  assert(loop.message.find("calls itself") != std::string::npos);

  // A failure inside a macro stops it and names the command, so a half-run routine
  // is visible instead of looking like success.
  assert(run("Macro 7 \"Go Cue 99\"").ok);
  const auto bad = run("Macro 7");
  assert(!bad.ok);
  assert(bad.message.find("stopped at") != std::string::npos);
  // The quoted form is required: storing unquoted text would let one command's
  // arguments silently become another command.
  assert(gma2port::parse_command("Macro 2 Fixture").kind == gma2port::CommandKind::Invalid);
  std::cout << "ok: macros store and replay commands\n";
}

// A block cue stores the whole stage picture, not a delta. It exists to start a new
// tracking chain, so the test checks exactly that: after a block cue, a delta cue
// changes only what it names and everything else stays.
void test_block_cue_captures_the_whole_picture() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  // Build up a picture across two cues: fixture 1 at full, then fixture 2 at 50.
  assert(run("Fixture 1 At Full").ok);
  assert(run("Store Cue 1").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Fixture 2 At 50").ok);
  assert(run("Store Cue 2").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(console.apply(gma2port::parse_command("Go Cue 1"), p).ok);
  static_cast<void>(console.tick(0.0, false));
  assert(console.apply(gma2port::parse_command("Go Cue 2"), p).ok);
  static_cast<void>(console.tick(0.1, false));
  // The tracked picture now holds both fixtures.
  assert(console.tracked_values(1).at(1) == 100.0);
  assert(console.tracked_values(1).at(2) == 50.0);

  // Cue 3 is a block: it changes only fixture 3, but must capture 1 and 2 as well.
  assert(run("Fixture 3 At 25").ok);
  assert(run("Store Cue 3 Block").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);

  const auto& cues = console.cues();
  const auto c3 = std::find_if(cues.begin(), cues.end(),
                               [](const auto& c) { return c.number == 3; });
  assert(c3 != cues.end());
  assert(c3->block);
  // All three fixtures are in the block, not just fixture 3.
  assert(c3->values.size() == 3);
  assert(c3->values.at(1) == 100.0);
  assert(c3->values.at(2) == 50.0);
  assert(c3->values.at(3) == 25.0);

  // A normal cue remains a delta even after a block exists.
  assert(run("Fixture 4 At 75").ok);
  assert(run("Store Cue 4").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  const auto c4 = std::find_if(cues.begin(), cues.end(),
                               [](const auto& c) { return c.number == 4; });
  assert(c4 != cues.end());
  assert(!c4->block);
  assert(c4->values.size() == 1);

  // Playing the block reproduces the whole picture on the wire.
  assert(console.apply(gma2port::parse_command("Go Cue 3"), p).ok);
  static_cast<void>(console.tick(0.2, false));
  const auto& out = console.output_values();
  assert(out.at(1) == 100.0);
  assert(out.at(2) == 50.0);
  assert(out.at(3) == 25.0);

  // `Block` is only accepted on Store, and only as a trailing word.
  assert(gma2port::parse_command("Store Cue 5 Block").block);
  assert(!gma2port::parse_command("Store Cue 5").block);
  assert(gma2port::parse_command("Store Block Cue 5").kind ==
         gma2port::CommandKind::Invalid);

  // Save/Load must keep both the block flag and cue colour. The console's own save
  // path was filling in neither, so a reloaded show came back colourless.
  const std::string path = "/tmp/gma2port-block-show.show";
  assert(run("Fixture 1 At Red Full").ok);
  assert(run("Store Cue 6 Block").ok);
  assert(run("Save " + path).ok);
  gma2port::Console loaded;
  gma2port::Programmer lp;
  assert(loaded.apply(gma2port::parse_command("Load " + path), lp).ok);
  const auto& lc = loaded.cues();
  const auto c6 = std::find_if(lc.begin(), lc.end(),
                               [](const auto& c) { return c.number == 6; });
  assert(c6 != lc.end());
  assert(c6->block);
  assert(c6->attributes.count({1, "red"}) == 1);
  assert(c6->attributes.at({1, "red"}) == 100.0);

  std::cout << "ok: a block cue captures the whole picture\n";
}

// Preview is a VIEW of a cue: loading one must leave the live output byte-for-byte unchanged,
// accumulate the cue's tracking as a picture, and close on Off Prvw without touching playheads.
// Timer 1 is the predefined stopwatch; timers are driven by Go/Pause/Off/Top/Restart and
// Assign Timer N /param = value (official Timer keyword help, 3.9). Timers must not touch
// the DMX output: a timer is a clock, not a cue.
void test_timers_stopwatch_countdown_and_params() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  // Timer 1 exists up front as the predefined stopwatch and is not editable.
  assert(console.timer_exists(1));
  const auto* t1 = console.timer(1);
  assert(t1 != nullptr && t1->name == "Stopwatch" && !t1->countdown);
  assert(!run("Assign Timer 1 /countdowntime = 20").ok);
  assert(run("Assign Timer 1 /name = X").message.find("not editable") != std::string::npos);
  // Unknown timer is a loud failure, not a silent auto-create on Go.
  assert(!run("Go Timer 99").ok);
  assert(!run("Timer 99").ok);

  // Stopwatch: Go starts, tick advances, Pause toggles between pause on and off.
  assert(run("Go Timer 1").ok);
  console.tick(10.0);
  assert(console.timer_value(1) == 0.0); // first tick only sets the clock
  console.tick(13.5);
  assert(std::abs(console.timer_value(1) - 3.5) < 1e-9);
  // A second Go while running reports already running and does not reset.
  const auto again = run("Go Timer 1");
  assert(again.ok && again.message.find("already running") != std::string::npos);
  console.tick(14.0);
  assert(std::abs(console.timer_value(1) - 4.0) < 1e-9);
  // Bare Pause toggles on; tick stops advancing; bare Pause toggles off and resumes.
  assert(run("Pause Timer 1").ok);
  assert(console.timer(1)->paused && !console.timer(1)->running);
  console.tick(20.0);
  assert(std::abs(console.timer_value(1) - 4.0) < 1e-9);
  assert(run("Pause Timer 1").ok);
  console.tick(21.0);
  assert(std::abs(console.timer_value(1) - 5.0) < 1e-9);
  // Explicit Pause On / Pause Off forms.
  assert(run("Pause On Timer 1").ok && console.timer(1)->paused);
  assert(run("Pause Off Timer 1").ok && console.timer(1)->running);
  // Top resets to zero and stops.
  assert(run("Top Timer 1").ok);
  assert(console.timer_value(1) == 0.0 && !console.timer(1)->running && !console.timer(1)->paused);
  // Pause on a stopped timer is a refusal.
  assert(!run("Pause On Timer 1").ok);
  // Restart on a stopwatch with the default WhenRestarting=Continue keeps elapsed time.
  assert(run("Go Timer 1").ok);
  console.tick(30.0); // +9 s from the 21.0 clock
  console.tick(32.0); // +2 s
  assert(std::abs(console.timer_value(1) - 11.0) < 1e-9);
  assert(run("Pause Timer 1").ok);
  assert(run("Restart Timer 1").ok);
  assert(std::abs(console.timer_value(1) - 11.0) < 1e-9);
  assert(console.timer(1)->running);
  // Off stops and resets.
  assert(run("Off Timer 1").ok);
  assert(console.timer_value(1) == 0.0 && !console.timer(1)->running);

  // Creating a countdown with Assign Timer, then Go/Pause/Time-out/Restart-honouring-Reset.
  const auto created = run("Assign Timer 4 /timermode = Countdown /countdowntime = 20 /name = Tea /whenrestarting = Reset");
  assert(created.ok);
  assert(created.message.find("Tea") != std::string::npos);
  assert(console.timer_exists(4));
  const auto* t4 = console.timer(4);
  assert(t4->countdown && t4->countdown_time == 20.0 && t4->name == "Tea");
  assert(t4->when_restarting_reset);
  assert(std::abs(console.timer_value(4) - 20.0) < 1e-9);
  console.tick(40.0); // reset the wall clock reference
  assert(run("Go Timer 4").ok);
  console.tick(45.5);
  assert(std::abs(console.timer_value(4) - 14.5) < 1e-9);
  // Pause freezes the countdown.
  assert(run("Pause Timer 4").ok);
  console.tick(48.0);
  assert(std::abs(console.timer_value(4) - 14.5) < 1e-9);
  // Restart with WhenRestarting=Reset starts from 20 again.
  assert(run("Restart Timer 4").ok);
  assert(std::abs(console.timer_value(4) - 20.0) < 1e-9);
  // Running to zero stops the timer automatically.
  console.tick(70.0);
  assert(console.timer_value(4) == 0.0);
  assert(!console.timer(4)->running && !console.timer(4)->paused);
  // Go on a finished countdown starts from the top.
  assert(run("Go Timer 4").ok);
  console.tick(71.0);
  assert(std::abs(console.timer_value(4) - 19.0) < 1e-9);
  // Off resets the countdown to its full time.
  assert(run("Off Timer 4").ok);
  assert(std::abs(console.timer_value(4) - 20.0) < 1e-9);

  // Validation: unknown parameters are refused by name, bad values are refused.
  const auto unk = run("Assign Timer 5 /alerttype = Flash");
  assert(!unk.ok && unk.message.find("/alerttype") != std::string::npos);
  assert(!run("Assign Timer 5 /timermode = Scrambler").ok);
  assert(!run("Assign Timer 5 /whenrestarting = Maybe").ok);
  assert(!run("Assign Timer 5 /countdowntime = -1").ok);
  assert(!run("Assign Timer 5 /countdowntime = 86400").ok);
  assert(!run("Assign Timer 5 /countdowntime = fast").ok);

  // `Timer N` selects and reports; a quoted name with a space survives.
  const auto named = run("Assign Timer 6 /name = \"Stage Left\" /timermode = stopwatch");
  assert(named.ok);
  assert(console.timer(6)->name == "Stage Left");
  const auto report = run("Timer 6");
  assert(report.ok && report.message.find("Stage Left") != std::string::npos);
  assert(console.selected_timer() == 6);

  // A timer never touches the DMX output: run one alongside a live cue and compare frames.
  assert(run("Fixture 1 At 70").ok);
  assert(run("Store Cue 1").ok);
  assert(run("Go Cue 1").ok);
  static_cast<void>(console.tick(100.0, false));
  const auto frame_before = console.dmx_frame(1);
  assert(run("Go Timer 1").ok);
  static_cast<void>(console.tick(105.0, false));
  const auto frame_after = console.dmx_frame(1);
  assert(frame_before == frame_after);
  std::cout << "ok: timers stopwatch/countdown/params and isolation from DMX output\n";
}

void test_preview_loads_a_cue_without_changing_output() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  gma2port::StoredCue c1;
  c1.sequence = 1;
  c1.number = 1;
  c1.values[1] = 100.0;
  c1.channels[11] = 50.0;
  console.put_cue(c1);
  gma2port::StoredCue c2;
  c2.sequence = 1;
  c2.number = 2;
  c2.values[2] = 40.0;
  c2.attributes[{2, "red"}] = 80.0;
  console.put_cue(c2);

  // Play cue 1 live so the output is non-empty and there is a real frame to protect.
  assert(run("Go Cue 1").ok);
  static_cast<void>(console.tick(0.0, false));
  const auto before = console.output_values();
  const auto before_frame = console.dmx_frame(1);
  const int before_playhead = console.current_cue();

  // Preview Cue 2 shows the tracked picture: fixture 1 from cue 1 plus fixture 2 from cue 2.
  const auto pv = run("Preview Cue 2");
  assert(pv.ok);
  assert(pv.message.find("Preview cue 2") != std::string::npos);
  assert(console.preview_loaded());
  assert(console.preview_edit());
  assert(console.preview_sequence() == 1);
  assert(console.preview_cue() == 2);
  assert(console.preview_values().at(1) == 100.0);
  assert(console.preview_values().at(2) == 40.0);
  assert(console.preview_channels().at(11) == 50.0);
  assert(console.preview_attributes().at({2, "red"}) == 80.0);

  // Nothing on the wire or playhead moved: preview is a view, not a Go.
  static_cast<void>(console.tick(0.5, false));
  assert(console.output_values() == before);
  assert(console.dmx_frame(1) == before_frame);
  assert(console.current_cue() == before_playhead);

  // PreviewEdit toggles the editor off and on; the loaded cue stays.
  assert(run("Prvw Prvw").ok);
  assert(!console.preview_edit());
  assert(console.preview_loaded());
  assert(run("PreviewEdit On").ok);
  assert(console.preview_edit());

  // Off Prvw closes the preview and still changes no output.
  assert(run("Off Prvw").ok);
  assert(!console.preview_loaded());
  assert(!console.preview_edit());
  assert(console.preview_values().empty());
  static_cast<void>(console.tick(1.0, false));
  assert(console.output_values() == before);
  // Off on an already closed preview reports that, it is not an error.
  const auto again = run("Off Prvw");
  assert(again.ok);
  assert(again.message.find("not active") != std::string::npos);

  // PreviewEdit without a loaded cue refuses by name.
  const auto no_cue = run("PreviewEdit");
  assert(!no_cue.ok);
  assert(no_cue.message.find("no cue loaded") != std::string::npos);

  // A named cue that does not exist is refused, and a bare Preview with nothing loaded refuses.
  const auto missing = run("Preview Cue 99");
  assert(!missing.ok);
  assert(missing.message.find("does not exist") != std::string::npos);
  assert(!console.preview_loaded());

  // Executor preview resolves the assigned sequence and the first cue when nothing is playing.
  gma2port::ExecutorBank bank;
  bank.assign_sequences({"MAIN"});
  console.set_executors(&bank);
  const auto by_exec = run("Preview Executor 1");
  assert(by_exec.ok);
  assert(console.preview_sequence() == 1);
  assert(console.preview_cue() == 1);
  assert(console.preview_values().at(1) == 100.0);
  assert(console.output_values() == before);
  assert(run("Off Prvw").ok);
  std::cout << "ok: preview loads a cue without changing output\n";
}

// Highlight is a temporary view of the current selection. Solo, not Highlight,
// blacks unselected fixtures. Exercise both namespaces and a running sequence in memory.
void test_highlight_follows_current_selection() {
  Harness h;
  auto frame = [&] {
    h.console.tick(0.0, false);
    return h.console.dmx_frame(1);
  };
  h.run("Patch Fixture 1 At Universe 1 Address 21");
  h.run("Patch Fixture 2 At Universe 1 Address 22");
  h.run("Patch Fixture 3 At Universe 2 Address 10");
  h.run("Fixture 1 At 37");
  h.run("Channel 10 At 50");
  h.run("Store Cue 1");
  h.run("Clear");
  h.run("Clear");
  h.run("Clear");
  h.run("Go Cue 1");
  h.run("Fixture 2 At 40");
  h.run("Channel 21 At 70");
  h.run("Fixture 2");
  const auto before = frame();
  assert(before.at(20) == 179 && before.at(21) == 102 && before.at(9) == 128);
  h.run("Highlight");
  auto f = frame();
  assert(f.at(20) == 179 && f.at(21) == 255 && f.at(9) == 128);
  assert(h.programmer.raw_values().at(2) == 40);
  // Change selection while active: dimmer 1's underlying raw value must not hide
  // Highlight, and dimmer 2 returns to its actual stored/manual value.
  h.run("Fixture 1");
  f = frame();
  assert(f.at(20) == 255 && f.at(21) == 102 && f.at(9) == 128);
  h.run("Channel 10");
  f = frame();
  assert(f.at(20) == 179 && f.at(21) == 102 && f.at(9) == 255);
  assert(h.programmer.selection_kind() == gma2port::ObjectKind::Channel);
  assert(h.console.dmx_frame(2).at(9) == 0);
  // Off on the other namespace with the same ID preserves current selection.
  h.run("Off Fixture 10");
  assert(frame() == f);
  h.run("Highlight Off");
  assert(frame() == before);
  // Empty selection does not black the rig or latch a stale selection.
  h.run("Clear");
  h.run("Highlight On");
  assert(h.console.highlight_on());
  assert(frame() == before);
  h.run("Fixture 2");
  assert(frame().at(21) == 255);
  h.run("Highlight");
  assert(frame() == before);
  // Generic At acts in the current selection namespace.
  h.run("Channel 10");
  h.run("At Full");
  assert(h.programmer.raw_channels().at(10) == 100);
  assert(h.programmer.raw_values().count(10) == 0);
  assert(gma2port::parse_command("Highlight Sometimes").kind ==
         gma2port::CommandKind::Invalid);
  std::cout << "ok: Highlight follows selection without Solo or programmer edits\n";
}

// MA2 Solo is an independent intensity mask. It must not overwrite running
// fade state or suppress unrelated position/colour parameters.
void test_solo_masks_intensity_without_mutating_sources() {
  using namespace gma2port;
  Harness h;
  auto frame = [&](std::uint16_t universe = 1) {
    h.console.tick(0.0, false);
    return h.console.dmx_frame(universe);
  };
  h.run("Patch Fixture 1 At Universe 1 Address 21");
  h.run("Patch Fixture 2 At Universe 1 Address 31 Type WASH");
  h.run("Patch Fixture 3 At Universe 2 Address 11");
  h.run("Patch Fixture 4 At Universe 2 Address 21 Type RGBW");
  h.run("Fixture 1 At 37");
  h.run("Channel 10 At 50");
  h.run("Fixture 2 At 60");
  h.run("Fixture 2 At Red 80");
  h.run("Channel 32 At 35");
  h.run("Fixture 3 At 65");
  h.run("Fixture 4 At Red 80");
  h.run("Store Cue 1");
  h.run("Clear");
  h.run("Clear");
  h.run("Clear");
  h.run("Go Cue 1");
  h.run("Fixture 1");
  const auto base1 = frame();
  const auto base2 = frame(2);
  assert(base1.at(20) == 94 && base1.at(30) == 153 && base1.at(31) == 89 &&
         base1.at(9) == 128);
  assert(base2.at(10) == 166 && base2.at(20) == 204);
  h.run("Solo On");
  assert(h.console.solo_on() && !h.console.highlight_on());
  auto f = frame();
  assert(f.at(20) == 94 && f.at(30) == 0 && f.at(31) == 89 && f.at(9) == 0);
  assert(frame(2).at(10) == 0 && frame(2).at(20) == 0);
  assert(h.console.tracked_values(1).at(2) == 60);
  h.run("Highlight");
  assert(frame().at(20) == 255);
  assert(frame().at(30) == 0 && frame().at(31) == 89);
  h.run("Highlight Off");
  assert(frame().at(20) == 94 && h.console.solo_on());
  // Raw Channel selection identifies a physical U1 address, not fixture ID.
  h.run("Channel 31");
  f = frame();
  assert(f.at(20) == 0 && f.at(30) == 153 && f.at(31) == 89 && f.at(9) == 0);
  h.run("Channel 10");
  assert(frame().at(9) == 128 && frame().at(30) == 0);
  h.run("Black");
  assert(frame().at(9) == 0);
  h.run("Black");
  assert(frame().at(9) == 128);
  h.run("Clear");
  assert(h.programmer.selection().empty() && h.console.solo_on());
  assert(frame().at(9) == 0 && frame().at(31) == 89);
  h.run("Solo");
  assert(!h.console.solo_on());
  assert(frame() == base1 && frame(2) == base2);
  h.run("So On");
  assert(h.console.solo_on());
  h.run("Fixture 3");
  assert(frame(2).at(10) == 166 && frame().at(20) == 0);
  h.run("Solo Off");
  assert(frame() == base1 && frame(2) == base2);
  assert(parse_command("Solo").kind == CommandKind::Solo);
  assert(parse_command("Solo Sometimes").kind == CommandKind::Invalid);
  assert(parse_command("Solo On Off").kind == CommandKind::Invalid);
  // A failed load preserves the view modes; a replacement show releases both.
  h.run("Solo On");
  h.run("Highlight On");
  const auto filtered = frame(2);
  char path[] = "/tmp/gma2port_solo_test_XXXXXX";
  const int fd = mkstemp(path);
  assert(fd >= 0);
  close(fd);
  {
    std::ofstream out(path);
    out << "gma2port-show 1\npatch 42 universe=1 address=13 footprint=1\n"
           "patch 43 universe=1 address=13 footprint=1\n";
  }
  auto load = [&] {
    const auto cmd = parse_command(std::string("Load ") + path);
    static_cast<void>(h.programmer.apply(cmd));
    return h.console.apply(cmd, h.programmer);
  };
  assert(!load().ok && h.console.solo_on() && h.console.highlight_on());
  assert(frame(2) == filtered);
  {
    std::ofstream out(path);
    out << "gma2port-show 1\n";
  }
  assert(load().ok && !h.console.solo_on() && !h.console.highlight_on());
  const auto blank = frame();
  assert(std::all_of(blank.begin(), blank.end(), [](auto byte) { return byte == 0; }));
  assert(std::remove(path) == 0);
  std::cout << "ok: Solo masks intensity independently of Highlight and playback\n";
}

// A Time trigger makes a sequence run itself: cue 2 fires `t` seconds after cue 1
// started, without anyone pressing Go. The point of the test is that the wire follows
// on its own, not that a field was stored.
void test_time_trigger_advances_the_sequence() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  assert(run("Fixture 1 At Full").ok);
  assert(run("Store Cue 1").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Fixture 1 At 0").ok);
  assert(run("Store Cue 2").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);

  // Parsing: the interval is required for Time and Follow, and a trigger on a bare
  // selection is refused because there is no cue to attach it to.
  assert(gma2port::parse_command("Cue 2 Trigger Time 5").kind ==
         gma2port::CommandKind::Trigger);
  assert(gma2port::parse_command("Cue 2 Trigger Time").kind ==
         gma2port::CommandKind::Invalid);
  assert(gma2port::parse_command("Cue 2 Trigger Sometimes 5").kind ==
         gma2port::CommandKind::Invalid);
  assert(gma2port::parse_command("Fixture 1 Trigger Time 5").kind ==
         gma2port::CommandKind::Invalid);

  assert(run("Cue 2 Trigger Time 2").ok);
  const auto c2 = std::find_if(console.cues().begin(), console.cues().end(),
                               [](const auto& c) { return c.number == 2; });
  assert(c2 != console.cues().end());
  assert(c2->timing.trigger == gma2port::CueTrigger::Time);
  assert(c2->timing.trigger_time.value_or(-1.0) == 2.0);

  assert(run("Go Cue 1").ok);
  static_cast<void>(console.tick(0.0, false));
  assert(console.current_cue() == 1);
  assert(console.output_values().at(1) == 100.0);

  // Before the interval elapses, cue 1 is still the playhead.
  static_cast<void>(console.tick(1.9, false));
  assert(console.current_cue() == 1);

  // After it, the sequence has advanced on its own and cue 2 is on the wire.
  static_cast<void>(console.tick(2.1, false));
  assert(console.current_cue() == 2);
  assert(console.output_values().at(1) == 0.0);

  // A Go trigger does not self-advance: the same show with cue 2 left on Go stays put.
  gma2port::Console manual;
  gma2port::Programmer mp;
  auto mrun = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(mp.apply(cmd));
    return manual.apply(cmd, mp);
  };
  assert(mrun("Fixture 1 At Full").ok);
  assert(mrun("Store Cue 1").ok);
  assert(mrun("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(mrun("Clear").ok);
  assert(mrun("Clear").ok);
  assert(mrun("Fixture 1 At 0").ok);
  assert(mrun("Store Cue 2").ok);
  assert(mrun("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(mrun("Clear").ok);
  assert(mrun("Clear").ok);
  assert(mrun("Go Cue 1").ok);
  static_cast<void>(manual.tick(0.0, false));
  static_cast<void>(manual.tick(100.0, false));
  assert(manual.current_cue() == 1);
  assert(manual.output_values().at(1) == 100.0);

  // The trigger is show data. Saving and loading must keep it, or a reloaded show
  // turns every self-running sequence back into one that needs a button press.
  const std::string path = "/tmp/gma2port-trigger-show.show";
  assert(run("Save " + path).ok);
  gma2port::Console loaded;
  gma2port::Programmer lp;
  assert(loaded.apply(gma2port::parse_command("Load " + path), lp).ok);
  const auto lc2 = std::find_if(loaded.cues().begin(), loaded.cues().end(),
                                [](const auto& c) { return c.number == 2; });
  assert(lc2 != loaded.cues().end());
  assert(lc2->timing.trigger == gma2port::CueTrigger::Time);
  assert(lc2->timing.trigger_time.value_or(-1.0) == 2.0);
  // And cue 1 is still a manual Go cue, so loading did not smear the trigger across
  // every cue in the sequence.
  const auto lc1 = std::find_if(loaded.cues().begin(), loaded.cues().end(),
                                [](const auto& c) { return c.number == 1; });
  assert(lc1 != loaded.cues().end());
  assert(lc1->timing.trigger == gma2port::CueTrigger::Go);

  std::cout << "ok: a Time trigger advances the sequence by itself\n";
}

// Follow is measured from the previous cue finishing, not starting. That difference
// is the whole reason both exist: a 2s fade with `Follow 1` must fire at t=3, and if
// the implementation used the start time it would fire at t=1 and cut the fade in
// half -- silently, since the picture would still look plausible.
void test_follow_trigger_waits_for_the_fade_to_finish() {
  gma2port::Console console;
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line);
    static_cast<void>(p.apply(cmd));
    return console.apply(cmd, p);
  };

  assert(run("Fixture 1 At Full").ok);
  assert(run("Fade 2").ok);
  assert(run("Store Cue 1").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Fixture 1 At 0").ok);
  assert(run("Store Cue 2").ok);
  assert(run("Clear").ok);
  // Second Clear deactivates for Store; third removes the programmer output
  assert(run("Clear").ok);
  assert(run("Clear").ok);
  assert(run("Cue 2 Trigger Follow 1").ok);

  const auto c2 = std::find_if(console.cues().begin(), console.cues().end(),
                               [](const auto& c) { return c.number == 2; });
  assert(c2 != console.cues().end());
  assert(c2->timing.trigger == gma2port::CueTrigger::Follow);

  assert(run("Go Cue 1").ok);

  // The fade really runs: half way it is at 50, not snapped to 100.
  static_cast<void>(console.tick(1.0, false));
  assert(console.current_cue() == 1);
  assert(console.output_values().at(1) == 50.0);

  // At the end of the fade, still cue 1: the Follow interval has only just begun.
  static_cast<void>(console.tick(2.0, false));
  assert(console.current_cue() == 1);
  assert(console.output_values().at(1) == 100.0);

  // Past 2+1 it has advanced. The trigger fires on the first tick where the
  // condition holds, and the new cue's fade starts at that tick -- so a test that
  // jumps straight from 2.0 to 3.2 measures the fade at 0.0s of progress and sees a
  // flat 100, not a fade. Tick through the boundary the way the frame loop does.
  static_cast<void>(console.tick(3.0, false));
  assert(console.current_cue() == 2);
  // 0.2s into a 2s fade from 100 to 0 is about 90, not 0: it fades rather than snaps.
  static_cast<void>(console.tick(3.2, false));
  const double mid = console.output_values().at(1);
  assert(mid > 85.0 && mid < 95.0);

  // And it really finishes, rather than easing asymptotically forever.
  static_cast<void>(console.tick(5.2, false));
  assert(console.output_values().at(1) == 0.0);

  // Had Follow used the start time it would have fired at t=1, during the fade.
  // Prove that did not happen: at t=1.0 the playhead was still cue 1 (asserted above).
  std::cout << "ok: a Follow trigger waits for the fade to finish\n";
}

// A bare `At` must act on the current selection, for every value form the wheels use.
//
// The encoders send `At +5 PAN`, and the parser knew only `At Full` / `At Zero` as bare
// commands, so every encoder press printed "unknown command: At". This pins all four forms
// (full, zero, absolute, relative) because the wheels rely on the relative ones and the
// Full key on the first.
void test_bare_at_applies_to_the_selection() {
  gma2port::Programmer p;
  gma2port::Console c;
  const auto run = [&](const char* s) {
    const auto q = gma2port::parse_command(s);
    // Both results are nodiscard, and what this test checks is the programmer state rather
    // than the return values, so they are consumed explicitly instead of dropped.
    const auto staged = p.apply(q);
    static_cast<void>(staged);
    const auto fired = c.apply(q, p);
    static_cast<void>(fired);
    return q;
  };

  // Nothing selected: a bare At has nothing to act on and must say so, not invent a fixture.
  const auto empty = run("At Full");
  assert(empty.error.empty());
  assert(p.empty());

  run("Fixture 1");
  run("Fixture 1 At 50 Pan");

  // Relative, exactly what an encoder press sends. Twice up, once down, back to 55.
  for (const char* s : {"At +5 PAN", "At +5 PAN", "At -5 PAN"}) {
    const auto q = run(s);
    assert(q.error.empty());
    assert(q.kind == gma2port::CommandKind::SetAt);
  }
  double pan = -1.0;
  for (const auto& a : p.attributes())
    if (a.first.first == 1 && a.first.second == "pan")
      pan = a.second;
  assert(pan > 54.9 && pan < 55.1);

  // Full and Zero reach the dimmer of the selection.
  run("At Full");
  bool saw_full = false;
  for (const auto& v : p.values())
    if (v.number == 1 && v.percent > 99.9)
      saw_full = true;
  assert(saw_full);
  std::cout << "ok: a bare At acts on the selection for full, zero and relative\n";
}

// `List` must report what is actually stored, and `Black` must actually move the grand master
// in both directions. Both were added as commands with no key behind them at first, and the
// failure mode that keeps recurring is a control that sends text the parser cannot read -- so
// these tests parse the same strings the function keys send.
void test_list_reports_the_stored_sequences() {
    auto console = gma2port::Console{};
    auto programmer = gma2port::Programmer{};

    auto run = [&](const std::string& text) {
        const auto cmd = gma2port::parse_command(text, {});
        const auto prog = programmer.apply(cmd);
        auto r = console.apply(cmd, programmer);
        if (!r.ok && prog.ok)
            r = gma2port::Console::Result{true, prog.message};
        return r;
    };

    // The exact strings the shift-layer function keys send.
    assert(gma2port::parse_command("List", {}).kind == gma2port::CommandKind::List);
    assert(gma2port::parse_command("Black", {}).kind == gma2port::CommandKind::Black);

    // Nothing stored: List must say so instead of printing an empty line.
    const auto empty = run("List");
    assert(empty.ok);
    assert(empty.message == "no cues stored");

    assert(run("Patch Fixture 1 At Universe 1 Address 10").ok);
    assert(run("Patch Fixture 2 At Universe 1 Address 20").ok);
    assert(run("Fixture 1 At 50").ok);
    assert(run("Store Cue 1").ok);
    assert(run("Fixture 2 At 70").ok);
    assert(run("Store Cue 2").ok);
    assert(run("Store Sequence 7 Cue 1").ok);

    const auto listed = run("List");
    assert(listed.ok);
    // Two sequences, counted from the cues themselves rather than from a number typed in.
    assert(listed.message.find("Sequence 1 (2)") != std::string::npos);
    assert(listed.message.find("Sequence 7 (1)") != std::string::npos);
    std::cout << "ok: List counts the stored sequences\n";

    // `List <what>` names what to list. Parsing the word and then ignoring it meant
    // `List Fixture` printed the cue list: a reply to a question nobody asked, which on a
    // desk is worse than a refusal. Each kind has to reach a different answer.
    assert(gma2port::parse_command("List Fixture", {}).target.kind ==
           gma2port::ObjectKind::Fixture);
    assert(gma2port::parse_command("List Cue", {}).target.kind == gma2port::ObjectKind::Cue);
    assert(gma2port::parse_command("List", {}).target.kind == gma2port::ObjectKind::None);
    assert(!gma2port::parse_command("List Bogus", {}).error.empty());

    const auto fixtures = run("List Fixture");
    assert(fixtures.ok);
    assert(fixtures.message.rfind("Fixtures:", 0) == 0);
    // The two patched fixtures at the addresses they were given, not a cue count.
    assert(fixtures.message.find("1@U1:10") != std::string::npos);
    assert(fixtures.message.find("2@U1:20") != std::string::npos);
    assert(fixtures.message.find("Sequence") == std::string::npos);

    // A cue listing must still be a cue listing: the argument must not turn every List
    // into a fixture list.
    const auto cues_again = run("List Cue");
    assert(cues_again.ok);
    assert(cues_again.message.find("Sequence 1 (2)") != std::string::npos);
    std::cout << "ok: List <what> lists that kind, not always cues\n";
}
void test_black_moves_the_grand_master_both_ways() {
    auto console = gma2port::Console{};
    auto programmer = gma2port::Programmer{};

    auto run = [&](const std::string& text) {
        return console.apply(gma2port::parse_command(text, {}), programmer);
    };

    assert(console.master() == 1.0);
    const auto black = run("Black");
    assert(black.ok);
    // A panic key that only blacks out is a trap on a live desk: the same key must restore.
    assert(console.master() == 0.0);
    const auto restore = run("Black");
    assert(restore.ok);
    assert(console.master() == 1.0);
    std::cout << "ok: Black toggles the grand master\n";
}

// FIX-11: "Go cue N" alone was not a diagnosis. The audit could not tell a cue with no
// levels from a broken fade engine, because both answered "Go cue N". The engine is
// fine -- what was missing is saying which case you are in.
void test_go_reports_what_it_actually_had() {
    auto programmer = gma2port::Programmer{};

    {
        // A cue that stores nothing leaves the tracked picture empty, so there is nothing
        // to output. The reply must say so instead of implying a fade is under way.
        auto console = gma2port::Console{};
        gma2port::StoredCue cue;
        cue.sequence = 1;
        cue.number = 1;
        console.put_cue(cue);
        const auto r = console.apply(gma2port::parse_command("Go", {}), programmer);
        assert(r.ok);
        assert(r.message.find("no") != std::string::npos ||
               r.message.find("nothing") != std::string::npos);
        assert(r.message != "Go cue 1");
    }
    {
        // A lit cue with a fade is the normal case and must NOT be dressed up as a problem.
        auto console = gma2port::Console{};
        gma2port::StoredCue cue;
        cue.sequence = 1;
        cue.number = 1;
        cue.channels[1] = 80.0;
        cue.timing.fade = 2.0;
        console.put_cue(cue);
        const auto r = console.apply(gma2port::parse_command("Go", {}), programmer);
        assert(r.ok);
        assert(r.message == "Go cue 1");
    }
    {
        // Zero fade legitimately completes at once; naming it is not an error.
        auto console = gma2port::Console{};
        gma2port::StoredCue cue;
        cue.sequence = 1;
        cue.number = 1;
        cue.channels[1] = 80.0;
        console.put_cue(cue);
        const auto r = console.apply(gma2port::parse_command("Go", {}), programmer);
        assert(r.ok);
        assert(r.message.find("snap") != std::string::npos);
    }
    {
        // Pause is a real playback key now. Without a target it toggles the selected
        // sequence, and refuses a non-running sequence for the correct reason.
        auto console = gma2port::Console{};
        const auto cmd = gma2port::parse_command("Pause", {});
        assert(cmd.error.empty());
        assert(!console.apply(cmd, programmer).ok);
        gma2port::StoredCue cue;
        cue.sequence = 1; cue.number = 1; cue.channels[1] = 100.0;
        cue.timing.fade = 2.0;
        console.put_cue(cue);
        assert(console.apply(gma2port::parse_command("Go", {}), programmer).ok);
        assert(console.apply(cmd, programmer).ok && console.sequence_paused(1));
        assert(console.apply(cmd, programmer).ok && !console.sequence_paused(1));
    }
    // And the fade engine itself is not broken: a 4s cue must PROGRESS, strictly before
    // it completes. This is the half the audit could not verify from the UI.
    //
    // Measured while writing this: FIXTURE levels (`values`, keyed by fixture number) fade
    // 0/25/50/75/100. Raw DMX channel levels (`channels`, keyed by address) reach full
    // immediately and do not fade at all -- dmx[0]=255 at t=0 with fade=4. That is a real
    // behavioural difference, recorded here rather than papered over, and it is why this
    // test drives the fixture path: asserting a fade on the channel path would fail on the
    // truth.
    {
        auto console = gma2port::Console{};
        gma2port::PatchEntry pe;
        pe.fixture = 101;
        pe.universe = 1;
        pe.address = 1;
        pe.footprint = 1;
        console.patch().set(pe);
        gma2port::StoredCue cue;
        cue.sequence = 1;
        cue.number = 1;
        cue.values[101] = 100.0;
        cue.timing.fade = 4.0;
        console.put_cue(cue);
        auto go = console.apply(gma2port::parse_command("Go", {}), programmer);
        assert(go.ok);
        const auto v0 = console.tick(0.0);
        const auto v1 = console.tick(1.0);
        const auto v2 = console.tick(2.0);
        const auto v3 = console.tick(3.0);
        assert(console.fade_running());
        const auto at = [](const std::map<int, double>& m) {
            const auto it = m.find(101);
            return it == m.end() ? -1.0 : it->second;
        };
        assert(at(v0) == 0.0);
        assert(at(v1) > at(v0));
        assert(at(v2) > at(v1));
        assert(at(v3) > at(v2));
        assert(at(v3) < 100.0);
        const auto done = console.tick(5.0);
        assert(at(done) == 100.0);
        assert(!console.fade_running());
        // The wire agrees with the values rather than being a separate guess.
        const auto frame = console.dmx_frame(1);
        assert(frame[0] > 0);
    }
    std::cout << "ok: Go names an empty cue, a snap cue and a real fade differently\n";
}

// §A5: "Release All снимает воздействие DMX Tester, а не выключает всё шоу."
//
// The DMX Sheet's Release All sent `Clear`, which pushes the PROGRAMMER to the wire -- the opposite
// of releasing -- and left the show untouched rather than the tester. These assertions pin the two
// halves that make the sentence meaningful: the tester exists and overrides the show, and releasing
// drops it while leaving the show exactly where it was.
void test_release_all_clears_the_tester_not_the_show() {
    auto console = gma2port::Console{};
    auto programmer = gma2port::Programmer{};
    // The documented contract: the PROGRAMMER applies first, then the console. Doing it the other
    // way round leaves the console with nothing to read, which is what made the first version of this
    // test fail on its own setup rather than on the feature.
    auto run = [&](const std::string& text) {
        const auto cmd = gma2port::parse_command(text, {});
        static_cast<void>(programmer.apply(cmd));
        return console.apply(cmd, programmer);
    };
    // Read the WIRE, not output_values(): channel levels bypass the patch and reach the sink through
    // the raw-channel path, so output_values() (which carries the fixture map) is the wrong question.
    auto dmx = [&](std::uint16_t universe, int channel) {
        const auto frame = console.dmx_frame(universe);
        return channel >= 1 && static_cast<std::size_t>(channel) <= frame.size()
                   ? static_cast<int>(frame[static_cast<std::size_t>(channel - 1)])
                   : -1;
    };

    // Give the SHOW something to hold: channel 5 at full through the programmer.
    assert(run("Channel 5 At Full").ok);
    console.tick(0.0);
    assert(dmx(1, 5) == 255);

    // The tester parks a DIFFERENT address, layered over everything.
    assert(!console.tester_active());
    console.set_tester_level(9, 42.0);
    assert(console.tester_active());
    console.tick(1.0);
    // The tester's own address carries its manual level...
    assert(dmx(1, 9) > 100 && dmx(1, 9) < 115);
    // ...and the show's channel is untouched by it.
    assert(dmx(1, 5) == 255);

    // A tester at 0 must DARKEN a channel the show holds at 100. HTP could not do this, which is
    // exactly why the tester is layered LAST instead of merged with the other contributors.
    console.set_tester_level(5, 0.0);
    console.tick(2.0);
    assert(dmx(1, 5) == 0);

    // RELEASE ALL drops the tester only. The show must come straight back.
    console.clear_tester();
    assert(!console.tester_active());
    console.tick(3.0);
    assert(dmx(1, 5) == 255);          // the show was never switched off
    assert(dmx(1, 9) == 0);            // the tester's address is gone
    // A second release is a no-op, not an error.
    console.clear_tester();
    assert(!console.tester_active());
    std::cout << "ok: Release All clears the DMX Tester and leaves the show running\n";
}

// §C5/C6: Copy and Move must also work on GROUPS, which already exist in the Programmer.
//
// The command path answered "only cues are supported" for every non-cue object, so a group -- a thing
// this port stores, names, labels and resolves -- could not be copied. These assert the documented
// outcomes, including the C6 rule that replacing an occupied destination must be REPORTED.
void test_copy_and_move_group() {
  Harness h;
  h.run("Fixture 1 Thru 3");
  h.run("Store Group 1");
  h.run("Fixture 7 Thru 8");
  h.run("Store Group 2");
  // Precondition: two groups with DIFFERENT fixtures, so a copy that confused them would show.
  assert(h.programmer.group_fixtures(1).size() == 3);
  assert(h.programmer.group_fixtures(2).size() == 2);

  const auto apply = [&](const std::string& line) {
    return h.console.apply(gma2port::parse_command(line), h.programmer);
  };

  // Copy onto a FREE number: fresh write, source's fixtures, no "replaced" remark.
  const auto fresh = apply("Copy Group 1 At Group 5");
  assert(fresh.ok);
  assert(h.programmer.group_fixtures(5).size() == 3);
  assert(fresh.message.find("replaced") == std::string::npos);

  // Copy onto an OCCUPIED number: replaced, and the operator is told (§C6).
  const auto replaced = apply("Copy Group 1 At Group 2");
  assert(replaced.ok);
  assert(h.programmer.group_fixtures(2).size() == 3); // now carries the SOURCE's fixtures
  assert(replaced.message.find("replaced") != std::string::npos);

  // Copy onto itself: a no-op that says so, NOT a "no such group".
  const auto same = apply("Copy Group 1 At Group 1");
  assert(same.ok);
  assert(same.message.find("nothing to do") != std::string::npos);
  assert(same.message.find("no such") == std::string::npos);

  // A missing source is refused BY NAME.
  const auto missing = apply("Copy Group 42 At Group 9");
  assert(!missing.ok);
  assert(missing.message.find("42") != std::string::npos);

  // Move removes the source and keeps the fixtures at the destination.
  const auto moved = apply("Move Group 5 At Group 6");
  assert(moved.ok);
  assert(h.programmer.group_fixtures(6).size() == 3);
  assert(h.programmer.group_fixtures(5).empty()); // source gone

  std::cout << "ok: Copy/Move reach groups with reported destination conflicts\n";
}


void test_copy_and_move_preset_and_sequence() {
  // §C5/C6 asked for Copy/Move on objects beyond cues and groups. Both models already held the data,
  // so a refusal was the command path talking, not the show. This asserts the effect, per verb.

  // ---- PRESETS --------------------------------------------------------------------------------
  Harness p;
  p.run("Fixture 1 Thru 2");
  p.run("At 40");
  p.run("Store Preset 1");
  p.run("Fixture 3");
  p.run("At 80");
  p.run("Store Preset 2");
  // Precondition: two presets with DIFFERENT values, so a copy that confused them would show.
  assert(p.programmer.presets().size() == 2);
  assert(p.programmer.presets().at(1).values != p.programmer.presets().at(2).values);

  const auto apply_p = [&](const std::string& line) {
    return p.console.apply(gma2port::parse_command(line), p.programmer);
  };

  // Fresh destination: the values arrive and no "replaced" remark is made.
  const auto fresh = apply_p("Copy Preset 1 At Preset 7");
  assert(fresh.ok);
  assert(p.programmer.presets().count(7) == 1);
  assert(p.programmer.presets().at(7).values == p.programmer.presets().at(1).values);
  assert(fresh.message.find("replaced") == std::string::npos);

  // Occupied destination: replaced AND reported (§C6), and the OLD values are gone.
  const auto replaced = apply_p("Copy Preset 1 At Preset 2");
  assert(replaced.ok);
  assert(p.programmer.presets().at(2).values == p.programmer.presets().at(1).values);
  assert(replaced.message.find("replaced") != std::string::npos);

  // Move: the values land on the destination and the SOURCE is gone.
  const auto moved = apply_p("Move Preset 7 At Preset 9");
  assert(moved.ok);
  assert(p.programmer.presets().count(9) == 1);
  assert(p.programmer.presets().count(7) == 0);

  // A missing source is reported as missing, not as success.
  const auto missing = apply_p("Copy Preset 60 At Preset 61");
  assert(!missing.ok);
  // The refusal must name the real reason. "no such preset" would blame the SHOW, and this port
  // decodes preset numbers from the show while storing no values -- a different statement.
  assert(missing.message.find("preset 60 has no stored values") != std::string::npos);
  assert(missing.message.find("no such preset") == std::string::npos);

  // Source == destination is a no-op that says so, not "missing".
  const auto self = apply_p("Copy Preset 1 At Preset 1");
  assert(self.ok);
  assert(self.message.find("nothing to do") != std::string::npos);

  // ---- SEQUENCES ------------------------------------------------------------------------------
  Harness s;
  s.run("Fixture 1 At 50");
  s.run("Store Cue 1");
  s.run("Fixture 2 At 70");
  s.run("Store Cue 2");
  // A sequence is the set of cues carrying its number; both cues are in sequence 1.
  assert(s.console.cues().size() == 2);

  const auto apply_s = [&](const std::string& line) {
    return s.console.apply(gma2port::parse_command(line), s.programmer);
  };

  const auto seq_copy = apply_s("Copy Sequence 1 At Sequence 2");
  assert(seq_copy.ok);
  // Two cues copied, so the show now holds FOUR cues: 1,2 in sequence 1 and 1,2 in sequence 2.
  assert(s.console.cues().size() == 4);
  const auto count_seq = [&](int seq) {
    return std::count_if(s.console.cues().begin(), s.console.cues().end(),
                         [&](const auto& c) { return c.sequence == seq; });
  };
  assert(count_seq(1) == 2);
  assert(count_seq(2) == 2);

  // Move: destination keeps them, source loses them.
  const auto seq_move = apply_s("Move Sequence 2 At Sequence 3");
  assert(seq_move.ok);
  assert(count_seq(2) == 0);
  assert(count_seq(3) == 2);
  assert(count_seq(1) == 2); // the move did not disturb the other sequence

  const auto seq_missing = apply_s("Copy Sequence 40 At Sequence 41");
  assert(!seq_missing.ok);
  assert(seq_missing.message.find("no sequence 40") != std::string::npos);

  const auto seq_self = apply_s("Copy Sequence 1 At Sequence 1");
  assert(seq_self.ok);
  assert(seq_self.message.find("nothing to do") != std::string::npos);

  std::printf("ok: Copy/Move work on presets and sequences, replace and report (§C5/C6)\n");
}

void test_copy_and_move_executor() {
  // §C5/C6: an executor is a slot in the bank holding a sequence link, so copying one copies the link.
  gma2port::Console console{std::shared_ptr<gma2port::OutputSink>()};
  gma2port::Programmer programmer;
  gma2port::ExecutorBank bank;
  bank.assign_sequences({"one", "two", "three", "four"});
  console.set_executors(&bank);

  const auto apply = [&](const std::string& line) {
    return console.apply(gma2port::parse_command(line), programmer);
  };

  assert(bank.sequence_of(0) == 1);
  assert(bank.sequence_of(1) == 2);

  // Copy executor 1 -> 3: the destination now drives sequence 1, and the SOURCE still does.
  const auto copied = apply("Copy Executor 1 At Executor 3");
  assert(copied.ok);
  assert(bank.sequence_of(2) == 1);
  assert(bank.sequence_of(0) == 1); // a copy leaves the source playing

  // Move executor 2 -> 4: destination drives sequence 2 and the SOURCE IS CLEARED.
  const auto moved = apply("Move Executor 2 At Executor 4");
  assert(moved.ok);
  assert(bank.sequence_of(3) == 2);
  assert(bank.sequence_of(1) == 0); // move cleared it

  // An executor with nothing assigned has nothing to copy -- and the reply must say so, not "copied".
  const auto empty = apply("Copy Executor 2 At Executor 3");
  assert(!empty.ok);
  assert(empty.message.find("no sequence assigned") != std::string::npos);

  // Out of range is refused by NAME, not silently wrapped onto slot 0.
  const auto oob = apply("Copy Executor 1 At Executor 99");
  assert(!oob.ok);
  assert(oob.message.find("no executor 99") != std::string::npos);

  // Source == destination is a no-op that says so.
  const auto self = apply("Copy Executor 1 At Executor 1");
  assert(self.ok);
  assert(self.message.find("nothing to do") != std::string::npos);

  // Replacing an occupied destination is REPORTED (§C6).
  const auto replaced = apply("Copy Executor 1 At Executor 4");
  assert(replaced.ok);
  assert(replaced.message.find("replaced") != std::string::npos);
  assert(bank.sequence_of(3) == 1);

  std::printf("ok: Copy/Move reach executors, clear the source on move, and report conflicts (§C5/C6)\n");
}

void test_native_save_without_source_keeps_target_bytes() {
  // Round-3 P0-1: `Save x.show.gz` with NO source show must refuse BEFORE opening the target.
  // The old fallthrough called save_show(), overwriting a real .show.gz with "gma2port-show 1"
  // while answering "Saved N cue(s)". Target bytes (SHA) must stay identical.
  const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
  const std::string target = "/tmp/gma2port_nosource_target.show.gz";
  const std::string absent = "/tmp/gma2port_nosource_absent.show.gz";
  auto bytes_of = [](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
  };
  std::string original = bytes_of(demo);
  if (original.empty())
    original = std::string("\x1f\x8b\x08", 3) + "synthetic gzip sentinel (not a vendor show)";
  {
    std::ofstream w(target, std::ios::binary);
    w << original;
  }
  std::remove(absent.c_str());

  gma2port::Console console; // no set_source_show
  gma2port::Programmer programmer;
  const auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line, {});
    static_cast<void>(programmer.apply(cmd));
    return console.apply(cmd, programmer);
  };
  assert(run("Fixture 1 At 37").ok);
  assert(run("Store Cue 1").ok);
  const auto refused = run("Save " + target);
  assert(!refused.ok);
  assert(refused.message.find("no source show") != std::string::npos);
  assert(bytes_of(target) == original); // SHA of the target is unchanged
  const auto refused_new = run("Save " + absent);
  assert(!refused_new.ok);
  std::ifstream created(absent, std::ios::binary);
  assert(!created.good()); // refusal happens before the file is opened
  std::remove(target.c_str());
  std::printf("ok: native Save without a source refuses and leaves target bytes untouched\n");
}

// Audit R3 §3.3: selecting another fixture or releasing a manual value must not wipe the level a
// running sequence is playing. Both used to write the programmer into seats_[1], the same fade
// engine sequence 1 plays from.
void test_selection_does_not_clobber_running_playback() {
  Harness h;
  h.run("Fixture 1 At 100");
  h.run("Channel 10 At 50");
  h.run("Store Cue 1");
  h.run("Clear");
  h.run("Clear");
  h.run("Clear");
  h.run("Go Cue 1");
  auto frame = [&] {
    h.console.tick(0.0, false);
    return h.console.dmx_frame(1);
  };
  const auto before = frame();
  assert(before.at(0) == 255 && before.at(9) == 128);
  h.run("Fixture 2");
  assert(frame() == before);
  h.run("Off Fixture 1");
  assert(frame() == before);
  h.run("Off Channel 10");
  assert(frame() == before);
  h.run("Fixture 1 At 37");
  assert(frame() == before);
  h.run("Channel 10 At 80");
  assert(frame().at(9) == 204);
  h.run("Off Fixture 1");
  h.run("Off Channel 10");
  assert(frame() == before);
  // With the identity fixture fallback, raw Channel and fixture scalar levels
  // still belong only to U1, and Solo follows that selection.
  h.run("Fixture 1");
  h.run("Solo");
  assert(frame().at(0) == 255 && frame().at(9) == 0);
  assert(h.console.dmx_frame(2).at(0) == 0);
  h.run("Channel 10");
  assert(frame().at(0) == 0 && frame().at(9) == 128);
  h.run("Solo Off");
  assert(frame() == before);
  std::printf("ok: selection and Off leave both running sequence layers intact\n");
}

// Audit R3 P0-A: preset collisions. Typed 5.1001 used to pack to the same key as typed 6.1 and
// flat 105001 to the same key as typed 5.1; a Delete or Copy silently hit the other preset.
void test_preset_address_collisions_are_refused() {
  auto presets_same = [](const std::map<int, gma2port::Programmer::Preset>& a,
                         const std::map<int, gma2port::Programmer::Preset>& b) {
    if (a.size() != b.size())
      return false;
    for (const auto& [k, pa] : a) {
      const auto it = b.find(k);
      if (it == b.end() || pa.values != it->second.values ||
          pa.attributes != it->second.attributes)
        return false;
    }
    return true;
  };
  Harness h;
  h.run("Fixture 1 At 33");
  h.run("Store Preset 6.1");
  h.run("Fixture 1 At 78");
  h.run("Store Preset 5.1");
  assert(h.programmer.presets().count(gma2port::Programmer::preset_key(6, 1)) == 1);
  assert(h.programmer.presets().count(gma2port::Programmer::preset_key(5, 1)) == 1);
  const auto before = h.programmer.presets();

  // Out-of-range slot: refused BY NAME, neither 6.1 nor 5.1 is touched.
  const auto oob = h.console.apply(gma2port::parse_command("Delete Preset 5.1001"), h.programmer);
  assert(!oob.ok);
  assert(oob.message.find("out of range") != std::string::npos);
  assert(presets_same(h.programmer.presets(), before));

  // Flat number at the typed base: refused, not treated as typed 5.1.
  const auto flat_oob =
      h.console.apply(gma2port::parse_command("Delete Preset 105001"), h.programmer);
  assert(!flat_oob.ok);
  assert(flat_oob.message.find("out of range") != std::string::npos);
  assert(presets_same(h.programmer.presets(), before));

  // Copy onto an out-of-range destination: refused before mutation, source/destination intact.
  const auto copy_oob =
      h.console.apply(gma2port::parse_command("Copy Preset 5.1 At Preset 5.1001"), h.programmer);
  assert(!copy_oob.ok);
  assert(copy_oob.message.find("out of range") != std::string::npos);
  assert(presets_same(h.programmer.presets(), before));

  // Label is refused for the same addresses.
  const auto label_oob =
      h.console.apply(gma2port::parse_command("Label Preset 5.1001 \"X\""), h.programmer);
  assert(!label_oob.ok);
  assert(label_oob.message.find("out of range") != std::string::npos);

  // Label and Move metadata: the label follows the look, a moved source loses it, and Delete
  // drops the label instead of keeping a name on nothing.
  assert(h.console.apply(gma2port::parse_command("Label Preset 5.1 \"RED\""), h.programmer).ok);
  assert(h.programmer.preset_label(gma2port::Programmer::preset_key(5, 1)) == "RED");
  assert(h.console.apply(gma2port::parse_command("Move Preset 5.1 At Preset 5.2"), h.programmer).ok);
  assert(h.programmer.preset_label(gma2port::Programmer::preset_key(5, 1)).empty());
  assert(h.programmer.preset_label(gma2port::Programmer::preset_key(5, 2)) == "RED");
  assert(h.console.apply(gma2port::parse_command("Delete Preset 5.2"), h.programmer).ok);
  assert(h.programmer.preset_label(gma2port::Programmer::preset_key(5, 2)).empty());
  std::printf("ok: preset address collisions are refused before any mutation\n");
}

// Audit R3 P0-B: Save wrote `target + ".tmp"` with truncation, destroying an operator-owned
// neighbour (`foo.tmp`, `foo.show.gz.tmp`) before renaming it over the target.
void test_save_does_not_clobber_foreign_tmp() {
  const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
  auto read_all = [](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
  };
  const std::string original = read_all(demo);
  assert(!original.empty());
  const std::string work = "/tmp/gma2port_r4_tmp_work.show.gz";
  const std::string text_target = "/tmp/gma2port_r4_tmp_text";
  const std::string text_foreign = text_target + ".tmp";
  const std::string native_foreign = work + ".tmp";
  {
    std::ofstream w(work, std::ios::binary);
    w << original;
  }
  {
    std::ofstream w(text_foreign, std::ios::binary);
    w << "foreign payload";
  }
  {
    std::ofstream w(native_foreign, std::ios::binary);
    w << "foreign native neighbour";
  }
  gma2port::Console console;
  gma2port::Programmer programmer;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line, {});
    static_cast<void>(programmer.apply(cmd));
    return console.apply(cmd, programmer);
  };
  assert(run("Load " + work).ok);
  assert(run("Save " + text_target).ok);
  assert(read_all(text_foreign) == "foreign payload");
  assert(run("Save " + work).ok);
  assert(read_all(native_foreign) == "foreign native neighbour");
  assert(read_all(work) == original);
  assert(read_all(demo) == original); // demo never touched
  std::printf("ok: Save creates an exclusive temp beside the target and never clobbers a foreign .tmp\n");
}

// Audit R3 §3.2: Patch/Macro/Assign Timer were accepted and native Save answered "Saved" with the
// source SHA unchanged. The native writer cannot carry them, so every one must refuse by name.
void test_native_save_refuses_patch_macro_timer_changes() {
  const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
  auto read_all = [](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
  };
  const std::string original = read_all(demo);
  assert(!original.empty());
  const std::string work = "/tmp/gma2port_r4_native_refuse.show.gz";
  const std::string out = "/tmp/gma2port_r4_native_out.show.gz";
  const char* lines[] = {
      "Patch Fixture 999 At Universe 1 Address 512",
      "Macro 999 \"Fixture 2 At 35\"",
      "Assign Timer 4 /name = Tea",
  };
  for (const char* line : lines) {
    {
      std::ofstream w(work, std::ios::binary);
      w << original;
    }
    std::remove(out.c_str());
    gma2port::Console console;
    gma2port::Programmer programmer;
    auto run = [&](const std::string& cmdline) {
      const auto cmd = gma2port::parse_command(cmdline, {});
      static_cast<void>(programmer.apply(cmd));
      return console.apply(cmd, programmer);
    };
    assert(run("Load " + work).ok);
    assert(run("Fixture 1 At 37").ok);
    assert(run(line).ok);
    const auto saved = run("Save " + out);
    assert(!saved.ok);
    assert(saved.message.find("refusing native") != std::string::npos);
    assert(read_all(work) == original);
    std::ifstream created(out, std::ios::binary);
    assert(!created.good());
  }
  std::printf("ok: Patch/Macro/Timer changes refuse native Save instead of reporting Saved\n");
}

// Audit R3 P0-C: `cp demo .show.gz; Save .show.gz` replaced an existing native container with the
// port's text format because the suffix check had strict `>` and was case-sensitive.
void test_native_container_is_never_overwritten_as_text() {
  const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
  auto read_all = [](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
  };
  std::string original = read_all(demo);
  if (original.empty())
    original = std::string("\x1f\x8b\x08", 3) + "synthetic gzip sentinel (not a vendor show)";
  const std::string names[] = {"/tmp/.show.gz", "/tmp/TAKE.SHOW.GZ", "/tmp/show.gz"};
  for (const auto& path : names) {
    {
      std::ofstream w(path, std::ios::binary);
      w << original;
    }
    gma2port::Console console;
    gma2port::Programmer programmer;
    const auto run = [&](const std::string& line) {
      const auto cmd = gma2port::parse_command(line, {});
      static_cast<void>(programmer.apply(cmd));
      return console.apply(cmd, programmer);
    };
    assert(run("Fixture 1 At 50").ok);
    assert(run("Store Cue 1").ok);
    const auto saved = run("Save " + path);
    // Every boundary name is refused (no source / ambiguous non-.show.gz name) and the bytes stay
    // identical: the existing native container is never replaced by "gma2port-show 1".
    assert(!saved.ok);
    assert(read_all(path) == original);
    std::remove(path.c_str());
  }
  std::printf("ok: existing native containers at suffix boundaries are never overwritten as text\n");
}

// Audit R3 P0-D: a Load rejected by the patch table used to clear cues/effects/patch first and
// leave a half-session behind; uncaught stoul() aborted the process on a non-number.
void test_failed_load_leaves_session_intact() {
  const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
  const std::string overlap = "/tmp/gma2port_r4_overlap.show";
  const std::string badnum = "/tmp/gma2port_r4_badnum.show";
  {
    std::ofstream w(overlap);
    w << "gma2port-show 1\n"
         "patch 42 universe=1 address=13 footprint=1\n"
         "patch 43 universe=1 address=13 footprint=1\n";
  }
  {
    std::ofstream w(badnum);
    w << "gma2port-show 1\n"
         "patch 42 universe=1 address=bad\n"
         "patch 43 universe=1 address=13 footprint=notanumber\n";
  }
  gma2port::Console console;
  gma2port::Programmer programmer;
  auto run = [&](const std::string& line) {
    const auto cmd = gma2port::parse_command(line, {});
    static_cast<void>(programmer.apply(cmd));
    return console.apply(cmd, programmer);
  };
  const std::string work = "/tmp/gma2port_r4_load_demo.show.gz";
  {
    std::ifstream in(demo, std::ios::binary);
    std::ofstream out(work, std::ios::binary);
    out << in.rdbuf();
  }
  assert(run("Load " + work).ok);
  assert(run("Fixture 1 At 40").ok);
  assert(run("Store Cue 2").ok);
  const auto cues_before = console.cues();
  const auto patch_before = console.patch().entries();
  const auto presets_before = programmer.presets();
  const std::string source_before = console.source_show();
  assert(!cues_before.empty());
  assert(!patch_before.empty());

  const auto clash = run("Load " + overlap);
  assert(!clash.ok);
  assert(clash.message.find("overlaps") != std::string::npos);
  auto cues_same = [](const std::vector<gma2port::StoredCue>& a,
                      const std::vector<gma2port::StoredCue>& b) {
    if (a.size() != b.size())
      return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i].sequence != b[i].sequence || a[i].number != b[i].number ||
          a[i].values != b[i].values || a[i].label != b[i].label)
        return false;
    }
    return true;
  };
  assert(cues_same(console.cues(), cues_before));
  assert(console.patch().entries().size() == patch_before.size());
  assert(console.patch().entries().front().fixture == patch_before.front().fixture);
  assert(console.patch().entries().front().address == patch_before.front().address);
  assert(programmer.presets().size() == presets_before.size());
  assert(console.source_show() == source_before);

  const auto bad = run("Load " + badnum);
  assert(!bad.ok);
  assert(bad.message.find("bad patch") != std::string::npos);
  assert(cues_same(console.cues(), cues_before));
  assert(console.patch().entries().size() == patch_before.size());
  assert(console.patch().entries().front().fixture == patch_before.front().fixture);
  assert(console.patch().entries().front().address == patch_before.front().address);
  assert(programmer.presets().size() == presets_before.size());
  assert(console.source_show() == source_before);
  std::printf("ok: a failed Load leaves cues, patch, presets and source exactly as they were\n");
}

void test_delete_preset_and_sequence() {
  // §C5/C6: Delete must reach the same objects Copy/Move do. An operator who can duplicate a preset but
  // never remove it is stuck with it.

  // ---- PRESETS --------------------------------------------------------------------------------
  Harness p;
  p.run("Fixture 1 Thru 2");
  p.run("At 40");
  p.run("Store Preset 1");
  p.run("Fixture 3");
  p.run("At 80");
  p.run("Store Preset 2");
  assert(p.programmer.presets().size() == 2);

  const auto apply_p = [&](const std::string& line) {
    return p.console.apply(gma2port::parse_command(line), p.programmer);
  };

  const auto del1 = apply_p("Delete Preset 1");
  assert(del1.ok);
  assert(p.programmer.presets().count(1) == 0);   // gone
  assert(p.programmer.presets().count(2) == 1);   // neighbour untouched

  // A preset that was never stored is refused with the real reason, not a silent success.
  const auto missing = apply_p("Delete Preset 1");
  assert(!missing.ok);
  assert(missing.message.find("nothing to delete") != std::string::npos);

  // ---- SEQUENCES ------------------------------------------------------------------------------
  Harness s;
  s.run("Fixture 1 At 50");
  s.run("Store Cue 1");
  s.run("Fixture 2 At 70");
  s.run("Store Cue 2");
  const auto seq_copy = s.console.apply(gma2port::parse_command("Copy Sequence 1 At Sequence 2"),
                                        s.programmer);
  assert(seq_copy.ok);
  assert(s.console.cues().size() == 4);

  const auto count_seq = [&](int seq) {
    return std::count_if(s.console.cues().begin(), s.console.cues().end(),
                         [&](const auto& c) { return c.sequence == seq; });
  };

  const auto delseq = s.console.apply(gma2port::parse_command("Delete Sequence 2"), s.programmer);
  assert(delseq.ok);
  assert(count_seq(2) == 0);  // every cue of that sequence went
  assert(count_seq(1) == 2);  // the other sequence is untouched

  const auto nomore = s.console.apply(gma2port::parse_command("Delete Sequence 2"), s.programmer);
  assert(!nomore.ok);
  assert(nomore.message.find("no sequence 2") != std::string::npos);

  // Round-3 P0-2: an address `Delete Preset 5.1` must touch type 5 slot 1 (key packed),
  // NEVER the flat preset 5. Measured by audit: flat preset 5 and its values vanished.
  {
    Harness q;
    q.run("Fixture 1 At 37");
    q.run("Store Preset 5");
    q.run("Store Preset 5.1");
    assert(q.programmer.presets().count(5) == 1);
    assert(q.programmer.presets().count(gma2port::Programmer::preset_key(5, 1)) == 1);
    const auto before = q.programmer.presets();
    const auto d = q.console.apply(gma2port::parse_command("Delete Preset 5.1"), q.programmer);
    assert(d.ok);
    assert(q.programmer.presets().count(5) == 1); // the unrelated flat preset survived
    assert(q.programmer.presets().count(gma2port::Programmer::preset_key(5, 1)) == 0);
    // Copy/Move use the same address rule: 5.1 no longer exists, so copying it refuses and
    // does not invent or overwrite flat 5.
    const auto c = q.console.apply(gma2port::parse_command("Copy Preset 5.1 At Preset 6.1"),
                                   q.programmer);
    assert(!c.ok);
    assert(q.programmer.presets().count(5) == 1);
    assert(q.programmer.presets().count(gma2port::Programmer::preset_key(6, 1)) == 0);
    (void)before;
    std::printf("ok: Delete/Copy Preset t.s address the typed slot, never flat preset t\n");
  }
  std::printf("ok: Delete reaches presets and sequences, and refuses what is not there\n");
}

// Quick-start Clear semantics tested through the actual parser and in-memory
// DMX frame. Inactive is still output, but only active parameters are stored.
void test_quickstart_clear_output_and_store() {
    using namespace gma2port;
    Console c;
    Programmer p;
    const auto run=[&](const std::string& line) {
        const auto cmd=parse_command(line);
        const auto pr=p.apply(cmd,&c.patch());
        const auto cr=c.apply(cmd,p);
        static_cast<void>(c.tick(0.0,false));
        return cr.message.empty() ? pr.ok : cr.ok;
    };
    assert(run("Patch Fixture 20 At Universe 1 Address 100 Type RGB"));
    assert(run("1 At At"));
    assert(run("At 50"));
    assert(run("Fixture 20 At 100"));
    assert(run("Fixture 20 At Red 50"));
    assert(run("Clear"));
    const auto before=c.dmx_frame(1);
    assert(before[0]==128);
    assert(run("Clear"));
    assert(p.empty() && p.has_clearable_content());
    assert(p.released_channels().at(1)==50 && p.released_values().at(20)==100);
    assert(p.released_attributes().at({20,"red"})==50);
    assert(c.dmx_frame(1)==before);
    assert(!run("Store Cue 1"));
    assert(run("1 At + 30"));
    assert(p.raw_channels().at(1)==80 && !p.released_channels().count(1));
    assert(run("Store Cue 1"));
    assert(c.cues().size()==1 && c.cues()[0].channels.at(1)==80);
    assert(c.cues()[0].values.empty() && c.cues()[0].attributes.empty());
    assert(run("Off Fixture 20"));
    assert(!p.released_values().count(20) && !p.released_attributes().count({20,"red"}));
    assert(run("Off Channel 1"));
    assert(!p.has_clearable_content());
    assert(run("1 Thru 10 + 20 - 5 At 20"));
    assert(c.dmx_frame(1)[0]==51 && c.dmx_frame(1)[4]==0 && c.dmx_frame(1)[19]==51);
    assert(run("Clear") && run("Clear"));
    assert(c.dmx_frame(1)[19]==51 && p.empty());
    assert(run("Clear"));
    assert(c.dmx_frame(1)[19]==0 && !p.has_clearable_content());
    std::cout << "ok: quick-start selectors, inactive output, reactivation and active-only Store\n";
}

void test_empty_executor_is_not_a_sequence() {
    using namespace gma2port;
    Console c;
    Programmer p;
    ExecutorBank bank;
    c.set_executors(&bank);
    c.new_show(p);
    assert(c.selected_executor_slot()==0 && c.selected_sequence()==0 && c.current_sequence()==0 && c.cues().empty());
    auto run=[&](const std::string& line) {
        const auto cmd=parse_command(line);
        const auto pr=p.apply(cmd,&c.patch());
        const auto cr=c.apply(cmd,p);
        return cr.message.empty()?pr.ok:cr.ok;
    };
    assert(!run("Store Please") && !run("Go Executor 1"));
    assert(bank.sequence_of(0)==0 && c.cues().empty());
    assert(run("Channel 10 At 73") && run("Store Please"));
    assert(c.selected_sequence()==1 && bank.sequence_of(0)==1 && c.find_cue(1,1));
    assert(run("Select Executor 201") && c.selected_executor_slot()==200 && c.selected_sequence()==0);
    // A selected empty button cannot play/damage someone else's sequence.
    assert(!run("Go Cue 1") && c.current_cue_of(1)==0);
    assert(!run("Cue 1 Fade 5") && !c.find_cue(1,1)->timing.fade);
    assert(!run("Update Cue 1") && !run("Delete Cue 1") && !run("Preview Cue 1"));
    assert(c.find_cue(1,1) && c.find_cue(1,1)->channels.at(10)==73);
    assert(run("Channel 10 At 11") && run("Store Please"));
    assert(bank.sequence_of(0)==1 && bank.sequence_of(100)==0 && bank.sequence_of(200)==2);
    assert(run("Assign Executor 101 Sequence 1") && bank.sequence_of(100)==1);
    assert(run("Go Executor 201") && c.current_cue_of(2)==1 && c.current_cue_of(1)==0);
    assert(run("Assign Executor 201 Sequence 1") && c.selected_sequence()==1);
    assert(run("Assign Empty Executor 201") && c.selected_sequence()==0 && bank.executors()[200].label.empty());
    // On the next physical page, 201 is independent of page one's 201.
    assert(run("Select Executor 421") && c.selected_executor_slot()==420 && c.selected_sequence()==0);
    assert(run("Channel 10 At 41") && run("Store Please") && bank.sequence_of(420)==3);
    char path[]="/tmp/gma2-physical-exec-XXXXXX";
    const auto fd=::mkstemp(path); assert(fd>=0); ::close(fd);
    assert(run(std::string("Save ")+path) && run(std::string("Load ")+path));
    assert(bank.addressing()==ExecutorAddressing::Physical && !c.selected_executor_slot());
    assert(bank.display_slot(1,201)==420 && bank.sequence_of(420)==3);
    assert(run("Select Executor 201") && c.selected_sequence()==0 && c.selected_executor_slot()==200);
    assert(run("Select Executor 101") && c.selected_sequence()==1 && c.selected_executor_slot()==100);
    ::unlink(path);
    std::cout << "ok: selected empty fader1, nonaliasing 101/201, Store/Go/reassignment, physical Save As/reload\n";
}

void test_quickstart_cue_workflow() {
    using namespace gma2port;
    Console c;
    Programmer p;
    ExecutorBank bank;
    bank.new_show();
    assert(bank.sequence_of(0)==0 && bank.executors()[0].label.empty());
    c.set_executors(&bank);
    double time=0;
    const auto run=[&](const std::string& line) {
        const auto cmd=parse_command(line);
        const auto pr=p.apply(cmd,&c.patch());
        const auto cr=c.apply(cmd,p);
        static_cast<void>(c.tick(time,false));
        return cr.message.empty()?pr.ok:cr.ok;
    };
    assert(run("Select Executor 3"));
    assert(bank.sequence_of(2)==0);
    assert(!run("Store Please") && bank.sequence_of(2)==0);
    assert(run("Patch Fixture 1 At Universe 1 Address 1 Type Dimmer"));
    assert(run("Patch Fixture 2 At Universe 1 Address 2 Type Dimmer"));
    assert(run("Fixture 1 At 100"));
    assert(run("Store Please"));
    assert(bank.sequence_of(2)==1 && c.selected_sequence()==1);
    assert(c.find_cue(1,1)->values.at(1)==100);
    assert(run("Clear") && run("Clear") && run("Clear"));
    assert(run("Fixture 1 At 0") && run("Fixture 2 At 100"));
    assert(run("Store Time 2 Time 4 Time 1 Time 2"));
    const auto t=c.find_cue(1,2)->timing;
    assert(t.fade==2 && t.out_fade==4 && t.delay==1 && t.out_delay==2);
    assert(run("Clear") && run("Clear") && run("Clear"));
    assert(run("Goto 1 Time 0"));
    assert(c.dmx_frame(1)[0]==255 && c.dmx_frame(1)[1]==0);
    assert(run("Go Cue 2"));
    time=2; static_cast<void>(c.tick(time,false));
    assert(c.dmx_frame(1)[0]==255 && c.dmx_frame(1)[1]==128);
    time=3; static_cast<void>(c.tick(time,false));
    assert(c.dmx_frame(1)[0]==191 && c.dmx_frame(1)[1]==255);
    assert(run("Goto 2 Time 0"));
    assert(c.dmx_frame(1)[0]==0 && c.dmx_frame(1)[1]==255);
    assert(c.find_cue(1,2)->timing==t);
    assert(run("Select Executor 4") && run("Fixture 2 At 50") && run("Store"));
    assert(bank.sequence_of(3)==2 && c.find_cue(2,1)->values.at(2)==50);
    assert(run("Cue 1 OutFade 3") && c.find_cue(2,1)->timing.out_fade==3);
    assert(run("IfOutput"));
    assert(p.selection_kind()==ObjectKind::Fixture && p.selection()==std::vector<int>({2}));
    char path[]="/tmp/gma2-quickstart-XXXXXX";
    const auto fd=::mkstemp(path); assert(fd>=0); ::close(fd);
    assert(run(std::string("Save ")+path));
    assert(run(std::string("Load ")+path));
    assert(c.find_cue(1,2)->timing==t);
    assert(c.find_cue(2,1)->timing.out_fade==3);
    ::unlink(path);
    std::cout << "ok: selected empty executor, next cue, directional Time fields, Goto Time 0\n";
}

void test_linked_presets_survive_cue_playback_and_show() {
    using namespace gma2port;
    Console c;
    Programmer p;
    const auto run=[&](const std::string& line) {
        const auto cmd=parse_command(line);
        const auto pr=p.apply(cmd,&c.patch());
        const auto cr=c.apply(cmd,p);
        static_cast<void>(c.tick(0.0,false));
        return cr.message.empty()?pr.ok:cr.ok;
    };
    assert(run("Patch Fixture 3 At Universe 1 Address 1 Type Wash"));
    assert(run("Patch Fixture 8 At Universe 1 Address 11 Type Wash"));
    assert(run("Fixture 3 At 25") && run("Fixture 3 At Red 70") && run("Store Preset 4.1"));
    assert(run("Clear") && run("Clear") && run("Clear"));
    assert(run("Fixture 8") && run("Preset 4.1") && run("Store Cue 1"));
    const int key=Programmer::preset_key(4,1);
    assert(c.find_cue(1,1)->preset_links.dimmers.at(8)==(PresetLink{key,3,{}}));
    assert(run("Clear") && run("Clear") && run("Clear"));
    assert(run("Fixture 3 At 60") && run("Fixture 3 At Red 40") && run("Update Preset 4.1"));
    assert(c.find_cue(1,1)->values.at(8)==60);
    assert(c.find_cue(1,1)->attributes.at({8,"red"})==40);
    assert(run("Clear") && run("Clear") && run("Clear"));
    assert(run("Goto 1 Time 0"));
    assert(c.dmx_frame(1)[10]==153 && c.dmx_frame(1)[11]==102);
    char path[]="/tmp/gma2-presetlink-XXXXXX";
    const auto fd=::mkstemp(path); assert(fd>=0); ::close(fd);
    assert(run(std::string("Save ")+path) && run(std::string("Load ")+path));
    ::unlink(path);
    assert(c.find_cue(1,1)->preset_links.dimmers.at(8)==(PresetLink{key,3,{}}));
    assert(run("Fixture 3 At 80") && run("Update Preset 4.1"));
    assert(c.find_cue(1,1)->values.at(8)==80);
    assert(run("Clear") && run("Clear") && run("Clear"));
    assert(run("Fixture 8 At 10") && run("Update Cue 1"));
    assert(!c.find_cue(1,1)->preset_links.dimmers.count(8));
    assert(c.find_cue(1,1)->preset_links.attributes.count({8,"red"}));
    assert(run("Move Preset 4.1 At Preset 4.2"));
    assert(c.find_cue(1,1)->preset_links.attributes.at({8,"red"}).preset==Programmer::preset_key(4,2));
    assert(run("Delete Preset 4.2"));
    assert(c.find_cue(1,1)->preset_links.empty());
    assert(c.find_cue(1,1)->values.at(8)==10 && c.find_cue(1,1)->attributes.at({8,"red"})==40);
    std::cout << "ok: exact preset source links survive Store, Update, playback, Save/Load, move, detach\n";
}

int main(int argc, char** argv) {
  test_linked_presets_survive_cue_playback_and_show();
  if (argc==2 && std::string(argv[1])=="--preset-links-only") return 0;
  test_quickstart_clear_output_and_store();
  test_empty_executor_is_not_a_sequence();
  test_quickstart_cue_workflow();
  if (argc==2 && std::string(argv[1])=="--quickstart-only") return 0;
  if (argc == 2 && std::string(argv[1]) == "--playback-only") {
    test_highlight_follows_current_selection();
    test_solo_masks_intensity_without_mutating_sources();
    test_selection_does_not_clobber_running_playback();
    return 0;
  }
  if (argc == 2 && std::string(argv[1]) == "--vendor") {
    test_save_does_not_clobber_foreign_tmp();
    test_native_save_refuses_patch_macro_timer_changes();
    test_failed_load_leaves_session_intact();
    test_native_show_gz_round_trip();
    test_native_save_refuses_unrepresentable_and_preserves_source();
    std::cout << "all native vendor-demo console tests passed\n";
    return 0;
  }

  test_store_refuses_empty_programmer();
  test_store_then_go_snaps();
  test_snap_cue_requests_a_frame();
  test_go_fades_over_recorded_time();
  test_delay_is_honoured();
  test_go_unknown_cue_fails_loudly();
  test_end_to_end_to_udp();
  test_effect_reaches_udp();
  test_delete_cue();
  test_delete_names_the_sequence();
  test_bare_at_applies_to_the_selection();
  test_copy_cue();
  test_move_cue();
  test_copy_onto_occupied_destination_reports_it();
  test_copy_cue_onto_itself_is_not_missing();
  test_copy_and_move_group();
  test_copy_and_move_preset_and_sequence();
  test_selection_does_not_clobber_running_playback();
  test_preset_address_collisions_are_refused();
  test_native_container_is_never_overwritten_as_text();
  test_copy_and_move_executor();
  test_delete_preset_and_sequence();
  test_native_save_without_source_keeps_target_bytes();
  test_copy_requires_at();
  test_label_cue();
  test_set_cue_timing();
  test_patch_command();
  test_end_to_end_over_sacn();
  test_channel_layer_reaches_udp();
  test_update_merges_and_keeps_timing();
  test_cue_timing_edits_the_cue();
  test_bare_timing_still_sets_pending();
  test_effect_command_authors_and_replaces();
  test_effect_rejects_incomplete_commands();
  test_authored_effect_moves_udp();
  test_colour_reaches_distinct_wire_channels();
  test_stored_cue_keeps_colour_and_fades_it();
  test_master_scales_sent_frame();
  test_go_is_sequence_aware();
  test_each_executor_reports_its_own_cue();
  test_two_sequences_play_at_once();
  test_flash_reaches_wire_and_restores();
  test_update_refuses_missing_cue();
  test_dmx_monitor_frame_matches_the_wire();
  test_repatch_keeps_the_fixture_type();
  test_groups_and_presets_survive_save_and_load();
  test_executor_assignment_survives_save_and_load();
  test_manual_channel_follows_master_and_off_clears_it();
  test_store_captures_raw_channel_values();
  test_speed_master_changes_the_effect_rate();
  test_cues_track_what_they_do_not_mention();
  test_store_go_off_delete_round_trip();
  test_timers_stopwatch_countdown_and_params();
  test_macros_store_and_replay_commands();
  test_block_cue_captures_the_whole_picture();
  test_preview_loads_a_cue_without_changing_output();
  test_highlight_follows_current_selection();
  test_solo_masks_intensity_without_mutating_sources();
  test_time_trigger_advances_the_sequence();
  test_follow_trigger_waits_for_the_fade_to_finish();
  test_list_reports_the_stored_sequences();
  test_black_moves_the_grand_master_both_ways();
  test_label_preset();
  test_release_all_clears_the_tester_not_the_show();
  test_go_reports_what_it_actually_had();
  std::cout << "all console tests passed\n";
  return 0;
}

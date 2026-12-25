#include "gma2port/fade.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

namespace {

bool near(double a, double b, double eps = 1e-9) { return std::fabs(a - b) <= eps; }

// A fade with no timing must snap: an unset fade means "jump", not "creep".
void test_no_timing_snaps() {
  gma2port::FadeEngine e;
  e.set_values({{1, 100.0}});
  gma2port::FadeTarget t;
  t.target = {{1, 0.0}};
  e.start(t, 0.0);
  assert(!e.running());
  assert(near(e.values().at(1), 0.0));
  std::cout << "ok: unset timing snaps immediately\n";
}

// A 2.5 s fade must pass through the midpoint at 1.25 s.
void test_linear_midpoint() {
  gma2port::FadeEngine e;
  e.set_values({{1, 0.0}});
  gma2port::FadeTarget t;
  t.timing.fade = 2.5;
  t.target = {{1, 100.0}};
  e.start(t, 0.0);

  static_cast<void>(e.tick(0.0));
  assert(near(e.values().at(1), 0.0));
  static_cast<void>(e.tick(1.25));
  assert(near(e.values().at(1), 50.0));
  static_cast<void>(e.tick(2.5));
  assert(near(e.values().at(1), 100.0));
  assert(!e.running());
  std::cout << "ok: 2.5s fade reaches 50% at 1.25s\n";
}

// A delay must hold the starting value exactly, then the fade begins.
void test_delay_holds_start() {
  gma2port::FadeEngine e;
  e.set_values({{1, 10.0}});
  gma2port::FadeTarget t;
  t.timing.fade = 2.0;
  t.timing.delay = 1.0;
  t.target = {{1, 90.0}};
  e.start(t, 0.0);

  static_cast<void>(e.tick(0.5));
  assert(near(e.values().at(1), 10.0)); // still delayed: must not move
  static_cast<void>(e.tick(1.0));
  assert(near(e.values().at(1), 10.0)); // fade has not progressed yet
  static_cast<void>(e.tick(2.0));
  assert(near(e.values().at(1), 50.0)); // half of the 2 s fade after 1 s delay
  static_cast<void>(e.tick(3.0));
  assert(near(e.values().at(1), 90.0));
  std::cout << "ok: delay holds the start value, then fades\n";
}

// A fixture that was lit and is absent from the new cue fades out to zero
// instead of disappearing from the output.
void test_absent_fixture_fades_out() {
  gma2port::FadeEngine e;
  e.set_values({{1, 100.0}, {2, 40.0}});
  gma2port::FadeTarget t;
  t.timing.fade = 1.0;
  t.target = {{1, 0.0}}; // fixture 2 not mentioned
  e.start(t, 0.0);

  static_cast<void>(e.tick(0.5));
  assert(near(e.values().at(2), 20.0));
  static_cast<void>(e.tick(1.0));
  assert(near(e.values().at(2), 0.0));
  std::cout << "ok: a fixture absent from the cue fades out\n";
}

// Value range must never escape 0..100, even with a malformed target.
void test_clamped_range() {
  gma2port::FadeEngine e;
  e.set_values({{1, 50.0}});
  gma2port::FadeTarget t;
  t.timing.fade = 1.0;
  t.target = {{1, 500.0}};
  e.start(t, 0.0);
  static_cast<void>(e.tick(1.0));
  assert(near(e.values().at(1), 100.0));
  std::cout << "ok: values clamped to 100\n";
}

// Stepping time backwards must not rewind values.
void test_time_does_not_rewind() {
  gma2port::FadeEngine e;
  e.set_values({{1, 0.0}});
  gma2port::FadeTarget t;
  t.timing.fade = 2.0;
  t.target = {{1, 100.0}};
  e.start(t, 0.0);
  static_cast<void>(e.tick(1.0));
  const double at_one = e.values().at(1);
  static_cast<void>(e.tick(0.2)); // backwards: must be ignored
  assert(near(e.values().at(1), at_one));
  std::cout << "ok: time going backwards does not rewind values\n";
}

// A new Go mid-fade abandons the old transition and starts from where it is.
void test_restart_uses_current_values() {
  gma2port::FadeEngine e;
  e.set_values({{1, 0.0}});
  gma2port::FadeTarget a;
  a.timing.fade = 2.0;
  a.target = {{1, 100.0}};
  e.start(a, 0.0);
  static_cast<void>(e.tick(1.0)); // at 50
  const double mid = e.values().at(1);

  gma2port::FadeTarget b;
  b.timing.fade = 1.0;
  b.target = {{1, 0.0}};
  e.start(b, 1.0);
  static_cast<void>(e.tick(1.0));
  assert(near(e.values().at(1), mid)); // starts from where it was
  static_cast<void>(e.tick(2.0));
  assert(near(e.values().at(1), 0.0));
  std::cout << "ok: a new fade starts from the current values\n";
}

// progress() is what a UI needs to draw a progress bar; it must agree with the
// values rather than be a second, drifting notion of the same fade.
void test_progress_matches_values() {
  gma2port::FadeEngine e;
  e.set_values({{1, 0.0}});
  gma2port::FadeTarget t;
  t.timing.fade = 4.0;
  t.target = {{1, 100.0}};
  e.start(t, 0.0);
  static_cast<void>(e.tick(1.0));
  assert(near(e.progress(1.0), 0.25));
  assert(near(e.values().at(1), 25.0));
  std::cout << "ok: progress and values agree\n";
}

void test_down_timing_only_for_intensity() {
    using namespace gma2port;
    FadeEngine e;
    e.set_values({{1,100},{2,0}});
    FadeTarget t;
    t.timing.fade=2; t.timing.delay=1; t.timing.out_fade=4; t.timing.out_delay=2;
    t.target={{1,0},{2,100}};
    e.start(t,0);
    assert(e.duration()==6);
    auto v=e.tick(2);
    assert(v.at(1)==100 && v.at(2)==50);
    v=e.tick(3); assert(v.at(1)==75 && v.at(2)==100);
    v=e.tick(6); assert(v.at(1)==0 && v.at(2)==100 && e.finished());
    AttributeFadeEngine attr;
    attr.set_values({{{1,"pan"},100}});
    AttributeFadeTarget a;
    a.timing=t.timing;
    a.target={{{1,"pan"},0}};
    attr.start(a,0);
    assert(attr.duration()==3);
    assert(attr.tick(2).at({1,"pan"})==50);
    std::cout << "ok: distinct up/down intensity times and attributes use In time\n";
}

} // namespace

int main() {
  test_no_timing_snaps();
  test_linear_midpoint();
  test_delay_holds_start();
  test_absent_fixture_fades_out();
  test_clamped_range();
  test_time_does_not_rewind();
  test_restart_uses_current_values();
  test_progress_matches_values();
  test_down_timing_only_for_intensity();
  std::cout << "all fade tests passed\n";
  return 0;
}

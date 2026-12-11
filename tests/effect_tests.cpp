#include "gma2port/effect.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

namespace {

bool near(double a, double b, double eps = 1e-9) { return std::fabs(a - b) <= eps; }

gma2port::Effect one(int fixture, double base, double width, double period) {
  gma2port::Effect e;
  e.number = 1;
  e.fixtures = {fixture};
  e.base = base;
  e.width = width;
  e.period = period;
  e.curve = gma2port::default_lfo_curve();
  return e;
}

// The curve must pass through the three points it was built from. If it does not,
// every effect value downstream is meaningless.
void test_curve_anchor_points() {
  const auto curve = gma2port::default_lfo_curve();
  assert(curve.size() == 2);
  assert(near(curve[0].start, 0.0));
  assert(near(curve[0].coefficients[0], 0.0));
  assert(near(curve[1].start, 0.5));
  assert(near(curve[1].coefficients[0], 1.0));
  std::cout << "ok: curve anchors at (0,0) and (0.5,1)\n";
}

// At t=0 the LFO must be at its lowest, at half the period at its highest, and
// back at the lowest after a full period.
void test_lfo_extremes() {
  const auto e = one(1, 50.0, 100.0, 2.0);
  assert(near(gma2port::EffectEngine::sample(e, 0.0), 0.0));   // bottom
  assert(near(gma2port::EffectEngine::sample(e, 1.0), 100.0)); // top at half period
  assert(near(gma2port::EffectEngine::sample(e, 2.0), 0.0));   // full cycle
  std::cout << "ok: LFO reaches bottom, top, bottom across one period\n";
}

// A narrower width must reduce the swing proportionally, not just clip it.
void test_width_scales_swing() {
  const auto wide = one(1, 50.0, 100.0, 1.0);
  const auto narrow = one(1, 50.0, 20.0, 1.0);
  assert(near(gma2port::EffectEngine::sample(wide, 0.5), 100.0));
  assert(near(gma2port::EffectEngine::sample(narrow, 0.5), 60.0)); // 50 + 10
  std::cout << "ok: width scales the swing around the base\n";
}

// Effects are an additive layer: a value already at 30 with a +25 effect must be
// 55, not replaced by the effect's own level.
void test_effect_is_additive() {
  gma2port::EffectEngine eng;
  eng.add(one(1, 50.0, 100.0, 1.0));
  // At t=0.5 the curve is at 1.0, so the contribution is +50 from base 50.
  const auto out = eng.apply({{1, 30.0}}, 0.5);
  assert(near(out.at(1), 80.0)); // 30 + (100-50)
  std::cout << "ok: effects add to existing values\n";
}

// The result must never leave 0..100, even when the sum would.
void test_clamped_merge() {
  gma2port::EffectEngine eng;
  eng.add(one(1, 50.0, 100.0, 1.0));
  const auto out = eng.apply({{1, 90.0}}, 0.5); // 90 + 50 -> clamp
  assert(near(out.at(1), 100.0));
  const auto low = eng.apply({{1, 5.0}}, 0.0); // 5 + (0-50) -> clamp
  assert(near(low.at(1), 0.0));
  std::cout << "ok: merged effect values stay within 0..100\n";
}

// An effect on a fixture that is not in the incoming values still produces
// motion instead of being silently dropped.
void test_absent_fixture_still_moves() {
  gma2port::EffectEngine eng;
  eng.add(one(7, 50.0, 100.0, 1.0));
  const auto out = eng.apply({}, 0.5);
  assert(out.count(7) == 1);
  assert(near(out.at(7), 100.0));
  std::cout << "ok: an effect on an unlisted fixture still moves it\n";
}

// Phase offset must shift the motion in time, which is what makes two fixtures
// with the same effect run as a chase instead of in lockstep.
void test_phase_offsets_motion() {
  auto a = one(1, 50.0, 100.0, 1.0);
  auto b = a;
  b.phase = 0.5;
  assert(near(gma2port::EffectEngine::sample(a, 0.0), 0.0));
  assert(near(gma2port::EffectEngine::sample(b, 0.0), 100.0));
  std::cout << "ok: phase offset shifts the motion in time\n";
}

// A zero period must not divide by zero or produce NaN.
void test_zero_period_is_safe() {
  const auto e = one(1, 50.0, 100.0, 0.0);
  const double v = gma2port::EffectEngine::sample(e, 3.0);
  assert(!std::isnan(v));
  assert(v >= 0.0 && v <= 100.0);
  std::cout << "ok: a zero period does not produce NaN\n";
}

// One waveform is not an effects engine. Each form must be a distinctly different
// shape, and a typo must be refused rather than silently falling back to the
// triangle -- otherwise `Form Sin` on a misspelled name looks like it worked.
void test_forms_are_distinct_and_unknown_is_refused() {
  const auto sin = gma2port::sine_curve();
  const auto ramp = gma2port::ramp_curve();
  const auto pulse = gma2port::pulse_curve();
  assert(!sin.empty() && !ramp.empty() && !pulse.empty());

  auto level_for = [](const std::vector<gma2::EffectCurveSegment>& curve, double t) {
    gma2port::Effect e;
    e.base = 50.0;
    e.width = 100.0;
    e.period = 1.0;
    e.curve = curve;
    return gma2port::EffectEngine::sample(e, t);
  };
  const double sin_q = level_for(sin, 0.25);
  const double ramp_q = level_for(ramp, 0.25);
  assert(sin_q > 90.0);  // sine peaks a quarter into the cycle
  assert(ramp_q < 40.0); // the ramp has only climbed a quarter of the way
  assert(sin_q != ramp_q);

  // The triangle peaks at HALF a cycle, not a quarter, so at 0.25 it sits at the
  // base level. Expecting >90 here was my mistake, not a code defect: the ramp and
  // triangle both pass through 50 at 0.25 while the sine is already at its peak,
  // which is exactly the difference the forms are supposed to have.
  const double lfo_q = level_for(gma2port::default_lfo_curve(), 0.25);
  assert(lfo_q > 45.0 && lfo_q < 55.0);
  const double lfo_peak = level_for(gma2port::default_lfo_curve(), 0.5);
  assert(lfo_peak > 99.0);
  assert(lfo_q != sin_q);

  // Form lookup is case-insensitive and an unknown name is a refusal, not
  // a silent triangle.
  assert(gma2port::curve_for_form("sin") == &gma2port::sine_curve);
  assert(gma2port::curve_for_form("SIN") == &gma2port::sine_curve);
  assert(gma2port::curve_for_form("Ramp") == &gma2port::ramp_curve);
  assert(gma2port::curve_for_form("pulse") == &gma2port::pulse_curve);
  assert(gma2port::curve_for_form("random") == &gma2port::random_curve_default);
  assert(gma2port::curve_for_form("lfo") == &gma2port::default_lfo_curve);
  assert(gma2port::curve_for_form("sinn") == nullptr);
  assert(gma2port::curve_for_form("") == nullptr);
  std::cout << "ok: effect forms are distinct and an unknown form is refused\n";
}

} // namespace

int main() {
  test_curve_anchor_points();
  test_lfo_extremes();
  test_width_scales_swing();
  test_effect_is_additive();
  test_clamped_merge();
  test_absent_fixture_still_moves();
  test_phase_offsets_motion();
  test_zero_period_is_safe();
  test_forms_are_distinct_and_unknown_is_refused();
  std::cout << "all effect tests passed\n";
  return 0;
}

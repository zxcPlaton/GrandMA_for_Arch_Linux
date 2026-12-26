#include "gma2port/effect.hpp"
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"
#include <filesystem>
#include <unistd.h>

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

void test_stop_preserves_definition_and_other_effects() {
  using namespace gma2port;
  EffectEngine engine;
  auto first=one(1,50.0,100.0,1.0),second=one(2,50.0,100.0,1.0);
  second.number=2;
  engine.put(first);engine.add(second);
  assert(engine.running_count()==2 && engine.active(1) && engine.active(2));
  assert(engine.apply({{1,20.},{2,30.}},.5).at(1)==70.);
  assert(engine.set_active(1,false));
  assert(engine.size()==2 && engine.find(1) && !engine.active(1) && engine.active(2));
  assert(engine.running_count()==1);
  auto stopped=engine.apply({{1,20.},{2,30.}},.5);
  assert(stopped.at(1)==20. && stopped.at(2)==80.);
  assert(!engine.set_active(999,false));
  assert(engine.set_active(1,true));
  assert(engine.apply({{1,20.}},.5).at(1)==70.);
  assert(engine.set_active(1,false));
  engine.put(first); // Reauthor existing slot starts it, never duplicates it.
  assert(engine.active(1) && engine.size()==2);
  assert(engine.set_active(1,false));engine.clear();engine.add(first);
  assert(engine.active(1) && engine.running_count()==1);
  std::cout << "ok: stopping effects does not delete definitions or stop other effects\n";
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

void test_extended_catalog_and_waveforms() {
  using namespace gma2port;
  for (std::size_t i = 0; i < effect_form_count(); ++i) {
    const char* name = effect_form_at(i);
    assert(name && curve_for_form(name));
    assert(effect_form_index(name) == i);
  }
  assert(effect_form_at(effect_form_count()) == nullptr);
  assert(effect_form_index("Lfo") < effect_form_count());
  assert(effect_form_index("Ramp Plus") == effect_form_index("Ramp"));
  assert(effect_form_index("RampTriangle") == effect_form_index("Lfo"));
  auto value = [](const char* name, double time) {
    Effect e;
    e.base = 60;
    e.width = 40;
    e.period = 2;
    e.curve = curve_for_form(name)();
    return EffectEngine::sample(e, time);
  };
  assert(near(value("Cos", 0), 80));
  assert(near(value("Cos", 0.5), 60));
  assert(near(value("Cos", 1), 40));
  assert(near(value("Cos", 1.5), 60));
  assert(near(value("Cos", 2), 80));
  assert(near(value("Flat Low", 0), 40));
  assert(near(value("FlatLow", 0.3), 40));
  assert(near(value("Flat High", 1), 80));
  assert(near(value("FlatHigh", 2.3), 80));
  assert(near(value("Ramp Minus", 0), 80));
  assert(near(value("RampMinus", 0.5), 70));
  assert(near(value("RampMinus", 1), 60));
  assert(near(value("RampMinus", 1.5), 50));
  assert(near(value("RampMinus", 2), 80));
  std::cout << "ok: catalog covers every recognized factory, documented shape families and legacy aliases\n";
}

void test_extended_forms_through_console_save_reload() {
  using namespace gma2port;
  Console console;
  Programmer programmer;
  char dirname[] = "/tmp/gma2-forms-XXXXXX";
  assert(mkdtemp(dirname));
  const auto file = std::filesystem::path(dirname) / "forms.show";
  auto command = [&](const std::string& line) {
    const auto parsed = parse_command(line);
    (void)programmer.apply(parsed);
    return console.apply(parsed, programmer);
  };
  assert(command("Effect 1 Fixture 1 Period 2 Base 60 Width 40 Form Lfo").ok);
  assert(command("Effect 2 Fixture 2 Period 2 Base 60 Width 40 Form Cos").ok);
  assert(command("Effect 3 Fixture 3 Period 2 Base 60 Width 40 Form FlatLow").ok);
  assert(command("Effect 4 Fixture 4 Period 2 Base 60 Width 40 Form FlatHigh").ok);
  assert(command("Effect 5 Fixture 5 Period 2 Base 60 Width 40 Form RampMinus").ok);
  assert(command("Save " + file.string()).ok);
  Console reloaded;
  Programmer second;
  assert(reloaded.apply(parse_command("Load " + file.string()), second).ok);
  for (int n = 1; n <= 5; ++n) {
    const auto* original = console.effects().find(n);
    const auto* restored = reloaded.effects().find(n);
    assert(original && restored && original->form == restored->form);
    for (double t : {0., 0.125, 0.5, 1., 1.5, 2., 2.25})
      assert(near(EffectEngine::sample(*original, t), EffectEngine::sample(*restored, t)));
  }
  for (double t : {0., 0.5, 1., 1.5, 2.}) {
    console.tick(t, false);
    reloaded.tick(t, false);
    assert(console.dmx_frame(1) == reloaded.dmx_frame(1));
  }
  std::filesystem::remove_all(dirname);
  std::cout << "ok: all added forms through command, save/reload and equal sampled DMX frames\n";
}

} // namespace

int main() {
  test_curve_anchor_points();
  test_lfo_extremes();
  test_width_scales_swing();
  test_effect_is_additive();
  test_stop_preserves_definition_and_other_effects();
  test_clamped_merge();
  test_absent_fixture_still_moves();
  test_phase_offsets_motion();
  test_zero_period_is_safe();
  test_forms_are_distinct_and_unknown_is_refused();
  test_extended_catalog_and_waveforms();
  test_extended_forms_through_console_save_reload();
  std::cout << "all effect tests passed\n";
  return 0;
}

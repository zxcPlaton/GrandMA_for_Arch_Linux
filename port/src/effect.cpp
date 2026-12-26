#include "gma2port/effect.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <string>

namespace gma2port {
namespace {

// Evaluates the recovered curve at a phase in 0..1, returning 0..1.
double curve_at(const Effect& e, double phase) {
  if (e.curve.empty())
    return 0.5;

  // Wrap the phase into one cycle. The recovered sampler handles a phase before
  // the first segment by adding the period, so wrapping here is consistent with
  // the original rather than an approximation of it.
  const double period = e.period > 0.0 ? e.period : 1.0;
  double cycle = std::fmod(phase, 1.0);
  if (cycle < 0.0)
    cycle += 1.0;

  // Sample through the recovered table builder. Building a table per call would
  // be wasteful, so the segment list is evaluated directly with the same
  // polynomial the table is filled from.
  const auto segs = std::span<const gma2::EffectCurveSegment>(e.curve);
  const float p = static_cast<float>(cycle);
  double out = 0.0;
  for (std::size_t i = 0; i < segs.size(); ++i) {
    const bool last = (i + 1 == segs.size());
    if (p >= segs[i].start && (last || p < segs[i + 1].start)) {
      const float offset = p - segs[i].start;
      const float quadratic = offset * segs[i].coefficients[3] + segs[i].coefficients[2];
      const float linear = quadratic * offset + segs[i].coefficients[1];
      out = static_cast<double>(linear * offset + segs[i].coefficients[0]);
      break;
    }
  }
  (void)period;
  return std::clamp(out, 0.0, 1.0);
}

} // namespace

std::vector<gma2::EffectCurveSegment> default_lfo_curve() {
  // Ascending 0 -> 1 over the first half cycle, descending back over the second.
  // Coefficients are chosen so the curve is piecewise linear and passes through
  // (0,0), (0.5,1), (1,0) exactly; the test checks those three points.
  gma2::EffectCurveSegment up;
  up.start = 0.0F;
  up.coefficients = {0.0F, 2.0F, 0.0F, 0.0F};

  gma2::EffectCurveSegment down;
  down.start = 0.5F;
  down.coefficients = {1.0F, -2.0F, 0.0F, 0.0F};

  return {up, down};
}

// Sin/Cos reconstructed from their mathematical shapes. These are native linear
// approximations, not recovered original spline coefficients.
static std::vector<gma2::EffectCurveSegment> harmonic_curve(double shift) {
  std::vector<gma2::EffectCurveSegment> segs;
  // Sample the sine finely and fit each span with a linear segment. Linear spans are
  // enough for a dimmer visual and keep the coefficients exact at the sample points.
  constexpr int kSteps = 16;
  for (int i = 0; i < kSteps; ++i) {
    const float start = static_cast<float>(i) / static_cast<float>(kSteps);
    const double y0 = 0.5 + 0.5 * std::sin(2.0 * 3.14159265358979323846 * (start + shift));
    const double y1 =
        0.5 + 0.5 * std::sin(2.0 * 3.14159265358979323846 * (start + 1.0F / kSteps + shift));
    const double slope = (y1 - y0) * kSteps;
    gma2::EffectCurveSegment s;
    s.start = start;
    // The sampler evaluates c0 + c1*offset with offset measured FROM the segment
    // start, so c0 is the level at that start. Subtracting slope*start here put the
    // value far above 1 and the sine clamped flat at full instead of oscillating.
    s.coefficients = {static_cast<float>(y0), static_cast<float>(slope), 0.0F, 0.0F};
    segs.push_back(s);
  }
  return segs;
}

std::vector<gma2::EffectCurveSegment> sine_curve() { return harmonic_curve(0.0); }
std::vector<gma2::EffectCurveSegment> cosine_curve() { return harmonic_curve(0.25); }

std::vector<gma2::EffectCurveSegment> flat_low_curve() {
  return {{0.0F, {0.0F, 0.0F, 0.0F, 0.0F}}};
}
std::vector<gma2::EffectCurveSegment> flat_high_curve() {
  return {{0.0F, {1.0F, 0.0F, 0.0F, 0.0F}}};
}
std::vector<gma2::EffectCurveSegment> ramp_minus_curve() {
  return {{0.0F, {1.0F, -1.0F, 0.0F, 0.0F}}};
}

// Legacy port Ramp: rising sawtooth (grandMA's Ramp Plus). Preserve old shows.
std::vector<gma2::EffectCurveSegment> ramp_curve() {
  gma2::EffectCurveSegment rise;
  rise.start = 0.0F;
  rise.coefficients = {0.0F, 1.0F, 0.0F, 0.0F};
  return {rise};
}

// PULSE: full for a quarter cycle, dark otherwise -- what `Effect ... Form Pulse`
// looks like on a rig.
std::vector<gma2::EffectCurveSegment> pulse_curve() {
  gma2::EffectCurveSegment on;
  on.start = 0.0F;
  on.coefficients = {1.0F, 0.0F, 0.0F, 0.0F};
  gma2::EffectCurveSegment off;
  off.start = 0.25F;
  off.coefficients = {0.0F, 0.0F, 0.0F, 0.0F};
  return {on, off};
}

// RANDOM: a fixed pseudo-random staircase. Deterministic from the seed so the same
// effect looks the same twice, which a live operator needs.
std::vector<gma2::EffectCurveSegment> random_curve(int seed) {
  std::vector<gma2::EffectCurveSegment> segs;
  constexpr int kSteps = 8;
  unsigned state = static_cast<unsigned>(seed) * 2654435761U + 1U;
  for (int i = 0; i < kSteps; ++i) {
    state = state * 1664525U + 1013904223U;
    const float level = static_cast<float>(state >> 24) / 255.0F;
    gma2::EffectCurveSegment s;
    s.start = static_cast<float>(i) / static_cast<float>(kSteps);
    s.coefficients = {level, 0.0F, 0.0F, 0.0F};
    segs.push_back(s);
  }
  return segs;
}

// The factory type takes no arguments, so a seeded curve needs a fixed seed here; the
// seed only exists to make repeats deterministic.
std::vector<gma2::EffectCurveSegment> random_curve_default() { return random_curve(1); }

const char* effect_form_at(std::size_t index) {
  static const char* const kForms[] = {
      "Sin", "Ramp", "Pulse", "Random", "Lfo", "Cos", "FlatLow", "FlatHigh", "RampMinus"};
  static_assert(sizeof(kForms) / sizeof(kForms[0]) == effect_form_count());
  return index < effect_form_count() ? kForms[index] : nullptr;
}

std::size_t effect_form_index(const std::string& form) {
  const auto wanted = curve_for_form(form);
  for (std::size_t i = 0; i < effect_form_count(); ++i) {
    if (wanted != nullptr && curve_for_form(effect_form_at(i)) == wanted)
      return i;
  }
  return effect_form_count();
}

bool set_effect_low(Effect& e, double low) {
  low = std::clamp(low, 0.0, 100.0);
  const double high = effect_high(e);
  if (low > high)
    return false;
  e.base = (low + high) / 2.0;
  e.width = high - low;
  return true;
}

bool set_effect_high(Effect& e, double high) {
  high = std::clamp(high, 0.0, 100.0);
  const double low = effect_low(e);
  if (high < low)
    return false;
  e.base = (low + high) / 2.0;
  e.width = high - low;
  return true;
}

CurveFactory curve_for_form(const std::string& form) {
  std::string f;
  f.reserve(form.size());
  for (const char c : form)
    f.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  if (f == "sin" || f == "sine")
    return &sine_curve;
  if (f == "cos" || f == "cosine")
    return &cosine_curve;
  if (f == "flatlow" || f == "flat low")
    return &flat_low_curve;
  if (f == "flathigh" || f == "flat high")
    return &flat_high_curve;
  if (f == "rampminus" || f == "ramp minus")
    return &ramp_minus_curve;
  if (f == "ramp" || f == "saw" || f == "rampplus" || f == "ramp plus")
    return &ramp_curve;
  if (f == "pulse")
    return &pulse_curve;
  if (f == "random" || f == "rand")
    return &random_curve_default;
  if (f == "lfo" || f == "triangle" || f == "tri" || f == "ramptriangle")
    return &default_lfo_curve;
  return nullptr;
}

void EffectEngine::add(Effect e) {
  stopped_.erase(e.number);
  if (e.curve.empty())
    e.curve = default_lfo_curve();
  effects_.push_back(std::move(e));
}

void EffectEngine::put(Effect e) {
  stopped_.erase(e.number);
  if (e.curve.empty())
    e.curve = default_lfo_curve();
  for (auto& existing : effects_) {
    if (existing.number == e.number) {
      existing = std::move(e);
      return;
    }
  }
  effects_.push_back(std::move(e));
}

const Effect* EffectEngine::find(int number) const {
  for (const auto& e : effects_) {
    if (e.number == number)
      return &e;
  }
  return nullptr;
}

bool EffectEngine::active(int number) const {
  return !stopped_.count(number) && find(number)!=nullptr;
}

bool EffectEngine::set_active(int number, bool on) {
  if (!find(number)) return false;
  if (on) stopped_.erase(number);
  else stopped_.insert(number);
  return true;
}

std::size_t EffectEngine::running_count() const {
  return static_cast<std::size_t>(std::count_if(effects_.begin(),effects_.end(),
      [&](const Effect& e){ return !e.fixtures.empty() && !stopped_.count(e.number); }));
}

double EffectEngine::sample(const Effect& e, double now) {
  const double period = e.period > 0.0 ? e.period : 1.0;
  const double phase = (now / period) + e.phase;
  const double v = curve_at(e, phase);
  // v is 0..1 from the curve; map it around the base with the given width.
  return std::clamp(e.base + (v - 0.5) * e.width, 0.0, 100.0);
}

std::map<int, double> EffectEngine::apply(const std::map<int, double>& values,
                                          double now) const {
  std::map<int, double> out = values;
  for (const auto& e : effects_) {
    if(stopped_.count(e.number)) continue;
    const double v = sample(e, now);
    const double delta = v - e.base; // additive layer on top of existing values
    for (int f : e.fixtures) {
      auto it = out.find(f);
      const double current = (it == out.end()) ? e.base : it->second;
      out[f] = std::clamp(current + delta, 0.0, 100.0);
    }
  }
  return out;
}

} // namespace gma2port

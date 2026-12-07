#include "gma2port/effect.hpp"

#include <algorithm>
#include <cmath>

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

void EffectEngine::add(Effect e) {
  if (e.curve.empty())
    e.curve = default_lfo_curve();
  effects_.push_back(std::move(e));
}

void EffectEngine::put(Effect e) {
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

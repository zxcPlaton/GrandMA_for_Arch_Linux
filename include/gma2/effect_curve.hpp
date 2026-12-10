#pragma once
#include <array>
#include <cstddef>
#include <optional>
#include <span>
namespace gma2 {
// Runtime polynomial representation, NOT a decoded DB_SUB_FORM/showfile layout.
struct EffectCurveSegment {
 float start=0.0F;
 // constant, linear, quadratic, cubic; evaluated relative to start.
 std::array<float,4> coefficients{};
};
// Recovered two-point solver 140324380 for a finite interval longer than
// binary32 epsilon. Optional endpoint derivatives replace raw 0xffffffff
// sentinels. Both absent deliberately gives a constant, NOT a secant line.
// This helper does not implement control-point mode selection or splines.
// Tiny/degenerate intervals and nonfinite/overflowing results are rejected.
[[nodiscard]] EffectCurveSegment make_effect_curve_pair(float start,float end,
 float start_value,float end_value,std::optional<float> start_slope=std::nullopt,
 std::optional<float> end_slope=std::nullopt);
inline constexpr std::size_t effect_curve_sample_count=8192;
using EffectCurveTable=std::array<float,effect_curve_sample_count>;
// Static algorithm recovery: gma2onpc.exe 1402ca2e0. Samples i/8191,
// chooses the last segment starting at/before that phase, and clips to [0,1].
// Before the first segment, period selects the last segment at phase+period;
// nullopt instead holds the first segment's constant coefficient.
// Starts must be finite/nondecreasing (duplicates select the last segment),
// coefficients finite, and period, when present, finite and strictly positive.
// This validates more strictly than the original; malformed/nonfinite original
// curve behavior is not claimed. No effect timing/fixture/layer engine is here.
[[nodiscard]] EffectCurveTable build_effect_curve_table(
 std::span<const EffectCurveSegment> segments,std::optional<float> period=1.0F,
 std::size_t max_segments=100000);
}

#pragma once
#include "gma2/effect_curve.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gma2port {

// Where an effect is anchored and how far it swings.
//
// The anchor is a base percentage per fixture; the shape comes from a recovered
// grandMA curve, so the motion uses the console's own polynomial evaluation
// rather than a sine wave invented here.
struct Effect {
    int number = 1;
    std::string name;
    // Fixtures the effect drives.
    std::vector<int> fixtures;
    double base = 0.0;    // centre in percent
    double width = 100.0; // peak-to-peak swing in percent
    double period = 1.0;  // seconds per cycle
    double phase = 0.0;   // 0..1 offset into the cycle
    // One curve segment set, sampled through the recovered table builder.
    std::vector<gma2::EffectCurveSegment> curve;
    // Waveform name as documented by the Effect Editor (Sin, Ramp, Pulse, Random, Lfo). Kept so
    // the Eff.Layer Form encoder can cycle to the NEXT form; the curve alone cannot be named.
    std::string form = "Lfo";
};

// Effect Layers values (official "Layers in Sheets – Channel Sheet and Fixture Sheet": Effect
// Layers list Form, Speed, ..., Low, High, ..., Phase, Width). The engine stores the midpoint
// `base` and the swing `width`; Low/High are the derived bounds:
//   Low  = base - width/2
//   High = base + width/2
[[nodiscard]] inline double effect_low(const Effect& e) {
    return std::clamp(e.base - e.width / 2.0, 0.0, 100.0);
}
[[nodiscard]] inline double effect_high(const Effect& e) {
    return std::clamp(e.base + e.width / 2.0, 0.0, 100.0);
}
// Sets one bound while keeping the other exact (so editing High never moves Low). Returns false
// and leaves the effect unchanged when the two bounds would invert (low > high).
[[nodiscard]] bool set_effect_low(Effect& e, double low);
[[nodiscard]] bool set_effect_high(Effect& e, double high);
// Supported waveform forms in encoder cycle order. Unknown names are refused; this is
// a subset of the official 23 forms, not a reconstruction of every original table.
[[nodiscard]] const char* effect_form_at(std::size_t index);
[[nodiscard]] constexpr std::size_t effect_form_count() { return 9; }
[[nodiscard]] std::size_t effect_form_index(const std::string& form);

// Evaluates effects over time and merges them into a value set.
//
// Time is injected, as with the fade engine, so a moving effect is testable
// without sleeping. Effects apply additively on top of the incoming values and
// are clamped to 0..100, which is how a relative effect layer behaves; an
// absolute layer would replace values instead, and that is not implemented.
class EffectEngine {
public:
    void add(Effect e);
    // Replaces the effect with the same number, or appends when none matches.
    // Re-authoring `Effect 1 ...` must not leave two effect 1s running, which
    // would double the swing and look like a different effect than was asked for.
    void put(Effect e);
    [[nodiscard]] const Effect* find(int number) const;
    [[nodiscard]] const std::vector<Effect>& effects() const { return effects_; }
    [[nodiscard]] std::size_t size() const { return effects_.size(); }
    // Stopping a local effect releases only its contribution; the stored
    // definition and all parameters remain available for edits/recall.
    [[nodiscard]] bool active(int number) const;
    [[nodiscard]] bool set_active(int number, bool on);
    [[nodiscard]] std::size_t running_count() const;
    void clear() { effects_.clear(); stopped_.clear(); }

    // Applies every enabled effect to `values` at time `now`. Fixtures named by an effect
    // but absent from `values` are added, starting from the effect's base, so an
    // effect on an unlit fixture still produces motion rather than nothing.
    [[nodiscard]] std::map<int, double>
    apply(const std::map<int, double>& values, double now) const;

    // The value one effect contributes at `now`, in percent, before merging.
    // Exposed because it is the unit that can be checked against a hand-computed
    // curve point.
    [[nodiscard]] static double sample(const Effect& e, double now);

private:
    std::vector<Effect> effects_;
    std::set<int> stopped_;
};

// The curve grandMA uses for a plain sine-like LFO, built from the recovered
// polynomial solver rather than from sin(): two segments covering a full cycle.
// This is deliberately a small, documented curve, not a claim to reproduce every
// form the console offers.
[[nodiscard]] std::vector<gma2::EffectCurveSegment> default_lfo_curve();

// Waveform forms, each a real segment table so the existing sampler evaluates them
// unchanged. grandMA names these SIN, RAMP, RANDOM, PULSE; a console with only one
// shape cannot build most effects, so the form is selectable with `Effect n Form X`.
[[nodiscard]] std::vector<gma2::EffectCurveSegment> sine_curve();
[[nodiscard]] std::vector<gma2::EffectCurveSegment> cosine_curve();
[[nodiscard]] std::vector<gma2::EffectCurveSegment> flat_low_curve();
[[nodiscard]] std::vector<gma2::EffectCurveSegment> flat_high_curve();
[[nodiscard]] std::vector<gma2::EffectCurveSegment> ramp_minus_curve();
[[nodiscard]] std::vector<gma2::EffectCurveSegment> ramp_curve();
[[nodiscard]] std::vector<gma2::EffectCurveSegment> pulse_curve();
[[nodiscard]] std::vector<gma2::EffectCurveSegment> random_curve(int seed);
[[nodiscard]] std::vector<gma2::EffectCurveSegment> random_curve_default();
// Looks a form up by name, case-insensitively. Returns nullptr when unknown so a
// typo is refused instead of silently falling back to the triangle.
using CurveFactory = std::vector<gma2::EffectCurveSegment> (*)();
[[nodiscard]] CurveFactory curve_for_form(const std::string& form);

} // namespace gma2port

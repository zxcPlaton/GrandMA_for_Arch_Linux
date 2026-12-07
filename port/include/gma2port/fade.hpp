#pragma once
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace gma2port {

// One cue's timing, in seconds. Empty means "not set" — which the console
// treats as an immediate snap, not as zero seconds of fancy easing.
struct FadeTiming {
    std::optional<double> fade;
    std::optional<double> delay;
};

// A cue transition: where values are going, and how long it should take.
// The key is generic because attribute levels are keyed by (fixture, attribute),
// not by fixture number, and duplicating the fade maths for them would mean two
// implementations that could disagree about timing.
template <typename Key> struct FadeTargetT {
    FadeTiming timing;
    std::map<Key, double> target;
};

// Drives values from their current state to a target over time.
//
// Time is injected, never read from a clock here: `tick(now)` takes the current
// time in seconds. That keeps the whole fade curve testable without sleeping,
// and it means the engine cannot disagree with the caller about what "now" is.
//
// A fade with no `fade` value snaps immediately on the first tick after its
// delay. That matches the console, where an unset fade means "jump".
template <typename Key> class FadeEngineT {
public:
    // Begins a transition. Any previous transition is abandoned, which is what
    // a console does when a new Go lands mid-fade.
    //
    // `now` is the time the transition starts; values before `delay` elapses
    // stay at their starting point.
    void start(const FadeTargetT<Key>& target, double now);

    // Advances to `now` and returns the current values. Calling this with a time
    // earlier than the previous call does not rewind: the engine treats time as
    // monotonic and ignores the backward step rather than producing a glitch.
    [[nodiscard]] std::map<Key, double> tick(double now);

    // True while a transition is still moving values.
    [[nodiscard]] bool running() const { return running_; }
    // True when the last transition has reached its target.
    [[nodiscard]] bool finished() const { return started_ && !running_; }

    // Current output without advancing time.
    [[nodiscard]] const std::map<Key, double>& values() const { return current_; }
    void set_values(const std::map<Key, double>& v);

    // Fraction of the fade completed, 0..1, for progress display.
    [[nodiscard]] double progress(double now) const;

private:
    std::map<Key, double> current_;
    std::map<Key, double> start_values_;
    std::map<Key, double> target_values_;
    double start_time_ = 0.0;
    double delay_ = 0.0;
    double fade_ = 0.0;
    double last_time_ = 0.0;
    bool running_ = false;
    bool started_ = false;
};

using FadeTarget = FadeTargetT<int>;
using FadeEngine = FadeEngineT<int>;

// Attribute-level keys: the fixture number and the attribute name as typed.
using AttributeKey = std::pair<int, std::string>;
using AttributeFadeTarget = FadeTargetT<AttributeKey>;
using AttributeFadeEngine = FadeEngineT<AttributeKey>;

// The template is defined in fade.cpp and instantiated there for both key types,
// so the implementation stays in one translation unit and the maths cannot drift
// between dimmers and attributes.
extern template class FadeEngineT<int>;
extern template class FadeEngineT<AttributeKey>;

} // namespace gma2port

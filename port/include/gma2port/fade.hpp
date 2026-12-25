#pragma once
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace gma2port {

// What makes a cue run. Go is manual. Time fires `trigger_time` seconds after the
// previous cue in the sequence started, Follow `trigger_time` seconds after the
// previous cue finished fading. The distinction matters: a Follow chain stays
// synchronised to the actual fades, a Time chain to the cue starts.
enum class CueTrigger { Go, Time, Follow };

// One cue's timing, in seconds. Empty means "not set" — which the console
// treats as an immediate snap, not as zero seconds of fancy easing.
struct FadeTiming {
    bool operator==(const FadeTiming&) const = default;
    std::optional<double> fade;
    std::optional<double> delay;
    // How the cue starts. Go is the default and the only trigger a user can act on
    // by hand; Time and Follow let a sequence drive itself, which is how a real show
    // runs without someone pressing a button for every cue.
    //
    // Kept inside the timing rather than beside it because a Time/Follow interval is
    // the same kind of quantity as a delay, and keeping the trigger with its time is
    // what stops the two being set separately and disagreeing.
    CueTrigger trigger = CueTrigger::Go;
    // Seconds for Time/Follow. Unset means "fire as soon as the condition holds",
    // which behaves like zero but is kept unset so a saved show never claims a time
    // nobody entered.
    std::optional<double> trigger_time;
    // Down/intensity-only overrides: absent inherits the corresponding in time.
    std::optional<double> out_fade;
    std::optional<double> out_delay;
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
    void start(const FadeTargetT<Key>& target, double now,
               const std::map<Key, double>& fallback = {});

    // Advances to `now` and returns the current values. Calling this with a time
    // earlier than the previous call does not rewind: the engine treats time as
    // monotonic and ignores the backward step rather than producing a glitch.
    [[nodiscard]] std::map<Key, double> tick(double now);

    // True while a transition is still moving values.
    [[nodiscard]] bool running() const { return running_ && !paused_; }
    [[nodiscard]] bool paused() const { return paused_; }
    void pause(double now);
    void resume(double now);
    // True when the last transition has reached its target.
    [[nodiscard]] bool finished() const { return started_ && !running_; }

    // Current output without advancing time.
    [[nodiscard]] const std::map<Key, double>& values() const { return current_; }
    void set_values(const std::map<Key, double>& v);

    // Fraction of the fade completed, 0..1, for progress display.
    [[nodiscard]] double progress(double now) const;
    [[nodiscard]] double duration() const { return delay_ + fade_; }

private:
    std::map<Key, double> current_;
    std::map<Key, double> start_values_;
    std::map<Key, double> target_values_;
    std::set<Key> release_fallback_;
    std::map<Key,std::pair<double,double>> key_timing_; // delay, fade
    double start_time_ = 0.0;
    double delay_ = 0.0;
    double fade_ = 0.0;
    double last_time_ = 0.0;
    bool running_ = false;
    bool paused_ = false;
    double paused_at_ = 0.0;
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

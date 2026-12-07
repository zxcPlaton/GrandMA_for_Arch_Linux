#pragma once
#include <map>
#include <optional>

namespace gma2port {

// One cue's timing, in seconds. Empty means "not set" — which the console
// treats as an immediate snap, not as zero seconds of fancy easing.
struct FadeTiming {
    std::optional<double> fade;
    std::optional<double> delay;
};

// A cue transition: where values are going, and how long it should take.
struct FadeTarget {
    FadeTiming timing;
    std::map<int, double> target; // fixture number -> percent
};

// Drives values from their current state to a target over time.
//
// Time is injected, never read from a clock here: `tick(now)` takes the current
// time in seconds. That keeps the whole fade curve testable without sleeping,
// and it means the engine cannot disagree with the caller about what "now" is.
//
// A fade with no `fade` value snaps immediately on the first tick after its
// delay. That matches the console, where an unset fade means "jump".
class FadeEngine {
public:
    // Begins a transition. Any previous transition is abandoned, which is what
    // a console does when a new Go lands mid-fade.
    //
    // `now` is the time the transition starts; values before `delay` elapses
    // stay at their starting point.
    void start(const FadeTarget& target, double now);

    // Advances to `now` and returns the current values. Calling this with a time
    // earlier than the previous call does not rewind: the engine treats time as
    // monotonic and ignores the backward step rather than producing a glitch.
    [[nodiscard]] std::map<int, double> tick(double now);

    // True while a transition is still moving values.
    [[nodiscard]] bool running() const { return running_; }
    // True when the last transition has reached its target.
    [[nodiscard]] bool finished() const { return started_ && !running_; }

    // Current output without advancing time.
    [[nodiscard]] const std::map<int, double>& values() const { return current_; }
    void set_values(const std::map<int, double>& v);

    // Fraction of the fade completed, 0..1, for progress display.
    [[nodiscard]] double progress(double now) const;

private:
    std::map<int, double> current_;
    std::map<int, double> start_values_;
    std::map<int, double> target_values_;
    double start_time_ = 0.0;
    double delay_ = 0.0;
    double fade_ = 0.0;
    double last_time_ = 0.0;
    bool running_ = false;
    bool started_ = false;
};

} // namespace gma2port

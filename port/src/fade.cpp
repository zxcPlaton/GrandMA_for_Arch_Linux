#include "gma2port/fade.hpp"

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <limits>

namespace gma2port {
namespace {

// Percent values are clamped to the range the console uses. A fade must never
// produce a negative or over-range level even if a target is malformed.
double clamp_percent(double v) { return std::clamp(v, 0.0, 100.0); }

template <typename Key> double value_or_zero(const std::map<Key, double>& m, const Key& key) {
  const auto it = m.find(key);
  return it == m.end() ? 0.0 : it->second;
}

} // namespace

template <typename Key>
void FadeEngineT<Key>::set_values(const std::map<Key, double>& v) {
  current_ = v;
  for (auto& kv : current_)
    kv.second = clamp_percent(kv.second);
}

template <typename Key> void FadeEngineT<Key>::start(const FadeTargetT<Key>& target, double now,
                                                        const std::map<Key,double>& fallback) {
  paused_ = false;
  start_values_ = current_;
  target_values_ = target.target;
  release_fallback_.clear();
  for (auto& kv : target_values_)
    kv.second = clamp_percent(kv.second);

  // Every key that appears on either side has to be interpolated: a fixture that
  // was lit and is absent from the new cue must fade out, not vanish.
  for (const auto& kv : target_values_) {
    if (start_values_.find(kv.first) == start_values_.end())
      start_values_[kv.first] = value_or_zero(fallback, kv.first);
  }
  for (const auto& kv : start_values_) {
    if (target_values_.find(kv.first) == target_values_.end()) {
      target_values_[kv.first] = value_or_zero(fallback, kv.first);
      if (fallback.count(kv.first)) release_fallback_.insert(kv.first);
    }
  }

  start_time_ = now;
  last_time_ = now;
  delay_ = target.timing.delay.value_or(0.0);
  fade_ = target.timing.fade.value_or(0.0);
  if (delay_ < 0.0)
    delay_ = 0.0;
  if (fade_ < 0.0)
    fade_ = 0.0;
  key_timing_.clear();
  // Only intensity engines (fixture/raw dimmer keys) use downward timing.
  // Position/color attributes use the ordinary In timing in either direction.
  if constexpr (std::is_same_v<Key,int>) {
    if ((target.timing.out_fade || target.timing.out_delay) && !target_values_.empty()) {
      double first=std::numeric_limits<double>::infinity(), last=0.0;
      for (const auto& [key,to] : target_values_) {
        const double from=value_or_zero(start_values_,key);
        const bool down=to<from;
        const double delay=std::max(0.0,down?target.timing.out_delay.value_or(delay_):delay_);
        const double fade=std::max(0.0,down?target.timing.out_fade.value_or(fade_):fade_);
        key_timing_[key]={delay,fade};
        first=std::min(first,delay);
        last=std::max(last,delay+fade);
      }
      delay_=first;
      fade_=std::max(0.0,last-first);
    }
  }
  running_ = true;
  started_ = true;

  // A zero-length transition is already at its destination.
  if (delay_ <= 0.0 && fade_ <= 0.0) {
    current_ = target_values_;
    for (const auto& key : release_fallback_) current_.erase(key);
    running_ = false;
  }
}

template <typename Key> double FadeEngineT<Key>::progress(double now) const {
  if (!started_)
    return 0.0;
  if (paused_)
    now = paused_at_;
  if (!running_)
    return 1.0;
  const double elapsed = now - start_time_ - delay_;
  if (fade_ <= 0.0)
    return elapsed >= 0.0 ? 1.0 : 0.0;
  if (elapsed <= 0.0)
    return 0.0;
  if (elapsed >= fade_)
    return 1.0;
  return elapsed / fade_;
}

template <typename Key> std::map<Key, double> FadeEngineT<Key>::tick(double now) {
  if (paused_)
    return current_;
  // Time only moves forward. A caller that steps back would otherwise make
  // values jump backwards; ignoring the call is the honest response.
  if (now < last_time_)
    now = last_time_;
  last_time_ = now;

  if (!running_)
    return current_;

  const double elapsed = now - start_time_;
  if (elapsed < delay_) {
    // Still delaying: hold the starting values exactly. A console does not creep
    // during the delay, and neither does this.
    current_ = start_values_;
    return current_;
  }

  const double t = progress(now);
  const double eased = std::clamp(t, 0.0, 1.0);

  for (const auto& kv : target_values_) {
    const double from = value_or_zero(start_values_, kv.first);
    const double to = kv.second;
    const auto custom=key_timing_.find(kv.first);
    double fraction=eased;
    if (custom!=key_timing_.end()) {
      const auto [delay,fade]=custom->second;
      const double e=elapsed-delay;
      fraction=e<0.0 ? 0.0 : fade<=0.0 ? 1.0 : std::clamp(e/fade,0.0,1.0);
    }
    current_[kv.first] = clamp_percent(from + (to - from) * fraction);
  }

  if (eased >= 1.0) {
    current_ = target_values_;
    for (const auto& key : release_fallback_) current_.erase(key);
    running_ = false;
  }
  return current_;
}

template <typename Key> void FadeEngineT<Key>::pause(double now) {
  if (paused_ || !started_)
    return;
  now = std::max(now, last_time_);
  static_cast<void>(tick(now));
  paused_at_ = now;
  paused_ = true;
}

template <typename Key> void FadeEngineT<Key>::resume(double now) {
  if (!paused_)
    return;
  now = std::max(now, paused_at_);
  start_time_ += now - paused_at_;
  last_time_ = now;
  paused_ = false;
}

// Exactly the two key types the console uses. Anything else would be a template
// instantiation nobody asked for, and the compilation cost of the whole math per
// type is not worth carrying.
template class FadeEngineT<int>;
template class FadeEngineT<AttributeKey>;

} // namespace gma2port

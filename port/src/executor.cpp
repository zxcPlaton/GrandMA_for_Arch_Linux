#include "gma2port/executor.hpp"

#include <algorithm>

namespace gma2port {

void ExecutorBank::assign_sequences(const std::vector<std::string>& labels) {
  executors_.clear();
  saved_fader_.clear();
  int n = 1;
  for (const auto& name : labels) {
    Executor e;
    e.number = n;
    e.sequence = n;
    e.label = name.empty() ? ("SEQ " + std::to_string(n)) : name;
    executors_.push_back(e);
    saved_fader_.push_back(1.0);
    ++n;
  }
}

void ExecutorBank::set_fader(std::size_t index, double level) {
  if (index >= executors_.size())
    return;
  executors_[index].fader = std::clamp(level, 0.0, 1.0);
}

double ExecutorBank::fader(std::size_t index) const {
  if (index >= executors_.size())
    return 0.0;
  return executors_[index].fader;
}

bool ExecutorBank::assign_sequence(std::size_t index, int sequence) {
  if (index >= executors_.size() || sequence <= 0)
    return false;
  executors_[index].sequence = sequence;
  return true;
}

bool ExecutorBank::clear_assignment(std::size_t index) {
  if (index >= executors_.size())
    return false;
  // 0 is the bank's own "drives nothing" value (sequence_of() returns 0 for it), so clearing needs no
  // second sentinel. Out of range is refused rather than silently ignored.
  executors_[index].sequence = 0;
  return true;
}

int ExecutorBank::sequence_of(std::size_t index) const {
  if (index >= executors_.size())
    return 0;
  return executors_[index].sequence;
}

void ExecutorBank::set_flash(std::size_t index, bool on) {
  if (index >= executors_.size())
    return;
  auto& e = executors_[index];
  if (on) {
    saved_fader_[index] = e.fader;
    e.fader = 1.0;
  } else {
    // Restore what the user had, not zero: releasing a flash must not black out
    // an executor that was at 40%.
    e.fader = saved_fader_[index];
  }
}

std::map<int, double>
ExecutorBank::combine(const std::vector<std::map<int, double>>& sequence_outputs) const {
  std::map<int, double> out;
  const std::size_t n = std::min(executors_.size(), sequence_outputs.size());
  for (std::size_t i = 0; i < n; ++i) {
    const double level = executors_[i].fader;
    for (const auto& [fixture, percent] : sequence_outputs[i]) {
      const double scaled = std::clamp(percent * level, 0.0, 100.0);
      auto it = out.find(fixture);
      // HTP: the brightest wins. This is a stated design choice, not a claim
      // about what every console mode does.
      if (it == out.end() || scaled > it->second)
        out[fixture] = scaled;
    }
  }
  return out;
}

} // namespace gma2port

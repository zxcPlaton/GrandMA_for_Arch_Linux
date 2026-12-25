#include "gma2port/executor.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace gma2port {

const char* button_function_name(ButtonFunction f) {
  switch (f) {
  case ButtonFunction::Go: return "Go";
  case ButtonFunction::GoBack: return "GoBack";
  case ButtonFunction::Pause: return "Pause";
  case ButtonFunction::Off: return "Off";
  case ButtonFunction::Toggle: return "Toggle";
  case ButtonFunction::Flash: return "Flash";
  }
  return "";
}

std::optional<ButtonFunction> parse_button_function(std::string_view word) {
  std::string name;
  for (const unsigned char ch : word)
    name.push_back(static_cast<char>(std::tolower(ch)));
  if (name == "go" || name == "go+") return ButtonFunction::Go;
  if (name == "goback" || name == "gob" || name == "go-") return ButtonFunction::GoBack;
  if (name == "pause") return ButtonFunction::Pause;
  if (name == "off") return ButtonFunction::Off;
  if (name == "toggle" || name == "tog") return ButtonFunction::Toggle;
  if (name == "flash" || name == "fla") return ButtonFunction::Flash;
  return std::nullopt;
}

const char* executor_priority_name(ExecutorPriority p) {
  switch(p) {
    case ExecutorPriority::LegacyMax:return "LegacyMax";
    case ExecutorPriority::Ltp:return "LTP";
    case ExecutorPriority::High:return "High";
  }
  return "";
}

std::optional<ExecutorPriority> parse_executor_priority(std::string_view word) {
  std::string name;
  for(unsigned char c:word) name.push_back(static_cast<char>(std::tolower(c)));
  if(name=="legacymax")return ExecutorPriority::LegacyMax;
  if(name=="ltp"||name=="5")return ExecutorPriority::Ltp;
  if(name=="high"||name=="4")return ExecutorPriority::High;
  return {};
}
bool ExecutorBank::assign_priority(std::size_t index,ExecutorPriority priority) {
  if(index>=executors_.size() || !*executor_priority_name(priority))return false;
  executors_[index].priority=priority;
  return true;
}

bool ExecutorBank::assign_button(std::size_t index, ButtonFunction function) {
  if (index >= executors_.size())
    return false;
  executors_[index].button_function = function;
  return true;
}

void ExecutorBank::assign_sequences(const std::vector<std::string>& labels) {
  executors_.clear();
  saved_fader_.clear();
  flashing_.clear();
  int n = 1;
  for (const auto& name : labels) {
    Executor e;
    e.number = n;
    e.sequence = n;
    e.label = name.empty() ? ("SEQ " + std::to_string(n)) : name;
    executors_.push_back(e);
    saved_fader_.push_back(1.0);
    flashing_.push_back(false);
    ++n;
  }
}

void ExecutorBank::restore_slots(std::vector<Executor> slots) {
  executors_ = std::move(slots);
  saved_fader_.clear();
  flashing_.assign(executors_.size(), false);
  for (auto& e : executors_) {
    e.button_on = false; // a show file does not restore a running sequence
    saved_fader_.push_back(e.fader);
  }
}

void ExecutorBank::new_show() {
  std::vector<Executor> slots(12);
  for (std::size_t i = 0; i < slots.size(); ++i) {
    slots[i].number = static_cast<int>(i + 1);
    slots[i].sequence = 0;
  }
  slots[0].sequence = 1;
  slots[0].label = "SEQUENCE 1";
  restore_slots(std::move(slots));
}

double ExecutorBank::authored_fader(std::size_t index) const {
  if (index >= executors_.size())
    return 0.0;
  return flashing_[index] ? saved_fader_[index] : executors_[index].fader;
}

void ExecutorBank::set_fader(std::size_t index, double level) {
  if (index >= executors_.size())
    return;
  if (flashing_[index])
    saved_fader_[index] = std::clamp(level, 0.0, 1.0);
  else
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
  if (executors_[index].label.empty())
    executors_[index].label = "SEQ " + std::to_string(sequence);
  return true;
}

bool ExecutorBank::clear_assignment(std::size_t index) {
  if (index >= executors_.size())
    return false;
  // 0 is the bank's own "drives nothing" value (sequence_of() returns 0 for it), so clearing needs no
  // second sentinel. Out of range is refused rather than silently ignored.
  executors_[index].sequence = 0;
  executors_[index].priority=ExecutorPriority::LegacyMax;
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
  if (flashing_[index] == on)
    return; // a repeated down/up cannot overwrite the level to restore
  flashing_[index] = on;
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

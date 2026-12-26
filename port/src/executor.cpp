#include "gma2port/executor.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <limits>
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
  if(index>=executors_.size()||executors_[index].group_master>0||!*executor_priority_name(priority))return false;
  executors_[index].priority=priority;
  return true;
}

bool ExecutorBank::assign_button(std::size_t index, ButtonFunction function) {
  if (index >= executors_.size()||executors_[index].group_master>0)
    return false;
  executors_[index].button_function = function;
  return true;
}

void ExecutorBank::assign_sequences(const std::vector<std::string>& labels) {
  addressing_ = ExecutorAddressing::Legacy;
  page_labels_.clear();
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

void ExecutorBank::restore_slots(std::vector<Executor> slots, ExecutorAddressing addressing) {
  addressing_ = addressing;
  page_labels_.clear();
  executors_ = std::move(slots);
  saved_fader_.clear();
  flashing_.assign(executors_.size(), false);
  for (auto& e : executors_) {
    e.button_on = false; // a show file does not restore a running sequence
    saved_fader_.push_back(e.fader);
  }
}

void ExecutorBank::new_show() {
  std::vector<Executor> slots(kPhysicalPageSize);
  for (std::size_t i = 0; i < slots.size(); ++i)
    slots[i].number = static_cast<int>(i + 1);
  restore_slots(std::move(slots), ExecutorAddressing::Physical);
}

bool ExecutorBank::set_page_labels(std::map<std::size_t,std::string> labels){
  if(addressing_!=ExecutorAddressing::NativePhysical&&!labels.empty())return false;
  for(const auto& [page,name]:labels){
    if(page>=size()/kPhysicalPageSize||name.size()>128||std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}))return false;
  }
  page_labels_=std::move(labels);return true;
}
std::optional<std::size_t> ExecutorBank::display_slot(std::size_t page, int number) const {
  if (!((number >= 1 && number <= 30) || (number >= 101 && number <= 130) ||
        (number >= 201 && number <= 220))) return {};
  if(addressing_==ExecutorAddressing::NativePhysical&&!page_labels_.count(page))return {};
  const std::size_t stride = physical_addressing() ? kPhysicalPageSize : 30;
  std::size_t within = 0;
  if (physical_addressing()) within = static_cast<std::size_t>(number - 1);
  else if (number >= 201) within = static_cast<std::size_t>(number - 201);
  else if (addressing_ == ExecutorAddressing::NativeButtons) return {}; // not decoded in native shows
  else within = static_cast<std::size_t>(number >= 101 ? number - 101 : number - 1);
  if (within >= size() || page > (size() - 1 - within) / stride) return {};
  return page * stride + within;
}

bool ExecutorBank::make_physical_page_available(std::size_t page) {
  if(addressing_==ExecutorAddressing::NativePhysical)return page_labels_.count(page)>0;
  if (addressing_ != ExecutorAddressing::Physical || page > (kMaxSlots-1)/kPhysicalPageSize) return false;
  const auto wanted = std::min(kMaxSlots,(page+1)*kPhysicalPageSize);
  if (wanted > size()) {
    const auto old = size();
    executors_.resize(wanted);
    saved_fader_.resize(wanted,1.0);
    flashing_.resize(wanted,false);
    for (auto i=old;i<wanted;++i) executors_[i].number=static_cast<int>(i+1);
  }
  return true;
}

bool ExecutorBank::has_saved_slot(std::size_t i) const {
  if (i>=size()) return false;
  if (!physical_addressing()) return true;
  const auto& e=executors_[i];
  return e.group_master>0||e.native_record_present||e.native_occupied||e.sequence!=0 || !e.label.empty() || authored_fader(i)!=1.0 ||
         e.button_function!=ButtonFunction::Go || e.priority!=ExecutorPriority::LegacyMax;
}

std::size_t ExecutorBank::command_slot(int number) const {
  if (number <= 0) return kInvalidSlot;
  // Old text and mapping remain exact, including later packed pages (231...).
  // Only 201..220 of each 30-wide native page have confirmed assignments.
  const bool packed_buttons = !physical_addressing() && number >= 201;
  if (addressing_ == ExecutorAddressing::NativeButtons && (!packed_buttons || (number-201)%30 >= 20))
    return kInvalidSlot;
  const auto index = static_cast<std::size_t>(number - (packed_buttons ? 201 : 1));
  if(addressing_==ExecutorAddressing::NativePhysical){
    const auto physical=static_cast<int>(index%kPhysicalPageSize)+1;
    const auto page=index/kPhysicalPageSize;
    if(!display_slot(page,physical))return kInvalidSlot;
  }
  return index < size() ? index : kInvalidSlot;
}

int ExecutorBank::command_number(std::size_t index) const {
  const int base = physical_addressing() ? 1 : 201;
  return index < size() && index <= static_cast<std::size_t>(std::numeric_limits<int>::max()-base)
         ? base + static_cast<int>(index) : 0;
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
  auto& slot=executors_[index];
  if(slot.group_master>0)return false;
  // Update this port's generated fallback on reassignment; authored names
  // are not overwritten. A title saying "SEQ 2" cannot drive sequence 1.
  const bool fallback = slot.native_occupied||slot.label.empty() ||
      (slot.sequence > 0 && slot.label == "SEQ " + std::to_string(slot.sequence));
  slot.sequence = sequence;
  slot.native_record_present=false;slot.native_occupied=false;slot.native_target_class=slot.native_target_id=0;slot.native_controls_verified=false;
  if (fallback) slot.label = "SEQ " + std::to_string(sequence);
  return true;
}

bool ExecutorBank::reserve_group_master(std::size_t index,int group,std::string label,double level){
  if(index>=executors_.size()||!physical_addressing()||native_addressing()||index%kPhysicalPageSize>=30||group<=0||!std::isfinite(level)||level<0||level>1||flashing(index))return false;
  auto& e=executors_[index];if(e.sequence>0||e.native_record_present||e.native_occupied||(e.group_master!=0&&e.group_master!=group))return false;
  e.group_master=group;e.label=std::move(label);set_fader(index,level);return true;
}
bool ExecutorBank::clear_group_master(std::size_t index){if(index>=executors_.size()||executors_[index].group_master<=0)return false;executors_[index].group_master=0;executors_[index].label.clear();set_fader(index,1.);return true;}
bool ExecutorBank::clear_assignment(std::size_t index) {
  if (index >= executors_.size()||executors_[index].group_master>0)
    return false;
  // 0 is the bank's own "drives nothing" value (sequence_of() returns 0 for it), so clearing needs no
  // second sentinel. Out of range is refused rather than silently ignored.
  executors_[index].sequence = 0;
  executors_[index].label.clear();
  executors_[index].priority=ExecutorPriority::LegacyMax;
  executors_[index].native_record_present=false;executors_[index].native_occupied=false;executors_[index].native_target_class=executors_[index].native_target_id=0;executors_[index].native_controls_verified=false;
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
  for (const auto& executor : executors_) {
    if (executor.sequence <= 0 || static_cast<std::size_t>(executor.sequence) > sequence_outputs.size()) continue;
    const double level = executor.fader;
    for (const auto& [fixture, percent] : sequence_outputs[static_cast<std::size_t>(executor.sequence - 1)]) {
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

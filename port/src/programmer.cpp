#include "gma2port/programmer.hpp"

#include <algorithm>
#include <cstdio>

namespace gma2port {

namespace {

std::string percent_text(double v) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.1f", v);
  return std::string(buf);
}

std::string join_numbers(const std::vector<int>& nums, std::size_t limit) {
  std::string out;
  for (std::size_t i = 0; i < nums.size() && i < limit; ++i) {
    if (i != 0)
      out += ", ";
    out += std::to_string(nums[i]);
  }
  if (nums.size() > limit)
    out += ", ...";
  return out;
}

} // namespace

std::vector<ProgrammerValue> Programmer::values() const {
  std::vector<ProgrammerValue> out;
  out.reserve(values_.size() + channels_.size() + attributes_.size());
  for (const auto& [number, percent] : values_) {
    ProgrammerValue v;
    v.number = number;
    v.percent = percent;
    v.is_zero = percent <= 0.0;
    v.is_fixture = true;
    out.push_back(v);
  }
  for (const auto& [number, percent] : channels_) {
    ProgrammerValue v;
    v.number = number;
    v.percent = percent;
    v.is_zero = percent <= 0.0;
    v.is_fixture = false;
    out.push_back(v);
  }
  for (const auto& [key, percent] : attributes_) {
    ProgrammerValue v;
    v.number = key.first;
    v.attribute = key.second;
    v.percent = percent;
    v.is_zero = percent <= 0.0;
    v.is_fixture = true;
    out.push_back(v);
  }
  return out;
}

// Which map a command edits. Fixtures and channels are separate namespaces:
// `Fixture 10 At 50` must not change channel 10, and before this existed it did,
// silently, because both wrote key 10 into one map.
std::map<int, double>& Programmer::edit_map(ObjectKind kind) {
  return kind == ObjectKind::Channel ? channels_ : values_;
}

const std::map<int, double>& Programmer::edit_map(ObjectKind kind) const {
  return kind == ObjectKind::Channel ? channels_ : values_;
}

Programmer::Result Programmer::select(const Command& cmd) {
  if (cmd.target.kind != ObjectKind::Fixture && cmd.target.kind != ObjectKind::Channel) {
    return {false, std::string("cannot select a ") + object_kind_name(cmd.target.kind) +
                       " in the programmer"};
  }
  selection_ = cmd.target.numbers();
  return {true, std::string(object_kind_name(cmd.target.kind)) + " " +
                    join_numbers(selection_, 8)};
}

Programmer::Result Programmer::set_at(const Command& cmd) {
  if (cmd.target.kind != ObjectKind::Fixture && cmd.target.kind != ObjectKind::Channel) {
    return {false, std::string("At is only implemented for Fixture/Channel, not ") +
                       object_kind_name(cmd.target.kind)};
  }
  const auto nums = cmd.target.numbers();
  if (nums.empty())
    return {false, "no objects to set"};

  // An attribute command is not a dimmer level: `Fixture 1 At Red Full` must set
  // red and leave the dimmer alone. Storing it in values_ would silently
  // overwrite the dimmer, which is exactly the failure this split prevents.
  if (!cmd.attribute.empty() && cmd.attribute != "dim") {
    if (cmd.target.kind != ObjectKind::Fixture)
      return {false, "attributes are only implemented for fixtures, not " +
                         std::string(object_kind_name(cmd.target.kind))};
    for (const int n : nums) {
      double v = 0.0;
      switch (cmd.at.mode) {
      case AtMode::Full:
        v = 100.0;
        break;
      case AtMode::Zero:
        v = 0.0;
        break;
      case AtMode::Absolute:
        v = cmd.at.percent;
        break;
      case AtMode::RelativeAdd:
      case AtMode::RelativeSub: {
        const auto it = attributes_.find({n, cmd.attribute});
        const double base = it == attributes_.end() ? 0.0 : it->second;
        v = cmd.at.mode == AtMode::RelativeAdd ? base + cmd.at.percent
                                               : base - cmd.at.percent;
        v = std::clamp(v, 0.0, 100.0);
        break;
      }
      }
      attributes_[{n, cmd.attribute}] = v;
    }
    selection_ = nums;
    return {true, "set " + std::to_string(nums.size()) + " fixture(s) " + cmd.attribute};
  }

  // Fixtures and channels are distinct namespaces. Writing both into values_
  // meant `Fixture 10 At 50` then `Channel 10 At 90` left one entry at 90.
  auto& dst = edit_map(cmd.target.kind);
  const char* noun = cmd.target.kind == ObjectKind::Channel ? "channel" : "fixture";

  for (const int n : nums) {
    double v = 0.0;
    switch (cmd.at.mode) {
    case AtMode::Full:
      v = 100.0;
      break;
    case AtMode::Zero:
      v = 0.0;
      break;
    case AtMode::Absolute:
      v = cmd.at.percent;
      break;
    case AtMode::RelativeAdd:
    case AtMode::RelativeSub: {
      // Relative values are relative to what is already staged; an unset object
      // starts from 0 rather than from an invented default.
      const auto it = dst.find(n);
      const double base = it == dst.end() ? 0.0 : it->second;
      v = cmd.at.mode == AtMode::RelativeAdd ? base + cmd.at.percent
                                             : base - cmd.at.percent;
      v = std::clamp(v, 0.0, 100.0);
      break;
    }
    }
    dst[n] = v;
  }
  selection_ = nums;
  return {true, "At " + percent_text(cmd.at.mode == AtMode::Full ? 100.0 : cmd.at.percent) +
                    " -> " + std::to_string(nums.size()) +
                    (nums.size() == 1 ? " " : " ") + noun + (nums.size() == 1 ? "" : "s")};
}

Programmer::Result Programmer::clear_all() {
  values_.clear();
  channels_.clear();
  // Colour/position levels are part of the programmer too. Leaving them behind
  // meant `Clear` wiped the dimmer but kept the colour, so a cleared rig could
  // still show the last colour someone programmed.
  attributes_.clear();
  selection_.clear();
  return {true, "programmer cleared"};
}

Programmer::Result Programmer::off(const Command& cmd) {
  // `Off` with no target clears the whole programmer, as on the console.
  if (cmd.target.empty())
    return clear_all();
  if (cmd.target.kind != ObjectKind::Fixture && cmd.target.kind != ObjectKind::Channel)
    return {false, "Off is only implemented for Fixture/Channel"};

  auto& src = edit_map(cmd.target.kind);
  std::size_t removed = 0;
  for (const int n : cmd.target.numbers()) {
    removed += src.erase(n);
    // Off must drop that fixture's attributes as well, otherwise the level is
    // gone but its colour stays lit.
    if (cmd.target.kind == ObjectKind::Fixture) {
      for (auto it = attributes_.begin(); it != attributes_.end();) {
        if (it->first.first == n) {
          it = attributes_.erase(it);
          ++removed;
        } else {
          ++it;
        }
      }
    }
    auto it = std::find(selection_.begin(), selection_.end(), n);
    if (it != selection_.end())
      selection_.erase(it);
  }
  // Removing something that was never staged is not an error on a console, but
  // reporting the real count avoids the impression that work was done.
  return {true, "Off: " + std::to_string(removed) + " removed"};
}

Programmer::Result Programmer::apply(const Command& cmd) {
  Result r;
  switch (cmd.kind) {
  case CommandKind::Empty:
    r = {true, ""};
    break;
  case CommandKind::Clear:
    r = clear_all();
    break;
  case CommandKind::Off:
    r = off(cmd);
    break;
  case CommandKind::Select:
    r = select(cmd);
    break;
  case CommandKind::SetAt:
    r = set_at(cmd);
    break;
  case CommandKind::Timing:
    // Fade/Delay set the timing the next Store records. That is the console's
    // business, not the programmer's, so nothing changes here.
    r = {true, ""};
    break;
  case CommandKind::Help:
    r = {true,
         "Fixture n [Thru m] [At v] | Channel n [Thru m] [At v] | Off [Fixture n] | Clear | "
         "Fade s | Delay s | Store Cue n | Update Cue n | Go [Cue n] | Goto Cue n | "
         "Delete Cue n | Copy Cue a At Cue b | Move Cue a At Cue b | "
         "Label Cue n \"name\" | Patch Fixture n At Universe u Address a [Footprint f] | "
         "Effect n Period s [Base b] [Width w] [Phase ph] Fixture f [Thru g] | "
         "Save <file> | Load <file>"};
    break;
  case CommandKind::Store:
    // Handled by Console: it owns the cue store. Reaching here means the
    // command ran without a console attached, which is a real limitation, not
    // a silent success.
    r = {false, "Store needs the cue engine: run it through Console"};
    break;
  case CommandKind::Delete:
    r = {false, "Delete needs the console: run it through Console"};
    break;
  case CommandKind::Update:
    // Update merges into an existing cue, which only the console's cue store can
    // do. Saying "ok" here would claim a cue changed when nothing did.
    r = {false, "Update needs the console: run it through Console"};
    break;
  case CommandKind::Label:
    r = {false, "Label needs the console: run it through Console"};
    break;
  case CommandKind::Go:
  case CommandKind::Goto:
    r = {false, "Go needs the cue engine: run it through Console"};
    break;
  case CommandKind::Save:
  case CommandKind::Load:
    // File access belongs to the console, not the programmer: the programmer
    // holds staged values, it does not own the cue store or effects.
    r = {false, "Save/Load need the console: run it through Console"};
    break;
  case CommandKind::Copy:
  case CommandKind::Move:
    r = {false, "Copy/Move need the console: run it through Console"};
    break;
  case CommandKind::Patch:
    r = {false, "Patch needs the console: run it through Console"};
    break;
  case CommandKind::Effect:
    // Effects belong to the console's effect engine, which the programmer does not
    // own. Reporting ok here would claim motion that is not running.
    r = {false, "Effect needs the console: run it through Console"};
    break;
  case CommandKind::Invalid:
    r = {false, cmd.error.empty() ? "invalid command" : cmd.error};
    break;
  }
  last_message_ = r.message;
  last_ok_ = r.ok;
  return r;
}

} // namespace gma2port

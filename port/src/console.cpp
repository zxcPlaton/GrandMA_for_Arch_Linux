#include "gma2port/console.hpp"

#include <algorithm>

namespace gma2port {

Console::Console(std::shared_ptr<ArtNetSender> output) : output_(std::move(output)) {}

const StoredCue* Console::find_cue(int number) const {
  for (const auto& c : cues_) {
    if (c.number == number)
      return &c;
  }
  return nullptr;
}

Console::Result Console::store(const Command& cmd, const Programmer& programmer) {
  // `Store Cue 3` or `Store Sequence 1 Cue 3`. The outer object, when given, is
  // the sequence; the inner one is the cue.
  ObjectKind cue_kind = cmd.container.kind;
  std::vector<NumberRange> cue_ranges = cmd.container.ranges;
  int sequence = 1;

  if (!cmd.target.empty()) {
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Store: only cues can be stored"};
    cue_kind = ObjectKind::Cue;
    cue_ranges = cmd.target.ranges;
    if (cmd.container.kind != ObjectKind::Sequence)
      return {false, "Store: the outer object must be a sequence"};
    sequence = cmd.container.ranges.front().from;
  }
  if (cue_kind != ObjectKind::Cue)
    return {false, "Store: only cues can be stored"};

  const auto numbers = cue_ranges.empty() ? std::vector<int>{}
                                          : [&] {
                                              Selector s;
                                              s.kind = ObjectKind::Cue;
                                              s.ranges = cue_ranges;
                                              return s.numbers();
                                            }();
  if (numbers.empty())
    return {false, "Store: no cue number"};

  // Storing nothing would create an empty cue, which the console does not do
  // from an empty programmer either. Refuse instead of writing a hollow cue.
  if (programmer.empty())
    return {false, "Store: programmer is empty, nothing to store"};

  int stored = 0;
  for (int n : numbers) {
    const auto existing = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
      return c.number == n && c.sequence == sequence;
    });
    StoredCue cue;
    cue.sequence = sequence;
    cue.number = n;
    cue.values = programmer.raw_values();
    cue.timing = pending_timing_;
    if (existing != cues_.end())
      *existing = cue; // overwrite, which is what Store does on an existing cue
    else
      cues_.push_back(cue);
    ++stored;
  }

  last_message_ = "Stored " + std::to_string(stored) + " cue(s)";
  return {true, last_message_};
}

Console::Result Console::go(int cue_number, double now) {
  const StoredCue* cue = find_cue(cue_number);
  if (cue == nullptr)
    return {false, "Go: cue " + std::to_string(cue_number) + " does not exist"};

  FadeTarget target;
  target.timing = cue->timing;
  target.target = cue->values;
  fade_.start(target, now);
  playhead_ = cue_number;

  last_message_ = "Go cue " + std::to_string(cue_number);
  return {true, last_message_};
}

Console::Result Console::apply(const Command& cmd, const Programmer& programmer) {
  switch (cmd.kind) {
  case CommandKind::Timing: {
    // The command carries which timing it is in `label`.
    if (cmd.label == "fade")
      pending_timing_.fade = cmd.timing_seconds;
    else if (cmd.label == "delay")
      pending_timing_.delay = cmd.timing_seconds;
    else
      return {false, "Timing: unknown kind"};
    last_message_ = cmd.label + " " + std::to_string(cmd.timing_seconds) + "s set";
    return {true, last_message_};
  }
  case CommandKind::Store:
    return store(cmd, programmer);
  case CommandKind::Go:
  case CommandKind::Goto: {
    // Go with no number advances to the next cue after the playhead.
    if (cmd.target.empty()) {
      int next = 0;
      for (const auto& c : cues_) {
        if (c.number > playhead_) {
          next = c.number;
          break;
        }
      }
      if (next == 0)
        return {false, "Go: no cue after " + std::to_string(playhead_)};
      return go(next, last_now_);
    }
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Go: only cues can be triggered"};
    return go(cmd.target.ranges.front().from, last_now_);
  }
  case CommandKind::Empty:
    return {true, {}};
  case CommandKind::Select:
  case CommandKind::SetAt:
  case CommandKind::Clear:
  case CommandKind::Off:
    // Programming edits change what is on output, so the fade engine's current
    // values follow the programmer. Without this a Go would fade from the wrong
    // starting point (or from nothing at all).
    fade_.set_values(programmer.raw_values());
    return {false, {}};
  default:
    // Everything else is handled by the programmer, or refused there. Saying so
    // here as well would double-report.
    return {false, {}};
  }
}

std::map<int, double> Console::tick(double now, bool emit) {
  if (!has_clock_) {
    has_clock_ = true;
    last_now_ = now;
  }
  last_now_ = std::max(last_now_, now);

  const auto values = fade_.tick(now);
  // Effects are layered on the cue output before it leaves the console, so a
  // running effect reaches the rig on the same frames as the fade.
  const auto merged =
      effects_.size() == 0 ? values : effects_.apply(values, now);
  if (emit) {
    if (output_)
      output_->send(merged);
    else
      ++frames_computed_;
  }
  return merged;
}

} // namespace gma2port

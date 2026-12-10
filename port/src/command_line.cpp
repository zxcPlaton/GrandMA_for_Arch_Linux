#include "gma2port/command_line.hpp"

namespace gma2port {

// UTF-8 continuation bytes are 10xxxxxx. Stepping onto leading bytes only keeps
// the cursor on code point boundaries, so no edit can produce invalid UTF-8.
std::size_t CommandLine::prev_boundary(const std::string& s, std::size_t i) {
  if (i == 0)
    return 0;
  --i;
  while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80)
    --i;
  return i;
}

std::size_t CommandLine::next_boundary(const std::string& s, std::size_t i) {
  if (i >= s.size())
    return s.size();
  ++i;
  while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80)
    ++i;
  return i;
}

void CommandLine::reset_history_walk() {
  history_index_ = -1;
  pending_.clear();
}

void CommandLine::set_text(std::string text) {
  text_ = std::move(text);
  cursor_ = text_.size();
  reset_history_walk();
}

void CommandLine::insert(char c) {
  text_.insert(cursor_, 1, c);
  ++cursor_;
  reset_history_walk();
}

void CommandLine::insert(const std::string& utf8) {
  text_.insert(cursor_, utf8);
  cursor_ += utf8.size();
  reset_history_walk();
}

void CommandLine::backspace() {
  if (cursor_ == 0)
    return;
  const std::size_t from = prev_boundary(text_, cursor_);
  text_.erase(from, cursor_ - from);
  cursor_ = from;
  reset_history_walk();
}

void CommandLine::delete_forward() {
  if (cursor_ >= text_.size())
    return;
  const std::size_t to = next_boundary(text_, cursor_);
  text_.erase(cursor_, to - cursor_);
  reset_history_walk();
}

void CommandLine::move_left() {
  cursor_ = prev_boundary(text_, cursor_);
}

void CommandLine::move_right() {
  cursor_ = next_boundary(text_, cursor_);
}

void CommandLine::move_home() { cursor_ = 0; }

void CommandLine::move_end() { cursor_ = text_.size(); }

void CommandLine::submit(std::string line) {
  // Blank lines are not stored: pressing Enter on an empty prompt must not make
  // Up return an empty line later.
  if (!line.empty())
    history_.push_back(std::move(line));
  text_.clear();
  cursor_ = 0;
  reset_history_walk();
}

void CommandLine::history_prev() {
  if (history_.empty())
    return;
  if (history_index_ < 0) {
    // Entering history: remember what the user had typed so it can come back.
    pending_ = text_;
    history_index_ = static_cast<long>(history_.size()) - 1;
  } else if (history_index_ > 0) {
    --history_index_;
  } else {
    return; // already at the oldest entry
  }
  text_ = history_[static_cast<std::size_t>(history_index_)];
  cursor_ = text_.size();
}

void CommandLine::history_next() {
  if (history_index_ < 0)
    return;
  const auto last = static_cast<long>(history_.size()) - 1;
  if (history_index_ < last) {
    ++history_index_;
    text_ = history_[static_cast<std::size_t>(history_index_)];
  } else {
    // Past the newest entry: restore the unfinished line.
    history_index_ = -1;
    text_ = pending_;
    pending_.clear();
  }
  cursor_ = text_.size();
}

void CommandLine::clear() {
  text_.clear();
  cursor_ = 0;
  reset_history_walk();
}

} // namespace gma2port

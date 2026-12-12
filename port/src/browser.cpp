#include "gma2port/browser.hpp"
#include <algorithm>
#include <cctype>

namespace gma2port {

namespace {

// Lower-cases ASCII so the filter is case-insensitive without depending on the
// locale. Non-ASCII bytes are left alone: names can contain UTF-8, and folding
// them incorrectly would be worse than not folding at all.
std::string fold(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char c : text) {
    const auto u = static_cast<unsigned char>(c);
    out.push_back(u < 0x80 ? static_cast<char>(std::tolower(u)) : c);
  }
  return out;
}

bool matches(const std::string& needle, const BrowserRow& row) {
  if (needle.empty())
    return true;
  return fold(row.key).find(needle) != std::string::npos ||
         fold(row.label).find(needle) != std::string::npos;
}

} // namespace

void Browser::load(const std::vector<gma2::SequenceEntry>& sequences) {
  sequences_ = sequences;
  cue_count_ = 0;
  for (const auto& seq : sequences_)
    cue_count_ += seq.cues.size();
  // A filter describes the old show. Keeping it would silently hide objects of
  // the newly opened show, which looks like a decode failure.
  filter_.clear();
  selection_ = 0;
  scroll_ = 0;
  rebuild();
}

void Browser::set_filter(std::string filter) {
  if (filter == filter_)
    return;
  filter_ = std::move(filter);
  selection_ = 0;
  scroll_ = 0;
  rebuild();
}

void Browser::rebuild() {
  visible_.clear();
  const std::string needle = fold(filter_);

  for (std::size_t si = 0; si < sequences_.size(); ++si) {
    const auto& seq = sequences_[si];
    BrowserRow head;
    head.key = std::to_string(seq.position);
    head.label = seq.name ? *seq.name : "SEQUENCE " + std::to_string(seq.position);
    head.indent = 0;
    head.is_sequence = true;
    head.sequence_index = si;

    // A sequence header is kept when it matches itself, or when any of its cues
    // matches: dropping the header would hide the cues' owner and make the list
    // read as if the cues were loose.
    std::vector<BrowserRow> cue_rows;
    cue_rows.reserve(seq.cues.size());
    for (std::size_t ci = 0; ci < seq.cues.size(); ++ci) {
      const auto& cue = seq.cues[ci];
      BrowserRow r;
      r.key = std::to_string(seq.position) + "." + std::to_string(cue.position);
      r.label = cue.name ? *cue.name : "CUE " + std::to_string(cue.position);
      r.indent = 1;
      r.is_sequence = false;
      r.sequence_index = si;
      r.cue_index = ci;
      cue_rows.push_back(std::move(r));
    }

    const bool head_matches = matches(needle, head);
    bool any_cue = false;
    for (const auto& r : cue_rows) {
      if (matches(needle, r)) {
        any_cue = true;
        break;
      }
    }
    if (!head_matches && !any_cue)
      continue;

    visible_.push_back(std::move(head));
    for (auto& r : cue_rows) {
      if (head_matches || matches(needle, r))
        visible_.push_back(std::move(r));
    }
  }

  if (selection_ >= visible_.size())
    selection_ = visible_.empty() ? 0 : visible_.size() - 1;
}

const BrowserRow* Browser::selected_row() const {
  if (selection_ >= visible_.size())
    return nullptr;
  return &visible_[selection_];
}

const gma2::CueEntry* Browser::selected_cue() const {
  const BrowserRow* row = selected_row();
  if (row == nullptr || row->is_sequence)
    return nullptr;
  if (row->sequence_index >= sequences_.size())
    return nullptr;
  const auto& cues = sequences_[row->sequence_index].cues;
  if (row->cue_index >= cues.size())
    return nullptr;
  return &cues[row->cue_index];
}

void Browser::set_selection(std::size_t index) {
  if (visible_.empty()) {
    selection_ = 0;
    return;
  }
  selection_ = std::min(index, visible_.size() - 1);
}

void Browser::move(int delta) {
  if (visible_.empty())
    return;
  // Clamp rather than wrap: both ends of the list stay hard stops.
  if (delta < 0) {
    const auto step = static_cast<std::size_t>(-delta);
    selection_ = step > selection_ ? 0 : selection_ - step;
  } else {
    const auto step = static_cast<std::size_t>(delta);
    const std::size_t last = visible_.size() - 1;
    selection_ = step > last - selection_ ? last : selection_ + step;
  }
}

void Browser::move_page(int page_rows) {
  // Zero has no direction, so it is a no-op. Negative sizes are Page Up and
  // must work: rejecting them would make the key silently do nothing.
  if (page_rows == 0)
    return;
  move(page_rows);
}

void Browser::ensure_visible(int visible_rows) {
  if (visible_rows <= 0 || visible_.empty())
    return;
  const auto rows = static_cast<std::size_t>(visible_rows);
  if (selection_ < scroll_) {
    scroll_ = selection_;
  } else if (selection_ >= scroll_ + rows) {
    scroll_ = selection_ - rows + 1;
  }
  // Never leave blank space below the last row when the list is shorter than the
  // viewport, because that looks like a rendering bug rather than a short list.
  const std::size_t max_scroll =
      visible_.size() > rows ? visible_.size() - rows : 0;
  scroll_ = std::min(scroll_, max_scroll);
}

} // namespace gma2port

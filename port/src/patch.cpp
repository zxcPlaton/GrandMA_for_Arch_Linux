#include "gma2port/patch.hpp"

#include <algorithm>
#include <cmath>

namespace gma2port {

bool PatchTable::set(const PatchEntry& entry) {
  if (entry.footprint == 0) {
    error_ = "patch: footprint must be at least 1";
    return false;
  }
  if (entry.address == 0) {
    // Addresses are 1-based on the console; 0 would mean "before the universe".
    error_ = "patch: address starts at 1";
    return false;
  }
  const int last = static_cast<int>(entry.address) + static_cast<int>(entry.footprint) - 1;
  if (last > static_cast<int>(kMaxAddress)) {
    error_ = "patch: fixture " + std::to_string(entry.fixture) + " ends at channel " +
             std::to_string(last) + ", past 512; it would wrap into the wrong universe";
    return false;
  }

  // Reject an overlap with another fixture in the same universe. A real console
  // refuses this, and allowing it would mean two fixtures fighting over one
  // channel with the result depending on iteration order.
  const int first = static_cast<int>(entry.address);
  for (const auto& other : entries_) {
    if (other.fixture == entry.fixture || other.universe != entry.universe)
      continue;
    const int o_first = static_cast<int>(other.address);
    const int o_last = o_first + static_cast<int>(other.footprint) - 1;
    if (first <= o_last && o_first <= last) {
      error_ = "patch: fixture " + std::to_string(entry.fixture) + " at " +
               std::to_string(first) + "-" + std::to_string(last) + " overlaps fixture " +
               std::to_string(other.fixture) + " at " + std::to_string(o_first) + "-" +
               std::to_string(o_last) + " in universe " + std::to_string(entry.universe);
      return false;
    }
  }

  // Replace the existing entry rather than adding a second one for the same
  // fixture: two patches for one fixture would make the output depend on order.
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const PatchEntry& e) { return e.fixture == entry.fixture; });
  if (it != entries_.end())
    *it = entry;
  else
    entries_.push_back(entry);

  std::sort(entries_.begin(), entries_.end(),
            [](const PatchEntry& a, const PatchEntry& b) { return a.fixture < b.fixture; });
  error_.clear();
  return true;
}

const PatchEntry* PatchTable::find(int fixture) const {
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const PatchEntry& e) { return e.fixture == fixture; });
  return it == entries_.end() ? nullptr : &*it;
}

std::uint16_t PatchTable::max_universe() const {
  std::uint16_t u = 0;
  for (const auto& e : entries_)
    u = std::max(u, e.universe);
  return u;
}

std::vector<std::uint8_t> percent_to_dmx_patched(const std::map<int, double>& values,
                                                const PatchTable& patch,
                                                std::uint16_t universe) {
  std::vector<std::uint8_t> frame(512, 0);
  for (const auto& [fixture, percent] : values) {
    const PatchEntry* e = patch.find(fixture);
    // Unpatched fixtures are skipped. Placing them at a guessed address would
    // silently drive real hardware someone did not aim at.
    if (e == nullptr || e->universe != universe)
      continue;
    const double clamped = std::clamp(percent, 0.0, 100.0);
    const auto level = static_cast<std::uint8_t>(std::lround(clamped * 255.0 / 100.0));
    // Only the first channel of the footprint carries the dimmer level; the rest
    // stay at zero until attribute-level output is recovered, which is stated in
    // the docs rather than filled with invented values.
    const std::size_t idx = static_cast<std::size_t>(e->address) - 1;
    if (idx < frame.size())
      frame[idx] = level;
  }
  return frame;
}

void apply_raw_channels(std::vector<std::uint8_t>& frame,
                        const std::map<int, double>& channels) {
  for (const auto& [channel, percent] : channels) {
    // 1-based on the console; 0 would mean "before channel 1".
    if (channel < 1)
      continue;
    const std::size_t idx = static_cast<std::size_t>(channel) - 1;
    if (idx >= frame.size())
      continue;
    const double clamped = std::clamp(percent, 0.0, 100.0);
    frame[idx] = static_cast<std::uint8_t>(std::lround(clamped * 255.0 / 100.0));
  }
}

} // namespace gma2port

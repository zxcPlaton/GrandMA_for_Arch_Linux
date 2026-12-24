#include "gma2port/patch.hpp"
#include "gma2port/fixture_profile.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace gma2port {

bool PatchTable::set(const PatchEntry& entry) {
  if (entry.fixture <= 0 || entry.universe == 0) {
    error_ = "patch: fixture and universe must be positive";
    return false;
  }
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

bool PatchTable::erase(int fixture) {
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const PatchEntry& e) { return e.fixture == fixture; });
  if (it == entries_.end())
    return false;
  entries_.erase(it);
  // The type, attribute and inversion records belong to the entry, so they go with it. Leaving them
  // behind would let a re-patch of the same number inherit the previous fixture's type silently,
  // which is how the wrong profile ends up driving a light.
  types_.erase(fixture);
  inverted_.erase(fixture);
  clear_channel_attributes(fixture);
  return true;
}

void PatchTable::set_type(int fixture, std::string type) {
  if (type.empty())
    types_.erase(fixture);
  else
    types_[fixture] = std::move(type);
}

std::string PatchTable::type_of(int fixture) const {
  const auto it = types_.find(fixture);
  return it == types_.end() ? std::string() : it->second;
}

void PatchTable::clear_channel_attributes(int fixture) {
  for (auto it = channel_attributes_.begin(); it != channel_attributes_.end();) {
    if (it->first.first == fixture)
      it = channel_attributes_.erase(it);
    else
      ++it;
  }
}

void PatchTable::set_channel_attribute(int fixture, int offset, std::string name) {
  if (name.empty() || offset < 0)
    return;
  channel_attributes_[std::make_pair(fixture, offset)] = std::move(name);
}

std::string PatchTable::channel_attribute_of(int fixture, int offset) const {
  // An unknown offset is EMPTY, not a fallback name: the Channel Sheet must be able to tell "the show
  // did not resolve this" from "the attribute is called something", and a borrowed neighbour's name
  // would label a channel with someone else's attribute.
  if (offset < 0)
    return std::string();
  const auto it = channel_attributes_.find(std::make_pair(fixture, offset));
  return it == channel_attributes_.end() ? std::string() : it->second;
}

int PatchTable::channel_of_attribute(int fixture, const std::string& attribute) const {
  // Case-folded because the show stores GOBO1 and a user types `Gobo1`. A
  // case-sensitive comparison would find nothing and the level would land on the
  // dimmer instead -- a wrong channel rather than a visible error.
  auto fold = [](std::string s) {
    for (char& c : s)
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
  };
  const std::string want = fold(attribute);
  for (int offset = 0; offset < 512; ++offset) {
    const auto it = channel_attributes_.find(std::make_pair(fixture, offset));
    if (it != channel_attributes_.end() && fold(it->second) == want)
      return offset;
  }
  return -1;
}

// Pan/tilt mirroring. Both bits are cleared when neither axis is inverted, so a
// fixture that was once inverted and then fixed leaves no stale entry behind -- the
// kind of leftover that makes a later reader believe an axis is still reversed.
void PatchTable::set_inverted(int fixture, bool pan, bool tilt) {
  unsigned char bits = 0;
  if (pan)
    bits |= 1;
  if (tilt)
    bits |= 2;
  if (bits == 0)
    inverted_.erase(fixture);
  else
    inverted_[fixture] = bits;
}

bool PatchTable::pan_inverted(int fixture) const {
  const auto it = inverted_.find(fixture);
  return it != inverted_.end() && (it->second & 1) != 0;
}

bool PatchTable::tilt_inverted(int fixture) const {
  const auto it = inverted_.find(fixture);
  return it != inverted_.end() && (it->second & 2) != 0;
}

// Packed form, used by the show file. Kept here so the bit meanings are defined in
// exactly one place: a file reader that re-derives them is how the writer and the
// reader end up disagreeing about which bit is which axis.
void PatchTable::set_inverted_bits(int fixture, unsigned char bits) {
  set_inverted(fixture, (bits & 1) != 0, (bits & 2) != 0);
}

std::uint16_t PatchTable::max_universe() const {
  std::uint16_t u = 0;
  for (const auto& e : entries_)
    u = std::max(u, e.universe);
  return u;
}

std::vector<std::uint8_t> percent_to_dmx_patched(const std::map<int, double>& values,
                                                const PatchTable& patch,
                                                std::uint16_t universe,
                                                const AttributeLevels& attributes) {
  std::vector<std::uint8_t> frame(512, 0);
  auto write = [&frame](std::size_t idx, double percent) {
    if (idx >= frame.size())
      return;
    frame[idx] = static_cast<std::uint8_t>(
        std::lround(std::clamp(percent, 0.0, 100.0) * 255.0 / 100.0));
  };

  for (const auto& [fixture, percent] : values) {
    const PatchEntry* e = patch.find(fixture);
    // Unpatched fixtures are skipped. Placing them at a guessed address would
    // silently drive real hardware someone did not aim at.
    if (e == nullptr || e->universe != universe)
      continue;
    const std::size_t base = static_cast<std::size_t>(e->address) - 1;
    // A typed fixture keeps its dimmer at that type's "dim" channel. A type with
    // no dim attribute (RGB, RGBW) has no dimmer channel at all: there the level is
    // a master that scales the colour channels instead. Writing it to offset 0
    // would clobber red, so `Fixture 1 At 50` would recolour the fixture rather
    // than dim it.
    int dim_off = 0;
    const std::string ftype = patch.type_of(fixture);
    if (!ftype.empty()) {
      if (const FixtureProfile* profile = find_profile(ftype)) {
        const int d = profile->offset_of("dim");
        if (d < 0 && profile->slots.size() > 1) {
          continue; // handled as a master in the attribute loop below
        }
        dim_off = d < 0 ? 0 : d;
      }
    }
    write(base + static_cast<std::size_t>(dim_off), percent);
  }

  // Pan/tilt mirroring happens at the last possible moment, so the stored value stays
  // what the operator typed while the wire carries the mirrored one. Mirroring the
  // percent earlier would make a later save record the inverted number, and then
  // un-inverting would double the error instead of fixing it.
  //
  // A lambda because BOTH attribute paths below need it. It used to live only inside the
  // profile path, and a show-loaded fixture carries no type name (measured: type_of is
  // empty for every show fixture), so every fixture of an actual show took the
  // channel_of_attribute path and returned before reaching the mirror. `Invert Pan`
  // answered ok, stored the flag, and moved not one channel -- a no-op reporting success.
  auto mirrored = [&patch](int fixture, const std::string& attribute, double level) -> double {
    if ((attribute == "pan" && patch.pan_inverted(fixture)) ||
        (attribute == "tilt" && patch.tilt_inverted(fixture))) {
      return 100.0 - level;
    }
    return level;
  };

  // Attribute levels land on their own offsets. This is the part that was
  // missing: without it a 4-channel RGBW fixture could only ever light its first
  // channel, so every colour command produced the same single-channel result.
  for (const auto& [key, percent] : attributes) {
    const auto& [fixture, attribute] = key;
    const PatchEntry* e = patch.find(fixture);
    if (e == nullptr || e->universe != universe)
      continue;
    // The show's own channel -> attribute map wins over any built-in profile.
    //
    // This is the difference between a port that describes one rig and one that
    // describes the theatre in front of it: a show-loaded fixture carries no type
    // name (measured: type_of is empty for every show fixture), so before this the
    // attribute loop skipped them all and `At Gobo1 50` reached no channel at all.
    // Now the offset comes from the file's own attribute index.
    const int show_off = patch.channel_of_attribute(fixture, attribute);
    // The stored offset is only valid inside the fixture's own footprint. Writing it unchecked let a
    // stale attribute map (or a show whose attribute index exceeds the new footprint) drive a
    // NEIGHBOURING fixture's channel.
    if (show_off >= 0 && show_off < static_cast<int>(e->footprint)) {
      const std::size_t addr = static_cast<std::size_t>(e->address) - 1 +
                               static_cast<std::size_t>(show_off);
      write(addr, mirrored(fixture, attribute, percent));
      continue;
    }
    const std::string ftype = patch.type_of(fixture);
    if (ftype.empty())
      continue;
    const FixtureProfile* profile = find_profile(ftype);
    if (profile == nullptr)
      continue;
    const int off = profile->offset_of(attribute);
    // An attribute this fixture type does not have is ignored here; the console
    // refuses it at command time instead, so it never reaches this loop.
    if (off < 0 || off >= static_cast<int>(e->footprint))
      continue;
    double level = percent;
    // A colour-only fixture's dimmer is a master over its colour channels, which is
    // what the real console does. A dimmer of 0 therefore leaves the fixture dark
    // even though red is staged at 100.
    if (profile->offset_of("dim") < 0) {
      const auto v = values.find(fixture);
      const double master = v == values.end() ? 100.0 : v->second;
      level = percent * std::clamp(master, 0.0, 100.0) / 100.0;
    }
    // A 16-bit attribute occupies two channels: coarse then fine. Writing only the
    // coarse byte quantises the value to 256 steps, which is what makes a mover
    // jump instead of glide. The low byte carries the remainder.
    const int fine_off = profile->fine_offset_of(attribute);
    const std::size_t base = static_cast<std::size_t>(e->address) - 1;
    // Pan/tilt mirroring, same lambda as the show's own channel path above.
    level = mirrored(fixture, attribute, level);
    if (fine_off >= 0) {
      const double clamped = std::clamp(level, 0.0, 100.0);
      const long wide = std::lround(clamped * 65535.0 / 100.0);
      const std::size_t ci = base + static_cast<std::size_t>(off);
      const std::size_t fi = base + static_cast<std::size_t>(fine_off);
      if (ci < frame.size())
        frame[ci] = static_cast<std::uint8_t>((wide >> 8) & 0xFF);
      if (fi < frame.size())
        frame[fi] = static_cast<std::uint8_t>(wide & 0xFF);
      continue;
    }
    write(base + static_cast<std::size_t>(off), level);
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

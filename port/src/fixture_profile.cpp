#include "gma2port/fixture_profile.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>
#include <optional>

namespace gma2port {
namespace {

std::string upper(const std::string& s) {
  std::string out = s;
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return out;
}

// The implemented types. Each entry is paired with real channel output in
// percent_to_dmx_patched; a type listed without output would be a menu that lies.
std::vector<FixtureProfile> build_profiles() {
  std::vector<FixtureProfile> p;

  FixtureProfile dim;
  dim.name = "DIMMER";
  dim.slots = {{"dim", 0}};
  p.push_back(dim);

  FixtureProfile rgb;
  rgb.name = "RGB";
  rgb.virtual_dimmer = true;
  rgb.slots = {{"red", 0}, {"green", 1}, {"blue", 2}};
  p.push_back(rgb);

  FixtureProfile rgbw;
  rgbw.name = "RGBW";
  rgbw.virtual_dimmer = true;
  rgbw.slots = {{"red", 0}, {"green", 1}, {"blue", 2}, {"white", 3}};
  p.push_back(rgbw);

  // A 5-channel wash: dimmer first, then colour. Common ordering on real rigs.
  FixtureProfile wash;
  wash.name = "WASH";
  wash.slots = {{"dim", 0}, {"red", 1}, {"green", 2}, {"blue", 3}, {"white", 4}};
  p.push_back(wash);

  FixtureProfile mover;
  mover.name = "SPOT";
  // Pan and tilt are 16-bit: coarse then fine for each. An 8-bit mover steps in
  // roughly 1.4 degrees, so a slow sweep visibly jumps instead of gliding.
  mover.slots = {{"dim", 0},
                 {"pan", 1, true},   // coarse at 1, fine at 2
                 {"tilt", 3, true},  // coarse at 3, fine at 4
                 {"red", 5},
                 {"green", 6},
                 {"blue", 7}};
  p.push_back(mover);

  return p;
}

std::vector<FixtureProfile>& registry() {
  static auto profiles = build_profiles();
  return profiles;
}

std::map<std::string, std::size_t>& profile_index() {
  static auto index = [] {
    std::map<std::string, std::size_t> result;
    const auto& profiles = registry();
    for (std::size_t i = 0; i < profiles.size(); ++i)
      result.emplace(upper(profiles[i].name), i);
    return result;
  }();
  return index;
}

bool safe_text(const std::string& text) {
  return std::none_of(text.begin(), text.end(), [](unsigned char ch) {
    return ch < 32 || ch == 127;
  });
}

int effective_fine(const AttributeSlot& slot) {
  return slot.is_16bit ? (slot.fine_offset >= 0 ? slot.fine_offset :
                        static_cast<int>(slot.offset) + 1) : -1;
}

bool same_layout(const FixtureProfile& a, const FixtureProfile& b) {
  if (a.imported != b.imported || a.virtual_dimmer != b.virtual_dimmer ||
      a.virtual_dimmer_default != b.virtual_dimmer_default ||
      a.virtual_dimmer_semantics != b.virtual_dimmer_semantics ||
      a.slots.size() != b.slots.size())
    return false;
  for (const auto& slot : a.slots) {
    const auto other = std::find_if(b.slots.begin(), b.slots.end(), [&](const auto& s) {
      // Authored cue/attribute keys use the exact raw name. A same-ID
      // profile with different canonical spelling would otherwise pass
      // staged load validation and silently lose output after registration.
      return s.name == slot.name;
    });
    if (other == b.slots.end() || slot.offset != other->offset ||
        effective_fine(slot) != effective_fine(*other) || slot.ultra_offset != other->ultra_offset || slot.default_dmx != other->default_dmx ||
        slot.semantics != other->semantics)
      return false;
  }
  return true;
}

std::string invalid_profile(const FixtureProfile& p) {
  if (!p.imported)
    return "only explicitly imported profiles may be registered";
  if (!p.virtual_dimmer && (p.virtual_dimmer_default || p.virtual_dimmer_semantics != FixtureChannelSemantics{}))
    return "virtual dimmer metadata without declaration";
  if (p.virtual_dimmer) {
    if (p.virtual_dimmer_default && *p.virtual_dimmer_default > 255)
      return "virtual dimmer default exceeds 8-bit logical range";
    if (const auto reason = validate_fixture_channel_semantics(p.virtual_dimmer_semantics,255); !reason.empty())
      return reason;
    if (p.virtual_dimmer_semantics.functions.size() > 1)
      return "ambiguous virtual dimmer functions";
    for (const auto& fn : p.virtual_dimmer_semantics.functions)
      if ((fn.has_dmx && (fn.min_dmx_24 != 0 || fn.max_dmx_24 != 16777215)) ||
          (fn.has_natural && (fn.natural_from != 0 || fn.natural_to != 100)) ||
          (!fn.attribute.empty() && upper(fn.attribute) != "DIM") ||
          (!fn.subattribute.empty() && upper(fn.subattribute) != "DIM"))
        return "unsupported virtual dimmer function";
  }
  if (p.name.empty() || !safe_text(p.name) || !safe_text(p.manufacturer) ||
      !safe_text(p.display_name) || !safe_text(p.mode) || !safe_text(p.source))
    return "invalid profile name or metadata";
  if (p.slots.empty())
    return "no explicit channel slots";
  std::set<int> offsets;
  std::set<std::string> attributes;
  bool dimmer = false;
  for (const auto& slot : p.slots) {
    if (auto reason = validate_fixture_channel_semantics(slot.semantics, slot.native_max()); !reason.empty())
      return reason;
    const auto attr = upper(slot.name);
    if (attr.empty() || !safe_text(attr) ||
        std::any_of(attr.begin(), attr.end(), [](unsigned char c) { return std::isspace(c) != 0; }) ||
        !attributes.insert(attr).second)
      return "duplicate or invalid attribute name";
    // A profile may add attribute names, not redefine existing command/value
    // tokens. Also reject numeric/relative/percent-looking attribute tokens.
    std::string possible_value = attr;
    if (!possible_value.empty() && possible_value.back() == '%')
      possible_value.pop_back();
    char* end = nullptr;
    if (!possible_value.empty()) static_cast<void>(std::strtod(possible_value.c_str(), &end));
    if (attr == "FULL" || attr == "ZERO" || attr == "THRU" || attr == "PLEASE" ||
        (end && end != possible_value.c_str() && *end == '\0'))
      return "reserved command/value token cannot be an imported attribute: " + slot.name;
    if (attr == "DIM" || attr == "DIMMER") {
      if (dimmer) return "ambiguous intensity attributes";
      dimmer = true;
    }
    if (slot.default_dmx && *slot.default_dmx > (slot.native_max()))
      return "default DMX value exceeds declared slot resolution";
    const auto coarse = static_cast<int>(slot.offset);
    if (coarse >= 512 || !offsets.insert(coarse).second)
      return "coarse offset exceeds universe or overlaps";
    if (slot.fine_offset < -1 || (!slot.is_16bit && slot.fine_offset != -1))
      return "invalid fine offset or fine offset without 16-bit attribute";
    const auto fine = effective_fine(slot);
    if (slot.is_16bit && (fine < 0 || fine >= 512 || !offsets.insert(fine).second))
      return "fine offset exceeds universe or overlaps";
    if (slot.ultra_offset < -1 || (slot.ultra_offset >= 0 &&
        (!slot.is_16bit || slot.fine_offset < 0 || slot.ultra_offset >= 512 ||
         !offsets.insert(slot.ultra_offset).second)))
      return "ultra offset requires explicit fine and cannot exceed universe or overlap";
  }
  // A nonzero additive emitter default would otherwise light the fixture
  // merely by patching it, with no logical or physical dimmer for blackout.
  // Never invent a virtual DIM to rescue this ambiguous physical definition.
  if (!dimmer && !p.virtual_dimmer)
    for (const auto& slot : p.slots)
      if (slot.default_dmx && *slot.default_dmx != 0 &&
          upper(slot.name).starts_with("COLORRGB"))
        return "nonzero ColorRGB default requires a physical or explicit virtual DIM";
  if (p.virtual_dimmer) {
    if (dimmer || !attributes.count("COLORRGB1") || !attributes.count("COLORRGB2") ||
        !attributes.count("COLORRGB3"))
      return "virtual DIM requires explicit physical RGB1/2/3 and no physical DIM";
    for (const auto& slot : p.slots) {
      const auto attr = upper(slot.name);
      if (attr != "COLORRGB1" && attr != "COLORRGB2" && attr != "COLORRGB3" &&
          attr != "COLORRGB4" && attr != "COLORRGB5")
        return "unsupported non-additive or ambiguous channel with virtual DIM";
      if (slot.semantics.functions.size() > 1)
        return "ambiguous color functions with virtual DIM";
      for (const auto& fn : slot.semantics.functions)
        if ((fn.has_dmx && (fn.min_dmx_24 != 0 || fn.max_dmx_24 != 16777215)) ||
            (fn.has_natural && (fn.natural_from != 0 || fn.natural_to != 100)) ||
            (!fn.attribute.empty() && upper(fn.attribute) != attr) ||
            (!fn.subattribute.empty() && upper(fn.subattribute) != attr))
          return "unsupported color function with virtual DIM";
    }
  }
  return {};
}
} // namespace

std::string FixtureProfile::canonical_attribute(const std::string& attribute) const {
  auto want = upper(attribute);
  if (imported && virtual_dimmer && (want == "DIM" || want == "DIMMER")) return "dim";
  const auto exact = [&](const std::string& name) -> std::string {
    for (const auto& slot : slots)
      if (upper(slot.name) == name)
        return slot.name;
    return {};
  };
  if (const auto match = exact(want); !match.empty())
    return match;
  if (want == "DIM") return exact("DIMMER");
  if (want == "DIMMER") return exact("DIM");
  if (imported) {
    // Official grandMA2 default ColorRGB mapping (release notes 2.8).
    // Only alias an actually declared channel; never synthesize one.
    if (want == "RED") return exact("COLORRGB1");
    if (want == "GREEN") return exact("COLORRGB2");
    if (want == "BLUE") return exact("COLORRGB3");
    if (want == "AMBER") return exact("COLORRGB4");
    if (want == "WHITE") return exact("COLORRGB5");
  } else if (want == "COLOR" || want == "COLOUR" || want == "COL") {
    return exact("RED");
  }
  return {};
}

std::optional<double> FixtureProfile::default_percent(const std::string& attribute) const {
  if (!imported) return std::nullopt;
  const auto canonical = canonical_attribute(attribute);
  if (virtual_dimmer && canonical == "dim")
    return static_cast<double>(virtual_dimmer_default.value_or(0u)) * 100.0 / 255.0;
  for (const auto& slot : slots)
    if (slot.name == canonical && slot.default_dmx) {
      const auto max = slot.native_max();
      if (*slot.default_dmx > max) return std::nullopt;
      return static_cast<double>(*slot.default_dmx) * 100.0 / static_cast<double>(max);
    }
  return std::nullopt;
}

bool FixtureProfile::has(const std::string& attribute) const {
  return (imported && virtual_dimmer && canonical_attribute(attribute) == "dim") || offset_of(attribute) >= 0;
}

int FixtureProfile::offset_of(const std::string& attribute) const {
  const auto canonical = canonical_attribute(attribute);
  if (canonical.empty()) return -1;
  for (const auto& slot : slots)
    if (slot.name == canonical)
      return static_cast<int>(slot.offset);
  return -1;
}

int FixtureProfile::fine_offset_of(const std::string& attribute) const {
  const auto canonical = canonical_attribute(attribute);
  if (canonical.empty()) return -1;
  for (const auto& slot : slots)
    if (slot.name == canonical)
      return effective_fine(slot);
  return -1;
}

int FixtureProfile::ultra_offset_of(const std::string& attribute) const {
  const auto canonical = canonical_attribute(attribute);
  if (canonical.empty()) return -1;
  for (const auto& slot : slots)
    if (slot.name == canonical) return slot.ultra_offset;
  return -1;
}

const FixtureProfile* find_profile(const std::string& name) {
  const auto& index = profile_index();
  const auto it = index.find(upper(name));
  return it == index.end() ? nullptr : &registry()[it->second];
}

const std::vector<FixtureProfile>& all_profiles() { return registry(); }

ProfileRegistration validate_fixture_profiles(const std::vector<FixtureProfile>& profiles) {
  std::map<std::string, const FixtureProfile*> staged;
  for (const auto& p : profiles) {
    if (auto error = invalid_profile(p); !error.empty())
      return {false, 0, "Fixture profile '" + p.name + "': " + error};
    if (const auto* existing = find_profile(p.name)) {
      if (!same_layout(*existing, p))
        return {false, 0, "Conflicting fixture profile ID: " + p.name};
      continue;
    }
    auto [it, inserted] = staged.emplace(upper(p.name), &p);
    if (!inserted && !same_layout(*it->second, p))
      return {false, 0, "Conflicting fixture profile ID: " + p.name};
  }
  const auto added = staged.size();
  return {true, added, "Validated " + std::to_string(added) + " new fixture profile(s)"};
}

ProfileRegistration register_fixture_profiles(const std::vector<FixtureProfile>& profiles) {
  const auto verdict = validate_fixture_profiles(profiles);
  if (!verdict.ok)
    return verdict;
  // Copy before append: callers may pass a vector derived from the registry.
  std::vector<FixtureProfile> additions;
  std::set<std::string> seen;
  for (const auto& p : profiles)
    if (!find_profile(p.name) && seen.insert(upper(p.name)).second)
      additions.push_back(p);
  auto& r = registry();
  auto& index = profile_index();
  for (const auto& p : additions) {
    index.emplace(upper(p.name), r.size());
    r.push_back(p);
  }
  return {true, additions.size(), "Registered " + std::to_string(additions.size()) + " fixture profile(s)"};
}

const FixtureProfile& dimmer_profile() {
  static const FixtureProfile dim = [] {
    FixtureProfile d;
    d.name = "DIMMER";
    d.slots = {{"dim", 0}};
    return d;
  }();
  return dim;
}

} // namespace gma2port

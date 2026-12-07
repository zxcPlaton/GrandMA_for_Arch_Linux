#include "gma2port/fixture_profile.hpp"

#include <algorithm>
#include <cctype>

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
  rgb.slots = {{"red", 0}, {"green", 1}, {"blue", 2}};
  p.push_back(rgb);

  FixtureProfile rgbw;
  rgbw.name = "RGBW";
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

} // namespace

bool FixtureProfile::has(const std::string& attribute) const {
  return offset_of(attribute) >= 0;
}

int FixtureProfile::offset_of(const std::string& attribute) const {
  const std::string want = upper(attribute);
  for (const auto& slot : slots) {
    if (upper(slot.name) == want)
      return static_cast<int>(slot.offset);
  }
  // "colour"/"color"/"col" are all the same control to a user. Aliasing them here
  // keeps the parser from needing a table of every spelling.
  if (want == "COLOR" || want == "COLOUR" || want == "COL")
    return offset_of("red");
  return -1;
}

int FixtureProfile::fine_offset_of(const std::string& attribute) const {
  const std::string want = upper(attribute);
  for (const auto& slot : slots) {
    if (upper(slot.name) == want)
      return slot.is_16bit ? static_cast<int>(slot.offset) + 1 : -1;
  }
  return -1;
}

const FixtureProfile* find_profile(const std::string& name) {
  static const std::vector<FixtureProfile> profiles = build_profiles();
  const std::string want = upper(name);
  for (const auto& p : profiles) {
    if (p.name == want)
      return &p;
  }
  return nullptr;
}

const std::vector<FixtureProfile>& all_profiles() {
  static const std::vector<FixtureProfile> profiles = build_profiles();
  return profiles;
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

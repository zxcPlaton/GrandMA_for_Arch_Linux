#pragma once
#include "gma2port/programmer.hpp"
#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <tuple>

namespace gma2port {

// Calculator's identity is the declared function context and set name, not a
// guessed numbered gobo or a profile-specific function index. Indices remain
// available in each fixture's range for diagnostics. Names are exact.
struct NamedAttributeKey {
    std::string attribute, subattribute, function_name, feature, preset, set_name;
    auto operator<=>(const NamedAttributeKey&) const = default;
};
struct NamedAttributeRange {
    int fixture = 0, function_index = -1, set_index = -1;
    std::string profile, attribute;
    std::uint32_t from_dmx = 0, to_dmx = 0, native_max = 0;
    std::optional<std::uint32_t> chosen_raw;
    std::string reason;
    bool operator==(const NamedAttributeRange&) const = default;
};
struct NamedAttributeChoice {
    NamedAttributeKey key;
    std::vector<NamedAttributeRange> ranges;
    bool applicable = false;
    bool operator==(const NamedAttributeChoice&) const = default;
};
struct NamedAttributeCalculator {
    std::string attribute;
    std::vector<int> fixtures;
    std::vector<NamedAttributeChoice> choices;
    std::string diagnostic;
};

namespace calculator_detail {
inline bool overlaps(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
    return a <= d && c <= b;
}
inline std::string choice_reason(const FixtureChannelSemantics& semantics,
        const FixtureChannelFunction& function, const FixtureChannelSet& cs, unsigned shift) {
    if (cs.name.empty()) return "Unnamed set";
    // MA2 ChannelFunction bounds are 24-bit; ChannelSet bounds are native.
    // Compare high bytes at native resolution, never percent or 8-bit aliases.
    const auto lo = function.min_dmx_24 >> shift, hi = function.max_dmx_24 >> shift;
    if (function.has_dmx && (cs.from_dmx < lo || cs.to_dmx > hi))
        return "Set falls outside its declared function";
    for (const auto& f : semantics.functions) {
        if (&f != &function &&
            (!function.has_dmx || !f.has_dmx ||
             overlaps(cs.from_dmx, cs.to_dmx, f.min_dmx_24 >> shift, f.max_dmx_24 >> shift)))
            return "Ambiguous function range";
        for (const auto& other : f.sets) {
            if (&other != &cs && overlaps(cs.from_dmx, cs.to_dmx, other.from_dmx, other.to_dmx))
                return "Overlapping named or unnamed set";
        }
    }
    return {};
}
} // namespace calculator_detail

// Read-only enumeration: every row is backed by imported metadata. A row is
// enabled only when the exact semantic name has one safe match for EVERY
// selected fixture. Mixed profiles may use different physical offsets,
// resolutions, and raw values. Missing selections do not get partial edits.
inline NamedAttributeCalculator named_attribute_calculator(
        const PatchTable& patch, const Programmer& programmer, const std::string& attribute) {
    NamedAttributeCalculator model;
    model.attribute = attribute;
    model.fixtures = programmer.selection();
    if (programmer.selection_kind() != ObjectKind::Fixture || model.fixtures.empty()) {
        model.diagnostic = "Select fixtures first";
        return model;
    }
    if (model.fixtures.size() > 1024) {
        model.diagnostic = "Named calculator selection exceeds 1024 fixtures";
        return model;
    }
    std::map<NamedAttributeKey, std::vector<NamedAttributeRange>> rows;
    constexpr std::size_t kMaxSetsPerFixture = 2048, kMaxComparisons = 2000000;
    std::size_t budget = kMaxComparisons;
    for (const int fixture : model.fixtures) {
        if (!imported_mapping_valid(patch,fixture)) continue;
        const auto* profile = find_profile(patch.type_of(fixture));
        if (!profile) continue;
        const auto canonical = profile->canonical_attribute(attribute);
        if (canonical.empty()) continue;
        const auto slot = std::find_if(profile->slots.begin(),profile->slots.end(),
                    [&](const AttributeSlot& s){ return s.name == canonical; });
        if (slot == profile->slots.end()) continue; // virtual logical dim has no physical raw value
        const auto& semantics = slot->semantics;
        std::size_t set_count = 0;
        for (const auto& f : semantics.functions) set_count += f.sets.size();
        const auto cost = set_count * (set_count + semantics.functions.size());
        if (set_count > kMaxSetsPerFixture || cost > budget) {
            model.diagnostic = "Named calculator metadata exceeds safe enumeration limit";
            return model; // no partial list
        }
        budget -= cost;
        const auto native_max = slot->native_max();
        const unsigned shift = native_max == 255 ? 16u : native_max == 65535 ? 8u : 0u;
        for (const auto& f : semantics.functions) for (const auto& cs : f.sets) {
            if (cs.name.empty()) continue;
            NamedAttributeKey key{f.attribute, f.subattribute, f.name, f.feature, f.preset, cs.name};
            NamedAttributeRange range{fixture, f.index, cs.index, profile->name, slot->name,
                cs.from_dmx, cs.to_dmx, native_max, std::nullopt, {}};
            range.reason = calculator_detail::choice_reason(semantics, f, cs, shift);
            // Imported virtual DIM scales color; inverted axes reflect raw
            // positions. Do not promise exact named DMX ranges in those cases.
            if (profile->virtual_dimmer ||
                (profile->canonical_attribute("pan") == slot->name && patch.pan_inverted(fixture)) ||
                (profile->canonical_attribute("tilt") == slot->name && patch.tilt_inverted(fixture)))
                range.reason = "Named physical range is affected by a fixture transform";
            if (range.reason.empty()) {
                // Port policy: choose the floor midpoint inside the declared set,
                // or its single exact value. MA's choice within a range is not
                // claimed; the range and chosen raw value are exposed to the UI.
                range.chosen_raw = cs.from_dmx + (cs.to_dmx - cs.from_dmx) / 2;
            }
            rows[std::move(key)].push_back(std::move(range));
        }
    }
    for (auto& [key, ranges] : rows) {
        std::set<int> applicable;
        bool ok = true;
        for (const auto& range : ranges)
            if (!range.chosen_raw || !applicable.insert(range.fixture).second) ok = false;
        model.choices.push_back({key,std::move(ranges),ok && applicable.size() == model.fixtures.size()});
    }
    if (model.choices.empty()) model.diagnostic = "No declared named sets on selected fixtures";
    return model;
}

// The model can be displayed while the rig/selection changes. Re-open against
// the actual state before applying, compare exact ranges, and never trust a
// stale UI row. Use normal Programmer::apply so direct edits have the same
// activation and preset-source behavior as typed At commands. Scratch copy
// provides a transaction even if a future Programmer::apply rejects a member.
inline Programmer::Result apply_named_attribute_choice(
        Programmer& programmer, const PatchTable& patch,
        const NamedAttributeCalculator& snapshot, std::size_t row) {
    if (row >= snapshot.choices.size()) return {false,"Named set does not exist"};
    if (!snapshot.choices[row].applicable) return {false,"Named set is not applicable to all selected fixtures"};
    const auto actual = named_attribute_calculator(patch,programmer,snapshot.attribute);
    if (actual.fixtures != snapshot.fixtures)
        return {false,"Fixture selection changed; reopen calculator"};
    const auto& requested = snapshot.choices[row];
    const auto live = std::find(actual.choices.begin(),actual.choices.end(),requested);
    if (live == actual.choices.end() || !live->applicable)
        return {false,"Named set mapping changed; reopen calculator"};
    auto candidate = programmer;
    for (const auto& range : live->ranges) {
        if (!range.chosen_raw || range.native_max == 0) return {false,"Invalid named range"};
        Command c;
        c.kind = CommandKind::SetAt;
        c.target.kind = ObjectKind::Fixture;
        c.target.ranges.push_back({range.fixture,range.fixture});
        c.attribute = is_dimmer_attribute(range.attribute) ? "dim" : range.attribute;
        c.at = {AtMode::Absolute, static_cast<double>(*range.chosen_raw) * 100.0 /
                                        static_cast<double>(range.native_max)};
        if (auto result = candidate.apply(c,&patch); !result.ok) return result;
    }
    Command select;
    select.kind = CommandKind::Select;
    select.target.kind = ObjectKind::Fixture;
    for (const int fixture : actual.fixtures) select.target.ranges.push_back({fixture,fixture});
    if (auto result = candidate.apply(select,&patch); !result.ok) return result;
    programmer = std::move(candidate);
    return {true,"Set " + requested.key.set_name + " on " +
                  std::to_string(actual.fixtures.size()) + " fixture(s)"};
}
} // namespace gma2port

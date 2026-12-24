#pragma once
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace gma2port {

// Independently represented, declared MA2 channel-function metadata. A
// function is not a separate physical DMX channel. Keep raw 24-bit function
// bounds distinct from each channel set's native-resolution DMX values.
struct FixtureChannelSet {
    int index = -1;
    std::string name;
    std::uint32_t from_dmx = 0, to_dmx = 0;
    bool operator==(const FixtureChannelSet&) const = default;
};

struct FixtureChannelFunction {
    int index = -1;
    std::string subattribute, attribute, name, feature, preset;
    std::uint32_t min_dmx_24 = 0, max_dmx_24 = 0;
    bool has_dmx = false;
    bool has_natural = false, has_physical = false;
    double natural_from = 0, natural_to = 0;
    double physical_from = 0, physical_to = 0;
    std::vector<FixtureChannelSet> sets;
    bool operator==(const FixtureChannelFunction&) const = default;
};

struct FixtureChannelSemantics {
    std::string feature, preset;
    std::vector<FixtureChannelFunction> functions;
    bool operator==(const FixtureChannelSemantics&) const = default;
};

inline constexpr int kMaxFixtureChannelFunctions = 128;
inline constexpr int kMaxFixtureChannelSets = 256;

inline bool fixture_semantic_text_ok(const std::string& value) {
    if (value.size() > 256) return false;
    for (unsigned char c : value) if (c < 32 || c == 127) return false;
    return true;
}

// Refuse malformed metadata; ranges may overlap (mode-dependent functions),
// so do not claim that every metadata description is a uniquely actionable
// Natural readout. Unknown physical/DMX mapping transforms must not be inferred.
inline std::string validate_fixture_channel_semantics(const FixtureChannelSemantics& s,
                                                       std::uint32_t raw_max) {
    if (!fixture_semantic_text_ok(s.feature) || !fixture_semantic_text_ok(s.preset))
        return "invalid channel feature or preset metadata";
    if (s.functions.size() > kMaxFixtureChannelFunctions)
        return "too many channel functions";
    std::set<int> function_ids;
    for (const auto& f : s.functions) {
        if (f.index < 0 || f.index > 1000000 || !function_ids.insert(f.index).second)
            return "duplicate or invalid channel function index";
        if (f.min_dmx_24 > f.max_dmx_24 || f.max_dmx_24 > 16777215 ||
            (!f.has_dmx && (f.min_dmx_24 || f.max_dmx_24)))
            return "invalid 24-bit channel function range";
        for (const auto& name : {&f.subattribute, &f.attribute, &f.name, &f.feature, &f.preset})
            if (!fixture_semantic_text_ok(*name)) return "invalid channel function metadata";
        for (double v : {f.natural_from, f.natural_to, f.physical_from, f.physical_to})
            if (!std::isfinite(v) || std::abs(v) > 1e15) return "invalid channel function number";
        if ((!f.has_natural && (f.natural_from != 0 || f.natural_to != 0)) ||
            (!f.has_physical && (f.physical_from != 0 || f.physical_to != 0)))
            return "undeclared channel function range contains values";
        if (f.sets.size() > kMaxFixtureChannelSets) return "too many channel sets";
        std::set<int> set_ids;
        for (const auto& cs : f.sets) {
            if (cs.index < 0 || cs.index > 1000000 || !set_ids.insert(cs.index).second ||
                !fixture_semantic_text_ok(cs.name) || cs.from_dmx > cs.to_dmx || cs.to_dmx > raw_max)
                return "invalid or duplicate channel set";
        }
    }
    return {};
}

// Selected set label when the source provides one unambiguous exact match.
// A set can cover a range: no value-selection policy is guessed from its name.
// Several different sets or several overlapping functions means no label.
inline std::string fixture_channel_set_label(const FixtureChannelSemantics& s,
                                              std::uint32_t raw) {
    // For modes/multiple subattributes the active channel function requires
    // separate mode and native-to-24-bit range resolution. Never select one
    // set just because another function happens not to declare set labels.
    if (s.functions.size() != 1) return {};
    const FixtureChannelSet* selected = nullptr;
    for (const auto& f : s.functions) {
        for (const auto& cs : f.sets) {
            if (cs.from_dmx <= raw && raw <= cs.to_dmx && !cs.name.empty()) {
                if (selected) return {};
                selected = &cs;
            }
        }
    }
    return selected ? selected->name : std::string{};
}

} // namespace gma2port

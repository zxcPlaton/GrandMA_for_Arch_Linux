#pragma once
#include "gma2port/fixture_channel_semantics.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <algorithm>
#include <string>
#include <vector>

namespace gma2port {

// One controlled attribute of a fixture type and where it sits inside the
// fixture's footprint (0 = first channel of the patch address).
//
// This exists because a fixture is not one lamp: an RGBW wash patched at 4
// channels has four separate things a user sets, and writing the dimmer level
// into channel 1 while leaving 2..4 dark is not the same fixture behaviour.
struct AttributeSlot {
    std::string name; // as the user types it, e.g. "red"
    std::uint16_t offset = 0;
    // At least 16-bit: an explicit fine channel, or the legacy built-in
    // adjacent fine channel. When ultra is present the fine channel must
    // also be explicit; all three positions may be non-adjacent.
    bool is_16bit = false;
    int fine_offset = -1; // explicit zero-based fine address; -1 means adjacent when 16-bit
    // Raw width-specific DMX default, absent when the source says nothing.
    // 8/16/24-bit: packed raw value at the declared resolution.
    std::optional<std::uint32_t> default_dmx = std::nullopt;
    FixtureChannelSemantics semantics{};
    int ultra_offset = -1; // explicit zero-based third (least significant) byte, or absent
    [[nodiscard]] std::uint32_t native_max() const {
        return ultra_offset >= 0 ? 16777215u : is_16bit ? 65535u : 255u;
    }
    bool operator==(const AttributeSlot&) const = default;
};

// A fixture type: a name plus its ordered channel layout.
struct FixtureProfile {
    std::string name; // canonical upper-case name, e.g. "RGBW"
    std::vector<AttributeSlot> slots;
    std::string manufacturer, display_name, mode, source;
    bool imported = false;
    bool virtual_dimmer = false;
    // Explicit no-address DIM declaration on an imported additive RGB fixture.
    // No physical address exists: this logical 8-bit default is not a slot.
    std::optional<std::uint32_t> virtual_dimmer_default = std::nullopt;
    FixtureChannelSemantics virtual_dimmer_semantics{};
    bool operator==(const FixtureProfile&) const = default;

    // Exact declared attribute name (including documented default aliases
    // of imported ColorRGB slots), or empty if absent.
    [[nodiscard]] std::string canonical_attribute(const std::string& attribute) const;

    [[nodiscard]] std::optional<double> default_percent(const std::string& attribute) const;
    [[nodiscard]] bool has(const std::string& attribute) const;
    // Physical offset of `attribute`, or -1 when absent or virtual.
    [[nodiscard]] int offset_of(const std::string& attribute) const;
    // Minimum physical span, not number of attributes. Explicit gaps remain
    // reserved and an imported mode may reserve additional unknown channels.
    [[nodiscard]] std::uint16_t footprint() const {
        int end = 0;
        for (const auto& s : slots) {
            end = std::max(end, static_cast<int>(s.offset) + 1);
            if (s.is_16bit)
                end = std::max(end, std::min(s.fine_offset >= 0 ? s.fine_offset :
                                    static_cast<int>(s.offset) + 1, 65534) + 1);
            if (s.ultra_offset >= 0) end = std::max(end, std::min(s.ultra_offset, 65534) + 1);
        }
        return static_cast<std::uint16_t>(std::min(end, 65535));
    }
    // True when this type has a 16- or 24-bit attribute, so callers know to write fine.
    [[nodiscard]] bool has_16bit() const {
        for (const auto& s : slots)
            if (s.is_16bit)
                return true;
        return false;
    }
    // Offset of the fine channel for `attribute`, or -1.
    [[nodiscard]] int fine_offset_of(const std::string& attribute) const;
    [[nodiscard]] int ultra_offset_of(const std::string& attribute) const;
};

// Looks up a fixture type by name, case-insensitively. Returns nullptr for an
// unknown name so the caller can refuse instead of inventing a layout.
[[nodiscard]] const FixtureProfile* find_profile(const std::string& name);

// The types the port actually implements, in a stable order. Deliberately small:
// every entry here is backed by real channel output, not a menu stub.
[[nodiscard]] const std::vector<FixtureProfile>& all_profiles();

struct ProfileRegistration {
    bool ok = false;
    std::size_t added = 0;
    std::string message;
};
// Registry is modified only on the application thread at startup/show load.
// Validation is all-or-nothing; exact layout duplicates are idempotent.
[[nodiscard]] ProfileRegistration validate_fixture_profiles(const std::vector<FixtureProfile>& profiles);
[[nodiscard]] ProfileRegistration register_fixture_profiles(const std::vector<FixtureProfile>& profiles);

// The single-channel default used when a patch names no type.
[[nodiscard]] const FixtureProfile& dimmer_profile();

} // namespace gma2port

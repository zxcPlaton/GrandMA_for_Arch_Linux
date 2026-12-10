#pragma once
#include <cstdint>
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
    // True when the attribute is 16-bit and occupies this channel plus the next
    // one as its fine (LSB) part. A mover addressed through one 8-bit channel
    // snaps in 1.4-degree steps instead of gliding, which is the difference
    // between a usable moving head and a strobing one.
    bool is_16bit = false;
};

// A fixture type: a name plus its ordered channel layout.
struct FixtureProfile {
    std::string name; // canonical upper-case name, e.g. "RGBW"
    std::vector<AttributeSlot> slots;

    [[nodiscard]] bool has(const std::string& attribute) const;
    // Offset of `attribute`, or -1 when this fixture type does not have it.
    [[nodiscard]] int offset_of(const std::string& attribute) const;
    // Total channels occupied, counting the fine channel of every 16-bit slot.
    // slots.size() alone would under-count a mover by two and let the next patch
    // land inside its tilt-fine channel.
    [[nodiscard]] std::uint16_t footprint() const {
        std::uint16_t n = 0;
        for (const auto& s : slots)
            n = static_cast<std::uint16_t>(n + 1 + (s.is_16bit ? 1 : 0));
        return n;
    }
    // True when this type has a 16-bit attribute, so callers know to write fine.
    [[nodiscard]] bool has_16bit() const {
        for (const auto& s : slots)
            if (s.is_16bit)
                return true;
        return false;
    }
    // Offset of the fine channel for `attribute`, or -1.
    [[nodiscard]] int fine_offset_of(const std::string& attribute) const;
};

// Looks up a fixture type by name, case-insensitively. Returns nullptr for an
// unknown name so the caller can refuse instead of inventing a layout.
[[nodiscard]] const FixtureProfile* find_profile(const std::string& name);

// The types the port actually implements, in a stable order. Deliberately small:
// every entry here is backed by real channel output, not a menu stub.
[[nodiscard]] const std::vector<FixtureProfile>& all_profiles();

// The single-channel default used when a patch names no type.
[[nodiscard]] const FixtureProfile& dimmer_profile();

} // namespace gma2port

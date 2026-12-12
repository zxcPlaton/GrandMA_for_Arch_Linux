#pragma once
// Readout: how a sheet PRINTS a value (§A2/A3/A5 Display tab).
//
// Source: the official manual page key_of_sheet_options_display.html (fetched, HTTP 200), which
// documents exactly seven values, in this order:
//
//   Natural   - the value defined in the profile's "From"/"To" columns, always one decimal
//   Percent   - percent, no decimals, 0..100
//   Decimal   - 8-bit DMX value, 0..255
//   Hex       - 8-bit hexadecimal, 00..FF
//   Physical  - the profile's "From Phys"/"To Phys" range, one decimal
//   Decimal16 - 16-bit decimal, 0..65535
//   Hex16     - 16-bit hexadecimal, 0000..FFFF
//
// The same page says: "Changing the readout for a sheet and then tapping in the sheet will also
// change the readout on your Encoder Bar." So this is ONE model used by both, not a sheet-only
// decoration.
//
// HONEST SCOPE. This port stores an 8-bit DMX level and resolves no fixture profile ranges, so:
//   - Percent, Decimal and Hex are exact (they need only the level);
//   - Decimal16 and Hex16 are exact too, because 8-bit to 16-bit is a multiplication the desk also
//     performs (value * 257), and it is stated as such rather than pretended to be a native 16-bit
//     value;
//   - Natural and Physical need per-attribute From/To (and From Phys/To Phys) from the fixture
//     profile. This port does NOT decode those, so it REFUSES those two by name and falls back to
//     Percent, saying so -- inventing a range would put a fabricated number in a sheet.
#include <cstddef>
#include <string>

namespace gma2port {

enum class Readout {
    Natural,
    Percent,
    Decimal,
    Hex,
    Physical,
    Decimal16,
    Hex16,
};

constexpr std::size_t kReadoutCount = 7;

const char* readout_name(Readout r);
Readout readout_at(std::size_t i);

// True when this port can print this readout exactly. Natural and Physical are false: they need
// fixture-profile ranges this port does not decode.
[[nodiscard]] bool readout_supported(Readout r);

// The readout actually used: the requested one when supported, otherwise Percent. Returned so a
// caller can say WHICH it used instead of silently printing something else.
[[nodiscard]] Readout readout_effective(Readout requested);

// Format an 8-bit level (0..255) in the requested readout.
//
// Returns the text plus, via `fallback_from`, the readout that was substituted when the requested
// one is not supported (nullptr when nothing was substituted). The text is ALWAYS in the effective
// readout, so a caller cannot print a number in one format and label it another.
[[nodiscard]] std::string readout_text(Readout requested, int level_8bit,
                                       const Readout** fallback_from = nullptr);

} // namespace gma2port

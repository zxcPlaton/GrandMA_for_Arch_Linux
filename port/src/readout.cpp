#include "gma2port/readout.hpp"

#include <array>
#include <cstdio>

namespace gma2port {
namespace {

constexpr std::array<const char*, kReadoutCount> kNames = {
    "Natural", "Percent", "Decimal", "Hex", "Physical", "Decimal16", "Hex16",
};

} // namespace

const char* readout_name(Readout r) {
  const auto i = static_cast<std::size_t>(r);
  return i < kNames.size() ? kNames[i] : "";
}

Readout readout_at(std::size_t i) {
  return i < kReadoutCount ? static_cast<Readout>(i) : Readout::Percent;
}

bool readout_supported(Readout r) {
  // Natural and Physical need the fixture profile's From/To and From Phys/To Phys columns. This
  // port stores an 8-bit level and decodes no profile ranges, so those two cannot be printed
  // truthfully. Saying so is the point: a fabricated zoom degree would be acted on.
  switch (r) {
  case Readout::Natural:
  case Readout::Physical:
    return false;
  case Readout::Percent:
  case Readout::Decimal:
  case Readout::Hex:
  case Readout::Decimal16:
  case Readout::Hex16:
    return true;
  }
  return false;
}

Readout readout_effective(Readout requested) {
  return readout_supported(requested) ? requested : Readout::Percent;
}

std::string readout_text(Readout requested, int level_8bit, const Readout** fallback_from) {
  const Readout used = readout_effective(requested);
  if (fallback_from != nullptr) {
    // Point at the SUBSTITUTED readout, not at the local parameter: returning &requested was
    // both the wrong answer (it named what was asked for, not what was used) and a dangling
    // pointer the moment this function returned. Static storage keeps the pointer valid.
    static constexpr Readout kSupported[] = {
        Readout::Percent, Readout::Decimal, Readout::Hex, Readout::Decimal16, Readout::Hex16,
    };
    *fallback_from = nullptr;
    if (used != requested)
      for (const Readout& r : kSupported)
        if (r == used) {
          *fallback_from = &r;
          break;
        }
  }

  // Clamp once, so every format below agrees about the value being printed. A caller passing 300
  // gets 255 in Decimal and 100% in Percent rather than two different lies.
  int v = level_8bit;
  if (v < 0)
    v = 0;
  if (v > 255)
    v = 255;

  char buf[32];
  switch (used) {
  case Readout::Percent:
    // 0..100, no decimals -- the manual is explicit that Percent has no decimal places.
    std::snprintf(buf, sizeof buf, "%d%%", (v * 100 + 127) / 255);
    return buf;
  case Readout::Decimal:
    std::snprintf(buf, sizeof buf, "%d", v);
    return buf;
  case Readout::Hex:
    std::snprintf(buf, sizeof buf, "%02X", v);
    return buf;
  case Readout::Decimal16:
    // 8-bit to 16-bit is value * 257, which is how an 8-bit level scales to the full 16-bit range
    // (0 -> 0, 255 -> 65535). Stated in the header as a scaling, not as a native 16-bit value.
    std::snprintf(buf, sizeof buf, "%d", v * 257);
    return buf;
  case Readout::Hex16:
    std::snprintf(buf, sizeof buf, "%04X", v * 257);
    return buf;
  case Readout::Natural:
  case Readout::Physical:
    // Unreachable through readout_effective(); kept so the switch is total. If it were ever
    // reached, printing the Percent form is the one answer that is not invented.
    std::snprintf(buf, sizeof buf, "%d%%", (v * 100 + 127) / 255);
    return buf;
  }
  return std::to_string(v);
}

} // namespace gma2port

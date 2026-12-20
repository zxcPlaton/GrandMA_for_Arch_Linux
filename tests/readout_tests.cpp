// Readout (§A2/A3/A5 Display tab): how a sheet PRINTS a level.
//
// Source: official manual page key_of_sheet_options_display.html, fetched from help2.malighting.com
// (HTTP 200). It documents exactly seven values in this order:
//   Natural, Percent, Decimal, Hex, Physical, Decimal16, Hex16
// and states that changing it also changes the Encoder Bar -- so it is ONE model, not a sheet tick.
//
// Two of the seven (Natural, Physical) need the fixture profile's From/To and From Phys/To Phys
// columns. This port decodes no profile ranges, so those two are REFUSED by name and Percent is
// substituted. The test asserts both halves: the exact formats, and the honest refusal.
#include "gma2port/readout.hpp"

#include <cassert>
#include <cstdio>
#include <set>
#include <string>

using namespace gma2port;

int main() {
    // --- the seven documented values exist, in the documentation's order --------------------
    {
        static const char* const want[] = {"Natural", "Percent",  "Decimal", "Hex",
                                           "Physical", "Decimal16", "Hex16"};
        assert(kReadoutCount == 7);
        for (std::size_t i = 0; i < kReadoutCount; ++i) {
            assert(std::string(readout_name(readout_at(i))) == want[i]);
            assert(readout_at(i) == static_cast<Readout>(i));
        }
        // A distinct name each: two values printing the same name would make a chooser ambiguous.
        std::set<std::string> names;
        for (std::size_t i = 0; i < kReadoutCount; ++i)
            assert(names.insert(readout_name(readout_at(i))).second);
        std::printf("ok: %zu documented readout values, all distinctly named\n", kReadoutCount);
    }

    // --- which values this port can print exactly -------------------------------------------
    {
        assert(readout_supported(Readout::Percent));
        assert(readout_supported(Readout::Decimal));
        assert(readout_supported(Readout::Hex));
        assert(readout_supported(Readout::Decimal16));
        assert(readout_supported(Readout::Hex16));
        // These two need profile ranges that are not decoded, so they must NOT claim support.
        assert(!readout_supported(Readout::Natural));
        assert(!readout_supported(Readout::Physical));
        assert(readout_effective(Readout::Natural) == Readout::Percent);
        assert(readout_effective(Readout::Physical) == Readout::Percent);
        assert(readout_effective(Readout::Hex) == Readout::Hex);
        std::printf("ok: 5 readouts exact, Natural/Physical refused rather than invented\n");
    }

    // --- the actual formats, at the boundaries ----------------------------------------------
    {
        // Percent: 0..100, NO decimals (the manual is explicit about that).
        assert(readout_text(Readout::Percent, 0) == "0%");
        assert(readout_text(Readout::Percent, 255) == "100%");
        // 8-bit -> percent is a rounding, not a truncation: 128 is 50%, not 50.19 truncated oddly.
        assert(readout_text(Readout::Percent, 128) == "50%");
        // Decimal: the raw 8-bit value.
        assert(readout_text(Readout::Decimal, 128) == "128");
        assert(readout_text(Readout::Decimal, 255) == "255");
        // Hex: 8-bit, two digits, upper case (the manual says range 00..FF).
        assert(readout_text(Readout::Hex, 0) == "00");
        assert(readout_text(Readout::Hex, 255) == "FF");
        assert(readout_text(Readout::Hex, 26) == "1A");
        // Decimal16: 8-bit scaled to the full 16-bit range (value * 257), as stated in the header.
        assert(readout_text(Readout::Decimal16, 0) == "0");
        assert(readout_text(Readout::Decimal16, 255) == "65535");
        // Hex16: four digits (range 0000..FFFF).
        assert(readout_text(Readout::Hex16, 0) == "0000");
        assert(readout_text(Readout::Hex16, 255) == "FFFF");
        std::printf("ok: Percent/Decimal/Hex/Decimal16/Hex16 print the documented ranges\n");
    }

    // --- the same level prints DIFFERENTLY in different readouts ---------------------------
    // Without this, a "readout" that ignored its argument would pass every check above for one
    // format and still be a switch that lies.
    {
        std::set<std::string> forms;
        for (std::size_t i = 0; i < kReadoutCount; ++i) {
            const auto r = readout_at(i);
            if (!readout_supported(r))
                continue; // refused values fall back to Percent, so they are not distinct by design
            forms.insert(readout_text(r, 128));
        }
        // 5 supported readouts, and 128 differs in all of them: 50% / 128 / 80 / 32896 / 8080.
        assert(forms.size() == 5);
        std::printf("ok: the same level 128 prints in %zu distinct forms\n", forms.size());
    }

    // --- refusal is reported, not silent ---------------------------------------------------
    {
        const Readout* why = nullptr;
        const auto text = readout_text(Readout::Natural, 200, &why);
        assert(why != nullptr);                     // the caller is TOLD a substitution happened
        assert(*why == Readout::Percent); // the SUBSTITUTED readout, not the one asked for
        assert(text == readout_text(Readout::Percent, 200)); // and the text really is Percent
        const Readout* none = nullptr;
        (void)readout_text(Readout::Hex, 200, &none);
        assert(none == nullptr);                    // no substitution, no complaint
        std::printf("ok: an unsupported readout reports the substitution, not a silent swap\n");
    }

    // --- out-of-range input cannot produce two different lies ------------------------------
    {
        // Clamped once, so Decimal and Percent agree about the value they printed.
        assert(readout_text(Readout::Decimal, 300) == "255");
        assert(readout_text(Readout::Percent, 300) == "100%");
        assert(readout_text(Readout::Decimal, -5) == "0");
        assert(readout_text(Readout::Percent, -5) == "0%");
        std::printf("ok: out-of-range levels clamp consistently across formats\n");
    }

    std::printf("all readout tests passed\n");
    return 0;
}

// The Masters screen (§E): five documented master types, real values where a backend exists, and an
// honest "unavailable" where it does not.
//
// The spec: "Фейдеры должны отражать реальные значения" and "Изменение фейдера меняет
// соответствующий master в backend." The failure this test guards against is a screen full of faders
// drawn at a plausible 100% with nothing behind them.
#include "gma2port/masters.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

using namespace gma2port;

namespace {
bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }
} // namespace

int main() {
    // --- the five documented types, in order ------------------------------------------------
    {
        const char* const want[] = {"Grand Master", "Speed Master", "Rate Master",
                                    "Playback Master", "Group Master"};
        assert(kMasterKindCount == 5);
        for (std::size_t i = 0; i < kMasterKindCount; ++i)
            assert(std::string(master_kind_name(master_kind_at(i))) == want[i]);
        std::printf("ok: the five documented master types are present and named\n");
    }

    // --- the screen lists all five, and only two are real -----------------------------------
    {
        Console c;
        const auto rows = master_rows(c);
        assert(rows.size() == kMasterKindCount);
        // Grand and Speed are genuinely implemented.
        assert(rows[0].kind == MasterKind::Grand && rows[0].available && rows[0].writable);
        assert(rows[1].kind == MasterKind::Speed && rows[1].available && rows[1].writable);
        // Rate, Playback and Group have no backend, and must SAY so.
        for (std::size_t i = 2; i < rows.size(); ++i) {
            assert(!rows[i].available);
            assert(!rows[i].writable);
        }
        std::printf("ok: only the Grand and Speed masters claim to be real\n");
    }

    // --- the grand master shows and sets the REAL console value ----------------------------
    {
        Console c;
        c.set_master(0.42);
        const auto rows = master_rows(c);
        assert(near(rows[0].value, 0.42)); // the drawn value is the backend value

        assert(set_master_row(c, rows[0], 0.7));
        assert(near(c.master(), 0.7));
        // Clamped, not overflowing.
        assert(set_master_row(c, rows[0], 5.0));
        assert(near(c.master(), 1.0));
        assert(set_master_row(c, rows[0], -3.0));
        assert(near(c.master(), 0.0));
        std::printf("ok: the grand master fader reads and writes the real level\n");
    }

    // --- the speed master is real, and zero is REFUSED ------------------------------------
    {
        Console c;
        c.set_effect_speed(2.0);
        const auto rows = master_rows(c);
        assert(near(rows[1].value, 2.0));

        assert(set_master_row(c, rows[1], 0.5));
        assert(near(c.effect_speed(), 0.5));
        // The console refuses zero (freezing motion is a separate feature); claiming success here
        // would leave the user with a fader that moved but did nothing.
        assert(!set_master_row(c, rows[1], 0.0));
        assert(near(c.effect_speed(), 0.5)); // unchanged
        std::printf("ok: the speed master is real and a zero speed is refused, not faked\n");
    }

    // --- an unavailable master cannot be moved --------------------------------------------
    {
        Console c;
        const auto rows = master_rows(c);
        for (std::size_t i = 2; i < rows.size(); ++i)
            assert(!set_master_row(c, rows[i], 0.5));
        std::printf("ok: an unavailable master refuses to move instead of pretending\n");
    }

    std::printf("all masters tests passed\n");
    return 0;
}

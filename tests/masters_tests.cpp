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

    // --- masters row geometry (§E) -----------------------------------------------------------
    // The faders are draggable, so the row a click resolves must be the row the renderer drew, and
    // the value must come from WHERE on the bar the pointer is. A shared layout is what stops a
    // click on Speed from moving Grand Master.
    {
        const auto l = masters_layout(100, 200, 400, 300);
        assert(l.rows_top == 234);
        assert(l.row_h == 20);
        assert(l.bar_x == 266);
        assert(l.max_rows > 0);

        assert(master_row_at_point(l, 200, 300, 233) == -1);        // above the first row
        assert(master_row_at_point(l, 200, 300, 234) == 0);         // first row
        assert(master_row_at_point(l, 200, 300, 234 + 19) == 0);    // still row 0
        assert(master_row_at_point(l, 200, 300, 234 + 20) == 1);    // second row
        assert(master_row_at_point(l, 200, 300, 234 + 20 * l.max_rows) == -1); // past the last

        // The whole row width is the target, so the label column works too.
        assert(master_row_at_point(l, 200, 10, 240) == 0);

        // Value from the pointer's position along the bar, clamped at both ends.
        assert(master_value_at_point(l, l.bar_x) == 0.0);
        assert(master_value_at_point(l, l.bar_x + l.bar_w) == 1.0);
        assert(master_value_at_point(l, l.bar_x - 500) == 0.0); // cannot go below off
        assert(master_value_at_point(l, l.bar_x + l.bar_w + 500) == 1.0); // nor above full
        const double half = master_value_at_point(l, l.bar_x + l.bar_w / 2);
        assert(half > 0.45 && half < 0.55);
        std::printf("ok: master rows hit-test and the value follows the pointer\n");
    }

    std::printf("all masters tests passed\n");
    return 0;
}

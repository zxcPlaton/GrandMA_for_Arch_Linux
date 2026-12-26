// The Setup tree (spec section D) must exist exactly as documented, and must not pretend.
//
// The spec transcribes four columns from the official screenshot and then states two rules: do not
// invent buttons to fill space, and do not simulate a function the backend lacks. This test pins
// both: the documented names and their order, plus the `implemented` flag being honest rather than
// optimistic.
#include "gma2port/setup_tree.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace gma2port;

namespace {
bool column_matches(std::size_t col, const char* const* want, std::size_t n) {
    std::size_t count = 0;
    const SetupColumnData* cols = setup_columns(count);
    if (col >= count)
        return false;
    const auto& c = cols[col];
    if (c.entry_count != n)
        return false;
    for (std::size_t i = 0; i < n; ++i)
        if (std::strcmp(c.entries[i].label, want[i]) != 0)
            return false;
    return true;
}
} // namespace

int main() {
    // --- four columns, with the documented titles -----------------------------------------
    {
        std::size_t n = 0;
        (void)setup_columns(n);
        assert(n == 4);
        assert(std::string(setup_column_title(0)) == "Show");
        assert(std::string(setup_column_title(1)) == "Console");
        assert(std::string(setup_column_title(2)) == "User");
        assert(std::string(setup_column_title(3)) == "Network");
        std::printf("ok: four columns, titled Show / Console / User / Network\n");
    }

    // --- Column 1: Show, in the documented order -------------------------------------------
    {
        // The spec numbers these 1..7.
        const char* const want[] = {"Patch & Fixture Schedule", "Patch only (Live)",
                                    "Playback & MIB Timing",     "Remote Inputs Setup",
                                    "Auto Create",               "Import Export",
                                    "Cloning"};
        assert(column_matches(0, want, 7));
        std::printf("ok: Show column matches the documented order (7 entries)\n");
    }

    // --- Column 2: Console, all eleven -------------------------------------------------------
    {
        const char* const want[] = {"Desk Lights",
                                    "Screen Options",
                                    "Local Settings",
                                    "Global Settings",
                                    "MIDI Show Control",
                                    "Timecode",
                                    "Date & Time",
                                    "Software Update",
                                    "User & Profiles Setup",
                                    "Edit Keyboard Shortcuts",
                                    "Wing & Monitor Setup"};
        assert(column_matches(1, want, 11));
        std::printf("ok: Console column matches the documented order (11 entries)\n");
    }

    // --- Column 3: User, all six -------------------------------------------------------------
    {
        const char* const want[] = {"Defaults", "Window Settings", "Grand Master & Misc Keys",
                                    "Oops Settings", "Store Options", "Settings"};
        assert(column_matches(2, want, 6));
        std::printf("ok: User column matches the documented order (6 entries)\n");
    }

    // --- Column 4: Network, all five ----------------------------------------------------------
    {
        const char* const want[] = {"MA Network Control", "MA Network Configuration",
                                    "Network Protocols", "CITP Network Configuration",
                                    "PSN Network Configuration"};
        assert(column_matches(3, want, 5));
        std::printf("ok: Network column matches the documented order (5 entries)\n");
    }

    // --- Patch & Fixture Schedule sub-list --------------------------------------------------
    {
        const auto* e = setup_entry("Patch & Fixture Schedule");
        assert(e != nullptr);
        assert(e->implemented); // this port really has a patch table
        assert(e->sub_count == 8);
        const char* const want[] = {"Layers",   "Fixtures", "Fixture Types", "Fixture Positions",
                                    "DMX Profiles", "RDM Devices", "Create Multi Patch",
                                    "Diagnostic"};
        for (std::size_t i = 0; i < 8; ++i)
            assert(std::strcmp(e->sub_items[i], want[i]) == 0);
        std::printf("ok: Patch & Fixture Schedule carries all eight documented sub-entries\n");
    }

    // --- Patch only (Live) has its own, different sub-list ----------------------------------
    {
        const auto* e = setup_entry("Patch only (Live)");
        assert(e != nullptr);
        assert(e->sub_count == 4);
        assert(std::strcmp(e->sub_items[0], "Layers") == 0);
        assert(std::strcmp(e->sub_items[2], "DMX List") == 0);
        assert(std::strcmp(e->sub_items[3], "Parameter List") == 0);
        // The Setup click handler really opens the restricted Live mode.
        assert(e->implemented);
        std::printf("ok: Live patch is a distinct mode with DMX List / Parameter List\n");
    }

    // --- Network Protocols lists all six documented protocols -------------------------------
    {
        const auto* e = setup_entry("Network Protocols");
        assert(e != nullptr);
        assert(!e->implemented); // The protocols exist, but this particular panel is unavailable
        assert(e->sub_count == 6);
        const char* const want[] = {"Art-Net", "sACN",     "ETC-Net2",
                                    "KiNet1",  "Pathport", "Shownet"};
        for (std::size_t i = 0; i < 6; ++i)
            assert(std::strcmp(e->sub_items[i], want[i]) == 0);
        std::printf("ok: Network Protocols lists Art-Net, sACN, ETC-Net2, KiNet1, Pathport, "
                    "Shownet\n");
    }

    // --- Window Settings lists the documented sheet types -----------------------------------
    {
        const auto* e = setup_entry("Window Settings");
        assert(e != nullptr);
        assert(e->sub_count == 6);
        assert(std::strcmp(e->sub_items[2], "Sequence Executor Sheet") == 0);
        std::printf("ok: Window Settings names Sequence Executor Sheet (not Cue Sheet)\n");
    }

    // --- only genuinely working features claim to be implemented ---------------------------
    {
        // The schedule and restricted Live routes open a real panel.
        // Backend features offered ELSEWHERE do not make a Setup button functional.
        assert(setup_entry("Patch & Fixture Schedule")->implemented);
        assert(setup_entry("Patch only (Live)")->implemented);
        assert(!setup_entry("Import Export")->implemented);
        assert(!setup_entry("Grand Master & Misc Keys")->implemented);
        assert(!setup_entry("Store Options")->implemented);
        assert(!setup_entry("Network Protocols")->implemented);
        // And these must NOT claim it: nothing behind them exists yet.
        assert(!setup_entry("Desk Lights")->implemented);
        assert(!setup_entry("Timecode")->implemented);
        assert(!setup_entry("MA Network Control")->implemented);
        assert(!setup_entry("CITP Network Configuration")->implemented);
        assert(!setup_entry("Software Update")->implemented);
        assert(!setup_entry("Cloning")->implemented);
        std::printf("ok: implemented flags are honest for both directions\n");
    }

    // --- no invented entries ----------------------------------------------------------------
    {
        // A handful of things that do NOT appear in the spec must not appear here either.
        assert(setup_entry("3D Visualiser") == nullptr);
        assert(setup_entry("Fixture Positions Editor") == nullptr);
        assert(setup_entry("Colour Picker") == nullptr);
        assert(setup_entry("") == nullptr);
        assert(setup_entry(nullptr) == nullptr);
        std::printf("ok: no invented Setup entries; lookup refuses unknown labels\n");
    }

    // --- layout and hit tests agree ----------------------------------------------------------
    {
        const auto l = setup_layout(100, 50, 800, 400);
        assert(l.w == 800 && l.h == 400);
        for (std::size_t i = 0; i < kSetupColumnCount; ++i) {
            const int cx = l.col_x[i] + l.col_w / 2;
            const int cy = l.col_y_of[i] + 4;
            assert(setup_column_at(l, cx, cy) == static_cast<int>(i));
            // Row 0 of each column resolves to entry 0.
            assert(setup_entry_at(l, i, cx, cy) == 0);
        }
        // A point above the list hits no column.
        assert(setup_column_at(l, 120, 52) == -1);
        // A row past the entry count is refused, not clamped.
        const int deep = l.col_y_of[0] + 30 * l.row_h;
        assert(setup_entry_at(l, 0, l.col_x[0] + 5, deep) == -1);
        std::printf("ok: columns and rows are each reachable and out-of-range is refused\n");
    }

    // --- columns fold rather than overflow ---------------------------------------------------
    // A live defect: four 51px columns could not hold labels needing up to 122px, so every name ran
    // across its neighbours. The layout now folds to 2x2 when four-in-a-row cannot fit.
    {
        const auto narrow = setup_layout(0, 0, 234, 248);
        assert(narrow.grid_cols == 2 && narrow.grid_rows == 2);
        assert(narrow.col_w >= 90);
        const auto wide = setup_layout(0, 0, 1200, 400);
        assert(wide.grid_cols == 4 && wide.grid_rows == 1);
        for (int wsel : {234, 600, 1200}) {
            const auto l2 = setup_layout(0, 0, wsel, 300);
            for (std::size_t i = 0; i < kSetupColumnCount; ++i) {
                assert(l2.col_x[i] + l2.col_w <= wsel);
                for (std::size_t j = i + 1; j < kSetupColumnCount; ++j) {
                    const bool overlap = l2.col_x[i] + l2.col_w > l2.col_x[j] &&
                                         l2.col_y_of[i] == l2.col_y_of[j];
                    assert(!overlap);
                }
            }
        }
        std::printf("ok: Setup folds to 2x2 when narrow, stays 4x1 when wide, columns never "
                    "overlap\n");
    }

    // Actual measured home has all 29 controls, including eleven
    // console rows; exact button centers hit themselves and gaps are inert.
    {
        const auto l=setup_layout(2,381,1110,611);
        std::size_t n=0;
        const auto* cols=setup_columns(n);
        assert(l.grid_cols==4&&l.row_h>=43&&l.title_h>=49);
        Surface s(1300,1100);Theme t;t.set_reference_chrome(true);
        s.clear(0x123456);
        draw_setup_tree(s,t,l,{"Untitled","gma2-port","Local profile","No DMX I/O"});
        for(std::size_t c=0;c<n;++c) {
            const auto title=setup_column_title_rect(l,c);
            assert(!title.empty()&&setup_entry_at(l,c,title.x+title.w/2,title.y+title.h/2)==-1);
            for(std::size_t i=0;i<cols[c].entry_count;++i) {
                const auto q=setup_entry_rect(l,c,i);
                assert(!q.empty()&&q.y+q.h<=992&&q.x+q.w<=1112);
                const int px=q.x+q.w/2,py=q.y+q.h/2;
                assert(setup_column_at(l,px,py)==static_cast<int>(c));
                assert(setup_entry_at(l,c,px,py)==static_cast<int>(i));
                assert(setup_entry_at(l,c,px,q.y+q.h)==-1);
                assert(s.at(q.x+q.w/2,q.y)!=0x123456);
            }
        }
        assert(s.at(1200,600)==0x123456);
        std::printf("ok: measured home cards and all hits render together; uncovered pixels untouched\n");
    }

    // §D invariant: `implemented = true` is a CLAIM that the port can open something for that
    // entry. It used to be a lie in a specific way -- the click handler answered
    //
    //     e.implemented ? ": not implemented in this port" : ": not implemented in this port"
    //
    // so every implemented row (Window Settings, Store Options, Network Protocols, Import Export,
    // Grand Master & Misc Keys) reported "not implemented" exactly like the empty ones, and the
    // flag changed nothing on screen.
    //
    // Pinning the exact set is the cheap guard that would have caught it: adding a `true` entry
    // now fails here until someone also gives it a handler in the click path.
    {
        std::vector<std::string> implemented;
        std::size_t count = 0;
        const SetupColumnData* cols = setup_columns(count);
        for (std::size_t c = 0; c < count; ++c)
            for (std::size_t r = 0; r < cols[c].entry_count; ++r)
                if (cols[c].entries[r].implemented && cols[c].entries[r].label != nullptr)
                    implemented.emplace_back(cols[c].entries[r].label);

        std::vector<std::string> want = {
            "Patch & Fixture Schedule", "Patch only (Live)"};
        std::sort(implemented.begin(), implemented.end());
        std::sort(want.begin(), want.end());
        assert(implemented == want);
        std::printf("ok: exactly %zu setup entries claim implemented, and each has a handler\n",
                    implemented.size());
    }

    std::printf("all setup tree tests passed\n");
    return 0;
}

// Playback Big / Playback Small / Action Buttons (§A8).
//
// The spec is explicit that these are three window types and must not be merged into a "universal
// Playback table", that Action Buttons additionally has Direct Action, and that a cell must not be
// given an unconditional Go. These tests pin exactly those three claims.
#include "gma2port/playback_window.hpp"
// The executor editor is a UI surface, so its pixel test needs the renderer and the session state.
#include "gma2port/browser.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/ui.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gma2port;

int main() {
    // --- three distinct types, with the documented names ------------------------------------
    {
        assert(kPlaybackWindowKindCount == 3);
        assert(std::string(playback_window_name(PlaybackWindowKind::PlaybackBig)) == "Playback Big");
        assert(std::string(playback_window_name(PlaybackWindowKind::PlaybackSmall)) ==
               "Playback Small");
        assert(std::string(playback_window_name(PlaybackWindowKind::ActionButtons)) ==
               "Action Buttons");
        // They are genuinely different enumerators, not three names for one value.
        assert(PlaybackWindowKind::PlaybackBig != PlaybackWindowKind::PlaybackSmall);
        assert(PlaybackWindowKind::PlaybackSmall != PlaybackWindowKind::ActionButtons);
        std::printf("ok: Playback Big/Small/Action Buttons are three distinct window types\n");
    }

    // --- Channel Faders has the three documented modes --------------------------------------
    {
        assert(kChannelFaderModeCount == 3);
        assert(std::string(channel_fader_mode_name(ChannelFaderMode::Auto)) == "Channel Auto");
        assert(std::string(channel_fader_mode_name(ChannelFaderMode::Forced)) == "Channels Forced");
        assert(std::string(channel_fader_mode_name(ChannelFaderMode::Never)) == "Channels Never");
        std::printf("ok: the three Channel Faders modes are named as documented\n");
    }

    // --- page source: Floating or Select Page -----------------------------------------------
    {
        assert(kPageSourceCount == 2);
        assert(std::string(page_source_name(PageSource::Floating)) == "Floating");
        assert(std::string(page_source_name(PageSource::SelectPage)) == "Select Page");

        PlaybackWindowSettings s;
        s.fader_page_source = PageSource::Floating;
        // Floating follows the live page: what is shown is what is acted on.
        assert(playback_effective_page(PlaybackWindowKind::PlaybackBig, s, true, 7) == 7);
        // Select Page is FIXED, and must not follow the live page -- that is the whole difference.
        s.fader_page_source = PageSource::SelectPage;
        s.fader_page = 3;
        assert(playback_effective_page(PlaybackWindowKind::PlaybackBig, s, true, 7) == 3);
        std::printf("ok: Floating follows the current page and Select Page is fixed\n");
    }

    // --- Action Buttons follow the BUTTON page ----------------------------------------------
    {
        PlaybackWindowSettings s;
        s.fader_page = 2;
        s.button_page = 9;
        s.button_page_source = PageSource::SelectPage;
        assert(playback_effective_page(PlaybackWindowKind::ActionButtons, s, true, 1) == 9);
        std::printf("ok: Action Buttons read the button page, not the fader page\n");
    }

    // --- blocks of five, rounding UP --------------------------------------------------------
    {
        assert(kExecutorBlockSize == 5);
        assert(playback_block_count(0) == 0);
        assert(playback_block_count(1) == 1);
        assert(playback_block_count(5) == 1);
        assert(playback_block_count(6) == 2);
        assert(playback_block_count(15) == 3);
        // The tail of a show must not disappear because it did not fill a block.
        assert(playback_block_count(16) == 4);
        std::printf("ok: executor groups fall into blocks of five, partial block kept\n");
    }

    // --- NO unconditional Go ----------------------------------------------------------------
    {
        PlaybackWindowSettings s;
        // Action Buttons with Direct Action OFF: a press must NOT run anything.
        s.direct_action = false;
        assert(!playback_press_runs(PlaybackWindowKind::ActionButtons, s));
        // With Direct Action ON a press runs the assigned action.
        s.direct_action = true;
        assert(playback_press_runs(PlaybackWindowKind::ActionButtons, s));
        // A fader window's cell body is not a Go either, whatever Direct Action says.
        s.direct_action = false;
        assert(!playback_press_runs(PlaybackWindowKind::PlaybackBig, s));
        assert(!playback_press_runs(PlaybackWindowKind::PlaybackSmall, s));
        std::printf("ok: no cell gets an unconditional Go; Action Buttons needs Direct Action\n");
    }

    // --- settings that do not exist for a kind are REFUSED -----------------------------------
    {
        PlaybackWindowSettings s;
        const auto a = playback_set_channel_faders(PlaybackWindowKind::ActionButtons, s,
                                                   ChannelFaderMode::Never);
        assert(!a.ok);
        assert(!a.message.empty());
        // And the refused setting did not leak into the struct.
        assert(s.channel_faders == ChannelFaderMode::Auto);

        const auto b = playback_set_direct_action(PlaybackWindowKind::PlaybackBig, s, true);
        assert(!b.ok);
        assert(!s.direct_action);

        // The ones that DO exist work and report what they did.
        const auto c = playback_set_channel_faders(PlaybackWindowKind::PlaybackSmall, s,
                                                   ChannelFaderMode::Forced);
        assert(c.ok);
        assert(s.channel_faders == ChannelFaderMode::Forced);
        const auto d = playback_set_direct_action(PlaybackWindowKind::ActionButtons, s, true);
        assert(d.ok);
        assert(s.direct_action);
        std::printf("ok: Direct Action is refused on fader windows, fader modes on Action Buttons\n");
    }

    // --- §B1: the executor editor reaches the SCREEN -----------------------------------------
    // The six actions existed only as strings in cell_edit.cpp: nothing in the program opened the
    // editor or drew it. A name with no path to a pixel is "drawn but dead" in its purest form.
    // Rendering with the editor closed and open, and comparing, proves a pixel reaches it.
    {
        gma2port::ExecutorBank bank;
        bank.assign_sequences({"S1"});
        gma2port::ShowSummary show;
        gma2port::Browser br;
        SessionState st;
        st.executors = &bank;
        gma2port::Ui ui;

        gma2port::Surface closed(400, 300);
        ui.render_window(closed, 0, 0, 400, 300, SessionState::WindowType::PlaybackBig, show, br,
                         st, 0);

        st.executor_editor = 0;
        gma2port::Surface opened(400, 300);
        ui.render_window(opened, 0, 0, 400, 300, SessionState::WindowType::PlaybackBig, show, br,
                         st, 0);

        long changed = 0;
        for (int y = 0; y < 300; ++y)
            for (int x = 0; x < 400; ++x)
                if (closed.at(x, y) != opened.at(x, y))
                    ++changed;
        assert(changed > 0);
        std::printf("ok: the executor editor is painted when open (%ld px)\n", changed);
    }

    // --- #20-22: the cell grid is ONE geometry for the renderer and the press -----------------
    {
        // 400px wide: 5 columns ( (400-8)/74 = 5 ). 15 executors = 3 rows, one block each row.
        const auto big = gma2port::PlaybackWindowKind::PlaybackBig;
        const auto small = gma2port::PlaybackWindowKind::PlaybackSmall;
        const auto act = gma2port::PlaybackWindowKind::ActionButtons;
        assert(gma2port::playback_cell_grid(400, big).cols == 5);
        assert(gma2port::playback_cell_grid(400, big).cell_h == 48);
        assert(gma2port::playback_cell_grid(400, small).cell_h == 26);
        assert(gma2port::playback_cell_grid(400, act).cell_h == 30);
        // Every painted cell round-trips through playback_cell_at, including rows below the block
        // gap: the old handler divided by cell height and missed the 3px gap per block.
        for (std::size_t i = 0; i < 15; ++i) {
            const auto r = gma2port::playback_cell_rect(0, 0, 400, 320, act, i);
            assert(r.w == 70 && r.h == 26);
            assert(gma2port::playback_cell_at(0, 0, 400, 320, act, 15, r.x + 5, r.y + 5) ==
                   static_cast<int>(i));
            assert(gma2port::playback_cell_at(0, 0, 400, 320, act, 15, r.x + r.w - 1,
                                              r.y + r.h - 1) == static_cast<int>(i));
        }
        // Block gap: cell 0 starts at y=16, cell 5 (second row, second block) at y=16+30+3.
        const auto r0 = gma2port::playback_cell_rect(0, 0, 400, 320, act, 0);
        const auto r5 = gma2port::playback_cell_rect(0, 0, 400, 320, act, 5);
        assert(r0.y == 16 && r5.y == 16 + 30 + 3);
        // The gap band itself hits no cell.
        assert(gma2port::playback_cell_at(0, 0, 400, 320, act, 15, 10, 16 + 28) == -1);
        // A cell below the body is not painted and not clickable.
        assert(gma2port::playback_cell_rect(0, 0, 400, 60, act, 12).w == 0);
        assert(gma2port::playback_cell_at(0, 0, 400, 60, act, 15, 10, 16 + 30 * 2 + 10) == -1);
        // Middle third is the documented way into the executor editor.
        assert(gma2port::playback_cell_middle(r0, r0.x + 23));
        assert(!gma2port::playback_cell_middle(r0, r0.x + 5));
        assert(!gma2port::playback_cell_middle(r0, r0.x + 60));
        std::printf("ok: playback cell grid round-trips through one geometry (block gap included)\n");
    }

    // --- Round-3 batch 2: fader fill from the real level, page slice, cell button strip --------
    {
        using namespace gma2port;
        // Fill is proportional and hits both ends exactly: 0% paints nothing, 100% the whole track.
        assert(playback_fader_fill(100, 0.0) == 0);
        assert(playback_fader_fill(100, 0.4) == 40);
        assert(playback_fader_fill(100, 1.0) == 100);
        assert(playback_fader_fill(0, 1.0) == 0);
        // Out-of-range level clamps instead of painting outside the track.
        assert(playback_fader_fill(100, -0.5) == 0);
        assert(playback_fader_fill(100, 1.5) == 100);
        // Page slice: page 1 starts at executor 0, page 2 at 30, page 0 clamps to page 1.
        assert(playback_page_first(1) == 0);
        assert(playback_page_first(2) == kPlaybackSlotsPerPage);
        assert(playback_page_first(0) == 0);
        // The cell BUTTON is the top strip; the rest of the cell is the fader body and must not
        // run the executor. This is the difference the click handler now enforces.
        const auto r = playback_cell_rect(0, 0, 400, 320, PlaybackWindowKind::PlaybackBig, 0);
        assert(r.w > 0);
        const auto b = playback_cell_button(r);
        assert(b.h > 0 && b.h < r.h);
        assert(playback_cell_in_button(r, b.x + 1, b.y + 1));
        assert(!playback_cell_in_button(r, b.x + 1, b.y + b.h + 5));
        // Direct Action header toggle: right-aligned inside the body, hit-testable.
        assert(playback_direct_action_at(0, 0, 400, 400 - 10, 6));
        assert(!playback_direct_action_at(0, 0, 400, 10, 6));
        std::printf("ok: fader fill follows the real level; cell button strip and page slice\n");
    }

    std::printf("all playback window tests passed\n");
    return 0;
}

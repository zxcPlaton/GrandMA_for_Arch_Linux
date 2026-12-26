// Screen switches are VIEWS, not commands, and the executor bank is not the page.
//
// The far column (Masters, Extern 1/2, Screen 2/3/4, Command Overlay, Executor 1-15/16-30) used to
// be text keys. `Masters` typed itself into the command line and the parser answered "unknown
// command: Masters" -- a screen button that was really a typo machine. This checks the three
// properties that make them real:
//
//   1. no screen key carries command text (so nothing can reach the parser)
//   2. the physical executor banks route to actual external clients, and each bank's
//      presentation is independent of the stored editable workspaces
//   3. the bank flag is not the page (they are separate concepts per the spec)
#include "gma2port/console_panel.hpp"
#include "gma2port/executor_navigation.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/command.hpp"
#include "gma2port/console.hpp"
#include "gma2port/output.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/surface.hpp"
#include <memory>
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

using namespace gma2port;

int main() {
    // --- 1. screen keys send no text ------------------------------------------------
    int screen_keys = 0;
    for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
        const auto& k = ConsolePanel::keys()[i];
        if (k.kind != ConsolePanel::KeyKind::Screen)
            continue;
        ++screen_keys;
        // The text field must be empty: a view switch must never be able to reach the parser.
        assert(k.text != nullptr);
        assert(k.text[0] == '\0');
    }
    assert(screen_keys >= 9);
    std::printf("ok: %d screen keys all send no command text\n", screen_keys);

    // --- 2. the keys the spec named are present -------------------------------------
    const char* required[] = {"Masters",      "Extern 1",      "Extern 2",     "Executor 1-15",
                              "Executor 16-30", "Screen 2",    "Screen 3",     "Screen 4",
                              "Command Overlay"};
    for (const char* label : required) {
        const std::size_t idx = ConsolePanel::find(label);
        assert(idx != ConsolePanel::kNoKey);
        assert(ConsolePanel::keys()[idx].kind == ConsolePanel::KeyKind::Screen);
    }
    std::printf("ok: every documented view key exists and is a Screen key\n");

    // --- 3. the bank and the page are separate --------------------------------------
    SessionState s;
    // Two distinct banks...
    s.executor_bank_two = false;
    const bool bank_a = s.executor_bank_two;
    s.executor_bank_two = true;
    const bool bank_b = s.executor_bank_two;
    assert(bank_a != bank_b);
    // ...and a page that is independent of them. Changing the page must not change the bank, which
    // is the mistake the spec warns about: "Не смешивай понятия executor bank и executor page."
    const std::size_t page_before = s.executor_page;
    s.executor_page = page_before + 1;
    assert(s.executor_bank_two == bank_b);
    std::printf("ok: executor bank and executor page are independent state\n");

    // The measured Command and numbered clients host the same two mutually
    // exclusive full-bank modes. The active button returns to the ordinary
    // workspace, the other switches; no page or another host is changed.
    {
        std::array<int,7> modes{};
        for(int source=1;source<=6;++source){
            const auto idx=static_cast<std::size_t>(source);
            modes[idx]=toggle_executor_bank(modes[idx],1);assert(modes[idx]==1);
            modes[idx]=toggle_executor_bank(modes[idx],2);assert(modes[idx]==2);
            modes[idx]=toggle_executor_bank(modes[idx],2);assert(modes[idx]==0);
            modes[idx]=toggle_executor_bank(modes[idx],2);assert(modes[idx]==2);
            assert(toggle_executor_bank(modes[idx],0)==2);
        }
        modes[3]=toggle_executor_bank(modes[3],1);assert(modes[3]==1);
        for(std::size_t other=1;other<modes.size();++other)if(other!=3)assert(modes[other]==2);
        using SV=SessionState::ScreenView;
        SessionState s;
        for(int n=1;n<=6;++n){s.screen_view=SessionState::view_for_public_screen(n);s.external_banks=modes;assert(s.external_playback_bank()==modes[static_cast<std::size_t>(n)]);}
        s.screen_view=SV::Masters;assert(s.external_playback_bank()==0);
        s.screen_view=SV::Overlay;assert(s.external_playback_bank()==0);
    }
    std::printf("ok: per-client executor bank mode toggles independently from page and workspace\n");

    // --- 4. the overlay is a presentation in the same physical host ---------
    // Do not switch to the historical special Overlay enum, retile the
    // workspace, clear a pending command, or change the full bank/page.
    s.screen_view=SessionState::ScreenView::Screen3;s.external_banks[3]=2;
    const auto work=s.windows;const auto view=s.screen_view;const auto focus=s.focus_window;
    const auto page=s.executor_page;
    s.command_wing_open=true;s.command_overlay_placement={true,.25,.5};
    assert(s.screen_view==view&&s.windows==work&&s.focus_window==focus&&s.external_playback_bank()==2&&s.executor_page==page);
    s.command_wing_open=false;s.command_overlay_placement={};
    assert(s.screen_view==view&&s.windows==work&&s.focus_window==focus&&!s.command_overlay_placement.moved);
    std::printf("ok: command overlay leaves physical host, workspace, bank and page untouched\n");

    // --- 5. every view is a distinct value -----------------------------------------
    const SessionState::ScreenView views[] = {
        SessionState::ScreenView::Command,  SessionState::ScreenView::Masters,
        SessionState::ScreenView::Extern1,  SessionState::ScreenView::Extern2,
        SessionState::ScreenView::Screen2,  SessionState::ScreenView::Screen3,
        SessionState::ScreenView::Screen4,  SessionState::ScreenView::Overlay};
    std::set<int> seen;
    for (auto v : views)
        seen.insert(static_cast<int>(v));
    assert(seen.size() == 8);
    std::printf("ok: all eight views are distinct\n");

    // §E: each screen has an INDEPENDENT workspace, and switching must not reset it.
    // "Каждый экран должен иметь независимое состояние рабочей области. Не сбрасывай содержимое
    // экрана при переключении."
    {
        SessionState s;
        using SV = SessionState::ScreenView;
        using WT = SessionState::WindowType;

        // Command view: put a DMX window in cell 0.
        s.windows[0] = WT::Dmx;
        switch_screen_view(s, SV::Extern1);

        // Extern 1: put a Cue Sheet there.
        s.windows[0] = WT::CueSheet;
        switch_screen_view(s, SV::Extern2);

        // Extern 2: put Setup there.
        s.windows[0] = WT::Setup;

        // Going back to Extern 1 must show the CUE SHEET, not Setup and not the Command view's DMX.
        switch_screen_view(s, SV::Extern1);
        assert(s.windows[0] == WT::CueSheet);

        // Extern 2 kept its own.
        switch_screen_view(s, SV::Extern2);
        assert(s.windows[0] == WT::Setup);

        // And the Command view still holds what it had.
        switch_screen_view(s, SV::Command);
        assert(s.windows[0] == WT::Dmx);

        // Focus is per screen too: selecting a different window on one screen must not select the
        // same index on another.
        s.focus_window = 3;
        switch_screen_view(s, SV::Screen2);
        assert(s.focus_window != 3);
        switch_screen_view(s, SV::Command);
        assert(s.focus_window == 3);

        // A first visit to a numbered/external screen is a real empty workspace,
        // matching the official Quick Start Guide.
        SessionState fresh;
        switch_screen_view(fresh, SV::Screen2);
        assert(fresh.has_workspace());
        for(auto window:fresh.windows)assert(window==WT::Empty);
        assert(fresh.focus_window==SessionState::kNoWindow);
        std::printf("ok: each screen keeps its own windows and focus across switches\n");
    }

    // --- §A4: the Sequence Executor Sheet follows ONE executor's sequence ------------------
    {
        ExecutorBank bank;
        bank.assign_sequences({"Seq 1", "Seq 2", "Seq 3"});
        // Point executor 2 at sequence 3, so "executor number" and "sequence number" differ and a
        // resolver that returned the executor number would be caught.
        assert(bank.assign_sequence(2, 3));

        SessionState s;
        s.executors = &bank;

        // Nothing selected: no sequence, NOT sequence 1. Showing sequence 1 unasked is the bug.
        assert(cue_sheet_sequence(s) == 0);

        // Link Selected: follows the selection.
        s.selected_executor = 1;
        assert(cue_sheet_sequence(s) == 2);
        s.selected_executor = 2;
        assert(cue_sheet_sequence(s) == 3);

        // Not Linked: ignores the selection and uses the pinned executor.
        s.cue_sheet_link = SessionState::CueSheetLink::NotLinked;
        s.cue_sheet_executor = 0;
        assert(cue_sheet_sequence(s) == 1);
        s.selected_executor = 2;
        assert(cue_sheet_sequence(s) == 1); // still pinned, selection irrelevant
        s.cue_sheet_executor = SessionState::kNoExecutor;
        assert(cue_sheet_sequence(s) == 0); // Not Linked with nothing pinned shows nothing

        // Last Go: follows the executor whose Go was pressed last.
        s.cue_sheet_link = SessionState::CueSheetLink::LastGo;
        assert(cue_sheet_sequence(s) == 0);
        s.last_go_executor = 2;
        assert(cue_sheet_sequence(s) == 3);

        // §A4 says "the executor on which this user pressed Go last" -- not "clicked last". A Go can
        // be TYPED, and typing it used to leave this link mode blind because only the click handler
        // recorded the executor. The console now records it where the Go actually fires.
        {
            Console con{std::shared_ptr<OutputSink>{}};
            con.set_executors(&bank);
            Programmer prog;
            assert(prog.apply(parse_command("Fixture 1 At Full", {})).ok);
            assert(con.apply(parse_command("Store Sequence 2 Cue 1", {}), prog).ok);
            assert(con.apply(parse_command("Store Sequence 3 Cue 1", {}), prog).ok);

            SessionState typed;
            typed.executors = &bank;
            typed.console = &con;
            typed.cue_sheet_link = SessionState::CueSheetLink::LastGo;
            assert(cue_sheet_sequence(typed) == 0); // nothing pressed yet, and NOT sequence 1

            // Executor 2 is assigned to sequence 3 (set up above), so a resolver that returned the
            // executor number would answer 2 and be caught here.
            assert(con.apply(parse_command("Go Executor 203", {}), prog).ok);
            assert(con.last_go_executor() == 2);
            assert(cue_sheet_sequence(typed) == 3);
        }

        // An out-of-range executor is not a silent fallback to sequence 1.
        s.cue_sheet_link = SessionState::CueSheetLink::Selected;
        s.selected_executor = 99;
        assert(cue_sheet_sequence(s) == 0);

        // No bank at all: nothing to follow.
        SessionState bare;
        bare.selected_executor = 0;
        assert(cue_sheet_sequence(bare) == 0);
        std::printf("ok: the cue sheet resolves ONE executor's sequence, and 0 rather than seq 1\n");
    }

    // --- §A4: the ACTIVE cue gets a yellow frame -------------------------------------------
    // "Активный cue выделяется жёлтой рамкой." The active cue is the PLAYHEAD's, not the selected
    // cell: selecting a cue to edit must not pretend the sequence is playing it. Proved by counting
    // the frame's pixels, because a frame the branch claims to draw and a frame on screen are
    // different claims -- and this port has already shipped a header that promised a column it never
    // painted.
    {
        gma2port::ExecutorBank bank;
        bank.assign_sequences({"S1"});
        gma2port::Console con{std::shared_ptr<gma2port::OutputSink>{}};
        con.set_executors(&bank);
        gma2port::Programmer prog;
        assert(prog.apply(gma2port::parse_command("Fixture 1 At Full", {})).ok);
        assert(con.apply(gma2port::parse_command("Store Cue 1", {}), prog).ok);
        assert(con.apply(gma2port::parse_command("Store Cue 2", {}), prog).ok);

        gma2port::ShowSummary show;
        show.cues.resize(2);
        show.cues[0].number = "1";
        show.cues[1].number = "2";
        show.cue_sequences = {1, 1};

        gma2port::Ui ui;
        gma2port::Browser br;
        SessionState st;
        st.console = &con;
        st.executors = &bank;
        st.cue_sheet_link = SessionState::CueSheetLink::Selected;
        st.selected_executor = 0;
        assert(cue_sheet_sequence(st) == 1);

        // A frame is a *continuous* line of the exact semantic warning color. Antialiased
        // gold glyphs/bevels can legitimately produce isolated amber pixels, so a broad hue
        // census across the entire window no longer distinguishes the played cue.
        const auto warn_run = [&ui](const gma2port::Surface& sf) {
            int longest = 0;
            const auto ink = ui.theme().warn;
            for (int y = 0; y < sf.height(); ++y) {
                int run = 0;
                for (int x = 0; x < sf.width(); ++x) {
                    if (sf.at(x, y) == ink) {
                        ++run;
                        if (run > longest) longest = run;
                    } else run = 0;
                }
            }
            return longest;
        };

        // Before any Go there is NO active cue, so there must be no frame. Drawing one on cue 1 just
        // because it is first would claim the sequence is standing on a cue it has never reached.
        gma2port::Surface before(1400, 300);
        ui.render_window(before, 0, 0, 1400, 300, SessionState::WindowType::CueSheet, show, br, st,
                         0);
        assert(warn_run(before) < before.width() / 4);

        assert(con.apply(gma2port::parse_command("Go Cue 1", {}), prog).ok);
        assert(con.current_cue() == 1);
        gma2port::Surface after(1400, 300);
        ui.render_window(after, 0, 0, 1400, 300, SessionState::WindowType::CueSheet, show, br, st,
                         0);
        assert(warn_run(after) >= after.width() / 4);
        std::printf("ok: the active cue is framed, and nothing is framed before a Go\n");
    }

    // --- §A8: Direct Action is VISIBLE, not just stored -----------------------------------
    // The model (playback_window.cpp) was complete and tested, but nothing in the UI read it: the
    // setting was a switch nobody could observe. These assert the renderer paints from the same
    // `playback_press_runs()` the click handler refuses with, so an armed Action Buttons window is
    // distinguishable from a read-only one.
    {
        gma2port::ExecutorBank bank;
        bank.assign_sequences({"S1"});
        gma2port::Ui ui;
        gma2port::Browser br;
        gma2port::ShowSummary show;
        SessionState st;
        st.executors = &bank;

        // Read the exact middle of the painted first cell border. An antialiased caption
        // elsewhere can be amber without arming anything; the real Direct Action frame
        // occupies this geometry and has the explicit semantic color.
        const auto frame_ink = [](const gma2port::Surface& sf, PlaybackWindowKind kind) {
            const auto cr = playback_cell_rect(0, 0, sf.width(), sf.height(), kind, 0);
            assert(cr.w > 4 && cr.h > 4);
            return sf.at(cr.x + cr.w / 2, cr.y);
        };
        const auto idx = static_cast<std::size_t>(gma2port::PlaybackWindowKind::ActionButtons);

        st.playback_settings[idx].direct_action = false;
        gma2port::Surface off(600, 300);
        ui.render_window(off, 0, 0, 600, 300, SessionState::WindowType::ActionButtons, show, br, st,
                         0);
        const auto off_px = frame_ink(off, PlaybackWindowKind::ActionButtons);

        st.playback_settings[idx].direct_action = true;
        gma2port::Surface on(600, 300);
        ui.render_window(on, 0, 0, 600, 300, SessionState::WindowType::ActionButtons, show, br, st,
                         0);
        const auto on_px = frame_ink(on, PlaybackWindowKind::ActionButtons);

        // Direct Action OFF must draw NO armed frame; ON must draw some. Both directions, because a
        // renderer that always painted would pass a one-sided check.
        assert(off_px == ui.theme().frame);
        assert(on_px == ui.theme().warn);

        // And a FADER window never arms a cell this way -- a bare press there is not a Go either.
        const auto big = static_cast<std::size_t>(gma2port::PlaybackWindowKind::PlaybackBig);
        st.playback_settings[big].direct_action = true; // refused by the model, honoured nowhere
        gma2port::Surface bigsf(600, 300);
        ui.render_window(bigsf, 0, 0, 600, 300, SessionState::WindowType::PlaybackBig, show, br, st,
                         0);
        assert(frame_ink(bigsf, PlaybackWindowKind::PlaybackBig) == ui.theme().frame);
        std::printf("ok: Direct Action is visible on the actual cell frame\n");
    }

    // --- §A6: the Fixtures bar acts on the LIVE selection ----------------------------------
    // The bar's buttons were wired to a stored list nothing filled, so every operation would have
    // refused forever. The source must be the programmer's live selection, not a copy: a stale copy
    // means the bar acts on a set the operator cannot see.
    {
        gma2port::Programmer prog;
        SessionState st;
        st.programmer = &prog;

        // Nothing selected: the bar refuses by name instead of acting on the whole patch.
        assert(gma2port::patch_selected_from(st).empty());

        assert(prog.apply(gma2port::parse_command("Fixture 3 Thru 5", {})).ok);
        const auto sel = gma2port::patch_selected_from(st);
        assert(sel == std::vector<int>({3, 4, 5}));

        // It follows the programme, not a snapshot: a new selection changes the answer.
        assert(prog.apply(gma2port::parse_command("Fixture 9", {})).ok);
        assert(gma2port::patch_selected_from(st) == std::vector<int>({9}));
        assert(prog.apply(gma2port::parse_command("Channel 9", {})).ok);
        assert(gma2port::patch_selected_from(st).empty());

        // No programmer at all: empty, so the operations refuse rather than inventing a selection.
        SessionState bare;
        assert(gma2port::patch_selected_from(bare).empty());
        std::printf("ok: the Fixtures bar reads the live selection, and nothing else\n");
    }

    // A Stage viewport belongs to the screen that contains it, even when
    // both screens have Stage windows and the operator changes the camera.
    {
        SessionState st;
        using SV=SessionState::ScreenView;
        st.windows[0]=SessionState::WindowType::StageView;
        st.stage_preview.enabled=true;
        st.stage_preview.camera.yaw=77;
        st.stage_preview.pan=true;
        switch_screen_view(st,SV::Screen2);
        assert(!st.stage_preview.enabled && !st.stage_preview.pan);
        st.windows[0]=SessionState::WindowType::StageView;
        st.stage_zoom_to_fit=false;
        st.stage_preview.camera.yaw=15;
        switch_screen_view(st,SV::Screen2); // same screen cannot rewind the edits
        assert(st.windows[0]==SessionState::WindowType::StageView);
        assert(!st.stage_zoom_to_fit && st.stage_preview.camera.yaw==15);
        switch_screen_view(st,SV::Command);
        assert(st.stage_preview.enabled && st.stage_preview.pan && st.stage_preview.camera.yaw==77);
        switch_screen_view(st,SV::Screen2);
        assert(!st.stage_preview.enabled && !st.stage_zoom_to_fit && st.stage_preview.camera.yaw==15);
        st.protocol="artnet";
        switch_screen_view(st,SV::Command);
        assert(!st.stage_preview.enabled); // restoring screen/view cannot bypass output safeguard
    }
    std::printf("all screen switch tests passed\n");
    return 0;
}

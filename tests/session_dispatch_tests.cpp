#include "gma2port/session_dispatch.hpp"
#include <cassert>
#include <cstdio>

using namespace gma2port;
int main() {
    Console console;
    Programmer programmer;
    ExecutorBank bank;
    SessionState session;
    bank.assign_sequences(std::vector<std::string>(90, "Synthetic"));
    console.set_executors(&bank);
    session.executors = &bank;
    auto run = [&](const std::string& text) {
        const auto result = dispatch_command(parse_command(text), session, console, programmer);
        assert(session.response_ok == result.ok);
        assert(session.response_text == result.message);
        return result.ok;
    };
    assert(run("Window 1 DMX"));
    assert(session.windows[0] == SessionState::WindowType::Dmx);
    assert(!run("Window 1 bogus"));
    assert(session.windows[0] == SessionState::WindowType::Dmx);
    assert(run("Fixture 2 At 65 Please"));
    assert(run("Store Group 9"));
    assert(programmer.groups().at(9) == std::vector<int>{2});
    assert(run("Store Preset 5"));
    assert(run("Group 9"));
    assert(!run("Go Cue 123456"));
    assert(!run("Page 2 nonsense"));
    assert(session.fader_page == 0 && session.button_page == 0);
    assert(!run("Setup nonsense"));
    const auto previous_view = session.view;
    Command malformed;
    malformed.kind = CommandKind::View;
    malformed.view = Command::View::Setup;
    malformed.error = "bad direct command";
    assert(!dispatch_command(malformed, session, console, programmer).ok);
    assert(session.view == previous_view);
    assert(run("Page 2"));
    const auto big = PlaybackWindowKind::PlaybackBig;
    const auto small = PlaybackWindowKind::PlaybackSmall;
    const auto action = PlaybackWindowKind::ActionButtons;
    assert(session.playback_slot_at(big, 0) == 30);
    assert(session.playback_slot_at(small, 0) == 30);
    assert(session.playback_slot_at(action, 0) == 30);
    assert(session.page_slot(true, 0) == 30);
    session.executor_bank_two = true;
    assert(session.playback_slot_at(big, 0) == 45);
    assert(session.page_slot(true, 0) == 45);
    assert(session.page_slot(false, 0) == 45);
    session.link_fader_button_page = false;
    assert(run("ButtonPage 3"));
    assert(session.playback_slot_at(action, 0) == 75);
    assert(session.playback_slot_at(big, 0) == 45);
    assert(session.page_slot(false, 0) == 75);
    step_desk_page(session, Command::PageTarget::Fader, -1);
    assert(session.playback_slot_at(big, 0) == 15);
    assert(session.playback_slot_at(action, 0) == 75);
    session.playback_settings[static_cast<std::size_t>(small)].fader_page_source = PageSource::SelectPage;
    session.playback_settings[static_cast<std::size_t>(small)].fader_page = 2;
    assert(session.playback_slot_at(small, 0) == 45);
    assert(run("FaderPage 3"));
    assert(session.playback_slot_at(small, 0) == 45);
    assert(session.playback_slot_at(big, 0) == 75);
    StoredCue cue;
    cue.sequence = 76;
    cue.number = 1;
    cue.channels[9] = 50;
    console.put_cue(cue);
    const auto rect = playback_cell_rect(0, 0, 238, 200, action, 0);
    const int hit = playback_cell_at(0, 0, 238, 200, action, kPlaybackPageCells, rect.x+1, rect.y+1);
    assert(hit == 0);
    assert(console.press_executor(session.playback_slot_at(action, static_cast<std::size_t>(hit)), true).ok);
    console.tick(0, false);
    assert(console.current_cue_of(76) == 1 && console.current_cue_of(1) == 0);
    assert(console.dmx_frame(1)[8] == 128);
    std::puts("ok: shared dispatcher, actual results, page/bank and fixed-page slot mapping, executor playback");
}

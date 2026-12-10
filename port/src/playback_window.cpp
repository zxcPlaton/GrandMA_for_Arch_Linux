#include "gma2port/playback_window.hpp"

namespace gma2port {

const char* playback_window_name(PlaybackWindowKind k) {
    switch (k) {
    case PlaybackWindowKind::PlaybackBig:
        return "Playback Big";
    case PlaybackWindowKind::PlaybackSmall:
        return "Playback Small";
    case PlaybackWindowKind::ActionButtons:
        return "Action Buttons";
    }
    return "";
}

const char* channel_fader_mode_name(ChannelFaderMode m) {
    switch (m) {
    case ChannelFaderMode::Auto:
        return "Channel Auto";
    case ChannelFaderMode::Forced:
        return "Channels Forced";
    case ChannelFaderMode::Never:
        return "Channels Never";
    }
    return "";
}

const char* page_source_name(PageSource p) {
    switch (p) {
    case PageSource::Floating:
        return "Floating";
    case PageSource::SelectPage:
        return "Select Page";
    }
    return "";
}

bool playback_press_runs(PlaybackWindowKind kind, const PlaybackWindowSettings& s) {
    switch (kind) {
    case PlaybackWindowKind::ActionButtons:
        // The spec's whole point about this window: with Direct Action OFF a cell is a status
        // readout and a way into settings, and pressing it must NOT start the executor. Giving it a
        // Go anyway is the "безусловный Go" the spec forbids.
        return s.direct_action;
    case PlaybackWindowKind::PlaybackBig:
    case PlaybackWindowKind::PlaybackSmall:
        // A fader window's cell has a fader and its buttons; a bare press on the cell body is not a
        // Go. The button inside the cell is what runs. Treating the cell as Go would make every
        // accidental click fire a cue.
        return false;
    }
    return false;
}

int playback_effective_page(PlaybackWindowKind kind, const PlaybackWindowSettings& s,
                            bool fader_executors, int current_page) {
    // Action Buttons are button executors, so they follow the BUTTON page.
    const PageSource src = kind == PlaybackWindowKind::ActionButtons
                               ? s.button_page_source
                               : (fader_executors ? s.fader_page_source : s.button_page_source);
    if (src == PageSource::Floating)
        return current_page; // what is displayed is what is acted on
    return kind == PlaybackWindowKind::ActionButtons || !fader_executors ? s.button_page
                                                                         : s.fader_page;
}

std::size_t playback_block_count(std::size_t count) {
    // Round UP: a partial block is still a block, and truncating would hide the show's tail.
    return (count + kExecutorBlockSize - 1) / kExecutorBlockSize;
}

PlaybackSetResult playback_set_channel_faders(PlaybackWindowKind kind, PlaybackWindowSettings& s,
                                              ChannelFaderMode m) {
    if (kind == PlaybackWindowKind::ActionButtons) {
        // No faders exist here, so a fader mode would be a setting nothing reads.
        return {false, "Action Buttons has no channel faders"};
    }
    s.channel_faders = m;
    return {true, std::string("channel faders: ") + channel_fader_mode_name(m)};
}

PlaybackSetResult playback_set_direct_action(PlaybackWindowKind kind, PlaybackWindowSettings& s,
                                             bool on) {
    if (kind != PlaybackWindowKind::ActionButtons) {
        return {false, std::string(playback_window_name(kind)) + " has no Direct Action"};
    }
    s.direct_action = on;
    return {true, std::string("Direct Action ") + (on ? "On" : "Off")};
}

} // namespace gma2port

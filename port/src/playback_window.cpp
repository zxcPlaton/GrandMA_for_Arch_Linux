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

PlaybackCellGrid playback_cell_grid(int body_w, PlaybackWindowKind kind) {
    PlaybackCellGrid g;
    g.cell_h = kind == PlaybackWindowKind::PlaybackBig
                   ? 48
                   : (kind == PlaybackWindowKind::PlaybackSmall ? 26 : 30);
    g.cols = (body_w - 8) / 74;
    if (g.cols < 1)
        g.cols = 1;
    return g;
}

PlaybackCellRect playback_cell_rect(int body_x, int body_y, int body_w, int body_h,
                                    PlaybackWindowKind kind, std::size_t index) {
    const PlaybackCellGrid g = playback_cell_grid(body_w, kind);
    const int col = static_cast<int>(index) % g.cols;
    const int row = static_cast<int>(index) / g.cols;
    // Blocks of five: a visible gap between groups, as the desk draws them. The gap is per ROW
    // (every row that begins in a later block is shifted 3 px), so all cells of one row share one
    // baseline instead of a per-item gap splitting the row.
    const int row_first = row * g.cols;
    const int block_gap = (row_first / static_cast<int>(kExecutorBlockSize)) * 3;
    const int cx = body_x + 5 + col * g.pitch_x;
    const int cy = body_y + g.top + row * g.cell_h + block_gap;
    if (cy + g.cell_h - 4 > body_y + body_h)
        return PlaybackCellRect{};
    return PlaybackCellRect{cx, cy, g.cell_w, g.cell_h - 4};
}

int playback_cell_at(int body_x, int body_y, int body_w, int body_h, PlaybackWindowKind kind,
                     std::size_t count, int px, int py) {
    // Linear over the same rects the renderer paints: count is the executor count (15), so this is
    // exact even where the block gap shifts a row and no inversion can drift from the renderer.
    for (std::size_t i = 0; i < count; ++i) {
        const PlaybackCellRect r = playback_cell_rect(body_x, body_y, body_w, body_h, kind, i);
        if (r.w <= 0)
            continue;
        if (px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h)
            return static_cast<int>(i);
    }
    return -1;
}

bool playback_cell_middle(const PlaybackCellRect& r, int px) {
    // Middle third of the cell body, as §B1 says "средняя часть Mini Executor".
    const int a = r.x + r.w / 3;
    const int b = r.x + (2 * r.w) / 3;
    return px >= a && px < b;
}

std::size_t playback_page_first(int page) {
    if (page < 1)
        page = 1;
    return playback_slot(static_cast<std::size_t>(page - 1), false, 0);
}

int playback_fader_fill(int track_h, double level) {
    if (track_h <= 0)
        return 0;
    if (level < 0.0)
        level = 0.0;
    if (level > 1.0)
        level = 1.0;
    // ROUND to nearest: 0 stays 0 and 1.0 fills the full track, with no off-by-one at the ends.
    return static_cast<int>(static_cast<double>(track_h) * level + 0.5);
}

PlaybackCellButton playback_cell_button(const PlaybackCellRect& r) {
    // The top strip of the cell: the number button. Its height is one label row, capped so a Small
    // cell still keeps most of its body as a fader.
    const int bh = std::min(14, std::max(6, r.h / 3));
    return PlaybackCellButton{r.x + 2, r.y + 2, r.w - 4, bh};
}

bool playback_cell_in_button(const PlaybackCellRect& r, int px, int py) {
    const auto b = playback_cell_button(r);
    return px >= b.x && px < b.x + b.w && py >= b.y && py < b.y + b.h;
}

PlaybackHeaderToggle playback_direct_action_rect(int body_x, int body_y, int body_w) {
    const int w = 96;
    const int h = 12;
    const int x = body_x + body_w - w - 6;
    return PlaybackHeaderToggle{x < body_x ? body_x : x, body_y + 2, w,
                               body_y + 2 + h > body_y ? h : h};
}

bool playback_direct_action_at(int body_x, int body_y, int body_w, int px, int py) {
    const auto r = playback_direct_action_rect(body_x, body_y, body_w);
    return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
}

} // namespace gma2port

#include "gma2port/console_panel.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <array>
#include <vector>

namespace gma2port {

namespace {

// The hardware key table.
//
// Reading it top to bottom gives the desk's rows: the state keys (Blind/Freeze/Preview), the
// selection keys (Fix/Select/Off), the transport (Go-/Pause/Go+), the edit keys
// (Time/Esc/Edit/Oops/Update/Clear/Store), the tool keys (Tools/Setup/Backup), and so on down to
// the numeric keypad, the trackball and the grand master.
//
// `col` is a column in a 12-wide grid, `span` how many columns the key covers. The grid is what
// makes the panel scale: at 1908 pixels the console is about 800 wide, so a single column is 66
// pixels, which is close to the 60-pixel keys of the reference desk at 1600x950.
//
// text is what the key puts into the command line. Every entry is either a word the command parser
// already understands (Fixture, Cue, Store, Clear, Go, Black, Highlight, ...) or a fragment that
// only makes sense followed by more typing (a digit, "At ", "Thru "). Nothing here invents a
// command: `Tools`, `Backup` and the screen keys are deliberately Execute with their own word so
// the response names the gap honestly instead of pretending to work.
constexpr ConsolePanel::Key K(const char* label, const char* text,
                              ConsolePanel::KeyKind kind, int row, int col, int span = 1,
                              int rowspan = 1) {
    return ConsolePanel::Key{label, text, kind, 0, row, col, span, rowspan};
}

// The size is counted by the compiler from the list itself. Writing 96 by hand while the list held
// 72 produced 24 keys with a null label: they were "empty", drew nothing, and were invisible in
// every test that only asked for a key's rect. A table whose length is a literal is a table that
// silently gains holes whenever an entry is removed.
const std::vector<ConsolePanel::Key>& table() {
    using KK = ConsolePanel::KeyKind;
    static const std::vector<ConsolePanel::Key> t = {
        // --- row 0: state keys -------------------------------------------------------
        K("Blind", "Blind", KK::Toggle, 0, 0, 1),
        K("Freeze", "Freeze", KK::Toggle, 0, 1, 1),
        K("Preview", "Preview", KK::Toggle, 0, 2, 1),
        K("Fix", "Fix ", KK::Text, 0, 4, 1),
        K("Select", "Select ", KK::Text, 0, 5, 1),
        K("Off", "Off", KK::Execute, 0, 6, 1),
        K("Temp", "Temp", KK::Execute, 0, 8, 1),
        K("Top", "Top", KK::Execute, 0, 9, 1),
        K("On", "On", KK::Execute, 0, 10, 1),

        // --- row 1: transport and the shift arrows ------------------------------------
        K("<<<", "Back ", KK::Text, 1, 0, 1),
        K("Learn", "Learn", KK::Execute, 1, 1, 1),
        K(">>>", "Forward ", KK::Text, 1, 2, 1),
        K("Go-", "Go Back", KK::Execute, 1, 4, 1),
        K("Pause", "Pause", KK::Execute, 1, 5, 1),
        K("Go+", "Go", KK::Execute, 1, 6, 1),

        // --- row 2: the edit row ------------------------------------------------------
        K("Time", "Time ", KK::Text, 2, 0, 1),
        K("Esc", "Esc", KK::Execute, 2, 1, 1),
        K("Edit", "Edit ", KK::Text, 2, 2, 1),
        K("Oops", "Oops", KK::Execute, 2, 3, 1),
        K("Update", "Update ", KK::Text, 2, 4, 1),
        K("Clear", "Clear", KK::Execute, 2, 5, 1),
        K("Store", "Store ", KK::Text, 2, 6, 1),

        // --- row 3: tools --------------------------------------------------------------
        K("Tools", "Tools", KK::Execute, 3, 0, 1),
        K("Setup", "Setup", KK::Execute, 3, 1, 1),
        K("Backup", "Backup", KK::Execute, 3, 2, 1),
        K("Assign", "Assign ", KK::Text, 3, 4, 1),
        K("Align", "Align ", KK::Text, 3, 5, 1),
        K("Help", "Help", KK::Execute, 3, 6, 1),
        K("View", "View ", KK::Text, 3, 8, 1),
        K("Effect", "Effect ", KK::Text, 3, 9, 1),
        K("Goto", "Goto ", KK::Text, 3, 10, 1),

        // --- row 4: object words, the most-pressed keys on the desk ---------------------
        K("Page", "Page ", KK::Text, 4, 0, 1),
        K("Macro", "Macro ", KK::Text, 4, 1, 1),
        K("Preset", "Preset ", KK::Text, 4, 2, 1),
        K("Sequ", "Sequence ", KK::Text, 4, 4, 1),
        K("Cue", "Cue ", KK::Text, 4, 5, 1),
        K("Exec", "Executor ", KK::Text, 4, 6, 1),
        K("Channel", "Channel ", KK::Text, 4, 8, 1),
        K("Fixture", "Fixture ", KK::Text, 4, 9, 1),
        K("Group", "Group ", KK::Text, 4, 10, 1),

        // --- row 5: visuals and the copy family ----------------------------------------
        K("Full", "Full", KK::Execute, 5, 0, 1),
        K("Highlight", "Highlight", KK::Execute, 5, 1, 2),
        K("Solo", "Solo ", KK::Text, 5, 3, 1),
        K("Delete", "Delete ", KK::Text, 5, 5, 1),
        K("Copy", "Copy ", KK::Text, 5, 6, 1),
        K("Move", "Move ", KK::Text, 5, 7, 1),
        K("B.O.", "B.O.", KK::Execute, 5, 8, 1),
        K("Backg", "Backg", KK::Execute, 5, 9, 1),

        // --- rows 6-9: the numeric keypad ----------------------------------------------
        K("7", "7", KK::Text, 6, 0, 1),
        K("8", "8", KK::Text, 6, 1, 1),
        K("9", "9", KK::Text, 6, 2, 1),
        K("Thru", "Thru ", KK::Text, 6, 3, 1),
        K("4", "4", KK::Text, 7, 0, 1),
        K("5", "5", KK::Text, 7, 1, 1),
        K("6", "6", KK::Text, 7, 2, 1),
        K("If", "If ", KK::Text, 7, 3, 1),
        K("1", "1", KK::Text, 8, 0, 1),
        K("2", "2", KK::Text, 8, 1, 1),
        K("3", "3", KK::Text, 8, 2, 1),
        K("At", " At ", KK::Text, 8, 3, 1),
        K("0", "0", KK::Text, 9, 0, 1),
        K(".", ".", KK::Text, 9, 1, 1),
        K("+", "+", KK::Text, 9, 2, 1),
        K("-", "-", KK::Text, 9, 3, 1),
        K("Please", "Please", KK::Execute, 10, 0, 4),

        // --- the navigation cluster -----------------------------------------------------
        K("Up", "Up ", KK::Text, 6, 9, 1),
        K("Down", "Down ", KK::Text, 7, 9, 1),
        K("Prev", "Prev", KK::Execute, 8, 9, 1),
        K("Next", "Next", KK::Execute, 9, 9, 1),
        K("Set", "Set ", KK::Text, 10, 8, 2),

        // --- the special controls -------------------------------------------------------
        K("TRACKBALL", "", KK::Text, 6, 5, 3, 5),
        K("GRAND MASTER", "", KK::Text, 6, 11, 1, 5),
    };
    return t;
}

constexpr int kCols = 12;
constexpr std::size_t kRows = 11;

// Row weights. The keypad rows keep a key's height close to its width, and the trackball and the
// grand master need vertical room, so they get a larger weight rather than a fixed height.
constexpr std::array<int, kRows> kRowWeights = {10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10};

int grid_left(const Rect& panel, const Theme& t) { return panel.x + t.gap; }
int grid_top(const Rect& panel, const Theme& t) { return panel.y + t.gap; }
int grid_width(const Rect& panel, const Theme& t) { return panel.w - 2 * t.gap; }
int grid_height(const Rect& panel, const Theme& t) { return panel.h - 2 * t.gap; }

int row_top(const Rect& panel, const Theme& t, int row) {
    int total = 0;
    for (int w : kRowWeights)
        total += w;
    const int gh = grid_height(panel, t);
    int acc = 0;
    for (int i = 0; i < row && i < static_cast<int>(kRowWeights.size()); ++i)
        acc += kRowWeights[static_cast<std::size_t>(i)];
    return grid_top(panel, t) + gh * acc / total;
}

int row_bottom(const Rect& panel, const Theme& t, int row) {
    int total = 0;
    for (int w : kRowWeights)
        total += w;
    const int gh = grid_height(panel, t);
    int acc = 0;
    for (int i = 0; i <= row && i < static_cast<int>(kRowWeights.size()); ++i)
        acc += kRowWeights[static_cast<std::size_t>(i)];
    return grid_top(panel, t) + gh * acc / total;
}

} // namespace

const ConsolePanel::Key* ConsolePanel::keys() { return table().data(); }
std::size_t ConsolePanel::key_count() { return table().size(); }
int ConsolePanel::row_count() { return static_cast<int>(kRows); }
int ConsolePanel::row_weight(int row) {
    if (row < 0 || row >= static_cast<int>(kRows))
        return 0;
    return kRowWeights[static_cast<std::size_t>(row)];
}

Rect ConsolePanel::console_rect(int width, int height, const Theme& t) {
    const int title = t.title_bar;
    const int cw = static_cast<int>(static_cast<double>(width) * Theme::kConsoleFraction);
    return Rect{width - cw, title, cw, height - title};
}

Rect ConsolePanel::workspace_rect(int width, int height, const Theme& t) {
    const int title = t.title_bar;
    const Rect con = console_rect(width, height, t);
    return Rect{0, title, con.x, height - title};
}

Rect ConsolePanel::key_rect(int width, int height, const Theme& t, std::size_t index) {
    const auto& t2 = table();
    if (index >= t2.size())
        return {};
    const Key& k = t2[index];
    const Rect panel = console_rect(width, height, t);
    if (panel.empty())
        return {};
    const int gw = grid_width(panel, t);
    const int col_w = gw / kCols;
    if (col_w <= 2)
        return {};
    const int x = grid_left(panel, t) + k.col * col_w;
    const int w = col_w * k.span - t.gap;
    const int y = row_top(panel, t, k.row);
    const int h = row_bottom(panel, t, k.row + k.rowspan - 1) - y - t.gap;
    if (w <= 0 || h <= 0)
        return {};
    return Rect{x, y, w, h};
}

std::size_t ConsolePanel::key_at(int width, int height, const Theme& t, int px, int py) {
    const auto& t2 = table();
    // Reverse order so a later key that overlaps an earlier one (the trackball spans several rows)
    // wins the hit test, matching the drawing order.
    for (std::size_t i = t2.size(); i-- > 0;) {
        const auto r = key_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return i;
    }
    return kNoKey;
}

bool ConsolePanel::key_is_trackball(std::size_t index) {
    const auto& t2 = table();
    return index < t2.size() && std::string(t2[index].label) == "TRACKBALL";
}

bool ConsolePanel::key_is_grand_master(std::size_t index) {
    const auto& t2 = table();
    return index < t2.size() && std::string(t2[index].label).rfind("GRAND", 0) == 0;
}

void ConsolePanel::render(Surface& s, int width, int height, const Theme& t, std::size_t pressed,
                          bool shift_layer, bool blind, bool freeze, bool highlight) {
    const Rect panel = console_rect(width, height, t);
    if (panel.empty())
        return;

    // The desk's own surface. Slightly darker than the chrome so the console reads as a separate
    // physical object bolted to the right of the screen.
    s.fill_rect(panel.x, panel.y, panel.w, panel.h, shade(t.background, 30));
    s.fill_rect(panel.x, panel.y, 3, panel.h, t.frame);

    const auto& t2 = table();
    const std::size_t trackball = [&] {
        for (std::size_t i = 0; i < t2.size(); ++i)
            if (key_is_trackball(i))
                return i;
        return kNoKey;
    }();
    const std::size_t grand = [&] {
        for (std::size_t i = 0; i < t2.size(); ++i)
            if (key_is_grand_master(i))
                return i;
        return kNoKey;
    }();

    for (std::size_t i = 0; i < t2.size(); ++i) {
        const Key& k = t2[i];
        const Rect r = key_rect(width, height, t, i);
        if (r.empty())
            continue;

        // --- the trackball ------------------------------------------------------------
        if (i == trackball) {
            const int cx = r.x + r.w / 2;
            const int cy = r.y + r.h / 2;
            const int radius = std::min(r.w, r.h) * 42 / 100;
            // A recessed socket, then the ball, then a highlight: three layers is what makes it
            // read as a sphere rather than a yellow dot.
            s.disc(static_cast<float>(cx), static_cast<float>(cy),
                   static_cast<float>(radius) + 4.0f, shade(t.background, 55));
            s.disc(static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(radius),
                   t.trackball);
            s.disc(static_cast<float>(cx) - static_cast<float>(radius) * 0.32f,
                   static_cast<float>(cy) - static_cast<float>(radius) * 0.36f,
                   static_cast<float>(radius) * 0.34f, tint(t.trackball, 62));
            stroke_text_centered(s, r.x, r.y + r.h - 12, r.w, "TRACKBALL", t.text_muted, 8);
            continue;
        }

        // --- the grand master fader ---------------------------------------------------
        if (i == grand) {
            s.rounded_rect(r.x, r.y, r.w, r.h, 4, shade(t.background, 20));
            s.rounded_frame(r.x, r.y, r.w, r.h, 4, t.frame);
            // Track down the middle, with the cap near the top: the level is a position on a
            // physical fader, so it is drawn as one.
            const int track_w = std::max(4, r.w / 3);
            const int track_x = r.x + (r.w - track_w) / 2;
            const int track_y = r.y + 16;
            const int track_h = r.h - 30;
            if (track_h > 4) {
                s.fill_rect(track_x, track_y, track_w, track_h, t.well);
                s.fill_rect(track_x, track_y, track_w, 1, t.frame);
                const int cap_h = std::max(8, r.h / 8);
                s.key_face(track_x - 3, track_y + 4, track_w + 6, cap_h, 2, t.key_top,
                           t.key_bottom, t.accent_dark);
            }
            stroke_text_centered(s, r.x, r.y + 4, r.w, "GM", t.accent, 9);
            continue;
        }

        // --- an ordinary key ----------------------------------------------------------
        const bool is_pressed = (i == pressed);
        const bool lit = is_pressed ||
                         (k.label == std::string("Blind") && blind) ||
                         (k.label == std::string("Freeze") && freeze) ||
                         (k.label == std::string("Highlight") && highlight);

        // A key is a dark rounded slab with a gold hairline and a gradient, lit from above.
        const std::uint32_t top = lit ? tint(t.key_top, 22) : t.key_top;
        const std::uint32_t bottom = lit ? tint(t.key_bottom, 8) : t.key_bottom;
        const std::uint32_t outline = lit ? t.accent : t.key_outline;
        s.key_face(r.x, r.y, r.w, r.h, Theme::kKeyRadius, top, bottom, outline,
                   lit ? 2 : 1);
        s.highlight_bar(r.x + 2, r.y + 1, r.w - 4, 1, 0xFFFFFF, 26);

        // Text, scaled to the key. The reference desk's key text is comfortably readable, which is
        // why this is a stroke font at a real size rather than 5x7 blocks.
        const int text_h = std::max(7, std::min(Theme::kKeyTextH, r.h / 3));
        const std::uint32_t label_colour = lit ? t.accent : t.key_text;
        // Alt labels for the two-layer keys, drawn small in the corner the way the desk does, so
        // the second function is discoverable without a tooltip.
        stroke_text_centered(s, r.x, r.y + (r.h - text_h) / 2, r.w, k.label, label_colour,
                             text_h);
    }

    // The layer indicator: the desk prints the active layer on its own strip, and without it a
    // second-layer key silently does something different.
    if (shift_layer) {
        stroke_text(s, panel.x + 6, panel.y + panel.h - 14, "SHIFT LAYER", t.accent, 11);
    }
}

} // namespace gma2port

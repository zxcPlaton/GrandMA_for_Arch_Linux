#include "gma2port/workspace.hpp"
#include "gma2port/console_panel.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace gma2port {

namespace {

// Vertical slices of the workspace, as fractions of its height.
//
// These are the proportions the desk uses, and they are the reason the window area gets most of
// the room: an operator watches values, not chrome. Measured against the reference capture, the
// tab strip and the layer row are each about one key high, the encoder row about two, the command
// line one, and the executor grid the bottom fifth.
constexpr double kTabRowFrac = 0.052;
constexpr double kLayerRowFrac = 0.046;
constexpr double kEncoderRowFrac = 0.105;
constexpr double kCommandFrac = 0.062;
constexpr double kExecutorFrac = 0.185;

// Padding inside the workspace, so nothing touches the window edge.
int pad(const Theme& t) { return t.gap * 2; }

int slice_top(const Rect& ws, double from_frac) {
    return ws.y + static_cast<int>(static_cast<double>(ws.h) * from_frac);
}

} // namespace

// --- tabs ---------------------------------------------------------------------------

const char* Workspace::tab_label(std::size_t i) {
    static const char* labels[kTabCount] = {"Dimmer", "Position", "Gobo",  "Color",
                                            "Beam",   "Focus",    "Control", "Shapers"};
    return i < kTabCount ? labels[i] : nullptr;
}

Rect Workspace::tab_rect(int width, int height, const Theme& t, std::size_t i) {
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (ws.empty() || i >= kTabCount)
        return {};
    const int p = pad(t);
    const int x0 = ws.x + p;
    const int y = slice_top(ws, 0) + p;
    const int h = static_cast<int>(static_cast<double>(ws.h) * kTabRowFrac) - p;
    if (h <= 2)
        return {};
    const int w_avail = ws.w - 2 * p;
    const int cw = w_avail / static_cast<int>(kTabCount);
    if (cw <= 2)
        return {};
    return Rect{x0 + static_cast<int>(i) * cw, y, cw - t.gap, h};
}

int Workspace::tab_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kTabCount; ++i) {
        const Rect r = tab_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

// --- layers -------------------------------------------------------------------------

const char* Workspace::layer_label(std::size_t i) {
    static const char* labels[kLayerCount] = {"Value Layer", "Eff.Layer", "Value", "Fade",
                                              "Delay",       "Align",     "MAtricks", "Special"};
    return i < kLayerCount ? labels[i] : nullptr;
}

Rect Workspace::layer_rect(int width, int height, const Theme& t, std::size_t i) {
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (ws.empty() || i >= kLayerCount)
        return {};
    const int p = pad(t);
    const int y = slice_top(ws, kTabRowFrac) + p / 2;
    const int h = static_cast<int>(static_cast<double>(ws.h) * kLayerRowFrac) - p;
    if (h <= 2)
        return {};
    const int w_avail = ws.w - 2 * p;
    const int cw = w_avail / static_cast<int>(kLayerCount);
    if (cw <= 2)
        return {};
    return Rect{ws.x + p + static_cast<int>(i) * cw, y, cw - t.gap, h};
}

int Workspace::layer_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kLayerCount; ++i) {
        const Rect r = layer_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

// --- encoders -----------------------------------------------------------------------

Rect Workspace::encoder_rect(int width, int height, const Theme& t, std::size_t i) {
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (ws.empty() || i >= kEncoderCount)
        return {};
    const int p = pad(t);
    const int y0 = slice_top(ws, kTabRowFrac + kLayerRowFrac) + p / 2;
    const int h = static_cast<int>(static_cast<double>(ws.h) * kEncoderRowFrac) - p;
    if (h <= 8)
        return {};
    const int w_avail = ws.w - 2 * p;
    const int cw = w_avail / static_cast<int>(kEncoderCount);
    if (cw <= 8)
        return {};
    // A knob is a circle, so its rect is square and centred in its column. A wide knob would be
    // an oval, which is not a control anyone recognises.
    const int side = std::min(cw - t.gap, h);
    const int cx = ws.x + p + static_cast<int>(i) * cw + cw / 2;
    return Rect{cx - side / 2, y0 + (h - side) / 2, side, side};
}

int Workspace::encoder_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kEncoderCount; ++i) {
        const Rect r = encoder_rect(width, height, t, i);
        if (r.empty())
            continue;
        // Circular hit test, not a rectangle: a click in the corner of a knob's bounding box is
        // not a click on the knob, and treating it as one makes the surrounding controls
        // unreachable.
        const double cx = static_cast<double>(r.x) + static_cast<double>(r.w) / 2.0;
        const double cy = static_cast<double>(r.y) + static_cast<double>(r.h) / 2.0;
        const double dx = static_cast<double>(px) - cx;
        const double dy = static_cast<double>(py) - cy;
        const double radius = static_cast<double>(r.w) / 2.0;
        if (dx * dx + dy * dy <= radius * radius)
            return static_cast<int>(i);
    }
    return -1;
}

int Workspace::encoder_direction(int width, int height, const Theme& t, int px, int py) {
    const int idx = encoder_at(width, height, t, px, py);
    if (idx < 0)
        return 0;
    const Rect r = encoder_rect(width, height, t, static_cast<std::size_t>(idx));
    return px < r.x + r.w / 2 ? -1 : 1;
}

Rect Workspace::encoder_precision_rect(int width, int height, const Theme& t, std::size_t i) {
    const Rect enc = encoder_rect(width, height, t, i);
    if (enc.empty())
        return {};
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    const int p = pad(t);
    const int w_avail = ws.w - 2 * p;
    const int cw = w_avail / static_cast<int>(kEncoderCount);
    const int bw = std::max(28, cw / 2);
    const int bh = std::max(10, static_cast<int>(static_cast<double>(ws.h) * 0.018));
    const int cx = ws.x + p + static_cast<int>(i) * cw + cw / 2;
    return Rect{cx - bw / 2, enc.y + enc.h + 2, bw, bh};
}

// --- windows ------------------------------------------------------------------------

Rect Workspace::window_area_rect(int width, int height, const Theme& t) {
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (ws.empty())
        return {};
    const int p = pad(t);
    const int y0 = slice_top(ws, kTabRowFrac + kLayerRowFrac + kEncoderRowFrac) + p / 2;
    const int y1 = slice_top(ws, 1.0 - kCommandFrac - kExecutorFrac) - p / 2;
    if (y1 <= y0)
        return {};
    return Rect{ws.x + p, y0, ws.w - 2 * p, y1 - y0};
}

Rect Workspace::window_title_rect(int width, int height, const Theme& t, std::size_t index,
                                  std::size_t count) {
    const Rect area = window_area_rect(width, height, t);
    if (area.empty() || count == 0 || index >= count)
        return {};
    // Windows are laid out in a single row of equal columns. That is the console's default screen
    // configuration and it keeps every window reachable; overlapping windows would need a
    // compositor this renderer does not have.
    const int cw = area.w / static_cast<int>(count);
    if (cw <= 4)
        return {};
    const int th = std::max(12, area.h / 14);
    return Rect{area.x + static_cast<int>(index) * cw, area.y, cw - t.gap, th};
}

Rect Workspace::window_body_rect(int width, int height, const Theme& t, std::size_t index,
                                 std::size_t count) {
    const Rect title = window_title_rect(width, height, t, index, count);
    const Rect area = window_area_rect(width, height, t);
    if (title.empty() || area.empty())
        return {};
    const int y = title.y + title.h;
    const int bottom = area.y + area.h;
    if (bottom <= y)
        return {};
    return Rect{title.x, y, title.w, bottom - y};
}

int Workspace::window_at(int width, int height, const Theme& t, std::size_t count, int px, int py) {
    for (std::size_t i = 0; i < count; ++i) {
        const Rect b = window_body_rect(width, height, t, i, count);
        if (!b.empty() && b.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

// --- command line --------------------------------------------------------------------

Rect Workspace::command_rect(int width, int height, const Theme& t) {
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (ws.empty())
        return {};
    const int p = pad(t);
    const int y0 = slice_top(ws, 1.0 - kCommandFrac - kExecutorFrac) + p / 2;
    const int y1 = slice_top(ws, 1.0 - kExecutorFrac) - p / 2;
    if (y1 <= y0)
        return {};
    return Rect{ws.x + p, y0, ws.w - 2 * p, y1 - y0};
}

// --- executors -----------------------------------------------------------------------

Rect Workspace::executor_cell_rect(int width, int height, const Theme& t, std::size_t i) {
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (ws.empty() || i >= kExecutorCells)
        return {};
    const int p = pad(t);
    const int y0 = slice_top(ws, 1.0 - kExecutorFrac) + p / 2;
    // The bottom eighth of the executor band is the row of keys under the cells.
    const int band_h = static_cast<int>(static_cast<double>(ws.h) * kExecutorFrac) - p;
    const int key_h = std::max(10, band_h / 4);
    const int cell_h = band_h - key_h - t.gap;
    if (cell_h <= 4)
        return {};
    const int w_avail = ws.w - 2 * p;
    const int cw = w_avail / static_cast<int>(kExecutorCells);
    if (cw <= 4)
        return {};
    return Rect{ws.x + p + static_cast<int>(i) * cw, y0, cw - t.gap, cell_h};
}

int Workspace::executor_cell_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kExecutorCells; ++i) {
        const Rect r = executor_cell_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

Rect Workspace::executor_key_rect(int width, int height, const Theme& t, std::size_t i,
                                  std::size_t key) {
    const Rect cell = executor_cell_rect(width, height, t, i);
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (cell.empty() || ws.empty() || key >= 2)
        return {};
    const int y = cell.y + cell.h + t.gap;
    const int band_h = static_cast<int>(static_cast<double>(ws.h) * kExecutorFrac) - pad(t);
    const int key_h = static_cast<int>(static_cast<double>(cell.y) + static_cast<double>(cell.h)
                                       + static_cast<double>(t.gap) + static_cast<double>(band_h)
                                       - static_cast<double>(cell.y)) - cell.h - t.gap;
    const int h = std::min(std::max(10, key_h), std::max(10, band_h / 4));
    const int half = cell.w / 2;
    return Rect{cell.x + static_cast<int>(key) * half, y, half - 1, h};
}


// --- drawing ------------------------------------------------------------------------

void Workspace::render(Surface& s, int width, int height, const Theme& t,
                       std::size_t active_tab, std::size_t active_layer,
                       const EncoderView* encoders, std::size_t encoder_count,
                       const std::string& command_text, const std::string& response,
                       bool response_ok, const ExecutorView* executors, std::size_t exec_count,
                       const char* const* window_titles, std::size_t window_count,
                       std::size_t focused_window) {
    const Rect ws = ConsolePanel::workspace_rect(width, height, t);
    if (ws.empty())
        return;
    s.fill_rect(ws.x, ws.y, ws.w, ws.h, t.background);

    // --- attribute tabs: green-outlined, the way the desk draws them ----------------
    for (std::size_t i = 0; i < kTabCount; ++i) {
        const Rect r = tab_rect(width, height, t, i);
        if (r.empty())
            break;
        const bool lit = (i == active_tab);
        s.key_face(r.x, r.y, r.w, r.h, 3, lit ? shade(t.tab_green, 10) : shade(t.panel_dark, 10),
                   shade(t.tab_green, 55), lit ? t.tab_green_lit : t.tab_green, lit ? 2 : 1);
        const int th = std::max(7, std::min(Theme::kLabelH, r.h - 4));
        stroke_text_centered(s, r.x, r.y + (r.h - th) / 2, r.w, tab_label(i),
                             lit ? t.text : t.text_dim, th);
    }

    // --- layer buttons -------------------------------------------------------------
    for (std::size_t i = 0; i < kLayerCount; ++i) {
        const Rect r = layer_rect(width, height, t, i);
        if (r.empty())
            break;
        const bool lit = (i == active_layer);
        s.key_face(r.x, r.y, r.w, r.h, 3, lit ? t.key_top : t.panel_dark,
                   lit ? t.key_bottom : shade(t.panel_dark, 30),
                   lit ? t.accent : t.key_outline, lit ? 2 : 1);
        const int th = std::max(6, std::min(Theme::kSmallLabelH, r.h - 3));
        stroke_text_centered(s, r.x, r.y + (r.h - th) / 2, r.w, layer_label(i),
                             lit ? t.accent : t.text_dim, th);
    }

    // --- encoders: round knobs with a value ring and a highlight -------------------
    for (std::size_t i = 0; i < kEncoderCount && i < encoder_count; ++i) {
        const Rect r = encoder_rect(width, height, t, i);
        if (r.empty())
            break;
        const float cx = static_cast<float>(r.x) + static_cast<float>(r.w) / 2.0f;
        const float cy = static_cast<float>(r.y) + static_cast<float>(r.h) / 2.0f;
        const float radius = static_cast<float>(r.w) / 2.0f;

        // Socket, body, highlight: three layers is what makes a knob read as a solid object
        // rather than a drawn circle.
        s.disc(cx, cy, radius + 2.0f, shade(t.background, 60));
        s.disc(cx, cy, radius, t.panel);
        s.disc(cx, cy, radius * 0.86f, t.panel_dark);
        s.disc(cx - radius * 0.30f, cy - radius * 0.34f, radius * 0.30f, tint(t.panel, 30));

        // The value ring: the fraction of the knob that is lit. An encoder whose position is not
        // visible is a knob you have to guess at.
        const EncoderView& ev = encoders[i];
        const int steps = 48;
        const int lit = std::max(0, std::min(steps, ev.value * steps / 255));
        for (int k = 0; k < lit; ++k) {
            const float a0 = -3.14159265f * 0.5f +
                             (3.14159265f * 2.0f) * static_cast<float>(k) /
                                 static_cast<float>(steps);
            const float a1 = a0 + (3.14159265f * 2.0f) / static_cast<float>(steps);
            const float rr = radius * 0.96f;
            s.thick_line(cx + std::cos(a0) * rr, cy + std::sin(a0) * rr,
                         cx + std::cos(a1) * rr, cy + std::sin(a1) * rr, 2.5f, t.accent);
        }

        // Attribute name above, precision below.
        const int th = std::max(7, std::min(Theme::kLabelH, r.h / 4));
        const std::string name = ev.attribute != nullptr ? ev.attribute : "";
        stroke_text_centered(s, r.x - 20, r.y - th - 2, r.w + 40, name, t.accent, th);
        const Rect pr = encoder_precision_rect(width, height, t, i);
        if (!pr.empty()) {
            static const char* prec[3] = {"Normal", "Fine", "Ultra"};
            const int pth = std::max(6, std::min(Theme::kSmallLabelH, pr.h - 1));
            s.key_face(pr.x, pr.y, pr.w, pr.h, 2, t.panel_dark, shade(t.panel_dark, 35),
                       ev.precision > 0 ? t.accent : t.key_outline, 1);
            stroke_text_centered(s, pr.x, pr.y + (pr.h - pth) / 2, pr.w, prec[ev.precision],
                                 ev.precision > 0 ? t.accent : t.text_dim, pth);
        }
        const std::string val = std::to_string(ev.value);
        stroke_text_centered(s, r.x - 10, r.y + r.h + 2, r.w + 20, val, t.text_dim,
                             std::max(6, Theme::kSmallLabelH));
    }

    // --- the window area: real windows with blue titles ---------------------------
    const std::size_t count = window_count;
    for (std::size_t i = 0; i < count; ++i) {
        const Rect title = window_title_rect(width, height, t, i, count);
        const Rect body = window_body_rect(width, height, t, i, count);
        if (title.empty() || body.empty())
            continue;
        const bool focused = (i == focused_window);
        // Blue title bars are the console's working-window signature, and the focused one is
        // lighter so an operator can tell which window a command acts on.
        s.fill_rect(title.x, title.y, title.w, title.h,
                    focused ? tint(t.title_blue, 18) : t.title_blue);
        s.frame_rect(title.x, title.y, title.w, title.h, focused ? t.accent : t.frame);
        const int th = std::max(7, std::min(Theme::kLabelH, title.h - 3));
        const char* nm = (window_titles != nullptr && window_titles[i] != nullptr)
                             ? window_titles[i]
                             : "";
        stroke_text(s, title.x + 4, title.y + (title.h - th) / 2, nm,
                    focused ? t.text : t.title_blue_text, th);
        // The body is a black hole the caller fills with its own content. Drawing a placeholder
        // here would be the fake the user explicitly rejected.
        s.fill_rect(body.x, body.y, body.w, body.h, t.well);
        s.frame_rect(body.x, body.y, body.w, body.h, t.frame);
    }

    // --- the command line: teal field, the desk's primary input -------------------
    const Rect cmd = command_rect(width, height, t);
    if (!cmd.empty()) {
        s.gradient_rect(cmd.x, cmd.y, cmd.w, cmd.h, tint(t.command_teal, 10),
                        shade(t.command_teal, 40));
        s.frame_rect(cmd.x, cmd.y, cmd.w, cmd.h, t.accent_dark);
        const int th = std::max(8, std::min(Theme::kLabelH, cmd.h - 6));
        const int ty = cmd.y + (cmd.h - th) / 2;
        // The response is drawn on the right of the field, coloured by success. Putting it in the
        // same line as the typing is how the desk does it, and it keeps the operator's eyes in one
        // place instead of scanning for a separate message area.
        if (!response.empty()) {
            const int rw = stroke_text_width(response, th);
            if (rw < cmd.w / 2)
                stroke_text(s, cmd.x + cmd.w - rw - 6, ty, response,
                            response_ok ? t.ok : t.warn, th);
        }
        if (!command_text.empty())
            stroke_text(s, cmd.x + 6, ty, command_text, t.command_text, th);
        else
            stroke_text(s, cmd.x + 6, ty, "Please", t.text_muted, th);
    }

    // --- the executor grid: numbered cells, then their keys ----------------------
    for (std::size_t i = 0; i < kExecutorCells && i < exec_count; ++i) {
        const Rect r = executor_cell_rect(width, height, t, i);
        if (r.empty())
            break;
        const ExecutorView& ev = executors[i];
        s.key_face(r.x, r.y, r.w, r.h, 3, ev.running ? t.gold_face : shade(t.panel_dark, 20),
                   shade(t.panel_dark, 40), ev.running ? t.accent : t.frame,
                   ev.running ? 2 : 1);
        const int nh = std::max(7, std::min(14, r.h / 3));
        stroke_text(s, r.x + 4, r.y + 3, ev.number != nullptr ? ev.number : "", t.accent, nh);
        // Sequence name, truncated to the cell rather than overflowing into its neighbour.
        const int lh = std::max(6, std::min(11, r.h / 4));
        std::string label = ev.label != nullptr ? ev.label : "";
        while (!label.empty() && stroke_text_width(label, lh) > r.w - 8)
            label.pop_back();
        stroke_text(s, r.x + 4, r.y + 3 + nh + 2, label, ev.running ? t.text : t.text_dim, lh);
        // Level as a bar across the bottom: a number alone does not show a fader position.
        const int bar_h = std::max(4, r.h / 6);
        const int bar_y = r.y + r.h - bar_h - 3;
        s.fill_rect(r.x + 3, bar_y, r.w - 6, bar_h, t.well);
        const int fill = (r.w - 6) * std::max(0, std::min(100, ev.level)) / 100;
        s.fill_rect(r.x + 3, bar_y, fill, bar_h, t.accent);

        // The two keys under each cell.
        static const char* keynames[2] = {"GO", "OFF"};
        for (std::size_t k = 0; k < 2; ++k) {
            const Rect kr = executor_key_rect(width, height, t, i, k);
            if (kr.empty())
                continue;
            s.key_face(kr.x, kr.y, kr.w, kr.h, 2, t.key_top, t.key_bottom, t.key_outline, 1);
            const int kth = std::max(6, std::min(10, kr.h - 3));
            stroke_text_centered(s, kr.x, kr.y + (kr.h - kth) / 2, kr.w, keynames[k],
                                 t.key_text, kth);
        }
    }
}

} // namespace gma2port

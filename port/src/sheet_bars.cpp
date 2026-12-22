#include "gma2port/sheet_bars.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "gma2port/filters.hpp"
#include "gma2port/font.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/workspace.hpp"

namespace gma2port {

namespace {

enum class RowKind { Preset, Mask, Layer, MultiHeader, MultiPreset, MultiMask };
struct Row {
    RowKind kind;
    int y = 0;
};

int window_type_fixture() { return static_cast<int>(SessionState::WindowType::FixtureSheet); }
int window_type_channel() { return static_cast<int>(SessionState::WindowType::ChannelSheet); }

bool is_sheet_window(int window_type) {
    return window_type == window_type_fixture() || window_type == window_type_channel();
}

std::vector<Row> rows_of(const SessionState& session, int top) {
    std::vector<Row> rows;
    int y = top;
    if (session.multi_control) {
        rows.push_back(Row{RowKind::MultiHeader, y});
        y += kSheetBarRowH;
        switch (session.multi_control_section) {
        case 0:
            rows.push_back(Row{RowKind::Layer, y});
            break;
        case 1:
            rows.push_back(Row{RowKind::MultiPreset, y});
            break;
        default:
            rows.push_back(Row{RowKind::MultiMask, y});
            break;
        }
        return rows;
    }
    if (session.preset_control) {
        rows.push_back(Row{RowKind::Preset, y});
        y += kSheetBarRowH;
    }
    if (session.mask_control)
        rows.push_back(Row{RowKind::Mask, y});
    return rows;
}

std::vector<std::string> labels_of(RowKind kind, const SessionState& session,
                                   const ShowSummary& show) {
    std::vector<std::string> out;
    switch (kind) {
    case RowKind::Preset:
    case RowKind::MultiPreset:
        out = show.preset_type_names;
        break;
    case RowKind::Mask:
    case RowKind::MultiMask:
        for (const auto& f : show.filters)
            out.push_back(f.name);
        break;
    case RowKind::Layer:
        for (std::size_t i = 0; i < Workspace::kLayerCount; ++i)
            out.push_back(Workspace::layer_label(i));
        break;
    case RowKind::MultiHeader:
        out = {"Layer", "Preset", "Mask"};
        break;
    }
    (void)session;
    return out;
}

int cell_x(int x, int w, int count, int i) {
    if (count <= 0)
        return x;
    return x + (w * i) / count;
}

int selected_index(RowKind kind, const SessionState& session) {
    switch (kind) {
    case RowKind::Preset:
    case RowKind::MultiPreset:
        return session.active_preset_type;
    case RowKind::Mask:
    case RowKind::MultiMask: {
        // No separate index is stored: the selected mask IS mask_filter_name.
        return -2; // looked up against the filter list below
    }
    case RowKind::Layer:
        return static_cast<int>(session.active_value_layer);
    case RowKind::MultiHeader:
        return session.multi_control_section;
    }
    return -1;
}

} // namespace

bool apply_sheet_bar_hit(SessionState& session, const ShowSummary& show, int window_type,
                         const SheetBarHit& hit, std::string& message) {
    message.clear();
    if (!is_sheet_window(window_type) || hit.index < 0)
        return false;
    switch (hit.kind) {
    case SheetBarKind::NoCell:
        return false;
    case SheetBarKind::PresetType: {
        if (static_cast<std::size_t>(hit.index) >= show.preset_type_names.size())
            return false;
        const std::string& name = show.preset_type_names[static_cast<std::size_t>(hit.index)];
        // Type 1 ("Dimmer") is the first attribute tab (0), type 8 ("Shapers") is tab 7. Type 0
        // ("All") selects every type and leaves the current tab, type 9+ ("Video", ...) has no
        // attribute group in this port and refuses by name instead of pretending.
        if (hit.index >= 1 && hit.index <= static_cast<int>(Workspace::kTabCount)) {
            session.active_preset_type = hit.index;
            session.active_attribute_tab = static_cast<std::size_t>(hit.index - 1);
            message = "Preset type: " + name;
            return true;
        }
        if (hit.index == 0) {
            session.active_preset_type = 0;
            message = "Preset type: All";
            return true;
        }
        message = name + ": this preset type has no attribute group in this port";
        return false;
    }
    case SheetBarKind::Mask: {
        if (static_cast<std::size_t>(hit.index) >= show.filters.size())
            return false;
        const auto& f = show.filters[static_cast<std::size_t>(hit.index)];
        const auto gap = filter_application_gap(f);
        if (!gap.empty()) {
          // The mask cannot be applied (its bitmask was not readable). Writing the name anyway
          // replaced the previous WORKING mask with one the rows ignore, so the sheet silently
          // stopped filtering (audit R2 §P1 Mask Control). Keep the old name and refuse by voice.
          message = "Mask: " + f.name + " refused (" + gap + "); keeping " +
                    (session.mask_filter_name.empty() ? std::string("none")
                                                      : session.mask_filter_name);
          return false;
        }
        session.mask_filter_name = f.name;
        message = "Mask: " + f.name;
        return true;
    }
    case SheetBarKind::Layer: {
        if (hit.index >= static_cast<int>(Workspace::kLayerCount))
            return false;
        session.active_value_layer = static_cast<std::size_t>(hit.index);
        message = std::string("Layer: ") + Workspace::layer_label(
                                        static_cast<std::size_t>(hit.index));
        return true;
    }
    case SheetBarKind::MultiSection:
        if (hit.index > 2)
            return false;
        session.multi_control_section = hit.index;
        message = hit.index == 0 ? "Multi Control: Layer"
                  : hit.index == 1 ? "Multi Control: Preset"
                                   : "Multi Control: Mask";
        return true;
    }
    return false;
}

int sheet_bars_height(const SessionState& session, int window_type) {
    if (!is_sheet_window(window_type))
        return 0;
    if (session.multi_control)
        return 2 * kSheetBarRowH;
    int rows = 0;
    if (session.preset_control)
        ++rows;
    if (session.mask_control)
        ++rows;
    return rows * kSheetBarRowH;
}

SheetBarHit sheet_bar_at(const SessionState& session, const ShowSummary& show, int window_type,
                         int x, int y, int w, int h, int px, int py) {
    if (!is_sheet_window(window_type))
        return {};
    const int bar_h = sheet_bars_height(session, window_type);
    if (bar_h <= 0 || h <= bar_h)
        return {};
    const int top = y + h - bar_h;
    if (py < top || py >= y + h || px < x || px >= x + w)
        return {};
    for (const auto& row : rows_of(session, top)) {
        if (py < row.y || py >= row.y + kSheetBarRowH)
            continue;
        const auto labels = labels_of(row.kind, session, show);
        const int n = static_cast<int>(labels.size());
        if (n <= 0)
            return {};
        int idx = 0;
        for (int i = 0; i < n; ++i)
            if (px >= cell_x(x, w, n, i) && px < cell_x(x, w, n, i + 1)) {
                idx = i;
                break;
            }
        switch (row.kind) {
        case RowKind::Preset:
        case RowKind::MultiPreset:
            return {SheetBarKind::PresetType, idx};
        case RowKind::Mask:
        case RowKind::MultiMask:
            return {SheetBarKind::Mask, idx};
        case RowKind::Layer:
            return {SheetBarKind::Layer, idx};
        case RowKind::MultiHeader:
            return {SheetBarKind::MultiSection, idx};
        }
    }
    return {};
}

void draw_sheet_bars(Surface& s, const Theme& t, const SessionState& session,
                     const ShowSummary& show, int window_type, int x, int y, int w, int h) {
    const int bar_h = sheet_bars_height(session, window_type);
    if (!is_sheet_window(window_type) || bar_h <= 0 || h <= bar_h)
        return;
    const int top = y + h - bar_h;
    for (const auto& row : rows_of(session, top)) {
        const auto labels = labels_of(row.kind, session, show);
        const int n = static_cast<int>(labels.size());
        s.fill_rect(x, row.y, w, kSheetBarRowH, t.panel_dark);
        s.fill_rect(x, row.y, w, 1, t.frame);
        if (n == 0) {
            s.stroke_text_line(x + 4, row.y + 4, "(none)", t.text_dim, 9);
            continue;
        }
        const int sel = selected_index(row.kind, session);
        for (int i = 0; i < n; ++i) {
            const int cx = cell_x(x, w, n, i);
            const int cw = cell_x(x, w, n, i + 1) - cx;
            if (cw <= 1)
                break;
            bool on = false;
            if (row.kind == RowKind::Mask || row.kind == RowKind::MultiMask) {
                const std::string& name = labels[static_cast<std::size_t>(i)];
                for (const auto& f : show.filters)
                    if (f.name == name && f.name == session.mask_filter_name)
                        on = true;
            } else {
                on = i == sel;
            }
            s.fill_rect(cx + 1, row.y + 1, cw - 2, kSheetBarRowH - 2,
                        on ? t.tab_selected : t.key_face);
            s.frame_rect(cx + 1, row.y + 1, cw - 2, kSheetBarRowH - 2, t.key_outline);
            // Shrink the text until it fits its cell; never spill into the neighbour.
            int fh = 9;
            while (fh > 6 && stroke_text_width(labels[static_cast<std::size_t>(i)], fh) > cw - 4)
                --fh;
            std::string shown = labels[static_cast<std::size_t>(i)];
            if (stroke_text_width(shown, fh) > cw - 4 && shown.size() > 3) {
                // Truncate with a dot rather than drawing over the next cell.
                while (shown.size() > 1 && stroke_text_width(shown + ".", fh) > cw - 4)
                    shown.pop_back();
                shown += ".";
            }
            s.stroke_text_line(cx + 2, row.y + 4, shown, on ? t.text : t.text_dim, fh);
        }
    }
}

} // namespace gma2port

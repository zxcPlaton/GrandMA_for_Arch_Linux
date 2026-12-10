#include "gma2port/masters.hpp"

#include <algorithm>

namespace gma2port {

const char* master_kind_name(MasterKind k) {
    switch (k) {
    case MasterKind::Grand:
        return "Grand Master";
    case MasterKind::Speed:
        return "Speed Master";
    case MasterKind::Rate:
        return "Rate Master";
    case MasterKind::Playback:
        return "Playback Master";
    case MasterKind::Group:
        return "Group Master";
    }
    return "";
}

MasterKind master_kind_at(std::size_t i) {
    switch (i) {
    case 0:
        return MasterKind::Grand;
    case 1:
        return MasterKind::Speed;
    case 2:
        return MasterKind::Rate;
    case 3:
        return MasterKind::Playback;
    case 4:
        return MasterKind::Group;
    default:
        return MasterKind::Grand;
    }
}

std::vector<MasterRow> master_rows(const Console& console) {
    std::vector<MasterRow> rows;
    rows.reserve(kMasterKindCount);

    // Grand master: genuinely implemented, scales cue output before the sink.
    {
        MasterRow r;
        r.kind = MasterKind::Grand;
        r.label = "Grand Master";
        r.value = console.master();
        r.available = true;
        r.writable = true;
        rows.push_back(r);
    }
    // Speed master: the effect clock multiplier, also real.
    {
        MasterRow r;
        r.kind = MasterKind::Speed;
        r.label = "Speed Master";
        r.value = console.effect_speed();
        r.available = true;
        r.writable = true;
        rows.push_back(r);
    }
    // Rate, playback and group masters have no backend in this port. They are listed so the screen
    // matches the documented set of master TYPES, but marked unavailable: the renderer dims them and
    // draws no fader, because a fader at a made-up 100% is exactly the lie this project refuses.
    for (MasterKind k : {MasterKind::Rate, MasterKind::Playback, MasterKind::Group}) {
        MasterRow r;
        r.kind = k;
        r.label = master_kind_name(k);
        r.value = 0.0;
        r.available = false;
        r.writable = false;
        rows.push_back(r);
    }
    return rows;
}

bool set_master_row(Console& console, const MasterRow& row, double value) {
    if (!row.writable || !row.available)
        return false;
    const double clamped = std::max(0.0, std::min(1.0, value));
    switch (row.kind) {
    case MasterKind::Grand:
        console.set_master(clamped);
        return true;
    case MasterKind::Speed: {
        // The console refuses a zero speed (holding an effect still is a separate feature), so report
        // that honestly rather than claiming the change took.
        if (clamped <= 0.0)
            return false;
        console.set_effect_speed(clamped);
        return true;
    }
    case MasterKind::Rate:
    case MasterKind::Playback:
    case MasterKind::Group:
        return false;
    }
    return false;
}
MastersLayout masters_layout(int panel_x, int panel_y, int panel_w, int panel_h) {
    MastersLayout l;
    // These are the numbers the renderer used inline before this existed. Keeping them identical is
    // the point: a click and a drawn bar must not disagree about where the fader is.
    l.label_x = panel_x + 16;
    l.rows_top = panel_y + 34;
    l.row_h = 20;
    l.bar_x = panel_x + 16 + 150; // the bar starts 150px right of the label
    l.bar_w = panel_w - 160;
    l.bar_h = 8;
    const int usable = panel_y + panel_h - 14 - l.rows_top;
    l.max_rows = usable <= 0 ? 0 : usable / l.row_h;
    return l;
}

int master_row_at_point(const MastersLayout& layout, int panel_y, int px, int py) {
    if (py < layout.rows_top)
        return -1;
    const int row = (py - layout.rows_top) / layout.row_h;
    if (row < 0 || row >= layout.max_rows)
        return -1;
    static_cast<void>(panel_y);
    static_cast<void>(px); // the whole row width is the fader's target
    return row;
}

double master_value_at_point(const MastersLayout& layout, int px) {
    if (layout.bar_w <= 0)
        return 0.0;
    const double rel = static_cast<double>(px - layout.bar_x) / static_cast<double>(layout.bar_w);
    // Clamped, so a click past either end means full or off rather than an out-of-range level.
    if (rel < 0.0)
        return 0.0;
    if (rel > 1.0)
        return 1.0;
    return rel;
}

} // namespace gma2port

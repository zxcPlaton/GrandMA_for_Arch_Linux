#pragma once
// The Masters screen (§E): the documented master types, each showing a REAL value from the backend.
//
// The spec lists five kinds:
//   Grand Masters, Speed Masters, Rate Masters, Playback Masters, Group Masters
//
// and insists "Фейдеры должны отражать реальные значения" and "Изменение фейдера меняет
// соответствующий master в backend."
//
// So this type only ever reports a master whose value the console can actually supply. A kind with no
// backend support is marked unavailable rather than drawn at a plausible 100%: a masters screen full
// of invented faders is worse than no screen, because an operator would trust it.
#include "gma2port/console.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace gma2port {

enum class MasterKind { Grand, Speed, Rate, Playback, Group };
constexpr std::size_t kMasterKindCount = 5;

const char* master_kind_name(MasterKind k);
MasterKind master_kind_at(std::size_t i);

// One row of the Masters screen.
struct MasterRow {
    MasterKind kind = MasterKind::Grand;
    std::string label;    // "Grand Master", "Speed Master", "Group 3" ...
    double value = 1.0;   // 0..1, the real backend value
    bool available = false; // false: this port has no backend for it
    bool writable = false;  // false: shown but not settable
};

// Builds the rows from the console's real state.
//
// Grand master and speed master are genuinely implemented, so they come back available and writable
// with their real values. Rate, playback and group masters have no backend in this port: they are
// listed (so the screen matches the documented set) but marked unavailable, which the renderer shows
// as a dimmed row rather than a fader that would lie.
std::vector<MasterRow> master_rows(const Console& console);

// Applies a fader change for a row. Returns false when the row is not writable, so a caller cannot
// silently believe a master moved. A speed of 0 is refused by the console itself and reported as
// false here too.
bool set_master_row(Console& console, const MasterRow& row, double value);

// ---- Masters screen row geometry (§E) -------------------------------------------------------
//
// The faders are drawn at fixed vertical steps and the bar starts at a fixed offset, so a click must
// use the SAME numbers or it grabs the wrong master -- which on Grand Master means blacking the rig
// while aiming at Speed. Both the renderer and the click handler call this.
struct MastersLayout {
    int label_x = 0;
    int rows_top = 0;
    int row_h = 20;
    int bar_x = 0; // left edge of the fader bar
    int bar_w = 0;
    int bar_h = 8;
    int max_rows = 0;
};
MastersLayout masters_layout(int panel_x, int panel_y, int panel_w, int panel_h);

// Which row a point hits, or -1. A point on the label or the bar of a row hits THAT row: the whole
// row is the fader's target, so a user does not have to hit an 8-pixel bar exactly.
int master_row_at_point(const MastersLayout& layout, int panel_y, int px, int py);

// The value a point on the bar means, 0..1, clamped. Clicking at the left edge is 0 and the right
// edge is 1, so the fader goes where the pointer is rather than by a fixed step.
double master_value_at_point(const MastersLayout& layout, int px);

} // namespace gma2port

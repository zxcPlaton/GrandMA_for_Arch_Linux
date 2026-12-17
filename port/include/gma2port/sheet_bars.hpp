#pragma once
// Bottom control bars of the Fixture and Channel sheets.
//
// The desk's Sheet Options → Tools tab carries three bars that live inside the sheet body:
//   * Preset Control   -- selects a preset type (changes the encoder toolbar / attribute group)
//   * Mask Control     -- selects one of the show's masks (the same DB_FILTER list Select Mask uses)
//   * Multi Control    -- combines Layer, Preset and Mask into one bar with three expanding buttons,
//                         and while it is ON the three separate bars are hidden (manual:
//                         key_of_sheet_options_tools.html).
//
// Geometry and hit-testing live here so the renderer (ui.cpp) and the click handler (main.cpp)
// cannot disagree about which cell a press lands on. The bars are drawn only for Fixture and
// Channel sheets; Setup/Patch/Cue/DMX do not carry them.
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <cstddef>

namespace gma2port {

class Ui; // forward: SessionState lives in ui.hpp; functions are cluster-only and take it by ref

struct SessionState;
struct ShowSummary;

// One row is 18 px high; Multi Control needs a header row plus the active section row.
constexpr int kSheetBarRowH = 18;

// How many pixels the bars take from the bottom of a Fixture/Channel sheet. `window_type` is the
// SessionState::WindowType value (1 Fixture, 2 Channel). Other windows get 0.
int sheet_bars_height(const SessionState& session, int window_type);

enum class SheetBarKind {
    NoCell,
    PresetType,   // index into ShowSummary::preset_type_names
    Mask,         // index into ShowSummary::filters
    Layer,        // index into Workspace layers
    MultiSection, // header button 0 Layer, 1 Preset, 2 Mask
};

struct SheetBarHit {
    SheetBarKind kind = SheetBarKind::NoCell;
    int index = -1;
};

// Resolves a point inside the sheet body `[x, x+w) x [y, y+h)` to a bar cell. The bars occupy the
// bottom `sheet_bars_height(...)` pixels of the body.
SheetBarHit sheet_bar_at(const SessionState& session, const ShowSummary& show, int window_type,
                         int x, int y, int w, int h, int px, int py);

// Applies a bar click to the session. One function the live window and the tests both call, so a
// painted cell and the state it changes cannot drift apart. Returns true when the click changed
// state; `message` carries the operator-facing outcome (and the refusal reason when it returns
// false for a known cell).
bool apply_sheet_bar_hit(SessionState& session, const ShowSummary& show, int window_type,
                         const SheetBarHit& hit, std::string& message);

// Paints the bars at the bottom of a sheet body.
// Paints the bars at the bottom of a sheet body. `x,y,w,h` is the full body rectangle; the caller
// has already shrunk its content area by sheet_bars_height().
void draw_sheet_bars(Surface& s, const Theme& t, const SessionState& session,
                     const ShowSummary& show, int window_type, int x, int y, int w, int h);

} // namespace gma2port

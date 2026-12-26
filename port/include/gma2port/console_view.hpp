// The ONE drawing of the console screen.
//
// This exists because there were two. The live X11 window called a local
// `draw_console_layout()` in main.cpp, while the offscreen screenshot tool called
// `Ui::render()` -- an older, different dashboard. The audit measured the two apart:
// 78.17% of pixels differed at the same size and state (FIX-12). Every "pixel proof"
// taken offscreen was therefore evidence about a screen the user never sees.
//
// Both entry points now call this function with the same state, size and theme, so an
// offscreen image is a statement about the live window rather than about a sibling
// renderer. There is deliberately no second copy: a duplicated renderer is exactly how
// the two diverged in the first place.
#ifndef GMA2PORT_CONSOLE_VIEW_HPP
#define GMA2PORT_CONSOLE_VIEW_HPP

#include <cstddef>
#include <string>

#include "gma2port/browser.hpp"
#include "gma2port/show_summary.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/window_layout.hpp"

namespace gma2port {

// How many windows are drawn at once. The renderer, the options-ball hit test and the
// dialog hit test MUST share this number: walking all six cells once made the renderer
// draw 3 slots while a hit test believed there were 6, and the dialog's own tabs then
// landed "outside" it and closed it.
constexpr std::size_t kVisibleWindows = SessionState::kWindowCells;

// Index of a cell among the VISIBLE slots, or SessionState::kNoWindow when the cell is
// empty or beyond the cap.
std::size_t visible_slot_of(const SessionState& session, std::size_t cell);

// Number of visible windows, capped exactly as the renderer caps them.
std::size_t visible_window_count(const SessionState& session);

// Shared exact encoder/command presentation for physical console and embedded bars.
[[nodiscard]] ControlWindowContext make_control_context(const SessionState&,std::string_view command_text,std::size_t active_tab,std::size_t active_layer);

// Paints the whole console: title bar, tabs, attribute bar, encoders, windows, command
// line, executor grid, the physical console and any open dialog.
//
// `focused_window` is an index into the VISIBLE slots, not into `session.windows`.
// `window_frames` may be null, in which case the even grid is used; passing the layout
// makes windows draw where the user actually dragged them, which is what the live
// window does and what an offscreen check has to match.
void draw_console_layout(Surface& s, Ui& ui, const ShowSummary& summary, const Browser& browser,
                         const SessionState& session, const std::string& command_text,
                         std::size_t focused_window, std::size_t active_tab,
                         std::size_t active_layer,
                         const WindowLayout* window_frames = nullptr, bool show_layers = true);

// FIX-27/28: reference-matched chrome is opt-in, and it must be applied by ONE function so the
// live window and the offscreen probe agree about which bands exist. A vendor-neutral environment
// switch rather than a new command keyword: nothing in the specification defines a command for
// this, and inventing one would put an undocumented word in the parser.
//
// Default (unset) keeps the diagnostic footer and the internal title band, as the audit requires.
void apply_chrome_mode_from_env(Theme& t);

} // namespace gma2port

#endif

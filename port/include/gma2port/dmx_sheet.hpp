// DMX Sheet display options (A5).
//
// The spec lists concrete display switches for this window, and each one is a RULE about what a cell
// shows, not a cosmetic toggle:
//
//   Show Additional    four variants: only values / IDs / attributes / address
//   DMX Readout Absolute   addresses as a bare absolute number, or as Universe:Address
//   Show Only Selected     limit the grid to the universes the selection is patched in
//
// They live here rather than inside the drawing code because the renderer and any hit test must read
// ONE decision. A switch that changed the picture but not the model (or the reverse) is how this port
// ended up with buttons that paint where nothing answers.
#ifndef GMA2PORT_DMX_SHEET_HPP
#define GMA2PORT_DMX_SHEET_HPP

#include <cstddef>
#include <string>

namespace gma2port {

// What a DMX cell shows besides its level. The spec's four variants, in its own order.
enum class DmxAdditional { OnlyValues, Ids, Attributes, ShowAddress };
constexpr std::size_t kDmxAdditionalCount = 4;
const char* dmx_additional_name(DmxAdditional a);

// The text a cell shows for `channel` (1-based, within `universe`) at `value`.
//
// `attribute` is the attribute name driving that channel, empty when unknown -- an unknown attribute
// is left blank rather than filled with an invented one. `fixture` is the fixture number patched
// there, 0 when nothing is patched, for the same reason.
//
// `absolute` selects the address format: bare absolute channel number (universe 1 channel 5 -> "5"),
// or the desk's Universe:Address form ("1.5").
[[nodiscard]] std::string dmx_cell_text(DmxAdditional additional, int universe, int channel, int value,
                                        const std::string& attribute, int fixture, bool absolute);

// Whether a universe belongs in the grid when Show Only Selected is on.
//
// True when the selection is empty -- an empty selection is not a filter that hides everything, it is
// simply nothing to filter by, and a blank grid would look like a patch failure.
[[nodiscard]] bool dmx_universe_visible(bool only_selected, bool has_selection,
                                        bool universe_has_selected_fixture);

// Programmer Colors (A5): whether a DMX cell is painted in the programmer's colour, i.e. whether this
// channel currently holds a value the programmer put there. A RULE about a cell's colour, not a tint:
// with it on, a programmed cell is visibly distinct from one an executor is driving.
[[nodiscard]] bool dmx_cell_uses_programmer_colour(bool programmer_colors, bool programmer_owns);

} // namespace gma2port

#endif

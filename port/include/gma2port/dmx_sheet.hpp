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

#include "gma2port/readout.hpp"
#include <cstddef>
#include <cstdint>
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
                                        const std::string& attribute, int fixture, bool absolute,
                                        Readout readout = Readout::Decimal);

class PatchTable;
struct PatchEntry;
class Programmer;

// Both sheets use the same physical attribute label, including explicit fine
// offsets and blank reserved channels. Offset is zero-based within entry.
[[nodiscard]] std::string patched_channel_attribute(const PatchTable& patch,
                                                    const PatchEntry& entry, int offset);

// Actual patch metadata and active manual contribution at a physical address.
// IDs are the stored public IDs, not the port's dense internal fixture key.
// An unresolved attribute/ID stays empty (zero); never infer one from an address.
struct DmxCellMetadata {
    std::uint32_t fixture_id = 0;
    std::uint32_t channel_id = 0;
    std::string fixture_name;
    std::string attribute;
    bool programmer_owns = false;
};

[[nodiscard]] DmxCellMetadata dmx_cell_metadata(const PatchTable& patch,
                                               const Programmer* programmer,
                                               int universe, int channel);
[[nodiscard]] std::string dmx_cell_text(DmxAdditional additional, int universe, int channel, int value,
                                        const DmxCellMetadata& metadata, bool absolute,
                                        Readout readout = Readout::Decimal);

// Show Only Selected uses the programmer's namespace: Fixture IDs are internal
// patch keys; raw Channel addresses are U1, not fixture keys or absolute DMX.
[[nodiscard]] bool dmx_universe_has_selection(const PatchTable& patch,
                                               const Programmer& programmer, int universe);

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

// §A5 Tools ScrollBar vertical: the DMX grid is a fixed 512-channel wall and does not fit most
// window heights. ONE geometry for drawing, hit-testing and the scrollbar, so the bar and the cells
// agree about how many rows exist and how many are visible.
struct DmxGrid {
  int cols = 8;         // columns actually drawn (clamped to the panel width)
  int cell_w = 0;       // px per cell
  int cell_h = 16;      // px per cell (font_h + 4, old fixed value at 12)
  int visible_rows = 0; // rows that fit in the panel height below the header
  int total_rows = 0;   // ceil(512 / cols)
};

// `panel_w`/`panel_h` are the DMX monitor's (window-body-relative) width and height. Grid starts at
// y + 20 (header strip). Same clamps dmx_cell_rect() uses.
[[nodiscard]] DmxGrid dmx_grid_metrics(int panel_w, int panel_h, int columns, int font_h);

} // namespace gma2port

#endif

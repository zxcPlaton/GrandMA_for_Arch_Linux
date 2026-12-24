#include "gma2port/dmx_sheet.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/programmer.hpp"
#include <algorithm>


namespace gma2port {

const char* dmx_additional_name(DmxAdditional a) {
  switch (a) {
  case DmxAdditional::OnlyValues:
    return "Show only Values";
  case DmxAdditional::Ids:
    return "Show IDs";
  case DmxAdditional::Attributes:
    return "Show Attributes";
  case DmxAdditional::ShowAddress:
    return "Show Address";
  }
  return "";
}

std::string dmx_cell_text(DmxAdditional additional, int universe, int channel, int value,
                          const std::string& attribute, int fixture, bool absolute,
                          Readout readout) {
  // The address in whichever form the readout switch asks for. Absolute is the bare channel number
  // across all universes (universe 2 channel 5 on a 512-channel protocol is 517); the default form is
  // the desk's Universe:Address.
  const auto address = [&]() {
    if (absolute)
      return std::to_string((universe - 1) * 512 + channel);
    return std::to_string(universe) + "." + std::to_string(channel);
  };

  switch (additional) {
  case DmxAdditional::OnlyValues:
    // §A5 Display Readout: the manual lists Readout for Channel, DMX, Fixture, Content and Tracking
    // sheets. The cell value is an 8-bit DMX byte, exactly what readout_text() formats; the default
    // Decimal keeps the previous bare number.
    return readout_text(readout, value);
  case DmxAdditional::Ids:
    // The fixture number patched here. Nothing patched stays an address, because stating the address
    // is true and inventing a fixture number is not.
    return fixture > 0 ? std::to_string(fixture) : address();
  case DmxAdditional::Attributes:
    // An attribute this port could not resolve is drawn blank: a made-up name would be worse than an
    // empty cell, because an operator would act on it.
    return attribute.empty() ? address() : attribute;
  case DmxAdditional::ShowAddress:
    return address();
  }
  return std::to_string(value);
}

namespace {

// The backend emits only these offsets. An explicit attribute map wins; its
// invalid/overridden entries are not permission to guess a profile fallback.
// A built-in 16-bit slot needs both unclaimed, in-range bytes.
struct PhysicalOffsets { int coarse = -1, fine = -1, ultra = -1; };
PhysicalOffsets attribute_offsets(const PatchTable& patch, const PatchEntry& entry,
                                      const FixtureProfile* profile,
                                      const std::string& attribute) {
  if (is_dimmer_attribute(attribute)) {
    const auto dimmer = resolve_dimmer(patch, entry.fixture);
    return dimmer.kind == DimmerKind::Physical
        ? PhysicalOffsets{dimmer.offset, dimmer.fine_offset, dimmer.ultra_offset} : PhysicalOffsets{};
  }
  if (profile && profile->imported && !imported_mapping_valid(patch, entry.fixture))
    return {-1, -1};
  const int explicit_offset = patch.channel_of_attribute(entry.fixture, attribute);
  if (explicit_offset >= 0)
    return {explicit_offset < entry.footprint ? explicit_offset : -1, -1};
  if (!profile)
    return {-1, -1};
  const int coarse = profile->offset_of(attribute);
  if (coarse < 0 || coarse >= entry.footprint ||
      !patch.channel_attribute_of(entry.fixture, coarse).empty())
    return {-1, -1};
  const int fine = profile->fine_offset_of(attribute);
  if (fine >= 0 && (fine >= entry.footprint ||
                    !patch.channel_attribute_of(entry.fixture, fine).empty()))
    return {-1, -1};
  const int ultra = profile->ultra_offset_of(attribute);
  if (ultra >= 0 && (ultra >= entry.footprint ||
                    !patch.channel_attribute_of(entry.fixture, ultra).empty()))
    return {};
  return {coarse, fine, ultra};
}

} // namespace

std::string patched_channel_attribute(const PatchTable& patch, const PatchEntry& entry, int offset) {
  if (offset < 0 || offset >= entry.footprint)
    return {};
  const auto* profile = find_profile(patch.type_of(entry.fixture));
  if (profile && profile->imported && !imported_mapping_valid(patch, entry.fixture))
    return {};
  if (auto actual = patch.channel_attribute_of(entry.fixture, offset); !actual.empty())
    return actual;
  const auto dimmer = resolve_dimmer(patch, entry.fixture);
  if (dimmer.kind == DimmerKind::Physical) {
    if (dimmer.offset == offset) return "dim";
    if (dimmer.fine_offset == offset) return "dim fine";
    if (dimmer.ultra_offset == offset) return "dim ultra";
  }
  if (profile) {
    for (const auto& slot : profile->slots) {
      if (is_dimmer_attribute(slot.name)) continue;
      const auto [coarse, fine, ultra] = attribute_offsets(patch, entry, profile, slot.name);
      if (coarse == offset) return slot.name;
      if (fine == offset) return slot.name + " fine";
      if (ultra == offset) return slot.name + " ultra";
    }
  }
  return {};
}

DmxCellMetadata dmx_cell_metadata(const PatchTable& patch, const Programmer* programmer,
                                  int universe, int channel) {
  DmxCellMetadata out;
  if (universe < 1 || channel < 1 || channel > 512)
    return out;

  // Raw programmer levels address only the modeled U1 channel layer.
  if (programmer && universe == 1) {
    out.programmer_owns = programmer->raw_channels().count(channel) != 0;
    // The unpatched fixture fallback is scalar and identity-mapped, also U1.
    if (patch.size() == 0)
      out.programmer_owns = out.programmer_owns ||
                            programmer->raw_values().count(channel) != 0;
  }
  for (const auto& entry : patch.entries()) {
    if (entry.universe != universe || channel < entry.address ||
        channel >= entry.address + entry.footprint)
      continue;
    const int offset = channel - entry.address;
    out.fixture_id = entry.fixture_id;
    out.channel_id = entry.channel_id;
    out.fixture_name = entry.name;
    out.attribute = patched_channel_attribute(patch, entry, offset);
    const auto dimmer = resolve_dimmer(patch, entry.fixture);
    const auto* profile = find_profile(patch.type_of(entry.fixture));
    if (programmer && !out.programmer_owns) {
      // Programmer membership is a contribution, not proof that it is the
      // winning source after all playback priorities, effects and Tester.
      if (programmer->raw_values().count(entry.fixture)) {
        if (dimmer.kind == DimmerKind::Physical &&
            (dimmer.offset == offset || dimmer.fine_offset == offset || dimmer.ultra_offset == offset))
          out.programmer_owns = true;
        // A known virtual dimmer multiplies supported colour attributes, not
        // every byte in the footprint. The renderer still displays actual DMX.
        if (dimmer.kind == DimmerKind::Virtual && profile &&
            profile->offset_of(out.attribute) >= 0) {
          const auto [coarse, fine, ultra] = attribute_offsets(patch, entry, profile, out.attribute);
          out.programmer_owns = coarse == offset || fine == offset || ultra == offset;
        }
      }
      const auto& attrs = programmer->attributes();
      for (auto it = attrs.lower_bound({entry.fixture, std::string()});
           !out.programmer_owns && it != attrs.end() && it->first.first == entry.fixture; ++it) {
        const auto [coarse, fine, ultra] = attribute_offsets(patch, entry, profile, it->first.second);
        out.programmer_owns = coarse == offset || fine == offset || ultra == offset;
      }
    }
    break;
  }
  return out;
}

std::string dmx_cell_text(DmxAdditional additional, int universe, int channel, int value,
                          const DmxCellMetadata& metadata, bool absolute, Readout readout) {
  if (additional == DmxAdditional::Ids) {
    std::string label;
    if (metadata.fixture_id)
      label = std::to_string(metadata.fixture_id);
    if (metadata.channel_id && metadata.channel_id != metadata.fixture_id) {
      if (!label.empty())
        label += ':';
      label += std::to_string(metadata.channel_id);
    }
    if (!metadata.fixture_name.empty()) {
      if (!label.empty())
        label += ' ';
      label += metadata.fixture_name;
    }
    if (!label.empty())
      return label;
  }
  return dmx_cell_text(additional, universe, channel, value, metadata.attribute, 0,
                       absolute, readout);
}

bool dmx_universe_has_selection(const PatchTable& patch, const Programmer& programmer, int universe) {
  const auto& selection = programmer.selection();
  if (programmer.selection_kind() == ObjectKind::Channel)
    return universe == 1 && std::any_of(selection.begin(), selection.end(),
                                        [](int a) { return a >= 1 && a <= 512; });
  if (programmer.selection_kind() != ObjectKind::Fixture)
    return false;
  if (patch.size() == 0)
    return universe == 1 && std::any_of(selection.begin(), selection.end(),
                                        [](int a) { return a >= 1 && a <= 512; });
  return std::any_of(patch.entries().begin(), patch.entries().end(), [&](const PatchEntry& e) {
    return e.universe == universe &&
           std::find(selection.begin(), selection.end(), e.fixture) != selection.end();
  });
}

bool dmx_universe_visible(bool only_selected, bool has_selection,
                          bool universe_has_selected_fixture) {
  // No filter, or nothing selected to filter by: show the universe. An empty selection hiding the
  // whole grid would read as "the patch is broken".
  if (!only_selected || !has_selection)
    return true;
  return universe_has_selected_fixture;
}

bool dmx_cell_uses_programmer_colour(bool programmer_colors, bool programmer_owns) {
  // Both must be true. The switch alone must not colour every cell -- that would make the whole grid
  // one colour and tell the operator nothing -- and ownership alone must not colour anything while
  // the switch is off, or the switch would be a lie.
  return programmer_colors && programmer_owns;
}

DmxGrid dmx_grid_metrics(int panel_w, int panel_h, int columns, int font_h) {
  DmxGrid g;
  g.cell_h = (font_h >= 8 && font_h <= 32) ? font_h + 4 : 16;
  // Grid spans the panel inside a 5px margin; a chosen count is clamped to 1..512 and to the panel
  // width so cells cannot run past the window.
  const int avail = panel_w - 10;
  int cols = columns < 1 ? 8 : columns;
  if (cols > 512)
    cols = 512;
  if (avail > 0 && cols > avail)
    cols = avail;
  if (cols < 1)
    cols = 1;
  g.cols = cols;
  g.cell_w = avail > 0 ? std::max(1, avail / cols) : 0;
  // Grid begins 20px below the panel top (header strip), so only the height BELOW the header
  // holds cells.
  g.visible_rows =
      (avail > 0 && g.cell_h > 0) ? std::max(0, (panel_h - 20) / g.cell_h) : 0;
  g.total_rows = (512 + cols - 1) / cols;
  return g;
}

} // namespace gma2port

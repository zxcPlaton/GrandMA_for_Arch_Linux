#include "gma2port/dmx_sheet.hpp"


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
                          const std::string& attribute, int fixture, bool absolute) {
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
    return std::to_string(value);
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

} // namespace gma2port

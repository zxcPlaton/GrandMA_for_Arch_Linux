// Attribute columns for the Fixture Sheet.
//
// THE DESK'S COLUMNS ARE FEATURES, NOT ATTRIBUTES.
//
// Measured on a 1552x928 onPC 3.9.63.11 frame (`evidence/ab-function-test/onpc_recheck_optionsclosed.png`,
// OCR of the header row) the columns are
//   ID F/C | Name | Dimmer | Position | Gob01 | Gob02 | Color1 | MixColor
// "Position" is ONE column over PAN and TILT; "Gob01" is one column over the gobo wheel and its
// position channel. The sheet's Display option puts it plainly (key_of_sheet_options_display.html:
// Horizontal presents "fixtures as rows and Attributes as columns"), but the columns it prints are the
// feature groupings, and there are eight of them on the desk's default, not sixty-nine.
//
// `for_my_deepseek` links 469 channels over 76 fixtures covering 69 distinct attribute names. Drawing one
// column per name produced a 55-column sheet -- a list of housekeeping channels with the parameters
// buried in it, which is not what the desk shows and not what an operator reads. So this module does the
// grouping the desk does: an attribute maps to the FEATURE it belongs to, and the feature is the column.
//
// WHAT IS REAL HERE
//
//   * which features exist        -- from the show's own per-channel attribute names (469 links), so a
//                                    column appears only when some patched fixture really has it
//   * the cell's value            -- the programmer's staged level for the feature's attribute(s)
//
// WHAT IS NOT
//
//   * an attribute with no desk feature (a fixture's private screen channel, a virtual dimmer) derives no
//     column. It is DROPPED rather than drawn as a column of its own, because a column the desk does not
//     have would be a number an operator cannot map to anything they can select.
//   * a feature with nothing staged prints "-". Never "0": an unstaged value is absent, not zero.
#ifndef GMA2PORT_ATTRIBUTE_COLUMNS_HPP
#define GMA2PORT_ATTRIBUTE_COLUMNS_HPP

#include <cstddef>
#include <string>
#include <vector>

namespace gma2port {

// One column: the desk's feature and the show attributes it covers.
struct AttributeColumn {
    std::string feature;                 // "Position", "Gob01", "Color1", "MixColor", ...
    std::string heading;                 // what the sheet prints above the column (== feature)
    std::vector<std::string> attributes; // the show's own names, in print order
};

// A staged value for one (fixture, attribute) pair.
struct StagedValue {
    int fixture = 0;
    std::string attribute;
    float percent = 0.0f;
};

// The desk feature an attribute belongs to, or empty when it is not a sheet parameter.
//
// The rules are prefix rules because the show stores numbered instances (COLORRGB1..COLORRGB14,
// GOBO1/GOBO2/GOBO3) and an exact list would leave every numbered attribute unmapped.
[[nodiscard]] std::string feature_of_attribute(const std::string& attribute);

// The desk's left-to-right feature order, as an index. Smaller sorts first. This is a presentation rule
// and it is stated once here rather than buried in a comparator, so a disagreement with the desk is one
// edit.
[[nodiscard]] int feature_order(const std::string& feature);

// Builds the column list from the attributes the show links to patched fixtures: one column per FEATURE
// that those attributes cover, in desk order, each holding its attributes in a deterministic order.
[[nodiscard]] std::vector<AttributeColumn> build_attribute_columns(
    const std::vector<std::string>& attributes);

// The text to print in a cell: every staged value of the column's attributes for `fixture`, joined by
// "/", in the column's attribute order -- or "-" when the fixture has nothing staged for the feature.
// `format` converts an 8-bit level to display text (the session's readout), passed in so this stays a
// pure function and its test does not need the whole UI.
using FormatLevel = std::string (*)(int level_8bit);

// `merge_same` is the Sheet Options Display switch "Merge Same Values": when several attributes of
// the column hold the SAME displayed value they are printed ONCE instead of one entry per attribute
// (official manual: "If these three attributes have the same value then it is only displayed once -
// as a merged value. If they have different values then they are split up").
[[nodiscard]] std::string attribute_cell(const std::vector<StagedValue>& staged, int fixture,
                                         const AttributeColumn& column, FormatLevel format,
                                         bool merge_same = false);

// Feature Sort (manual key_of_sheet_options_display: "Feature Sort: This function will move the
// attributes of the current feature so they are displayed next to the name of the fixture or cue").
//
// It reorders ATTRIBUTE COLUMNS, not fixture rows: the columns of the current feature (the active
// attribute tab: Position, Gobo, Color, Beam, Focus) move to the front, right after the sheet's own
// ID/Name/Dimmer columns; the remaining columns keep their desk order. A tab with no corresponding
// sheet feature (Dimmer, Control, Shapers) leaves the column order untouched instead of inventing a
// grouping. Given as a new vector so the caller's column list is never mutated behind its back.
[[nodiscard]] std::vector<AttributeColumn> feature_sort_columns(
    const std::vector<AttributeColumn>& columns, const std::string& active_tab_label);

} // namespace gma2port

#endif

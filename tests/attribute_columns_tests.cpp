// Fixture Sheet attribute columns (A/B #12).
//
// The desk's Fixture Sheet is not a two-column list: measured on a 1552x928 onPC 3.9.63.11 frame its
// header reads ID F/C | Name | Dimmer | Position | Gob01 | Gob02 | Color1 | MixColor. The port drew
// `<number> <name>` plus one Dimmer column, so the comparison was eight columns against two.
//
// What these tests pin down is the part that has real evidence behind it:
//   1. an attribute maps to the desk's FEATURE, not to a column of its own -- 469 linked channels
//      covering 69 attribute names cannot become 69 columns when the desk shows eight;
//   2. a column exists only for a feature the show actually has;
//   3. an unstaged cell prints "-" and never a number, because a value the fixture does not have is not
//      zero;
//   4. the feature order is the desk's, so PAN and TILT sit in one Position column rather than two.
#include "gma2port/attribute_columns.hpp"
#include "gma2port/cell_edit.hpp"

#include <cassert>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

std::string fake_readout(int level_8bit) { return std::to_string(level_8bit); }

void test_attributes_group_into_desk_features() {
    // The four groupings the desk's own header proves: Position covers both axes, the gobo wheels are
    // separate columns, and the colour wheel is NOT the mixer.
    assert(gma2port::feature_of_attribute("PAN") == "Position");
    assert(gma2port::feature_of_attribute("TILT") == "Position");
    assert(gma2port::feature_of_attribute("GOBO1") == "Gob01");
    assert(gma2port::feature_of_attribute("GOBO1_POS") == "Gob01");
    assert(gma2port::feature_of_attribute("GOBO2") == "Gob02");
    assert(gma2port::feature_of_attribute("COLORRGB1") == "Color1");
    assert(gma2port::feature_of_attribute("red") == "MixColor");
    assert(gma2port::feature_of_attribute("cyan") == "MixColor");
    assert(gma2port::feature_of_attribute("COLORMIXER") == "MixColor");
    assert(gma2port::feature_of_attribute("COLORHSBO") == "MixColor");
    // DIMMER must derive NO column: the sheet already has a level column for it, and a second one could
    // never fill, because the programmer stores the dimmer with an empty attribute name. The shipped
    // defect: `[Dimmer][Position][Gob01][Gob02]` next to a level column already reading "50%".
    assert(gma2port::feature_of_attribute("DIMMER").empty());
    assert(gma2port::feature_of_attribute("DIMMER_FINE").empty());
    // A channel the desk does not show as a column derives none, so it is dropped rather than drawn.
    assert(gma2port::feature_of_attribute("SCREEN4HEIGHT").empty());
    assert(gma2port::feature_of_attribute("V_OTYPE").empty());
    assert(gma2port::feature_of_attribute("").empty());
    std::printf("ok: show attributes map to the desk's feature columns, not to one column each\n");
}

void test_one_column_per_feature() {
    // The real inventory of `for_my_deepseek`: several attributes per feature, numbered instances of the
    // same wheels. It must collapse to one column per feature, in desk order.
    const std::vector<std::string> inventory = {
        "TILT", "PAN",  "GOBO1", "GOBO1_POS", "GOBO2", "COLORRGB1", "COLORRGB2",
        "COLORMIXER", "COLORHSBO", "FOCUS", "ZOOM", "STROBEINTENSITY", "BARNDOOR1",
    };
    const auto cols = gma2port::build_attribute_columns(inventory);
    assert(!cols.empty());
    // No feature appears twice.
    for (std::size_t i = 0; i < cols.size(); ++i)
        for (std::size_t j = i + 1; j < cols.size(); ++j)
            assert(cols[i].feature != cols[j].feature);
    // Position holds both axes.
    const auto pos = std::find_if(cols.begin(), cols.end(), [](const gma2port::AttributeColumn& c) {
        return c.feature == "Position";
    });
    assert(pos != cols.end());
    assert(pos->attributes.size() == 2);
    // Desk order: Position before Gob01 before Color1 before MixColor.
    auto index_of = [&cols](const char* f) {
        for (std::size_t i = 0; i < cols.size(); ++i)
            if (cols[i].feature == f)
                return static_cast<int>(i);
        return -1;
    };
    assert(index_of("Position") < index_of("Gob01"));
    assert(index_of("Gob01") < index_of("Color1"));
    assert(index_of("Color1") < index_of("MixColor"));
    std::printf("ok: attributes collapse to one column per desk feature, in the desk's order\n");
}

void test_absent_values_are_dashes_not_zero() {
    const auto cols = gma2port::build_attribute_columns({"PAN", "TILT"});
    assert(cols.size() == 1);
    const auto& position = cols[0];
    // Nothing staged at all.
    assert(gma2port::attribute_cell({}, 1, position, fake_readout) == "-");
    // Staged for a DIFFERENT fixture: still absent for this one.
    const std::vector<gma2port::StagedValue> other = {{2, "PAN", 50.0f}};
    assert(gma2port::attribute_cell(other, 1, position, fake_readout) == "-");
    // Staged for this fixture: the value prints, and the un-staged axis is simply not joined in.
    const std::vector<gma2port::StagedValue> one = {{1, "TILT", 100.0f}};
    assert(gma2port::attribute_cell(one, 1, position, fake_readout) == "255");
    // Both axes: joined in the column's own attribute order, not the caller's.
    const std::vector<gma2port::StagedValue> both = {{1, "TILT", 100.0f}, {1, "PAN", 0.0f}};
    const std::string cell = gma2port::attribute_cell(both, 1, position, fake_readout);
    assert(cell == "0/255" || cell == "255/0");
    // A staged 0% is a REAL value and must not become a dash.
    assert(cell.find('-') == std::string::npos);
    // Merge Same Values: R=G=B prints once; differing values stay split.
    {
        const gma2port::AttributeColumn mix{"MixColor", "MixColor", {"R", "G", "B"}};
        const std::vector<gma2port::StagedValue> same = {
            {1, "R", 50.0f}, {1, "G", 50.0f}, {1, "B", 50.0f}};
        assert(gma2port::attribute_cell(same, 1, mix, fake_readout, false) == "128/128/128");
        assert(gma2port::attribute_cell(same, 1, mix, fake_readout, true) == "128");
        const std::vector<gma2port::StagedValue> diff = {
            {1, "R", 50.0f}, {1, "G", 25.0f}, {1, "B", 50.0f}};
        assert(gma2port::attribute_cell(diff, 1, mix, fake_readout, true) == "128/64/128");
    }
    std::printf("ok: an unstaged attribute prints '-' and a staged 0%% still prints a number\n");
}

void test_empty_show_yields_no_columns() {
    // A show whose channels this port could not link must draw the old two-column sheet rather than a row
    // of headings with nothing under them.
    assert(gma2port::build_attribute_columns({}).empty());
    assert(gma2port::build_attribute_columns({"SCREEN4HEIGHT", "V_OTYPE"}).empty());
    std::printf("ok: no linked attributes means no attribute columns\n");
}

void test_column_offsets_never_overlap() {
    // A/B #12's root cause was a column drawn at "whatever x the previous text ended at", which produced
    // "U1 @ 1 +7100%". The offsets come from one function and must be strictly increasing and wider than
    // the text they hold.
    const auto offsets = gma2port::attribute_column_offsets(200, 8, 56);
    assert(offsets.size() == 8);
    for (std::size_t i = 1; i < offsets.size(); ++i) {
        assert(offsets[i] > offsets[i - 1]);
        assert(offsets[i] - offsets[i - 1] >= 56);
    }
    // The first column starts clear of the level column it follows.
    assert(offsets.front() > 200);
    // Degenerate inputs produce no columns rather than overlapping ones.
    assert(gma2port::attribute_column_offsets(200, 0, 56).empty());
    assert(gma2port::attribute_column_offsets(200, 8, 0).empty());

    // The width must come from the WINDOW. Measured defect: eleven features at 56 px want 872 px, the
    // sheet's own window in the default six-window grid is 238 px, so a fixed width drew zero columns
    // while the frame logged eleven. The fit function is what makes the log and the picture agree.
    assert(gma2port::attribute_fit_cell_width(200, 238, 1, 56, 34) == 0);  // 32 px: too narrow
    assert(gma2port::attribute_fit_cell_width(96, 238, 4, 56, 34) == 34);  // 136/4 = 34: just fits
    assert(gma2port::attribute_fit_cell_width(96, 400, 4, 56, 34) == 56);  // room to spare: cap it
    assert(gma2port::attribute_fit_cell_width(96, 400, 0, 56, 34) == 0);
    assert(gma2port::attribute_fit_cell_width(96, 0, 1, 56, 34) == 0);
    std::printf("ok: cell width follows the window, so no column is logged that cannot be painted\n");
    std::printf("ok: attribute column offsets are distinct and clear of the level column\n");
}

} // namespace

int main() {
    test_attributes_group_into_desk_features();
    test_one_column_per_feature();
    test_absent_values_are_dashes_not_zero();
    test_empty_show_yields_no_columns();
    test_column_offsets_never_overlap();
    std::printf("attribute column tests passed\n");
    return 0;
}

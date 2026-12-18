#include "gma2port/attribute_columns.hpp"

#include <algorithm>
#include <cctype>

namespace gma2port {
namespace {

std::string normalize(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '_' || c == ' ')
            continue;
        out.push_back(static_cast<char>(std::toupper(u)));
    }
    return out;
}

bool starts_with(const std::string& s, const char* p) {
    const std::string pre = p;
    return s.size() >= pre.size() && s.compare(0, pre.size(), pre) == 0;
}

} // namespace

// FEATURE MAPPING
//
// The desk's default Fixture Sheet header, read off a 1552x928 onPC 3.9.63.11 frame, is
//   ID F/C | Name | Dimmer | Position | Gob01 | Gob02 | Color1 | MixColor
// and `for_my_deepseek` links 469 channels covering 69 attribute names. The mapping below collects
// those 69 names into the desk's eight groups.
//
// This is a PRESENTATION rule, and it is labelled as one: the show does carry DB_FEATURE / DB_ATTRIBUTE
// records with an `attrib_group` field, but their name encoding is not decoded in this port, so the
// grouping here is derived from the desk's observed headings plus the show's own attribute names -- not
// read out of the feature table. If that table is decoded later, this is the one function to replace.
//
// An attribute that maps to no group returns empty and derives no column. It is then DROPPED, not drawn
// as a column of its own: a column the desk does not have would print a number an operator cannot map to
// anything they can select, and `for_my_deepseek` has 20 such channels (a fixture's private screen
// channel, virtual dimmers, a broken housekeeping name).
std::string feature_of_attribute(const std::string& attribute) {
    const std::string a = normalize(attribute);
    if (a.empty())
        return {};

    // MixColor is checked BEFORE Color: the desk has both "Color1" (the wheel) and "MixColor" (the CMY
    // mixer), and a prefix test for COLOR would swallow the mixer into the wheel.
    if (starts_with(a, "COLORHSBO") || starts_with(a, "COLORMIX"))
        return "MixColor";
    if (starts_with(a, "COLORRGB") || starts_with(a, "COLORWHEEL") || starts_with(a, "COLOR1"))
        return "Color1";
    // Gob01 / Gob02 / Gob03 are separate columns on the desk; the numbered instance decides which.
    if (starts_with(a, "GOBO1"))
        return "Gob01";
    if (starts_with(a, "GOBO2"))
        return "Gob02";
    if (starts_with(a, "GOBO3"))
        return "Gob03";
    if (starts_with(a, "PAN") || starts_with(a, "TILT"))
        return "Position";
    if (starts_with(a, "FOCUS"))
        return "Focus";
    if (starts_with(a, "ZOOM"))
        return "Zoom";
    if (starts_with(a, "STROBE") || starts_with(a, "SHUTTER"))
        return "Shutter";
    // DIMMER DELIBERATELY MAPS TO NO COLUMN. The sheet already has a dedicated level column, fed by the
    // programmer's attribute-less value, and it prints through the session's readout. Mapping DIMMER here
    // created a second, permanently empty "Dimmer" column next to it: the programmer stores the dimmer with
    // an EMPTY attribute (so `Fixture 1 At 50` never matches a name), meaning the duplicate column could
    // never show anything. Measured before the fix: the header read
    // `[Dimmer][Position][Gob01][Gob02]` over a row whose level column already held "50%".
    if (starts_with(a, "BARNDOOR") || starts_with(a, "BLADE"))
        return "Beam";
    if (starts_with(a, "ROLL") || starts_with(a, "SCROLLER") || starts_with(a, "SHAPER"))
        return "Beam";
    return {}; // not a sheet parameter
}

int feature_order(const std::string& feature) {
    // The desk's order, left to right, starting AFTER Dimmer: Dimmer is the sheet's own level column and
    // is not one of these. Then position, gobo, colour -- the order an operator programs in.
    static const char* const kOrder[] = {
        "Position", "Gob01", "Gob02", "Gob03", "Color1", "MixColor",
        "Shutter",  "Zoom",  "Focus", "Beam",
    };
    for (int i = 0; i < static_cast<int>(sizeof kOrder / sizeof kOrder[0]); ++i)
        if (feature == kOrder[i])
            return i;
    return 1000;
}

std::vector<AttributeColumn> build_attribute_columns(const std::vector<std::string>& attributes) {
    // Group the show's attribute names by feature. Attributes keep their FIRST spellings -- that is the
    // show's own -- and are deduplicated case- and underscore-insensitively, because "COLOR_MIXER" and
    // "COLORMIXER" are one parameter and would otherwise print twice.
    std::vector<AttributeColumn> cols;
    auto column_for = [&cols](const std::string& feature) -> AttributeColumn& {
        for (auto& c : cols)
            if (c.feature == feature)
                return c;
        cols.push_back(AttributeColumn{feature, feature, {}});
        return cols.back();
    };
    for (const auto& raw : attributes) {
        if (raw.empty())
            continue;
        const std::string feature = feature_of_attribute(raw);
        if (feature.empty())
            continue;
        auto& col = column_for(feature);
        const std::string n = normalize(raw);
        const bool seen = std::any_of(col.attributes.begin(), col.attributes.end(),
                                      [&n](const std::string& u) { return normalize(u) == n; });
        if (!seen)
            col.attributes.push_back(raw);
    }
    std::stable_sort(cols.begin(), cols.end(), [](const AttributeColumn& a, const AttributeColumn& b) {
        return feature_order(a.feature) < feature_order(b.feature);
    });
    // Within a column, sort the attributes so the printed value order is reproducible across runs: the
    // patch table's iteration order is the file's, which is stable but not meaningful.
    for (auto& c : cols)
        std::stable_sort(c.attributes.begin(), c.attributes.end());
    return cols;
}

std::string attribute_cell(const std::vector<StagedValue>& staged, int fixture,
                           const AttributeColumn& column, FormatLevel format, bool merge_same) {
    std::string out;
    std::string previous;
    // Walk the COLUMN's attribute order, not the staged list's: the cell must read the same way for every
    // fixture, or two rows side by side would print their values in different orders.
    for (const auto& attr : column.attributes) {
        const std::string want = normalize(attr);
        const StagedValue* hit = nullptr;
        for (const auto& v : staged) {
            if (v.fixture != fixture || normalize(v.attribute) != want)
                continue;
            hit = &v;
            break;
        }
        if (hit == nullptr)
            continue;
        // The programmer holds a PERCENT; the readout works in 8-bit levels, so the conversion happens
        // once here rather than at each call site.
        const int level_8bit = static_cast<int>(hit->percent * 255.0f / 100.0f + 0.5f);
        const std::string text = format ? format(level_8bit) : std::to_string(level_8bit);
        // Merge Same Values: identical consecutive displayed values in this column collapse to one
        // entry. Values that differ stay split, which is the manual's own distinction.
        if (merge_same && !out.empty() && text == previous)
            continue;
        if (!out.empty())
            out += "/";
        out += text;
        previous = text;
    }
    return out.empty() ? "-" : out; // nothing staged: absent, NOT zero
}

std::vector<std::size_t> feature_sort_order(
    const std::vector<std::string>& fixture_attribute_lists,
    const std::vector<AttributeColumn>& columns) {
    // Rank each fixture by the EARLIEST column it appears in. `columns` is already in desk order
    // (`build_attribute_columns` sorts by `feature_order`), so the column index IS the rank and this
    // function needs no second opinion about ordering.
    std::vector<int> rank(fixture_attribute_lists.size(), static_cast<int>(columns.size()));
    for (std::size_t i = 0; i < fixture_attribute_lists.size(); ++i) {
        for (std::size_t c = 0; c < columns.size(); ++c) {
            bool hit = false;
            for (const auto& attr : columns[c].attributes) {
                // The fixture list is a comma/space separated inventory of the attributes its channels
                // drive, which is what `load_channel_attributes` produced.
                if (fixture_attribute_lists[i].find(attr) != std::string::npos) {
                    hit = true;
                    break;
                }
            }
            if (hit) {
                rank[i] = static_cast<int>(c);
                break;
            }
        }
    }

    // Stable by rank, so fixtures sharing a feature keep the show's own order -- the desk's behaviour,
    // and the property that stops this from reshuffling the sheet on every repaint.
    std::vector<std::size_t> order(fixture_attribute_lists.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return rank[a] < rank[b];
    });
    return order;
}

} // namespace gma2port

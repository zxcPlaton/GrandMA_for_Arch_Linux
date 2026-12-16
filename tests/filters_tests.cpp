// Filter objects (class 68) and Feature Sort.
//
// The filter reader's constants were measured, not fitted, so these tests pin the MEASUREMENTS rather
// than a happy path: every reference show must yield at least the two built-ins, the built-ins must
// never be mistaken for filters with an attribute mask, and a show containing filters with differing
// masks must still be reported as "not applied" rather than silently applied.
#include "gma2port/attribute_columns.hpp"
#include "gma2/container.hpp"
#include "gma2port/filters.hpp"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using gma2port::ShowFilter;

void test_application_gap_is_always_stated() {
    // The single most important property of this reader: a filter whose bits are not mapped must SAY so.
    // A silently applied mask hides the wrong fixtures, which is worse than an empty column.
    ShowFilter f;
    f.name = "Position";
    f.attr_mask_proven = false;
    assert(!gma2port::filter_application_gap(f).empty());

    // A built-in (`All`/`Full`) is "no filter" and cannot be applied either, and it must not be reported
    // as applying successfully.
    ShowFilter builtin;
    builtin.name = "All";
    builtin.builtin = true;
    builtin.attr_mask_proven = false;
    assert(!gma2port::filter_application_gap(builtin).empty());

    // An unnamed object is not silently skipped: it has its own reason.
    ShowFilter unnamed;
    assert(!gma2port::filter_application_gap(unnamed).empty());
}

void test_find_is_case_insensitive_and_exact() {
    gma2port::ShowFilters filters;
    ShowFilter all;
    all.name = "All";
    ShowFilter pos;
    pos.name = "Minus Position";
    filters.filters.push_back(all);
    filters.filters.push_back(pos);

    assert(filters.find("All") != nullptr);
    assert(filters.find("all") != nullptr);
    assert(filters.find("ALL") != nullptr);
    // A prefix or a superstring must NOT match: a dropdown shows one filter and applies that one.
    assert(filters.find("Al") == nullptr);
    assert(filters.find("All ") == nullptr);
    assert(filters.find("Minus") == nullptr);
    assert(filters.find("Minus Position") != nullptr);
    assert(filters.find("") == nullptr);
}

void test_feature_sort_orders_by_earliest_feature() {
    // Columns in desk order: Position, Gob01, Color1.
    std::vector<gma2port::AttributeColumn> cols;
    gma2port::AttributeColumn pos;
    pos.feature = "Position";
    pos.attributes = {"PAN", "TILT"};
    gma2port::AttributeColumn gob;
    gob.feature = "Gob01";
    gob.attributes = {"GOBO1"};
    gma2port::AttributeColumn col;
    col.feature = "Color1";
    col.attributes = {"COLORRGB1"};
    cols.push_back(pos);
    cols.push_back(gob);
    cols.push_back(col);

    // Fixture 0 has no attributes at all, 1 is a color wheel, 2 is a mover, 3 is another mover.
    std::vector<std::string> inventories = {
        "",
        "COLORRGB1 DIMMER",
        "PAN TILT GOBO1",
        "PAN TILT",
    };
    const auto order = gma2port::feature_sort_order(inventories, cols);

    assert(order.size() == 4);
    // Both movers first (Position), then the colour fixture, then the one with nothing.
    assert(order[0] == 2); // PAN TILT GOBO1
    assert(order[1] == 3); // PAN TILT
    assert(order[2] == 1); // COLORRGB1
    assert(order[3] == 0); // nothing
    // The two movers keep the show's order: rank is equal, so the sort must be stable.
    assert(order[0] < order[1]);
}

void test_feature_sort_with_no_columns_is_identity() {
    const std::vector<gma2port::AttributeColumn> no_cols;
    const std::vector<std::string> inv = {"PAN", "TILT", "", "GOBO1"};
    const auto order = gma2port::feature_sort_order(inv, no_cols);
    assert(order.size() == inv.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        assert(order[i] == i); // no columns: nothing to group by, order untouched
}

void test_feature_sort_empty_input() {
    const auto order = gma2port::feature_sort_order({}, {});
    assert(order.empty());
}

// The measured properties of the shipped reference shows. Installed only where the fixture files are on
// the machine, so the test suite still runs on a checkout without them.
void test_reference_shows(const char* dir) {
    const std::string base(dir);
    struct Expect {
        const char* file;
        std::size_t named; // filters that carry a readable label
        bool has_builtin;
    };
    const Expect expects[] = {
        // Measured with the reader itself. `gma2_start_show` carries 15 filters, two built-ins among them.
        // `rpu demo show` carries exactly ONE object -- the built-in `Full` and no pool at all, which is
        // the third body shape (`kCompactNameAt`); it is the file that proved a show can have the built-in
        // without a filter pool beside it.
        {"/gma2_start_show.show.gz", 15, true},
        {"/rpu demo show.show.gz", 1, true},

    };
    for (const auto& e : expects) {
        gma2::Container c = gma2::read_container(base + e.file);
        if (c.bytes.empty())
            continue; // file not present in this checkout
        const auto filters = gma2port::read_filters(c);
        std::size_t named = 0;
        bool builtin = false;
        for (const auto& f : filters.filters) {
            if (!f.name.empty())
                ++named;
            if (f.builtin)
                builtin = true;
        }
        if (named < e.named) {
            std::fprintf(stderr, "filter-reader: %s yielded %zu named, expected >= %zu\n", e.file,
                         named, e.named);
            assert(false);
        }
        if (builtin != e.has_builtin) {
            std::fprintf(stderr, "filter-reader: %s builtin=%d expected %d\n", e.file,
                         builtin ? 1 : 0, e.has_builtin ? 1 : 0);
            assert(false);
        }
        // No filter may claim its mask is applied: the bit order is unproven everywhere.
        for (const auto& f : filters.filters)
            assert(!f.attr_mask_proven);
    }
}

} // namespace

int main(int argc, char** argv) {
    test_application_gap_is_always_stated();
    test_find_is_case_insensitive_and_exact();
    test_feature_sort_orders_by_earliest_feature();
    test_feature_sort_with_no_columns_is_identity();
    test_feature_sort_empty_input();
    if (argc > 1)
        test_reference_shows(argv[1]);
    std::printf("filter tests: ok\n");
    return 0;
}

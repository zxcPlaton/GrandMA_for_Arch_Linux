// Filter objects (class 68) and Feature Sort.
//
// The filter reader's layout was measured, not fitted: the mask is a little-endian bitset of
// ceil(N/32) words after the length-prefixed name where bit i maps to DB_ATTRIBUTE.attribute_index i.
// These tests pin that: built-ins pass all, a readable mask is applicable and answers bit queries,
// and an unproven filter keeps a named reason instead of hiding fixtures.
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
    // A filter whose bits are not mapped must SAY so. A silently applied mask hides the wrong fixtures.
    ShowFilter f;
    f.name = "Position";
    f.attr_mask_proven = false;
    assert(!gma2port::filter_application_gap(f).empty());

    // A built-in (`All`/`Full`) is the pass-all: applicable, and selects every attribute.
    ShowFilter builtin;
    builtin.name = "All";
    builtin.builtin = true;
    builtin.attr_mask_proven = false;
    assert(gma2port::filter_application_gap(builtin).empty());
    assert(builtin.applicable());
    assert(builtin.covers_attribute(0));
    assert(builtin.covers_attribute(999));

    // An unnamed object is not silently skipped: it has its own reason.
    ShowFilter unnamed;
    assert(!gma2port::filter_application_gap(unnamed).empty());
    assert(!unnamed.applicable());

    // A readable mask is applicable and answers bit queries from its words.
    ShowFilter dim;
    dim.name = "Dimmer";
    dim.attribute_count = 40;
    dim.mask_words = {0x00000001u, 0x00000002u};
    dim.attr_mask_proven = true;
    assert(gma2port::filter_application_gap(dim).empty());
    assert(dim.applicable());
    assert(dim.covers_attribute(0));
    assert(dim.covers_attribute(33));
    assert(!dim.covers_attribute(1));
    assert(!dim.covers_attribute(64)); // beyond the stored words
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

void test_filter_applies_by_attribute_index() {
    // A mask over N=49 (`for_my_deepseek` Full) with bit 0 (DIM) and bit 32 (COLORRGB1).
    ShowFilter f;
    f.name = "Dimmer and Color";
    f.attribute_count = 49;
    f.mask_words = {0x00000001u, 0x00000001u};
    f.attr_mask_proven = true;
    const std::vector<std::string> names = {"DIM", "PAN", "COLORRGB1", "UNINDEXED"};
    const std::vector<std::uint32_t> indices = {0, 4, 32, 0xffffffffu};
    assert(gma2port::filter_passes_attribute_name(f, names, indices, "DIM"));
    assert(gma2port::filter_passes_attribute_name(f, names, indices, "COLORRGB1"));
    assert(!gma2port::filter_passes_attribute_name(f, names, indices, "PAN"));
    assert(!gma2port::filter_passes_attribute_name(f, names, indices, "UNINDEXED"));
    assert(!gma2port::filter_passes_attribute_name(f, names, indices, "ABSENT"));
    assert(gma2port::filter_passes_any_attribute(f, names, indices, {"PAN", "DIM"}));
    assert(!gma2port::filter_passes_any_attribute(f, names, indices, {"PAN"}));
    const std::vector<std::vector<std::string>> rows = {
        {"DIM"}, {"PAN"}, {"DIM", "COLORRGB1"}, {"UNINDEXED"}};
    const auto kept = gma2port::filter_kept_rows(f, names, indices, rows, {0, 1, 2, 3});
    assert(kept.size() == 2 && kept[0] == 0 && kept[1] == 2);

    // A built-in pass-all keeps every row; an unproven filter keeps none (never fails open).
    ShowFilter all;
    all.name = "All";
    all.builtin = true;
    const auto all_kept = gma2port::filter_kept_rows(all, names, indices, rows, {0, 1, 2, 3});
    assert(all_kept.size() == 4);
    ShowFilter bad;
    bad.name = "Bad";
    assert(gma2port::filter_kept_rows(bad, names, indices, rows, {0, 1, 2, 3}).empty());
}
void test_local_mask_rules_apply_show_hide_invert() {
    ShowFilter f;
    f.name = "Dimmer";
    f.attribute_count = 49;
    f.mask_words = {0x00000001u, 0u}; // DIM only
    f.attr_mask_proven = true;
    const std::vector<std::string> names = {"DIM", "PAN", "COLORRGB1"};
    const std::vector<std::uint32_t> indices = {0, 4, 32};
    const std::vector<std::vector<std::string>> rows = {
        {"DIM"}, {"PAN"}, {"DIM", "PAN"}, {"COLORRGB1"}};
    const std::vector<std::size_t> order = {0, 1, 2, 3};
    gma2port::LocalMaskRules r;
    // No rule set -> unchanged.
    assert(gma2port::local_mask_kept_rows(r, f, names, indices, rows, order) == order);
    // Fixture Show-if keeps rows matching the mask.
    r.fixture_mask = true;
    r.fixture_show_if = true;
    auto kept = gma2port::local_mask_kept_rows(r, f, names, indices, rows, order);
    assert(kept.size() == 2 && kept[0] == 0 && kept[1] == 2);
    // Invert flips the predicate -> PAN and COLORRGB1 rows.
    r.fixture_invert = true;
    kept = gma2port::local_mask_kept_rows(r, f, names, indices, rows, order);
    assert(kept.size() == 2 && kept[0] == 1 && kept[1] == 3);
    // Hide-if hides matching rows.
    r.fixture_invert = false;
    r.fixture_show_if = false;
    r.fixture_hide_if = true;
    kept = gma2port::local_mask_kept_rows(r, f, names, indices, rows, order);
    assert(kept.size() == 2 && kept[0] == 1 && kept[1] == 3);
    // Disabled subject means no rule even with show-if set.
    r.fixture_mask = false;
    assert(gma2port::local_mask_kept_rows(r, f, names, indices, rows, order) == order);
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
        // Every readable filter must carry its measured slot count and mask width; built-ins are
        // pass-all without needing words. `gma2_start_show` has N=1 (1 word) on every filter.
        for (const auto& f : filters.filters) {
            if (f.builtin) {
                assert(gma2port::filter_application_gap(f).empty());
                continue;
            }
            assert(f.attribute_count > 0);
            assert(f.mask_words.size() == (f.attribute_count + 31u) / 32u);
            assert(f.attr_mask_proven);
            assert(gma2port::filter_application_gap(f).empty());
        }
        if (std::string(e.file) == "/gma2_start_show.show.gz") {
            const auto* dim = filters.find("Dimmer");
            assert(dim != nullptr);
            assert(dim->attribute_count == 1);
            assert(dim->mask_words.size() == 1 && dim->mask_words[0] == 1);
            assert(dim->covers_attribute(0));
            const auto* pos = filters.find("Position");
            assert(pos != nullptr);
            assert(pos->mask_words.size() == 1 && pos->mask_words[0] == 0);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    test_application_gap_is_always_stated();
    test_find_is_case_insensitive_and_exact();
    test_filter_applies_by_attribute_index();
    test_local_mask_rules_apply_show_hide_invert();
    test_feature_sort_orders_by_earliest_feature();
    test_feature_sort_with_no_columns_is_identity();
    test_feature_sort_empty_input();
    if (argc > 1)
        test_reference_shows(argv[1]);
    std::printf("filter tests: ok\n");
    return 0;
}

// Filters and masks read from a show's own objects.
//
// The port used to refuse every mask and filter control with "DB_FILTER_POOL (66) / DB_FILTER (68) are
// not decoded". They are decoded now, and what follows is what the bytes actually say -- measured on the
// shows under evidence/, not inferred from the manual's prose.
//
// A DB_FILTER record holds its own NAME inside the body (at +52 whenever the pool has a name at all, and
// at +36 for the two built-in filters `All`/`Full`, which have no pool entry of their own). Everything
// the filter does lives in the three words IMMEDIATELY AFTER that name, so the fields are addressed
// relative to the END of the name rather than by a fixed body offset: bodies differ in length only
// because names do, and a fixed offset slid by exactly that difference.
#ifndef GMA2PORT_FILTERS_HPP
#define GMA2PORT_FILTERS_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace gma2 {
struct Container;
struct RootRecord;
struct TreeNode;
} // namespace gma2

namespace gma2port {

// One filter object. `name` is the console's own label ("Dimmer", "Minus Position", "Full").
struct ShowFilter {
    std::string name;

    // The attribute mask, as stored after the length-prefixed name: u32 N (attribute slot count)
    // followed by ceil(N/32) little-endian u32 words. Bit i of word i/32 corresponds to
    // DB_ATTRIBUTE.attribute_index == i. Measured on vpu new show (N=135, 5 words),
    // theatre_demo_show (N=42, 2 words) and for_my_deepseek (N=49, 2 words).
    std::vector<std::uint32_t> mask_words;

    // The slot count N stored before the mask words. Zero for a built-in `Full` with no bit table.
    std::uint32_t attribute_count = 0;

    // True when the mask was read from the measured layout and bit i means attribute_index i.
    bool attr_mask_proven = false;

    // The value / timing / effect enables. Kept as raw words for the same reason as the mask: the
    // manual names three switches (`value`, `value_timing`, `effect`), and the observed bodies agree
    // that the zeros/ones after the attribute mask carry them, but three shows never vary them
    // INDEPENDENTLY of the attribute mask, so pinning bit positions would be a guess.
    bool value_enable_proven = false;

    // True for the built-in `All` / `Full`, which exist in every show and cannot be deleted on the desk.
    bool builtin = false;

    // Where this record's body sits in the container. Used to identify a filter read twice (once from the
    // flat index, once from the tree walk) without relying on its name, since two pools can share a label.
    std::size_t body_offset = 0;

    // Empty when the filter is usable; otherwise the measured reason it cannot be applied.
    [[nodiscard]] bool applicable() const { return !name.empty() && (builtin || attr_mask_proven); }

    // Whether attribute_index `idx` is selected by this filter. A built-in `All`/`Full` selects
    // everything; an unproven filter selects nothing (caller must check applicable()).
    [[nodiscard]] bool covers_attribute(std::uint32_t idx) const;
};

// One pool: DB_FILTER_POOL (66) owns the user filters, and the two built-ins hang off their own
// containers (67 carries `Full` in the reference shows).
struct ShowFilters {
    std::vector<ShowFilter> filters;

    // Finds by the console's label, case-insensitively. Returns nullptr when absent.
    [[nodiscard]] const ShowFilter* find(const std::string& name) const;
};

// Reads every filter in the container. Never throws on a malformed record: a body that does not fit the
// measured shape is skipped rather than guessed at, and the count reflects only the records read.
[[nodiscard]] ShowFilters read_filters(const gma2::Container& container);

// The same, for a single record. Exposed so a test can pin the layout against a synthetic body.
[[nodiscard]] bool read_filter_record(const gma2::Container& container, const gma2::RootRecord& record,
                                      ShowFilter& out);

// Why a filter cannot be APPLIED to the sheet even though it is readable. Empty when it can.
[[nodiscard]] std::string filter_application_gap(const ShowFilter& filter);

// Whether an attribute NAME (as resolved from the show's attribute table) lies inside the filter's
// mask. `attribute_names` is the show's class-33 table in payload order and `attribute_indices` its
// parallel `attribute_index` values (0xffffffff = unassigned). Returns false when the name is absent
// or the filter is not applicable, so an unresolved channel never silently survives a filter.
[[nodiscard]] bool filter_passes_attribute_name(const ShowFilter& filter,
                                                const std::vector<std::string>& attribute_names,
                                                const std::vector<std::uint32_t>& attribute_indices,
                                                const std::string& attribute_name);

// True when ANY of `attribute_names_on_row` lies inside the filter's mask. Used for Fixture Sheet
// rows, which carry several attributes: a fixture survives when at least one of its channels is
// selected by the filter. A built-in pass-all always survives; an empty attribute list survives only
// for a pass-all, so a filter never silently keeps rows it could not resolve.
[[nodiscard]] bool filter_passes_any_attribute(const ShowFilter& filter,
                                               const std::vector<std::string>& attribute_names,
                                               const std::vector<std::uint32_t>& attribute_indices,
                                               const std::vector<std::string>& attributes_on_row);

// Mask (Local): the four rule rows of the desk's editor for the currently selected filter.
// `*_mask` enables the subject (Fixture or Attribute rules), `*_invert` flips the predicate,
// `*_show_if` keeps rows whose attributes pass the mask, `*_hide_if` hides them. Show-if and
// hide-if are mutually exclusive per subject; either unset means no rule. This model is in-memory:
// the show's stored mask is read-only (Save/Load refuse by name).
struct LocalMaskRules {
    bool fixture_mask = false;
    bool fixture_invert = false;
    bool fixture_show_if = false;
    bool fixture_hide_if = false;
    bool attribute_mask = false;
    bool attribute_invert = false;
    bool attribute_show_if = false;
    bool attribute_hide_if = false;
};

// Applies the local-mask rules to rows given their attribute lists and the selected filter.
// Returns the input order unchanged when no rule applies (subject disabled or no show/hide rule).
[[nodiscard]] std::vector<std::size_t> local_mask_kept_rows(
    const LocalMaskRules& rules, const ShowFilter& filter,
    const std::vector<std::string>& attribute_names,
    const std::vector<std::uint32_t>& attribute_indices,
    const std::vector<std::vector<std::string>>& row_attributes,
    const std::vector<std::size_t>& order);

// Keeps the entries of `order` whose `row_attributes[i]` passes `filter`, preserving order.
[[nodiscard]] std::vector<std::size_t> filter_kept_rows(
    const ShowFilter& filter, const std::vector<std::string>& attribute_names,
    const std::vector<std::uint32_t>& attribute_indices,
    const std::vector<std::vector<std::string>>& row_attributes,
    const std::vector<std::size_t>& order);

} // namespace gma2port

#endif // GMA2PORT_FILTERS_HPP

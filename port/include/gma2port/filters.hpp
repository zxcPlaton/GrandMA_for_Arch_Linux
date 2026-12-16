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

    // The 96-bit attribute mask, as stored: three words after the name. Bit N set means "this filter
    // passes attribute N". MEASURED, not named per bit: see attr_mask_proven.
    std::uint32_t mask_words[3] = {0, 0, 0};

    // Whether the mask above is proven to carry attribute bits.
    //
    // This is the honest part. Three shows give three different shapes:
    //   - `vpu new show`: 14 named filters whose first word after the name differs per filter
    //     (`Dimmer`=0x00000001, `Color`=0x00003f7e, `Position`=0, `w/o control`=0xfff43f7f), which is
    //     the attribute mask, and whose remaining words are 0 or all-ones (a value/timing enable).
    //   - `theatre_demo_show`: `All`=0x00000000 but `Minus Position`=0x0101ff89 and `Minus Dimmer`=
    //     0x0001ffb0 -- an INVERSION bit above bit 24 plus the cleared block. The meaning of those high
    //     bits is not established here.
    //   - `All`/`Full` in every show: all three words zero, and `Full` is documented as "everything".
    //
    // So: a filter whose mask is all-zero is NOT "passes nothing"; it is the built-in full pass. And a
    // nonzero mask is passed through to the caller as data, never interpreted as a fixture/attribute
    // decision, because the bit numbering differs between those two shows.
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
    [[nodiscard]] bool applicable() const { return !name.empty(); }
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
//
// This is separate from readability on purpose: reading a filter's label and its mask is one thing,
// deciding which of the 469 decoded channels each mask bit covers is another, and only the first is
// established. The string is what the Mask (Local) tab and the LayerMask tab print.
[[nodiscard]] std::string filter_application_gap(const ShowFilter& filter);

} // namespace gma2port

#endif // GMA2PORT_FILTERS_HPP

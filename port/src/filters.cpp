// Filter/mask objects from a show: the reader behind the Mask (Local) and LayerMask tabs.
//
// Every constant here is MEASURED, and each one says which observation fixes it. Nothing is fitted to a
// single file: the shape that matters is checked across 16 filters in one show, 6 in another, and the
// built-ins in all 35 shows under evidence/.
#include "gma2port/filters.hpp"

#include "gma2/container.hpp"
#include "gma2/cue.hpp"
#include "gma2/tree.hpp"

#include <cctype>
#include <cstring>

namespace gma2port {
namespace {

constexpr std::uint32_t kFilterClass = 68;

// Where the name sits when the filter belongs to a pool: 52 bytes into the body, after a 52-byte header
// the pool entry shares. Measured: every one of the 16 named filters in `vpu new show` and all 4 named
// ones in `theatre_demo_show` place their name bytes at exactly +52.
constexpr std::size_t kPoolNameAt = 52;

// The built-ins `All` and `Full` are bodies without that header: their name starts at +36. Reproduced in
// all 35 shows, each of which carries both.
constexpr std::size_t kBuiltinNameAt = 36;

// The two `arch_reference` shows carry a THIRD shape: a 68-byte body with `Full` at +24 and no pool at
// all. Measured on both files, which are otherwise the only shows in the set whose filters the first two
// positions miss. Tried last, because +24 is also inside the two larger headers and must not win there.
constexpr std::size_t kCompactNameAt = 24;

[[nodiscard]] std::uint32_t word_at(const gma2::Container& c, std::size_t at) {
    std::uint32_t v = 0;
    if (at + sizeof(v) <= c.bytes.size())
        std::memcpy(&v, c.bytes.data() + at, sizeof(v));
    return v;
}

// Length-prefixed name at `len_at`: u32 name length, then that many printable bytes. Measured shapes:
//   pooled  : len at +48, name at +52
//   builtin : len at +32, name at +36
//   compact : len at +20, name at +24 (arch_reference `Full`)
// `name_end` receives the byte just past the name, where the u32 N starts.
[[nodiscard]] bool name_at(const gma2::Container& c, std::size_t len_at, std::size_t end,
                           std::string& out, std::size_t& name_end) {
    if (len_at + 4 > end || len_at + 4 > c.bytes.size())
        return false;
    const std::uint32_t n = word_at(c, len_at);
    constexpr std::uint32_t kMaxName = 64;
    if (n == 0 || n > kMaxName || len_at + 4 + n > end)
        return false;
    std::string s;
    s.reserve(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        const auto ch = static_cast<unsigned char>(c.bytes[len_at + 4 + i]);
        if (ch < 32 || ch >= 127)
            return false;
        s.push_back(static_cast<char>(ch));
    }
    out = std::move(s);
    name_end = len_at + 4 + n;
    return true;
}

} // namespace

bool read_filter_record(const gma2::Container& container, const gma2::RootRecord& record,
                        ShowFilter& out) {
    if (record.class_id != kFilterClass)
        return false;
    const std::size_t end = record.end_offset;
    if (record.payload_offset >= end || end > container.bytes.size())
        return false;

    // Try the three measured name positions: pooled len at +48, builtin len at +32, compact len at +20.
    const std::size_t len_candidates[3] = {record.payload_offset + kPoolNameAt - 4,
                                           record.payload_offset + kBuiltinNameAt - 4,
                                           record.payload_offset + kCompactNameAt - 4};
    std::string name;
    std::size_t after = 0;
    bool found = false;
    for (const std::size_t at : len_candidates) {
        if (name_at(container, at, end, name, after)) {
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    out.builtin = (name == "All" || name == "Full");
    out.name = name;
    out.mask_words.clear();
    out.attribute_count = 0;

    // After the name: u32 N (attribute-slot count), then ceil(N/32) little-endian u32 mask words.
    if (after + 4 > end)
        return false;
    const std::uint32_t n = word_at(container, after);
    const std::size_t words = (static_cast<std::size_t>(n) + 31u) / 32u;
    if (words > 32 || after + 4 + words * 4 > end) {
        // A built-in may carry no bit table (arch_reference `Full` has N=0 and no words): pass-all by name.
        out.attr_mask_proven = out.builtin;
        out.value_enable_proven = false;
        return out.builtin;
    }
    out.attribute_count = n;
    out.mask_words.reserve(words);
    for (std::size_t i = 0; i < words; ++i)
        out.mask_words.push_back(word_at(container, after + 4 + i * 4));
    out.attr_mask_proven = n > 0;
    out.value_enable_proven = false;
    return true;
}

ShowFilters read_filters(const gma2::Container& container) {
    ShowFilters out;
    for (const auto& root : gma2::index_show_roots(container)) {
        if (root.class_id != kFilterClass)
            continue;
        ShowFilter f;
        if (read_filter_record(container, root, f))
            out.filters.push_back(std::move(f));
    }

    // Pooled filters can sit inside a pool object rather than at the top level, so walk the tree too and
    // skip what the flat pass already found. Identified by body offset, not by name: two different pools
    // can carry the same label (`All` exists both as a built-in and as a pool entry in the reference
    // shows), and dropping one of them by name would hide a real object.
    const auto roots = gma2::build_tree(container);
    std::vector<const gma2::TreeNode*> stack;
    for (const auto& r : roots)
        stack.push_back(&r);
    while (!stack.empty()) {
        const gma2::TreeNode* node = stack.back();
        stack.pop_back();
        for (const auto& child : node->children)
            stack.push_back(&child);
        if (node->record.class_id != kFilterClass)
            continue;
        bool seen = false;
        for (const auto& f : out.filters)
            if (f.body_offset == node->record.payload_offset)
                seen = true;
        if (seen)
            continue;
        ShowFilter f;
        f.body_offset = node->record.payload_offset;
        if (read_filter_record(container, node->record, f))
            out.filters.push_back(std::move(f));
    }
    return out;
}

const ShowFilter* ShowFilters::find(const std::string& name) const {
    for (const auto& f : filters)
        if (f.name.size() == name.size()) {
            bool same = true;
            for (std::size_t i = 0; i < name.size(); ++i) {
                const auto a = static_cast<char>(
                    std::tolower(static_cast<unsigned char>(f.name[i])));
                const auto b = static_cast<char>(
                    std::tolower(static_cast<unsigned char>(name[i])));
                if (a != b) {
                    same = false;
                    break;
                }
            }
            if (same)
                return &f;
        }
    return nullptr;
}

bool ShowFilter::covers_attribute(std::uint32_t idx) const {
    if (builtin)
        return true;
    if (!attr_mask_proven)
        return false;
    const std::size_t w = static_cast<std::size_t>(idx) / 32u;
    if (w >= mask_words.size())
        return false;
    return (mask_words[w] & (1u << (idx % 32u))) != 0;
}

std::string filter_application_gap(const ShowFilter& filter) {
    if (filter.name.empty())
        return "filter object has no readable name";
    if (filter.builtin)
        return {};
    if (!filter.attr_mask_proven)
        return "filter mask was not readable from this record (unknown N/mask shape)";
    return {};
}

bool filter_passes_attribute_name(const ShowFilter& filter,
                                  const std::vector<std::string>& attribute_names,
                                  const std::vector<std::uint32_t>& attribute_indices,
                                  const std::string& attribute_name) {
    if (!filter.applicable())
        return false;
    if (attribute_name.empty())
        return filter.builtin; // built-in pass-all keeps even unresolved channels
    for (std::size_t i = 0; i < attribute_names.size(); ++i) {
        if (attribute_names[i] != attribute_name)
            continue;
        if (i >= attribute_indices.size())
            return false;
        const std::uint32_t idx = attribute_indices[i];
        if (idx == 0xffffffffu)
            return false;
        return filter.covers_attribute(idx);
    }
    return false;
}

bool filter_passes_any_attribute(const ShowFilter& filter,
                                 const std::vector<std::string>& attribute_names,
                                 const std::vector<std::uint32_t>& attribute_indices,
                                 const std::vector<std::string>& attributes_on_row) {
    if (!filter.applicable())
        return false;
    if (filter.builtin)
        return true;
    for (const auto& attr : attributes_on_row) {
        if (filter_passes_attribute_name(filter, attribute_names, attribute_indices, attr))
            return true;
    }
    return false;
}

namespace {
// One row's predicate under a filter: true when any of the row's attributes is in the mask.
bool row_matches_filter(const ShowFilter& filter, const std::vector<std::string>& attribute_names,
                        const std::vector<std::uint32_t>& attribute_indices,
                        const std::vector<std::string>& row_attributes) {
    for (const auto& attr : row_attributes)
        if (filter_passes_attribute_name(filter, attribute_names, attribute_indices, attr))
            return true;
    return false;
}

std::vector<std::size_t> apply_rule(bool subject_enabled, bool subject_invert, bool show_if,
                                    bool hide_if,
                                    const ShowFilter& filter,
                                    const std::vector<std::string>& attribute_names,
                                    const std::vector<std::uint32_t>& attribute_indices,
                                    const std::vector<std::vector<std::string>>& row_attributes,
                                    const std::vector<std::size_t>& order) {
    if (!subject_enabled || (!show_if && !hide_if))
        return order;
    // "Show if" and "Hide if" are two values of ONE rule, not two independent keeps (audit R3
    // §4.3: enabling both kept every row). When both bits are set the hide rule wins, matching the
    // click handler's mutual exclusion.
    const bool kept_when_match = show_if && !hide_if;
    std::vector<std::size_t> kept;
    kept.reserve(order.size());
    for (const std::size_t i : order) {
        if (i >= row_attributes.size())
            continue;
        bool match = row_matches_filter(filter, attribute_names, attribute_indices, row_attributes[i]);
        if (subject_invert)
            match = !match;
        if (match == kept_when_match)
            kept.push_back(i);
    }
    return kept;
}
} // namespace

std::vector<std::size_t> local_mask_kept_rows(
    const LocalMaskRules& rules, const ShowFilter& filter,
    const std::vector<std::string>& attribute_names,
    const std::vector<std::uint32_t>& attribute_indices,
    const std::vector<std::vector<std::string>>& row_attributes,
    const std::vector<std::size_t>& order) {
    if (!filter.applicable())
        return order;
    // Attribute rules first (per-attribute mask), then Fixture rules (row-level) on the survivors.
    // Both use the row's attribute list: on the Fixture Sheet a row is a fixture carrying all its
    // attributes, on the Channel Sheet a row is one channel attribute.
    auto after_attr = apply_rule(rules.attribute_mask, rules.attribute_invert,
                                 rules.attribute_show_if, rules.attribute_hide_if, filter,
                                 attribute_names, attribute_indices, row_attributes, order);
    return apply_rule(rules.fixture_mask, rules.fixture_invert, rules.fixture_show_if,
                      rules.fixture_hide_if, filter, attribute_names, attribute_indices,
                      row_attributes, after_attr);
}

std::vector<std::size_t> filter_kept_rows(
    const ShowFilter& filter, const std::vector<std::string>& attribute_names,
    const std::vector<std::uint32_t>& attribute_indices,
    const std::vector<std::vector<std::string>>& row_attributes,
    const std::vector<std::size_t>& order) {
    std::vector<std::size_t> kept;
    if (!filter.applicable())
        return kept;
    kept.reserve(order.size());
    for (const std::size_t i : order) {
        if (i >= row_attributes.size())
            continue;
        if (filter_passes_any_attribute(filter, attribute_names, attribute_indices,
                                        row_attributes[i]))
            kept.push_back(i);
    }
    return kept;
}

} // namespace gma2port

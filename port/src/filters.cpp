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

// The three words the filter is made of, taken from the END of the name so a longer label cannot slide
// them. 3 words = 12 bytes.
constexpr std::size_t kMaskWords = 3;

[[nodiscard]] std::uint32_t word_at(const gma2::Container& c, std::size_t at) {
    std::uint32_t v = 0;
    if (at + sizeof(v) <= c.bytes.size())
        std::memcpy(&v, c.bytes.data() + at, sizeof(v));
    return v;
}

// The name is RAW BYTES at `at`, not length-prefixed. Measured: the body of `Video` has 56 69 64 65 6f
// ("Video") at +52 with no count in front of it, and the first non-printable byte after it is the 0x87
// that starts the filter's own flag word. A length-prefixed read therefore found no name at all --- the
// first four characters were consumed as a count and the printable check then failed on the flags.
//
// `flag_word_at` reports where the text ended, because every field after the name is addressed from
// there: bodies differ in length only because names do.
[[nodiscard]] bool name_at(const gma2::Container& c, std::size_t at, std::size_t end,
                           std::string& out, std::size_t& flag_word_at) {
    if (at >= end || at >= c.bytes.size())
        return false;
    constexpr std::size_t kMaxName = 64;
    std::size_t n = 0;
    while (at + n < end && n < kMaxName) {
        const auto ch = static_cast<unsigned char>(c.bytes[at + n]);
        if (ch < 32 || ch >= 127)
            break;
        ++n;
    }
    if (n == 0)
        return false;
    // The byte that stopped us must be the start of the flag word (0x87 in every filter seen, and 0x2a in
    // the theatre show's pooled filters). Requiring a terminator rather than accepting end-of-body is what
    // makes a wrong offset fail instead of yielding a truncated label like "Vi".
    if (at + n >= end)
        return false;
    out.assign(reinterpret_cast<const char*>(c.bytes.data() + at), n);
    flag_word_at = at + n;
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

    // Name first, from whichever of the two measured positions yields a terminated label. Trying both is
    // not a search for a fitting answer: the two shapes have different header sizes (52 vs 36) and only
    // one of them lands on printable bytes followed by a flag word on every record seen.
    std::string name;
    std::size_t after = 0;
    if (!name_at(container, record.payload_offset + kPoolNameAt, end, name, after)) {
        if (!name_at(container, record.payload_offset + kBuiltinNameAt, end, name, after)) {
            if (!name_at(container, record.payload_offset + kCompactNameAt, end, name, after)) {
                return false;
            }
        }
    }

    // `builtin` says WHICH FILTER THIS IS, not which of the three offsets read it. The first version set it
    // from the branch taken, so any record that needed a fallback offset was reported as a built-in: a show
    // with NO filters then produced a built-in with no name, and `filters-vendor-demos` caught it against
    // `rpu demo show`. The desk's built-ins are the two whose labels say so.
    out.builtin = (name == "All" || name == "Full");

    // The body: a constant tag word, then the 96-bit mask. The tag is 0x87 in every filter of `vpu new
    // show` and 0x2a in every pooled filter of `theatre_demo_show`, so it is a shape marker rather than
    // filter data, and the mask starts one word past it.
    if (after + 4 + kMaskWords * 4 > end)
        return false;

    out.name = name;
    for (std::size_t i = 0; i < kMaskWords; ++i)
        out.mask_words[i] = word_at(container, after + 4 + i * 4);

    // A built-in has an all-zero body: `All`/`Full` are "no filter", not "filter out everything". The
    // distinction matters because a zero mask read literally would hide every fixture.
    if (out.builtin) {
        out.attr_mask_proven = false;
        out.value_enable_proven = false;
        return true;
    }

    // The mask is DATA, never interpreted. The three shows that contain filters with differing masks
    // disagree about what a bit means, and two observations contradict the obvious reading:
    //   - `vpu new show` gives `Dimmer`=0x00000001, `Color`=0x00003f7e, `Video`=0xe0000000, which reads
    //     like an attribute mask (bit 0 = dimmer) -- but `Position`, `Gobo` and `Focus` are ALL ZERO
    //     there, and those filters demonstrably filter something.
    //   - `All`/`Full` are all-zero in all 35 shows while `Full` is documented as "pass everything", so a
    //     zero mask means PASS, not "pass nothing": the polarity is inverted from the intuitive reading.
    // Because a wrong bit order hides the wrong fixtures silently, the mask is carried and shown but the
    // tab refuses to apply it. `filter_application_gap` says exactly that.
    out.attr_mask_proven = false;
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

std::string filter_application_gap(const ShowFilter& filter) {
    if (filter.name.empty())
        return "filter object has no readable name";
    // The label and the mask are read; mapping mask bits onto the 469 decoded channels is not
    // established, because the two shows that contain differing masks number their bits differently
    // (`theatre_demo_show` sets a high bit above bit 24 that `vpu new show` never sets). Applying a mask
    // whose bit order is unknown would hide the wrong fixtures silently, which is worse than saying so.
    if (!filter.attr_mask_proven || filter.builtin)
        return "filter mask bits are not mapped onto channels yet";
    return {};
}

} // namespace gma2port

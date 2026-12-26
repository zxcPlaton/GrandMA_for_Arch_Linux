#include "gma2port/presets.hpp"
#include "gma2/cue.hpp"
#include <algorithm>
#include <stdexcept>

#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace gma2port {
namespace {

// Little-endian 32-bit word at `at`, or 0 when out of range. A short body yields 0, which every
// caller treats as "not present" rather than as a value: a truncated record must look empty, not
// plausible.
std::uint32_t word_at(const std::byte* data, std::size_t size, std::size_t at) {
    if (data == nullptr || at + 4 > size)
        return 0;
    const auto* p = reinterpret_cast<const unsigned char*>(data) + at;
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

// A length-prefixed string with a plausible length. The MA grammar is <u32 len><len bytes>; the
// length bound rejects binary noise, which is what makes this safe to run over an arbitrary offset
// rather than only over one known-good field.
std::string read_len_string(const std::byte* data, std::size_t size, std::size_t at) {
    const std::uint32_t len = word_at(data, size, at);
    if (len == 0 || len > 64 || at + 4 + len > size)
        return {};
    std::string out;
    out.reserve(len);
    for (std::uint32_t i = 0; i < len; ++i) {
        const auto ch = static_cast<unsigned char>(data[at + 4 + i]);
        // A stored name is inert text. Control bytes mean this is not a name.
        if (ch < 0x20 || ch > 0x7e)
            return {};
        out.push_back(static_cast<char>(ch));
    }
    return out;
}

} // namespace

std::vector<PresetType> read_preset_types(const std::byte* data, std::size_t size,
                                          std::uint32_t class31_payload,
                                          std::size_t class31_end) {
    if (data == nullptr || class31_end > size || class31_payload > class31_end ||
        class31_end - class31_payload < 36)
        return {};
    const std::size_t p = class31_payload;
    const auto name = read_len_string(data, class31_end, p + 24);
    if (name.empty()) return {};
    const std::size_t pretty_at = p + 28 + name.size();
    if (class31_end - pretty_at < 4) return {};
    const std::size_t pretty_len = word_at(data, class31_end, pretty_at);
    if (pretty_len > 64 || pretty_len > class31_end - pretty_at - 4) return {};
    auto pretty = read_len_string(data, class31_end, pretty_at);
    if (pretty_len != 0 && pretty.empty()) return {};
    const std::size_t type_at = pretty_at + 4 + pretty_len;
    if (class31_end - type_at < 8) return {};
    const auto type = word_at(data, class31_end, type_at);
    if (type > 9 || word_at(data, class31_end, type_at + 4) != type) return {};
    return {{type, name, pretty.empty() ? name : std::move(pretty)}};

}

std::string read_preset_label(const std::byte* data, std::size_t size, std::size_t body_offset,
                              std::size_t body_end) {
    // Measured: the label is a length-prefixed string at body+0x30, in every class-65 body measured in
    // mean girls and theatre_demo. read_len_string's own bound refuses binary noise, so a body that
    // does not carry a label yields an empty string rather than a plausible-looking one.
    if (data == nullptr || body_end > size || body_offset > body_end || body_end - body_offset < 0x34)
        return {};
    return read_len_string(data, body_end, body_offset + 0x30);
}

namespace {

// IEEE-754 f32 at `at`. A non-finite result is rejected by the caller: the sentinel words
// (`0x3fe3fffe`, `0x5fe5fffe`, `0x7ff7fffe`) reinterpret as NaN or tiny floats and must never
// become a percentage.
float float_at(const std::byte* data, std::size_t size, std::size_t at) {
    const std::uint32_t w = word_at(data, size, at);
    float f = 0.0f;
    std::memcpy(&f, &w, sizeof(f));
    return f;
}

// The structured "unset/default" tag shared by every preset show: the low 16 bits are 0xfffe.
bool is_sentinel(std::uint32_t w) { return (w & 0xffffu) == 0xfffeu; }

bool usable_percent(float f) {
    return f >= 0.0f && f <= 100.0f; // NaN compares false, so NaN is rejected here
}

// Location of the tail after the length-prefixed label at body+0x30.
bool tail_range(const std::byte* data, std::size_t size, std::size_t body_offset,
                std::size_t body_end, std::size_t& tail, std::size_t& tail_len) {
    if (data == nullptr || body_end <= body_offset + 0x34 || body_end > size)
        return false;
    const std::uint32_t label_len = word_at(data, size, body_offset + 0x30);
    if (label_len > 64 || body_offset + 0x34 + label_len > body_end)
        return false;
    tail = body_offset + 0x34 + label_len;
    tail_len = body_end - tail;
    return tail_len >= 20;
}

} // namespace

std::vector<PresetValue> read_preset_values(const std::byte* data, std::size_t size,
                                            std::size_t body_offset, std::size_t body_end,
                                            std::uint32_t expected_type) {
    static_cast<void>(expected_type);
    std::vector<PresetValue> out;
    std::size_t tail = 0;
    std::size_t tail_len = 0;
    if (!tail_range(data, size, body_offset, body_end, tail, tail_len))
        return out;

    // Simple 52-byte shapes.
    if (tail_len == 52) {
        const std::uint32_t at1c = word_at(data, size, tail + 0x1c);
        if (is_sentinel(at1c)) {
            // Selection-relative dimmer preset: 25%/75%/100% carry f32 percent at tail+16.
            const float f = float_at(data, size, tail + 0x10);
            if (usable_percent(f))
                out.push_back({0, static_cast<double>(f)});
            return out;
        }
        // Targeted simple preset (`G1 OPEN`): channel id at tail+0x1c, f32 percent at tail+0x20.
        const std::uint32_t id = at1c;
        const float f = float_at(data, size, tail + 0x20);
        if (id != 0 && id <= 100000u && usable_percent(f))
            out.push_back({id, static_cast<double>(f)});
        return out;
    }

    // Multi-entry layout: 16-byte records `[id][sentinel][f32 value][0]`. Find the grid start
    // where at least a second record follows; a lone zero-valued record is not proof of a grid.
    for (std::size_t start = 16; start <= 48 && start + 16 <= tail_len; start += 4) {
        std::size_t count = 0;
        std::vector<PresetValue> found;
        for (std::size_t o = start; o + 16 <= tail_len; o += 16) {
            const std::uint32_t id = word_at(data, size, tail + o);
            const std::uint32_t tag = word_at(data, size, tail + o + 4);
            const float f = float_at(data, size, tail + o + 8);
            const std::uint32_t last = word_at(data, size, tail + o + 12);
            if (!is_sentinel(tag) || last != 0 || id == 0 || id > 100000u || !usable_percent(f))
                break;
            found.push_back({id, static_cast<double>(f)});
            ++count;
        }
        if (count >= 2) {
            out = std::move(found);
            break;
        }
    }
    return out;
}

namespace {
PresetEntry make_entry(std::uint32_t type, std::uint32_t slot, std::string name,
                       std::string label, const std::vector<PresetType>& types) {
    PresetEntry e;
    e.type = type; e.slot = slot;
    e.number = std::to_string(type) + "." + std::to_string(slot);
    e.name = name.empty() ? std::move(label) : std::move(name);
    for (const auto& t : types)
        if (t.number == type) {
            e.type_name = t.pretty.empty() ? t.name : t.pretty;
            break;
        }
    return e;
}

using Record = gma2::RootRecord;

// Exact class-specific absolute-endpoint grammar. Null entries consume a
// positional slot, but no endpoint field. No scans or best-fit child blocks.
std::vector<Record> exact_children(const gma2::Container& c, const Record& r,
                                   std::size_t offset, std::size_t max_count) {
    const auto& b = c.bytes;
    auto require = [](bool ok) {
        if (!ok) throw std::runtime_error("invalid native preset record framing");
    };
    require(r.payload_offset <= r.end_offset && r.end_offset <= b.size() &&
            offset <= r.end_offset - r.payload_offset &&
            r.end_offset - r.payload_offset - offset >= 4);
    std::size_t p = r.payload_offset + offset;
    const auto count = word_at(b.data(), r.end_offset, p);
    p += 4;
    require(count <= max_count && count <= (r.end_offset-p)/4);
    std::vector<Record> out; out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        require(r.end_offset-p >= 4);
        const auto header = p;
        const auto id = word_at(b.data(), r.end_offset, p); p += 4;
        if (!id) { out.push_back({0,header,p,p}); continue; }
        require(r.end_offset-p >= 8);
        const auto end = word_at(b.data(), r.end_offset, p);
        const auto hi = word_at(b.data(), r.end_offset, p+4); p += 8;
        require(hi == 0 && p <= end && end <= r.end_offset);
        out.push_back({id,header,p,end}); p = end;
    }
    require(p == r.end_offset);
    return out;
}

void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
} // namespace

std::vector<PresetEntry> build_preset_entries(const PresetPoolInput& input,
                                              const std::vector<PresetType>& types) {
    std::vector<PresetEntry> out;
    for (std::size_t ti = 0; ti < input.slots_by_type.size(); ++ti) {
        for (std::size_t si = 0; si < input.slots_by_type[ti].size(); ++si) {
            const auto& name = input.slots_by_type[ti][si];
            if (!name) continue;
            const auto label = ti < input.labels_by_type.size() &&
                               si < input.labels_by_type[ti].size()
                               ? input.labels_by_type[ti][si] : std::string{};
            out.push_back(make_entry(static_cast<std::uint32_t>(ti),
                                     static_cast<std::uint32_t>(si+1), *name, label, types));
        }
    }
    return out;
}

NativePresetPool decode_native_preset_pool(const gma2::Container& container) {
    NativePresetPool out;
    try {
        const auto roots = gma2::index_show_roots(container);
        const Record* setup = nullptr;
        const Record* pool = nullptr;
        for (const auto& r : roots) {
            if (r.class_id == 27) {
                expect(!setup, "duplicate native Setup root");
                setup = &r;
            }
            if (r.class_id == 62) {
                expect(!pool, "duplicate native Preset Pool root");
                pool = &r;
            }
        }
        if (!setup && !pool) return out;
        const auto v = container.version;
        if (v.major != 3 || v.minor != 9 || (v.patch != 60 && v.patch != 63)) {
            out.status = NativePresetPool::State::Unsupported;
            out.diagnostic = "native preset framing not verified for this show version";
            return out;
        }
        if (setup) {
            const auto setup_children = exact_children(container, *setup, 68, 128);
            const Record* types = nullptr;
            for (const auto& r : setup_children)
                if (r.class_id == 30) {
                    expect(!types, "duplicate native Preset Type collection");
                    types = &r;
                }
            // If absent, the positions of class-64 pools still define the
            // numeric type, but no vocabulary is invented.
            if (types) {
                const auto type_records = exact_children(container, *types, 32, 10);
                for (std::size_t i = 0; i < type_records.size(); ++i) {
                    const auto& t = type_records[i];
                    if (!t.class_id) continue;
                    expect(t.class_id == 31, "unknown native Preset Type record");
                    const auto one = read_preset_types(container.bytes.data(), container.bytes.size(),
                        static_cast<std::uint32_t>(t.payload_offset), t.end_offset);
                    expect(one.size() == 1 && one.front().number == i,
                           "native preset type index disagrees with collection position");
                    out.types.push_back(one.front());
                }
            }
        }
        if (pool) {
            const auto pools = exact_children(container, *pool, 72, 10);
            for (std::size_t type = 0; type < pools.size(); ++type) {
                const auto& pr = pools[type];
                if (!pr.class_id) continue;
                expect(pr.class_id == 64, "unknown native Preset Pool record");
                const auto slots = exact_children(container, pr, 24, 100000);
                for (std::size_t i = 0; i < slots.size(); ++i) {
                    const auto& record = slots[i];
                    if (!record.class_id) continue;
                    expect(record.class_id == 65 && record.end_offset-record.payload_offset >= 0x34,
                           "invalid native Preset object");
                    auto name = gma2::read_object_name(container, record).value_or(std::string{});
                    auto label = read_preset_label(container.bytes.data(), container.bytes.size(),
                                                  record.payload_offset, record.end_offset);
                    out.objects.push_back({make_entry(static_cast<std::uint32_t>(type),
                        static_cast<std::uint32_t>(i+1),std::move(name),std::move(label),out.types),record});
                }
            }
        }
        out.status = NativePresetPool::State::Ok;
        return out;
    } catch (const std::exception& e) {
        out = {};
        out.status = NativePresetPool::State::Corrupt;
        out.diagnostic = e.what();
        return out;
    }
}

} // namespace gma2port

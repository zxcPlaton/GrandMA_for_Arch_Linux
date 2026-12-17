#include "gma2port/presets.hpp"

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
    // Measured layout of a DB_PRESET_TYPE body, from the bytes themselves:
    //   +24  u32 name length
    //   +28  name        ("DIMMER")
    //        u32 pretty length, then the pretty name ("Dimmer")
    // The two strings sit back to back with no padding, which is why the second read starts
    // immediately after the first one's bytes.
    std::vector<PresetType> out;
    if (data == nullptr || class31_end <= class31_payload)
        return out;
    const std::string name = read_len_string(data, size, class31_payload + 24);
    if (name.empty())
        return out;
    const std::size_t pretty_at = class31_payload + 28 + name.size();
    std::string pretty = read_len_string(data, size, pretty_at);
    if (pretty.empty())
        pretty = name;
    PresetType t;
    t.name = name;
    t.pretty = std::move(pretty);
    // The NUMBER is not stored in this record; it is the type's position in the console's own order,
    // assigned by the caller that walks the collection. Filling it in here would require knowing that
    // order, which this function does not.
    out.push_back(std::move(t));
    return out;
}

std::string read_preset_label(const std::byte* data, std::size_t size, std::size_t body_offset,
                              std::size_t body_end) {
    // Measured: the label is a length-prefixed string at body+0x30, in every class-65 body measured in
    // mean girls and theatre_demo. read_len_string's own bound refuses binary noise, so a body that
    // does not carry a label yields an empty string rather than a plausible-looking one.
    if (data == nullptr || body_end <= body_offset + 0x34)
        return {};
    return read_len_string(data, size, body_offset + 0x30);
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

std::vector<PresetEntry> build_preset_entries(const PresetPoolInput& input,
                                              const std::vector<PresetType>& types) {
    std::vector<PresetEntry> out;
    for (std::size_t ti = 0; ti < input.slots_by_type.size(); ++ti) {
        const std::uint32_t type_no = static_cast<std::uint32_t>(ti + 1);
        std::string type_label;
        // types[] is parallel to slots_by_type[] only when the caller built it that way; a shorter
        // list simply leaves the label empty rather than borrowing a neighbour's name.
        for (const auto& t : types) {
            if (t.number == type_no) {
                type_label = t.pretty.empty() ? t.name : t.pretty;
                break;
            }
        }
        for (std::size_t si = 0; si < input.slots_by_type[ti].size(); ++si) {
            const std::uint32_t slot = static_cast<std::uint32_t>(si + 1);
            PresetEntry e;
            e.type = type_no;
            e.slot = slot;
            e.number = std::to_string(type_no) + "." + std::to_string(slot);
            e.name = input.slots_by_type[ti][si];
            // A preset the show leaves unnamed still carries the label the desk gave it. Preferring the
            // real name and falling back to the label is not a guess: both strings come out of the file,
            // and the label is consulted only where the name is empty.
            if (e.name.empty() && ti < input.labels_by_type.size() &&
                si < input.labels_by_type[ti].size())
                e.name = input.labels_by_type[ti][si];
            e.type_name = type_label;
            out.push_back(std::move(e));
        }
    }
    return out;
}

} // namespace gma2port

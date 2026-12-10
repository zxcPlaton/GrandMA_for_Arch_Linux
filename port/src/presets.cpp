#include "gma2port/presets.hpp"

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

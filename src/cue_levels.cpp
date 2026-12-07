#include "gma2/cue_levels.hpp"

#include <cstring>
#include <functional>
#include <set>

namespace gma2 {

namespace {

constexpr std::uint32_t kSequenceClass = 93;
constexpr std::uint32_t kCueClass = 95;
constexpr std::uint32_t kChannelClass = 47;

// Byte offsets inside a DB_CHANNEL (class 47) record, 68-byte body.
constexpr std::size_t kChannelAddress = 36;

// Byte offsets inside a DB_CUE (class 95) body.
constexpr std::size_t kCueRecordStart = 64;
constexpr std::size_t kCueRecordSize = 20;
constexpr std::size_t kCueRecordId = 12;
constexpr std::size_t kCueRecordValue = 16;

// The flags word that starts a level record. Its low half is 0x2001.
//
// 0x00312001 is excluded: it is a different record type that happens to share the low
// half. In one 57676-record show exactly one such record exists, carrying id 0x2e0031
// (3014705). Treating it as a level record makes the id range test fail and nearly
// threw away the whole address map.
constexpr std::uint32_t kLevelFlagsMask = 0x0000ffffu;
constexpr std::uint32_t kLevelFlagsValue = 0x00002001u;
constexpr std::uint32_t kNotALevelFlags = 0x00312001u;

// Bit in the flags word that marks a percentage value. Records without it hold
// degrees: measured ranges are -270..270 for position channels and 0..100 for the
// percent ones, which is the grandMA pan/tilt range.
constexpr std::uint32_t kPercentBit = 0x00200000u;

std::uint32_t read_u32(const Container& c, std::size_t pos) {
    if (pos + 4 > c.bytes.size())
        return 0;
    std::uint32_t bits = 0;
    for (int i = 0; i < 4; ++i) {
        const auto byte = static_cast<unsigned char>(c.bytes[pos + static_cast<std::size_t>(i)]);
        bits |= static_cast<std::uint32_t>(byte) << (8 * i);
    }
    return bits;
}

float read_f32(const Container& c, std::size_t pos) {
    const std::uint32_t bits = read_u32(c, pos);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

bool is_level_flags(std::uint32_t flags) {
    if (flags == kNotALevelFlags)
        return false;
    return (flags & kLevelFlagsMask) == kLevelFlagsValue;
}

} // namespace

std::size_t channel_count(const std::vector<TreeNode>& roots) {
    std::size_t count = 0;
    std::function<void(const TreeNode&)> walk = [&](const TreeNode& n) {
        if (n.record.class_id == kChannelClass)
            ++count;
        for (const auto& child : n.children)
            walk(child);
    };
    for (const auto& r : roots)
        walk(r);
    return count;
}

CueLevelDecode
decode_cue_levels(const Container& container, const std::vector<TreeNode>& roots) {
    // id -> address field (+36) of the DB_CHANNEL record at that DFS position. Ids index
    // this list and nothing else: max id was n-1 in every measured show, while the
    // DB_CHANNEL_SET patch table has far fewer records.
    //
    // Whether +36 is the DMX address is a separate question, answered by measurement
    // below rather than assumed.
    std::vector<std::uint16_t> addresses;
    {
        std::function<void(const TreeNode&)> walk = [&](const TreeNode& n) {
            if (n.record.class_id == kChannelClass) {
                const auto addr = read_u32(container, n.record.payload_offset + kChannelAddress);
                addresses.push_back(static_cast<std::uint16_t>(addr & 0xffffu));
            }
            for (const auto& child : n.children)
                walk(child);
        };
        for (const auto& r : roots)
            walk(r);
    }

    // Reliability is measured on the ids the cues actually reference, not on every
    // record in the file. That distinction is the whole story of this decoder: over all
    // 386 channels the field looks 52-way collided, and over the 39 referenced ids it
    // is 39 ids onto 5 values. Either way it is not an address, and a caller that
    // writes it drives a wrong rig.
    CueLevelDecode result;
    {
        std::set<std::uint16_t> referenced;
        std::size_t total_referenced = 0;
        std::function<void(const TreeNode&)> scan = [&](const TreeNode& n) {
            if (n.record.class_id == kCueClass) {
                const std::size_t body = n.record.end_offset > n.record.payload_offset
                                             ? n.record.end_offset - n.record.payload_offset
                                             : 0;
                std::size_t pos = n.record.payload_offset + kCueRecordStart;
                const std::size_t end = n.record.payload_offset + body;
                while (pos + kCueRecordSize <= end) {
                    const std::uint32_t flags = read_u32(container, pos);
                    if (!is_level_flags(flags)) {
                        pos += 4;
                        continue;
                    }
                    const std::uint32_t id = read_u32(container, pos + kCueRecordId);
                    if (id < addresses.size()) {
                        ++total_referenced;
                        referenced.insert(addresses[id]);
                    }
                    pos += kCueRecordSize;
                }
            }
            for (const auto& child : n.children)
                scan(child);
        };
        for (const auto& r : roots)
            scan(r);
        // Every referenced record must name its own address. If two distinct ids name
        // one address, the field is not identifying a channel.
        result.address_map_reliable = total_referenced > 0 && referenced.size() == total_referenced;
        result.colliding_channels = total_referenced - referenced.size();
    }

    std::map<std::size_t, std::vector<CueLevels>>& out = result.sequences;
    std::size_t sequence = 0;

    std::function<void(const TreeNode&)> walk = [&](const TreeNode& n) {
        if (n.record.class_id == kSequenceClass) {
            ++sequence;
            std::size_t cue_position = 0;
            for (const auto& child : n.children) {
                if (child.record.class_id != kCueClass)
                    continue;
                ++cue_position;
                CueLevels cue;
                cue.cue_position = cue_position;

                const std::size_t body = child.record.end_offset > child.record.payload_offset
                                             ? child.record.end_offset - child.record.payload_offset
                                             : 0;
                std::size_t pos = child.record.payload_offset + kCueRecordStart;
                const std::size_t end = child.record.payload_offset + body;
                while (pos + kCueRecordSize <= end) {
                    const std::uint32_t flags = read_u32(container, pos);
                    if (!is_level_flags(flags)) {
                        pos += 4; // not a record start: resynchronise by one word
                        continue;
                    }
                    const std::uint32_t id = read_u32(container, pos + kCueRecordId);
                    const float value = read_f32(container, pos + kCueRecordValue);
                    // An id outside the channel table names nothing this show has.
                    // Clamping it would write a number onto a neighbouring address.
                    if (id < addresses.size()) {
                        CueLevel level;
                        level.address = addresses[id];
                        level.value = value;
                        level.percent = (flags & kPercentBit) != 0;
                        cue.levels.push_back(level);
                    }
                    pos += kCueRecordSize;
                }
                out[sequence].push_back(std::move(cue));
            }
        }
        for (const auto& child : n.children)
            walk(child);
    };
    for (const auto& r : roots)
        walk(r);
    return result;
}

} // namespace gma2

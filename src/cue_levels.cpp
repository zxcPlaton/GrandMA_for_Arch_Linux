#include "gma2/cue_levels.hpp"

#include <cstring>
#include <functional>
#include <set>

namespace gma2 {

namespace {

constexpr std::uint32_t kSequenceClass = 93;
constexpr std::uint32_t kCueClass = 95;
constexpr std::uint32_t kFixtureClass = 45;
constexpr std::uint32_t kSubfixtureClass = 46;
constexpr std::uint32_t kChannelClass = 47;

// First DMX address of a subfixture's channel block, 1-based.
constexpr std::size_t kSubfixtureAddress = 32;
// A channel's own DMX address, 0-based, for fixtures whose channels hang directly
// off the fixture with no subfixture. Same field the patch loader uses.
constexpr std::size_t kChannelAddress = 28;

constexpr std::size_t kCueRecordStart = 64;
constexpr std::size_t kCueRecordSize = 20;
constexpr std::size_t kCueRecordId = 12;
constexpr std::size_t kCueRecordValue = 16;

constexpr std::uint32_t kLevelFlagsMask = 0x0000ffffu;
constexpr std::uint32_t kLevelFlagsValue = 0x00002001u;
constexpr std::uint32_t kNotALevelFlags = 0x00312001u;
constexpr std::uint32_t kPercentBit = 0x00200000u;

std::uint32_t read_u32(const Container& c, std::size_t pos) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i)
        v |= static_cast<std::uint32_t>(c.bytes[pos + static_cast<std::size_t>(i)]) << (8 * i);
    return v;
}

float read_f32(const Container& c, std::size_t pos) {
    const std::uint32_t raw = read_u32(c, pos);
    float v = 0.0f;
    std::memcpy(&v, &raw, sizeof v);
    return v;
}

bool is_level_flags(std::uint32_t flags) {
    return (flags & kLevelFlagsMask) == kLevelFlagsValue && flags != kNotALevelFlags;
}

// id -> address, in the DFS order the ids index. 0 means "this channel has no patch".
//
// A fixture is patched when one of its children is a DB_SUBFIXTURE, whose +32 field is
// the first DMX address of the fixture's block. Every channel of that fixture then
// occupies base + its own DFS index. Measured on three shows: the theatre show gives
// 14/14 cues with no address collision and a credible RGB picture, and Mean Girls gives
// 314/314. A fixture with no subfixture has no patch anywhere in the file, so its
// channels are reported unpatched rather than laid over some neighbouring block.
struct ChannelMap {
    std::vector<std::uint16_t> address; // index = id
    std::size_t patched = 0;
    std::size_t unpatched = 0;
};

ChannelMap build_channel_map(const Container& c, const std::vector<TreeNode>& roots) {
    ChannelMap map;
    std::function<void(const TreeNode&)> walk = [&](const TreeNode& n) {
        if (n.record.class_id != kFixtureClass) {
            for (const auto& child : n.children)
                walk(child);
            return;
        }
        std::uint16_t base = 0;
        bool patched = false;
        bool has_subfixture = false;
        for (const auto& child : n.children) {
            if (child.record.class_id == kSubfixtureClass) {
                has_subfixture = true;
                const auto raw = read_u32(c, child.record.payload_offset + kSubfixtureAddress);
                // A subfixture may exist and be unpatched: measured, the word is all
                // ones there. Taking the first subfixture blindly put every channel of
                // such a fixture on the wrapped address 65535, so the first *patched*
                // one wins instead.
                if (raw != 0 && raw != 0xffffffffu) {
                    base = static_cast<std::uint16_t>(raw & 0xffffu);
                    patched = base != 0;
                    break;
                }
            }
        }
        std::size_t index = 0;
        // Address of each channel when the fixture has no subfixture at all: every
        // multi-channel fixture stores its own 0-based address per channel at +28.
        // Missing this made every followed channel unpatched, so cue levels for
        // movers and RGB fixtures had no address to land on and were dropped.
        bool direct = false;
        std::function<void(const TreeNode&)> channels = [&](const TreeNode& m) {
            if (m.record.class_id == kChannelClass) {
                std::uint16_t addr = 0;
                if (patched) {
                    addr = static_cast<std::uint16_t>(base + index);
                } else if (!has_subfixture) {
                    // The two patch shapes are exclusive. An unpatched subfixture means
                    // this fixture has no address of that kind; its channels must not
                    // then be read through the other shape, or a zero field would turn
                    // into address 1 and a dark fixture would light something.
                    direct = true;
                    const auto raw = read_u32(c, m.record.payload_offset + kChannelAddress);
                    if (raw != 0xffffffffu && raw < 512u)
                        addr = static_cast<std::uint16_t>(raw + 1u);
                }
                (void)direct;
                if (addr != 0) {
                    map.address.push_back(addr);
                    ++map.patched;
                } else {
                    map.address.push_back(0);
                    ++map.unpatched;
                }
                ++index;
                return;
            }
            for (const auto& y : m.children)
                channels(y);
        };
        for (const auto& child : n.children)
            channels(child);
    };
    for (const auto& r : roots)
        walk(r);
    return map;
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
    const ChannelMap channels = build_channel_map(container, roots);

    CueLevelDecode result;
    result.patched_channels = channels.patched;
    result.unpatched_channels = channels.unpatched;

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
                if (body < kCueRecordStart) {
                    // Nothing to decode; an empty cue is honest, not an error.
                    out[sequence].push_back(std::move(cue));
                    continue;
                }
                std::set<std::uint16_t> written;
                bool trusted = true;
                while (pos + kCueRecordSize <= end) {
                    const std::uint32_t flags = read_u32(container, pos);
                    if (!is_level_flags(flags)) {
                        pos += 4; // not a record start: resynchronise by one word
                        continue;
                    }
                    const std::uint32_t id = read_u32(container, pos + kCueRecordId);
                    const float value = read_f32(container, pos + kCueRecordValue);
                    pos += kCueRecordSize;
                    if (id >= channels.address.size())
                        continue; // names nothing this show has
                    const std::uint16_t address = channels.address[id];
                    if (address == 0) {
                        // The show never patched this channel; there is no wire to put
                        // the value on. Not a fault of the cue, and not a number to
                        // invent either -- it simply cannot be output.
                        continue;
                    }
                    if (!written.insert(address).second) {
                        // Two records in one cue claim one address. Writing both would
                        // make the later win silently. Refuse the cue.
                        trusted = false;
                        continue;
                    }
                    CueLevel level;
                    level.address = address;
                    level.id = id;
                    level.value = value;
                    level.percent = (flags & kPercentBit) != 0;
                    cue.levels.push_back(level);
                }
                cue.trusted = trusted;
                if (!trusted)
                    ++result.untrusted_cues;
                out[sequence].push_back(std::move(cue));
            }
        }
        for (const auto& child : n.children)
            walk(child);
    };
    for (const auto& r : roots)
        walk(r);

    result.address_map_reliable = result.untrusted_cues == 0;
    return result;
}

namespace {

void write_f32(Container& c, std::size_t pos, float v) {
  std::uint32_t raw = 0;
  std::memcpy(&raw, &v, sizeof raw);
  for (int i = 0; i < 4; ++i)
    c.bytes[pos + static_cast<std::size_t>(i)] =
        static_cast<std::byte>((raw >> (8 * i)) & 0xFFu);
}

} // namespace

// Writing a cue level, which needs no byte shifting at all.
//
// A level is a 20-byte record inside the cue's payload: [flags][id][float value][filler].
// The record's length never changes when the value changes, so no endpoint moves and the
// whole class of bugs that comes with insertion does not apply here. That is why writing a
// level is a much smaller operation than writing a name, and why it can be verified by
// re-reading the cue: the decoder is the oracle.
std::size_t write_cue_level(Container& container, std::size_t cue_payload_offset,
                            std::size_t cue_payload_end, std::uint32_t channel_id,
                            float value) {
  // Bounds come from the cue's OWN end, not the end of the container. Using the container end
  // made this read straight through every following cue: on a real show it reported 2 records
  // for id 0 in a cue whose payload is only 308 bytes and whose picture is 294 levels, and
  // the write landed in a different cue entirely, so the value never appeared where it was
  // asked for.
  //
  // The resynchronisation by 4 bytes mirrors decode_cue_levels exactly. Stopping at the first
  // non-level word is not what the reader does, and a writer that disagrees with the reader
  // about where records are is worse than no writer.
  std::size_t written = 0;
  for (std::size_t pos = cue_payload_offset + kCueRecordStart;
       pos + kCueRecordSize <= cue_payload_end;) {
    const std::uint32_t flags = read_u32(container, pos);
    if (!is_level_flags(flags)) {
      pos += 4;
      continue;
    }
    const std::uint32_t id = read_u32(container, pos + kCueRecordId);
    if (id == channel_id) {
      write_f32(container, pos + kCueRecordValue, value);
      ++written;
    }
    pos += kCueRecordSize;
  }
  return written;
}
} // namespace gma2

#include "gma2/cue_levels.hpp"

#include <algorithm>
#include <cstring>
#include <functional>
#include <set>

namespace gma2 {

namespace {

constexpr std::uint32_t kSequenceClass = 93;
constexpr std::uint32_t kCueClass = 95;
constexpr std::uint32_t kFixtureClass = 45;
constexpr std::uint32_t kChannelClass = 47;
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

// Refuse malformed/truncated records instead of reading adjacent payload bytes.
bool read_channel_address(const Container& c, const TreeNode& n, std::uint32_t& raw) {
    const auto p = n.record.payload_offset;
    const auto end = n.record.end_offset;
    if (p > end || end > c.bytes.size() || end - p < kChannelAddress + 4)
        return false;
    raw = read_u32(c, p + kChannelAddress);
    return true;
}

} // namespace

std::vector<NativeFixturePatch>
resolve_native_patch(const Container& c, const std::vector<TreeNode>& roots) {
    std::vector<NativeFixturePatch> out;
    std::function<void(const TreeNode&)> visit = [&](const TreeNode& n) {
        if (n.record.class_id != kFixtureClass) {
            for (const auto& y : n.children)
                visit(y);
            return;
        }
        NativeFixturePatch f;
        f.fixture = &n;
        bool malformed = false;
        std::set<std::uint16_t> used;
        std::function<void(const TreeNode&)> scan = [&](const TreeNode& m) {
            if (m.record.class_id == kChannelClass) {
                f.channels.push_back(&m);
                std::uint32_t raw = 0;
                std::uint16_t addr = 0;
                if (!read_channel_address(c, m, raw)) {
                    malformed = true;
                } else if (raw != 0xffffffffu) {
                    if (raw >= 512) {
                        malformed = true;
                    } else {
                        addr = static_cast<std::uint16_t>(raw + 1);
                        if (!used.insert(addr).second)
                            malformed = true;
                    }
                }
                f.addresses.push_back(addr);
                return;
            }
            for (const auto& y : m.children)
                scan(y);
        };
        for (const auto& y : n.children)
            scan(y);
        if (!used.empty()) {
            f.base = *used.begin();
            if (used.size() != f.channels.size() ||
                static_cast<std::size_t>(*used.rbegin() - f.base + 1) != used.size())
                malformed = true;
            f.status = NativePatchStatus::Valid;
        }
        if (malformed)
            f.status = NativePatchStatus::Refused;
        out.push_back(std::move(f));
    };
    for (const auto& r : roots)
        visit(r);
    // Compare *all* claimed addresses, including malformed blocks, so a valid-looking
    // fixture cannot silently take ownership of a channel another record claims.
    std::map<std::uint16_t, std::size_t> owner;
    for (std::size_t i = 0; i < out.size(); ++i)
        for (const auto address : out[i].addresses) {
            if (address == 0)
                continue;
            const auto [it, fresh] = owner.emplace(address, i);
            if (!fresh && it->second != i) {
                out[i].status = NativePatchStatus::Refused;
                out[it->second].status = NativePatchStatus::Refused;
            }
        }
    return out;
}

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
    struct Channel { std::uint16_t address; bool refused; };
    std::vector<Channel> channels;
    CueLevelDecode result;
    for (const auto& fixture : resolve_native_patch(container, roots))
        for (const auto address : fixture.addresses) {
            const bool refused = fixture.status == NativePatchStatus::Refused;
            const auto resolved = fixture.status == NativePatchStatus::Valid ? address : std::uint16_t{0};
            channels.push_back({resolved, refused});
            if (resolved) ++result.patched_channels;
            else ++result.unpatched_channels;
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
                    if (id >= channels.size())
                        continue; // names nothing this show has
                    if (channels[id].refused) {
                        trusted = false;
                        continue;
                    }
                    const std::uint16_t address = channels[id].address;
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

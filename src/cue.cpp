#include "gma2/cue.hpp"
#include "gma2/tree.hpp"
#include <cstring>
#include <exception>
#include <span>
#include <utility>

namespace gma2 {
namespace {

// Base header before class properties: the recovered base header is 16 bytes
// for legacy records and 24 for modern ones, then the object identity words.
// The proven name position is payload + 20 on the legacy demo shows.
constexpr std::size_t kNameOffsetLegacy = 20;

bool legacy_version(const Container& c) {
  const auto v = parse_header(c.bytes);
  const std::uint32_t packed = (static_cast<std::uint32_t>(v.major) << 24U) |
                               (static_cast<std::uint32_t>(v.minor) << 16U) |
                               (static_cast<std::uint32_t>(v.patch) << 8U) | v.build;
  return packed < 0x02075300U;
}

} // namespace

namespace {
// Walks one object body for every MA-server string (u32 LE length + exact bytes).
// Requires >= 2 letters so binary noise is rejected, and rejects control bytes.
std::vector<std::string> scan_body(const Container& container, const RootRecord& record) {
  std::vector<std::string> out;
  const std::size_t begin = record.payload_offset;
  const std::size_t end = record.end_offset;
  if (end <= begin || end > container.bytes.size())
    return out;

  for (std::size_t i = begin; i + 4 <= end; ++i) {
    std::uint32_t len = 0;
    for (int b = 0; b < 4; ++b) {
      const unsigned char bi = static_cast<unsigned char>(container.bytes[i + b]);
      len |= static_cast<std::uint32_t>(bi) << (8 * b);
    }
    if (len < 3 || len > 200)
      continue;
    if (i + 4 + len > end)
      continue;

    std::string text;
    text.reserve(len);
    bool printable = true;
    for (std::size_t k = 0; k < len; ++k) {
      const unsigned char ch = static_cast<unsigned char>(container.bytes[i + 4 + k]);
      if (ch < 0x20 || ch >= 0x7F) {
        printable = false;
        break;
      }
      text.push_back(static_cast<char>(ch));
    }
    if (!printable)
      continue;

    int letters = 0;
    for (const unsigned char ch : text)
      if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))
        ++letters;
    if (letters >= 2)
      out.push_back(std::move(text));
  }
  return out;
}
} // namespace

std::vector<std::string> scan_object_name_candidates(const Container& container,
                                                    const RootRecord& record) {
  return scan_body(container, record);
}

std::optional<std::string> read_object_name(const Container& container,
                                            const RootRecord& record) {
  if (!legacy_version(container)) {
    // Modern bodies keep the name inside a nested block, so the fixed legacy
    // offset cannot reach it. Scan for the proven MA string grammar instead.
    //
    // Only a unique candidate is accepted: when a body yields several
    // length-prefixed strings there is no evidence which one is `name`, and
    // returning the first would be a guess dressed as data.
    const auto candidates = scan_body(container, record);
    if (candidates.size() == 1)
      return candidates.front();
    return std::nullopt;
  }
  const std::size_t pos = record.payload_offset + kNameOffsetLegacy;
  if (record.end_offset <= pos || record.end_offset > container.bytes.size())
    return std::nullopt;

  BinaryReader reader(std::span<const std::byte>(container.bytes)
                          .subspan(pos, record.end_offset - pos));
  std::optional<std::string> text;
  try {
    text = reader.read_ma_string();
  } catch (const std::exception&) {
    return std::nullopt;
  }
  if (!text || text->empty())
    return std::nullopt;
  // Reject control bytes: a valid stored name is inert text.
  for (const unsigned char ch : *text) {
    if (ch < 0x20 && ch != '\t') {
      return std::nullopt;
    }
  }
  return text;
}

namespace {
void collect(const Container& container, const TreeNode& n, std::uint32_t class_id,
             std::vector<NamedObject>& out) {
  if (n.record.class_id == class_id)
    out.push_back({class_id, n.record.header_offset, read_object_name(container, n.record)});
  for (const auto& c : n.children)
    collect(container, c, class_id, out);
}
} // namespace

std::vector<NamedObject> collect_named(const Container& container, std::uint32_t class_id) {
  std::vector<NamedObject> out;
  for (const auto& r : build_tree(container))
    collect(container, r, class_id, out);
  return out;
}

namespace {

constexpr std::uint32_t kSequenceClass = 93; // DB_SEQUENCE
constexpr std::uint32_t kCueClass = 95;      // DB_CUE
constexpr std::uint32_t kCuePartClass = 96;  // DB_CUE_PART

// Timing slots inside a DB_CUE_PART body, proven on a purpose-built show whose
// cue carries fade 2.5 and delay 1.0: those exact values appear here.
constexpr std::size_t kPartInFade = 0x2c;
constexpr std::size_t kPartOutFade = 0x30;
constexpr std::size_t kPartInDelay = 0x34;
constexpr std::size_t kPartOutDelay = 0x38;
// The slots are only valid for the canonical part shape. In one 515-part show,
// 35 bodies were longer and held unrelated data at 0x2c, so they must not be
// read. 196 was the shape every cue part had in the shows measured when this was
// written -- but theatre_demo_show's 17 parts are 198..228 bytes, and reading
// 0x2c..0x38 there yields 3.000, 2.000, a 7.27e31 misread and -1 sentinels. The
// guard is therefore doing its job: it refuses rather than misreads.
//
// The cost is real and stated rather than hidden: that show gets NO recovered
// timing (measured timing_recovered=0 over 14 cues with 17 parts). A generic
// offset was SEARCHED for and not found: every 4-byte offset from the body start
// and from the body end gave values that are 0.000 in essentially every part (so
// there is nothing staged to recover) or implausible ones. Inventing an offset
// would put a made-up fade into a cue sheet, which is worse than an empty cell.
constexpr std::size_t kCanonicalPartBody = 196;
constexpr float kUnset = -1.0f;

std::optional<double> read_slot(const Container& container, const RootRecord& rec,
                                std::size_t offset) {
  const std::size_t pos = rec.payload_offset + offset;
  if (pos + 4 > rec.end_offset || pos + 4 > container.bytes.size())
    return std::nullopt;
  std::uint32_t bits = 0;
  for (int i = 0; i < 4; ++i) {
    const unsigned char byte = static_cast<unsigned char>(container.bytes[pos + i]);
    bits |= static_cast<std::uint32_t>(byte) << (8 * i);
  }
  float value = 0.0f;
  std::memcpy(&value, &bits, sizeof value);
  if (value == kUnset)
    return std::nullopt; // "not set" sentinel written only for values >= 0.0
  if (!(value >= 0.0f) || value > 3600.0f)
    return std::nullopt; // never report garbage as a time
  return static_cast<double>(value);
}

CueTiming read_timing(const Container& container, const TreeNode& cue) {
  CueTiming out;
  for (const auto& c : cue.children) {
    if (c.record.class_id != kCuePartClass)
      continue;
    const std::size_t body = c.record.end_offset > c.record.payload_offset
                                 ? c.record.end_offset - c.record.payload_offset
                                 : 0;
    if (body != kCanonicalPartBody)
      continue; // different shape: offsets 0x2c..0x38 mean something else
    out.in_fade = read_slot(container, c.record, kPartInFade);
    out.out_fade = read_slot(container, c.record, kPartOutFade);
    out.in_delay = read_slot(container, c.record, kPartInDelay);
    out.out_delay = read_slot(container, c.record, kPartOutDelay);
    out.recovered = true;
    break; // timings of the first part describe the cue
  }
  return out;
}

void collect_cues(const Container& container, const TreeNode& n, std::vector<CueEntry>& out) {
  if (n.record.class_id == kCueClass) {
    CueEntry entry;
    entry.position = out.size() + 1;
    entry.header_offset = n.record.header_offset;
    entry.name = read_object_name(container, n.record);
    // Structural facts only: these come from the record boundaries and the
    // proven child decoding, not from interpreted property fields.
    entry.body_size = n.record.end_offset > n.record.payload_offset
                          ? n.record.end_offset - n.record.payload_offset
                          : 0;
    entry.child_count = n.children.size();
    entry.children_decoded = n.children_decoded;
    for (const auto& c : n.children) {
      if (c.record.class_id == kCuePartClass)
        ++entry.part_count;
    }
    entry.timing = read_timing(container, n);
    out.push_back(std::move(entry));
  }
  for (const auto& c : n.children)
    collect_cues(container, c, out);
}

void collect_sequences(const Container& container, const TreeNode& n,
                       std::vector<SequenceEntry>& out) {
  if (n.record.class_id == kSequenceClass) {
    SequenceEntry entry;
    entry.position = out.size() + 1;
    entry.header_offset = n.record.header_offset;
    entry.name = read_object_name(container, n.record);
    // Cues live under the sequence; recurse to find them at any nesting level.
    collect_cues(container, n, entry.cues);
    out.push_back(std::move(entry));
    return; // do not also treat nested sequences as siblings
  }
  for (const auto& c : n.children)
    collect_sequences(container, c, out);
}

} // namespace

std::vector<SequenceEntry> read_sequences_from(const Container& container,
                                              const std::vector<TreeNode>& roots) {
  std::vector<SequenceEntry> out;
  for (const auto& r : roots)
    collect_sequences(container, r, out);
  return out;
}

std::vector<SequenceEntry> read_sequences(const Container& container) {
  return read_sequences_from(container, build_tree(container));
}

} // namespace gma2

#include "gma2/cue.hpp"
#include "gma2/tree.hpp"
#include <span>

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

std::optional<std::string> read_object_name(const Container& container,
                                            const RootRecord& record) {
  if (!legacy_version(container))
    return std::nullopt; // modern layout not proven for this field yet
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

} // namespace gma2

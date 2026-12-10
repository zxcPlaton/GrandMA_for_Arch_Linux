#include "gma2/tree.hpp"
#include "gma2/class_catalog.hpp"
#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace gma2 {
namespace {

bool endpoint_width_64(const Container& c) {
  const auto v = parse_header(c.bytes);
  const std::uint32_t packed = (static_cast<std::uint32_t>(v.major) << 24U) |
                               (static_cast<std::uint32_t>(v.minor) << 16U) |
                               (static_cast<std::uint32_t>(v.patch) << 8U) | v.build;
  return packed >= 0x02075300U;
}

struct Candidate {
  std::vector<RootRecord> children;
  bool all_ids_known = true;
};

// Parses a child block starting at absolute offset `start`, which must consume
// exactly `end`. Returns false for any malformed or non-exact block.
bool try_parse_children(std::span<const std::byte> data, std::size_t start, std::size_t end,
                        bool wide, std::size_t max_children, Candidate& out) {
  out.children.clear();
  out.all_ids_known = true;
  if (end < start + 4)
    return false;

  BinaryReader reader(data.subspan(start, end - start));
  std::uint32_t count = 0;
  try {
    count = reader.read_u32();
  } catch (const std::exception&) {
    return false;
  }
  if (count == 0 || count > max_children)
    return false;

  // Smallest possible child: id (4) + endpoint (4 or 8).
  const std::size_t min_child = wide ? 12U : 8U;
  if (static_cast<std::size_t>(count) * min_child > reader.remaining())
    return false;

  std::size_t last_end = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::size_t offset = start + reader.position();
    std::uint32_t id = 0;
    std::uint64_t endpoint = 0;
    try {
      id = reader.read_u32();
      if (id == 0) {
        // Null slot: no following record.
        out.children.push_back({0, offset, start + reader.position(), start + reader.position()});
        continue;
      }
      endpoint = wide ? reader.read_u64() : static_cast<std::uint64_t>(reader.read_u32());
    } catch (const std::exception&) {
      return false;
    }
    const std::size_t payload = start + reader.position();
    if (endpoint < payload || endpoint > end)
      return false;
    const auto child_end = static_cast<std::size_t>(endpoint);
    // Endpoints must advance: overlapping children cannot be a real tree.
    if (child_end < last_end)
      return false;
    if (lookup_class(id) == nullptr)
      out.all_ids_known = false;
    out.children.push_back({id, offset, payload, child_end});
    last_end = child_end;
    try {
      (void)reader.read_bytes(child_end - payload);
    } catch (const std::exception&) {
      return false;
    }
  }
  // The decisive test: the block must end exactly at the object's end.
  return reader.remaining() == 0;
}

} // namespace

bool decode_children(const Container& container, const RootRecord& parent,
                     std::vector<RootRecord>& out, std::size_t max_children) {
  out.clear();
  if (parent.end_offset <= parent.payload_offset)
    return false;
  const bool wide = endpoint_width_64(container);
  const std::span<const std::byte> data(container.bytes);

  Candidate best;
  bool have_best = false;

  // Try every possible start of a child block inside the payload. A wrong start
  // cannot reproduce an exact end plus advancing endpoints, so false positives
  // are rare; among survivors prefer the largest block whose ids are all known.
  for (std::size_t start = parent.payload_offset; start + 4 <= parent.end_offset; ++start) {
    Candidate c;
    if (!try_parse_children(data, start, parent.end_offset, wide, max_children, c))
      continue;

    const bool better = !have_best ||
                        (c.all_ids_known && !best.all_ids_known) ||
                        (c.all_ids_known == best.all_ids_known &&
                         c.children.size() > best.children.size());
    if (better) {
      best = std::move(c);
      have_best = true;
    }
    if (best.all_ids_known && best.children.size() >= 2)
      break; // a multi-child block with known ids is decisive
  }

  if (!have_best)
    return false;
  out = std::move(best.children);
  return true;
}

namespace {
TreeNode build_node(const Container& container, const RootRecord& record, std::size_t depth,
                    std::size_t max_depth, std::size_t max_nodes, std::size_t& used) {
  TreeNode node;
  node.record = record;
  if (depth >= max_depth || used >= max_nodes)
    return node;

  std::vector<RootRecord> children;
  if (!decode_children(container, record, children))
    return node;

  node.children_decoded = true;
  for (const auto& child : children) {
    if (used >= max_nodes)
      break;
    ++used;
    node.children.push_back(build_node(container, child, depth + 1, max_depth, max_nodes, used));
  }
  return node;
}
} // namespace

std::vector<TreeNode> build_tree(const Container& container, std::size_t max_depth,
                                 std::size_t max_nodes) {
  const auto roots = index_show_roots(container);
  std::vector<TreeNode> out;
  std::size_t used = roots.size();
  out.reserve(roots.size());
  for (const auto& r : roots)
    out.push_back(build_node(container, r, 0, max_depth, max_nodes, used));
  return out;
}

namespace {
void walk(const TreeNode& n, std::size_t depth, TreeStats& s) {
  ++s.nodes;
  s.max_depth = std::max(s.max_depth, depth);
  if (n.children_decoded)
    ++s.decoded_children;
  for (const auto& c : n.children)
    walk(c, depth + 1, s);
}
} // namespace

TreeStats stats_of(const std::vector<TreeNode>& roots) {
  TreeStats s;
  s.roots = roots.size();
  for (const auto& r : roots)
    walk(r, 0, s);
  return s;
}

} // namespace gma2

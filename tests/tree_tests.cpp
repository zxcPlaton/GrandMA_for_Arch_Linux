#include "gma2/tree.hpp"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {

void check_tree_invariants(const gma2::Container& c, const std::vector<gma2::TreeNode>& roots) {
  // Every decoded child must lie inside its parent and end at or before it.
  for (const auto& r : roots) {
    if (!r.children_decoded)
      continue;
    assert(!r.children.empty());
    std::size_t prev_end = r.record.payload_offset;
    for (const auto& ch : r.children) {
      assert(ch.record.header_offset >= prev_end);
      assert(ch.record.end_offset <= r.record.end_offset);
      assert(ch.record.payload_offset <= ch.record.end_offset);
      assert(ch.record.end_offset <= c.bytes.size());
      prev_end = ch.record.end_offset;
    }
    check_tree_invariants(c, r.children);
  }
}

void test_real_show(const std::string& path, std::size_t min_nodes) {
  const auto container = gma2::read_container(path);
  const auto roots = gma2::build_tree(container);
  const auto st = gma2::stats_of(roots);

  assert(!roots.empty());
  assert(st.nodes > min_nodes);
  assert(st.decoded_children > 0);
  check_tree_invariants(container, roots);

  std::cout << "ok: " << path << " roots=" << st.roots << " nodes=" << st.nodes
            << " decoded=" << st.decoded_children << " depth=" << st.max_depth << "\n";
}

// --- synthetic container -------------------------------------------------
// One root (class 2) with two children (classes 3 and 4). The child block ends
// exactly at the root endpoint, which is the rule decode_children relies on.
class Builder {
public:
  void u32(std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
      bytes_.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFU));
  }
  void u64(std::uint64_t v) {
    for (int i = 0; i < 8; ++i)
      bytes_.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFU));
  }
  void raw(std::uint8_t b) { bytes_.push_back(static_cast<std::byte>(b)); }
  void patch_u32(std::size_t pos, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
      bytes_[pos + static_cast<std::size_t>(i)] =
          static_cast<std::byte>((v >> (8 * i)) & 0xFFU);
  }
  std::size_t size() const { return bytes_.size(); }
  std::vector<std::byte>& bytes() { return bytes_; }

private:
  std::vector<std::byte> bytes_;
};

void test_synthetic_exact_block() {
  Builder b;
  // "MA DATA" envelope, 12 bytes total.
  const std::string magic = "MA DATA";
  for (const char ch : magic)
    b.raw(static_cast<std::uint8_t>(ch));
  b.u32(0x00010000U); // legacy version word

  const std::size_t root_header = b.size();
  b.u32(2);                                   // root class
  const std::size_t root_end_field = b.size();
  b.u32(0);                                   // patched later
  const std::size_t root_payload = b.size();
  for (int i = 0; i < 8; ++i)
    b.raw(0);                                 // opaque root properties

  b.u32(2);                                   // child count
  // child 1
  b.u32(3);
  const std::size_t c1_end_field = b.size();
  b.u32(0);
  b.raw(1);
  b.raw(2);
  const std::size_t c1_end = b.size();
  // child 2
  b.u32(4);
  const std::size_t c2_end_field = b.size();
  b.u32(0);
  b.raw(3);
  const std::size_t c2_end = b.size();

  b.patch_u32(c1_end_field, static_cast<std::uint32_t>(c1_end));
  b.patch_u32(c2_end_field, static_cast<std::uint32_t>(c2_end));
  b.patch_u32(root_end_field, static_cast<std::uint32_t>(c2_end));

  gma2::Container c{};
  c.version = gma2::parse_header(b.bytes());
  c.bytes = b.bytes();
  c.gzip = false;

  const gma2::RootRecord parent{2, root_header, root_payload, c2_end};
  std::vector<gma2::RootRecord> kids;
  const bool ok = gma2::decode_children(c, parent, kids);
  assert(ok);
  assert(kids.size() == 2);
  assert(kids[0].class_id == 3);
  assert(kids[1].class_id == 4);
  assert(kids[1].end_offset == c2_end);
  std::cout << "ok: synthetic exact child block is accepted\n";
}

// The same bytes with the root endpoint one byte short must NOT decode.
void test_synthetic_short_block_rejected() {
  Builder b;
  const std::string magic = "MA DATA";
  for (const char ch : magic)
    b.raw(static_cast<std::uint8_t>(ch));
  b.u32(0x00010000U);

  const std::size_t root_header = b.size();
  b.u32(2);
  const std::size_t root_end_field = b.size();
  b.u32(0);
  const std::size_t root_payload = b.size();
  b.u32(2);
  b.u32(3);
  const std::size_t c1_end_field = b.size();
  b.u32(0);
  b.raw(1);
  b.raw(2);
  const std::size_t c1_end = b.size();
  b.u32(4);
  const std::size_t c2_end_field = b.size();
  b.u32(0);
  b.raw(3);
  const std::size_t c2_end = b.size();

  b.patch_u32(c1_end_field, static_cast<std::uint32_t>(c1_end));
  b.patch_u32(c2_end_field, static_cast<std::uint32_t>(c2_end));
  // Root claims to end one byte before the real end: not exact.
  b.patch_u32(root_end_field, static_cast<std::uint32_t>(c2_end - 1));

  gma2::Container c{};
  c.version = gma2::parse_header(b.bytes());
  c.bytes = b.bytes();
  c.gzip = false;

  const gma2::RootRecord parent{2, root_header, root_payload, c2_end - 1};
  std::vector<gma2::RootRecord> kids;
  const bool ok = gma2::decode_children(c, parent, kids);
  assert(!ok);
  assert(kids.empty());
  std::cout << "ok: non-exact child block is rejected\n";
}

} // namespace

int main(int argc, char** argv) {
  test_synthetic_exact_block();
  test_synthetic_short_block_rejected();
  for (int i = 1; i < argc; ++i)
    test_real_show(argv[i], 100);
  std::cout << "all tree tests passed\n";
  return 0;
}

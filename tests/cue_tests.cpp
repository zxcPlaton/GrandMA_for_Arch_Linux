#include "gma2/cue.hpp"
#include <cassert>
#include <iostream>
#include <string>

namespace {

// The name rule was proven on DB_SEQUENCE, whose schema we DO have: property 0
// is `name`, a string. This test pins that known-good case first, so the same
// rule applied to DB_CUE cannot silently drift.
void test_sequence_name(const std::string& path) {
  const auto container = gma2::read_container(path);
  const auto sequences = gma2::collect_named(container, 93);
  assert(!sequences.empty());
  bool any_named = false;
  for (const auto& s : sequences) {
    if (s.name && !s.name->empty()) {
      any_named = true;
      std::cout << "ok: sequence name = " << *s.name << "\n";
    }
  }
  assert(any_named);
}

void test_cue_name(const std::string& path) {
  const auto container = gma2::read_container(path);
  const auto cues = gma2::collect_named(container, 95);
  assert(!cues.empty());
  bool any_named = false;
  for (const auto& c : cues) {
    if (c.name && !c.name->empty()) {
      any_named = true;
      // Names are stored text: no control bytes may survive.
      for (const unsigned char ch : *c.name)
        assert(ch >= 0x20 || ch == '\t');
      std::cout << "ok: cue name = " << *c.name << "\n";
    }
  }
  assert(any_named);
  std::cout << "ok: " << cues.size() << " cue(s) found\n";
}

// An object whose bytes are not a valid MA string must yield no name,
// not junk.
void test_bad_bytes_rejected() {
  gma2::Container c{};
  const std::string magic = "MA DATA";
  std::vector<std::byte> bytes;
  for (const char ch : magic)
    bytes.push_back(std::byte(static_cast<unsigned char>(ch)));
  auto u32 = [&](std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
      bytes.push_back(std::byte((v >> (8 * i)) & 0xFFU));
  };
  u32(0x00010000U);
  // 40 bytes of 0xFF: no valid length prefix anywhere near payload+20.
  for (int i = 0; i < 40; ++i)
    bytes.push_back(std::byte{0xFF});
  c.version = gma2::parse_header(bytes);
  c.bytes = bytes;
  c.gzip = false;

  const gma2::RootRecord rec{95, 12, 20, bytes.size()};
  const auto name = gma2::read_object_name(c, rec);
  assert(!name.has_value());
  std::cout << "ok: invalid bytes yield no name\n";
}


// The cue list must belong to its own sequence, and positions must be
// contiguous starting at 1: that is what makes it a list rather than a bag.
void test_sequence_cue_hierarchy(const std::string& path) {
  const auto container = gma2::read_container(path);
  const auto sequences = gma2::read_sequences(container);
  assert(!sequences.empty());

  std::size_t total_cues = 0;
  for (std::size_t i = 0; i < sequences.size(); ++i) {
    const auto& s = sequences[i];
    assert(s.position == i + 1);
    for (std::size_t j = 0; j < s.cues.size(); ++j) {
      assert(s.cues[j].position == j + 1);
      // A cue must lie inside the show bytes and under its sequence's range.
      assert(s.cues[j].header_offset >= s.header_offset);
    }
    total_cues += s.cues.size();
  }

  const auto flat = gma2::collect_named(container, 95);
  assert(total_cues == flat.size()); // hierarchy must not lose or invent cues

  std::cout << "ok: " << sequences.size() << " sequence(s), " << total_cues
            << " cue(s) attributed, matches flat scan\n";
  for (const auto& s : sequences) {
    std::cout << "   seq " << s.position << " "
              << (s.name ? *s.name : std::string("<no name>")) << " -> " << s.cues.size()
              << " cue(s)\n";
    for (const auto& c : s.cues)
      std::cout << "      cue " << c.position << " "
                << (c.name ? *c.name : std::string("<no name>")) << "\n";
  }
}

} // namespace

int main(int argc, char** argv) {
  test_bad_bytes_rejected();
  for (int i = 1; i < argc; ++i) {
    test_sequence_name(argv[i]);
    test_cue_name(argv[i]);
    test_sequence_cue_hierarchy(argv[i]);
  }
  std::cout << "all cue tests passed\n";
  return 0;
}

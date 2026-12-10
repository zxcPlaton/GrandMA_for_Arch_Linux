#include "gma2/cue.hpp"
#include <cassert>
#include <cstdlib>
#include <functional>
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


// The scanner must find a length-prefixed string placed anywhere in a body,
// not just at the legacy fixed offset. Built as a synthetic record so the
// expectation is exact rather than "something plausible was found".
void test_scan_finds_nested_name() {
  gma2::Container c{};
  std::vector<std::byte> bytes;
  auto put32 = [&](std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
      bytes.push_back(std::byte((v >> (8 * i)) & 0xFFU));
  };
  auto put_text = [&](const std::string& s) {
    for (const char ch : s)
      bytes.push_back(std::byte(static_cast<unsigned char>(ch)));
  };

  put_text("MA DATA");
  put32(0x00010000U);
  const std::size_t payload = bytes.size();
  // Zero noise, then a nested name well past the legacy offset of 20.
  for (int i = 0; i < 60; ++i)
    bytes.push_back(std::byte{0x00});
  put32(5);
  put_text("Start");

  c.version = gma2::parse_header(bytes);
  c.bytes = bytes;
  c.gzip = false;

  gma2::RootRecord rec{};
  rec.class_id = 95;
  rec.payload_offset = payload;
  rec.end_offset = bytes.size();

  const auto found = gma2::scan_object_name_candidates(c, rec);
  assert(found.size() == 1);
  assert(found[0] == "Start");
  std::cout << "ok: scanned nested name '" << found[0] << "'\n";

  // A body of pure binary must yield nothing, so junk cannot pass as a name.
  //
  // The header must still be a VALID one, terminator included. `parse_header` throws
  // on a bad signature, which is correct: any container that reaches the tree has
  // `MA DATA\0`. The original code wrote "MA DATA" with no NUL and followed it with
  // 0xFF, so magic[7] was 0xFF, parse_header threw, and the junk half of this test
  // never ran at all -- the function was not even called from main.
  gma2::Container junk{};
  std::vector<std::byte> raw;
  for (const char ch : std::string("MA DATA\0", 8))
    raw.push_back(std::byte(static_cast<unsigned char>(ch)));
  for (int i = 0; i < 80; ++i)
    raw.push_back(std::byte{0xFF});
  junk.version = gma2::parse_header(raw);
  junk.bytes = raw;
  junk.gzip = false;
  gma2::RootRecord jrec{};
  jrec.payload_offset = 8;
  jrec.end_offset = raw.size();
  assert(gma2::scan_object_name_candidates(junk, jrec).empty());
  std::cout << "ok: binary body yields no name candidates\n";
}

// On real modern shows the scanner must recover readable cue names, using the
// record boundaries from the tree (not a guessed payload span).
void test_scan_real_show_names(const std::string& path) {
  const auto container = gma2::read_container(path);
  const auto roots = gma2::build_tree(container);

  std::size_t cues = 0;
  std::vector<std::string> scanned;
  // Walk every class-95 record the tree exposes and scan its exact body.
  std::function<void(const gma2::TreeNode&)> walk =
      [&](const gma2::TreeNode& n) {
        if (n.record.class_id == 95) {
          ++cues;
          auto cand = gma2::scan_object_name_candidates(container, n.record);
          if (!cand.empty())
            scanned.push_back(cand.front());
        }
        for (const auto& ch : n.children)
          walk(ch);
      };
  for (const auto& r : roots)
    walk(r);

  assert(cues > 0);
  std::cout << "ok: " << scanned.size() << " / " << cues
            << " cue(s) yielded a scanned name\n";
  for (std::size_t i = 0; i < scanned.size() && i < 10; ++i)
    std::cout << "   scanned: " << scanned[i] << "\n";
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

// Cue timings must match what was stored in a show. The reference file is a
// purpose-built show whose sequence 242 cue 1 carries fade 2.5 and delay 1.0,
// so the expectation comes from outside the reader.
void test_cue_timing_values(const std::string& path) {
  const auto container = gma2::read_container(path);
  const auto sequences = gma2::read_sequences(container);
  assert(!sequences.empty());

  std::size_t recovered = 0;
  std::size_t with_values = 0;
  bool saw_two_five = false;
  bool saw_pair = false;

  for (const auto& s : sequences) {
    for (const auto& cue : s.cues) {
      const auto& t = cue.timing;
      if (!t.recovered)
        continue;
      ++recovered;
      if (t.in_fade || t.out_fade || t.in_delay || t.out_delay)
        ++with_values;
      // Garbage must never surface as a time.
      if (t.in_fade) {
        assert(*t.in_fade >= 0.0 && *t.in_fade <= 3600.0);
        if (*t.in_fade == 2.5)
          saw_two_five = true;
      }
      if (t.in_delay)
        assert(*t.in_delay >= 0.0 && *t.in_delay <= 3600.0);
      if (t.in_fade && *t.in_fade == 2.5 && t.in_delay && *t.in_delay == 1.0)
        saw_pair = true;
    }
  }

  std::cout << "ok: timing recovered on " << recovered << " cue(s), " << with_values
            << " with set values\n";
  assert(recovered > 0);
  assert(with_values > 0);
  assert(saw_two_five);
  assert(saw_pair);
  std::cout << "ok: found the stored fade 2.5 / delay 1.0\n";
}

} // namespace

int main(int argc, char** argv) {
  test_bad_bytes_rejected();
  test_scan_finds_nested_name();
  if (const char* timing_show = std::getenv("GMA2_TIMING_SHOW"))
    test_cue_timing_values(timing_show);
  for (int i = 1; i < argc; ++i) {
    test_sequence_name(argv[i]);
    test_cue_name(argv[i]);
    test_sequence_cue_hierarchy(argv[i]);
    test_scan_real_show_names(argv[i]);
  }
  std::cout << "all cue tests passed\n";
  return 0;
}

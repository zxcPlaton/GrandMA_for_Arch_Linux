// Tests for the cue browser's navigation rules.
//
// The browser is the part of the port that decides what the user sees and where
// the cursor is. It has no X11 dependency, so its rules are checked directly
// here instead of by looking at screenshots.

#include "gma2port/browser.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
  if (!ok) {
    std::printf("FAIL %s (line %d)\n", what, line);
    ++failures;
  }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

gma2::SequenceEntry make_sequence(std::size_t position, std::string name,
                                 std::size_t cue_count) {
  gma2::SequenceEntry seq;
  seq.position = position;
  seq.name = std::move(name);
  for (std::size_t i = 1; i <= cue_count; ++i) {
    gma2::CueEntry cue;
    cue.position = i;
    cue.name = "Cue " + std::to_string(i);
    seq.cues.push_back(std::move(cue));
  }
  return seq;
}

std::vector<gma2::SequenceEntry> sample_show() {
  return {make_sequence(1, "OPENERS", 3), make_sequence(2, "BALLADS", 2),
          make_sequence(3, "FINALE", 1)};
}

void test_row_generation() {
  gma2port::Browser b;
  b.load(sample_show());

  // 3 sequences + 6 cues, each cue nested under its own sequence.
  CHECK(b.rows().size() == 9);
  CHECK(b.sequence_count() == 3);
  CHECK(b.cue_count() == 6);

  CHECK(b.rows()[0].is_sequence);
  CHECK(b.rows()[0].key == "1");
  CHECK(b.rows()[0].label == "OPENERS");
  CHECK(b.rows()[0].indent == 0);

  CHECK(!b.rows()[1].is_sequence);
  CHECK(b.rows()[1].key == "1.1");
  CHECK(b.rows()[1].label == "Cue 1");
  CHECK(b.rows()[1].indent == 1);
  CHECK(b.rows()[1].sequence_index == 0);
  CHECK(b.rows()[1].cue_index == 0);

  // Cues of sequence 2 must still point at sequence 2 after sequence 1's block.
  const auto& first_of_second = b.rows()[4];
  CHECK(first_of_second.is_sequence);
  CHECK(first_of_second.key == "2");
  CHECK(b.rows()[5].key == "2.1");
  CHECK(b.rows()[5].sequence_index == 1);
}

void test_nameless_objects_get_explicit_placeholders() {
  std::vector<gma2::SequenceEntry> seqs;
  gma2::SequenceEntry seq;
  seq.position = 7;
  seq.name = std::nullopt;
  gma2::CueEntry cue;
  cue.position = 4;
  cue.name = std::nullopt;
  seq.cues.push_back(cue);
  seqs.push_back(seq);

  gma2port::Browser b;
  b.load(seqs);

  // Missing names must read as missing, not as an empty string that looks like
  // a rendering failure.
  CHECK(b.rows()[0].label == "SEQUENCE 7");
  CHECK(b.rows()[1].label == "CUE 4");
}

void test_selection_clamps_at_both_ends() {
  gma2port::Browser b;
  b.load(sample_show());

  CHECK(b.selection() == 0);
  b.move(-1);
  CHECK(b.selection() == 0); // no wrap-around at the top

  b.set_selection(8);
  b.move(1);
  CHECK(b.selection() == 8); // no wrap-around at the bottom

  b.move(-3);
  CHECK(b.selection() == 5);
}

void test_page_move_is_bounded() {
  gma2port::Browser b;
  b.load(sample_show());

  b.move_page(4);
  CHECK(b.selection() == 4);
  b.move_page(1000);
  CHECK(b.selection() == 8);
  b.move_page(-1000);
  CHECK(b.selection() == 0);

  // A page height of zero is a no-op, not a crash or a jump.
  const auto before = b.selection();
  b.move_page(0);
  CHECK(b.selection() == before);
}

void test_scroll_follows_selection() {
  gma2port::Browser b;
  b.load(sample_show());

  // 9 rows, window of 4: selection 0 keeps scroll at 0.
  b.ensure_visible(4);
  CHECK(b.scroll() == 0);

  b.set_selection(6);
  b.ensure_visible(4);
  CHECK(b.scroll() == 3); // last 4 rows: 3..6

  b.set_selection(0);
  b.ensure_visible(4);
  CHECK(b.scroll() == 0);

  // A viewport taller than the list must not scroll at all.
  b.set_selection(8);
  b.ensure_visible(50);
  CHECK(b.scroll() == 0);
}

void test_filter_is_case_insensitive_and_keeps_owner() {
  gma2port::Browser b;
  b.load(sample_show());

  b.set_filter("ballad");
  // Header BALLADS plus its two cues; nothing from the other sequences.
  CHECK(b.rows().size() == 3);
  CHECK(b.rows()[0].is_sequence);
  CHECK(b.rows()[0].label == "BALLADS");
  CHECK(b.rows()[1].key == "2.1");
  CHECK(b.rows()[2].key == "2.2");
  CHECK(b.selection() == 0);

  // Filtering by a cue key keeps its sequence header so the owner stays visible.
  b.set_filter("3.1");
  CHECK(b.rows().size() == 2);
  CHECK(b.rows()[0].label == "FINALE");
  CHECK(b.rows()[1].key == "3.1");
}

void test_filter_matching_only_header_keeps_its_cues() {
  gma2port::Browser b;
  b.load(sample_show());

  // "finale" matches the header only; its cue must still be listed, otherwise
  // a matching sequence would appear empty.
  b.set_filter("finale");
  CHECK(b.rows().size() == 2);
  CHECK(b.rows()[0].label == "FINALE");
  CHECK(b.rows()[1].key == "3.1");
}

void test_filter_with_no_matches_is_empty_not_stale() {
  gma2port::Browser b;
  b.load(sample_show());

  b.set_filter("no-such-sequence");
  CHECK(b.rows().empty());
  CHECK(b.selected_row() == nullptr);
  // Navigation on an empty list must be inert.
  b.move(1);
  b.move(-1);
  b.ensure_visible(10);
  CHECK(b.selected_row() == nullptr);

  // Clearing the filter restores the full list at the top.
  b.set_filter("");
  CHECK(b.rows().size() == 9);
  CHECK(b.selection() == 0);
}

void test_filter_resets_selection() {
  gma2port::Browser b;
  b.load(sample_show());
  b.set_selection(8);
  b.set_filter("openers");
  // The old index referred to a row that is no longer visible.
  CHECK(b.selection() == 0);
  CHECK(b.scroll() == 0);
}

void test_reload_resets_state() {
  gma2port::Browser b;
  b.load(sample_show());
  b.set_selection(8);
  b.set_filter("openers");

  b.load({make_sequence(1, "OTHER", 1)});
  CHECK(b.rows().size() == 2);
  CHECK(b.selection() == 0);
  CHECK(b.scroll() == 0);
  CHECK(b.cue_count() == 1);
}

void test_empty_show() {
  gma2port::Browser b;
  b.load({});
  CHECK(b.rows().empty());
  CHECK(b.cue_count() == 0);
  CHECK(b.sequence_count() == 0);
  CHECK(b.selected_row() == nullptr);
  b.move(1);
  CHECK(b.selection() == 0);
}

void test_last_row_stays_reachable() {
  // Regression: browser_rows() was computed from a different height than the
  // one cue_browser() clipped against, so the final row was counted as visible
  // but never drawn. Selecting the last item then left no selection band on
  // screen at all.
  gma2port::Browser b;
  std::vector<gma2::SequenceEntry> seqs;
  for (std::size_t i = 1; i <= 40; ++i)
    seqs.push_back(make_sequence(i, "S" + std::to_string(i), 1));
  b.load(seqs);

  b.set_selection(b.rows().size() - 1);
  constexpr int kRows = 10;
  b.ensure_visible(kRows);

  // The selected row must sit inside the drawn window [scroll, scroll+rows).
  CHECK(b.selection() >= b.scroll());
  CHECK(b.selection() < b.scroll() + kRows);
  CHECK(b.scroll() + kRows <= b.rows().size());
}

} // namespace

// selected_cue() must return the actual record, not something re-derived from
// the label. Sequence headers must give nullptr so the detail strip can stay
// silent instead of inventing values.
void test_selected_cue_matches_record() {
  gma2::SequenceEntry seq;
  seq.position = 1;
  seq.name = "S";
  gma2::CueEntry a;
  a.position = 1;
  a.name = "alpha";
  a.body_size = 111;
  a.part_count = 1;
  gma2::CueEntry b;
  b.position = 2;
  b.body_size = 222;
  b.part_count = 3;
  seq.cues = {a, b};

  gma2port::Browser br;
  br.load({seq});
  CHECK(br.rows().size() == 3);

  br.set_selection(0); // sequence header
  CHECK(br.selected_cue() == nullptr);

  br.set_selection(1);
  const auto* c1 = br.selected_cue();
  CHECK(c1 != nullptr);
  CHECK(c1->body_size == 111);
  CHECK(c1->part_count == 1);
  CHECK(c1->name.has_value() && *c1->name == "alpha");

  br.set_selection(2);
  const auto* c2 = br.selected_cue();
  CHECK(c2 != nullptr);
  CHECK(c2->body_size == 222);
  CHECK(c2->part_count == 3);
  CHECK(!c2->name.has_value());
}

int main() {
  test_row_generation();
  test_nameless_objects_get_explicit_placeholders();
  test_selection_clamps_at_both_ends();
  test_page_move_is_bounded();
  test_scroll_follows_selection();
  test_filter_is_case_insensitive_and_keeps_owner();
  test_filter_matching_only_header_keeps_its_cues();
  test_filter_with_no_matches_is_empty_not_stale();
  test_filter_resets_selection();
  test_reload_resets_state();
  test_empty_show();
  test_last_row_stays_reachable();
  test_selected_cue_matches_record();

  if (failures == 0)
    std::printf("browser tests: all checks passed\n");
  else
    std::printf("browser tests: %d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}

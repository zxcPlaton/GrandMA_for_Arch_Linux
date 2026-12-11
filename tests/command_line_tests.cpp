// Tests for the command line editor.
//
// The command line is how the console is actually driven, so its editing rules
// are checked here rather than inferred from a screenshot.

#include "gma2port/command_line.hpp"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
  if (!ok) {
    std::printf("FAIL %s (line %d)\n", what, line);
    ++failures;
  }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

void test_typing_appends_at_cursor() {
  gma2port::CommandLine c;
  for (const char* p = "fixture 1"; *p; ++p)
    c.insert(*p);
  CHECK(c.text() == "fixture 1");
  CHECK(c.cursor() == 9);
}

void test_editing_in_the_middle() {
  gma2port::CommandLine c;
  c.set_text("fix 1");
  c.move_home();
  c.move_right();
  c.move_right();
  c.move_right();
  // "fix| 1"
  CHECK(c.cursor() == 3);
  c.insert('t');
  CHECK(c.text() == "fixt 1");
  CHECK(c.cursor() == 4);
  c.backspace();
  CHECK(c.text() == "fix 1");
}

void test_backspace_at_start_is_inert() {
  gma2port::CommandLine c;
  c.set_text("at");
  c.move_home();
  c.backspace();
  // Must not wrap around and delete the last character.
  CHECK(c.text() == "at");
  CHECK(c.cursor() == 0);
}

void test_delete_forward_at_end_is_inert() {
  gma2port::CommandLine c;
  c.set_text("aton");
  c.delete_forward();
  CHECK(c.text() == "aton");
}

void test_movement_clamps() {
  gma2port::CommandLine c;
  c.set_text("cue 1");
  c.move_home();
  c.move_left();
  CHECK(c.cursor() == 0);
  c.move_end();
  c.move_right();
  CHECK(c.cursor() == 5);
}

void test_utf8_is_not_split() {
  gma2port::CommandLine c;
  // "é" is two bytes; a naive byte-wise backspace would leave invalid UTF-8.
  c.insert("\xC3\xA9");
  c.insert('x');
  CHECK(c.text().size() == 3);
  c.backspace(); // removes 'x'
  CHECK(c.text() == "\xC3\xA9");
  c.backspace(); // removes the whole code point
  CHECK(c.text().empty());
  CHECK(c.cursor() == 0);
}

void test_history_walks_oldest_and_restores_draft() {
  gma2port::CommandLine c;
  c.submit("clear");
  c.submit("fixture 1 at 50");

  // Typing a new draft, then pressing Up, must not lose the draft.
  c.insert('f');
  c.insert('u');
  c.history_prev();
  CHECK(c.text() == "fixture 1 at 50");
  c.history_prev();
  CHECK(c.text() == "clear");
  // Already oldest: stays there instead of wrapping to the newest.
  c.history_prev();
  CHECK(c.text() == "clear");

  c.history_next();
  CHECK(c.text() == "fixture 1 at 50");
  c.history_next();
  // Past the newest: the unfinished draft returns.
  CHECK(c.text() == "fu");
  c.history_next();
  CHECK(c.text() == "fu");
}

void test_history_next_without_walk_is_inert() {
  gma2port::CommandLine c;
  c.submit("clear");
  c.set_text("abc");
  c.history_next();
  CHECK(c.text() == "abc");
}

void test_blank_lines_are_not_stored() {
  gma2port::CommandLine c;
  c.submit("");
  CHECK(c.history().empty());
  c.history_prev();
  CHECK(c.text().empty());
}

void test_submit_clears_the_line() {
  gma2port::CommandLine c;
  c.set_text("clear");
  c.submit(c.text());
  CHECK(c.empty());
  CHECK(c.cursor() == 0);
  CHECK(c.history().size() == 1);
  CHECK(c.history()[0] == "clear");
}

void test_clear_resets_history_walk() {
  gma2port::CommandLine c;
  c.submit("a");
  c.history_prev();
  CHECK(c.text() == "a");
  c.clear();
  CHECK(c.text().empty());
  c.history_next();
  // After clear() the walk state is gone, so Down must not restore "a".
  CHECK(c.text().empty());
}

} // namespace

int main() {
  test_typing_appends_at_cursor();
  test_editing_in_the_middle();
  test_backspace_at_start_is_inert();
  test_delete_forward_at_end_is_inert();
  test_movement_clamps();
  test_utf8_is_not_split();
  test_history_walks_oldest_and_restores_draft();
  test_history_next_without_walk_is_inert();
  test_blank_lines_are_not_stored();
  test_submit_clears_the_line();
  test_clear_resets_history_walk();

  if (failures == 0)
    std::printf("command-line tests: all checks passed\n");
  else
    std::printf("command-line tests: %d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}

// Tests for the virtual programmer.
//
// The programmer must behave like the console for the commands it claims to
// support, and must refuse the ones it does not. A cheerful "ok" for Store or Go
// would be worse than an error, because it would look like the port works.

#include "gma2port/programmer.hpp"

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

gma2port::Programmer::Result run(gma2port::Programmer& p, const char* line) {
  return p.apply(gma2port::parse_command(line));
}

void test_at_absolute_sets_values() {
  gma2port::Programmer p;
  auto r = run(p, "Fixture 1 Thru 3 At 50");
  CHECK(r.ok);
  CHECK(p.value_count() == 3);
  const auto vals = p.values();
  CHECK(vals.size() == 3);
  CHECK(vals[0].number == 1);
  CHECK(vals[0].percent == 50.0);
  CHECK(vals[2].number == 3);
}

void test_at_full_and_zero() {
  gma2port::Programmer p;
  run(p, "Fixture 1 At Full");
  CHECK(p.values()[0].percent == 100.0);
  run(p, "Fixture 1 At Zero");
  CHECK(p.values()[0].percent == 0.0);
}

void test_relative_is_relative_to_staged_value() {
  gma2port::Programmer p;
  run(p, "Fixture 1 At 50");
  run(p, "Fixture 1 At +10");
  CHECK(p.values()[0].percent == 60.0);
  run(p, "Fixture 1 At -30");
  CHECK(p.values()[0].percent == 30.0);

  // Clamped, not wrapped: 90 + 50 must not become 40.
  run(p, "Fixture 1 At 90");
  run(p, "Fixture 1 At +50");
  CHECK(p.values()[0].percent == 100.0);
  run(p, "Fixture 1 At 10");
  run(p, "Fixture 1 At -50");
  CHECK(p.values()[0].percent == 0.0);
}

void test_relative_on_unset_fixture_starts_at_zero() {
  gma2port::Programmer p;
  run(p, "Fixture 9 At +25");
  // Not an invented default; the staged value simply was not there.
  CHECK(p.values()[0].percent == 25.0);
}

void test_clear_empties_everything() {
  gma2port::Programmer p;
  run(p, "Fixture 1 Thru 3 At 50");
  auto r = run(p, "Clear");
  CHECK(r.ok);
  CHECK(p.value_count() == 0);
  CHECK(p.selection().empty());
}

void test_off_removes_selected_only() {
  gma2port::Programmer p;
  run(p, "Fixture 1 Thru 3 At 50");
  auto r = run(p, "Off Fixture 2");
  CHECK(r.ok);
  CHECK(p.value_count() == 2);
  for (const auto& v : p.values())
    CHECK(v.number != 2);
}

void test_off_unknown_number_reports_zero_removed() {
  gma2port::Programmer p;
  run(p, "Fixture 1 At 50");
  // Not an error on a console, but the count must be truthful.
  CHECK(p.last_ok());
  auto r = run(p, "Off Fixture 99");
  CHECK(r.ok);
  CHECK(r.message.find("0 removed") != std::string::npos);
  CHECK(p.value_count() == 1);
}

void test_unsupported_commands_fail_loudly() {
  gma2port::Programmer p;
  const char* unsupported[] = {"Store Cue 1", "Delete Cue 1", "Label Cue 1 \"x\"",
                              "Go", "Goto Cue 1"};
  for (const char* line : unsupported) {
    auto r = run(p, line);
    if (r.ok)
      std::printf("  wrongly accepted: \"%s\" -> \"%s\"\n", line, r.message.c_str());
    CHECK(!r.ok);
    CHECK(!r.message.empty());
  }
  // And none of them may have silently changed the programmer.
  CHECK(p.value_count() == 0);
}

void test_invalid_command_reports_the_parser_error() {
  gma2port::Programmer p;
  auto r = run(p, "fixture 1 at 999");
  CHECK(!r.ok);
  CHECK(r.message.find("range") != std::string::npos);
}

void test_at_on_non_fixture_is_refused() {
  gma2port::Programmer p;
  auto r = run(p, "Cue 1 At 50");
  CHECK(!r.ok);
  CHECK(p.value_count() == 0);
}

void test_selection_is_reported() {
  gma2port::Programmer p;
  run(p, "Fixture 4 Thru 6");
  CHECK(p.selection() == std::vector<int>({4, 5, 6}));
  run(p, "Channel 2");
  CHECK(p.selection() == std::vector<int>({2}));
}

void test_values_are_listed_in_number_order() {
  gma2port::Programmer p;
  run(p, "Fixture 5 At 50");
  run(p, "Fixture 2 At 20");
  run(p, "Fixture 9 At 90");
  const auto v = p.values();
  CHECK(v.size() == 3);
  CHECK(v[0].number == 2);
  CHECK(v[1].number == 5);
  CHECK(v[2].number == 9);
}

} // namespace

int main() {
  test_at_absolute_sets_values();
  test_at_full_and_zero();
  test_relative_is_relative_to_staged_value();
  test_relative_on_unset_fixture_starts_at_zero();
  test_clear_empties_everything();
  test_off_removes_selected_only();
  test_off_unknown_number_reports_zero_removed();
  test_unsupported_commands_fail_loudly();
  test_invalid_command_reports_the_parser_error();
  test_at_on_non_fixture_is_refused();
  test_selection_is_reported();
  test_values_are_listed_in_number_order();

  if (failures == 0)
    std::printf("programmer tests: all checks passed\n");
  else
    std::printf("programmer tests: %d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}

// Tests for the virtual programmer.
//
// The programmer must behave like the console for the commands it claims to
// support, and must refuse the ones it does not. A cheerful "ok" for Store or Go
// would be worse than an error, because it would look like the port works.

#include "gma2port/programmer.hpp"

#include <cstdio>
#include <cassert>
#include <iostream>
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

// Fixtures and channels are different namespaces. Before this was fixed both
// wrote key 10 into one map, so `Channel 10 At 90` silently overwrote the fixture.
void test_channel_is_a_separate_namespace() {
  gma2port::Programmer p;
  CHECK(run(p, "Fixture 10 At 50").ok);
  CHECK(run(p, "Channel 10 At 90").ok);
  CHECK(p.raw_values().at(10) == 50.0);
  CHECK(p.raw_channels().at(10) == 90.0);
  CHECK(p.raw_values().size() == 1);
  CHECK(p.raw_channels().size() == 1);

  // Off on one namespace must not touch the other.
  CHECK(run(p, "Off Channel 10").ok);
  CHECK(p.raw_channels().empty());
  CHECK(p.raw_values().at(10) == 50.0);
}

// A relative channel edit is relative to the channel's own staged value.
void test_channel_relative_and_clear() {
  gma2port::Programmer p;
  CHECK(run(p, "Channel 1 At 40").ok);
  CHECK(run(p, "Channel 1 At +10").ok);
  CHECK(p.raw_channels().at(1) == 50.0);
  CHECK(run(p, "Channel 1 At -20").ok);
  CHECK(p.raw_channels().at(1) == 30.0);
  CHECK(run(p, "Clear").ok);
  // Second Clear deactivates staged values for recording, not output
  CHECK(run(p, "Clear").ok);
  CHECK(p.raw_channels().empty());
  CHECK(p.output_channels().at(1)==30.0);
  CHECK(run(p,"Clear").ok);
  CHECK(p.output_channels().empty());
}

// The listed values must say which namespace each entry came from, otherwise a
// user cannot tell a fixture from a raw channel.
void test_values_report_namespace() {
  gma2port::Programmer p;
  CHECK(run(p, "Fixture 1 At 10").ok);
  CHECK(run(p, "Channel 2 At 20").ok);
  const auto vals = p.values();
  CHECK(vals.size() == 2);
  CHECK(vals[0].is_fixture);
  CHECK(vals[0].number == 1);
  CHECK(!vals[1].is_fixture);
  CHECK(vals[1].number == 2);
  CHECK(vals[1].percent == 20.0);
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
  // First Clear drops selection, second deactivates values, third removes them.
  auto r = run(p, "Clear");
  CHECK(p.selection().empty());
  CHECK(p.value_count() == 3);
  r = run(p, "Clear");
  CHECK(r.ok);
  CHECK(p.value_count() == 0);
  CHECK(p.selection().empty());
  CHECK(p.output_values().size()==3);
  CHECK(run(p,"Clear").ok);
  CHECK(p.output_values().empty());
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

// The programmer panel is built from values(). Attribute levels used to be absent
// from it, so typing `At Red Full` changed the wire but showed nothing in the
// window -- the operator could not see their own colour programming.
void test_attributes_are_listed_and_cleared() {
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto r = p.apply(gma2port::parse_command(line));
    assert(r.ok);
  };
  run("Fixture 1 At 80");
  run("Fixture 1 At Red Full");

  const auto vals = p.values();
  // Two rows: the dimmer and the red level, both for fixture 1.
  assert(vals.size() == 2);
  bool saw_dim = false, saw_red = false;
  for (const auto& v : vals) {
    if (v.number != 1)
      continue;
    if (v.attribute.empty()) {
      saw_dim = true;
      assert(v.percent == 80.0);
    } else if (v.attribute == "red") {
      saw_red = true;
      assert(v.percent == 100.0);
    }
  }
  assert(saw_dim && saw_red);

  // Off Fixture 1 drops both, so nothing is left lit or coloured.
  run("Off Fixture 1");
  assert(p.values().empty());
  assert(p.attributes().empty());
  std::cout << "ok: attributes appear in the programmer listing and Off clears them\n";
}

// A group is how an operator works: "the back truss", not fixtures 3,7,11. The
// enum existed but nothing implemented it, so `Group 1` parsed and did nothing.
void test_group_stores_selection_and_resolves() {
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto r = p.apply(gma2port::parse_command(line));
    assert(r.ok);
    return r;
  };
  run("Fixture 3 Thru 5");
  const auto stored = run("Store Group 1");
  assert(stored.ok);
  assert(p.group_fixtures(1).size() == 3);

  // Clear drops the selection but must NOT drop the group: a group that vanished
  // on Clear would be useless.
  run("Clear");
  assert(p.selection().empty());
  assert(p.group_fixtures(1).size() == 3);

  // Selecting the group restores its fixtures (stored before Clear).
  run("Group 1");
  assert(p.selection() == std::vector<int>({3, 4, 5}));

  // And At on a group sets exactly its members, no more.
  run("Group 1 At 70");
  const auto vals = p.values();
  assert(vals.size() == 3);
  for (const auto& v : vals) {
    assert(v.number >= 3 && v.number <= 5);
    assert(v.percent == 70.0);
  }

  // A group that was never stored must be refused, not silently empty.
  const auto missing = p.apply(gma2port::parse_command("Group 9"));
  assert(!missing.ok);
  std::cout << "ok: groups store a selection, survive Clear, and expand\n";
}

// A preset is a reusable look. The console's own store/recall is useless without
// one: every rig position would need its colour retyped from scratch.
// `values()` returns one row per (fixture, attribute), so a fixture has several
// entries. Looking a level up by fixture number needs a helper rather than a map
// lookup, and it has to tolerate the fixture being absent entirely.
bool has_fixture(const gma2port::Programmer& p, int fixture) {
  for (const auto& v : p.values())
    if (v.is_fixture && v.number == fixture && v.attribute.empty())
      return true;
  return false;
}

void check_fixture_percent(const gma2port::Programmer& p, int fixture, double want) {
  for (const auto& v : p.values()) {
    if (v.is_fixture && v.number == fixture && v.attribute.empty()) {
      check(v.percent == want, "fixture dimmer level", __LINE__);
      return;
    }
  }
  check(false, "fixture dimmer level present", __LINE__);
}

void test_preset_stores_and_reapplies_a_look() {
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto r = p.apply(gma2port::parse_command(line));
    assert(r.ok);
    return r;
  };

  // Record a look: dimmer 100 and red 100 on fixture 1.
  run("Fixture 1 At Full");
  run("Fixture 1 At Red Full");
  const auto stored = run("Store Preset 1");
  assert(stored.ok);
  assert(p.presets().count(1) == 1);

  // Change the look, then recall the preset: the recorded values come back.
  //
  // THREE Clears, because that is what the desk does and this port now does too: the first drops the
  // selection, the second deactivates the levels for Store but retains programmer output,
  // and only the third removes them. Measured on real onPC, one show: red pixels 138 -> 138 -> 54 -> 0
  // with 37.0 printed until the final press.
  run("Clear");  // selection only -- values still staged
  assert(!p.values().empty());
  assert(!p.raw_values().empty());
  run("Clear");  // values released
  assert(p.raw_values().empty());
  assert(!p.released_values().empty());
  run("Clear");  // released removed
  assert(p.values().empty());
  assert(p.released_values().empty());
  run("Fixture 1 At Green 50");
  assert(p.attributes().count({1, "green"}) == 1);
  run("Preset 1");
  assert(p.attributes().count({1, "red"}) == 1);
  assert(p.attributes().at({1, "red"}) == 100.0);
  check_fixture_percent(p, 1, 100.0);

  // Every attribute of the source fixture must survive the recall, not just one. A
  // recall that mapped one level per target consumed a single attribute (ordered
  // alphabetically, so `blue` won) and silently dropped the rest.
  run("Fixture 1 At Full");
  run("Fixture 1 At Red Full");
  run("Fixture 1 At Green 50");
  run("Fixture 1 At Blue 25");
  run("Store Preset 3");
  run("Clear");
  // Second Clear releases the staged values; the first only dropped the selection
  run("Clear");
  // Third Clear removes the released levels, or `Fixture 2` would inherit a released value.
  run("Clear");
  run("Fixture 2");
  run("Preset 3");
  assert(p.attributes().at({2, "red"}) == 100.0);
  assert(p.attributes().at({2, "green"}) == 50.0);
  assert(p.attributes().at({2, "blue"}) == 25.0);

  // A preset recorded on fixture 1 must be usable on fixture 7: that is what makes
  // it reusable instead of a copy.
  // Three Clears: selection, then released values, then removed (A/B row 5).
  run("Clear");
  run("Clear");
  run("Clear");
  run("Fixture 7");
  run("Preset 1");
  check_fixture_percent(p, 7, 100.0);
  assert(p.attributes().at({7, "red"}) == 100.0);
  // Fixture 1 must not be touched by recalling onto fixture 7.
  assert(!has_fixture(p, 1));

  // Recalling onto an empty selection is refused rather than silently doing nothing.
  run("Clear");
  run("Clear");
  const auto none = p.apply(gma2port::parse_command("Preset 1"));
  assert(!none.ok);

  // A preset that was never stored must be refused.
  const auto missing = p.apply(gma2port::parse_command("Preset 9"));
  assert(!missing.ok);

  // Storing an empty programmer must not create a preset handle onto nothing.
  const auto empty_store = p.apply(gma2port::parse_command("Store Preset 5"));
  assert(!empty_store.ok);
  assert(p.presets().count(5) == 0);
  std::cout << "ok: presets store a look and reapply it to any selection\n";
}

// §A2 Display Preset Readout: recalling a preset records WHERE each value came from, so the Fixture
// Sheet can print the preset ID; a directly typed value clears that source again.
void test_preset_readout_sources() {
  gma2port::Programmer p;
  auto run = [&](const std::string& line) {
    const auto r = p.apply(gma2port::parse_command(line));
    assert(r.ok);
    return r;
  };
  run("Fixture 1 At Full");
  run("Fixture 1 At Red Full");
  run("Store Preset 2.5");
  p.label_preset(gma2port::Programmer::preset_key(2, 5), "Warm");
  assert(p.dimmer_preset_of(1) == 0); // a direct value has no preset source
  run("Clear");
  run("Clear");
  run("Clear");
  run("Fixture 1");
  run("Preset 2.5");
  assert(p.dimmer_preset_of(1) == gma2port::Programmer::preset_key(2, 5));
  assert(p.attribute_preset_of(1, "red") == gma2port::Programmer::preset_key(2, 5));
  using F = gma2port::Programmer::PresetReadoutFormat;
  const int key = gma2port::Programmer::preset_key(2, 5);
  assert(p.preset_readout_text(key, F::Numbers) == "2.5");
  assert(p.preset_readout_text(key, F::Names) == "Warm");
  assert(p.preset_readout_text(key, F::NumbersAndNames) == "2.5 Warm");
  // Typing a new level for the fixture drops the preset source; the cell shows the value again.
  run("Fixture 1 At 30");
  assert(p.dimmer_preset_of(1) == 0);
  assert(p.attribute_preset_of(1, "red") == key); // the untouched attribute is still from 2.5
  run("Fixture 1 At Red 20");
  assert(p.attribute_preset_of(1, "red") == 0);
  std::cout << "ok: preset readout records and clears preset sources\n";
}

// Align is the counterpart to Block at the value level: instead of setting one
// level, it spreads levels evenly across the selection.
void test_align_spreads_values_across_the_selection() {
  gma2port::Programmer p;
  CHECK(run(p, "Fixture 1 Thru 5 At 0 Thru 100").ok);
  const auto& v = p.raw_values();
  CHECK(v.size() == 5);
  // Even spread: 0, 25, 50, 75, 100.
  CHECK(v.at(1) == 0.0);
  CHECK(v.at(2) == 25.0);
  CHECK(v.at(3) == 50.0);
  CHECK(v.at(4) == 75.0);
  CHECK(v.at(5) == 100.0);

  // Descending endpoints work: the high value may be lower than the low one.
  CHECK(run(p, "Clear").ok);
  // Second Clear deactivates staged values for recording, not output
  CHECK(run(p, "Clear").ok);
  CHECK(run(p, "Fixture 1 Thru 3 At 80 Thru 20").ok);
  CHECK(p.raw_values().at(1) == 80.0);
  CHECK(p.raw_values().at(2) == 50.0);
  CHECK(p.raw_values().at(3) == 20.0);

  // One fixture has no spread to make; it takes the low value rather than an
  // invented midpoint, which would be a different command.
  CHECK(run(p, "Clear").ok);
  // Second Clear deactivates staged values for recording, not output
  CHECK(run(p, "Clear").ok);
  CHECK(run(p, "Fixture 7 At 30 Thru 90").ok);
  CHECK(p.raw_values().size() == 1);
  CHECK(p.raw_values().at(7) == 30.0);

  // The upper value must be a plain number: a relative or Full upper bound has no
  // meaning as the end of a spread, so it is refused at parse time.
  CHECK(gma2port::parse_command("Fixture 1 Thru 2 At 0 Thru +10").kind ==
        gma2port::CommandKind::Invalid);
  CHECK(gma2port::parse_command("Fixture 1 Thru 2 At 0 Thru Full").kind ==
        gma2port::CommandKind::Invalid);
  // A plain At is still a plain At, and does not become an align.
  CHECK(!gma2port::parse_command("Fixture 1 Thru 3 At 50").align);
}

void test_selection_order_and_groups() {
  using namespace gma2port;
  Programmer p;
  const auto cmd = parse_command("Fixture 3 + 1 + 3");
  CHECK((cmd.target.numbers() == std::vector<int>{1,3}));
  CHECK((cmd.target.ordered_numbers() == std::vector<int>{3,1}));
  CHECK(p.apply(cmd).ok);
  CHECK((p.selection() == std::vector<int>{3,1}));
  CHECK(run(p, "Store Group 1").ok);
  CHECK(run(p, "Fixture 2 + 3").ok);
  CHECK(run(p, "Store Group 2").ok);
  CHECK(run(p, "Group 1").ok);
  CHECK((p.selection() == std::vector<int>{3,1}));
  CHECK(run(p, "Group 2 + 1").ok);
  CHECK((p.selection() == std::vector<int>{2,3,1}));
  CHECK(run(p, "Group 1 At 20 Thru 80").ok);
  CHECK(p.raw_values().at(3) == 20.0);
  CHECK(p.raw_values().at(1) == 80.0);
  CHECK(run(p, "Channel 5 + 2 + 5 At 10 Thru 90").ok);
  CHECK((p.selection() == std::vector<int>{5,2}));
  CHECK(p.selection_kind() == ObjectKind::Channel);
  CHECK(p.raw_channels().at(5) == 10.0 && p.raw_channels().at(2) == 90.0);
  CHECK(run(p, "At 25").ok);
  CHECK(p.raw_channels().at(5) == 25.0 && p.raw_channels().at(2) == 25.0);
}

void test_preset_link_exact_source_mapping() {
  using namespace gma2port;
  Programmer p;
  run(p,"Fixture 3 At 25"); run(p,"Fixture 3 At Red 70");
  CHECK(run(p,"Store Preset 4.1").ok);
  p.clear_all();
  CHECK(run(p,"Fixture 8").ok);
  CHECK(run(p,"Preset 4.1").ok);
  const int key=Programmer::preset_key(4,1);
  CHECK(p.preset_links().dimmers.at(8)==(PresetLink{key,3,{}}));
  CHECK(p.preset_links().attributes.at({8,"red"})==(PresetLink{key,3,"red"}));
  CHECK(run(p,"Fixture 3 At 60").ok);
  CHECK(p.update_preset_original(key)==1);
  CHECK(p.raw_values().at(8)==60);
  CHECK(run(p,"Fixture 8 At 40").ok);
  CHECK(!p.preset_links().dimmers.count(8));
  CHECK(p.preset_links().attributes.count({8,"red"}));
  CHECK(p.delete_preset(key)==1);
  CHECK(p.preset_links().empty());
  CHECK(p.attributes().at({8,"red"})==70);
}

// Relative dimmer key zero must NOT occupy a mapped source slot. Otherwise a
// one-target recall reports success but silently omits every color attribute.
void test_relative_dimmer_with_mapped_attributes() {
  using namespace gma2port;
  Programmer p;
  const int key=Programmer::preset_key(4,5);
  Programmer::Preset look;
  look.values[0]=42;
  look.attributes[{101,"red"}]=17;
  look.attributes[{101,"blue"}]=63;
  look.attributes[{202,"green"}]=81;
  p.set_presets({{key,look}});
  CHECK(p.apply_preset_at(4,5,{8}).ok);
  CHECK(p.raw_values().at(8)==42);
  CHECK(p.attributes().at({8,"red"})==17);
  CHECK(p.attributes().at({8,"blue"})==63);
  CHECK(p.preset_links().dimmers.at(8)==(PresetLink{key,0,{}}));
  CHECK(p.preset_links().attributes.at({8,"red"})==(PresetLink{key,101,"red"}));
  CHECK(p.preset_links().attributes.at({8,"blue"})==(PresetLink{key,101,"blue"}));
  CHECK(!p.attributes().count({8,"green"}));
  Programmer multi;
  multi.set_presets({{key,look}});
  CHECK(multi.apply_preset_at(4,5,{8,9,10}).ok);
  for(int target:{8,9,10}){
    CHECK(multi.raw_values().at(target)==42);
    CHECK(multi.preset_links().dimmers.at(target)==(PresetLink{key,0,{}}));
  }
  CHECK(multi.attributes().at({8,"red"})==17);
  CHECK(multi.attributes().at({8,"blue"})==63);
  CHECK(multi.attributes().at({9,"green"})==81);
  CHECK(multi.preset_links().attributes.at({9,"green"})==(PresetLink{key,202,"green"}));
  CHECK(!multi.attributes().count({10,"green"}));
  // An authored concrete-source dimmer still overrides the relative dimmer
  // on its mapped target and retains the exact concrete source link.
  look.values[101]=53;
  Programmer concrete;
  concrete.set_presets({{key,look}});
  CHECK(concrete.apply_preset_at(4,5,{8,9}).ok);
  CHECK(concrete.raw_values().at(8)==53 && concrete.raw_values().at(9)==42);
  CHECK(concrete.preset_links().dimmers.at(8)==(PresetLink{key,101,{}}));
  CHECK(concrete.preset_links().dimmers.at(9)==(PresetLink{key,0,{}}));
  CHECK(concrete.attributes().at({8,"red"})==17);
  CHECK(concrete.attributes().at({9,"green"})==81);
  std::cout<<"ok: relative dimmer does not consume mapped color fixture targets\n";
}

int main() {
  test_preset_link_exact_source_mapping();
  test_relative_dimmer_with_mapped_attributes();
  test_selection_order_and_groups();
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
  test_channel_is_a_separate_namespace();
  test_attributes_are_listed_and_cleared();
  test_group_stores_selection_and_resolves();
  test_preset_stores_and_reapplies_a_look();
  test_preset_readout_sources();
  test_channel_relative_and_clear();
  test_values_report_namespace();
  test_align_spreads_values_across_the_selection();

  if (failures == 0)
    std::printf("programmer tests: all checks passed\n");
  else
    std::printf("programmer tests: %d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}

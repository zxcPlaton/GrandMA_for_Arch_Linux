// Tests for the console command parser.
//
// The important property is not "it parses the good cases" but "an unsupported
// or malformed command never looks like a success". Every negative case below
// asserts that a specific error is produced.

#include "gma2port/command.hpp"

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

void test_empty() {
  CHECK(gma2port::parse_command("").kind == gma2port::CommandKind::Empty);
  CHECK(gma2port::parse_command("   ").kind == gma2port::CommandKind::Empty);
}

void test_clear_and_help() {
  CHECK(gma2port::parse_command("Clear").kind == gma2port::CommandKind::Clear);
  CHECK(gma2port::parse_command("clr").kind == gma2port::CommandKind::Clear);
  CHECK(gma2port::parse_command("help").kind == gma2port::CommandKind::Help);
  CHECK(gma2port::parse_command("?").kind == gma2port::CommandKind::Help);
}

void test_select_single_and_ranges() {
  auto c = gma2port::parse_command("Fixture 1");
  CHECK(c.kind == gma2port::CommandKind::Select);
  CHECK(c.target.kind == gma2port::ObjectKind::Fixture);
  CHECK(c.target.numbers().size() == 1);
  CHECK(c.target.numbers()[0] == 1);

  c = gma2port::parse_command("fixture 1 thru 5");
  CHECK(c.kind == gma2port::CommandKind::Select);
  CHECK(c.target.numbers() == std::vector<int>({1, 2, 3, 4, 5}));

  c = gma2port::parse_command("Fixture 1 Thru 3 + 7");
  CHECK(c.target.numbers() == std::vector<int>({1, 2, 3, 7}));

  c = gma2port::parse_command("Channel 1 Thru 3 + 2");
  // Overlapping ranges are merged, not duplicated: setting a value twice would
  // otherwise change the reported count.
  CHECK(c.target.numbers() == std::vector<int>({1, 2, 3}));
}

void test_set_at_variants() {
  auto c = gma2port::parse_command("fixture 1 at 50");
  CHECK(c.kind == gma2port::CommandKind::SetAt);
  CHECK(c.at.mode == gma2port::AtMode::Absolute);
  CHECK(c.at.percent == 50.0);

  c = gma2port::parse_command("fixture 1 at full");
  CHECK(c.at.mode == gma2port::AtMode::Full);

  c = gma2port::parse_command("fixture 1 at zero");
  CHECK(c.at.mode == gma2port::AtMode::Zero);

  c = gma2port::parse_command("fixture 1 at +10");
  CHECK(c.at.mode == gma2port::AtMode::RelativeAdd);
  CHECK(c.at.percent == 10.0);

  c = gma2port::parse_command("fixture 1 at -10");
  CHECK(c.at.mode == gma2port::AtMode::RelativeSub);

  c = gma2port::parse_command("fixture 1 at 75%");
  CHECK(c.at.mode == gma2port::AtMode::Absolute);
  CHECK(c.at.percent == 75.0);
}

void test_store_forms() {
  auto c = gma2port::parse_command("Store Cue 5");
  CHECK(c.kind == gma2port::CommandKind::Store);
  CHECK(c.container.kind == gma2port::ObjectKind::Cue);
  CHECK(c.container.numbers() == std::vector<int>({5}));

  c = gma2port::parse_command("Store Sequence 2 Cue 7");
  CHECK(c.container.kind == gma2port::ObjectKind::Sequence);
  CHECK(c.container.numbers() == std::vector<int>({2}));
  CHECK(c.target.kind == gma2port::ObjectKind::Cue);
  CHECK(c.target.numbers() == std::vector<int>({7}));
}

void test_go_goto() {
  CHECK(gma2port::parse_command("go").kind == gma2port::CommandKind::Go);

  auto c = gma2port::parse_command("go sequence 3");
  CHECK(c.kind == gma2port::CommandKind::Go);
  CHECK(c.target.kind == gma2port::ObjectKind::Sequence);

  c = gma2port::parse_command("goto cue 4");
  CHECK(c.kind == gma2port::CommandKind::Goto);
  CHECK(c.target.kind == gma2port::ObjectKind::Cue);

  // Bare `Goto 5` means cue 5 on a console.
  c = gma2port::parse_command("goto 5");
  CHECK(c.kind == gma2port::CommandKind::Goto);
  CHECK(c.target.kind == gma2port::ObjectKind::Cue);
  CHECK(c.target.numbers() == std::vector<int>({5}));
}

void test_label_needs_quotes() {
  auto c = gma2port::parse_command("Label Cue 1 \"intro\"");
  CHECK(c.kind == gma2port::CommandKind::Label);
  CHECK(c.label == "intro");

  c = gma2port::parse_command("Label Cue 1 intro");
  CHECK(c.kind == gma2port::CommandKind::Invalid);
  CHECK(!c.error.empty());

  c = gma2port::parse_command("Label Cue 1 \"unterminated");
  CHECK(c.kind == gma2port::CommandKind::Invalid);
}

void test_negative_cases_are_explicit() {
  struct Case {
    const char* line;
  };
  const Case cases[] = {
      {"frobnicate 1"},          // unknown command
      {"fixture 1 at"},          // At without value
      {"fixture 1 at 200"},      // out of 0..100
      {"fixture 1 at abc"},      // not a number
      {"fixture 1 2"},           // two numbers without + / Thru
      {"fixture thru 5"},        // Thru without a left number
      {"fixture 1 thru 0"},      // backwards range
      {"go sequence"},           // Go without number
      {"off flurb 1"},           // unknown object type
      {"fixture 1 at 50 extra"}, // trailing junk
  };
  for (const auto& c : cases) {
    const auto parsed = gma2port::parse_command(c.line);
    const bool ok = parsed.kind == gma2port::CommandKind::Invalid && !parsed.error.empty();
    if (!ok)
      std::printf("  not rejected: \"%s\"\n", c.line);
    CHECK(ok);
  }
}

// Spec C8: pressing Store / Delete / Copy / Move / Update alone leaves the command WAITING for its
// object. That is NOT the same as an unknown command, so these must parse as Incomplete with a
// helpful message -- deliberately excluded from the invalid list above.
void test_waiting_verbs_are_incomplete_not_invalid() {
  // §C8 names Store/Copy/Move/Delete, but the RULE is general: a verb whose argument has not arrived
  // is understood and waiting, not unknown. The object words (Fixture, Channel, Group, Sequence,
  // Executor, Preset, Cue) were the last family still answering with an error: pressing the desk's
  // `Fixture` key types `Fixture ` and then the operator types or CLICKS the number, so painting red
  // the instant the key is pressed is wrong. Measured before the fix: `fixture` gave
  // "expected an object number after fixture" as CommandKind::Invalid.
  //
  // This test used to pin `fixture` into the INVALID list above. That pinned the old behaviour, so the
  // entry was MOVED here rather than deleted: the change is deliberate and this is where it is
  // asserted, alongside cases that must STILL be errors.
  for (const char* line : {"delete", "copy", "move", "update", "label", "assign",
                           "select", "fixture", "channel", "group", "sequence", "executor",
                           "preset", "cue"}) {
    const auto c = gma2port::parse_command(line);
    CHECK(c.kind == gma2port::CommandKind::Incomplete);
    CHECK(!c.error.empty()); // it still says what is missing
  }
  // The distinction must survive: a real selector error is still an error.
  CHECK(gma2port::parse_command("fixture 1 at").kind == gma2port::CommandKind::Invalid);
  CHECK(gma2port::parse_command("fixture thru 5").kind == gma2port::CommandKind::Invalid);
  // A genuinely unknown verb stays invalid; the distinction must survive.
  CHECK(gma2port::parse_command("frobnicate").kind == gma2port::CommandKind::Invalid);
}

void test_slash_question_asks_for_that_verbs_options() {
  // §C8: the console takes a trailing "/?" as a help request on the named verb. Before this,
  // `Store /?` answered "Store: unknown object type /?" -- the help request was treated as a
  // misspelled object, which is the opposite of what the operator asked.
  for (const char* line : {"Store /?", "Assign /?", "Update /?", "Delete /?", "Copy /?",
                           "Move /?", "Goto /?"}) {
    const auto c = gma2port::parse_command(line);
    CHECK(c.kind == gma2port::CommandKind::Help);
    // The verb survives, because the answer is about THAT command's options.
    CHECK(!c.label.empty());
  }
  // Trailing whitespace is not part of the request.
  CHECK(gma2port::parse_command("Store /?  ").kind == gma2port::CommandKind::Help);
  // A verb with no object after it is still Incomplete, not Help: the two must not be confused
  // just because both leave a message.
  CHECK(gma2port::parse_command("Store").kind == gma2port::CommandKind::Store);
  // "/?" on a command that already has an object is NOT a documented form, so it must not be
  // guessed into one; it stays invalid rather than pretending to be help.
  CHECK(gma2port::parse_command("Store Cue 1 /?").kind == gma2port::CommandKind::Invalid);
}

void test_case_insensitive() {
  CHECK(gma2port::parse_command("CLEAR").kind == gma2port::CommandKind::Clear);
  CHECK(gma2port::parse_command("FIXTURE 1 AT 50").kind ==
        gma2port::CommandKind::SetAt);
}

// Official Key Overview (evidence/key-overview-shortcuts.tsv) documents Full / Zero / Fix, and the
// port's own 90-key panel SENDS those words. Before this the parser answered "unknown command", so
// pressing the key could only print an error -- the same defect the Please key had.
//
// Full/Zero become the At command they mean (AtMode::Full/Zero) rather than new kinds: there must be
// one implementation of "write 100%", and the first attempt with two kinds produced -Wswitch errors.
void test_full_zero_fix_shortcuts() {
  // Documented form: value trails the selector (`Fixture 1 Full`, `Fixture 5 Zero`).
  {
    const auto c = gma2port::parse_command("Fixture 1 Full");
    CHECK(c.kind == gma2port::CommandKind::SetAt);
    CHECK(c.at.mode == gma2port::AtMode::Full);
    CHECK(c.target.numbers().size() == 1 && c.target.numbers()[0] == 1);
  }
  {
    const auto c = gma2port::parse_command("Fixture 5 Zero");
    CHECK(c.kind == gma2port::CommandKind::SetAt);
    CHECK(c.at.mode == gma2port::AtMode::Zero);
  }
  // Bare key form: acts on the current selection, so it must parse too, not error.
  CHECK(gma2port::parse_command("Full").kind == gma2port::CommandKind::SetAt);
  CHECK(gma2port::parse_command("Zero").kind == gma2port::CommandKind::SetAt);
  CHECK(gma2port::parse_command("Full").at.mode == gma2port::AtMode::Full);
  // Fix requires an executor: guessing which one would fix the wrong executor.
  {
    const auto c = gma2port::parse_command("Fix Executor 1");
    CHECK(c.kind == gma2port::CommandKind::Fix);
    CHECK(c.target.numbers().size() == 1 && c.target.numbers()[0] == 1);
  }
  // A bare Fix is waiting for its executor, not unknown.
  CHECK(gma2port::parse_command("Fix").kind == gma2port::CommandKind::Incomplete);
  // And it refuses anything that is not an executor by name.
  CHECK(gma2port::parse_command("Fix Fixture 1").kind == gma2port::CommandKind::Invalid);
}

void test_raw_is_preserved() {
  const auto c = gma2port::parse_command("  Fixture 1 At 50  ");
  CHECK(c.raw == "  Fixture 1 At 50  ");
}

// A decimal timing must be accepted and keep its fractional part. A regression
// here once made "Fade 2.5" parse as an error while "Fade 2" worked, because
// the tokenizer treated only all-digit tokens as numbers.
void test_decimal_timing_accepted() {
  const auto c = gma2port::parse_command("Fade 2.5");
  CHECK(c.kind == gma2port::CommandKind::Timing);
  CHECK(c.error.empty());
  CHECK(c.timing_seconds == 2.5);

  const auto d = gma2port::parse_command("Delay 1.25");
  CHECK(d.kind == gma2port::CommandKind::Timing);
  CHECK(d.timing_seconds == 1.25);

  // A whole number must still work, and a bare dot must not become a number.
  const auto e = gma2port::parse_command("Fade 3");
  CHECK(e.kind == gma2port::CommandKind::Timing);
  CHECK(e.timing_seconds == 3.0);
  const auto bad = gma2port::parse_command("Fade .");
  CHECK(bad.kind == gma2port::CommandKind::Invalid);
}

// A show brings its own attribute vocabulary. Recognising it is what lets the same
// binary address a rig whose attributes this code has never heard of; the four cases
// below are the whole contract.
void test_show_vocabulary_is_used_and_scoped() {
  // 1. Without a show, a name that only a show declares is a typo and is refused.
  //    `Gobo1` is a real attribute in mean girls, not a word this code knew before.
  const auto before = gma2port::parse_command("Fixture 1 At Gobo1 50");
  CHECK(before.kind == gma2port::CommandKind::Invalid);

  // 2. With the show's vocabulary, the same line parses. The show stores names
  //    upper-case and the parser compares lower-case, so this also pins the case fold:
  //    a plain find() matched nothing and made the whole vocabulary inert.
  const std::vector<std::string> names = {"DIM", "GOBO1", "STROBEINTENSITY"};
  const auto during = gma2port::parse_command("Fixture 1 At Gobo1 50", names);
  CHECK(during.kind == gma2port::CommandKind::SetAt);
  CHECK(during.attribute == "gobo1");
  CHECK(during.error.empty());

  // 3. The vocabulary must not leak. After the parse the name is unknown again, so a
  //    misspelling cannot quietly become valid for the rest of the process.
  const auto after = gma2port::parse_command("Fixture 1 At Gobo1 50");
  CHECK(after.kind == gma2port::CommandKind::Invalid);

  // 4. The set stays closed with a show loaded: a name the show does not declare is
  //    still refused. Without this, "any word is an attribute" would be back.
  const auto typo = gma2port::parse_command("Fixture 1 At GoboZ 50", names);
  CHECK(typo.kind == gma2port::CommandKind::Invalid);
}

} // namespace

int main() {
  test_empty();
  test_clear_and_help();
  test_select_single_and_ranges();
  test_set_at_variants();
  test_store_forms();
  test_go_goto();
  test_label_needs_quotes();
  test_negative_cases_are_explicit();
  test_waiting_verbs_are_incomplete_not_invalid();
  test_slash_question_asks_for_that_verbs_options();
  test_case_insensitive();
  test_full_zero_fix_shortcuts();
  test_raw_is_preserved();
  test_decimal_timing_accepted();
  test_show_vocabulary_is_used_and_scoped();
  // §A2 #7: `Please` is the desk's ENTER. As the last word of a line it terminates the command it
  // follows; it must not be parsed as a trailing object, and it must not change the result.
  {
    const auto with = gma2port::parse_command("Fixture 1 At 50 Please");
    const auto without = gma2port::parse_command("Fixture 1 At 50");
    CHECK(with.kind == gma2port::CommandKind::SetAt);
    CHECK(with.kind == without.kind);
    CHECK(with.at.percent == without.at.percent);
    CHECK(with.error.empty());
    CHECK(gma2port::parse_command("Store Cue 1 Please").kind == gma2port::CommandKind::Store);
    // A `Please` in the middle is not a terminator: it stops the verb waiting for its object number
    // instead of silently becoming a Select, and never turns into a set-at.
    CHECK(gma2port::parse_command("Fixture Please 1 At 50").kind != gma2port::CommandKind::SetAt);
    CHECK(!gma2port::parse_command("Fixture Please 1 At 50").error.empty());
    // A bare `Please` has nothing to terminate and is not a command.
    CHECK(gma2port::parse_command("Please").kind == gma2port::CommandKind::Invalid);
  }
  // Timer: object keyword plus Go/Pause/Off/Top/Restart verbs and `Assign Timer N /param = value`
  // (official Timer keyword help, 3.9).
  {
    const auto t = gma2port::parse_command("Timer 1");
    CHECK(t.kind == gma2port::CommandKind::Timer);
    CHECK(t.target.kind == gma2port::ObjectKind::Timer);
    CHECK(t.target.ranges.size() == 1 && t.target.ranges[0].from == 1);
    CHECK(gma2port::parse_command("Timer").kind == gma2port::CommandKind::Invalid);

    const auto go = gma2port::parse_command("Go Timer 1");
    CHECK(go.kind == gma2port::CommandKind::Go);
    CHECK(go.target.kind == gma2port::ObjectKind::Timer);
    CHECK(gma2port::parse_command("Goto Timer 1").error.find("no cue list") != std::string::npos);
    CHECK(gma2port::parse_command("Pause Timer 1").kind == gma2port::CommandKind::Pause);
    const auto pon = gma2port::parse_command("Pause On Timer 1");
    CHECK(pon.kind == gma2port::CommandKind::Pause && pon.pause_explicit && pon.pause_on);
    const auto poff = gma2port::parse_command("Pause Off Timer 1");
    CHECK(poff.kind == gma2port::CommandKind::Pause && poff.pause_explicit && !poff.pause_on);
    const auto bare_pause = gma2port::parse_command("Pause");
    CHECK(bare_pause.error.empty() && bare_pause.kind == gma2port::CommandKind::PlaybackFunction);
    CHECK(bare_pause.target.empty() && bare_pause.playback_function == gma2port::ButtonFunction::Pause);
    CHECK(bare_pause.playback_switch == -1);
    const auto bare_unpause = gma2port::parse_command("Pause Off");
    CHECK(bare_unpause.error.empty() && bare_unpause.kind == gma2port::CommandKind::PlaybackFunction);
    CHECK(bare_unpause.target.empty() && bare_unpause.playback_switch == 0);
    const auto pe = gma2port::parse_command("Pause Executor 3");
    CHECK(pe.error.empty() && pe.kind == gma2port::CommandKind::PlaybackFunction);
    CHECK(pe.playback_function == gma2port::ButtonFunction::Pause && pe.playback_switch == -1);
    CHECK(gma2port::parse_command("Top Timer 1").kind == gma2port::CommandKind::Top);
    CHECK(gma2port::parse_command("Restart Timer 1").kind == gma2port::CommandKind::Restart);
    CHECK(gma2port::parse_command("Restart").kind == gma2port::CommandKind::Invalid);
    CHECK(gma2port::parse_command("Off Timer 1").kind == gma2port::CommandKind::Off);
    CHECK(gma2port::parse_command("Off Timer 1").target.kind == gma2port::ObjectKind::Timer);

    const auto assign = gma2port::parse_command("Assign Timer 4 /countdowntime = 20 /name = Tea");
    CHECK(assign.kind == gma2port::CommandKind::Assign);
    CHECK(assign.target.kind == gma2port::ObjectKind::Timer);
    CHECK(assign.target.ranges.size() == 1 && assign.target.ranges[0].from == 4);
    CHECK(assign.timer_params.size() == 2);
    CHECK(assign.timer_params[0].first == "countdowntime" && assign.timer_params[0].second == "20");
    CHECK(assign.timer_params[1].first == "name" && assign.timer_params[1].second == "Tea");
    // `/param=value` in one token and `=` as its own token both parse.
    const auto inline_eq = gma2port::parse_command("Assign Timer 4 /timermode=countdown");
    CHECK(inline_eq.kind == gma2port::CommandKind::Assign);
    CHECK(inline_eq.timer_params.size() == 1 && inline_eq.timer_params[0].second == "countdown");
    CHECK(gma2port::parse_command("Assign Timer 4 countdowntime 20").kind ==
          gma2port::CommandKind::Invalid);
    CHECK(gma2port::parse_command("Assign Timer 4").kind == gma2port::CommandKind::Invalid);
    CHECK(gma2port::parse_command("Edit Timer 4").error.find("Edit Timer") != std::string::npos);
  }
  // Preview: `Preview [Cue n|Executor n]` loads a cue into the Preview editor; `Prvw Prvw`
  // (PreviewEdit) toggles the editor; `Off Prvw` closes it. The desk's options are named refusals.
  {
    const auto cue = gma2port::parse_command("Preview Cue 5");
    CHECK(cue.kind == gma2port::CommandKind::Preview);
    CHECK(cue.target.kind == gma2port::ObjectKind::Cue);
    CHECK(cue.target.ranges.size() == 1 && cue.target.ranges[0].from == 5);
    const auto bare_num = gma2port::parse_command("Preview 5");
    CHECK(bare_num.kind == gma2port::CommandKind::Preview);
    CHECK(bare_num.target.kind == gma2port::ObjectKind::Cue);
    const auto exec = gma2port::parse_command("Preview Executor 3");
    CHECK(exec.kind == gma2port::CommandKind::Preview);
    CHECK(exec.target.kind == gma2port::ObjectKind::Executor);
    CHECK(exec.target.ranges[0].from == 3);
    const auto bare = gma2port::parse_command("Preview");
    CHECK(bare.kind == gma2port::CommandKind::Preview);
    CHECK(bare.target.empty());
    const auto toggle = gma2port::parse_command("Prvw Prvw");
    CHECK(toggle.kind == gma2port::CommandKind::PreviewEdit);
    CHECK(toggle.preview_edit_on);
    const auto explicit_off = gma2port::parse_command("PreviewEdit Off");
    CHECK(explicit_off.kind == gma2port::CommandKind::PreviewEdit);
    CHECK(explicit_off.preview_edit_explicit);
    CHECK(!explicit_off.preview_edit_on);
    const auto close = gma2port::parse_command("Off Prvw");
    CHECK(close.kind == gma2port::CommandKind::Off);
    CHECK(close.target.kind == gma2port::ObjectKind::Preview);
    // A cue option the port does not implement is refused by name, not silently dropped.
    const auto opt = gma2port::parse_command("Preview add");
    CHECK(opt.kind == gma2port::CommandKind::Invalid);
    CHECK(opt.error.find("add") != std::string::npos);
    CHECK(gma2port::parse_command("Preview Cue").kind == gma2port::CommandKind::Invalid);
    CHECK(gma2port::parse_command("PreviewEdit Maybe").kind == gma2port::CommandKind::Invalid);
  }

  {
    const auto p=gma2port::parse_command("StagePosition Fixture 23 X -3.25 Y +4 Z 6 Yaw -90 Pitch 20 Please");
    CHECK(p.kind==gma2port::CommandKind::StagePosition && p.error.empty() && p.stage_fixture==23);
    CHECK(p.target.kind==gma2port::ObjectKind::Fixture && p.target.ranges.front().from==23);
    CHECK(p.stage_x==-3.25 && p.stage_y==4 && p.stage_z==6 && p.stage_yaw==-90 && p.stage_pitch==20);
    const auto auto_layout=gma2port::parse_command("stageposition fixture 23 Auto");
    CHECK(auto_layout.kind==gma2port::CommandKind::StagePosition && auto_layout.stage_auto);
    for (const auto* invalid : {"StagePosition Fixture 2.5 X 1 Y 2 Z 3", "StagePosition Fixture 0 Auto",
      "StagePosition Fixture 3 X 1 Y 2", "StagePosition Fixture 3 X 1 X 2 Y 2 Z 3",
      "StagePosition Fixture 3 X NaN Y 2 Z 3", "StagePosition Fixture 3 X 10001 Y 2 Z 3",
      "StagePosition Fixture 3 X 1 Y 2 Z 3 Pitch 181", "StagePosition Fixture 3 Auto X 1"})
      CHECK(gma2port::parse_command(invalid).kind==gma2port::CommandKind::Invalid);
  }

  // Official MA2 3.9 quick-start chapter 04: omitted object, Normal,
  // Zero, exclusions, and separated relative value keys.
  {
    using namespace gma2port;
    CHECK(default_object_keyword(" Channel Please ")==ObjectKind::Channel);
    CHECK(default_object_keyword("Fixture")==ObjectKind::Fixture);
    CHECK(default_object_keyword("Fixture 1")==ObjectKind::None);
    CHECK(default_object_keyword("\"Fixture\"")==ObjectKind::None);
    const auto bare=parse_command("1 At 50 Please");
    CHECK(bare.kind==CommandKind::SetAt && bare.target.kind==ObjectKind::Channel);
    CHECK(bare.at.percent==50);
    CHECK(parse_command("7",{},ObjectKind::Fixture).target.kind==ObjectKind::Fixture);
    CHECK(parse_command("Channel 7",{},ObjectKind::Fixture).target.kind==ObjectKind::Channel);
    CHECK(parse_command("Fixture 7",{},ObjectKind::Channel).target.kind==ObjectKind::Fixture);
    for (const auto* cmd:{"At At","1 At At","Fixture 2 Normal"})
      CHECK(parse_command(cmd).kind==CommandKind::SetAt && parse_command(cmd).at.mode==AtMode::Full);
    for (const auto* cmd:{"..",". .","5 ..","5..","1 Thru 10 + 20 - 5 . ."})
      CHECK(parse_command(cmd).kind==CommandKind::SetAt && parse_command(cmd).at.mode==AtMode::Zero);
    CHECK(parse_command("1 Thru 10 + 20 - 5 . .").target.ordered_numbers()==
          std::vector<int>({1,2,3,4,6,7,8,9,10,20}));
    CHECK(parse_command("Fixture 3 + 1 Thru 5 - 2 Thru 4 + 8").target.ordered_numbers()==
          std::vector<int>({1,5,8}));
    CHECK(parse_command("5 At + 30").at.mode==AtMode::RelativeAdd);
    CHECK(parse_command("5 At - 50").at.mode==AtMode::RelativeSub);
    CHECK(parse_command("5 At + 30").at.percent==30);
    for (const auto* cmd:{"0","1 - 1 At 50","1 -","1 - 0","1.2 At 50",
                          "At + -30","Store Cue 1 - 1","Preset 1.."})
      CHECK(parse_command(cmd).kind==CommandKind::Invalid);
  }

  {
    using namespace gma2port;
    CHECK(parse_command("Store Please").store_next);
    CHECK(parse_command("Store Cue").store_next);
    const auto c=parse_command("Store Cue 2 Time 15");
    CHECK(c.kind==CommandKind::Store && c.store_timing.fade==15 && !c.store_next);
    const auto more=parse_command("Store Time 20 Time 25");
    CHECK(more.kind==CommandKind::Store && more.store_next && more.store_timing.fade==20 &&
          more.store_timing.out_fade==25);
    const auto skip=parse_command("Store Time 15 Time Time 5");
    CHECK(skip.kind==CommandKind::Store && skip.store_timing.fade==15 &&
          !skip.store_timing.out_fade && skip.store_timing.delay==5);
    const auto four=parse_command("Store Time 20 Time 15 Time 10 Time 5");
    CHECK(four.kind==CommandKind::Store && four.store_timing.fade==20 &&
          four.store_timing.out_fade==15 && four.store_timing.delay==10 && four.store_timing.out_delay==5);
    CHECK(parse_command("If Please").select_if_output);
    CHECK(parse_command("IfOutput").select_if_output);
    CHECK(parse_command("Goto 3 Time 0 Please").goto_snap);
    CHECK(parse_command("Goto Cue 3 Time 0").goto_snap);
    CHECK(!parse_command("Goto 3").goto_snap);
    CHECK(parse_command("g 3 t 5 At 60").target.ordered_numbers()==std::vector<int>({3,4,5}));
    for(const auto* line:{"Store Time","Store Time -1","Store Time 1 Time 2 Time 3 Time 4 Time 5",
                          "Store Group 1 Time 5","Goto 3 Time 5"})
      CHECK(parse_command(line).kind==CommandKind::Invalid);
  }

  if (failures == 0)
    std::printf("command tests: all checks passed\n");
  else
    std::printf("command tests: %d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}

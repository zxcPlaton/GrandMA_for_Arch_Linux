// Cues from a show file must reach the running console.
//
// Before this, a real show loaded and displayed perfectly and every Go answered
// "cue 1 does not exist": the executors pointed at sequences the console had never
// heard of. These tests pin the transfer, including the part that is still missing:
// recorded light levels.
#include "gma2port/show_load.hpp"
#include "gma2port/console.hpp"
#include "gma2port/browser.hpp"
#include <cassert>
#include <limits>
#include <iostream>
#ifndef GMA2_DEMO_DIR
#define GMA2_DEMO_DIR "vendor/gma2/demoshows"
#endif

namespace {

gma2port::ShowSummary make_summary() {
    gma2port::ShowSummary s;
    // Two sequences, three cues. Sequence 1 holds cue position 1 and 2; sequence 2
    // holds cue position 1. Positions are what the reader recovers, so they are also
    // what the console must be addressable by.
    gma2::SequenceEntry a;
    a.position = 1;
    a.name = std::string("Main");
    gma2::CueEntry a1;
    a1.position = 1;
    a1.name = std::string("intro");
    a1.timing.recovered = true;
    a1.timing.in_fade = 2.5;
    a1.timing.in_delay = 1.0;
    gma2::CueEntry a2;
    a2.position = 2;
    a2.timing.recovered = true;
    a2.timing.in_fade = 0.5;
    a.cues.push_back(a1);
    a.cues.push_back(a2);

    gma2::SequenceEntry b;
    b.position = 2;
    b.name = std::string("Second");
    gma2::CueEntry b1;
    b1.position = 1;
    b.cues.push_back(b1);

    s.hierarchy.push_back(a);
    s.hierarchy.push_back(b);
    return s;
}

void test_cues_reach_the_console() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();
    const std::size_t n = gma2port::load_cues_into(console, s);
    assert(n == 3);
    assert(console.cues().size() == 3);
    std::cout << "ok: every cue from the file reached the console\n";
}

void test_a_loaded_cue_can_be_go_ne() {
    gma2port::Console console;
    gma2port::Programmer p;
    gma2port::ShowSummary s = make_summary();
    assert(gma2port::load_cues_into(console, s) == 3);

    // Sequence 1 cue 1 exists after loading. This is the exact call an executor
    // makes, and it used to fail on every loaded show.
    const auto r = console.apply(gma2port::parse_command("Go Sequence 1 Cue 1"), p);
    assert(r.ok);
    // A cue that was never in the file is still refused, so loading did not make
    // every number valid.
    const auto bad = console.apply(gma2port::parse_command("Go Sequence 1 Cue 9"), p);
    assert(!bad.ok);
    std::cout << "ok: a loaded cue is playable, an absent one is not\n";
}

void test_timing_travels_with_the_cue() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();
    assert(gma2port::load_cues_into(console, s) == 3);
    const auto* cue = console.find_cue(1, 1);
    assert(cue != nullptr);
    assert(cue->timing.fade.has_value());
    assert(*cue->timing.fade == 2.5);
    assert(cue->timing.delay.has_value());
    assert(*cue->timing.delay == 1.0);
    assert(cue->label == "intro");
    std::cout << "ok: fade, delay and name survive the transfer\n";
}

// The honest half: a cue whose part body was not canonical must NOT get a timing
// read from offsets that mean something else. theatre_demo_show has 198..228-byte
// parts holding garbage floats at 0x2c, so a reader that trusted them would invent
// 1000000000000-second fades.
void test_unrecovered_timing_is_not_invented() {
    gma2port::Console console;
    gma2port::ShowSummary s;
    gma2::SequenceEntry seq;
    seq.position = 1;
    gma2::CueEntry cue;
    cue.position = 1;
    cue.timing.recovered = false;
    cue.timing.in_fade = 12345.0; // deliberately absurd: must be ignored
    seq.cues.push_back(cue);
    s.hierarchy.push_back(seq);

    assert(gma2port::load_cues_into(console, s) == 1);
    const auto* loaded = console.find_cue(1, 1);
    assert(loaded != nullptr);
    assert(!loaded->timing.fade.has_value());
    std::cout << "ok: an unproven part body yields no timing\n";
}

// Levels are not recovered from the file at all, and the loader must not pretend.
// A loaded cue with timing and an empty picture is the truthful result.
void test_levels_are_not_invented() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();
    assert(gma2port::load_cues_into(console, s) == 3);
    for (const auto& cue : console.cues()) {
        assert(cue.values.empty());
        assert(cue.attributes.empty());
    }
    std::cout << "ok: no cue claims levels the file never provided\n";
}

void test_sequences_are_numbered_by_show_order() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();
    assert(gma2port::load_cues_into(console, s) == 3);
    // Sequence 2's first cue lives at sequence 2, not appended to sequence 1.
    assert(console.find_cue(2, 1) != nullptr);
    assert(console.find_cue(1, 1) != nullptr);
    std::cout << "ok: cues land in the sequence they belong to\n";
}

// Levels decoded from a show must reach the cue as channel values, and only the
// percent records may: the others are pan/tilt angles in degrees, and writing -44
// into a dimmer is a different kind of wrong than leaving it dark.
void test_decoded_levels_reach_the_cue() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();

    gma2::CueLevels cue_levels;
    cue_levels.cue_position = 1;
    gma2::CueLevel pct;
    pct.address = 20; // 1-based DMX address, as the decoder now reports it
    pct.value = 100.0f;
    pct.percent = true;
    cue_levels.levels.push_back(pct);
    gma2::CueLevel deg;
    deg.address = 46;
    deg.value = -44.28f;
    deg.percent = false;
    cue_levels.levels.push_back(deg);
    s.levels[1].push_back(cue_levels);
    s.levels_reliable = true;

    assert(gma2port::load_cues_into(console, s) == 3);
    const auto* loaded = console.find_cue(1, 1);
    assert(loaded != nullptr);
    // Address 20 is the 20th DMX channel; the decoder reports it 1-based.
    //
    // These live in `channels`, not `values`: `values` is keyed by fixture NUMBER
    // and resolved through the patch, while a show file carries DMX ADDRESSES. This
    // assertion used to demand `values`, which was the bug itself -- the console then
    // looked up address 20 as fixture 20, found nothing, and sent a dark frame.
    assert(loaded->channels.size() == 1);
    assert(loaded->channels.at(20) == 100.0);
    assert(loaded->values.empty());
    // The degree record is refused, not clamped onto a neighbouring channel.
    assert(loaded->channels.find(46) == loaded->channels.end());
    std::cout << "ok: percent levels reach the cue, angles do not\n";

    // Colour without the percent flag must still load.
    //
    // The loader used to keep only records whose `percent` flag was set. Colour does
    // not set it: measured in mean girls, COLORHSB1/2/3, COLORHSBO and COLORRGB* all
    // arrive with the flag clear and values in 0..100, and all 4144 of them were
    // discarded -- so colour from the show never reached the wire. Sequence 95 lit 10
    // channels before this fix and 146 after it.
    {
        gma2port::Console c2;
        gma2port::ShowSummary s2 = make_summary();
        gma2::CueLevels cl;
        cl.cue_position = 1;
        gma2::CueLevel colour;
        colour.address = 33;
        colour.value = 65.82f;
        colour.percent = false; // colour arrives without the percent bit
        cl.levels.push_back(colour);
        s2.levels[1].push_back(cl);
        s2.levels_reliable = true;
        assert(gma2port::load_cues_into(c2, s2) == 3);
        const auto* l2 = c2.find_cue(1, 1);
        assert(l2 != nullptr);
        assert(l2->channels.count(33) == 1);
        // Compared as float, not against the double literal: 65.82f widened to double is
        // 65.81999969482421875, which is not equal to the double 65.82. Comparing across
        // the two widths made this test fail for a correct implementation, so the
        // assertion now compares like with like.
        assert(static_cast<float>(l2->channels.at(33)) == 65.82f);
        std::cout << "ok: colour loads without the percent flag\n";
    }
}

// A cue whose own records collide on one address must be refused as a whole, while
// its neighbours still load. Trust is per cue: one ambiguous cue is not a reason to
// darken every other cue in the show.
void test_one_untrusted_cue_does_not_darken_the_rest() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();

    gma2::CueLevel level;
    level.address = 7;
    level.value = 55.0f;
    level.percent = true;

    gma2::CueLevels good;
    good.cue_position = 1;
    good.levels.push_back(level);
    s.levels[1].push_back(good);

    gma2::CueLevels broken;
    broken.cue_position = 2;
    broken.levels.push_back(level);
    broken.trusted = false; // two records claim this address
    s.levels[1].push_back(broken);

    assert(gma2port::load_cues_into(console, s) == 3);
    const auto* first = console.find_cue(1, 1);
    assert(first != nullptr);
    assert(first->channels.find(7) != first->channels.end());
    const auto* second = console.find_cue(1, 2);
    assert(second != nullptr);
    // The untrusted cue keeps its timing and stays dark rather than guessing.
    assert(second->channels.empty());
    std::cout << "ok: an untrusted cue stays dark without darkening its neighbours\n";
}
// Running a cue by double-clicking its browser row depends on the row's indices and
// the console's numbering agreeing. The window does `sequence_index + 1` and
// `cue_index + 1`; if the loader or the browser disagreed by one, a double-click
// would silently run the wrong cue -- worse than running nothing.
void test_a_browser_row_names_the_cue_the_console_holds() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();
    assert(gma2port::load_cues_into(console, s) == 3);

    gma2port::Browser browser;
    browser.load(s.hierarchy);

    int checked = 0;
    for (std::size_t i = 0; i < browser.rows().size(); ++i) {
        const auto& row = browser.rows()[i];
        if (row.is_sequence)
            continue;
        const int seq = static_cast<int>(row.sequence_index) + 1;
        const int cue = static_cast<int>(row.cue_index) + 1;
        // Exactly the expression the window uses to build its Go command.
        assert(console.find_cue(seq, cue) != nullptr);
        ++checked;
    }
    assert(checked == 3);
    std::cout << "ok: every browser row addresses a cue the console holds\n";
}

// The order in which a typed command is handed over is load-bearing, and getting it
// wrong looks exactly like a broken dimmer.
//
// `Console::apply` copies `programmer.attributes()`, `raw_values()` and
// `raw_channels()` into the console. If the console is told first, it copies an EMPTY
// programmer, and the picture stays dark while every return value says ok. I hit this
// myself while probing: `Fixture 1 At 100` on mean girls returned ok=1 from both sides
// and lit channel 1 to 0. Staging on the programmer first makes it 255.
//
// The test pins the contract so a later refactor cannot quietly invert it.
void test_programmer_stages_before_the_console_copies() {
    gma2port::Console console;
    gma2port::Programmer programmer;
    {
        gma2port::PatchEntry entry;
        entry.fixture = 1;
        entry.address = 1;
        entry.footprint = 1;
        console.patch().set(entry);
    }
    const auto cmd = gma2port::parse_command("Fixture 1 At 100");

    // Wrong order first, to show the failure is silent: ok on both sides, no light.
    {
        gma2port::Console wrong;
        gma2port::PatchEntry entry;
        entry.fixture = 1;
        entry.address = 1;
        entry.footprint = 1;
        wrong.patch().set(entry);
        const auto cr = wrong.apply(cmd, programmer);
        assert(cr.ok);
        wrong.tick(0.0, true);
        assert(wrong.dmx_frame(1)[0] == 0);
    }

    // Correct order: stage on the programmer, then the console copies it.
    assert(programmer.apply(cmd).ok);
    assert(console.apply(cmd, programmer).ok);
    console.tick(0.0, true);
    assert(console.dmx_frame(1)[0] == 255);
    std::cout << "ok: the programmer stages before the console copies\n";
}

} // namespace

// A show's own attribute name must reach the wire, not just parse.
//
// The parser test already proves `At Gobo1` is accepted once a vocabulary is supplied.
// That is only half the path: the name has to resolve through the patch to a channel
// number and land on the right DMX slot. `mean girls` fixture 2 starts at address 9
// and its channel index 4 is GOBO1, so a full level must appear on channel 13 and
// nowhere else. Passing no vocabulary on the same line must still be a parse error --
// otherwise this test would pass with the vocabulary ignored.
void test_a_show_attribute_name_reaches_the_wire() {
    gma2port::Console console;
    gma2port::Programmer programmer;
    gma2port::PatchEntry entry;
    entry.fixture = 2;
    entry.address = 9;
    entry.footprint = 10;
    console.patch().set(entry);
    console.patch().set_channel_attribute(2, 4, "GOBO1");
    console.patch().set_channel_attribute(2, 0, "DIM");

    const std::vector<std::string> names = {"DIM", "GOBO1"};

    // Without the vocabulary the line cannot be parsed at all.
    assert(gma2port::parse_command("Fixture 2 At Gobo1 100").kind ==
           gma2port::CommandKind::Invalid);

    const auto cmd = gma2port::parse_command("Fixture 2 At Gobo1 100", names);
    assert(cmd.kind == gma2port::CommandKind::SetAt);
    assert(cmd.attribute == "gobo1");

    assert(programmer.apply(cmd).ok);
    assert(console.apply(cmd, programmer).ok);
    console.tick(0.0, true);
    const auto frame = console.dmx_frame(1);
    assert(frame[12] == 255); // address 9 + channel offset 4 = channel 13
    assert(frame[8] == 0);    // the dimmer on this fixture must stay dark
    std::cout << "ok: a show attribute name reaches the wire\n";
}

// A NaN level must never become a channel value.
//
// Measured: surpriz carries 198 NaN levels and for_my_deepseek 14. They were dropped
// only by accident -- every comparison against NaN is false, so `nan < 0 || nan > 100`
// was false and the value passed the range test. Relying on that is one refactor away
// from casting NaN to a uint8 and sending an undefined slot to the rig.
void test_a_nan_level_is_refused() {
    gma2port::Console console;
    gma2port::ShowSummary s = make_summary();
    gma2::CueLevels cl;
    cl.cue_position = 1;
    gma2::CueLevel nan_level;
    nan_level.address = 44;
    nan_level.value = std::numeric_limits<float>::quiet_NaN();
    nan_level.percent = true;
    cl.levels.push_back(nan_level);
    gma2::CueLevel good;
    good.address = 45;
    good.value = 50.0f;
    good.percent = true;
    cl.levels.push_back(good);
    s.levels[1].push_back(cl);
    s.levels_reliable = true;

    assert(gma2port::load_cues_into(console, s) == 3);
    const auto* loaded = console.find_cue(1, 1);
    assert(loaded != nullptr);
    // The NaN channel is absent, not stored as a zero and not stored as a NaN.
    assert(loaded->channels.find(44) == loaded->channels.end());
    // Its neighbour still loads: one bad value must not cost the cue.
    assert(loaded->channels.count(45) == 1);
    assert(loaded->channels.at(45) == 50.0);
    std::cout << "ok: a NaN level is refused and its neighbour survives\n";
}

// The Macro pool was populated with collect_names(93), but class 93 is DB_SEQUENCE: the pool
// showed sequence names while the show's own macros (class 87 -> 89) were never listed. This pins
// the real data on the vendored demo show and the slot numbering that keeps empty slots.
void test_macro_pool_reads_class_89_not_sequences() {
    const std::string demo = std::string(GMA2_DEMO_DIR) + "/rpu demo show.show.gz";
    const gma2port::ShowSummary summary = gma2port::load_summary(demo);
    assert(summary.macros.size() == 19);
    assert(summary.macros.at(0).number == "1");
    assert(summary.macros.at(0).name == "Setup");
    assert(summary.macros.at(8).number == "9");
    assert(summary.macros.at(8).name == "Save Show");
    // Slots 7 and 8 are empty class-0 records: they keep their numbers so "Save Show" is slot 9.
    assert(summary.macros.at(6).name.empty());
    assert(summary.macros.at(7).name.empty());
    // The sequence (class 93) is a different object and must not leak into the macro pool.
    for (const auto& item : summary.macros)
        assert(item.name.find("SEQUENCE") == std::string::npos);
    std::cout << "ok: macro pool lists class-89 macros by slot, not sequences\n";
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--vendor") {
        test_macro_pool_reads_class_89_not_sequences();
        return 0;
    }
    test_cues_reach_the_console();
    test_a_loaded_cue_can_be_go_ne();
    test_timing_travels_with_the_cue();
    test_unrecovered_timing_is_not_invented();
    test_levels_are_not_invented();
    test_sequences_are_numbered_by_show_order();
    test_decoded_levels_reach_the_cue();
    test_one_untrusted_cue_does_not_darken_the_rest();
    test_a_browser_row_names_the_cue_the_console_holds();
    test_programmer_stages_before_the_console_copies();
    test_a_show_attribute_name_reaches_the_wire();
    test_a_nan_level_is_refused();
    std::cout << "all show_load tests passed\n";
    return 0;
}

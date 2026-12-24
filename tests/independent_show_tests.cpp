#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include "gma2port/show_summary.hpp"
#include "gma2port/browser.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unistd.h>

namespace {
using namespace gma2port;
struct TempDir {
    std::filesystem::path path;
    TempDir() {
        char pattern[] = "/tmp/gma2port-independent-XXXXXX";
        const char* dir = ::mkdtemp(pattern);
        assert(dir);
        path = dir;
    }
    ~TempDir() { std::error_code e; std::filesystem::remove_all(path, e); }
};

struct Desk {
    Console console;
    Programmer programmer;
    ExecutorBank bank;
    Desk() {
        bank.assign_sequences({"Front Wash", "Side Light", "Unused"});
        console.set_executors(&bank);
    }
    Console::Result apply(const std::string& line) {
        const auto cmd = parse_command(line);
        const auto pr = programmer.apply(cmd);
        const auto cr = console.apply(cmd, programmer);
        return cr.message.empty() ? Console::Result{pr.ok, pr.message} : cr;
    }
    void run(const std::string& line) {
        const auto result = apply(line);
        if (!result.ok)
            std::cerr << "Failed: " << line << ": " << result.message << '\n';
        assert(result.ok);
    }
    void load(const std::string& path) {
        Command command;
        command.kind = CommandKind::Load; command.path = path;
        const auto result = console.apply(command, programmer);
        if (!result.ok)
            std::cerr << result.message << '\n';
        assert(result.ok);
    }
};

std::string bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream s; s << in.rdbuf(); return s.str();
}

void authored_show_round_trip(const TempDir& tmp) {
    Desk a;
    a.run("Patch Fixture 1 At Universe 1 Address 11 Type RGBW");
    auto patch = *a.console.patch().find(1);
    patch.name = "Front Fixture";
    patch.fixture_id = 101;
    patch.channel_id = 17;
    assert(a.console.patch().set(patch));
    a.console.patch().set_channel_attribute(1, 0, "RED");
    a.run("Fixture 1 At 37");
    a.run("Fixture 1 At Red 80");
    a.run("Channel 10 At 50");
    a.run("Fade 0.123456789");
    a.run("Delay 0.987654321");
    a.run("Store Cue 999");
    a.run("Label Cue 999 \"First look\"");
    a.run("Fixture 1"); // a group contains fixture IDs, not the previously selected raw DMX channel
    a.run("Store Group 1");
    a.run("Store Preset 5.1");
    a.run("Effect 2 Period 2 Base 50 Width 40 Fixture 1");
    a.run("Effect 2 Form Ramp");
    a.run("Macro 19 \"Fixture 1 At 25\"");
    a.run("Macro 19 \"Channel 10 At 31\"");
    a.run("Assign Timer 4 /timermode = Countdown /countdowntime = 20 /name = \"Tea Break\" /whenrestarting = Reset");
    assert(a.bank.clear_assignment(1));
    assert(a.bank.assign_sequence(2, 1));
    a.bank.set_fader(0, .35);
    a.bank.set_fader(2, .5);
    a.bank.set_flash(2, true);
    a.bank.set_flash(2, true); // repeated down must not lose the saved authored level
    assert(a.bank.fader(2) == 1.0 && a.bank.authored_fader(2) == .5);
    const auto path = (tmp.path/"roundtrip.show").string();
    a.run("Save " + path);
    SavedShow saved;
    std::string error;
    assert(load_show(path, saved, error));
    assert(saved.cues.size() == 1 && saved.cues.front().number == 999);
    assert(saved.cues.front().timing.fade == a.console.cues().front().timing.fade);
    assert(saved.cues.front().timing.delay == a.console.cues().front().timing.delay);
    assert(saved.cues.front().channels.at(10) == 50);
    assert((saved.groups.at(1) == std::vector<int>{1}));
    assert(saved.patches.front().fixture_id == 101 && saved.patches.front().channel_id == 17);
    assert(saved.executors[1].sequence == 0 && saved.executors[2].fader == .5);
    assert(saved.macros.at(19).size() == 2);
    assert(saved.timers.at(4).name == "Tea Break" && saved.timers.at(4).when_restarting_reset);
    Desk b;
    b.run("Macro 99 \"Fixture 2 At 100\"");
    b.run("Assign Timer 5 /timermode = Stopwatch");
    b.bank.assign_sequences({"Wrong", "Extra", "More", "Another"});
    b.load(path);
    assert(b.console.load_revision() == 1);
    assert(b.bank.size() == 3 && b.bank.sequence_of(1) == 0 &&
           b.bank.executors()[0].label == "Front Wash");
    assert(b.bank.fader(2) == .5);
    assert(b.console.macros() == saved.macros && !b.console.macros().count(99));
    assert(b.console.timer(5) == nullptr && b.console.timer(4)->name == "Tea Break");
    assert(!b.console.timer(4)->running && b.console.timer_value(4) == 20.0);
    assert(b.console.patch().find(1)->fixture_id == 101);
    assert(b.console.effects().effects().front().form == saved.effects.front().form);
    const auto another = (tmp.path/"another.show").string();
    b.run("Save " + another);
    assert(bytes(path) == bytes(another));
    // Fresh independent process model: exact same playback state at every sample.
    Desk c; c.load(path);
    b.run("Go Cue 999"); c.run("Go Cue 999");
    for (double t : {0.0, .5, 1.0, 1.5, 2.0}) {
        b.console.tick(t, false); c.console.tick(t, false);
        assert(b.console.dmx_frame(1) == c.console.dmx_frame(1));
    }
    b.run("Macro 19");
    b.console.tick(3.0, false);
    assert(b.programmer.raw_channels().at(10) == 31);
    b.run("Go Timer 4");
    b.console.tick(4.0, false);
    assert(b.console.timer_value(4) < 20.0);
    std::cout << "ok: real command Store/Save/Load/Go, levels, effect form, macro, timer, patch IDs and empty executor slots\n";
}

void no_previous_show_output_or_tail_macro(const TempDir& tmp) {
    const auto empty = (tmp.path/"empty.show").string();
    std::string error;
    assert(save_show(empty, SavedShow{}, error));
    Desk d;
    d.run("Fixture 5 At 100");
    d.run("Channel 9 At 100");
    d.console.set_tester_level(20, 100);
    d.run("Highlight");
    d.run("Fade 2");
    d.run("Store Cue 9");
    d.run("Go Cue 9");
    d.console.tick(0, false);
    assert(d.console.dmx_frame(1)[19] == 255);
    d.run("Macro 1 \"Load " + empty + "\"");
    d.run("Macro 1 \"Channel 20 At 100\"");
    d.run("Macro 1");
    assert(d.console.load_revision() == 1);
    d.console.tick(10, false);
    for (const auto v : d.console.dmx_frame(1)) assert(v == 0);
    assert(!d.console.highlight_on() && !d.console.tester_active());
    assert(!d.console.pending_timing().fade && d.console.current_cue() == 0);
    assert(d.console.macros().empty() && d.bank.size() == 0);
    d.load(empty);
    assert(d.console.load_revision() == 2); // same path is still a new session
    std::cout << "ok: old output, tester, highlight, timing, executor and macro tail never carry across Load\n";
}

void parser_rejects_bad_without_destroying_old_show(const TempDir& tmp) {
    Desk d;
    d.run("Fixture 1 At 35");
    d.run("Store Cue 1");
    const auto bad = (tmp.path/"bad.show").string();
    for (const auto* body : {
         "cue 1 1 fade=nan delay=-\n",
         "cue 1 1 fade=- delay=- trigger_time=\n",
         "cue 1 1 fade=- delay=- trigger_time=nan\n",
         "cue 1 1 fade=- delay=-\ncue 1 1 fade=- delay=-\n",
         "executor 2 X seq=-1 fader=0.5 on=0\n",
         "executor 2 X seq=2 fader=0.5 on=3\n",
         "timer 4 Name 1 3 2\n",
         "timer 4 Name 1 1 20\ntimer 4 Name 1 1 20\n",
         "macro 1 \"Go Cue 1\" unparsed\n",
         "preset 1\npv 1 101\n",
         "preset 1\ngroup 2 1\npv 1 99\n",
         "patch 1 universe=0 address=10 footprint=1\n",
    }) {
        {
            std::ofstream out(bad);
            out << "gma2port-show 1\n" << body;
        }
        assert(!d.apply("Load " + bad).ok);
        assert(d.console.cues().size() == 1 && d.console.load_revision() == 0);
    }
    const auto target = (tmp.path/"untouched.show").string();
    d.run("Save " + target);
    const auto original = bytes(target);
    d.console.append_macro(7, "Fixture 1 At 50\nbogus line");
    assert(!d.apply("Save " + target).ok);
    assert(bytes(target) == original);
    std::cout << "ok: malformed input fails transactionally and invalid save does not replace target\n";
}

void refuse_unrepresentable_native_changes(const TempDir& tmp) {
    // Synthetic signature only: these checks must refuse before opening a native source.
    const auto target = (tmp.path/"protected.show.gz").string();
    const auto sentinel = std::string("\x1f\x8b\x08", 3) + "not a vendor file";
    { std::ofstream out(target, std::ios::binary); out << sentinel; }
    Desk d;
    d.run("Patch Fixture 1 At Universe 1 Address 1");
    d.run("Fixture 1 At 50");
    d.run("Store Cue 1");
    d.console.set_source_show((tmp.path/"nonexistent.show.gz").string());
    d.console.record_native_pool_baseline(d.programmer);
    assert(d.bank.assign_sequence(0, 7));
    auto attempt = d.apply("Save " + target);
    assert(!attempt.ok && attempt.message.find("executor assignments changed") != std::string::npos);
    assert(bytes(target) == sentinel);
    assert(d.bank.assign_sequence(0, 1));
    d.console.patch().set_inverted(1, true, false);
    attempt = d.apply("Save " + target);
    assert(!attempt.ok && attempt.message.find("patch inversion changed") != std::string::npos);
    assert(bytes(target) == sentinel);
    std::cout << "ok: native unsupported assignment/inversion refuses before reading or writing\n";
}

void port_summary_uses_real_numbers(const TempDir& tmp) {
    SavedShow s;
    SavedCue c;
    c.sequence = 7; c.number = 999; c.label = "My lighting cue";
    c.channels[3] = 45;
    s.cues.push_back(c);
    s.patches.push_back(PatchEntry{1, 1, 10, 4, "Fixture A"});
    s.patch_types[1] = "Type With Spaces";
    s.effects.push_back(SavedEffect{2, "Effect With Spaces", {1}, 50, 25, 2, .5, "Lfo"});
    s.executors.push_back(SavedExecutor{4, 7, "Executor With Spaces", .5, false});
    const auto path = (tmp.path/"sparse.show").string();
    std::string error;
    assert(save_show(path, s, error));
    SavedShow loaded;
    assert(load_show(path, loaded, error));
    assert(same_show_data(s, loaded));
    assert(is_port_show(path));
    const auto summary = load_port_summary(path);
    assert(summary.hierarchy.size() == 1 && summary.sequences.front().number == "7");
    assert(summary.cues.front().number == "7.999");
    Browser browser; browser.load(summary.hierarchy);
    assert(browser.rows().size() == 2 && browser.rows()[1].key == "7.999");
    assert(summary.fixtures.front().name == "Fixture A");
    std::cout << "ok: own show builds exact browser numbers and retains multi-word profile names\n";
}
void patch_moves_are_transactional(const TempDir& tmp) {
    Desk d;
    PatchEntry custom{1, 1, 10, 4, "Native/custom fixture"};
    custom.fixture_id = 101;
    custom.channel_id = 71;
    assert(d.console.patch().set(custom));
    d.console.patch().set_type(1, "Custom profile");
    d.console.patch().set_channel_attribute(1, 2, "PAN");
    d.console.patch().set_inverted(1, true, false);
    d.run("Fixture 1 At Pan 25");
    d.run("Store Cue 1");
    d.run("Clear"); d.run("Clear"); d.run("Clear");
    d.run("Go Cue 1");
    d.console.tick(0, false);
    assert(d.console.dmx_frame(1)[11] == 191);
    d.run("Patch Fixture 2 At Universe 1 Address 30 Footprint 3");
    // All rejected operations leave the actual patch and output unchanged.
    for (const char* command : {
        "Patch Fixture 1 At Universe 1 Address 29",
        "Patch Fixture 1 At Universe 1 Address 510",
        "Patch Fixture 1 At Universe 1 Address 10 Footprint 2",
        "Patch Fixture 1 At Universe 1 Address 10 Type DIMMER",
        "Patch Fixture 1 At Universe 1 Address 10 Footprint 0",
        "Patch Fixture 1 At Universe 1 Address 20.5",
        "Patch Fixture 1 At Universe 1 Address 20 trailing"
    }) {
        assert(!d.apply(command).ok);
        assert(*d.console.patch().find(1) == custom);
        assert(d.console.patch().channel_attribute_of(1, 2) == "PAN");
        d.console.tick(0, false);
        assert(d.console.dmx_frame(1)[11] == 191);
    }
    // Move the existing custom fixture to another universe, without naming type or size.
    d.run("Patch Fixture 1 At Universe 2 Address 40");
    auto moved = custom; moved.universe = 2; moved.address = 40;
    assert(*d.console.patch().find(1) == moved);
    assert(d.console.patch().type_of(1) == "Custom profile");
    assert(d.console.patch().pan_inverted(1));
    d.console.tick(1, false);
    assert(d.console.dmx_frame(1)[11] == 0);
    assert(d.console.dmx_frame(2)[41] == 191);
    d.run("Patch Fixture 1 At Universe 2 Address 40 Footprint 5");
    moved.footprint = 5;
    assert(*d.console.patch().find(1) == moved);
    // Explicit type replacement removes an obsolete custom offset if no active/stored
    // attribute levels would be reinterpreted.
    d.console.patch().set_type(2, "Other Custom");
    d.console.patch().set_channel_attribute(2, 1, "PAN");
    assert(!d.apply("Patch Fixture 2 At Universe 1 Address 30 Footprint 3 Type RGBW").ok);
    d.run("Patch Fixture 2 At Universe 1 Address 30 Type RGBW");
    assert(d.console.patch().find(2)->footprint == 4);
    assert(d.console.patch().channel_attribute_of(2, 1).empty());
    assert(!d.apply("Patch Fixture 2 At Universe 1 Address 30 Footprint 1").ok);
    d.run("Fixture 2 At Green 60");
    d.console.tick(1, false);
    assert(d.console.dmx_frame(1)[30] == 153);
    const auto path = (tmp.path/"moved.show").string();
    d.run("Save " + path);
    Desk fresh;
    fresh.load(path);
    assert(*fresh.console.patch().find(1) == moved);
    assert(fresh.console.patch().type_of(1) == "Custom profile");
    assert(fresh.console.patch().channel_attribute_of(1, 2) == "PAN");
    assert(fresh.console.patch().pan_inverted(1));
    fresh.run("Go Cue 1");
    fresh.console.tick(0, false);
    assert(fresh.console.dmx_frame(2)[41] == 191);
    assert(fresh.console.dmx_frame(1)[11] == 0);
    std::cout << "ok: repatch preserves identity, map, inversion and actual output through Save/Load\n";
}

void absolute_channel_conflicts() {
    Desk d;
    d.run("Patch Fixture 1 At Universe 1 Address 10 Footprint 3");
    StoredCue cue;
    cue.sequence = 1; cue.number = 1; cue.channels[11] = 65;
    d.console.put_cue(cue);
    d.console.set_source_show("synthetic-native.show.gz");
    d.console.record_native_pool_baseline(d.programmer);
    const auto previous = *d.console.patch().find(1);
    assert(!d.apply("Patch Fixture 1 At Universe 2 Address 10").ok);
    assert(!d.apply("Patch Fixture 1 At Universe 1 Address 20").ok);
    assert(!d.apply("Patch Fixture 2 At Universe 1 Address 11").ok);
    assert(*d.console.patch().find(1) == previous);
    // Unchanged address/footprint is not falsely refused.
    d.run("Patch Fixture 1 At Universe 1 Address 10");
    d.run("Go Cue 1");
    d.console.tick(0, false);
    assert(d.console.dmx_frame(1)[10] == 166);
    assert(d.console.dmx_frame(1)[20] == 0);
    d.run("Channel 50 At 80");
    assert(!d.apply("Patch Fixture 3 At Universe 1 Address 50").ok);
    assert(!d.console.patch().find(3));
    d.run("Patch Fixture 3 At Universe 2 Address 50");
    std::cout << "ok: raw channel spans refuse movement or acquisition without remapping existing cues\n";
}

void unpatch_is_atomic_and_keeps_routing(const TempDir& tmp) {
    Desk d;
    d.run("Patch Fixture 1 At Universe 1 Address 10");
    d.run("Patch Fixture 2 At Universe 1 Address 20");
    d.run("Fixture 2 At 50");
    d.run("Store Cue 1");
    d.run("Clear"); d.run("Clear"); d.run("Clear");
    d.run("Go Cue 1");
    d.console.tick(0, false);
    assert(d.console.dmx_frame(1)[19] == 128);
    d.run("Channel 1");
    assert(!d.console.unpatch_selected(d.programmer).ok);
    assert(d.console.patch().size() == 2);
    d.run("Fixture 1 Thru 2");
    assert(!d.console.unpatch_selected(d.programmer).ok);
    assert(d.console.patch().size() == 2);
    d.run("Fixture 1 + 99");
    assert(!d.console.unpatch_selected(d.programmer).ok);
    assert(d.console.patch().size() == 2);
    d.run("Fixture 1");
    assert(d.console.unpatch_selected(d.programmer).ok);
    assert(d.console.patch().size() == 1 && !d.console.patch().find(1));
    d.console.tick(0, false);
    assert(d.console.dmx_frame(1)[19] == 128);
    assert(d.console.dmx_frame(1)[1] == 0);
    const auto path = (tmp.path/"unpatched.show").string();
    d.run("Save " + path);
    Desk fresh;
    fresh.load(path);
    assert(!fresh.console.patch().find(1) && fresh.console.patch().find(2));
    fresh.run("Go Cue 1");
    fresh.console.tick(0, false);
    assert(fresh.console.dmx_frame(1)[19] == 128);
    // Last-entry deletion must not switch hidden fixture levels to identity output.
    Desk last;
    last.run("Patch Fixture 1 At Universe 1 Address 10");
    last.run("Fixture 99 At 80");
    last.console.tick(0, false);
    assert(last.console.dmx_frame(1)[98] == 0);
    last.run("Fixture 1");
    assert(!last.console.unpatch_selected(last.programmer).ok);
    assert(last.console.patch().size() == 1);
    last.console.tick(1, false);
    assert(last.console.dmx_frame(1)[98] == 0);
    last.run("Clear"); last.run("Clear"); last.run("Clear");
    last.console.tick(2, false);
    last.run("Fixture 1");
    assert(last.console.unpatch_selected(last.programmer).ok);
    assert(last.console.patch().size() == 0);
    last.console.tick(3, false);
    assert(last.console.dmx_frame(1)[98] == 0);
    std::cout << "ok: raw/missing/mixed batch refusal, safe unpatch and last-patch output invariant\n";
}

void unpatch_blocks_other_references() {
    for (const char* command : {
        "Fixture 1 At 50", "Fixture 1 At Red 50", "Channel 11 At 80",
        "Effect 1 Period 2 Fixture 1"
    }) {
        Desk d;
        d.run("Patch Fixture 1 At Universe 1 Address 10 Type RGBW");
        d.run("Patch Fixture 2 At Universe 1 Address 20");
        d.run(command);
        d.run("Fixture 1");
        assert(!d.console.unpatch_selected(d.programmer).ok);
        assert(d.console.patch().size() == 2);
    }
    Desk raw;
    raw.run("Patch Fixture 1 At Universe 1 Address 10 Type RGBW");
    raw.run("Patch Fixture 2 At Universe 1 Address 20");
    StoredCue cue;
    cue.sequence = 1; cue.number = 1; cue.channels[11] = 65;
    raw.console.put_cue(cue);
    raw.run("Fixture 1");
    assert(!raw.console.unpatch_selected(raw.programmer).ok);
    assert(raw.console.patch().size() == 2);
    raw.run("Go Cue 1");
    raw.console.tick(0, false);
    assert(raw.console.dmx_frame(1)[10] == 166);
    std::cout << "ok: programmer, attributes, raw cue/channel and effect references refuse unpatch\n";
}

void custom_dimmer_console_frames() {
    Desk d;
    assert(d.console.patch().set(PatchEntry{1,1,10,4,"Custom"}));
    d.console.patch().set_type(1, "Unknown custom");
    d.console.patch().set_channel_attribute(1, 0, "PAN");
    d.console.patch().set_channel_attribute(1, 2, "DIM");
    d.run("Patch Fixture 2 At Universe 1 Address 20");
    d.run("Fixture 1 At 50");
    d.run("Fixture 2 At 30");
    d.console.tick(0,false);
    assert(d.console.dmx_frame(1)[9] == 0);
    assert(d.console.dmx_frame(1)[11] == 128);
    assert(d.console.dmx_frame(1)[19] == 77);
    d.run("Channel 12");
    d.run("Highlight");
    d.console.tick(1,false);
    assert(d.console.dmx_frame(1)[9] == 0 && d.console.dmx_frame(1)[11] == 255);
    d.run("Highlight");
    d.run("Solo");
    d.console.tick(2,false);
    assert(d.console.dmx_frame(1)[9] == 0 && d.console.dmx_frame(1)[11] == 128);
    assert(d.console.dmx_frame(1)[19] == 0);
    d.run("Solo");
    d.run("Fixture 1");
    d.run("Highlight");
    d.console.tick(3,false);
    assert(d.console.dmx_frame(1)[9] == 0 && d.console.dmx_frame(1)[11] == 255);
    std::cout << "ok: custom physical dimmer is shared by output, Highlight and Solo\n";
}

} // namespace

int main() {
    TempDir dir;
    authored_show_round_trip(dir);
    no_previous_show_output_or_tail_macro(dir);
    parser_rejects_bad_without_destroying_old_show(dir);
    refuse_unrepresentable_native_changes(dir);
    port_summary_uses_real_numbers(dir);
    patch_moves_are_transactional(dir);
    absolute_channel_conflicts();
    unpatch_is_atomic_and_keeps_routing(dir);
    unpatch_blocks_other_references();
    custom_dimmer_console_frames();
}

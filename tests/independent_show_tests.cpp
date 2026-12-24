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
} // namespace

int main() {
    TempDir dir;
    authored_show_round_trip(dir);
    no_previous_show_output_or_tail_macro(dir);
    parser_rejects_bad_without_destroying_old_show(dir);
    refuse_unrepresentable_native_changes(dir);
    port_summary_uses_real_numbers(dir);
}

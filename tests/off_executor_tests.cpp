// Off Executor must release ONE sequence and leave the others driving.
//
// The old code put `Off` in the same branch as `Select`, so it answered ok=1 and changed no
// output at all. A test that only checks the reply would have passed against that. This one
// checks the WIRE: two sequences playing, Off on one, and the affected channels must go dark
// while the untouched ones keep their level.
#include "gma2port/console.hpp"
#include "gma2port/command.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/programmer.hpp"
#include <cassert>
#include <cstdio>
#include <map>

using namespace gma2port;

namespace {

// A programmer whose values set fixture N to `percent`, applied through the console.
struct Rig {
    Console console;
    Programmer prog;
    // The console resolves `Off Executor 201` through the bank, because an executor number is not
    // a sequence number. Without a bank the command must refuse rather than guess.
    ExecutorBank bank;
    double now = 0.0;
    std::vector<std::string> attrs;

    Rig() {
        console.set_executors(&bank);
        // One executor per sequence, the console's default assignment: executor 201 -> sequence 1.
        bank.assign_sequences({"Seq 1", "Seq 2", "Seq 3"});
    }

    void select_fixture(int fixture, double percent) {
        const std::string text = "Fixture " + std::to_string(fixture) + " At " +
                                 std::to_string(static_cast<int>(percent));
        const auto cmd = parse_command(text, attrs);
        // The programmer is a separate step, exactly as the window does it: parse, apply to the
        // programmer, then hand the programmer to the console. Calling only console.apply left the
        // programmer empty and every Store refused -- which is how this test first failed.
        const auto applied = prog.apply(cmd);
        assert(applied.ok);
        const auto r = console.apply(cmd, prog);
        assert(r.ok);
    }
    void store_cue(int sequence, int number) {
        const std::string text =
            "Store Sequence " + std::to_string(sequence) + " Cue " + std::to_string(number);
        const auto cmd = parse_command(text, attrs);
        const auto r = console.apply(cmd, prog);
        assert(r.ok);
    }
    // Runs a command end to end the way the UI does, and asserts it was accepted.
    Console::Result run(const std::string& text) {
        const auto cmd = parse_command(text, attrs);
        const auto applied = prog.apply(cmd);
        auto r = console.apply(cmd, prog);
        if (!applied.message.empty() && r.message.empty())
            r.message = applied.message;
        return r;
    }
};

} // namespace

int main() {
    {
        Console con;
        Programmer p;
        ExecutorBank bank;
        bank.assign_sequences({"One", "Two"});
        con.set_executors(&bank);
        StoredCue one; one.sequence = 1; one.number = 1; one.channels[1] = 37;
        StoredCue two; two.sequence = 2; two.number = 1; two.channels[2] = 80;
        con.put_cue(one); con.put_cue(two);
        auto run = [&](const std::string& line) {
            auto cmd = parse_command(line, {});
            auto pr = p.apply(cmd);
            auto cr = con.apply(cmd, p);
            return cr.message.empty() ? pr.ok : cr.ok;
        };
        assert(run("Go Sequence 1") && run("Go Sequence 2"));
        con.tick(0, false);
        assert(con.dmx_frame(1)[0] == 94 && con.dmx_frame(1)[1] == 204);
        assert(run("Off Sequence 1")); // named sequence, not the last playhead (2)
        con.tick(1, false);
        assert(con.dmx_frame(1)[0] == 0 && con.dmx_frame(1)[1] == 204);
        assert(!run("Off Preset 999"));
        assert(!run("Off Executor 202 + 299")); // preflight entire list, no partial release
        con.tick(2, false);
        assert(con.dmx_frame(1)[1] == 204);
        assert(run("Go Sequence 1"));
        assert(run("Off Sequence 1 + 2"));
        con.tick(3, false);
        assert(con.dmx_frame(1)[0] == 0 && con.dmx_frame(1)[1] == 0);
        assert(run("Go Sequence 2") && run("Delete Sequence 2"));
        con.tick(4, false);
        assert(con.dmx_frame(1)[1] == 0 && !con.sequence_active(2));
        std::puts("ok: explicit Off and Delete release only named playback; invalid lists preserve output");
    }
    // --- one sequence: Off must actually take it off the wire ---------------------
    {
        Rig rig;
        rig.select_fixture(1, 100);
        rig.store_cue(1, 1);
        rig.run("Clear");
        rig.run("Clear");
        rig.run("Clear");
        rig.run("Go Sequence 1");
        rig.console.tick(0.0);
        const auto before = rig.console.output_values();
        assert(before.count(1) != 0 && before.at(1) > 50.0);
        assert(rig.console.sequence_active(1));

        const auto off = parse_command("Off Executor 201", rig.attrs);
        assert(off.kind == CommandKind::Off);
        const auto r = rig.console.apply(off, rig.prog);
        assert(r.ok);
        assert(!rig.console.sequence_active(1));

        rig.console.tick(0.1);
        const auto after = rig.console.output_values();
        // Fixture 1 must be gone from the output, or at zero. Either is honest darkness.
        const auto it = after.find(1);
        assert(it == after.end() || it->second < 1.0);
        std::printf("ok: Off Executor released sequence 1 (fixture 1 was %.0f, now %s)\n",
                    before.at(1), it == after.end() ? "absent" : std::to_string(it->second).c_str());
    }

    // --- two sequences: Off on one must NOT touch the other ----------------------
    {
        Rig rig;
        rig.select_fixture(1, 100);
        rig.store_cue(1, 1);
        rig.select_fixture(2, 80);
        rig.store_cue(2, 1);
        rig.run("Clear");
        rig.run("Clear");
        rig.run("Clear");
        // Play both. Bare `Go` is sequence 1; the second sequence is started explicitly.
        rig.run("Go Sequence 1");
        rig.run("Go Sequence 2");
        rig.console.tick(0.0);
        const auto both = rig.console.output_values();
        assert(both.count(1) != 0 && both.count(2) != 0);
        std::printf("ok: both sequences playing (f1=%.0f f2=%.0f)\n", both.at(1), both.at(2));

        rig.run("Off Executor 201");
        rig.console.tick(0.1);
        const auto after = rig.console.output_values();
        const auto it2 = after.find(2);
        // Fixture 2 belongs to sequence 2 and must be untouched by sequence 1's Off.
        assert(it2 != after.end() && it2->second > 50.0);
        std::printf("ok: Off on sequence 1 left sequence 2 driving (f2=%.0f)\n", it2->second);
    }

    // --- Off does not delete: the cue survives and plays again --------------------
    {
        Rig rig;
        rig.select_fixture(3, 90);
        rig.store_cue(1, 1);
        rig.run("Clear");
        rig.run("Clear");
        rig.run("Clear");
        rig.run("Go Sequence 1");
        rig.console.tick(0.0);
        rig.run("Off Executor 201");
        rig.console.tick(0.1);
        const std::size_t cues_after_off = rig.console.cues().size();
        assert(cues_after_off != 0);
        rig.run("Go Sequence 1");
        rig.console.tick(0.2);
        const auto again = rig.console.output_values();
        const auto it = again.find(3);
        assert(it != again.end() && it->second > 50.0);
        std::printf("ok: Off kept the cue and Go restored the output\n");
    }

    // --- Off on something already off reports success, and says so ---------------
    {
        Rig rig;
        const auto r = rig.run("Off Executor 202");
        assert(r.ok);
        assert(r.message.find("not running") != std::string::npos);
        std::printf("ok: Off on a stopped executor is legal and says it was not running\n");
    }

    std::printf("all Off Executor tests passed\n");
    return 0;
}

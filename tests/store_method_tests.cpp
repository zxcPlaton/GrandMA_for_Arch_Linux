// Store methods do different things, and each is asserted on the stored cue, not the reply.
//
// "Store" is not one operation. The desk's Choose Store Method offers Overwrite, Merge, Remove and
// Release, and they are not synonyms:
//
//   Overwrite  the cue becomes exactly the programmer
//   Merge      the cue keeps what it had and the programmer is written over it, TIMING KEPT
//   Remove     the cue's stored values are taken away (the cue still exists)
//   Release    only the programmer's contribution is dropped, the recorded picture survives
//
// A port that answers "Stored 1 cue(s)" to all four has one method and four labels. Each case below
// reads the cue's own values afterwards, so a reply that lies cannot pass.
#include "gma2port/command.hpp"
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gma2port;

namespace {
const std::vector<std::string> kNoAttrs;

void run(Programmer& p, Console& c, const std::string& text) {
    const auto cmd = parse_command(text, kNoAttrs);
    assert(cmd.kind != CommandKind::Invalid);
    // The results are deliberately discarded: this helper stages and applies, and every case below
    // asserts on the STORED CUE rather than on either reply. Casting to void says so explicitly
    // instead of leaving a nodiscard warning that would have to be silenced elsewhere.
    (void)p.apply(cmd);
    (void)c.apply(cmd, p);
}

// The stored level for one fixture in one cue, or -1 when the cue does not hold it.
double level(Console& c, int sequence, int cue, int fixture) {
    for (const auto& sc : c.cues()) {
        if (sc.sequence != sequence || sc.number != cue)
            continue;
        const auto it = sc.values.find(fixture);
        if (it != sc.values.end())
            return it->second;
        return -1.0;
    }
    return -2.0; // cue itself is missing
}
bool exists(Console& c, int sequence, int cue) { return level(c, sequence, cue, 1) != -2.0; }
} // namespace

int main() {
    // --- the parser names every documented method -----------------------------------
    {
        struct Case {
            const char* text;
            Command::StoreMethod want;
        };
        const Case cases[] = {
            {"Store Cue 1", Command::StoreMethod::Overwrite},
            {"Store Cue 1 Overwrite", Command::StoreMethod::Overwrite},
            {"Store Cue 1 Merge", Command::StoreMethod::Merge},
            {"Store Cue 1 Status Merge", Command::StoreMethod::StatusMerge},
            {"Store Cue 1 Remove", Command::StoreMethod::Remove},
            {"Store Cue 1 Release", Command::StoreMethod::Release},
        };
        for (const auto& k : cases) {
            const auto cmd = parse_command(k.text, kNoAttrs);
            assert(cmd.kind == CommandKind::Store);
            assert(cmd.store_method == k.want);
        }
        // A bare Store still means Overwrite, so existing behaviour is unchanged.
        assert(parse_command("Store Cue 1", kNoAttrs).store_method ==
               Command::StoreMethod::Overwrite);
        std::printf("ok: all five store methods parse, bare Store stays Overwrite\n");
    }

    // --- Overwrite replaces the cue --------------------------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        assert(level(c, 1, 1, 1) == 50.0);
        // A second, different value overwrites rather than merging.
        run(p, c, "Fixture 1 At 90");
        run(p, c, "Store Cue 1 Overwrite");
        assert(level(c, 1, 1, 1) == 90.0);
        std::printf("ok: Overwrite replaces the cue (50 -> 90)\n");
    }

    // --- Merge keeps the earlier value and adds the new one -------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        // Second fixture only. A plain Overwrite would lose fixture 1 entirely.
        run(p, c, "Clear");
        run(p, c, "Fixture 2 At 70");
        run(p, c, "Store Cue 1 Merge");
        assert(level(c, 1, 1, 1) == 50.0); // kept from before
        assert(level(c, 1, 1, 2) == 70.0); // added by the merge
        std::printf("ok: Merge keeps fixture 1 at 50 and adds fixture 2 at 70\n");
    }

    // --- Merge must not silently rewrite the cue's timing ---------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fade 2.5");
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        run(p, c, "Fade 9");
        run(p, c, "Fixture 2 At 70");
        run(p, c, "Store Cue 1 Merge");
        for (const auto& sc : c.cues()) {
            if (sc.sequence == 1 && sc.number == 1) {
                // timing.fade is an optional: unwrap it rather than printing it as a double, which
                // is what the first version of this test did and g++ caught as %f on optional.
                assert(sc.timing.fade.has_value());
                assert(*sc.timing.fade == 2.5);
                std::printf("ok: Merge keeps the cue's fade at %.1fs, not the pending 9.0s\n",
                            *sc.timing.fade);
            }
        }
    }

    // --- Remove empties the cue but leaves it existing ------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        assert(level(c, 1, 1, 1) == 50.0);
        run(p, c, "Store Cue 1 Remove");
        assert(exists(c, 1, 1));
        assert(level(c, 1, 1, 1) == -1.0);
        std::printf("ok: Remove clears the stored values and keeps the cue\n");
    }

    // --- Release drops only the programmer's matching contribution ------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        // Stage the same value, then Release: the cue's contribution for fixture 1 goes.
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1 Release");
        assert(level(c, 1, 1, 1) == -1.0);
        std::printf("ok: Release drops the programmer's contribution\n");
    }

    // --- Remove and Release do not need a programmer -------------------------------
    // They act on a stored cue, so an empty programmer must not be refused. This is the case a
    // single "needs programmer" check would wrongly block.
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        run(p, c, "Clear");
        Programmer empty;
        const auto cmd = parse_command("Store Cue 1 Remove", kNoAttrs);
        const auto r = c.apply(cmd, empty);
        assert(r.ok);        std::printf("ok: Remove works with an empty programmer\n");
    }

    // --- naming a cue that does not exist is not a success -------------------------
    {
        Console c;
        Programmer p;
        const auto cmd = parse_command("Store Cue 99 Remove", kNoAttrs);
        const auto r = c.apply(cmd, p);
        assert(r.ok);
        // It reports 0 removals rather than claiming a cue was removed.
        assert(r.message.find(" 0 ") != std::string::npos);
        std::printf("ok: Remove on a missing cue reports 0, not a phantom success: %s\n",
                    r.message.c_str());
    }

    std::printf("all store method tests passed\n");
    return 0;
}

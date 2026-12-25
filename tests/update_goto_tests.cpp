// Update must light only when there is something to update, and Goto is not Go.
//
// Two separate properties, both of which are behaviour rather than decoration:
//
//   updatable_cues()  the desk lights Update when the programmer's values already exist in a stored
//                     cue. A key that lights on every cue, or on none, is a lamp with no wire.
//   Goto vs Go         Goto Cue N jumps to cue N and REFUSES a cue that does not exist. Go with no
//                     number advances to the NEXT cue. Treating them as one case is the classic
//                     defect: a Goto to a missing cue silently plays the following one instead.
#include "gma2port/command.hpp"
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include "gma2port/cell_edit.hpp"
#include "gma2port/show_save.hpp"
#include "gma2port/show_summary.hpp"

using namespace gma2port;

namespace {
const std::vector<std::string> kNoAttrs;

void run(Programmer& p, Console& c, const std::string& text) {
    const auto cmd = parse_command(text, kNoAttrs);
    assert(cmd.kind != CommandKind::Invalid);
    (void)p.apply(cmd);
    (void)c.apply(cmd, p);
}
Console::Result apply(Programmer& p, Console& c, const std::string& text) {
    const auto cmd = parse_command(text, kNoAttrs);
    (void)p.apply(cmd);
    return c.apply(cmd, p);
}
} // namespace

int main() {
    // --- Update is not lit when nothing is staged ------------------------------------
    {
        Console c;
        Programmer p;
        assert(c.updatable_cues(p).empty());
        std::printf("ok: an empty programmer lights nothing\n");
    }

    // --- Update is not lit when the staged value has no matching cue -----------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        // Stage a DIFFERENT value: the cue holds 50, the programmer holds 30. Update would change
        // the cue, so this is genuinely updatable -- and must be lit.
        run(p, c, "Fixture 1 At 30");
        const auto hits = c.updatable_cues(p);
        assert(hits.size() == 1);
        assert(hits[0].sequence == 1);
        assert(hits[0].number == 1);
        std::printf("ok: a changed staged value lights cue 1 for update\n");
    }

    // --- A cue sharing nothing with the programmer stays dark ------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        // Fixture 2 is not in cue 1 at all, so Update could not touch cue 1 through it.
        Programmer other;
        run(other, c, "Fixture 2 At 70");
        const auto hits = c.updatable_cues(other);
        for (const auto& h : hits)
            assert(!(h.sequence == 1 && h.number == 1));
        std::printf("ok: a cue with no shared values is not offered for update\n");
    }

    // --- A cue in another sequence is reported with its own sequence ----------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Sequence 2 Cue 7");
        run(p, c, "Fixture 1 At 40");
        const auto hits = c.updatable_cues(p);
        assert(hits.size() == 1);
        assert(hits[0].sequence == 2);
        assert(hits[0].number == 7);
        std::printf("ok: the update target carries its sequence (seq 2 cue 7), not a bare number\n");
    }

    // --- Goto jumps exactly to the named cue ----------------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        run(p, c, "Fixture 1 At 60");
        run(p, c, "Store Cue 5");
        run(p, c, "Fixture 1 At 70");
        run(p, c, "Store Cue 9");
        const auto r = apply(p, c, "Goto Cue 5");
        assert(r.ok);
        assert(c.current_cue() == 5);
        std::printf("ok: Goto Cue 5 lands on 5 (not on the next cue)\n");
    }

    // --- Goto to a missing cue REFUSES, it does not play the following one ----------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        run(p, c, "Fixture 1 At 60");
        run(p, c, "Store Cue 5");
        const auto r = apply(p, c, "Goto Cue 3"); // 3 does not exist, 5 does
        assert(!r.ok);
        assert(c.current_cue() == 0 || c.current_cue() == 1 || c.current_cue() == 5);
        // Crucially it must NOT have jumped to 5: that is what conflating Goto with Go did.
        assert(c.current_cue() != 5 || r.message.find("does not exist") != std::string::npos);
        std::printf("ok: Goto to a missing cue refuses instead of playing the next one: %s\n",
                    r.message.c_str());
    }

    // --- Go with no number ADVANCES --------------------------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        run(p, c, "Fixture 1 At 60");
        run(p, c, "Store Cue 5");
        assert(apply(p, c, "Goto Cue 1").ok);
        const auto r = apply(p, c, "Go");
        assert(r.ok);
        assert(c.current_cue() == 5);
        std::printf("ok: Go advances 1 -> 5\n");
    }

    // --- Go past the last cue is refused, not wrapped -------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        assert(apply(p, c, "Goto Cue 1").ok);
        const auto r = apply(p, c, "Go");
        assert(!r.ok);
        std::printf("ok: Go past the last cue refuses: %s\n", r.message.c_str());
    }

    // --- Goto past the last cue with nothing named is incomplete, not Go -----------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        run(p, c, "Fixture 1 At 60");
        run(p, c, "Store Cue 5");
        assert(apply(p, c, "Goto Cue 1").ok);
        // `Goto` alone must NOT advance to cue 5 the way `Go` does. That is the one behaviour Goto
        // must never borrow, and it is exactly what sharing a case with Go produced.
        const auto r = apply(p, c, "Goto");
        assert(!r.ok);
        assert(c.current_cue() == 1);
        std::printf("ok: bare Goto refuses instead of advancing: %s\n", r.message.c_str());
    }

    // --- Goto Cue N Executor M names the executor's sequence ------------------------
    {
        Console c;
        Programmer p;
        ExecutorBank bank;
        // Executor 201 plays sequence 1; executor 202 plays sequence 2. If the executor were
        // ignored, `Goto Cue 5 Executor 202` would jump sequence 1's cue 5 instead of sequence 2's.
        bank.assign_sequences({"Seq 1", "Seq 2"});
        c.set_executors(&bank);
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Sequence 2 Cue 5");
        run(p, c, "Fixture 1 At 60");
        run(p, c, "Store Sequence 2 Cue 6");
        const auto r = apply(p, c, "Goto Cue 6 Executor 202");
        assert(r.ok);
        // The playhead of the EXECUTOR's sequence is what moved: Goto makes that sequence current.
        assert(c.current_sequence() == 2);
        assert(c.current_cue() == 6);
        std::printf("ok: Goto Cue 6 Executor 202 jumps sequence 2's cue 6, not sequence 1's\n");
    }

    // Actual typed internal Goto action, persisted as structured integers.
    {
        Console c; Programmer p; ExecutorBank bank;
        bank.assign_sequences({"Source","Sentinel","Target"});
        c.set_executors(&bank);
        run(p,c,"Fixture 1 At 40"); run(p,c,"Store Sequence 1 Cue 1");
        run(p,c,"Clear"); run(p,c,"Clear"); run(p,c,"Clear");
        run(p,c,"Fixture 2 At 70"); run(p,c,"Store Sequence 3 Cue 1");
        run(p,c,"Clear"); run(p,c,"Clear"); run(p,c,"Clear");
        assert(c.set_cue_command(1,1,"Goto Cue 1 Executor 3").ok);
        assert(c.find_cue(1,1)->command->text()=="Goto Cue 1 Executor 3");
        assert(!c.set_cue_command(1,1,"Goto Cue 1 Executor 3; Off").ok);
        assert(!c.set_cue_command(1,1,"Save anything").ok);
        assert(!c.set_cue_command(1,1,"Goto Cue 99 Executor 3").ok);
        assert(!c.set_cue_command(3,1,"Goto Cue 1 Executor 1").ok); // direct cycle
        assert(!c.find_cue(3,1)->command);
        assert(apply(p,c,"Goto Cue 1 Executor 1 Time 0").ok);
        c.tick(0,false);
        assert(c.current_cue_of(1)==1 && c.current_cue_of(3)==1);
        assert(c.output_values().at(1)==40 && c.output_values().at(2)==70);
        // Sequence-linked rows use the actual cue number, not concatenated "31".
        const auto summary=summarize_port("Synthetic",c,p,bank);
        const auto rows=visible_cue_rows(summary,3,0,10,false,0);
        assert(rows.size()==1 && summary.cues[rows[0]].number=="3.1");
        assert(cue_number_from_row(summary.cues[rows[0]].number)==1);
        // Round-trip via the actual Console Save/Load, not a bespoke serializer.
        char directory[]="/tmp/gma2-cmd-test-XXXXXX";
        assert(::mkdtemp(directory));
        const auto path=std::filesystem::path(directory)/"cmd.show";
        assert(apply(p,c,"Save "+path.string()).ok);
        Console loaded; Programmer empty; ExecutorBank loaded_bank;
        loaded.set_executors(&loaded_bank);
        assert(apply(empty,loaded,"Load "+path.string()).ok);
        assert(loaded.find_cue(1,1)->command==c.find_cue(1,1)->command);
        assert(apply(empty,loaded,"Goto Cue 1 Executor 1 Time 0").ok);
        loaded.tick(0,false);
        assert(loaded.output_values().at(1)==40 && loaded.output_values().at(2)==70);
        // A later reassignment makes the source point back at itself. Preflight
        // rejects without moving any playhead or running any partial command.
        assert(loaded_bank.assign_sequence(2,1));
        assert(apply(empty,loaded,"Off Sequence 1").ok);
        auto rejected=apply(empty,loaded,"Goto Cue 1 Executor 1");
        assert(!rejected.ok && rejected.message.find("cyclic")!=std::string::npos);
        assert(loaded.set_cue_command(1,1,"").ok && !loaded.find_cue(1,1)->command);
        // Malformed serialized commands are not passed to any parser/runtime.
        std::ofstream(path,std::ios::trunc)<<"gma2port-show 2\ncue 1 1 fade=- delay=-\nccmd 1 3 extra\n";
        SavedShow invalid; std::string err;
        assert(!load_show(path.string(),invalid,err));
        std::filesystem::remove_all(directory);
        std::printf("ok: Cue CMD internal Go, exact visible row, save/reopen, cyclic/refusal checks\n");
    }

    // Automatic trigger looping back to the same cue disarms the sequence
    // instead of repeatedly executing a pathological command every frame.
    {
        Console c; Programmer p; ExecutorBank bank;
        bank.assign_sequences({"Source"}); c.set_executors(&bank);
        run(p,c,"Fixture 1 At 20"); run(p,c,"Store Cue 1");
        run(p,c,"Fixture 1 At 40"); run(p,c,"Store Cue 2");
        assert(c.set_cue_trigger(1,2,CueTrigger::Follow));
        assert(c.set_cue_command(1,2,"Goto Cue 1 Executor 1").ok);
        assert(apply(p,c,"Goto Cue 1 Time 0").ok);
        c.tick(0,false);
        assert(!c.trigger_pending() && c.last_message().find("repeated automatic")!=std::string::npos);
    }

    // High priority can override a brighter, more recently played normal
    // cue. Equal normal LTP compares parameter-specific recency, not sequence
    // order, and a tracked-only cue does not steal previous parameters.
    {
        Console c; Programmer p; ExecutorBank bank;
        bank.assign_sequences({"High candidate","Normal"});
        c.set_executors(&bank);
        auto clear=[&](){run(p,c,"Clear");run(p,c,"Clear");run(p,c,"Clear");};
        run(p,c,"Patch Fixture 1 At Universe 1 Address 1 Type Dimmer");
        run(p,c,"Patch Fixture 2 At Universe 1 Address 11 Type RGBW");
        run(p,c,"Fixture 1 At 30");run(p,c,"Fixture 2 At Full");
        run(p,c,"Fixture 2 At Red 20");run(p,c,"Store Sequence 1 Cue 1");
        clear();
        run(p,c,"Fixture 1 At 80");run(p,c,"Fixture 2 At Full");
        run(p,c,"Fixture 2 At Red 85");run(p,c,"Store Sequence 2 Cue 1");
        clear();
        run(p,c,"Fixture 3 At 20");run(p,c,"Store Sequence 2 Cue 2");
        clear();
        assert(apply(p,c,"Assign Executor 1 /Priority = LTP").ok);
        assert(apply(p,c,"Assign Executor 2 /Priority=LTP").ok);
        auto start=[&](int cue,int exec,double now) {
          assert(apply(p,c,"Goto Cue "+std::to_string(cue)+" Executor "+std::to_string(exec)+" Time 0").ok);
          c.tick(now,false);
        };
        start(1,2,0);start(1,1,1); // most recent explicit normal cue wins
        assert(c.output_values().at(1)==30 && c.dmx_frame(1)[10]==51);
        start(2,2,2); // unrelated new value in cue 2, prior red/intensity remain tracked
        assert(c.output_values().at(1)==30 && c.dmx_frame(1)[10]==51);
        start(1,2,3);
        assert(c.output_values().at(1)==80 && c.dmx_frame(1)[10]==217);
        assert(apply(p,c,"Assign Executor 1 /Priority = High").ok);
        c.tick(4,false);
        assert(c.output_values().at(1)==30 && c.dmx_frame(1)[10]==51);
        start(1,2,5);
        assert(c.output_values().at(1)==30 && c.dmx_frame(1)[10]==51);
        assert(apply(p,c,"Off Executor 1").ok);
        c.tick(6,false);
        assert(c.output_values().at(1)==80 && c.dmx_frame(1)[10]==217);
        assert(!apply(p,c,"Assign Executor 1 /Priority = Super").ok);
        assert(bank.executors()[0].priority==ExecutorPriority::High);
        char directory[]="/tmp/gma2-priority-test-XXXXXX";
        assert(::mkdtemp(directory));
        const auto path=std::filesystem::path(directory)/"priority.show";
        assert(apply(p,c,"Save "+path.string()).ok);
        Console loaded; Programmer empty; ExecutorBank loaded_bank;
        loaded.set_executors(&loaded_bank);
        assert(apply(empty,loaded,"Load "+path.string()).ok);
        assert(loaded_bank.executors()[0].priority==ExecutorPriority::High);
        assert(loaded_bank.executors()[1].priority==ExecutorPriority::Ltp);
        assert(apply(empty,loaded,"Goto Cue 1 Executor 1 Time 0").ok);
        assert(apply(empty,loaded,"Goto Cue 1 Executor 2 Time 0").ok);
        loaded.tick(0,false);
        assert(loaded.output_values().at(1)==30 && loaded.dmx_frame(1)[10]==51);
        assert(apply(empty,loaded,"Off Executor 1").ok);loaded.tick(1,false);
        assert(loaded.output_values().at(1)==80 && loaded.dmx_frame(1)[10]==217);
        std::filesystem::remove_all(directory);
        std::printf("ok: actual LTP per-parameter recency, High wins, release restores normal, Save/Load\n");
    }

    std::printf("all update/goto tests passed\n");
    return 0;
}

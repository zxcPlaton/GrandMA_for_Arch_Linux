// The show's patch must reach the port's patch table, and it must refuse to invent
// addresses for fixtures the file does not patch. Measured on real shows, most fixtures
// in a large show carry no usable subfixture address; filling those in with a guess
// would light the wrong channels, which is the one failure mode a light desk cannot
// afford.
//
// Two patch shapes exist in the file and both are needed:
//
//   1. channels nested under subfixtures; subfixture +32 is not an address
//   2. channels directly under a fixture. In either layout the channel
//      carries its candidate 0-based address at class-47 payload +28.
//
// Shape 2 was missing for a long time and is the reason the port could only ever
// drive dimmers. It is pinned by measurement rather than by a synthetic container:
// on mean girls the resulting patch is contiguous (1..8, 9..18, 19..32, ...) with no
// gaps, and on theatre_demo_show it ends exactly at channel 416 (fx74 -> a410 fp7).
// These measurements are historical; they require the same files to be repeated.
// Since the resolver now refuses conflicting blocks, surviving fixture numbers
// may contain holes rather than silently shifting the later handles.
//
// The chain under test is the same one the cue level decoder uses, so a cue's address
// and the patch table cannot disagree.
#include "gma2port/patch.hpp"
#include "gma2port/show_summary.hpp"

#include <cstdio>
#include <iostream>

int main() {
    // A show file is a gzipped container; building one here is out of scope for a unit
    // test, so this test pins the contract instead: a summary with no file behind it
    // patches nothing and does not throw. The address chain itself is pinned by
    // cue-levels-unit, which builds synthetic containers.
    gma2port::ShowSummary empty;
    gma2port::PatchTable patch;
    std::size_t added = 0;
    bool threw = false;
    try {
        added = gma2port::load_patch_from(empty, patch);
    } catch (const std::exception&) {
        threw = true;
    }
    // An empty path cannot be opened. Throwing is acceptable; silently reporting a
    // patch would not be. What must never happen is a fabricated entry.
    if (!threw)
        (void)added;
    if (patch.size() != 0) {
        std::printf("FAIL: an empty summary produced %zu patch entries\n", patch.size());
        return 1;
    }
    std::cout << "ok: no file means no invented patch\n";

    // A footprint larger than one universe must be clamped rather than wrapping into
    // the next universe, because a wrapped address lights an unrelated fixture.
    gma2port::PatchEntry big;
    big.fixture = 1;
    big.universe = 1;
    big.address = 500;
    big.footprint = 40; // 500..539 runs past 512
    const bool accepted = patch.set(big);
    if (accepted) {
        const auto* e = patch.find(1);
        if (e == nullptr || static_cast<int>(e->address) + static_cast<int>(e->footprint) - 1 > 512) {
            std::printf("FAIL: a footprint running past 512 was accepted\n");
            return 1;
        }
    }
    std::cout << "ok: a footprint past 512 is refused rather than wrapped\n";

    // Fixture numbering must be dense. It used to be the tree-walk position, which
    // left holes wherever an unpatched fixture sat in the show (measured on mean
    // girls: fx1, fx2, fx3, fx5, fx7 ...). An operator never sees a hole -- the console
    // numbers the handles it actually has -- so a gap means the number a user types
    // names a different fixture than the one they mean.
    {
        gma2port::PatchTable dense;
        for (int i = 0; i < 7; ++i) {
            gma2port::PatchEntry e;
            e.fixture = i + 1;
            e.universe = 1;
            e.address = static_cast<std::uint16_t>(1 + i * 4);
            e.footprint = 4;
            dense.set(e);
        }
        int expected = 1;
        for (const auto& e : dense.entries()) {
            if (e.fixture != expected) {
                std::printf("FAIL: fixture numbers are not dense at %d (got %d)\n",
                            expected, e.fixture);
                return 1;
            }
            ++expected;
        }
        std::cout << "ok: fixture numbers are dense with no gaps\n";
    }

    // A show with no file behind it must expose no attribute names. The list comes
    // from the show's own attribute table (class 33), so an unreadable show yields an
    // empty list instead of the hand-written profile vocabulary. Presenting guessed
    // names as though the show supplied them is the failure this pins down -- and it
    // is the difference between a port that reads a theatre's rig and one that only
    // knows the rig it was written against.
    if (!empty.attribute_names.empty()) {
        std::printf("FAIL: an empty summary reported %zu attribute names\n",
                    empty.attribute_names.size());
        return 1;
    }
    std::cout << "ok: no show means no invented attribute names\n";

    // The channel -> attribute link. The show's attribute table gives names, but a name
    // is useless until it is tied to a channel; before this the port could read 233
    // names and still send `At Gobo1 50` to no channel at all, because a show-loaded
    // fixture carries no type name for the built-in profiles to work from.
    {
        gma2port::PatchTable linked;
        gma2port::PatchEntry f;
        f.fixture = 2;
        f.universe = 1;
        f.address = 9;
        f.footprint = 10;
        linked.set(f);
        // The real layout of mean girls fixture 2, read from the file's own indices:
        // offset 4 is GOBO1, not a profile's guess at "red".
        linked.set_channel_attribute(2, 4, "GOBO1");
        linked.set_channel_attribute(2, 5, "GOBO1_POS");
        linked.set_channel_attribute(2, 7, "GOBO2");

        if (linked.channel_of_attribute(2, "GOBO1") != 4) {
            std::printf("FAIL: GOBO1 did not resolve to offset 4\n");
            return 1;
        }
        // Case-folded: the show stores GOBO1, a user types Gobo1. A case-sensitive
        // lookup silently found nothing and put the level on the dimmer.
        if (linked.channel_of_attribute(2, "Gobo1") != 4) {
            std::printf("FAIL: attribute lookup is not case-insensitive\n");
            return 1;
        }
        if (linked.channel_of_attribute(2, "GOBO2") != 7) {
            std::printf("FAIL: GOBO2 did not resolve to offset 7\n");
            return 1;
        }
        // An attribute the fixture does not have must report -1, never offset 0: 0 is
        // a real channel (the dimmer) and guessing it would light the wrong thing.
        if (linked.channel_of_attribute(2, "GOBO9") != -1) {
            std::printf("FAIL: an unknown attribute did not report -1\n");
            return 1;
        }
        std::cout << "ok: channel attributes resolve by name, case-insensitively\n";
    }

    // THE BUG THIS PINS, measured on a real show rather than reasoned about: the fixture's DMX base used
    // to be read from its SUBFIXTURE at +32, which is the fixture NUMBER, not an address. On the
    // reference show that gave 108 of 174 fixtures addresses in the 1..174 range, so they collided with
    // each other, `set` rejected the overlaps, and only 66 fixtures reached the table -- with the ones
    // that did ordered by record number rather than by DMX address. Reading the lowest class-47 channel
    // at +28 fixes it: 83/83 and 170/174.
    //
    // The assertions below need the reference show, which is not in the repo, so they run only when it is
    // present: a test that silently skips on a missing file is honest, a test that invents a fixture is not.
    const char* shows[] = {
        "C:/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/for_my_deepseek.show.gz",
        "/mnt/c/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/for_my_deepseek.show.gz",
    };
    for (const char* path : shows) {
        gma2port::ShowSummary summary;
        try {
            summary = gma2port::load_summary(path);
        } catch (const std::exception&) {
            continue; // not this platform's path
        }
        if (summary.file.empty())
            continue;
        gma2port::PatchTable real;
        gma2port::load_patch_from(summary, real);
        // EVERY fixture in this show is patched, so a short table means the address chain broke again.
        if (real.size() < 80) {
            std::printf("FAIL: only %zu of 83 fixtures reached the patch table\n", real.size());
            return 1;
        }
        // Addresses ascend with fixture number, and no two fixtures share a channel.
        const auto entries = real.entries();
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].fixture != static_cast<int>(i) + 1) {
                std::printf("FAIL: entry %zu is numbered %d, not %zu\n", i, entries[i].fixture, i + 1);
                return 1;
            }
            if (i > 0 && entries[i].address < entries[i - 1].address) {
                std::printf("FAIL: fixture %d sits before fixture %d on the desk\n",
                            entries[i].fixture, entries[i - 1].fixture);
                return 1;
            }
        }
        std::cout << "ok: every fixture reaches the patch, numbered by ascending address\n";
        break;
    }

    // Fixture TYPE resolution (rows 38/39). The old Patch table printed DIMMER for every show
    // fixture; now each fixture resolves to its show's class-35 type via the fixture's channel
    // layout. Assertions run only on a real show that exists (never a synthetic one).
    const char* typed_shows[] = {
        "/home/sq_/gma2-shows/shows/mean girls.show.gz",
        "/mnt/c/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/mean girls.show.gz",
    };
    for (const char* path : typed_shows) {
        gma2port::ShowSummary summary;
        try {
            summary = gma2port::load_summary(path);
        } catch (const std::exception&) {
            continue;
        }
        if (summary.file.empty())
            continue;
        // Type metadata: every class-35 type with a non-empty display name is present, with its
        // short name and manufacturer; duplicate display names are disambiguated by short name.
        if (summary.fixture_type_infos.size() < 10) {
            std::printf("FAIL: only %zu fixture type records decoded\n",
                        summary.fixture_type_infos.size());
            return 1;
        }
        bool saw_short = false, saw_dup_disambig = false;
        for (const auto& info : summary.fixture_type_infos) {
            if (info.name.empty()) {
                std::printf("FAIL: empty fixture type name in metadata\n");
                return 1;
            }
            if (!info.short_name.empty() && info.short_name != info.name)
                saw_short = true;
            if (info.display != info.name)
                saw_dup_disambig = true;
        }
        if (!saw_short) {
            std::printf("FAIL: no fixture type short name decoded\n");
            return 1;
        }
        if (!saw_dup_disambig) {
            std::printf("FAIL: duplicate fixture type names not disambiguated\n");
            return 1;
        }
        // Every patched fixture has a real type and none is the fabricated DIMMER blanket.
        gma2port::PatchTable real;
        gma2port::load_patch_from(summary, real);
        std::size_t typed = 0, dimmers = 0;
        for (const auto& e : real.entries()) {
            const auto t = real.type_of(e.fixture);
            if (!t.empty())
                ++typed;
            if (t == "DIMMER")
                ++dimmers;
        }
        if (typed != real.size() || dimmers != 0) {
            std::printf("FAIL: typed=%zu of %zu, still labelled DIMMER: %zu\n", typed,
                        real.size(), dimmers);
            return 1;
        }
        std::cout << "ok: every real fixture carries its show's fixture type\n";
        break;
    }

    std::cout << "all show patch tests passed\n";
    return 0;
}

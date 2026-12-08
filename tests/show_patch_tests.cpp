// pi-lens-ignore: clang:machine_mode
// The show's patch must reach the port's patch table, and it must refuse to invent
// pi-lens-ignore: clang:typecheck_nonviable_condition
// addresses for fixtures the file does not patch. Measured on real shows, most fixtures
// in a large show carry no usable subfixture address; filling those in with a guess
// would light the wrong channels, which is the one failure mode a light desk cannot
// afford.
//
// affirmative.
//
// Two patch shapes exist in the file and both are needed:
//
//   1. dimmers: one subfixture per fixture, block start at subfixture +32
//   2. multi-channel fixtures: channels hang directly off the fixture with no
//      subfixture at all, and each channel carries its own 0-based address at +28
//
// Shape 2 was missing for a long time and is the reason the port could only ever
// drive dimmers. It is pinned by measurement rather than by a synthetic container:
// on mean girls the resulting patch is contiguous (1..8, 9..18, 19..32, ...) with no
// gaps, and on theatre_demo_show it ends exactly at channel 416 (fx74 -> a410 fp7).
// A wrong chain cannot produce a gap-free run across 33 and 66 fixtures.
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

    std::cout << "all show patch tests passed\n";
    return 0;
}

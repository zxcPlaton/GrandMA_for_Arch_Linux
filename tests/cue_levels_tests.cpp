// The cue level decoder's address chain was wrong three times before it was measured.
// These tests pin the chain itself, so a future change that "simplifies" it fails here
// instead of silently lighting the wrong channels on a stage.
//
// Each class-47 record owns its address at +28, even beneath a subfixture.
#include "gma2/cue_levels.hpp"
#include "gma2/container.hpp"
#include "gma2/tree.hpp"

#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

// Minimal container the decoder reads from: bytes only, no file involved.
struct Fixture {
    gma2::Container container;
    std::vector<gma2::TreeNode> roots;
};

void put_u32(gma2::Container& c, std::size_t pos, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        c.bytes[pos + static_cast<std::size_t>(i)] = static_cast<std::byte>((v >> (8 * i)) & 0xffu);
}

void put_f32(gma2::Container& c, std::size_t pos, float v) {
    std::uint32_t raw = 0;
    std::memcpy(&raw, &v, sizeof raw);
    put_u32(c, pos, raw);
}

gma2::TreeNode make_node(std::uint32_t class_id, std::size_t payload, std::size_t length) {
    gma2::TreeNode n;
    n.record.class_id = class_id;
    n.record.payload_offset = payload;
    n.record.end_offset = payload + length;
    return n;
}

// One fixture with a patched subfixture at `base` and `channels` channel children.
// Returns the node; channel DFS positions continue the global id space.
constexpr std::size_t kLevelFlags = 0x00002001u;

} // namespace

// The child +28 address, not the subfixture +32 field, decides the wire address.
void test_first_channel_lands_on_the_block_start() {
    Fixture f;
    f.container.bytes.assign(4096, std::byte{0});

    auto fixture = make_node(45, 0, 16);
    auto sub = make_node(46, 16, 288);
    put_u32(f.container, 16 + 32, 177); // fixture number, NOT a DMX base
    put_u32(f.container, 304 + 28, 99);
    put_u32(f.container, 372 + 28, 100);
    auto ch1 = make_node(47, 304, 68);
    auto ch2 = make_node(47, 372, 68);
    sub.children.push_back(ch1);
    sub.children.push_back(ch2);
    fixture.children.push_back(sub);

    // One cue with two level records naming ids 0 and 1.
    auto cue = make_node(95, 1000, 64 + 40);
    put_u32(f.container, 1000 + 64, kLevelFlags);
    put_u32(f.container, 1000 + 64 + 12, 0);
    put_f32(f.container, 1000 + 64 + 16, 65.0f);
    put_u32(f.container, 1000 + 64 + 20, kLevelFlags);
    put_u32(f.container, 1000 + 64 + 20 + 12, 1);
    put_f32(f.container, 1000 + 64 + 20 + 16, 70.0f);

    auto sequence = make_node(93, 900, 4);
    sequence.children.push_back(cue);
    f.roots.push_back(fixture);
    f.roots.push_back(sequence);

    const auto d = gma2::decode_cue_levels(f.container, f.roots);
    assert(d.sequences.size() == 1);
    const auto& cues = d.sequences.at(1);
    assert(cues.size() == 1);
    const auto& levels = cues[0].levels;
    assert(levels.size() == 2);
    assert(levels[0].address == 100);
    assert(levels[1].address == 101);
    assert(levels[0].value == 65.0f);
    assert(d.patched_channels == 2);
    std::cout << "ok: first channel lands on the block start\n";
}

// A fixture with no subfixture has no patch anywhere in the file. Its channels must come
// back unpatched and be skipped, never laid over a neighbouring block.
// A fixture whose channels are unpatched must come back unpatched and be skipped, never
// laid over a neighbouring block.
//
// This test used to assert that a fixture with no subfixture is unpatched *because* it
// has no subfixture. Measurement disproved that: every multi-channel fixture stores its
// own address per channel at +28 and has no subfixture at all. The real "patched
// nowhere" marker is all ones in that field, which is what this test now sets.
void test_an_unpatched_fixture_writes_nothing() {
    Fixture f;
    f.container.bytes.assign(4096, std::byte{0});

    auto fixture = make_node(45, 0, 16);
    auto channel = make_node(47, 16, 68); // bare channel, no subfixture
    put_u32(f.container, 16 + 28, 0xffffffffu); // "patched nowhere"
    fixture.children.push_back(channel);

    auto cue = make_node(95, 1000, 64 + 20);
    put_u32(f.container, 1000 + 64, kLevelFlags);
    put_u32(f.container, 1000 + 64 + 12, 0);
    put_f32(f.container, 1000 + 64 + 16, 100.0f);

    auto sequence = make_node(93, 900, 4);
    sequence.children.push_back(cue);
    f.roots.push_back(fixture);
    f.roots.push_back(sequence);

    const auto d = gma2::decode_cue_levels(f.container, f.roots);
    assert(d.unpatched_channels == 1);
    assert(d.patched_channels == 0);
    const auto& levels = d.sequences.at(1)[0].levels;
    assert(levels.empty());
    assert(d.sequences.at(1)[0].trusted);
    std::cout << "ok: an unpatched fixture writes nothing\n";
}

// An all-ones channel address is the explicit unpatched marker.
void test_an_unset_subfixture_address_is_not_an_address() {
    Fixture f;
    f.container.bytes.assign(4096, std::byte{0});

    auto fixture = make_node(45, 0, 16);
    auto sub = make_node(46, 16, 288);
    put_u32(f.container, 16 + 32, 177);
    put_u32(f.container, 304 + 28, 0xffffffffu);
    sub.children.push_back(make_node(47, 304, 68));
    fixture.children.push_back(sub);

    f.roots.push_back(fixture);
    const auto d = gma2::decode_cue_levels(f.container, f.roots);
    assert(d.unpatched_channels == 1);
    assert(d.patched_channels == 0);
    std::cout << "ok: an unset subfixture address is not an address\n";
}

// Two records inside ONE cue claiming one address must untrust that cue, and only that
// cue. Counting collisions across the whole show was wrong: different cues legally touch
// the same channel.
void test_a_collision_inside_one_cue_untrusts_only_that_cue() {
    Fixture f;
    f.container.bytes.assign(4096, std::byte{0});

    auto fixture = make_node(45, 0, 16);
    auto sub = make_node(46, 16, 288);
    put_u32(f.container, 304 + 28, 9);
    put_u32(f.container, 372 + 28, 10);
    sub.children.push_back(make_node(47, 304, 68)); // id 0 -> address 10
    sub.children.push_back(make_node(47, 372, 68)); // id 1 -> address 11
    fixture.children.push_back(sub);

    // Cue 1: two records for id 0 and id 1 -- no collision, trusted.
    auto good = make_node(95, 1000, 64 + 40);
    put_u32(f.container, 1000 + 64, kLevelFlags);
    put_u32(f.container, 1000 + 64 + 12, 0);
    put_f32(f.container, 1000 + 64 + 16, 50.0f);
    put_u32(f.container, 1000 + 64 + 20, kLevelFlags);
    put_u32(f.container, 1000 + 64 + 20 + 12, 1);

    // Cue 2: id 0 twice -- the same address claimed twice, untrusted.
    auto bad = make_node(95, 2000, 64 + 40);
    put_u32(f.container, 2000 + 64, kLevelFlags);
    put_u32(f.container, 2000 + 64 + 12, 0);
    put_u32(f.container, 2000 + 64 + 20, kLevelFlags);
    put_u32(f.container, 2000 + 64 + 20 + 12, 0);

    auto sequence = make_node(93, 900, 4);
    sequence.children.push_back(good);
    sequence.children.push_back(bad);
    f.roots.push_back(fixture);
    f.roots.push_back(sequence);

    const auto d = gma2::decode_cue_levels(f.container, f.roots);
    const auto& cues = d.sequences.at(1);
    assert(cues.size() == 2);
    assert(cues[0].trusted);
    assert(cues[1].trusted == false);
    assert(d.untrusted_cues == 1);
    assert(d.address_map_reliable == false);
    // The trusted cue keeps its two distinct addresses, so the collision did not
    // corrupt its neighbour.
    assert(cues[0].levels.size() == 2);
    std::cout << "ok: a collision inside one cue untrusts only that cue\n";
}

// A record whose id falls outside the channel table names nothing this show has.
// Clamping it would write a value onto an unrelated address.
void test_an_id_past_the_channel_table_is_ignored() {
    Fixture f;
    f.container.bytes.assign(4096, std::byte{0});

    auto fixture = make_node(45, 0, 16);
    auto sub = make_node(46, 16, 288);
    put_u32(f.container, 304 + 28, 4);
    sub.children.push_back(make_node(47, 304, 68));
    fixture.children.push_back(sub);

    auto cue = make_node(95, 1000, 64 + 20);
    put_u32(f.container, 1000 + 64, kLevelFlags);
    put_u32(f.container, 1000 + 64 + 12, 999); // one channel exists, id 999 does not
    put_f32(f.container, 1000 + 64 + 16, 100.0f);

    auto sequence = make_node(93, 900, 4);
    sequence.children.push_back(cue);
    f.roots.push_back(fixture);
    f.roots.push_back(sequence);

    const auto d = gma2::decode_cue_levels(f.container, f.roots);
    assert(d.sequences.at(1)[0].levels.empty());
    std::cout << "ok: an id past the channel table is ignored\n";
}

// A level write must change the value and NOTHING else. A level record is a fixed 20 bytes, so
// this is the one write in the whole format that cannot move an endpoint -- and the check that
// proves it is that no byte outside the value field changed.
void test_a_level_write_changes_only_the_value() {
    auto f = Fixture{};
    f.container.bytes.assign(400, std::byte{0});
    // Two level records in a cue whose payload starts at 0.
    put_u32(f.container, 64, 0x00002001u);
    put_u32(f.container, 64 + 12, 7);
    put_f32(f.container, 64 + 16, 10.0f);
    put_u32(f.container, 84, 0x00002001u);
    put_u32(f.container, 84 + 12, 9);
    put_f32(f.container, 84 + 16, 20.0f);

    const auto before = f.container.bytes;

    const auto written = gma2::write_cue_level(f.container, 0, 220, 7, 55.5f);
    assert(written == 1);

    // Every changed byte is inside the first record's value field. The count is NOT asserted as
    // four: 10.0f and 55.5f share their low bytes, so only two bytes actually differ. Asserting
    // four made this test blame working code -- the fixture assumed a different value pair than
    // the one written.
    std::size_t changed = 0;
    for (std::size_t i = 0; i < before.size(); ++i)
        if (before[i] != f.container.bytes[i]) {
            ++changed;
            assert(i >= 64 + 16 && i < 64 + 20);
        }
    assert(changed >= 1);
    assert(changed <= 4);

    // The other record is untouched.
    assert(std::memcmp(&before[84], &f.container.bytes[84], 20) == 0);
    std::cout << "ok: a level write touches only the value bytes\n";
}

// The scan must stop at the cue's own end. Bounding it by the container instead made a real
// write land in a neighbouring cue and report success.
void test_a_level_write_stays_inside_its_own_cue() {
    auto f = Fixture{};
    f.container.bytes.assign(400, std::byte{0});
    // Record for id 7 sits AFTER the cue's declared end of 84 bytes.
    put_u32(f.container, 100, 0x00002001u);
    put_u32(f.container, 100 + 12, 7);
    put_f32(f.container, 100 + 16, 10.0f);

    const auto before = f.container.bytes;
    const auto written = gma2::write_cue_level(f.container, 0, 84, 7, 99.0f);
    assert(written == 0);
    assert(std::memcmp(before.data(), f.container.bytes.data(), before.size()) == 0);
    std::cout << "ok: a level write never reaches past its own cue\n";
}

// A range that names no record must not invent one: the count is the honest answer.
void test_a_level_write_reports_when_the_id_is_absent() {
    auto f = Fixture{};
    f.container.bytes.assign(200, std::byte{0});
    put_u32(f.container, 64, 0x00002001u);
    put_u32(f.container, 64 + 12, 7);
    put_f32(f.container, 64 + 16, 10.0f);

    const auto written = gma2::write_cue_level(f.container, 0, 200, 8, 99.0f);
    assert(written == 0);
    std::cout << "ok: a missing id writes nothing\n";
}

void test_reverse_dfs_and_refusal() {
    Fixture f;
    f.container.bytes.assign(4096, std::byte{0});
    auto fixture = make_node(45, 0, 16);
    fixture.children.push_back(make_node(47, 100, 68));
    fixture.children.push_back(make_node(47, 200, 68));
    // DFS runs high address first; no artificial sequential reinterpretation.
    put_u32(f.container, 128, 366);
    put_u32(f.container, 228, 365);
    auto cue = make_node(95, 1000, 84);
    put_u32(f.container, 1064, kLevelFlags);
    put_u32(f.container, 1076, 0);
    put_f32(f.container, 1080, 65.0f);
    auto sequence = make_node(93, 900, 4);
    sequence.children.push_back(cue);
    f.roots = {fixture, sequence};
    const auto map = gma2::resolve_native_patch(f.container, f.roots);
    assert(map[0].base == 366 && map[0].addresses[0] == 367);
    const auto d = gma2::decode_cue_levels(f.container, f.roots);
    assert(d.sequences.at(1)[0].levels[0].address == 367);
    // Duplicate, gap, mixed unpatched, out-of-range: fixture cannot be represented.
    for (const auto raw : {366u, 364u, 0xffffffffu, 512u}) {
        put_u32(f.container, 228, raw);
        const auto bad = gma2::decode_cue_levels(f.container, f.roots);
        assert(!bad.sequences.at(1)[0].trusted && bad.patched_channels == 0);
    }
    put_u32(f.container, 228, 365);
    // A conflicting fixture poisons both owners, even if a given cue names just one.
    auto other = make_node(45, 300, 16);
    other.children.push_back(make_node(47, 400, 68));
    put_u32(f.container, 428, 366);
    f.roots.push_back(other);
    const auto bad = gma2::decode_cue_levels(f.container, f.roots);
    assert(!bad.address_map_reliable && bad.patched_channels == 0);
    std::cout << "ok: exact DFS addresses, refusal of ambiguous blocks and overlapping fixtures\n";
}

int main() {
    test_reverse_dfs_and_refusal();
    test_first_channel_lands_on_the_block_start();
    test_an_unpatched_fixture_writes_nothing();
    test_an_unset_subfixture_address_is_not_an_address();
    test_a_collision_inside_one_cue_untrusts_only_that_cue();
    test_an_id_past_the_channel_table_is_ignored();
    test_a_level_write_changes_only_the_value();
    test_a_level_write_stays_inside_its_own_cue();
    test_a_level_write_reports_when_the_id_is_absent();
    std::cout << "all cue level decoder tests passed\n";
    return 0;
}

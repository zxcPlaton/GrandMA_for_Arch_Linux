// Presets, decoded from the show's own objects.
//
// The bug this guards against is specific: the pool was filled with class-45 names, and class 45 is
// the FIXTURE class, so the Preset pool listed light fixtures. These tests pin the two things that
// make the replacement trustworthy -- the "<type>.<slot>" numbering, and the refusal to invent a type
// name the show did not provide.
#include "gma2port/presets.hpp"
#include "gma2port/programmer.hpp"

#include <cassert>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace {

using gma2port::PresetPoolInput;
using gma2port::PresetType;

// Builds a DB_PRESET_TYPE-shaped body: u32 len, name, u32 pretty-len, pretty.
std::vector<std::byte> type_body(const std::string& name, const std::string& pretty) {
    std::vector<std::byte> body;
    const auto push_u32 = [&](std::uint32_t v) {
        for (int i = 0; i < 4; ++i)
            body.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xffu));
    };
    for (int i = 0; i < 24; ++i)
        body.push_back(std::byte{0}); // padding up to +24, where the length lives
    push_u32(static_cast<std::uint32_t>(name.size()));
    for (const char c : name)
        body.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
    push_u32(static_cast<std::uint32_t>(pretty.size()));
    for (const char c : pretty)
        body.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
    return body;
}

void test_type_name_is_read_from_the_record() {
    const auto body = type_body("COLOR", "Color");
    const auto types = gma2port::read_preset_types(body.data(), body.size(), 0, body.size());
    assert(types.size() == 1);
    assert(types[0].name == "COLOR");
    assert(types[0].pretty == "Color");
    std::cout << "ok: a preset type's name comes from the show's own record\n";
}

void test_missing_pretty_name_falls_back_to_the_short_one() {
    const auto body = type_body("GOBO", "");
    const auto types = gma2port::read_preset_types(body.data(), body.size(), 0, body.size());
    assert(types.size() == 1);
    assert(types[0].name == "GOBO");
    // Falling back is the honest choice: a show that stores no pretty name still names the type.
    assert(types[0].pretty == "GOBO");
    std::cout << "ok: a type with no pretty name still names itself\n";
}

void test_a_nameless_record_yields_nothing_rather_than_noise() {
    // All zeros: no length, no text. The function must return an empty list, because a fabricated
    // type name would label a pool the user cannot reconcile with their desk.
    const std::vector<std::byte> zeros(64, std::byte{0});
    const auto types = gma2port::read_preset_types(zeros.data(), zeros.size(), 0, zeros.size());
    assert(types.empty());
    std::cout << "ok: a record with no readable name produces no type\n";
}

void test_binary_noise_is_rejected() {
    auto body = type_body("COLO", "Color");
    // Corrupt one name byte into a control character: a stored name is inert text, so this cannot be
    // a name and must not reach the UI as one.
    body[28] = std::byte{0x01};
    const auto types = gma2port::read_preset_types(body.data(), body.size(), 0, body.size());
    assert(types.empty());
    std::cout << "ok: control bytes are not mistaken for a name\n";
}

// Builds a class-65-shaped body: 0x30 header bytes, u32 label len + label, then `tail` bytes.
std::vector<std::byte> preset_body(const std::string& label, const std::vector<std::byte>& tail) {
    std::vector<std::byte> body(0x30, std::byte{0});
    const auto push_u32 = [&](std::vector<std::byte>& b, std::uint32_t v) {
        for (int i = 0; i < 4; ++i)
            b.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xffu));
    };
    push_u32(body, static_cast<std::uint32_t>(label.size()));
    for (const char c : label)
        body.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
    body.insert(body.end(), tail.begin(), tail.end());
    return body;
}

std::vector<std::byte> u32_bytes(std::initializer_list<std::uint32_t> words) {
    std::vector<std::byte> out;
    for (const std::uint32_t w : words)
        for (int i = 0; i < 4; ++i)
            out.push_back(static_cast<std::byte>((w >> (8 * i)) & 0xffu));
    return out;
}

void test_simple_dimmer_value_is_read_from_the_tail() {
    // Golden bytes from for_my_deepseek / mean girls `25%`: 52-byte tail, f32 25.0 at +0x10,
    // sentinel 0x3fe3fffe at +0x1c.
    const auto tail = u32_bytes({0x01000042u, 0x00000002u, 0x00000001u, 0x00000001u,
                                 0x41c80000u, 0x00000000u, 0x00000000u, 0x3fe3fffeu,
                                 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
                                 0x00000000u});
    const auto body = preset_body("25%", tail);
    const auto values = gma2port::read_preset_values(body.data(), body.size(), 0, body.size());
    assert(values.size() == 1);
    assert(values[0].target_channel == 0);
    assert(values[0].percent > 24.99 && values[0].percent < 25.01);

    // 75% differs only in the value float.
    auto tail75 = tail;
    const std::uint32_t w75 = 0x42960000u;
    for (int i = 0; i < 4; ++i)
        tail75[0x10 + i] = static_cast<std::byte>((w75 >> (8 * i)) & 0xffu);
    const auto body75 = preset_body("75%", tail75);
    const auto v75 = gma2port::read_preset_values(body75.data(), body75.size(), 0, body75.size());
    assert(v75.size() == 1 && v75[0].percent > 74.99 && v75[0].percent < 75.01);
    std::cout << "ok: simple dimmer preset stores its percent as f32 in the tail\n";
}

void test_targeted_simple_preset_reads_channel_and_value() {
    // theatre_demo_show `G1 OPEN`: target channel id 29 at +0x1c, f32 2.0625 at +0x20.
    const auto tail = u32_bytes({0x01000001u, 0x00000008u, 0x00000001u, 0x00000000u,
                                 0x00000001u, 0x00000000u, 0x00000000u, 0x0000001du,
                                 0x40040000u, 0x00000000u, 0x00000000u, 0x00000000u,
                                 0x00000000u});
    const auto body = preset_body("G1 OPEN", tail);
    const auto values = gma2port::read_preset_values(body.data(), body.size(), 0, body.size());
    assert(values.size() == 1);
    assert(values[0].target_channel == 29);
    assert(values[0].percent > 2.05 && values[0].percent < 2.07);
    std::cout << "ok: a targeted simple preset names its channel and value\n";
}

void test_multi_entry_records_decode_and_sentinel_never_becomes_a_value() {
    // Golden shape from for_my_deepseek `red`: header 0x10, then records at +0x1c with
    // [id][0x5fe5fffe][f32][0]. Two records carrying 100.0 and 5.0.
    std::vector<std::byte> tail = u32_bytes({
        0x01000041u, 0x00000010u, 0x00000001u, 0x00000000u,
        0x00000017u, 0x42c80000u, 0x00000000u,   // header prelude (unused by the grid)
        0x0000001eu, 0x5fe5fffeu, 0x42c80000u, 0x00000000u, // id 30, 100.0
        0x0000001fu, 0x5fe5fffeu, 0x40a00000u, 0x00000000u, // id 31, 5.0
    });
    const auto body = preset_body("red", tail);
    const auto values = gma2port::read_preset_values(body.data(), body.size(), 0, body.size());
    assert(values.size() == 2);
    assert(values[0].target_channel == 30 && values[0].percent == 100.0);
    assert(values[1].target_channel == 31 && values[1].percent == 5.0);
    // No value equals the sentinel reinterpreted (~1.78 or NaN) and no record leaked it.
    for (const auto& v : values)
        assert(v.percent == 0.0 || (v.percent >= 5.0 && v.percent <= 100.0));

    // A truncated/garbage body yields nothing rather than a guessed level.
    std::vector<std::byte> bad = u32_bytes({0x01000041u, 0u, 0u, 0u, 0u, 0u, 0u, 0u});
    const auto bad_body = preset_body("x", bad);
    assert(gma2port::read_preset_values(bad_body.data(), bad_body.size(), 0, bad_body.size()).empty());
    std::cout << "ok: multi-entry preset levels decode; tag 0xfffe is never a level\n";
}

void test_numbering_is_type_dot_slot() {
    PresetPoolInput in;
    in.slots_by_type = {{"", "", "", ""}, {"", "wash move", "spot move"}, {"", "", "", "", "red"}};
    std::vector<PresetType> types(3);
    types[0].number = 1;
    types[0].pretty = "All";
    types[1].number = 2;
    types[1].pretty = "Dimmer";
    types[2].number = 3;
    types[2].pretty = "Position";

    const auto e = gma2port::build_preset_entries(in, types);
    assert(e.size() == 4U + 3U + 5U);
    // The desk addresses a preset as "<type>.<slot>"; the first entry of the second group must be
    // "2.1" even though its name is empty.
    assert(e[4].number == "2.1");
    assert(e[4].name.empty());
    assert(e[4].type == 2);
    assert(e[4].slot == 1);
    assert(e[5].number == "2.2");
    assert(e[5].name == "wash move");
    assert(e[11].number == "3.5");
    assert(e[11].name == "red");
    assert(e[11].type_name == "Position" || e[11].type_name == "Position");
    std::cout << "ok: presets are numbered <type>.<slot>, unnamed slots included\n";
}

void test_an_unnamed_preset_keeps_its_slot() {
    // Dropping an unnamed preset would renumber every preset after it and point the user at the wrong
    // object -- which is exactly the class of defect this port keeps fixing.
    PresetPoolInput in;
    in.slots_by_type = {{"", "second"}};
    const auto e = gma2port::build_preset_entries(in, {});
    assert(e.size() == 2);
    assert(e[0].number == "1.1");
    assert(e[0].name.empty());
    assert(e[1].number == "1.2");
    assert(e[1].name == "second");
    std::cout << "ok: an unnamed preset still occupies its slot\n";
}

void test_body_label_names_an_otherwise_unnamed_preset() {
    // Measured in mean girls: a DIMMER preset with no name in the record header carries "25%" at
    // body+0x30, and a COLOR preset named "red" carries "red" there. The label is therefore real file
    // content, and using it where the NAME is empty fills blank pool cells with the desk's own words
    // instead of "(unnamed)".
    PresetPoolInput in;
    in.slots_by_type = {{"", "red"}};
    in.labels_by_type = {{"25%", "red"}};
    const auto e = gma2port::build_preset_entries(in, {});
    assert(e.size() == 2);
    // The label is used only where the name is empty.
    assert(e[0].name == "25%");
    // A preset that HAS a name keeps it; the label never overwrites real data.
    assert(e[1].name == "red");

    // A caller with names only (no label list at all) keeps working and stays unnamed.
    PresetPoolInput bare;
    bare.slots_by_type = {{""}};
    const auto b = gma2port::build_preset_entries(bare, {});
    assert(b.size() == 1);
    assert(b[0].name.empty());

    // A short label list must not read past its end.
    PresetPoolInput shortl;
    shortl.slots_by_type = {{"", ""}};
    shortl.labels_by_type = {{"only-first"}};
    const auto s = gma2port::build_preset_entries(shortl, {});
    assert(s.size() == 2);
    assert(s[0].name == "only-first");
    assert(s[1].name.empty());

    std::cout << "ok: a body label names an unnamed preset, and never overwrites a real one\n";
}

void test_no_types_means_numbers_without_labels() {
    PresetPoolInput in;
    in.slots_by_type = {{"a"}};
    const auto e = gma2port::build_preset_entries(in, {});
    assert(e.size() == 1);
    assert(e[0].number == "1.1");
    // No type records: the label stays empty rather than borrowing grandMA's vocabulary, which the
    // show did not provide.
    assert(e[0].type_name.empty());
    std::cout << "ok: without type records the pool shows numbers and no invented labels\n";
}

void test_empty_input_is_empty_output() {
    const auto e = gma2port::build_preset_entries({}, {});
    assert(e.empty());
    std::cout << "ok: a show with no preset collection yields no presets\n";
}

// The typed address is the one goal.txt:530 asks for ("Store Preset 1.2"). These live here rather than
// in the programmer's tests because the risk is the ADDRESS, not the levels: a formula that packs
// <type>.<slot> into one integer must never let 5.1 collide with 5.10, with 51, or with a flat preset.
void test_typed_address_round_trips() {
    const int pairs[][2] = {{1, 1}, {1, 2}, {5, 1}, {5, 10}, {5, 9}, {10, 1}, {1, 0}, {0, 1}};
    for (const auto& p : pairs) {
        const int key = gma2port::Programmer::preset_key(p[0], p[1]);
        int type = -1;
        int slot = -1;
        assert(gma2port::Programmer::preset_address_of(key, type, slot));
        assert(type == p[0]);
        assert(slot == p[1]);
    }
    std::cout << "ok: <type>.<slot> survives the round trip through the preset key\n";
}

void test_addresses_that_must_not_collide() {
    // 5.1 and 5.10 are different presets on a desk, and digit concatenation would make them 51.
    assert(gma2port::Programmer::preset_key(5, 1) != gma2port::Programmer::preset_key(5, 10));
    assert(gma2port::Programmer::preset_key(5, 1) != gma2port::Programmer::preset_key(51, 0));
    assert(gma2port::Programmer::preset_key(5, 1) != gma2port::Programmer::preset_key(1, 5));
    assert(gma2port::Programmer::preset_key(1, 2) != gma2port::Programmer::preset_key(12, 0));
    std::cout << "ok: distinct addresses get distinct keys\n";
}

void test_out_of_range_typed_addresses_are_refused() {
    // Audit R3 P0-A: the slot field was 1000 wide and nothing checked it, so typed 5.1001 packed to
    // the same key as typed 6.1 and the store silently overwrote the other preset. Out-of-range
    // pairs are now refused by preset_key_valid() and preset_key() returns a NON-typed sentinel.
    using P = gma2port::Programmer;
    assert(P::preset_key_valid(5, 999));
    assert(P::preset_key_valid(0, 0));
    assert(P::preset_key_valid(P::kMaxType, P::kSlotStride - 1));
    assert(!P::preset_key_valid(5, 1000)); // wraps into type 6
    assert(!P::preset_key_valid(5, 1001));
    assert(!P::preset_key_valid(-1, 1));
    assert(!P::preset_key_valid(1, -1));
    assert(!P::preset_key_valid(P::kMaxType + 1, 1));
    // Valid neighbours are still distinct; the colliding pair no longer produces type 6's key.
    assert(P::preset_key(5, 999) != P::preset_key(6, 0));
    assert(P::preset_key(5, 1001) != P::preset_key(6, 1));
    assert(P::preset_key(5, 1001) < P::kTypedPresetBase);
    int type = -1, slot = -1;
    assert(!P::preset_address_of(P::preset_key(5, 1001), type, slot));
    // Slot 0 is a valid typed slot (a show can name type 1 slot 0) and stays inside the range.
    assert(P::preset_key(1, 0) == P::kTypedPresetBase + P::kSlotStride);
    std::cout << "ok: out-of-range typed preset addresses are refused, never wrapped onto another type\n";
}

void test_flat_numbers_cannot_alias_a_typed_address() {
    // Audit R3 P0-A: flat 105001 was the map key of typed 5.1. Flat numbers are now bounded below
    // the typed base, and the boundary pair is explicitly refused rather than aliased.
    using P = gma2port::Programmer;
    assert(P::flat_preset_number_valid(0));
    assert(P::flat_preset_number_valid(P::kTypedPresetBase - 1));
    assert(!P::flat_preset_number_valid(P::kTypedPresetBase));
    assert(!P::flat_preset_number_valid(P::preset_key(5, 1)));
    assert(!P::flat_preset_number_valid(-1));
    assert(P::preset_key(5, 1) >= P::kTypedPresetBase);
    assert(P::preset_address_text(P::preset_key(5, 1)) == "5.1");
    assert(P::preset_address_text(7) == "7");
    std::cout << "ok: flat preset numbers cannot alias a typed address\n";
}

void test_flat_presets_are_not_typed_addresses() {
    // The port has stored flat presets since before typed addresses existed. Their keys must keep
    // looking flat, because Save/Load and List rely on that distinction.
    int type = -1;
    int slot = -1;
    assert(!gma2port::Programmer::preset_address_of(1, type, slot));
    assert(!gma2port::Programmer::preset_address_of(99999, type, slot));
    // A flat preset and a typed one must not share a key, or storing one would destroy the other.
    for (int flat = 0; flat < 100; ++flat)
        for (int t = 0; t < 11; ++t)
            for (int s = 0; s < 11; ++s)
                assert(flat != gma2port::Programmer::preset_key(t, s));
    std::cout << "ok: a flat preset is never mistaken for a typed address\n";
}

} // namespace

int main() {
    test_type_name_is_read_from_the_record();
    test_missing_pretty_name_falls_back_to_the_short_one();
    test_a_nameless_record_yields_nothing_rather_than_noise();
    test_binary_noise_is_rejected();
    test_simple_dimmer_value_is_read_from_the_tail();
    test_targeted_simple_preset_reads_channel_and_value();
    test_multi_entry_records_decode_and_sentinel_never_becomes_a_value();
    test_numbering_is_type_dot_slot();
    test_an_unnamed_preset_keeps_its_slot();
    test_no_types_means_numbers_without_labels();
    test_empty_input_is_empty_output();
    test_typed_address_round_trips();
    test_addresses_that_must_not_collide();
    test_flat_presets_are_not_typed_addresses();
    test_out_of_range_typed_addresses_are_refused();
    test_flat_numbers_cannot_alias_a_typed_address();
    test_body_label_names_an_otherwise_unnamed_preset();
    std::cout << "all presets tests passed\n";
    return 0;
}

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
    test_numbering_is_type_dot_slot();
    test_an_unnamed_preset_keeps_its_slot();
    test_no_types_means_numbers_without_labels();
    test_empty_input_is_empty_output();
    test_typed_address_round_trips();
    test_addresses_that_must_not_collide();
    test_flat_presets_are_not_typed_addresses();
    test_body_label_names_an_otherwise_unnamed_preset();
    std::cout << "all presets tests passed\n";
    return 0;
}

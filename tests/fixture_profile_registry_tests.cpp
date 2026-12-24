#include "gma2port/fixture_profile.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/command.hpp"
#include "gma2port/programmer.hpp"
#include <cassert>
#include <cstdio>

using namespace gma2port;
int main() {
    FixtureProfile p;
    p.name = "XML:SYNTHETIC|TEST|MODE-11";
    p.manufacturer = "Synthetic";
    p.display_name = "Test";
    p.mode = "Mode 11";
    p.source = "synthetic.xml";
    p.imported = true;
    p.slots = {{"dim",2,true,9}, {"colorrgb1",0}, {"colorrgb2",3}, {"colorrgb5",5},
               {"screen4height",6}, {"pan",4,true,8}};
    auto expect_full_zero = [&] {
        for (const auto* text : {"Fixture 1 At Full", "At Full", "Fixture 1 At Zero", "At Zero"}) {
            const auto cmd = parse_command(text, {"FULL", "ZERO"});
            assert(cmd.kind == CommandKind::SetAt && cmd.error.empty() && cmd.attribute.empty());
            assert(cmd.at.percent == (std::string(text).ends_with("Full") ? 100.0 : 0.0));
        }
        const auto relative = parse_command("Fixture 1 At +10", {"+10", "50%"});
        assert(relative.kind == CommandKind::SetAt && relative.error.empty() &&
               relative.attribute.empty() && relative.at.mode == AtMode::RelativeAdd && relative.at.percent == 10);
        const auto percent = parse_command("Fixture 1 At 50%", {"50%"});
        assert(percent.kind == CommandKind::SetAt && percent.error.empty() &&
               percent.attribute.empty() && percent.at.percent == 50);
    };
    expect_full_zero();
    for (const auto* name : {"full", "zero", "50%", "+10", "NaN", "thru", "please"}) {
        auto wrong = p;
        wrong.name = "XML:KEYWORD|PROBE|1";
        wrong.slots = {{name,0}};
        assert(!register_fixture_profiles({wrong}).ok);
        expect_full_zero();
    }
    const auto count = all_profiles().size();
    assert(p.footprint() == 10);
    auto verdict = register_fixture_profiles({p});
    assert(verdict.ok && verdict.added == 1 && all_profiles().size() == count+1);
    expect_full_zero();
    verdict = register_fixture_profiles({p});
    assert(verdict.ok && !verdict.added);
    auto conflict = p;
    conflict.slots.back().name = "PAN";
    assert(!register_fixture_profiles({conflict}).ok);
    conflict = p;
    conflict.slots.back().fine_offset = 7;
    assert(!register_fixture_profiles({conflict}).ok);
    conflict = p; conflict.name = "XML:INVALID"; conflict.slots.back().fine_offset = 9;
    assert(!register_fixture_profiles({conflict}).ok);
    conflict = p; conflict.name = "SPOT";
    assert(!register_fixture_profiles({conflict}).ok);
    const auto* profile = find_profile("xml:synthetic|test|mode-11");
    assert(profile && profile->offset_of("Red") == 0 && profile->offset_of("White") == 5);
    assert(profile->offset_of("Blue") == -1 && profile->fine_offset_of("Pan") == 8);
    PatchTable patch;
    assert(patch.set(PatchEntry{1,1,20,11}));
    patch.set_type(1, p.name);
    assert(!patch.set(PatchEntry{2,1,30,1}));
    assert(patch.set(PatchEntry{2,1,31,1}));
    Programmer programmer;
    auto run = [&](const std::string& line) {
        const auto cmd = parse_command(line);
        return programmer.apply(cmd, &patch).ok;
    };
    assert(run("Fixture 1 At 50"));
    assert(run("Fixture 1 At Red 80"));
    assert(run("Fixture 1 At ColorRGB1 25"));
    assert(run("Fixture 1 At White 40"));
    assert(run("Fixture 1 At Screen4Height 70"));
    assert(run("Fixture 1 At Pan 25"));
    const auto before = programmer.attributes();
    assert(!run("Fixture 1 At Blue 100") && programmer.attributes() == before);
    assert(before.count({1,"colorrgb1"}) == 1 && !before.count({1,"red"}));
    const auto frame = percent_to_dmx_patched(programmer.raw_values(), patch, 1, before);
    assert(frame[19] == 64 && frame[21] == 128 && frame[28] == 0); // red + 16-bit dim fine
    assert(frame[23] == 64 && frame[27] == 0); // non-adjacent Pan fine
    assert(frame[24] == 102 && frame[25] == 179 && frame[29] == 0); // white, generic, reserved
    assert(frame[30] == 0); // adjacent fixture never clobbered
    // An undersized or conflicting patch cannot produce imported intensity or attributes.
    patch.set_channel_attribute(1,0,"PAN");
    assert(!imported_mapping_valid(patch,1));
    const auto bad = percent_to_dmx_patched(programmer.raw_values(),patch,1,before);
    assert(bad[19] == 0 && bad[21] == 0);
    std::puts("ok: registry validation, actual coarse/non-adjacent fine bytes, declared aliases, no guessed reserved channels");
}

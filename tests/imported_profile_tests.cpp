#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>

using namespace gma2port;
struct Desk {
    Console console;
    Programmer programmer;
    ExecutorBank bank;
    Desk() { bank.new_show(); console.set_executors(&bank); }
    bool run(const std::string& line) {
        const auto cmd = parse_command(line);
        const auto pr = programmer.apply(cmd, &console.patch());
        const auto cr = console.apply(cmd, programmer);
        return cr.message.empty() ? pr.ok : cr.ok;
    }
};
static const std::string id = "XML:SYNTHETIC|PROFILE|11";
static void verify_frame(Desk& d) {
    d.console.tick(0,false);
    const auto frame = d.console.dmx_frame(1);
    assert(frame[19] == 255 && frame[21] == 128 && frame[24] == 102 && frame[25] == 179);
    assert(frame[23] == 64 && frame[27] == 0 && frame[28] == 0 && frame[29] == 0 && frame[30] == 0);
}
int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--reopen") {
        assert(!find_profile(id));
        Desk d;
        assert(d.run(std::string("Load ") + argv[2]));
        assert(find_profile(id) && find_profile(id)->footprint() == 10);
        assert(find_profile(id)->slots.back().semantics.functions.at(0).sets.at(0).name == "Home");
        assert(d.console.patch().find(1)->footprint == 11);
        assert(d.run("Go Cue 1"));
        verify_frame(d);
        assert(d.run("Go Cue 2"));
        d.console.tick(1,false);
        assert(d.console.dmx_frame(1)[19] == 0);
        return 0;
    }
    FixtureProfile p;
    p.name = id; p.imported = true; p.display_name = "Synthetic Profile"; p.mode = "11";
    p.source = "synthetic.xml";
    p.slots = {{"dim",2,true,9},{"colorrgb1",0},{"colorrgb5",5},{"screen4height",6},{"pan",4,true,8}};
    p.slots.back().semantics.feature = "POSITION";
    p.slots.back().semantics.preset = "POSITION";
    FixtureChannelFunction pan_fn;
    pan_fn.index = 0; pan_fn.subattribute = "PAN"; pan_fn.attribute = "PAN";
    pan_fn.has_dmx = true; pan_fn.max_dmx_24 = 16777215;
    pan_fn.has_natural = true; pan_fn.natural_from = -270; pan_fn.natural_to = 270;
    pan_fn.has_physical = true; pan_fn.physical_from = -1.5; pan_fn.physical_to = 1.5;
    pan_fn.sets.push_back({0,"Home",32768,32768});
    p.slots.back().semantics.functions.push_back(pan_fn);
    assert(register_fixture_profiles({p}).ok);
    Desk d;
    assert(!d.run("Patch Fixture 1 At Universe 1 Address 20 Footprint 9 Type " + id));
    assert(d.run("Patch Fixture 1 At Universe 1 Address 20 Footprint 11 Type " + id));
    assert(d.console.patch().find(1)->footprint == 11);
    assert(!d.run("Patch Fixture 2 At Universe 1 Address 30"));
    assert(d.run("Patch Fixture 2 At Universe 1 Address 31"));
    assert(d.run("Fixture 1 At 50"));
    assert(d.run("Fixture 1 At Red Full"));
    assert(d.run("Fixture 1 At White 40"));
    assert(d.run("Fixture 1 At Screen4Height 70"));
    assert(d.run("Fixture 1 At Pan 25"));
    assert(!d.run("Fixture 1 At Blue 100"));
    assert(d.run("Store Cue 1"));
    // The stable profile ID is case-insensitive, and naming the same type does
    // not discard a larger reserved footprint or reinterpret active attributes.
    assert(d.run("Patch Fixture 1 At Universe 1 Address 20 Type xml:synthetic|profile|11"));
    assert(d.console.patch().find(1)->footprint == 11);
    verify_frame(d);
    // A user alias and the explicit raw name must hit the same tracking key.
    assert(d.run("Fixture 1 At ColorRGB1 Zero"));
    assert(d.run("Store Cue 2"));
    assert(d.run("Clear")); assert(d.run("Clear")); assert(d.run("Clear"));
    assert(d.run("Go Cue 1"));
    d.console.tick(0,false);
    assert(d.console.dmx_frame(1)[19] == 255);
    assert(d.run("Go Cue 2"));
    d.console.tick(1,false);
    assert(d.console.dmx_frame(1)[19] == 0);
    char temp[] = "/tmp/gma2-imported-XXXXXX";
    const auto* dir = ::mkdtemp(temp); assert(dir);
    const auto path = std::string(dir) + "/profile.show";
    assert(d.run("Save " + path));
    SavedShow saved;
    std::string error;
    assert(load_show(path,saved,error) && saved.fixture_profiles.size() == 1);
    assert(saved.fixture_profiles.front() == p);
    // A genuinely fresh process has no importer/registry source file present.
    const auto pid = ::fork(); assert(pid >= 0);
    if (pid == 0) { ::execl(argv[0],argv[0],"--reopen",path.c_str(),nullptr); _exit(127); }
    int status = 0;
    assert(::waitpid(pid,&status,0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    const auto rejected_path = std::string(dir) + "/rejected.show";
    const auto malformed_path = std::string(dir) + "/malformed.show";
    auto alias = saved;
    auto& attrs = alias.cues.front().attributes;
    attrs.erase({1,"colorrgb1"});
    attrs[{1,"red"}] = 100;
    assert(!save_show(rejected_path,alias,error));
    assert(!std::filesystem::exists(rejected_path));
    auto duplicate_dim = saved;
    duplicate_dim.cues.front().attributes[{1,"dim"}] = 20;
    assert(!save_show(rejected_path,duplicate_dim,error));
    auto bad_preset = saved;
    bad_preset.presets[1].values[1] = 50;
    bad_preset.presets[1].attributes[{1,"dimmer"}] = 20;
    assert(!save_show(rejected_path,bad_preset,error));
    // Exercise Load independently of Save validation using a malformed own-format file.
    std::ifstream input(path);
    std::ostringstream stream; stream << input.rdbuf();
    std::string text = stream.str();
    const auto raw = text.find("a 1 colorrgb1 ");
    assert(raw != std::string::npos);
    text.replace(raw, std::string("a 1 colorrgb1 ").size(), "a 1 red ");
    { std::ofstream out(malformed_path); out << text; }
    const auto revision = d.console.load_revision();
    assert(!d.run("Load " + malformed_path) && d.console.load_revision() == revision);
    assert(d.console.current_cue_of(1) == 2 && d.console.dmx_frame(1)[19] == 0);

    // No physical DIM means no intensity Effect, whether authored or loaded.
    FixtureProfile no_dim;
    no_dim.name = "XML:SYNTHETIC|NO-DIM|1"; no_dim.imported = true;
    no_dim.slots = {{"colorrgb1",0}};
    assert(register_fixture_profiles({no_dim}).ok);
    assert(d.run("Patch Fixture 3 At Universe 1 Address 40 Type " + no_dim.name));
    assert(!d.run("Effect 1 Period 2 Fixture 3") && d.console.effects().size() == 0);
    assert(d.run("Effect 1 Period 2 Fixture 2"));
    assert(!d.run("Patch Fixture 2 At Universe 1 Address 31 Type " + no_dim.name));
    assert(d.console.patch().type_of(2).empty());
    auto bad_effect = saved;
    bad_effect.fixture_profiles.push_back(no_dim);
    bad_effect.patches.emplace_back(3,1,40,1);
    bad_effect.patch_types[3] = no_dim.name;
    SavedEffect ef;
    ef.fixtures = {3};
    bad_effect.effects.push_back(ef);
    assert(!save_show(rejected_path,bad_effect,error));
    { std::ofstream out(malformed_path);
      out << "gma2port-show 2\nfprofile \"XML:SYNTHETIC|NO-DIM|1\" \"\" \"\" \"\" \"\"\n"
             "fslot \"XML:SYNTHETIC|NO-DIM|1\" \"colorrgb1\" 0 0 -1\n"
             "patch 3 universe=1 address=40 footprint=1\nptype 3 \"XML:SYNTHETIC|NO-DIM|1\"\n"
             "effect 1 \"bad\" base=50 width=40 period=2 phase=0 form=Lfo\nefixture 3\n";
    }
    assert(!d.run("Load " + malformed_path) && d.console.load_revision() == revision);

    auto invalid = saved;
    invalid.fixture_profiles.clear();
    assert(!save_show(std::string(dir)+"/invalid.show",invalid,error));
    std::filesystem::remove_all(dir);
    std::puts("ok: imported fixture Patch/At/Store/Save and fresh-process Load/Go reconstruct exact physical profile");
}

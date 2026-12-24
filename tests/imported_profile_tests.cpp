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
static const std::string virtual_id = "XML:SYNTHETIC|VIRTUAL|1";
static void verify_virtual(Desk& d, int r,int g,int b) {
    d.console.tick(0,false);
    const auto frame = d.console.dmx_frame(1);
    assert(frame[59] == r && frame[60] == g && frame[61] == b && frame[62] == 0);
}
static const std::string defaults_id = "XML:SYNTHETIC|DEFAULTS|1";
static const std::string ultra_id = "XML:SYNTHETIC|ULTRA|1";
static void verify_ultra(Desk& d, bool cue) {
    d.console.tick(0,false);
    const auto frame = d.console.dmx_frame(1);
    assert(frame[72] == (cue ? 0x80 : 0x12) && frame[69] == (cue ? 0 : 0x34) && frame[76] == (cue ? 0 : 0x56));
    assert(frame[74] == (cue ? 0x4c : 0x65) && frame[70] == (cue ? 0xcc : 0x43) && frame[71] == (cue ? 0xcd : 0x21));
    assert(frame[73] == 0 && frame[75] == 0 && frame[77] == 0);
}

static void verify_defaults(Desk& d, int dim, int red) {
    d.console.tick(0,false);
    const auto frame = d.console.dmx_frame(1);
    assert(frame[49] == dim && frame[50] == red && frame[51] == 255 && frame[52] == 255);
    assert(frame[53] == 0x81 && frame[54] == 0 && frame[55] == 0x23);
}
static void verify_frame(Desk& d) {
    d.console.tick(0,false);
    const auto frame = d.console.dmx_frame(1);
    assert(frame[19] == 255 && frame[21] == 128 && frame[24] == 102 && frame[25] == 179);
    assert(frame[23] == 64 && frame[27] == 0 && frame[28] == 0 && frame[29] == 0 && frame[30] == 0);
}
int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--reopen-ultra") {
        assert(!find_profile(ultra_id));
        Desk d;
        assert(d.run(std::string("Load ") + argv[2]));
        const auto* p = find_profile(ultra_id);
        assert(p && p->footprint() == 8 && p->ultra_offset_of("dim") == 7 && p->ultra_offset_of("pan") == 2);
        verify_ultra(d, false);
        assert(d.run("Go Cue 1"));
        verify_ultra(d, true);
        return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--reopen-virtual") {
        assert(!find_profile(virtual_id));
        Desk d;
        assert(d.run(std::string("Load ") + argv[2]));
        const auto* p = find_profile(virtual_id);
        assert(p && p->virtual_dimmer && p->offset_of("dim") == -1);
        assert(p->virtual_dimmer_semantics.functions.front().sets.front().name == "Closed");
        assert(d.run("Go Cue 1"));
        verify_virtual(d,128,128,128);
        assert(d.run("Go Cue 2"));
        verify_virtual(d,0,128,128);
        assert(d.run("Off Sequence 1"));
        verify_virtual(d,0,0,0);
        return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--reopen-defaults") {
        assert(!find_profile(defaults_id));
        Desk d;
        assert(d.run(std::string("Load ") + argv[2]));
        assert(find_profile(defaults_id));
        assert(d.run("Go Cue 1"));
        verify_defaults(d,128,255);
        assert(d.run("Go Cue 2"));
        verify_defaults(d,128,0);
        assert(d.run("Off Sequence 1"));
        verify_defaults(d,0,255);
        return 0;
    }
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
    // Different exact raw spellings under the same profile ID cannot be
    // registered idempotently: renderer keys use the canonical raw spelling.
    std::string case_text = stream.str();
    const auto replace_all = [&](std::string_view from, std::string_view to) {
        std::size_t pos = 0;
        while ((pos = case_text.find(from, pos)) != std::string::npos) {
            case_text.replace(pos, from.size(), to); pos += to.size();
        }
    };
    replace_all("\"pan\"", "\"PAN\"");
    replace_all("a 1 pan ", "a 1 PAN ");
    { std::ofstream out(malformed_path); out << case_text; }
    assert(!d.run("Load " + malformed_path) && d.console.load_revision() == revision);
    { std::ofstream out(malformed_path); out << stream.str() << "\nptype 1 \"" << id << "\"\n"; }
    assert(!d.run("Load " + malformed_path) && d.console.load_revision() == revision);

    // No physical DIM means no intensity Effect, whether authored or loaded.
    FixtureProfile no_dim;
    no_dim.name = "XML:SYNTHETIC|NO-DIM|1"; no_dim.imported = true;
    no_dim.slots = {{"colorrgb1",0}};
    auto unsafe_default = no_dim;
    unsafe_default.name += "-UNSAFE";
    unsafe_default.slots[0].default_dmx = 255;
    assert(!register_fixture_profiles({unsafe_default}).ok);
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
    {
        FixtureProfile defaults;
        defaults.name = defaults_id; defaults.imported = true;
        defaults.slots = {{"dim",0},{"colorrgb1",1,false,-1,255},
                          {"colorrgb2",2,false,-1,255},{"colorrgb3",3,false,-1,255},
                          {"pan",4,true,6,0x8123}};
        assert(register_fixture_profiles({defaults}).ok);
        auto changed = defaults;
        changed.slots[1].default_dmx = 0;
        assert(!register_fixture_profiles({changed}).ok);
        changed.name += "BAD";
        changed.slots[1].default_dmx = 256;
        assert(!register_fixture_profiles({changed}).ok);
        Desk desk;
        assert(desk.run("Patch Fixture 1 At Universe 1 Address 50 Type " + defaults_id));
        verify_defaults(desk,0,255);
        assert(desk.run("Fixture 1 At 50"));
        verify_defaults(desk,128,255);
        assert(desk.run("Store Cue 1"));
        assert(desk.console.cues().front().attributes.empty());
        assert(desk.run("Fixture 1 At Red Zero"));
        verify_defaults(desk,128,0);
        assert(desk.run("Store Cue 2"));
        assert(desk.run("Clear")); assert(desk.run("Clear")); assert(desk.run("Clear"));
        verify_defaults(desk,0,255);
        assert(desk.run("Fixture 1 At Red Zero"));
        verify_defaults(desk,0,0);
        assert(desk.run("Off Fixture 1"));
        verify_defaults(desk,0,255);
        const auto defpath = std::string(dir) + "/defaults.show";
        assert(desk.run("Save " + defpath));
        SavedShow embedded;
        assert(load_show(defpath,embedded,error));
        assert(embedded.fixture_profiles.size() == 1 && embedded.fixture_profiles.front() == defaults);
        const auto child = ::fork(); assert(child >= 0);
        if (child == 0) { ::execl(argv[0],argv[0],"--reopen-defaults",defpath.c_str(),nullptr); _exit(127); }
        assert(::waitpid(child,&status,0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
        std::ifstream input_defaults(defpath);
        std::ostringstream data; data << input_defaults.rdbuf();
        auto legacy = data.str();
        const auto record = legacy.find("\"colorrgb1\" 1 0 -1 255");
        assert(record != std::string::npos);
        legacy.replace(record,std::string("\"colorrgb1\" 1 0 -1 255").size(),"\"colorrgb1\" 1 0 -1");
        { std::ofstream out(malformed_path); out << legacy; }
        assert(load_show(malformed_path,embedded,error));
        assert(embedded.fixture_profiles.front() == defaults);
        legacy.replace(record,std::string("\"colorrgb1\" 1 0 -1").size(),"\"colorrgb1\" 1 0 -1 -");
        { std::ofstream out(malformed_path); out << legacy; }
        assert(!load_show(malformed_path,embedded,error));

        auto positive = defaults;
        positive.name += "-DIM";
        positive.slots[0].default_dmx = 128;
        assert(register_fixture_profiles({positive}).ok);
        Desk intensity;
        assert(intensity.run("Patch Fixture 1 At Universe 1 Address 50 Type " + positive.name));
        verify_defaults(intensity,128,255);
        intensity.console.set_master(0);
        verify_defaults(intensity,0,255);
        intensity.console.set_master(1);
        assert(intensity.run("Fixture 1 At Zero"));
        verify_defaults(intensity,0,255);
        assert(intensity.run("Off Fixture 1"));
        verify_defaults(intensity,128,255);
    }
    {
        FixtureProfile ultra;
        ultra.name = ultra_id; ultra.imported = true;
        ultra.slots = {{"dim",3,true,0,0x123456},{"pan",5,true,1,0x654321}};
        ultra.slots[0].ultra_offset = 7;
        ultra.slots[1].ultra_offset = 2;
        assert(register_fixture_profiles({ultra}).ok);
        Desk desk;
        assert(!desk.run("Patch Fixture 1 At Universe 1 Address 70 Footprint 7 Type " + ultra_id));
        assert(desk.run("Patch Fixture 1 At Universe 1 Address 70 Type " + ultra_id));
        verify_ultra(desk, false);
        assert(desk.run("Fixture 1 At 50"));
        assert(desk.run("Fixture 1 At Pan 30"));
        verify_ultra(desk, true);
        assert(desk.run("Store Cue 1"));
        const auto ultra_path = std::string(dir) + "/ultra.show";
        assert(desk.run("Save " + ultra_path));
        SavedShow embedded;
        assert(load_show(ultra_path, embedded, error));
        assert(embedded.fixture_profiles.size() == 1 && embedded.fixture_profiles.front() == ultra);
        auto invalid_ultra = embedded;
        invalid_ultra.fixture_profiles[0].slots[0].ultra_offset = 0;
        assert(!save_show(rejected_path,invalid_ultra,error));
        const auto child = ::fork(); assert(child >= 0);
        if (child == 0) { ::execl(argv[0],argv[0],"--reopen-ultra",ultra_path.c_str(),nullptr); _exit(127); }
        assert(::waitpid(child,&status,0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    {
        FixtureProfile p;
        p.name = virtual_id; p.imported = true; p.virtual_dimmer = true;
        p.slots = {{"colorrgb1",0,false,-1,255},{"colorrgb2",1,false,-1,255},
                   {"colorrgb3",2,false,-1,255}};
        p.virtual_dimmer_semantics.feature = "DIMMER";
        FixtureChannelFunction fn;
        fn.index=0; fn.attribute="DIM"; fn.has_dmx=true; fn.max_dmx_24=16777215;
        fn.sets.push_back({0,"Closed",0,0});
        p.virtual_dimmer_semantics.functions.push_back(fn);
        assert(register_fixture_profiles({p}).ok);
        Desk d;
        assert(d.run("Patch Fixture 1 At Universe 1 Address 60 Type "+virtual_id));
        assert(resolve_dimmer(d.console.patch(),1).kind == DimmerKind::Virtual);
        verify_virtual(d,0,0,0);
        assert(d.run("Fixture 1 At 50"));
        verify_virtual(d,128,128,128);
        assert(d.run("Store Cue 1"));
        assert(d.console.cues().front().attributes.empty());
        assert(d.run("Fixture 1 At Red Zero"));
        verify_virtual(d,0,128,128);
        assert(d.run("Store Cue 2"));
        assert(d.run("Clear")); assert(d.run("Clear")); assert(d.run("Clear"));
        verify_virtual(d,0,0,0);
        const auto path = std::string(dir) + "/virtual.show";
        assert(d.run("Save "+path));
        SavedShow embedded;
        assert(load_show(path,embedded,error) && embedded.fixture_profiles.front() == p);
        auto child=::fork(); assert(child>=0);
        if(child==0) { ::execl(argv[0],argv[0],"--reopen-virtual",path.c_str(),nullptr); _exit(127); }
        assert(::waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
        assert(d.run("Fixture 1 At Full"));
        d.console.set_master(0.5);
        verify_virtual(d,128,128,128);
        d.console.set_master(0);
        verify_virtual(d,0,0,0);
        d.console.set_master(1);
        assert(d.run("Patch Fixture 2 At Universe 1 Address 70"));
        assert(d.run("Fixture 2"));
        assert(d.run("Solo On"));
        verify_virtual(d,0,0,0);
        assert(d.run("Solo Off"));
        verify_virtual(d,255,255,255);
        assert(d.run("Off Fixture 1"));
        verify_virtual(d,0,0,0);
        assert(d.run("Fixture 1")); assert(d.run("Highlight On"));
        verify_virtual(d,255,255,255);
        assert(d.run("Highlight Off"));
        verify_virtual(d,0,0,0);
        assert(d.run("Effect 1 Period 1 Base 50 Width 0 Fixture 1"));
        verify_virtual(d,128,128,128);
        auto positive=p; positive.name += "-POSITIVE"; positive.virtual_dimmer_default=128;
        assert(register_fixture_profiles({positive}).ok);
        Desk def;
        assert(def.run("Patch Fixture 1 At Universe 1 Address 60 Type "+positive.name));
        verify_virtual(def,128,128,128);
        assert(def.run("Fixture 1 At Zero"));
        verify_virtual(def,0,0,0);
        assert(def.run("Off Fixture 1"));
        verify_virtual(def,128,128,128);
        def.console.set_master(0);
        verify_virtual(def,0,0,0);
    }
    std::filesystem::remove_all(dir);
    std::puts("ok: imported fixture Patch/At/Store/Save and fresh-process Load/Go reconstruct exact physical profile");
}

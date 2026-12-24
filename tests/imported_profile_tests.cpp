#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <filesystem>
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
    assert(frame[19] == 64 && frame[21] == 128 && frame[24] == 102 && frame[25] == 179);
    assert(frame[23] == 64 && frame[27] == 0 && frame[28] == 0 && frame[29] == 0 && frame[30] == 0);
}
int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--reopen") {
        assert(!find_profile(id));
        Desk d;
        assert(d.run(std::string("Load ") + argv[2]));
        assert(find_profile(id) && find_profile(id)->footprint() == 10);
        assert(d.console.patch().find(1)->footprint == 11);
        assert(d.run("Go Cue 1"));
        verify_frame(d);
        return 0;
    }
    FixtureProfile p;
    p.name = id; p.imported = true; p.display_name = "Synthetic Profile"; p.mode = "11";
    p.source = "synthetic.xml";
    p.slots = {{"dim",2,true,9},{"colorrgb1",0},{"colorrgb5",5},{"screen4height",6},{"pan",4,true,8}};
    assert(register_fixture_profiles({p}).ok);
    Desk d;
    assert(!d.run("Patch Fixture 1 At Universe 1 Address 20 Footprint 9 Type " + id));
    assert(d.run("Patch Fixture 1 At Universe 1 Address 20 Footprint 11 Type " + id));
    assert(d.console.patch().find(1)->footprint == 11);
    assert(!d.run("Patch Fixture 2 At Universe 1 Address 30"));
    assert(d.run("Patch Fixture 2 At Universe 1 Address 31"));
    assert(d.run("Fixture 1 At 50"));
    assert(d.run("Fixture 1 At Red 25"));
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
    auto invalid = saved;
    invalid.fixture_profiles.clear();
    assert(!save_show(std::string(dir)+"/invalid.show",invalid,error));
    std::filesystem::remove_all(dir);
    std::puts("ok: imported fixture Patch/At/Store/Save and fresh-process Load/Go reconstruct exact physical profile");
}

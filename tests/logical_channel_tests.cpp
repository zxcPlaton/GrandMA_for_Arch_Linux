#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <unistd.h>
using namespace gma2port;
struct Desk {
    Console c; Programmer p; ExecutorBank bank;
    Desk(){bank.new_show();c.set_executors(&bank);}
    bool run(const std::string& line){
        auto cmd=parse_command(line); auto pr=p.apply(cmd,&c.patch());auto cr=c.apply(cmd,p);
        return cr.message.empty()?pr.ok:cr.ok;
    }
};
int main(){
    Desk d;
    assert(d.c.add_patch_batch({"DIMMER","D 1",2,0,700,535,{}},d.p).ok);
    assert(d.c.add_patch_batch({"WASH","Mover 1",2,101,111,600,{}},d.p).ok);
    // A public Channel ID resolves to the same underlying parameter as its fixture alias.
    assert(d.run("Channel 700 At 50"));d.c.tick(0,false);
    assert(d.c.dmx_frame(2)[22]==128&&d.c.dmx_frame(1)[22]==0);
    assert(d.p.raw_values().count(700)&&d.p.raw_channels().empty());
    assert(d.run("111 At 80"));d.c.tick(0,false);
    assert(d.c.dmx_frame(2)[87]==204&&d.p.raw_values().at(101)==80);
    assert(d.run("Fixture 101 At 20"));
    assert(d.run("Channel 111 At + 10"));assert(d.p.raw_values().at(101)==30);
    assert(d.run("Channel 701 + 111 + 700"));
    assert((d.p.selection()==std::vector<int>{701,101,700}));
    assert(d.run("Store Group 1"));assert(d.p.group_kind(1)==ObjectKind::Fixture);
    assert(d.run("Clear"));assert(d.run("Group 1 At 60"));d.c.tick(0,false);
    assert(d.c.dmx_frame(2)[22]==153&&d.c.dmx_frame(2)[23]==153&&d.c.dmx_frame(2)[87]==153);
    const auto selection=d.p.selection();const auto levels=d.p.raw_values();
    assert(!d.run("Channel 700 + 999 At Zero"));
    assert(!d.run("Off Channel 999"));
    assert(d.p.selection()==selection&&d.p.raw_values()==levels&&d.p.raw_channels().empty());
    assert(d.run("Off Channel 701"));d.c.tick(0,false);
    assert(d.c.dmx_frame(2)[23]==0&&d.c.dmx_frame(2)[22]==153);
    assert(d.run("Store Cue 1"));
    char path[]="/tmp/gma2-logical-channel-XXXXXX";int fd=mkstemp(path);assert(fd>=0);close(fd);
    assert(d.run(std::string("Save ")+path));
    SavedShow saved;std::string error;assert(load_show(path,saved,error));
    assert(saved.patches[0].authored_channel_id&&saved.cues[0].channels.empty());
    Desk loaded;assert(loaded.run(std::string("Load ")+path));
    assert(loaded.c.patch().find_authored_channel_id(111)->fixture==101);
    assert(loaded.run("Go Sequence 1"));loaded.c.tick(0,false);
    assert(loaded.c.dmx_frame(2)[87]==153&&loaded.c.dmx_frame(1)[110]==0);
    assert(loaded.run("Channel 111 At 25"));loaded.c.tick(0,false);
    // HTP playback can keep the level at 60%; the programmer canonical address is what matters.
    assert(loaded.p.raw_values().at(101)==25&&loaded.p.raw_channels().empty());
    const auto old_patch=loaded.c.patch().entries();
    {std::ofstream out(path);out<<"gma2port-show 2\npatch 1 universe=1 address=1 footprint=1 channel_id=111 logical_channel=1\npatch 2 universe=1 address=2 footprint=1 channel_id=111\n";}
    assert(!loaded.run(std::string("Load ")+path)&&loaded.c.patch().entries()==old_patch);
    {std::ofstream out(path);out<<"gma2port-show 2\npatch 1 universe=2 address=5 footprint=1 logical_channel=1\n";}
    assert(!loaded.run(std::string("Load ")+path)&&loaded.c.patch().entries()==old_patch);
    // Legacy file: even explicit old metadata did not change Channel's raw U1 routing.
    {std::ofstream out(path);out<<"gma2port-show 2\npatch 1 universe=2 address=5 footprint=1 channel_id=7\ncgroup 2 7\n";}
    assert(loaded.run(std::string("Load ")+path));
    assert(!loaded.c.patch().has_authored_channel_ids());
    assert(loaded.run("Channel 7 At 40"));loaded.c.tick(0,false);
    assert(loaded.c.dmx_frame(1)[6]==102&&loaded.c.dmx_frame(2)[4]==0);
    assert(loaded.run("Off Channel 7"));
    assert(loaded.c.add_patch_batch({"DIMMER","New",1,0,700,535,{}},loaded.p).ok);
    // Raw, persisted groups can be recalled after adding logical IDs, but direct
    // undeclared public Channel commands now refuse instead of guessing raw addresses.
    assert(loaded.run("Group 2 At 30"));loaded.c.tick(0,false);
    assert(loaded.c.dmx_frame(1)[6]==77&&!loaded.run("Channel 7 At 100"));
    assert(loaded.p.raw_channels().at(7)==30);
    std::remove(path);
    std::puts("logical Channel IDs: U2, alias, ordered canonical groups, atomic refusal, cue playback, Save/Load, legacy raw groups pass");
}

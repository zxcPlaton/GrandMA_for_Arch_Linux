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
    // Legacy patch metadata without the authoring marker retains the raw Channel namespace.
    for(int id=1; id<=40; ++id) {
        PatchEntry e{id,1,static_cast<std::uint16_t>(id),1};
        e.channel_id=static_cast<unsigned>(id); assert(d.c.patch().set(e));
        d.c.patch().set_type(id,"DIMMER");
    }
    assert(d.run("Channel 11 + 5 + 7 + 9"));
    assert(d.run("Store Group 1"));
    assert(d.p.group_kind(1)==ObjectKind::Channel);
    assert((d.p.group_members(1)==std::vector<int>{11,5,7,9}));
    assert(d.p.group_fixtures(1).empty());
    assert(d.run("Label Group 1 \"FOH Warm\""));
    assert(d.run("Channel 17 + 19 + 21 + 23"));assert(d.run("Store Group 2"));
    assert(d.run("Clear"));assert(d.run("Group 1 + 2 At 75"));
    assert(d.p.selection_kind()==ObjectKind::Channel&&d.p.raw_values().empty());
    assert((d.p.selection()==std::vector<int>{11,5,7,9,17,19,21,23}));
    d.c.tick(0,false);
    const auto frame=d.c.dmx_frame(1);
    assert(frame[10]==191&&frame[4]==191&&frame[16]==191&&frame[0]==0);
    assert(d.run("Fixture 2 + 3"));assert(d.run("Store Group 3"));
    const auto sel=d.p.selection();
    const auto levels=d.p.raw_channels();
    assert(!d.run("Group 1 + 3 At Zero"));
    assert(d.p.selection()==sel&&d.p.selection_kind()==ObjectKind::Fixture&&d.p.raw_channels()==levels);
    assert(d.run("Copy Group 1 At Group 4"));assert(d.p.group_kind(4)==ObjectKind::Channel);
    assert(d.run("Move Group 4 At Group 5"));assert(d.p.group_kind(4)==ObjectKind::None&&d.p.group_kind(5)==ObjectKind::Channel);
    assert(d.run("Delete Group 5"));assert(!d.p.groups().count(5)&&!d.p.channel_groups().count(5));
    char path[]="/tmp/gma2-cgroups-XXXXXX";int fd=mkstemp(path);assert(fd>=0);close(fd);
    assert(d.run(std::string("Save ")+path));
    SavedShow saved;std::string error;assert(load_show(path,saved,error));
    assert(saved.channel_groups==std::set<int>({1,2})&&saved.groups.at(1)==d.p.group_members(1));
    Desk loaded;assert(loaded.run(std::string("Load ")+path));
    assert(loaded.p.group_kind(1)==ObjectKind::Channel&&loaded.p.group_kind(3)==ObjectKind::Fixture);
    assert(loaded.run("Group 1 At 50"));loaded.c.tick(0,false);
    assert(loaded.c.dmx_frame(1)[10]==128&&loaded.p.raw_values().empty());
    {std::ofstream out(path);out<<"gma2port-show 2\ncgroup 1 513\n";}
    assert(!loaded.run(std::string("Load ")+path)&&loaded.p.group_kind(1)==ObjectKind::Channel);
    {std::ofstream out(path);out<<"gma2port-show 2\ngroup 1 11 5\n";}
    assert(loaded.run(std::string("Load ")+path)&&loaded.p.group_kind(1)==ObjectKind::Fixture);
    std::remove(path);
    std::puts("channel group order, frame, namespace, label/copy/delete, own roundtrip and legacy pass");
}

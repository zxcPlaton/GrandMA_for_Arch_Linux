#include "gma2port/console.hpp"
#include <cassert>
#include <cstdio>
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
    const PatchBatchRequest request{"DIMMER","Dim 1",3,0,1,1,{}};
    Desk d;
    d.c.tick(0,false);assert(!d.c.needs_frame());
    auto added=d.c.add_patch_batch(request,d.p);
    assert(added.ok&&d.c.patch().size()==3&&d.c.needs_frame());
    assert(d.c.patch().find(1)->channel_id==1&&d.c.patch().find(3)->name=="Dim 3");
    d.c.tick(0,false);assert(!d.c.needs_frame());
    const auto before=d.c.patch().entries();
    assert(!d.c.add_patch_batch(request,d.p).ok&&d.c.patch().entries()==before&&!d.c.needs_frame());
    assert(d.run("Channel 1 At 50"));d.c.tick(0,false);
    assert(d.c.dmx_frame(1)[0]==128);
    char path[]="/tmp/gma2-batch-XXXXXX";int fd=mkstemp(path);assert(fd>=0);close(fd);
    assert(d.run(std::string("Save ")+path));
    Desk loaded;assert(loaded.run(std::string("Load ")+path));std::remove(path);
    assert(loaded.c.patch().entries()==d.c.patch().entries()&&loaded.c.patch().types()==d.c.patch().types());
    assert(loaded.c.add_patch_batch({"WASH","Fixture",2,101,201,513,{}},loaded.p).ok);

    Desk identity;
    assert(identity.run("Fixture 99 At Full"));
    identity.c.tick(0,false);assert(identity.c.dmx_frame(1)[98]==255);
    assert(!identity.c.add_patch_batch(request,identity.p).ok);
    assert(identity.c.patch().size()==0&&identity.c.dmx_frame(1)[98]==255);
    assert(identity.run("Store Cue 1"));
    assert(identity.run("Clear"));assert(identity.run("Clear"));assert(identity.run("Clear"));
    identity.c.tick(0,false);
    assert(!identity.c.add_patch_batch(request,identity.p).ok&&identity.c.patch().size()==0);

    Desk raw;
    assert(raw.run("Channel 3 At Zero")); // explicit zero is still a reference
    raw.c.tick(0,false);
    assert(!raw.c.add_patch_batch(request,raw.p).ok&&raw.c.patch().size()==0);
    assert(raw.run("Clear"));assert(raw.run("Clear"));assert(raw.run("Clear"));
    raw.c.tick(0,false);
    assert(raw.c.add_patch_batch(request,raw.p).ok);

    Desk existing;
    assert(existing.c.add_patch_batch({"DIMMER","First",1,1,0,1,{}},existing.p).ok);
    assert(existing.run("Fixture 4 At Full")); // unpatched authored fixture, cannot activate via add
    existing.c.tick(0,false);
    assert(!existing.c.add_patch_batch({"DIMMER","New",2,3,0,3,{}},existing.p).ok);
    assert(existing.c.patch().size()==1&&existing.c.dmx_frame(1)[3]==0);

    Desk native;
    native.c.set_source_show("synthetic-native.show.gz"); // no file access
    native.c.tick(0,false);assert(!native.c.add_patch_batch(request,native.p).ok);
    assert(native.c.patch().size()==0&&!native.c.needs_frame());
    Desk explicit_batch;
    assert(explicit_batch.c.add_patch_batch({"DIMMER","Conventional",40,0,1,1,{}},explicit_batch.p).ok);
    assert(explicit_batch.run("Channel 1 At Full"));
    assert(explicit_batch.run("Store Cue 1"));
    assert(explicit_batch.run("Clear")&&explicit_batch.run("Clear")&&explicit_batch.run("Clear"));
    PatchBatchRequest heads{"WASH","Head 1",9,0,0,513,{}};
    heads.fixture_ids={111,112,113,121,122,123,131,132,133};
    heads.channel_ids=heads.fixture_ids;
    assert(explicit_batch.c.add_patch_batch(heads,explicit_batch.p).ok);
    assert(explicit_batch.run("Channel 133 At 50"));
    explicit_batch.c.tick(0,false);
    assert(explicit_batch.c.dmx_frame(2)[explicit_batch.c.patch().find(133)->address-1]==128);
    // Existing conventional cue stays independently addressable.
    assert(explicit_batch.c.find_cue(1,1)->values.at(1)==100);
    std::puts("Console batch facade: dirty, own Save/Load, authored/raw/native refusals pass");
}

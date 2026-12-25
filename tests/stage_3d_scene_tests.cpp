#include "gma2port/stage_3d.hpp"
#include "gma2port/console.hpp"
#include <cassert>
#include <cmath>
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
    Stage3DScene scene(){c.tick(0,false);return stage_3d_scene(c,{1});}
};
int main(){
    Desk d;
    assert(d.run("Patch Fixture 1 At Universe 2 Address 10 Type WASH"));
    assert(d.run("StagePosition Fixture 1 X -2 Y 4 Z 6 Yaw 30 Pitch 20"));
    assert(d.run("Fixture 1 At 50")); assert(d.run("Fixture 1 At Red Full"));
    auto s=d.scene(); assert(s.fixtures.size()==1);
    auto f=s.fixtures.front();
    assert(f.placed&&f.selected&&f.light_known&&f.color==0xff0000);
    assert(std::abs(f.intensity-128.f/255.f)<0.001f);
    assert((f.position==StageVec3{-2,4,6}));
    d.c.set_master(0);assert(d.scene().fixtures.front().intensity==0);
    d.c.set_master(1);
    assert(d.run("Store Cue 1"));
    assert(d.run("Clear"));assert(d.run("Clear"));assert(d.run("Clear"));
    assert(d.run("Go Cue 1"));assert(d.scene().fixtures.front().intensity>0.49f);
    auto native=*d.c.patch().find(1);
    native.stage_position->native_xyz=true;
    assert(d.c.patch().set(native));
    assert(d.scene().native_count==1 && d.scene().fixtures.front().native_position);
    char path[]="/tmp/stage-preview-XXXXXX";int fd=mkstemp(path);assert(fd>=0);close(fd);
    assert(d.run(std::string("Save ")+path));
    Desk loaded;assert(loaded.run(std::string("Load ")+path));std::remove(path);
    assert(loaded.c.patch().find(1)->stage_position==d.c.patch().find(1)->stage_position);
    assert(loaded.scene().native_count==1);
    assert(loaded.run("StagePosition Fixture 1 Auto"));assert(!loaded.scene().fixtures.front().placed);
    assert(loaded.run("StagePosition Fixture 1 X 0 Y 0 Z 2"));
    assert(loaded.run("Patch Fixture 1 At Universe 2 Address 20"));
    assert(loaded.c.patch().find(1)->stage_position && !loaded.c.patch().find(1)->stage_position->native_xyz);
    Desk rgb;assert(rgb.run("Patch Fixture 1 At Universe 2 Address 10 Type RGB"));
    assert(rgb.run("Fixture 1 At Red Full"));assert(rgb.run("Fixture 1 At 50"));
    auto v=rgb.scene().fixtures.front(); assert(v.light_known&&std::abs(v.intensity-128.f/255.f)<0.001f);
    rgb.c.set_master(0);assert(rgb.scene().fixtures.front().intensity==0);
    Desk rgbw;assert(rgbw.run("Patch Fixture 1 At Universe 2 Address 10 Type RGBW"));
    assert(rgbw.run("Fixture 1 At Red Full"));assert(rgbw.run("Fixture 1 At White Full"));
    assert(rgbw.run("Fixture 1 At 50"));
    auto rw=rgbw.scene().fixtures.front();
    assert(rw.light_known && std::abs(rw.intensity-128.f/255.f)<0.001f);
    assert(rw.color==0xff8080);
    rgbw.c.set_master(0.5); assert(std::abs(rgbw.scene().fixtures.front().intensity-64.f/255.f)<0.001f);
    Desk ambiguous;
    assert(ambiguous.c.patch().set({9,1,1,3}));
    ambiguous.c.patch().set_channel_attribute(9,0,"RED");
    ambiguous.c.patch().set_channel_attribute(9,1,"COLORRGB1");
    assert(!ambiguous.scene().fixtures.front().light_known);
    Desk bad_dim;
    assert(bad_dim.c.patch().set({9,1,1,3}));
    bad_dim.c.patch().set_channel_attribute(9,0,"DIM");
    bad_dim.c.patch().set_channel_attribute(9,1,"DIMMER");
    bad_dim.c.patch().set_channel_attribute(9,2,"COLORRGB1");
    assert(!bad_dim.scene().fixtures.front().light_known);
    Desk unknown;assert(unknown.c.patch().set({9,1,1,3}));
    assert(!unknown.scene().fixtures.front().light_known);
    FixtureProfile p;p.name="XML:SYNTH|SPARSE|1";p.imported=true;
    p.slots={{"dim",2,true,0,0x800000},{"pan",4,true,3,0x8000},{"colorrgb1",5,false,-1,255}};
    p.slots[0].ultra_offset=1;
    assert(register_fixture_profiles({p}).ok);
    Desk imported;assert(imported.run("Patch Fixture 1 At Universe 3 Address 15 Type "+p.name));
    auto x=imported.scene().fixtures.front();assert(x.light_known&&x.color==0xff0000&&std::abs(x.intensity-0.5f)<0.001f);
    assert(imported.run("Fixture 1 At Zero"));assert(imported.scene().fixtures.front().intensity==0);
    std::puts("stage scene: effective DMX, sparse defaults, GM, playback and placement roundtrip pass");
}

#include "gma2port/patch.hpp"
#include <cassert>
#include <cstdio>
using namespace gma2port;
int main(){
    PatchTable p;
    auto r=p.add_batch({"DIMMER","Dim 1",40,0,1,1,{}});
    assert(r.ok&&r.fixtures.size()==40&&p.size()==40);
    assert(p.find(1)->fixture_id==0&&p.find(1)->channel_id==1&&p.find(40)->name=="Dim 40");
    assert(p.find(40)->address==40&&p.type_of(40)=="DIMMER");
    auto before=p.entries();auto types=p.types();
    auto fail=[&](const PatchBatchRequest& request){
        assert(!p.add_batch(request).ok);
        assert(p.entries()==before&&p.types()==types);
    };
    fail({"DIMMER","Overlap",2,100,100,40,{}});
    fail({"DIMMER","Identity",2,39,100,100,{}});
    fail({"DIMMER","Channel overlap",2,100,40,100,{}});
    fail({"DIMMER","No ID",1,0,0,100,{}});
    assert(p.find(1)->authored_channel_id);
    fail({"RGBW","Not single dim",1,0,101,101,{}});
    fail({"UNKNOWN","Unknown",1,100,100,100,{}});
    fail({"RGBW","Wrong footprint",1,100,100,100,3});
    fail({"RGBW","Straddle later",2,100,100,506,{}});
    fail({"DIMMER","Upper bound",2,2147483647u,0,100,{}});
    fail({"DIMMER","Upper DMX",2,100,0,65535u*512,{}});
    r=p.add_batch({"WASH","Fixture 009",9,111,200,513,{}});
    assert(r.ok&&r.fixtures.front()==111&&r.fixtures.back()==119);
    assert(p.find(111)->fixture_id==111&&p.find(111)->channel_id==200);
    assert(p.find(119)->universe==2&&p.find(119)->address==41&&p.find(119)->name=="Fixture 017");
    auto frame=percent_to_dmx_patched({{111,50}},p,2,{{{111,"red"},100}});
    assert(frame[0]==128&&frame[1]==255);
    PatchTable rollback;
    assert(rollback.set({77,1,11,1}));
    const auto old=rollback.entries();
    assert(!rollback.add_batch({"DIMMER","Second overlaps",2,1,0,10,{}}).ok);
    assert(rollback.entries()==old&&rollback.types().empty());
    assert(!rollback.add_batch({"DIMMER","Second ID",2,76,0,20,{}}).ok);
    assert(rollback.entries()==old&&rollback.types().empty());
    // Distinct public ID namespaces: Channel ID may equal another fixture's
    // Fixture ID, but never another nonzero Channel ID.
    assert(rollback.add_batch({"DIMMER","First",1,100,200,30,{}}).ok);
    assert(rollback.add_batch({"DIMMER","Second",1,200,100,31,{}}).ok);
    assert(!rollback.add_batch({"DIMMER","Duplicate channel",1,300,100,32,{}}).ok);
    // Channel ID and DMX destination are independent, including U2.
    PatchTable logical;
    assert(logical.add_batch({"DIMMER","Logical",1,0,700,535,{}}).ok);
    assert(logical.find_authored_channel_id(700)->universe==2);
    assert(logical.find_authored_channel_id(700)->address==23);
    assert(!logical.find_authored_channel_id(23));
    PatchEntry conflicting{8,1,20,1};conflicting.channel_id=700;
    assert(!logical.set(conflicting));
    // Exact boundary transition, not implicit wrapping of a fixture.
    PatchTable crossing;
    assert(crossing.add_batch({"WASH","Boundary",2,1,0,508,{}}).ok);
    assert(crossing.find(1)->address==508&&crossing.find(2)->universe==2&&crossing.find(2)->address==1);
    // Imported profile min footprint + explicit reserved unknown tail preserved.
    FixtureProfile imported;imported.imported=true;imported.name="XML:SYNTH|GAP|1";
    imported.slots={{"dim",2},{"colorrgb1",4}};
    assert(register_fixture_profiles({imported}).ok);
    PatchTable custom;
    assert(custom.add_batch({imported.name,"Imported",2,10,20,20,7}).ok);
    assert(custom.find(10)->footprint==7&&custom.find(11)->address==27);
    auto bytes=percent_to_dmx_patched({{10,50}},custom,1,{});
    assert(bytes[21]==128&&bytes[25]==0);
    std::puts("batch wizard: transactional IDs, numbering, addresses and physical frames pass");
}

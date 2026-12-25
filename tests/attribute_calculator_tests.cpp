#include "gma2port/attribute_calculator.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;

FixtureProfile profile(std::string name,int width,std::uint32_t lo,std::uint32_t hi) {
    FixtureProfile p;
    p.name=std::move(name); p.imported=true;
    AttributeSlot slot{"gobo1",0};
    slot.is_16bit=width>8;
    if (width>8) slot.fine_offset=2;
    if (width>16) slot.ultra_offset=4;
    FixtureChannelFunction f;
    f.index=3; f.name="Static"; f.attribute="GOBO1"; f.subattribute="GOBO1";
    f.has_dmx=true; f.min_dmx_24=0; f.max_dmx_24=8388607;
    f.sets={{7,"Test aperture",lo,hi}};
    FixtureChannelFunction spin;
    spin.index=4; spin.name="Rotate"; spin.attribute="GOBO1"; spin.subattribute="GOBO1_ROT";
    spin.has_dmx=true; spin.min_dmx_24=8388608; spin.max_dmx_24=16777215;
    spin.sets={{9,"Test rotate",slot.native_max()/2+1,slot.native_max()}};
    slot.semantics.functions={f,spin};
    p.slots={slot};
    return p;
}
void select(Programmer& pr,const PatchTable& patch,std::initializer_list<int> ids,ObjectKind kind=ObjectKind::Fixture) {
    Command c; c.kind=CommandKind::Select; c.target.kind=kind;
    for(int id:ids) c.target.ranges.push_back({id,id});
    assert(pr.apply(c,&patch).ok);
}
int main() {
    auto a=profile("Calculator Synthetic A",8,31,33);
    auto b=profile("Calculator Synthetic B",24,0x123456,0x123456);
    auto c=profile("Calculator Synthetic Missing",16,1,1);
    c.slots[0].semantics.functions[0].sets[0].name="Other";
    auto d=profile("Calculator Synthetic Ambiguous",8,31,33);
    d.slots[0].semantics.functions[0].sets.push_back({8,"Overlapping",32,34});
    assert(register_fixture_profiles({a,b,c,d}).ok);
    PatchTable patch;
    assert(patch.set({1,1,1,a.footprint()})); patch.set_type(1,a.name);
    assert(patch.set({2,1,10,b.footprint()})); patch.set_type(2,b.name);
    assert(patch.set({3,1,20,c.footprint()})); patch.set_type(3,c.name);
    assert(patch.set({4,1,30,d.footprint()})); patch.set_type(4,d.name);
    Programmer pr;
    assert(named_attribute_calculator(patch,pr,"gobo1").choices.empty());
    select(pr,patch,{2,1});
    auto m=named_attribute_calculator(patch,pr,"GOBO1");
    assert(m.choices.size()==2);
    auto row=static_cast<std::size_t>(std::find_if(m.choices.begin(),m.choices.end(),[](const auto& x){return x.key.set_name=="Test aperture";})-m.choices.begin());
    assert(row<m.choices.size() && m.choices[row].applicable);
    assert(m.choices[row].ranges[0].chosen_raw==0x123456);
    assert(m.choices[row].ranges[1].chosen_raw==32);
    assert(apply_named_attribute_choice(pr,patch,m,row).ok);
    assert((pr.selection()==std::vector<int>{2,1}));
    auto frame=percent_to_dmx_patched(pr.raw_values(),patch,1,pr.attributes());
    assert(frame[0]==32);
    assert(frame[9]==0x12 && frame[11]==0x34 && frame[13]==0x56);
    const auto old=pr.attributes();
    select(pr,patch,{2,3});
    assert(!apply_named_attribute_choice(pr,patch,m,row).ok && pr.attributes()==old);
    auto partial=named_attribute_calculator(patch,pr,"gobo1");
    for(std::size_t i=0;i<partial.choices.size();++i)
        if(partial.choices[i].key.set_name=="Test aperture"){
            assert(!partial.choices[i].applicable);
            assert(!apply_named_attribute_choice(pr,patch,partial,i).ok);
        }
    select(pr,patch,{4});
    auto ambiguous=named_attribute_calculator(patch,pr,"gobo1");
    for(const auto& option:ambiguous.choices)
        if(option.key.function_name=="Static") assert(!option.applicable);
    select(pr,patch,{1},ObjectKind::Channel);
    assert(named_attribute_calculator(patch,pr,"gobo1").choices.empty());
    select(pr,patch,{2,1});
    patch.set_type(2,c.name);
    assert(!apply_named_attribute_choice(pr,patch,m,row).ok && pr.attributes()==old);
    std::cout<<"Named attribute calculator tests passed\n";
}

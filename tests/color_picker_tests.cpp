#include "gma2port/color_picker_ui.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
FixtureProfile profile(const std::string& name,bool subtractive,bool physical=true) {
    FixtureProfile p;p.name=name;p.imported=true;p.slots.push_back({"dim",0});
    for(int i=0;i<3;++i){
        AttributeSlot s{"colorrgb"+std::to_string(i+1),static_cast<std::uint16_t>(i+1)};
        FixtureChannelFunction f;f.index=0;f.has_dmx=true;f.max_dmx_24=16777215;
        f.has_physical=physical;
        if(physical){f.physical_from=subtractive?1:0;f.physical_to=subtractive?0:1;}
        s.semantics.functions.push_back(f);
        p.slots.push_back(s);
    }
    return p;
}
void select(Programmer& pr,const PatchTable& patch,std::initializer_list<int> ids,ObjectKind kind=ObjectKind::Fixture){
    Command c;c.kind=CommandKind::Select;c.target.kind=kind;
    for(int id:ids)c.target.ranges.push_back({id,id});
    assert(pr.apply(c,&patch).ok);
}
int main(){
    assert((color_picker_from_hsb({0,1,1})==ColorPickerRgb{1,0,0}));
    assert((color_picker_from_hsb({120,1,1})==ColorPickerRgb{0,1,0}));
    assert((color_picker_from_hsb({240,1,1})==ColorPickerRgb{0,0,1}));
    assert((color_picker_from_hsb({360,1,1})==ColorPickerRgb{1,0,0}));
    assert((color_picker_from_hsb({300,0,0.5})==ColorPickerRgb{0.5,0.5,0.5}));
    assert((color_picker_to_hsb({0,0,1})==ColorPickerHsb{240,1,1}));
    assert((color_picker_from_cmy({0,1,1})==ColorPickerRgb{1,0,0}));
    assert((color_picker_to_cmy({0.5,0.25,1})==ColorPickerCmy{0.5,0.75,0}));
    assert(!color_picker_from_hsb({361,1,1})&&!color_picker_from_hsb({0,NAN,1}));
    const ColorPickerHsb seed{0,0,1};
    const auto rgb1=picker_fader_edit(seed,PickerFaderSpace::Rgb,0,0);
    assert((rgb1&&color_picker_from_hsb(*rgb1)==ColorPickerRgb{0,1,1}));
    const auto cmy1=picker_fader_edit(*rgb1,PickerFaderSpace::Cmy,1,.75);
    assert(cmy1);
    const auto rgb2=color_picker_from_hsb(*cmy1);
    assert(rgb2&&std::abs(rgb2->red)<1e-12&&std::abs(rgb2->green-.25)<1e-12&&std::abs(rgb2->blue-1)<1e-12);
    const auto hsb1=picker_fader_edit(*cmy1,PickerFaderSpace::Hsb,2,.5);
    assert(hsb1&&hsb1->brightness==.5);
    assert(!picker_fader_edit(seed,PickerFaderSpace::Rgb,3,.5)&&!picker_fader_edit(seed,PickerFaderSpace::Cmy,0,NAN));
    const auto lay=color_picker_layout({0,26,742,752});
    for(std::size_t i=0;i<3;++i){
        const auto q=lay.faders[i];
        assert(!q.empty()&&picker_fraction(q.y,q.y,q.h)==0&&picker_fraction(q.y+q.h-1,q.y,q.h)==1);
    }

    auto rgb=profile("Synthetic picker RGB",false),cmy=profile("Synthetic picker CMY",true),
         unknown=profile("Synthetic picker unknown",false,false);
    auto literal=profile("Synthetic picker literal",false);
    literal.slots[1]={"cyan",1};literal.slots[2]={"magenta",2};literal.slots[3]={"yellow",3};
    auto mixed=profile("Synthetic picker mixed",false);
    mixed.slots[1].semantics.functions[0].physical_from=1;
    mixed.slots[1].semantics.functions[0].physical_to=0;
    assert(register_fixture_profiles({rgb,cmy,unknown,literal,mixed}).ok);
    PatchTable patch;
    assert(patch.set({1,1,1,4}));patch.set_type(1,rgb.name);
    assert(patch.set({2,1,10,4}));patch.set_type(2,cmy.name);
    assert(patch.set({3,1,20,4}));patch.set_type(3,unknown.name);
    assert(patch.set({4,1,30,4}));patch.set_type(4,"RGBW");
    assert(patch.set({5,1,40,4}));patch.set_type(5,literal.name);
    assert(patch.set({6,1,50,4}));patch.set_type(6,mixed.name);
    Programmer pr;
    select(pr,patch,{4,2,1,5});
    auto snapshot=color_picker_selection(patch,pr);
    assert(snapshot.applicable&&snapshot.targets.size()==4);
    assert(snapshot.targets[0].neutral_additive==std::vector<std::string>{"white"});
    assert(snapshot.targets[1].mix==ColorPickerMix::Cmy);
    // Primary color mode neutralizes existing RGBW white but not DIM or unrelated attributes.
    Command white;white.kind=CommandKind::SetAt;white.target.kind=ObjectKind::Fixture;
    white.target.ranges={{4,4}};white.attribute="white";white.at={AtMode::Full,100};
    assert(pr.apply(white,&patch).ok);
    select(pr,patch,{4,2,1,5});
    assert(apply_color_picker_rgb(pr,patch,snapshot,{1,0.25,0}).ok);
    assert((pr.selection()==std::vector<int>{4,2,1,5})&&pr.raw_values().empty());
    auto frame=percent_to_dmx_patched(pr.raw_values(),patch,1,pr.attributes());
    assert(frame[0]==0&&frame[1]==255&&frame[2]==64&&frame[3]==0);
    assert(frame[9]==0&&frame[10]==0&&frame[11]==191&&frame[12]==255);
    assert(frame[29]==255&&frame[30]==64&&frame[31]==0&&frame[32]==0);
    assert(frame[40]==0&&frame[41]==191&&frame[42]==255);
    const auto old=pr.attributes();
    assert(!apply_color_picker_rgb(pr,patch,snapshot,{NAN,0,0}).ok&&pr.attributes()==old);
    select(pr,patch,{1,3});
    assert(!color_picker_selection(patch,pr).applicable);
    assert(!apply_color_picker_rgb(pr,patch,snapshot,{0,0,0}).ok&&pr.attributes()==old);
    select(pr,patch,{6});
    assert(!color_picker_selection(patch,pr).applicable);
    select(pr,patch,{1},ObjectKind::Channel);
    assert(!color_picker_selection(patch,pr).applicable);
    select(pr,patch,{4,2,1,5});
    patch.set_type(2,unknown.name);
    assert(!apply_color_picker_rgb(pr,patch,snapshot,{0,0,0}).ok&&pr.attributes()==old);
    std::cout<<"Color picker tests passed\n";
}

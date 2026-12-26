#include "gma2port/smart_window.hpp"
#include <cassert>
#include <iostream>

using namespace gma2port;
namespace {
FixtureProfile profile(std::string name,int width,std::uint32_t lo,std::uint32_t hi,
                       std::string set_name="Test aperture"){
    FixtureProfile p;p.name=std::move(name);p.imported=true;
    AttributeSlot slot{"gobo1",0};
    slot.is_16bit=width>8;if(width>8)slot.fine_offset=2;if(width>16)slot.ultra_offset=4;
    slot.semantics.feature="Gobo1";slot.semantics.preset="Gobo";
    FixtureChannelFunction f;f.index=3;f.name="Static";f.attribute="GOBO1";f.subattribute="GOBO1";
    f.feature="Gobo1";f.preset="Gobo";f.has_dmx=true;f.min_dmx_24=0;f.max_dmx_24=8388607;
    f.sets={{7,std::move(set_name),lo,hi}};
    FixtureChannelFunction spin=f;spin.index=4;spin.name="Rotate";spin.subattribute="GOBO1_ROT";
    spin.min_dmx_24=8388608;spin.max_dmx_24=16777215;
    spin.sets={{9,"Test rotate",slot.native_max()/2+1,slot.native_max()}};
    slot.semantics.functions={f,spin};
    AttributeSlot second{"gobo2",5};second.semantics.feature="Gobo2";second.semantics.preset="Gobo";
    FixtureChannelFunction wheel;wheel.index=1;wheel.name="Other wheel";wheel.attribute="GOBO2";
    wheel.subattribute="GOBO2";wheel.feature="Gobo2";wheel.preset="Gobo";
    wheel.sets={{0,"Test second wheel",70,70}};second.semantics.functions={wheel};
    p.slots={slot,second};return p;
}
void select(Programmer& pr,const PatchTable& patch,std::initializer_list<int> ids,ObjectKind kind=ObjectKind::Fixture){
    Command c;c.kind=CommandKind::Select;c.target.kind=kind;for(int id:ids)c.target.ranges.push_back({id,id});
    assert(pr.apply(c,&patch).ok);
}
void patch(Console& c,const FixtureProfile& p,int fixture,int address){
    assert(c.patch().set({fixture,1,static_cast<std::uint16_t>(address),p.footprint()}));c.patch().set_type(fixture,p.name);
}
SmartWindowAction click(Console& c,Programmer& p,SmartWindowState& state,Rect frame,Rect r,SmartPending pending=SmartPending::None,int button=1){
    assert(!r.empty());return smart_window_click(c,p,state,frame,2,r.x+r.w/2,r.y+r.h/2,button,pending);
}
void exact_actions(){
    auto a=profile("Smart Synthetic A",8,31,33);
    auto b=profile("Smart Synthetic B",24,0x123456,0x123456);
    auto missing=profile("Smart Synthetic Missing",16,1,1,"Different set");
    auto ambiguous=profile("Smart Synthetic Ambiguous",8,31,33);
    ambiguous.slots[0].semantics.functions[0].sets.push_back({8,"Overlapping",32,34});
    assert(register_fixture_profiles({a,b,missing,ambiguous}).ok);
    Console c;Programmer p;
    patch(c,a,1,1);patch(c,b,2,20);patch(c,missing,3,40);patch(c,ambiguous,4,60);
    SmartWindowState state;const Rect frame{10,12,600,300};
    assert(state.settings.valid());
    assert(smart_window_model(c,p,state.settings,2).tiles.empty());
    select(p,c.patch(),{2,1});
    auto m=smart_window_model(c,p,state.settings,2);
    assert(m.features==std::vector<std::string>({"Gobo1","Gobo2"}));
    assert(m.chosen&&m.chosen->attribute=="GOBO1"&&m.chosen->subattribute=="GOBO1");
    assert(m.attributes.size()==2&&m.tiles.size()==1&&m.tiles[0].label=="Test aperture"&&m.tiles[0].applicable);
    assert(!m.tiles[0].staged&&m.tiles[0].index_label=="F3 / S7");
    assert(smart_window_model(c,p,state.settings,3).tiles.empty());
    auto l=smart_window_layout(frame,m,state);
    assert(put_filter(c.selection_pools(),12,"Dimmer only",{AttributeMembership{false,{},{"dim"}},1u}).ok);
    assert(select_filter(c.selection_pools(),c.selection_pool_state(),12).ok);
    const auto filtered_before=p.output_attributes();
    const auto denied=click(c,p,state,frame,l.tiles[0]);
    assert(!denied.ok&&p.output_attributes()==filtered_before&&c.selection_pool_state().selected_filter==12);
    assert(select_filter(c.selection_pools(),c.selection_pool_state(),1).ok);
    assert(click(c,p,state,frame,l.tiles[0]).ok);
    assert((p.selection()==std::vector<int>{2,1}));
    c.tick(0,false);auto bytes=c.dmx_frame(1);
    assert(bytes[0]==32&&bytes[19]==0x12&&bytes[21]==0x34&&bytes[23]==0x56);
    m=smart_window_model(c,p,state.settings,2);assert(m.tiles[0].staged);
    auto before=p.output_attributes();l=smart_window_layout(frame,m,state);
    assert(!click(c,p,state,frame,l.tiles[0],SmartPending::Store).ok&&p.output_attributes()==before);
    assert(!click(c,p,state,frame,l.empty_tile,SmartPending::Store).ok&&p.output_attributes()==before);
    assert(*find_profile(a.name)==a); // no global fixture type edit
    assert(click(c,p,state,frame,l.attributes[1]).ok);
    auto rotate=smart_window_model(c,p,state.settings,2);
    assert(rotate.chosen->subattribute=="GOBO1_ROT"&&rotate.tiles.size()==1&&rotate.tiles[0].label=="Test rotate");
    l=smart_window_layout(frame,rotate,state);assert(click(c,p,state,frame,l.tiles[0]).ok);
    assert(smart_window_model(c,p,state.settings,2).tiles[0].staged);
    l=smart_window_layout(frame,rotate,state);assert(click(c,p,state,frame,l.features[1]).ok);
    auto other=smart_window_model(c,p,state.settings,2);
    assert(other.chosen->feature=="Gobo2"&&other.chosen->attribute=="GOBO2"&&other.tiles[0].label=="Test second wheel");
    l=smart_window_layout(frame,other,state);assert(click(c,p,state,frame,l.tiles[0]).ok);
    c.tick(.1,false);bytes=c.dmx_frame(1);assert(bytes[5]==70&&bytes[24]==70&&c.frames_sent()==0);
    // Stale shared mapping and mixed fixture selection are refused, never
    // partial output or guessed mapping with the same English set labels.
    select(p,c.patch(),{2,3});
    before=p.output_attributes();assert(!apply_smart_tile(c,p,m,0).ok&&p.output_attributes()==before);
    state.settings.preferred=*m.chosen;auto mix=smart_window_model(c,p,state.settings,2);
    const auto row=std::find_if(mix.tiles.begin(),mix.tiles.end(),[](const auto& t){return t.label=="Test aperture";});
    assert(row!=mix.tiles.end()&&!row->applicable);
    const auto index=static_cast<std::size_t>(row-mix.tiles.begin());
    assert(!apply_smart_tile(c,p,mix,index).ok&&p.output_attributes()==before);
    select(p,c.patch(),{4});auto overlap=smart_window_model(c,p,state.settings,2);
    assert(overlap.tiles.size()==2&&std::none_of(overlap.tiles.begin(),overlap.tiles.end(),[](const auto& t){return t.applicable;}));
    assert(!apply_smart_tile(c,p,overlap,0).ok&&p.output_attributes()==before);
    select(p,c.patch(),{1},ObjectKind::Channel);
    assert(smart_window_model(c,p,state.settings,2).tiles.empty());
    std::cout<<"ok: exact declared features/subattributes/sets, real 8/24-bit DMX values, all-selected transactional refusal and staged matching\n";
}
void scrolling_and_options(){
    FixtureProfile ptype;ptype.name="Smart Synthetic Scrolling";ptype.imported=true;
    AttributeSlot slot{"gobo1",0};slot.semantics.feature="Gobo1";slot.semantics.preset="Gobo";
    FixtureChannelFunction f;f.index=0;f.name="Synthetic list";f.attribute=f.subattribute="GOBO1";
    f.feature="Gobo1";f.preset="Gobo";for(int i=0;i<80;++i)f.sets.push_back({i,"Set "+std::to_string(i),static_cast<std::uint32_t>(i),static_cast<std::uint32_t>(i)});
    slot.semantics.functions={f};ptype.slots={slot};assert(register_fixture_profiles({ptype}).ok);
    Console c;Programmer p;patch(c,ptype,1,1);select(p,c.patch(),{1});
    SmartWindowState state;const Rect frame{3,5,350,230};
    auto m=smart_window_model(c,p,state.settings,2);assert(m.tiles.size()==80);
    auto l=smart_window_layout(frame,m,state);
    assert(l.tile_visible<m.tiles.size()&&!l.tile_down.empty());
    assert(click(c,p,state,frame,l.tile_down).ok&&state.tile_first>0);
    auto after=smart_window_layout(frame,m,state);assert(after.tile_first>l.tile_first);
    const auto clicked=m.calculator.choices[m.tiles[after.tile_first].calculator_row].ranges.front().chosen_raw;
    assert(click(c,p,state,frame,after.tiles[0]).ok);c.tick(0,false);
    assert(clicked&&c.dmx_frame(1)[0]==*clicked);
    l=smart_window_layout(frame,m,state);
    assert(click(c,p,state,frame,l.options).ok&&state.menu==SmartMenu::Options);
    l=smart_window_layout(frame,m,state);
    assert(click(c,p,state,frame,l.menu_symbols).ok&&state.menu==SmartMenu::Symbols);
    l=smart_window_layout(frame,m,state);
    assert(click(c,p,state,frame,l.symbol_choices[2]).ok&&state.settings.symbols==SmartSymbols::Big);
    l=smart_window_layout(frame,m,state);
    assert(click(c,p,state,frame,l.menu_close).ok&&state.menu==SmartMenu::Closed);
    const auto settings=state.settings;
    smart_window_cancel_transient(state);assert(state.settings==settings&&state.tile_first==0);
    l=smart_window_layout(frame,m,state);assert(click(c,p,state,frame,l.options).ok);
    l=smart_window_layout(frame,m,state);const auto remove=click(c,p,state,frame,l.menu_delete);
    assert(remove.ok&&remove.delete_window&&state.menu==SmartMenu::Closed&&c.patch().size()==1);
    Theme theme;
    for(Rect rect:{Rect{10,12,600,300},Rect{7,9,180,90},Rect{2,3,45,36}})for(auto menu:{SmartMenu::Closed,SmartMenu::Options,SmartMenu::Symbols}){
        state.menu=menu;Surface s(rect.w+30,rect.h+30);s.clear(0x123456);
        render_smart_window(s,theme,rect,c,p,state,2);
        for(int y=0;y<s.height();++y)for(int x=0;x<s.width();++x)if(!rect.contains(x,y))assert(s.at(x,y)==0x123456);
        assert(!smart_window_click(c,p,state,rect,2,0,0,1).consumed);
    }
    std::cout<<"ok: bounded scrolling with actual named set application, independent settings, options/delete request and clipped rendering\n";
}
}
int main(){exact_actions();scrolling_and_options();std::cout<<"all Smart window tests passed\n";}

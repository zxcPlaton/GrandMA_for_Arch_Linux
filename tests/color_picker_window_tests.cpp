#include "gma2port/color_picker_window.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace gma2port;
namespace {
Console::Result run(Console& console,Programmer& pr,const std::string& line){
    const auto command=parse_command(line);
    static_cast<void>(pr.apply(command,&console.patch()));
    return console.apply(command,pr);
}
ColorWindowAction point(Console& c,Programmer& p,ColorWindowState& st,Rect frame,Rect r,int button=1){
    assert(!r.empty());return color_picker_window_click(c,p,st,frame,r.x+r.w/2,r.y+r.h/2,button);
}
void set_page(Console& c,Programmer& p,ColorWindowState& st,Rect frame,ColorWindowPage page){
    auto l=color_window_layout(frame,st);assert(point(c,p,st,frame,l.page).ok);
    l=color_window_layout(frame,st);
    assert(point(c,p,st,frame,l.menu_items[static_cast<std::size_t>(page)]).ok);
    assert(st.settings.page==page);
}
void close_drag(ColorWindowState& state){color_picker_window_release(state);}
bool near(double a,double b){return std::abs(a-b)<1.e-6;}
}
int main(){
    Console c;Programmer p;
    assert(run(c,p,"Patch Fixture 1 At Universe 1 Address 1 Type RGBW").ok);
    assert(run(c,p,"Patch Fixture 2 At Universe 1 Address 20 Type Dimmer").ok);
    assert(run(c,p,"Fixture 1").ok);
    const Rect frame{10,12,600,260};
    ColorWindowState state;auto model=color_window_model(c,p);
    assert(!color_picker_linked_encoders(c,p,state));
    state.settings.linked=ColorWindowLink::Hsb;
    auto linked=color_picker_linked_encoders(c,p,state);
    assert(linked&&(*linked)[0].available&&!(*linked)[0].normalized&&(*linked)[0].value_text=="--");
    assert(!(*linked)[3].available&&std::string((*linked)[3].attribute).empty());
    state.settings.linked=ColorWindowLink::None;
    assert(model.primary.applicable&&!model.uniform&&model.raw.size()==4);
    for(const auto& r:model.raw)assert(r.writable&&r.targets.size()==1&&r.targets[0].fixture==1);
    auto l=color_window_layout(frame,state);
    // Click actual hue 120 with saturation 100%, canonical picker writes
    // declared R/G/B and neutralizes White; no Dimmer or unrelated channels.
    assert(color_picker_window_click(c,p,state,frame,l.palette.x+(l.palette.w-1)/3,l.palette.y,1).ok);
    close_drag(state);
    model=color_window_model(c,p);assert(model.uniform&&near(model.uniform->saturation,1.));
    const auto values=p.output_attributes();
    assert(values.at({1,"white"})==0.);
    assert(values.at({1,"green"})>98.);
    assert(p.raw_values().empty());
    c.tick(0,false);auto dmx=c.dmx_frame(1);assert(dmx[1]>250&&dmx[3]==0);
    // A real linked physical encoder can set hue on white and subsequently
    // raise saturation, without the model silently losing chosen hue.
    l=color_window_layout(frame,state);
    assert(point(c,p,state,frame,l.linked).ok);
    l=color_window_layout(frame,state);
    assert(point(c,p,state,frame,l.menu_items[1]).ok); // Link HSB
    assert(color_picker_window_encoder_turn(c,p,state,1,-1.).ok); // saturation 0
    assert(color_picker_window_encoder_turn(c,p,state,0,.5).ok); // achromatic hue changes
    linked=color_picker_linked_encoders(c,p,state);
    assert(linked&&(*linked)[0].normalized&&*(*linked)[0].normalized>.80&&
           std::stoi((*linked)[0].value_text)>255&&(*linked)[0].value_text.ends_with(" deg"));
    assert((*linked)[1].normalized==0.&&(*linked)[1].value_text=="0%");
    const auto remembered_hue=(*linked)[0].normalized;
    assert(color_picker_window_encoder_turn(c,p,state,1,1.).ok); // remembered hue
    linked=color_picker_linked_encoders(c,p,state);
    assert(linked&&(*linked)[0].normalized==remembered_hue&&(*linked)[1].value_text=="100%");
    assert(!color_picker_window_encoder_turn(c,p,state,3,1.).consumed);
    assert(color_window_model(c,p).uniform->saturation==1.);
    // The permanent window includes Predefined rods in 12 × 4 (not a fake
    // vendor gel database) and HSB fade fields use the same actual backend.
    set_page(c,p,state,frame,ColorWindowPage::Predefined);l=color_window_layout(frame,state);
    assert(point(c,p,state,frame,l.predefined[6][3]).ok); // 180deg cyan
    model=color_window_model(c,p);assert(model.uniform&&near(model.uniform->hue,180.));
    state.settings.linked=ColorWindowLink::Cmy;
    linked=color_picker_linked_encoders(c,p,state);
    assert(linked&&std::string((*linked)[0].attribute)=="Cyan"&&(*linked)[0].value_text=="100%"&&
           (*linked)[1].value_text=="0%"&&(*linked)[2].value_text=="0%");
    state.settings.linked=ColorWindowLink::Rgb;
    linked=color_picker_linked_encoders(c,p,state);
    assert(linked&&std::string((*linked)[0].attribute)=="Red"&&(*linked)[0].value_text=="0%"&&
           (*linked)[1].value_text=="100%"&&(*linked)[2].value_text=="100%");
    state.settings.linked=ColorWindowLink::Hsb;
    const auto before=p.output_attributes();
    // Raw direct White channel on the declared RGBW profile changes only
    // this actual channel, does not recompute the primary mix.
    set_page(c,p,state,frame,ColorWindowPage::RawFaders);l=color_window_layout(frame,state);
    std::size_t white=0;
    for(;white<model.raw.size();++white)if(model.raw[white].name=="WHITE")break;
    assert(white<model.raw.size());const auto white_track=l.raw_fader(white);
    assert(color_picker_window_click(c,p,state,frame,white_track.x+1,white_track.y,1).ok);
    close_drag(state);
    auto after=p.output_attributes();assert(after.at({1,"white"})==100.);
    for(const auto& [key,v]:before)if(key.second!="white")assert(after.at(key)==v);
    // Mixed selection: HSB refuses rather than selecting unsupported dimmer
    // or pretending RGB. Raw still targets the one explicitly declared White.
    assert(run(c,p,"Fixture 1 Thru 2").ok);model=color_window_model(c,p);
    assert(!model.primary.applicable);
    linked=color_picker_linked_encoders(c,p,state);
    assert(linked&&std::all_of(linked->begin(),linked->end(),[](const auto& e){return !e.available&&!e.normalized&&std::string(e.attribute).empty();}));
    set_page(c,p,state,frame,ColorWindowPage::Hsb);l=color_window_layout(frame,state);
    after=p.output_attributes();assert(!point(c,p,state,frame,l.palette).ok&&p.output_attributes()==after);
    assert(!point(c,p,state,frame,l.q).ok&&p.output_attributes()==after);
    set_page(c,p,state,frame,ColorWindowPage::RawFaders);l=color_window_layout(frame,state);
    assert(color_picker_window_click(c,p,state,frame,l.raw_fader(white).x+1,l.raw_fader(white).y+l.raw_fader(white).h-1,1).ok);
    close_drag(state);assert(p.output_attributes().at({1,"white"})==0.);
    assert((p.selection()==std::vector<int>{1,2})&&!p.raw_values().count(2));
    // Drag from actual primary selection, then switch the programmer to
    // another fixture: stale drag is refused and cannot write new targets.
    assert(run(c,p,"Fixture 1").ok);
    set_page(c,p,state,frame,ColorWindowPage::Faders);l=color_window_layout(frame,state);
    assert(point(c,p,state,frame,l.faders[6]).ok); // actual Red fader
    assert(state.drag.kind==ColorWindowDragKind::Fader);
    assert(run(c,p,"Fixture 2").ok);after=p.output_attributes();
    assert(!color_picker_window_drag(c,p,state,frame,l.faders[6].x,l.faders[6].y).ok);
    assert(p.output_attributes()==after&&state.drag.kind==ColorWindowDragKind::Idle);
    // Unsupported engines and gel catalog are explicit refusals with no
    // mutation; no fabricated native swatch names or invented output.
    assert(run(c,p,"Fixture 1").ok);
    set_page(c,p,state,frame,ColorWindowPage::SwatchBook);l=color_window_layout(frame,state);
    after=p.output_attributes();assert(!point(c,p,state,frame,l.body).ok&&p.output_attributes()==after);
    set_page(c,p,state,frame,ColorWindowPage::Hsb);l=color_window_layout(frame,state);
    assert(point(c,p,state,frame,l.engine).ok);l=color_window_layout(frame,state);
    assert(point(c,p,state,frame,l.menu_items[2]).ok);
    l=color_window_layout(frame,state);assert(!point(c,p,state,frame,l.palette).ok&&p.output_attributes()==after);
    assert(!color_picker_window_encoder_turn(c,p,state,0,.1).ok&&p.output_attributes()==after);
    linked=color_picker_linked_encoders(c,p,state);
    assert(linked&&std::all_of(linked->begin(),linked->end(),[](const auto& e){return !e.available&&!e.normalized;}));
    // All five actual page geometries render within caller-owned frame,
    // small frames remain bounded and every nonempty hit is inside them.
    Theme theme;
    for(int page=0;page<5;++page)for(auto r:{Rect{10,12,600,260},Rect{3,5,170,90},Rect{2,3,45,36}}){
        state.settings.page=static_cast<ColorWindowPage>(page);state.settings.engine=ColorWindowEngine::PreferMix;
        Surface canvas(r.w+30,r.h+40);canvas.clear(0x123456);
        render_color_picker_window(canvas,theme,r,c,p,state);
        assert(canvas.at(r.x+r.w/2,r.y+r.h/2)!=0x123456);
        for(int y=0;y<canvas.height();++y)for(int x=0;x<canvas.width();++x)if(!r.contains(x,y))assert(canvas.at(x,y)==0x123456);
    }
    std::cout<<"PASS permanent Color Picker: real optical mix, linked encoders, declared raw faders, stale-target refusal, explicit catalog/engine limits, bounded paint\n";
}

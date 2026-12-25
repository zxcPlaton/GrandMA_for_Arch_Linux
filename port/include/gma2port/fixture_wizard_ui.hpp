#pragma once
#include "gma2port/surface.hpp"
#include <algorithm>
#include <array>
#include <string_view>
namespace gma2port {
inline constexpr std::array<std::string_view,7> wizard_labels={
    "Fixturetype","Name","Quantity","Fix ID/list","Ch ID/list","Patch Break 1","Footprint"};
struct FixtureWizardLayout {
    Rect box,title,cancel,apply,notice;
    std::array<Rect,7> labels{},fields{};
};
inline FixtureWizardLayout fixture_wizard_layout(Rect host) {
    FixtureWizardLayout l;if(host.w<150||host.h<165)return l;
    const int w=std::min(500,host.w-8),h=std::min(435,host.h-8);
    const int x=host.x+(host.w-w)/2,y=host.y+(host.h-h)/2;
    auto r=[&](int a,int b,int c,int d){return Rect{x+a*w/500,y+b*h/435,c*w/500,d*h/435};};
    l.box={x,y,w,h};l.title=r(0,0,500,30);
    for(int i=0;i<7;++i){l.labels[i]=r(8,38+i*45,150,38);l.fields[i]=r(162,38+i*45,330,38);}
    l.notice=r(8,358,484,22);l.cancel=r(8,382,236,48);l.apply=r(256,382,236,48);
    return l;
}
} // namespace gma2port

#pragma once
#include "gma2port/surface.hpp"
#include <algorithm>
#include <array>
#include <string_view>
namespace gma2port {
inline constexpr std::array<std::string_view,12> attribute_calc_keys={"7","8","9","4","5","6","1","2","3",".","0","<"};
struct AttributeCalculatorLayout {
    Rect box,title,close,value,notice,previous,next,please;
    std::array<Rect,12> keys{},choices{};
};
inline AttributeCalculatorLayout attribute_calculator_layout(Rect host) {
    AttributeCalculatorLayout l;if(host.w<150||host.h<130)return l;
    const int w=std::min(600,host.w-8),h=std::min(325,host.h-8);
    const int x=host.x+(host.w-w)/2,y=host.y+(host.h-h)/2;
    auto r=[&](int a,int b,int c,int d){return Rect{x+a*w/600,y+b*h/325,c*w/600,d*h/325};};
    l.box={x,y,w,h};l.title=r(0,0,545,29);l.close=r(545,0,55,29);l.value=r(8,34,584,28);
    for(int i=0;i<12;++i){
      l.keys[i]=r(8+(i%3)*55,70+(i/3)*45,50,40);
      l.choices[i]=r(182+(i%3)*136,70+(i/3)*45,128,40);
    }
    l.previous=r(182,254,64,28);l.next=r(252,254,64,28);l.please=r(8,254,160,50);
    l.notice=r(182,290,410,28);return l;
}
} // namespace gma2port

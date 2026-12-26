#pragma once
#include "gma2port/surface.hpp"
#include <algorithm>
#include <array>
namespace gma2port {
// Same modal rectangle for rendering and hardware hit exclusion.
inline Rect pool_label_rect(Rect host){
  const int w=std::min(420,host.w-12),h=100;
  if(w<=100||host.h<=h)return {};
  return {host.x+(host.w-w)/2,host.y+(host.h-h)/2,w,h};
}
struct StoreViewLayout {
  Rect box,title,close,name,all,please;
  std::array<Rect,6> screen{};
};
inline StoreViewLayout store_view_layout(Rect host) {
  StoreViewLayout l; if(host.w<120||host.h<130)return l;
  const int w=std::min(298,host.w-8),h=std::min(398,host.h-8);
  const int x=host.x+(host.w-w)/2,y=host.y+(host.h-h)/2;
  auto r=[&](int a,int b,int c,int d){return Rect{x+a*w/298,y+b*h/398,c*w/298,d*h/398};};
  l.box={x,y,w,h};l.title=r(0,0,243,29);l.close=r(243,0,55,29);l.name=r(65,36,225,38);
  // Physical screen arrangement of original Store View dialog.
  l.screen[5]=r(8,90,90,57); l.screen[4]=r(200,90,90,57);
  l.screen[3]=r(8,160,90,57); l.screen[2]=r(104,160,90,57); l.screen[1]=r(200,160,90,57);
  l.screen[0]=r(200,230,90,57);
  l.all=r(8,335,132,52);l.please=r(158,335,132,52);
  return l;
}
} // namespace gma2port

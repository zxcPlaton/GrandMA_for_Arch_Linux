#pragma once
#include "gma2port/color_picker.hpp"
#include "gma2port/surface.hpp"
namespace gma2port {
struct ColorPickerLayout {Rect box,title,close,palette,brightness,preview,notice;};
inline ColorPickerLayout color_picker_layout(Rect area){
    ColorPickerLayout l;
    int w=std::min(500,area.w-16),h=std::min(340,area.h-16);
    if(w<140||h<125)return l;
    l.box={area.x+(area.w-w)/2,area.y+(area.h-h)/2,w,h};
    auto p=l.box;
    l.title={p.x,p.y,w-26,24}; l.close={p.x+w-26,p.y,26,24};
    l.palette={p.x+8,p.y+32,w-80,h-72};
    l.brightness={p.x+w-62,p.y+32,20,h-72};
    l.preview={p.x+w-35,p.y+32,28,h-72};
    l.notice={p.x+8,p.y+h-36,w-16,30};
    return l;
}
inline double picker_fraction(int n,int start,int length){
    return std::clamp(static_cast<double>(n-start)/std::max(1,length-1),0.0,1.0);
}
inline std::uint32_t picker_pixel(ColorPickerRgb rgb){
    return (static_cast<std::uint32_t>(std::lround(255*rgb.red))<<16)|
           (static_cast<std::uint32_t>(std::lround(255*rgb.green))<<8)|
            static_cast<std::uint32_t>(std::lround(255*rgb.blue));
}
inline ColorPickerHsb picker_palette_value(Rect r,int x,int y,double brightness){
    return {360*picker_fraction(x,r.x,r.w),1-picker_fraction(y,r.y,r.h),brightness};
}
}

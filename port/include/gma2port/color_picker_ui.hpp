#pragma once
#include "gma2port/color_picker.hpp"
#include "gma2port/surface.hpp"
namespace gma2port {
enum class PickerFaderSpace { Hsb, Rgb, Cmy };
inline constexpr std::array<const char*,4> picker_mode_names{"Fader","HSB","Swatch Book","Raw Faders"};
inline constexpr std::array<const char*,3> picker_space_names{"HSB","RGB","CMY"};
inline constexpr std::array<std::array<const char*,3>,3> picker_fader_names{{
    {"Hue","Saturation","Brightness"},{"Red","Green","Blue"},{"Cyan","Magenta","Yellow"}
}};
struct ColorPickerLayout {
    Rect box,title,close,palette,brightness,preview,notice;
    std::array<Rect,4> modes{};
    std::array<Rect,3> spaces{},faders{},fader_labels{};
};
inline ColorPickerLayout color_picker_layout(Rect area){
    ColorPickerLayout l;
    int w=std::min(500,area.w-16),h=std::min(340,area.h-16);
    if(w<220||h<185)return l;
    l.box={area.x+(area.w-w)/2,area.y+(area.h-h)/2,w,h};
    auto p=l.box;
    l.title={p.x,p.y,w-26,24}; l.close={p.x+w-26,p.y,26,24};
    const int sidebar=std::min(102,w/3);
    const int right=p.x+w-sidebar;
    l.palette={p.x+8,p.y+32,w-sidebar-42,h-72};
    l.brightness={right-25,p.y+32,20,h-72};
    for(std::size_t i=0;i<l.modes.size();++i)
        l.modes[i]={right+3,p.y+32+static_cast<int>(i)*29,sidebar-9,26};
    l.preview={right+3,p.y+150,sidebar-9,h-190};
    l.notice={p.x+8,p.y+h-36,w-16,30};
    const int col=(w-sidebar-16)/3;
    for(std::size_t i=0;i<3;++i){
        const int x=p.x+8+static_cast<int>(i)*col;
        l.spaces[i]={x,p.y+32,col-5,24};
        l.fader_labels[i]={x,p.y+61,col-5,24};
        l.faders[i]={x+std::max(2,col/4),p.y+90,std::max(8,col/2),h-132};
    }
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
inline std::array<double,3> picker_fader_values(ColorPickerHsb hsb,PickerFaderSpace space){
    if(space==PickerFaderSpace::Hsb)return {hsb.hue/360,hsb.saturation,hsb.brightness};
    const auto rgb=color_picker_from_hsb(hsb).value_or(ColorPickerRgb{});
    if(space==PickerFaderSpace::Rgb)return {rgb.red,rgb.green,rgb.blue};
    const auto cmy=color_picker_to_cmy(rgb).value_or(ColorPickerCmy{});
    return {cmy.cyan,cmy.magenta,cmy.yellow};
}
inline std::optional<ColorPickerHsb> picker_fader_edit(ColorPickerHsb old,PickerFaderSpace space,std::size_t i,double value){
    if(i>2||!ColorPickerRgb::unit(value)||!color_picker_from_hsb(old))return {};
    auto v=picker_fader_values(old,space);v[i]=value;
    if(space==PickerFaderSpace::Hsb)return ColorPickerHsb{v[0]*360,v[1],v[2]};
    std::optional<ColorPickerRgb> rgb=space==PickerFaderSpace::Rgb?
        std::optional<ColorPickerRgb>{ColorPickerRgb{v[0],v[1],v[2]}}:color_picker_from_cmy({v[0],v[1],v[2]});
    if(!rgb)return {};
    auto hsb=color_picker_to_hsb(*rgb);
    if(hsb&&hsb->saturation==0)hsb->hue=old.hue; // keep last requested hue while achromatic
    return hsb;
}
}

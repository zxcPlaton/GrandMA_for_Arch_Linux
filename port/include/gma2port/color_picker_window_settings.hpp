#pragma once
namespace gma2port {
enum class ColorWindowPage { Hsb, SwatchBook, RawFaders, Predefined, Faders };
enum class ColorWindowLink { None, Hsb, Cmy, Rgb };
enum class ColorWindowEngine { PreferMix, MixOnly, WheelOnly };
struct ColorWindowSettings {
    ColorWindowPage page=ColorWindowPage::Hsb;
    ColorWindowLink linked=ColorWindowLink::None;
    ColorWindowEngine engine=ColorWindowEngine::PreferMix;
    bool hide_labels=false;
    bool operator==(const ColorWindowSettings&)const=default;
    [[nodiscard]] bool valid()const {
        return static_cast<int>(page)>=0&&static_cast<int>(page)<=4&&
            static_cast<int>(linked)>=0&&static_cast<int>(linked)<=3&&
            static_cast<int>(engine)>=0&&static_cast<int>(engine)<=2;
    }
};
} // namespace gma2port

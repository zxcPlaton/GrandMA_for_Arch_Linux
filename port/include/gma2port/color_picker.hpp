#pragma once
#include "gma2port/programmer.hpp"
#include <array>
#include <cmath>

namespace gma2port {

// Normalized optical RGB, independent of how each selected fixture represents
// its color. This is a primary-color approximation, not calibrated spectral
// output or the swatch book. Brightness controls the color mixture and never
// automatically sets DIM, shutter, color wheel or other independent channels.
struct ColorPickerRgb {
    double red=0,green=0,blue=0;
    bool operator==(const ColorPickerRgb&) const = default;
    [[nodiscard]] bool valid() const {
        return unit(red)&&unit(green)&&unit(blue);
    }
    static bool unit(double x) { return std::isfinite(x)&&x>=0.0&&x<=1.0; }
};
struct ColorPickerHsb {
    double hue=0,saturation=0,brightness=0; // degrees, normalized fractions
    bool operator==(const ColorPickerHsb&) const = default;
};
struct ColorPickerCmy {
    double cyan=0,magenta=0,yellow=0;
    bool operator==(const ColorPickerCmy&) const = default;
};
inline std::optional<ColorPickerRgb> color_picker_from_hsb(ColorPickerHsb h) {
    if(!std::isfinite(h.hue)||h.hue<0||h.hue>360||
       !ColorPickerRgb::unit(h.saturation)||!ColorPickerRgb::unit(h.brightness))
        return std::nullopt;
    const double hue=h.hue==360?0:h.hue;
    const double c=h.brightness*h.saturation;
    const double x=c*(1-std::abs(std::fmod(hue/60.0,2.0)-1.0));
    const double m=h.brightness-c;
    ColorPickerRgb rgb;
    if(hue<60)rgb={c,x,0};
    else if(hue<120)rgb={x,c,0};
    else if(hue<180)rgb={0,c,x};
    else if(hue<240)rgb={0,x,c};
    else if(hue<300)rgb={x,0,c};
    else rgb={c,0,x};
    return ColorPickerRgb{std::clamp(rgb.red+m,0.0,1.0),
                          std::clamp(rgb.green+m,0.0,1.0),
                          std::clamp(rgb.blue+m,0.0,1.0)};
}
inline std::optional<ColorPickerHsb> color_picker_to_hsb(ColorPickerRgb rgb) {
    if(!rgb.valid())return {};
    const auto hi=std::max({rgb.red,rgb.green,rgb.blue});
    const auto lo=std::min({rgb.red,rgb.green,rgb.blue});
    const double d=hi-lo;
    double hue=0;
    if(d>0){
        if(hi==rgb.red)hue=60*std::fmod((rgb.green-rgb.blue)/d,6.0);
        else if(hi==rgb.green)hue=60*((rgb.blue-rgb.red)/d+2.0);
        else hue=60*((rgb.red-rgb.green)/d+4.0);
        if(hue<0)hue+=360;
    }
    return ColorPickerHsb{hue,hi==0?0:d/hi,hi};
}
inline std::optional<ColorPickerRgb> color_picker_from_cmy(ColorPickerCmy cmy) {
    if(!ColorPickerRgb::unit(cmy.cyan)||!ColorPickerRgb::unit(cmy.magenta)||
       !ColorPickerRgb::unit(cmy.yellow))return {};
    return ColorPickerRgb{1-cmy.cyan,1-cmy.magenta,1-cmy.yellow};
}
inline std::optional<ColorPickerCmy> color_picker_to_cmy(ColorPickerRgb rgb) {
    if(!rgb.valid())return {};
    return ColorPickerCmy{1-rgb.red,1-rgb.green,1-rgb.blue};
}

enum class ColorPickerMix {Rgb,Cmy};
struct ColorPickerTarget {
    int fixture=0;
    std::string profile;
    ColorPickerMix mix=ColorPickerMix::Rgb;
    // Correspond to optical R/G/B, including cyan/magenta/yellow filters
    // for subtractive systems. Each string is the actual canonical slot.
    std::array<std::string,3> attributes;
    // Extra documented additive channels can safely be zeroed in primary
    // mode (e.g. RGBW white), otherwise their mixing is not guessed.
    std::vector<std::string> neutral_additive;
    bool operator==(const ColorPickerTarget&) const = default;
};
struct ColorPickerSelection {
    std::vector<int> fixtures;
    std::vector<ColorPickerTarget> targets;
    bool applicable=false;
    std::string diagnostic;
    bool operator==(const ColorPickerSelection&) const = default;
};
namespace color_picker_detail {
inline std::string uppercase(std::string s){
    for(char& c:s)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
inline const AttributeSlot* slot_of(const FixtureProfile& p,const std::string& exact) {
    for(const auto& slot:p.slots)if(uppercase(slot.name)==exact)return &slot;
    return nullptr;
}
// Manufacturer-independent evidence: MA2 v3.9 Different Fixture Types
// https://help.malighting.com/grandMA2/en/help/key_basic_fixture_type.html
// ColorRGB channels are additive with physical range 0..1, subtractive with
// 1..0. A name ColorRGB1 is NOT evidence by itself of physical additive RGB.
inline std::optional<ColorPickerMix> physical_mix(const AttributeSlot& slot) {
    const auto& fs=slot.semantics.functions;
    if(fs.size()!=1)return {};
    const auto& f=fs.front();
    if(!f.has_physical||(f.has_dmx&&(f.min_dmx_24!=0||f.max_dmx_24!=16777215)))return {};
    // Multiple/discrete channel modes aren't safe continuum controls.
    if(!f.sets.empty())return {};
    if(f.physical_from==0&&f.physical_to==1)return ColorPickerMix::Rgb;
    if(f.physical_from==1&&f.physical_to==0)return ColorPickerMix::Cmy;
    return {};
}
inline bool explicit_continuous(const AttributeSlot& slot) {
    const auto& fs=slot.semantics.functions;
    if(fs.empty())return true;
    if(fs.size()!=1)return false;
    const auto& f=fs.front();
    return f.sets.empty()&&(!f.has_dmx||(f.min_dmx_24==0&&f.max_dmx_24==16777215));
}
inline bool extra_primary_name(const std::string& name){
    // Official v2.8 release notes map ColorRGB4+ to further emitters. Since
    // not every numeric attribute is a supported color, restrict to known
    // additional primary definitions (4..17 plus explicit common names).
    if(name=="WHITE"||name=="AMBER"||name=="UV"||name=="WARMWHITE"||
       name=="COOLWHITE"||name=="ORANGE"||name=="LIME")return true;
    for(int i=4;i<=17;++i)if(name=="COLORRGB"+std::to_string(i))return true;
    return false;
}
inline std::optional<ColorPickerTarget> mapping(const PatchTable& patch,int fixture) {
    const auto* entry=patch.find(fixture);
    const auto* p=find_profile(patch.type_of(fixture));
    if(!entry||!p||entry->footprint<p->footprint())return {};
    // Never mix a declared profile with an unrelated native channel map.
    if(p->imported&&!imported_mapping_valid(patch,fixture))return {};
    if(!p->imported){
        const auto it=patch.channel_attributes().lower_bound({fixture,0});
        if(it!=patch.channel_attributes().end()&&it->first.first==fixture)return {};
    }
    const std::array<std::array<std::string,3>,3> keys{{
         {"RED","GREEN","BLUE"},{"CYAN","MAGENTA","YELLOW"},
         {"COLORRGB1","COLORRGB2","COLORRGB3"}}};
    std::optional<ColorPickerTarget> result;
    for(std::size_t kind=0;kind<keys.size();++kind){
        std::array<const AttributeSlot*,3> slots{};
        for(std::size_t i=0;i<3;++i)slots[i]=slot_of(*p,keys[kind][i]);
        const auto n=std::count_if(slots.begin(),slots.end(),[](auto* s){return s!=nullptr;});
        if(n==0)continue;
        // A second or incomplete triplet is ambiguous configuration, not
        // permission to ignore competing color controls.
        if(n!=3||result)return {};
        ColorPickerTarget target;
        target.fixture=fixture;target.profile=p->name;
        if(kind==2){
            const auto mix=physical_mix(*slots[0]);
            if(!mix||physical_mix(*slots[1])!=mix||physical_mix(*slots[2])!=mix)return {};
            // Existing imported virtual DIM scaling is only correct for
            // additive emitters. Refuse subtractive profiles with that flag.
            if(*mix==ColorPickerMix::Cmy&&p->virtual_dimmer)return {};
            target.mix=*mix;
        }else{
            target.mix=kind==0?ColorPickerMix::Rgb:ColorPickerMix::Cmy;
            if(target.mix==ColorPickerMix::Cmy&&p->virtual_dimmer)return {};
            for(const auto* slot:slots){
                if(!explicit_continuous(*slot))return {};
                // Literal color names identify a conventional increasing
                // emitter/filter; contradictory physical metadata is not
                // an accepted alternative mapping.
                const auto& fs=slot->semantics.functions;
                if(!fs.empty()&&fs.front().has_physical&&
                    (fs.front().physical_from!=0||fs.front().physical_to!=1))return {};
            }
        }
        for(std::size_t i=0;i<3;++i)target.attributes[i]=slots[i]->name;
        result=std::move(target);
    }
    if(!result)return {};
    if(result->mix==ColorPickerMix::Rgb)for(const auto& slot:p->slots){
        const auto name=uppercase(slot.name);
        if(!extra_primary_name(name))continue;
        if((!p->imported&&explicit_continuous(slot))||
           physical_mix(slot)==ColorPickerMix::Rgb||
           (name.rfind("COLORRGB",0)!=0&&explicit_continuous(slot)&&
            (slot.semantics.functions.empty()||!slot.semantics.functions.front().has_physical)))
            result->neutral_additive.push_back(slot.name);
        else return {}; // primary mode cannot neutralize this extra safely
    }
    return result;
}
} // namespace color_picker_detail

inline ColorPickerSelection color_picker_selection(const PatchTable& patch,const Programmer& programmer) {
    ColorPickerSelection result;
    result.fixtures=programmer.selection();
    if(programmer.selection_kind()!=ObjectKind::Fixture||result.fixtures.empty()){
        result.diagnostic="Select fixtures with declared MixColor channels";return result;
    }
    if(result.fixtures.size()>1024){
        result.diagnostic="Color picker selection exceeds 1024 fixtures";return result;
    }
    for(int fixture:result.fixtures){
        if(auto target=color_picker_detail::mapping(patch,fixture))result.targets.push_back(std::move(*target));
        else if(result.diagnostic.empty())
            result.diagnostic="Fixture "+std::to_string(fixture)+": no unambiguous supported primary RGB/CMY mapping";
    }
    result.applicable=result.targets.size()==result.fixtures.size();
    return result;
}

inline Programmer::Result apply_color_picker_rgb(Programmer& programmer,const PatchTable& patch,
                  const ColorPickerSelection& snapshot,ColorPickerRgb rgb){
    if(!rgb.valid())return {false,"Invalid RGB color"};
    if(!snapshot.applicable)return {false,"Color picker is not applicable to all selected fixtures"};
    const auto current=color_picker_selection(patch,programmer);
    if(!current.applicable||current!=snapshot)return {false,"Fixture selection or color mapping changed; reopen picker"};
    auto candidate=programmer;
    const std::array<double,3> values{rgb.red,rgb.green,rgb.blue};
    for(const auto& target:current.targets){
        const auto set=[&](const std::string& attribute,double value){
            Command c;c.kind=CommandKind::SetAt;c.target.kind=ObjectKind::Fixture;
            c.target.ranges.push_back({target.fixture,target.fixture});c.attribute=attribute;
            c.at={AtMode::Absolute,value*100.0};
            return candidate.apply(c,&patch);
        };
        for(std::size_t i=0;i<3;++i){
            const double level=target.mix==ColorPickerMix::Cmy?1-values[i]:values[i];
            if(auto r=set(target.attributes[i],level);!r.ok)return r;
        }
        for(const auto& attr:target.neutral_additive)if(auto r=set(attr,0);!r.ok)return r;
    }
    Command select;select.kind=CommandKind::Select;select.target.kind=ObjectKind::Fixture;
    for(int f:current.fixtures)select.target.ranges.push_back({f,f});
    if(auto r=candidate.apply(select,&patch);!r.ok)return r;
    programmer=std::move(candidate);
    return {true,"Set primary color on "+std::to_string(current.fixtures.size())+" fixture(s)"};
}
} // namespace gma2port

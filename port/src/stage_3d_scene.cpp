#include "gma2port/stage_3d.hpp"
#include "gma2port/console.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <map>
#include <numbers>
#include <set>

namespace gma2port {
namespace {
struct Value { double level; const AttributeSlot* slot=nullptr; };
std::optional<double> read(const std::vector<std::uint8_t>& frame,const PatchEntry& e,int coarse,int fine=-1,int ultra=-1) {
    auto valid=[&](int n){return n>=0 && n<e.footprint && static_cast<std::size_t>(e.address-1+n)<frame.size();};
    if (!valid(coarse) || (fine>=0 && !valid(fine)) || (ultra>=0 && (fine<0 || !valid(ultra)))) return {};
    std::uint32_t raw=frame[static_cast<std::size_t>(e.address-1+coarse)], max=255;
    if(fine>=0){raw=raw*256+frame[static_cast<std::size_t>(e.address-1+fine)];max=65535;}
    if(ultra>=0){raw=raw*256+frame[static_cast<std::size_t>(e.address-1+ultra)];max=16777215;}
    return static_cast<double>(raw)/max;
}
std::optional<Value> parameter(const PatchTable& patch,const PatchEntry& e,const FixtureProfile* profile,
                               const std::vector<std::uint8_t>& frame,const std::string& name,
                               const std::string& alias,bool& ambiguous) {
    if(profile && profile->imported && !imported_mapping_valid(patch,e.fixture)){
        ambiguous=true;return {};
    }
    int off=-1;
    // Inspect only this fixture's contiguous ordered map range.
    const auto& attrs=patch.channel_attributes();
    const auto first=attrs.lower_bound({e.fixture,0});
    const bool native_map=first!=attrs.end() && first->first.first==e.fixture;
    for(auto it=first;it!=attrs.end() && it->first.first==e.fixture;++it){
        const auto& [key,attr]=*it;
        std::string low=attr;
        std::transform(low.begin(),low.end(),low.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(low!=name && (alias.empty() || low!=alias)) continue;
        if(off>=0){ambiguous=true;return {};}
        off=key.second;
    }
    if(off>=0) {
        if(auto v=read(frame,e,off)) return Value{*v};
        ambiguous=true;return {};
    }
    if(native_map || !profile) return {};
    auto canonical=profile->canonical_attribute(name);
    if(!alias.empty()){
        auto alternate=profile->canonical_attribute(alias);
        if(canonical.empty())canonical=alternate;
        else if(!alternate.empty() && alternate!=canonical){ambiguous=true;return {};}
    }
    for(const auto& slot:profile->slots) if(slot.name==canonical){
        int fine=profile->fine_offset_of(canonical);
        if(auto v=read(frame,e,slot.offset,fine,slot.ultra_offset)) return Value{*v,&slot};
        ambiguous=true;return {};
    }
    return {};
}
double angle(const Value& v,double span) {
    // Declared natural ranges in degrees are usable for pan/tilt; otherwise
    // use a clearly approximate conventional centered preview span.
    if(v.slot && v.slot->semantics.functions.size()==1){
        const auto& f=v.slot->semantics.functions.front();
        if(f.has_natural && f.natural_from<f.natural_to &&
            f.natural_from>=-720 && f.natural_to<=720 &&
            (!f.has_dmx || (f.min_dmx_24==0 && f.max_dmx_24==16777215)))
            return f.natural_from+(f.natural_to-f.natural_from)*v.level;
    }
    return (v.level-0.5)*span;
}
}
// Shared effective-light decoder for Stage and the horizontal Fixture Sheet. No output is sent.
Stage3DFixture fixture_light_sample(const PatchTable& patch,const PatchEntry& e,
                                    const std::vector<std::uint8_t>& frame) {
    Stage3DFixture f;
    f.fixture=e.fixture;
    const auto* profile=find_profile(patch.type_of(e.fixture));
    bool ambiguous=false;
    auto get=[&](const std::string& name,const std::string& alias=""){
        return parameter(patch,e,profile,frame,name,alias,ambiguous);
    };
    auto dimmer=resolve_dimmer(patch,e.fixture);
    // Detect duplicate native DIM/DIMMER keys rather than silently fall
    // through to additive output for a fixture with ambiguous intensity.
    (void)get("dim","dimmer");
    auto r=get("red","colorrgb1");
    auto g=get("green","colorrgb2");
    auto b=get("blue","colorrgb3");
    auto w=get("white","colorrgb5");
    auto a=get("amber","colorrgb4");
    const bool colors=r||g||b||w||a;
    auto level=[](const auto& v){return v?v->level:0.0;};
    double red=level(r)+level(w)+level(a),green=level(g)+level(w)+0.5*level(a),blue=level(b)+level(w);
    double peak=std::max({red,green,blue});
    // Hue uses additive mixing, but intensity uses the greatest emitter.
    // Summing red + white would saturate intensity at 50% virtual DIM/GM.
    const double emitter=std::max({level(r),level(g),level(b),level(w),level(a)});
    if(colors){
        auto byte=[&](double v){return static_cast<std::uint32_t>(std::lround(peak>0?255*v/peak:0));};
        f.color=(byte(red)<<16)|(byte(green)<<8)|byte(blue);
        f.approximate=true;
    }
    if(dimmer.kind==DimmerKind::Physical){
        if(auto dim=read(frame,e,dimmer.offset,dimmer.fine_offset,dimmer.ultra_offset)){
            f.light_known=true; f.intensity=static_cast<float>(*dim*(colors?emitter:1.0));
        }
    }else if(dimmer.kind==DimmerKind::Virtual && colors){
        // Effective physical color bytes already include virtual DIM and GM.
        f.light_known=true; f.intensity=static_cast<float>(emitter);
    }else if(colors){
        // Explicit mapped additive channels with no intensity mechanism:
        // their physical bytes are already the light levels.
        f.light_known=true; f.intensity=static_cast<float>(emitter);
    }
    if(ambiguous){f.light_known=false;f.intensity=0;}
    return f;
}
Stage3DScene stage_3d_scene(const Console& console,const std::vector<int>& selected) {
    Stage3DScene scene;
    const auto& patch=console.patch();
    std::map<std::uint16_t,std::vector<std::uint8_t>> frames;
    const std::set<int> selection(selected.begin(),selected.end());
    const auto world=console.programming_world_policy();
    constexpr std::size_t limit=256;
    std::size_t automatic_index=0;
    for(const auto& e:patch.entries()){
        // Reserve stable auto placement indices for all physical fixtures,
        // but never draw/hit a denied or unresolved identity. A restricted
        // attribute World cannot display complete light/position attributes.
        const auto n=automatic_index;
        if(!e.stage_position)++automatic_index;
        if(!world||!world->definition.attributes.all||!world->fixture_visible(e.fixture).value_or(false))continue;
        if(scene.fixtures.size()>=limit){++scene.omitted_count;continue;}
        Stage3DFixture f;
        f.fixture=e.fixture; f.selected=selection.count(e.fixture)!=0;
        f.label=e.name.empty() ? std::to_string(e.fixture_id?e.fixture_id:static_cast<unsigned>(e.fixture)):e.name;
        double yaw=0,pitch=0;
        if(e.stage_position){
            const auto& pos=*e.stage_position;
            f.position={static_cast<float>(pos.x),static_cast<float>(pos.y),static_cast<float>(pos.z)};
            yaw=pos.yaw; pitch=pos.pitch; f.placed=true;
            f.native_position=pos.native_xyz;
            if(f.native_position){++scene.native_count;f.approximate=true;}
        }else{
            ++scene.automatic_count;
            f.position={static_cast<float>(static_cast<int>(n%16)-7)*1.5f,
                        static_cast<float>(n/16)*1.5f,5};
        }
        auto it=frames.find(e.universe);
        if(it==frames.end()) it=frames.emplace(e.universe,console.dmx_frame(e.universe)).first;
        const auto& frame=it->second;
        const auto* profile=find_profile(patch.type_of(e.fixture));
        bool ambiguous=false;
        auto get=[&](const std::string& name,const std::string& alias=""){
            return parameter(patch,e,profile,frame,name,alias,ambiguous);
        };
        const auto light=fixture_light_sample(patch,e,frame);
        f.color=light.color;
        f.intensity=light.intensity;
        f.light_known=light.light_known;
        f.approximate=f.approximate||light.approximate;
        if(auto pan=get("pan")){yaw+=angle(*pan,540);f.approximate=true;}
        if(auto tilt=get("tilt")){pitch+=angle(*tilt,270);f.approximate=true;}
        const double az=yaw*std::numbers::pi/180.0, el=pitch*std::numbers::pi/180.0;
        f.direction={static_cast<float>(std::sin(az)*std::sin(el)),
                     static_cast<float>(std::cos(az)*std::sin(el)),static_cast<float>(-std::cos(el))};
        if(ambiguous){f.light_known=false;f.intensity=0;}
        if(!f.light_known)++scene.unresolved_count;
        scene.fixtures.push_back(std::move(f));
    }
    return scene;
}
}

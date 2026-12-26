#pragma once
#include "gma2/container.hpp"
#include "gma2/record.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>

namespace gma2port {
struct NativeLayoutWidgetSettings {
    enum class Link { Unavailable,Selected,Fixed,UnknownFixed } link=Link::Unavailable;
    // Exact class237 60-byte payload numeric words +24..56; do not infer
    // other options from the values merely because they are present.
    std::optional<std::array<std::uint32_t,9>> raw_words;
    std::optional<std::uint32_t> raw_target;
    std::optional<unsigned> fixed_slot; // one-based, only independently measured target
    std::string diagnostic;
};
// Separate optional decoder: the geometry decoder may retain its valid
// widget when these settings are unavailable. Only the exact modern
// 3.9.63.11 controlled Selected versus fixed Layout1 variant is interpreted.
[[nodiscard]] inline NativeLayoutWidgetSettings decode_native_layout_widget_settings(
    const gma2::Container& source,const gma2::RootRecord& widget){
    NativeLayoutWidgetSettings out;
    using Link=NativeLayoutWidgetSettings::Link;
    const auto fail=[&](const char* reason){out.diagnostic=reason;return out;};
    try{
        const auto v=gma2::parse_header(source.bytes);
        if(v.major!=3||v.minor!=9||v.legacy_encoding||v.patch!=63||v.build!=11)
            return fail("Layout widget settings not verified for source version");
        const auto& b=source.bytes;
        const auto read=[&](std::size_t p,std::size_t n,std::size_t limit)->std::optional<std::uint64_t>{
            if(p>limit||limit>b.size()||n>limit-p||n>8)return {};
            std::uint64_t result=0;
            for(std::size_t i=0;i<n;++i)result|=static_cast<std::uint64_t>(std::to_integer<unsigned char>(b[p+i]))<<(8*i);
            return result;
        };
        if(widget.header_offset>widget.payload_offset||widget.payload_offset>widget.end_offset||
           widget.end_offset>b.size()||widget.payload_offset-widget.header_offset!=12||
           widget.class_id!=128||read(widget.header_offset,4,widget.end_offset)!=128||
           read(widget.header_offset+4,8,widget.end_offset)!=widget.end_offset||
           widget.end_offset-widget.payload_offset<96)
            return fail("Invalid or short Layout widget record");
        const auto field=[&](std::size_t off,std::size_t n=4){return read(widget.payload_offset+off,n,widget.end_offset);};
        if(field(24)!=64||field(28)!=0x4c41594fU)return fail("Not a verified LAYO widget");
        if(field(92)!=3)return fail("Layout widget child framing unavailable");
        // Complete counted child block +92: known class237 settings, class61
        // camera and class256 sheet/filter framing. Ignore sibling bodies.
        const std::array<std::uint32_t,3> classes{237,61,256};
        std::size_t p=widget.payload_offset+96,settings_start=0,settings_end=0;
        for(auto c:classes){
            const auto cls=read(p,4,widget.end_offset);
            if(!cls||*cls!=c||widget.end_offset-p<12)return fail("Layout widget child class mismatch");
            const auto end=read(p+4,8,widget.end_offset);
            p+=12;
            if(!end||*end<p||*end>widget.end_offset)return fail("Invalid Layout widget child endpoint");
            if(c==237){settings_start=p;settings_end=static_cast<std::size_t>(*end);}
            p=static_cast<std::size_t>(*end);
        }
        if(p!=widget.end_offset||settings_end-settings_start!=60)
            return fail("Layout widget settings length/endpoint unavailable");
        std::array<std::uint32_t,9> words{};
        for(std::size_t i=0;i<words.size();++i){
            const auto x=read(settings_start+24+i*4,4,settings_end);
            if(!x)return fail("Truncated Layout widget settings");
            words[i]=static_cast<std::uint32_t>(*x);
        }
        out.raw_words=words;out.raw_target=words[3];
        // Paired original control: only +36 varied, from FFFFFFFF to 0.
        // Unknown variation in any measured adjacent field is intentionally
        // not interpreted as the same link semantics.
        constexpr std::array<std::uint32_t,9> measured{24,63536,0,0,191,2,0,0,0};
        for(std::size_t i=0;i<words.size();++i)
            if(i!=3&&words[i]!=measured[i])return fail("Unverified Layout widget settings variant");
        if(words[3]==0xffffffffU){out.link=Link::Selected;return out;}
        if(words[3]==0){out.link=Link::Fixed;out.fixed_slot=1;return out;}
        out.link=Link::UnknownFixed;
        out.diagnostic="Fixed native Layout target is not independently verified";
        return out;
    }catch(const std::exception&){return fail("Unreadable Layout widget settings");}
}
} // namespace gma2port


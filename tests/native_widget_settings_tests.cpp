#include "gma2port/native_widget_settings.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace{
void u(Bytes& b,std::uint64_t n,unsigned count=4){for(unsigned i=0;i<count;++i)b.push_back(std::byte((n>>(i*8))&255U));}
void patch(Bytes& b,std::size_t p,std::uint64_t n,unsigned count=4){for(unsigned i=0;i<count;++i)b.at(p+i)=std::byte((n>>(i*8))&255U);}
void record(Bytes& b,unsigned cls,const Bytes& body){u(b,cls);auto e=b.size();u(b,0,8);b.insert(b.end(),body.begin(),body.end());patch(b,e,b.size(),8);}
gma2::Container widget(std::uint32_t target,std::uint32_t version=0x03093f0b,
                       bool variant=false,bool short_settings=false,bool wrong_child=false,bool trailing=false){
    Bytes b;for(char c:std::string("MA DATA"))b.push_back(std::byte(c));b.push_back(std::byte{0});u(b,version);
    u(b,128);auto end=b.size();u(b,0,8);
    Bytes body(96);patch(body,24,64);patch(body,28,0x4c41594f);patch(body,92,3);
    b.insert(b.end(),body.begin(),body.end());
    Bytes settings(60);
    const std::array<std::uint32_t,9> words{24,63536,0,target,variant?190u:191u,2,0,0,0};
    for(std::size_t i=0;i<words.size();++i)patch(settings,24+i*4,words[i]);
    if(short_settings)settings.pop_back();
    record(b,237,settings);record(b,wrong_child?62:61,Bytes(116));record(b,256,Bytes(284));
    if(trailing)u(b,0);
    patch(b,end,b.size(),8);return {gma2::parse_header(b),std::move(b),false};
}
NativeLayoutWidgetSettings decode(const gma2::Container& c){return decode_native_layout_widget_settings(c,gma2::index_show_roots(c).at(0));}
}
int main(){
    using Link=NativeLayoutWidgetSettings::Link;
    const auto selected=decode(widget(0xffffffffU));
    assert(selected.link==Link::Selected&&selected.raw_words&&selected.raw_target==0xffffffffU&&!selected.fixed_slot&&selected.diagnostic.empty());
    const auto fixed=decode(widget(0));
    assert(fixed.link==Link::Fixed&&fixed.fixed_slot==1&&fixed.raw_target==0&&fixed.raw_words&&fixed.diagnostic.empty());
    for(unsigned i=0;i<9;++i)assert(((*selected.raw_words)[i]!=(*fixed.raw_words)[i])==(i==3));
    const auto other=decode(widget(8));
    assert(other.link==Link::UnknownFixed&&!other.fixed_slot&&other.raw_target==8&&!other.diagnostic.empty());
    const auto variant=decode(widget(0,0x03093f0b,true));
    assert(variant.link==Link::Unavailable&&variant.raw_words&&variant.raw_target==0&&!variant.fixed_slot);
    assert(decode(widget(0,0x03093c26)).link==Link::Unavailable);
    assert(!decode(widget(0,0x03093c26)).raw_words);
    assert(!decode(widget(0,0x03093f0b,false,true)).raw_words);
    assert(!decode(widget(0,0x03093f0b,false,false,true)).raw_words);
    assert(!decode(widget(0,0x03093f0b,false,false,false,true)).raw_words);
    auto malformed=widget(0);auto root=gma2::index_show_roots(malformed).at(0);
    patch(malformed.bytes,root.payload_offset+96+4,root.end_offset+100,8);
    assert(!decode_native_layout_widget_settings(malformed,root).raw_words);
    auto nonlayout=widget(0);auto r=gma2::index_show_roots(nonlayout).at(0);
    patch(nonlayout.bytes,r.payload_offset+28,0x55485220);
    assert(!decode_native_layout_widget_settings(nonlayout,r).fixed_slot);
    std::cout<<"Native Layout widget exact selected/fixed1 framing, opaque data, unknown variant and malformed guard PASS\n";
}


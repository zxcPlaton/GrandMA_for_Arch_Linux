#include "gma2port/native_channel_attributes.hpp"
#include <cassert>
#include <cstdio>
using namespace gma2port;using namespace gma2;
static void word(Container& c,std::size_t p,std::uint32_t v){
    for(unsigned i=0;i<4;++i)c.bytes[p+i]=static_cast<std::byte>((v>>(8*i))&255);
}
static TreeNode record(unsigned cls,std::size_t pos,std::size_t len){return {{cls,pos-12,pos,pos+len},{},true};}
static TreeNode definition(Container& c,std::size_t p,unsigned id,unsigned attribute){
    word(c,p+24,0x34);word(c,p+28,id);word(c,p+32,id);word(c,p+80,attribute);
    return record(38,p,120);
}
static TreeNode channel(Container& c,std::size_t p,unsigned definition_id){
    word(c,p+24,0x20);word(c,p+28,123);word(c,p+32,123);word(c,p+36,definition_id);
    return record(47,p,68);
}
int main(){
    Container c{};c.bytes.resize(2048);
    auto a=definition(c,32,701,22),b=definition(c,200,9,47);
    std::vector<TreeNode> roots={b,a};
    const std::vector<std::string> names={"PAN","unused","DIM"};
    const std::vector<std::uint32_t> ids={47,0xffffffffu,22};
    auto map=native_channel_definitions(c,roots,names,ids);
    assert(map.size()==2 && map.at(701)=="DIM" && map.at(9)=="PAN");
    auto ch=channel(c,400,701);
    assert(native_channel_attribute(c,ch,map)=="DIM");
    word(c,400+36,22);assert(!native_channel_attribute(c,ch,map)); // not class33 ID
    word(c,400+36,0);assert(!native_channel_attribute(c,ch,map)); // not row
    word(c,400+36,9);assert(native_channel_attribute(c,ch,map)=="PAN");
    word(c,400+32,124);assert(!native_channel_attribute(c,ch,map));
    word(c,400+32,123);
    ch.record.end_offset=439;assert(!native_channel_attribute(c,ch,map));
    roots.push_back(definition(c,600,701,22));
    assert(!native_channel_definitions(c,roots,names,ids).count(701));
    roots.pop_back();
    auto duplicate_ids=ids;duplicate_ids[1]=22;
    assert(!native_channel_definitions(c,roots,names,duplicate_ids).count(701));
    roots[1].record.end_offset=32+83;
    assert(!native_channel_definitions(c,roots,names,ids).count(701));
    roots[1]=a;
    word(c,32+32,702);assert(!native_channel_definitions(c,roots,names,ids).count(701));
    word(c,32+32,701);word(c,32+24,0xff);
    assert(!native_channel_definitions(c,roots,names,ids).count(701));
    assert(native_channel_definitions(c,{},names,ids).empty());
    std::puts("native class47 definition IDs -> class38 attribute IDs -> exact class33 IDs: pass");
}

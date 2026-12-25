#include "gma2port/native_stage_positions.hpp"
#include <cassert>
#include <bit>
#include <cstdio>
using namespace gma2port;
using namespace gma2;
static void word(Container& c,std::size_t p,std::uint32_t v){
    for(unsigned i=0;i<4;++i)c.bytes[p+i]=static_cast<std::byte>((v>>(8*i))&255);
}
static void real(Container& c,std::size_t p,float x){word(c,p,std::bit_cast<std::uint32_t>(x));}
static TreeNode node(unsigned cls,std::size_t start,std::size_t length){
    return {{cls,start-12,start,start+length},{},true};
}
static TreeNode position(Container& c,std::size_t p,unsigned id,float x,unsigned name_len=0){
    word(c,p+28,name_len);
    for(unsigned i=0;i<name_len;++i)c.bytes[p+32+i]=std::byte{'X'};
    real(c,p+84+name_len,x);real(c,p+88+name_len,2);real(c,p+92+name_len,3);
    real(c,p+96+name_len,2.5f);word(c,p+116+name_len,id);
    return node(59,p,128+name_len);
}
static void sub(Container& c,std::size_t p,unsigned id){
    word(c,p+28,0x90);word(c,p+32,id);word(c,p+36,id);
}
int main(){
    Container c{};c.bytes.resize(2048);
    auto a=node(45,16,240);
    const auto tail=16+28+4;
    word(c,16+24,4);word(c,tail+64,46);word(c,tail+68,256);sub(c,tail+76,100);
    auto b=node(45,320,240);
    sub(c,420,200);b.children.push_back(node(46,420,80));
    auto p=position(c,640,100,4),q=position(c,800,200,5,7);
    std::vector<TreeNode> roots={a,b,p,q};
    auto found=native_stage_positions(c,roots);
    assert(found.size()==2 && found.at(16).x==4 && found.at(320).x==5);
    assert(found.at(16).native_xyz && found.at(320).yaw==0);
    // Duplicate link records, even with identical coords, are ambiguous.
    auto duplicate=position(c,960,100,4);
    roots.push_back(duplicate);found=native_stage_positions(c,roots);
    assert(found.size()==1 && found.count(320));
    roots.pop_back();
    // Two distinct child subfixtures with identical positions may share proxy.
    sub(c,500,300);roots[1].children.push_back(node(46,500,40));
    roots.push_back(position(c,1120,300,5));
    assert(native_stage_positions(c,roots).size()==2);
    real(c,1120+84,9);assert(native_stage_positions(c,roots).size()==1);
    // A duplicated owner invalidates the link globally.
    word(c,420+32,100);word(c,420+36,100);
    assert(native_stage_positions(c,roots).empty());
    // Endpoint and payload field guards.
    word(c,420+32,200);word(c,420+36,200);
    word(c,tail+68,255);assert(native_stage_positions(c,roots).empty());
    word(c,tail+68,256);roots[2].record.end_offset=640+119;
    assert(native_stage_positions(c,roots).empty());
    std::puts("native position structural links, duplicates, multi-subfixture and truncation pass");
}

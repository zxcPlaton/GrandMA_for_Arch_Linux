#include "gma2port/image_pool.hpp"
#include "gma2port/native_timer_inventory.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <unistd.h>
#include <zlib.h>
using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace {
void big(Bytes&b,std::uint32_t n){for(int i=3;i>=0;--i)b.push_back(std::byte((n>>(i*8))&255U));}
void little(Bytes&b,std::uint64_t n,unsigned count=4){for(unsigned i=0;i<count;++i)b.push_back(std::byte((n>>(i*8))&255U));}
void patch(Bytes&b,std::size_t p,std::uint64_t n,unsigned count=4){for(unsigned i=0;i<count;++i)b.at(p+i)=std::byte((n>>(i*8))&255U);}
void lp(Bytes&b,const std::string&s){little(b,s.size());for(unsigned char c:s)b.push_back(std::byte(c));}
void chunk(Bytes& b,const char* type,const Bytes& payload){
    big(b,static_cast<std::uint32_t>(payload.size()));
    const auto start=b.size();
    for(unsigned i=0;i<4;++i)b.push_back(std::byte(static_cast<unsigned char>(type[i])));
    b.insert(b.end(),payload.begin(),payload.end());
    auto crc=crc32(0L,Z_NULL,0);
    crc=crc32(crc,reinterpret_cast<const Bytef*>(b.data()+start),static_cast<uInt>(payload.size()+4));
    big(b,static_cast<std::uint32_t>(crc));
}
Bytes png(unsigned w,unsigned h,unsigned type,const Bytes& raw,const Bytes& plte={},const Bytes& trns={},
          unsigned depth=8,unsigned interlace=0,bool critical=false,bool trailing=false){
    Bytes b{std::byte{137},std::byte{80},std::byte{78},std::byte{71},std::byte{13},std::byte{10},std::byte{26},std::byte{10}};
    Bytes ih;big(ih,w);big(ih,h);ih.push_back(std::byte(depth));ih.push_back(std::byte(type));ih.push_back(std::byte{0});ih.push_back(std::byte{0});ih.push_back(std::byte(interlace));
    chunk(b,"IHDR",ih);
    if(!plte.empty())chunk(b,"PLTE",plte);
    if(!trns.empty())chunk(b,"tRNS",trns);
    if(critical)chunk(b,"TEST",{});
    // Two actual IDAT chunks exercise consecutive framing. No vendor data.
    uLongf cap=compressBound(static_cast<uLong>(raw.size()));Bytes packed(static_cast<std::size_t>(cap));
    assert(compress2(reinterpret_cast<Bytef*>(packed.data()),&cap,reinterpret_cast<const Bytef*>(raw.data()),static_cast<uLong>(raw.size()),1)==Z_OK);
    packed.resize(static_cast<std::size_t>(cap));
    const auto mid=packed.begin()+static_cast<std::ptrdiff_t>(packed.size()/2);
    chunk(b,"IDAT",Bytes(packed.begin(),mid));chunk(b,"IDAT",Bytes(mid,packed.end()));
    chunk(b,"IEND",{});if(trailing)b.push_back(std::byte{0});return b;
}
Bytes bytes(std::initializer_list<unsigned> in){Bytes b;for(auto v:in)b.push_back(std::byte(v));return b;}
struct Node{unsigned cls=0;Bytes body;std::vector<Node> children;bool counted=false;};
void record(Bytes& b,const Node& n){
    little(b,n.cls);if(!n.cls)return;
    const auto end=b.size();little(b,0,8);b.insert(b.end(),n.body.begin(),n.body.end());
    if(n.counted){little(b,n.children.size());for(const auto& child:n.children)record(b,child);}
    patch(b,end,b.size(),8);
}
gma2::Container make(Node first,std::uint32_t version=0x03093f0b){
    Bytes b;for(char c:std::string("MA DATA"))b.push_back(std::byte(c));b.push_back(std::byte{0});little(b,version);
    record(b,first);return {gma2::parse_header(b),std::move(b),false};
}
Node img(const std::string& name,const Bytes& payload,unsigned w=2,unsigned h=2,bool bad_tail=false){
    Node n{291,Bytes(32),{},false};lp(n.body,name);
    little(n.body,1);little(n.body,w);little(n.body,h);little(n.body,16384);
    n.body.resize(n.body.size()+16384);little(n.body,payload.size());
    n.body.insert(n.body.end(),payload.begin(),payload.end());little(n.body,1111);little(n.body,2222);little(n.body,0);little(n.body,0);little(n.body,bad_tail?1:0);
    return n;
}
Node timer(const std::string& name,bool variant=false,bool valid_tail=true){
    Node n{297,Bytes(24),{},false};
    const std::array<std::uint32_t,16> fields{0,0,36,1,0,0,2,1,2,0,1092616192U,0,0,0,0,0};
    for(auto x:fields)little(n.body,x);
    if(variant)patch(n.body,48,3);
    lp(n.body,name);
    for(auto x:std::array<std::uint32_t,9>{20,0,0,0xffffffffU,0,765432,0,0,valid_tail?0u:1u})little(n.body,x);
    return n;
}
}
int main(){
    // Generated red/green over blue/transparent, two scanline filters: None, Up.
    const Bytes raw=bytes({0,255,0,0,255,0,255,0,255,2,1,0,255,0,0,1,0,1});
    const auto a=png(2,2,6,raw);
    auto decoded=decode_image_png(a);
    assert(decoded.asset&&decoded.asset->width==2&&decoded.asset->height==2);
    const std::vector<std::uint8_t> expected{255,0,0,255,0,255,0,255,0,0,255,255,0,0,0,0};
    assert(decoded.asset->rgba==expected&&decoded.asset->encoded_png==a);
    // Exercise Sub, Average and Paeth plus palette/transparency.
    const auto sub=png(2,1,2,bytes({1,20,40,60,10,20,30}));
    assert(decode_image_png(sub).asset->rgba==(std::vector<std::uint8_t>{20,40,60,255,30,60,90,255}));
    const auto avg=png(2,2,0,bytes({0,10,20,3,25,30}));
    assert(decode_image_png(avg).asset->rgba==(std::vector<std::uint8_t>{10,10,10,255,20,20,20,255,30,30,30,255,55,55,55,255}));
    const auto pa=png(2,2,4,bytes({0,10,100,20,150,4,20,100,10,56}));
    auto paa=decode_image_png(pa);assert(paa.asset);
    assert(paa.asset->rgba==(std::vector<std::uint8_t>{10,10,10,100,20,20,20,150,30,30,30,200,40,40,40,0}));
    const auto indexed=png(2,1,3,bytes({0,0,1}),bytes({12,34,56,255,0,0}),bytes({128}));
    assert(decode_image_png(indexed).asset->rgba==(std::vector<std::uint8_t>{12,34,56,128,255,0,0,255}));
    assert(decode_image_png(png(1,1,0,bytes({0,42}),{},bytes({0,42}))).asset->rgba[3]==0);
    assert(!decode_image_png(png(2,1,3,bytes({0,0,2}),bytes({12,34,56}))).asset);
    auto crc=a;crc.at(20)^=std::byte{1};assert(!decode_image_png(crc).asset);
    auto short_png=a;short_png.pop_back();assert(!decode_image_png(short_png).asset);
    assert(!decode_image_png(png(1,1,6,bytes({0,0,0,0,0}),{}, {},8,1)).asset);
    assert(!decode_image_png(png(5000,1,6,bytes({0,0,0,0,0}))).asset);
    assert(!decode_image_png(png(1,1,6,bytes({5,0,0,0,0}))).asset);
    assert(!decode_image_png(png(1,1,6,bytes({0,0,0,0,0,0}))).asset); // inflated excess
    assert(!decode_image_png(png(1,1,6,bytes({0,0,0,0,0}),{}, {},8,0,true)).asset);
    assert(!decode_image_png(png(1,1,6,bytes({0,0,0,0,0}),{}, {},8,0,false,true)).asset);
    assert(!decode_image_png(bytes({0xff,0xd8,0xff})).asset);

    Node root{290,Bytes(24),{img("Synthetic PNG",a),{},img("Mismatched",a,3,2),img("Bad CRC",crc),img("Variant",a,2,2,true)},true};
    auto native=decode_native_images(make(root));
    assert(native.state==NativeImagePool::State::Ok&&native.decoded==1&&native.unavailable==3&&native.objects.size()==4);
    assert(!native.objects.count(2)&&native.objects.at(1).asset->rgba==expected);
    assert(!native.objects.at(3).asset&&!native.objects.at(4).asset&&!native.objects.at(5).asset);
    assert(decode_native_images(make(root,0x03093c26)).decoded==1);
    assert(decode_native_images(make(root,0x03093f0c)).state==NativeImagePool::State::Unsupported);
    auto trunc=make(root);trunc.bytes.pop_back();
    assert(decode_native_images(trunc).state==NativeImagePool::State::Corrupt);
    ImagePoolStore store;
    assert(store.restore(native.objects,true).ok);
    assert(store.select(1).ok&&store.selected()==1&&!store.erase(1).ok&&!store.copy(1,8).ok);
    assert(store.select(3).ok&&!store.erase(3).ok&&!store.import_png(3,"Overwrite",a).ok);
    assert(store.import_png(2,"Local",a).ok&&store.find(2)->asset->rgba==expected);
    assert(store.copy(2,8).ok&&store.label(8,"Copy").ok&&store.erase(8).ok);
    assert(!store.import_png(9,"Bad",crc).ok&&!store.find(9));
    const auto saved=store.objects();assert(store.restore(saved,true,2).ok&&store.selected()==2&&store.find(2)->asset->rgba==expected);
    // User-selected path only: create a disposable generated PNG, no
    // external source or vendor icon assets. Import validates contents.
    auto name=(std::filesystem::temp_directory_path()/"gma2-image-test-XXXXXX").string();
    std::vector<char> template_path(name.begin(),name.end());template_path.push_back(0);
    const int fd=mkstemp(template_path.data());assert(fd>=0);close(fd);
    const std::filesystem::path path(template_path.data());
    {std::ofstream f(path,std::ios::binary|std::ios::trunc);f.write(reinterpret_cast<const char*>(a.data()),static_cast<std::streamsize>(a.size()));assert(f.good());}
    assert(store.import_file(7,path).ok&&store.find(7)->asset->rgba==expected);
    std::filesystem::remove(path);
    assert(!store.import_file(6,path).ok);

    const Rect body{7,9,404,404};const PoolGridShape shape{4,4};const auto grid=pool_grid_layout(body,shape);
    ImagePoolWindowState st;Theme theme;Surface s(420,420);
    render_image_pool(s,theme,body,store,st,shape);
    const auto r=pool_grid_rect(grid,1); // real local slot2
    assert(store.set_locked(2,true).ok&&!store.label(2,"Denied").ok&&!store.erase(2).ok&&!store.set_locked(1,false).ok);
    render_image_pool(s,theme,body,store,st,shape);
    bool padlock=false;for(int y=r.y+3;y<r.y+15;++y)for(int x=r.x+r.w-12;x<r.x+r.w-2;++x)if(s.data()[static_cast<std::size_t>(y)*420+static_cast<std::size_t>(x)]==0xa83131)padlock=true;
    assert(padlock&&store.set_locked(2,false).ok);
    const auto pixel=s.data()[static_cast<std::size_t>(r.y+17)*420+static_cast<std::size_t>(r.x+r.w/2-15)];
    assert(pixel==0xff0000); // top-left source red, not fabricated icon
    auto [x,y]=std::pair{pool_grid_rect(grid,5).x+8,pool_grid_rect(grid,5).y+8}; // empty slot6
    auto request=image_pool_click(store,st,body,shape,x,y,1,PendingVerb::Store);
    assert(request.consumed&&request.ok&&request.request_import==6&&!store.find(6));
    assert(store.restore({},false).ok&&!store.import_png(1,"Unknown",a).ok);

    Node t{296,Bytes(88),{timer("Stopwatch"),{},timer("Synthetic custom",true),timer("Malformed",false,false)},true};
    patch(t.body,24,36);
    auto ti=decode_native_timer_inventory(make(t));
    assert(ti.state==NativeTimerInventory::State::Ok&&ti.known==1&&ti.unavailable==2);
    assert(ti.objects.at(1).factory_stopwatch&&ti.objects.at(1).name=="Stopwatch"&&!ti.objects.count(2));
    assert(ti.objects.at(3).name=="Synthetic custom"&&!ti.objects.at(3).factory_stopwatch);
    assert(!ti.objects.at(4).factory_stopwatch);
    assert(decode_native_timer_inventory(make(t,0x03093c26)).known==1);
    assert(decode_native_timer_inventory(make(t,0x03093f0c)).state==NativeTimerInventory::State::Unsupported);
    auto bad_factory=t;bad_factory.children[0]=timer("Stopwatch",true);
    assert(decode_native_timer_inventory(make(bad_factory)).known==0);
    auto empty_timer=t;empty_timer.children.clear();assert(decode_native_timer_inventory(make(empty_timer)).objects.empty());
    std::cout<<"Image PNG strict decode/render, sparse native identity, safe explicit import; known factory Timer only PASS\n";
}


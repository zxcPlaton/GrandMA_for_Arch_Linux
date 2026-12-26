#include "gma2port/auxiliary_pools_io.hpp"
#include <cassert>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <vector>
#include <zlib.h>
using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace {
void u(Bytes& b,std::uint64_t v,unsigned n=4){for(unsigned i=0;i<n;++i)b.push_back(std::byte((v>>(i*8))&255U));}
void put(Bytes&b,std::size_t p,std::uint64_t v,unsigned n=4){for(unsigned i=0;i<n;++i)b.at(p+i)=std::byte((v>>(i*8))&255U);}
void be(Bytes&b,std::uint32_t x){for(int i=3;i>=0;--i)b.push_back(std::byte((x>>(i*8))&255U));}
void chunk(Bytes&b,const char* tag,const Bytes& p){be(b,static_cast<std::uint32_t>(p.size()));const auto start=b.size();for(int i=0;i<4;++i)b.push_back(std::byte(static_cast<unsigned char>(tag[i])));b.insert(b.end(),p.begin(),p.end());const auto crc=crc32(0,reinterpret_cast<const Bytef*>(b.data()+start),static_cast<uInt>(p.size()+4));be(b,static_cast<std::uint32_t>(crc));}
Bytes png(){Bytes b{std::byte{137},std::byte{80},std::byte{78},std::byte{71},std::byte{13},std::byte{10},std::byte{26},std::byte{10}};Bytes hdr;be(hdr,1);be(hdr,1);for(auto v:{8,2,0,0,0})hdr.push_back(std::byte(v));chunk(b,"IHDR",hdr);const std::array<unsigned char,4> pixels{0,31,99,123};Bytes packed(50);uLongf n=packed.size();assert(compress2(reinterpret_cast<Bytef*>(packed.data()),&n,pixels.data(),pixels.size(),1)==Z_OK);packed.resize(static_cast<std::size_t>(n));chunk(b,"IDAT",packed);chunk(b,"IEND",{});return b;}
struct Node{unsigned cls=0;Bytes body;std::vector<Node> children;bool counted=false;};
void record(Bytes& b,const Node& r){u(b,r.cls);if(!r.cls)return;const auto e=b.size();u(b,0,8);b.insert(b.end(),r.body.begin(),r.body.end());if(r.counted){u(b,r.children.size());for(const auto& child:r.children)record(b,child);}put(b,e,b.size(),8);}
gma2::Container source(const Node& root,std::uint32_t vers=0x03093f0b){Bytes b;for(char c:std::string("MA DATA"))b.push_back(std::byte(c));b.push_back(std::byte{0});u(b,vers);record(b,root);return {gma2::parse_header(b),std::move(b),false};}
Node timer(bool custom,bool variant=false){Node n{297,Bytes(24),{},false};if(custom){put(n.body,12,10);for(auto x:std::array<std::uint32_t,20>{13,14,15,16,17,18,36,0,0,0,2,1,variant?2u:0u,0,std::bit_cast<std::uint32_t>(37.25f),0,0,0,0,0})u(n.body,x);}else for(auto x:std::array<std::uint32_t,16>{0,0,36,1,0,0,2,1,2,0,1092616192U,0,0,0,0,0})u(n.body,x);const std::string name=custom?"Synthetic countdown":"Stopwatch";u(n.body,name.size());for(unsigned char c:name)n.body.push_back(std::byte(c));for(auto x:std::array<std::uint32_t,9>{20,0,0,0xffffffffu,0,123,0,0,0})u(n.body,x);return n;}
}
int main(){
    const auto png_data=png();const auto pixels=decode_image_png(png_data);assert(pixels.asset&&pixels.asset->rgba==(std::vector<std::uint8_t>{31,99,123,255}));
    AuxiliaryPools pools;assert(pools.images.restore({{1,{1,"Native supplied",true,pixels.asset,{}}},{3,{3,"Unknown native",true,{},"Unavailable image"}}},true,1).ok);
    assert(pools.images.import_png(7,"Local",png_data).ok&&pools.images.select(7).ok);
    assert(!pools.images.set_locked(1,false).ok&&!pools.images.set_locked(3,true).ok);
    assert(pools.images.set_locked(7,true).ok&&pools.images.find(7)->locked&&!pools.images.label(7,"Refused").ok&&!pools.images.erase(7).ok);
    assert(pools.images.copy(7,9).ok&&!pools.images.find(9)->locked&&pools.images.erase(9).ok);
    assert(pools.plugins.restore({{1,{1,"LUA",true,true,{},"Runtime unavailable"}}},true,1).ok);
    std::string script="-- inert fixture test\n";script.append(2048,'x');script+="\nreturn 42\n";assert(pools.plugins.put_local(2,"Local script",script).ok&&pools.plugins.select(2).ok&&!pools.plugins.run(2).ok);
    Node root{296,Bytes(88),{timer(false),{},timer(true),timer(true,true)},true};put(root.body,24,36);
    pools.native_timers=decode_native_timer_inventory(source(root));const auto& t=pools.native_timers;
    assert(t.state==NativeTimerInventory::State::Ok&&t.known==2&&t.unavailable==1&&!t.objects.count(2));
    assert(t.objects.at(1).factory_stopwatch&&t.objects.at(3).settings==std::optional<NativeTimerSettings>({true,false,37.25}));
    assert(!t.objects.at(4).settings&&t.objects.at(4).scalars&&t.objects.at(4).name=="Synthetic countdown");
    for(const auto& [n,o]:t.objects){(void)n;assert(valid_native_timer_object(o));}
    auto modified=t.objects.at(3);modified.settings->countdown_time=55;assert(!valid_native_timer_object(modified));
    assert(decode_native_timer_inventory(source(root,0x03093c26)).known==1); // old custom semantics unverified
    assert(decode_native_timer_inventory(source(root,0x03093f0c)).state==NativeTimerInventory::State::Unsupported);
    std::string error;std::ostringstream out;assert(write_auxiliary_pools(out,pools,error));const auto saved=out.str();
    AuxiliaryPools read;std::istringstream input(saved);assert(read_auxiliary_pools(input,read,error));
    assert(read.images.selected()==7&&read.images.objects().size()==3&&!read.images.find(3)->asset&&read.images.find(1)->asset->rgba==pixels.asset->rgba&&read.images.find(7)->asset->encoded_png==png_data&&read.images.find(7)->locked);
    assert(read.plugins.selected()==2&&read.plugins.objects()==pools.plugins.objects()&&!read.plugins.run(2).ok&&read.native_timers==pools.native_timers);
    std::ostringstream again;assert(write_auxiliary_pools(again,read,error)&&again.str()==saved);
    // Previous own version1 lacked the user lock flag (native identity
    // remains immutable). Read exact legacy bytes without inventing a lock.
    std::istringstream v2(saved);std::ostringstream legacy;std::string line;
    while(std::getline(v2,line)){
        if(line.starts_with("AUXILIARY_POOLS 2 "))line.replace(16,1,"1");
        if(line.starts_with("image "))line.erase(line.find_last_of(' '));
        legacy<<line<<'\n';
    }
    AuxiliaryPools old;std::istringstream v1(legacy.str());assert(read_auxiliary_pools(v1,old,error));
    assert(old.images.find(7)->asset->encoded_png==png_data&&!old.images.find(7)->locked&&!old.images.set_locked(1,false).ok);
    // Corruption/refusal leaves the prior candidate untouched.
    auto bad=saved;auto first=bad.find("blob ");assert(first!=std::string::npos);bad[first+5]='z';std::istringstream corrupted(bad);assert(!read_auxiliary_pools(corrupted,read,error)&&read.native_timers==pools.native_timers);
    bad=saved;const auto end=bad.find("END_AUXILIARY_POOLS");bad.erase(end);std::istringstream short_read(bad);assert(!read_auxiliary_pools(short_read,read,error));
    bad=saved;const auto timerpos=bad.find("37.25");assert(timerpos!=std::string::npos);bad.replace(timerpos,5,"38.25");std::istringstream tamper(bad);assert(!read_auxiliary_pools(tamper,read,error));
    assert(read.images.find(7)->asset->rgba==pixels.asset->rgba&&read.plugins.find(2)->source==script);
    assert(read.images.set_locked(7,false).ok&&read.images.label(7,"Unlocked").ok&&read.images.erase(7).ok&&!read.images.find(7));
    std::cout<<"Auxiliary Image PNG and inert Plugin bytes, exact Timer3 countdown+unknown evidence, bounded own roundtrip/corruption refusal PASS\n";
}

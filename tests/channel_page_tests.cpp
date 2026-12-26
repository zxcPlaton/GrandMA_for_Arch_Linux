#include "gma2port/channel_pages.hpp"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <vector>
using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace {
void u(Bytes& b,std::uint64_t v,unsigned n=4){for(unsigned i=0;i<n;++i)b.push_back(std::byte((v>>(i*8))&255U));}
void put(Bytes& b,std::size_t p,std::uint64_t v,unsigned n=4){for(unsigned i=0;i<n;++i)b.at(p+i)=std::byte((v>>(i*8))&255U);}
struct Node{unsigned cls=0;Bytes body;std::vector<Node> children;bool counted=false;};
void record(Bytes& b,const Node& r){u(b,r.cls);if(!r.cls)return;const auto e=b.size();u(b,0,8);b.insert(b.end(),r.body.begin(),r.body.end());if(r.counted){u(b,r.children.size());for(const auto& child:r.children)record(b,child);}put(b,e,b.size(),8);}
gma2::Container source(const std::vector<Node>& roots,std::uint32_t vers=0x03093f0b){Bytes b;for(char c:std::string("MA DATA"))b.push_back(std::byte(c));b.push_back(std::byte{0});u(b,vers);for(const auto&r:roots)record(b,r);return {gma2::parse_header(b),std::move(b),false};}
Node page(const std::string& name,bool assigned=false,bool malformed=false){Node n{104,Bytes(32),{},false};u(n.body,name.size());for(unsigned char c:name)n.body.push_back(std::byte(c));u(n.body,30);for(unsigned i=0;i<30;++i)u(n.body,assigned&&i==6?16:0xffffffffu);u(n.body,0);u(n.body,malformed?1:0);return n;}
std::pair<int,int> point(PoolGridLayout g,int i){const auto r=pool_grid_rect(g,i);return {r.x+r.w/2,r.y+r.h/2};}
}
int main(){
    PatchTable patch;PatchEntry a{7,2,21,1};a.channel_id=1;patch.set_type(7,"Dimmer");assert(patch.set(a));PatchEntry b{21,3,200,1};b.channel_id=2;patch.set_type(21,"Dimmer");assert(patch.set(b));
    Node direct{103,Bytes(32),{page(""),page("Synthetic page two",true),{},page("Bad variant",false,true)},true};
    // The nested class103 is not the PAGC collection.
    Node nested{101,Bytes(24),{direct,{}},true};
    assert(decode_native_channel_pages(source({nested}),patch).state==NativeChannelPages::State::Missing);
    auto imported=decode_native_channel_pages(source({nested,direct}),patch);
    assert(imported.state==NativeChannelPages::State::Ok&&imported.pool_complete&&imported.declared_pages==4);
    assert(imported.pages.size()==3&&!imported.pages.count(3)&&imported.assigned==1&&imported.unresolved==1&&imported.resolved==0&&imported.unavailable_pages==1);
    assert(imported.pages.at(1).bindings_known);assert(imported.pages.at(2).name=="Synthetic page two");
    const auto& ref=imported.pages.at(2).faders[6];assert(ref.kind==ChannelFaderKind::NativeUnresolved&&ref.native_ref==16&&ref.fixture==0);
    assert(imported.pages.at(2).faders[5].kind==ChannelFaderKind::Empty);
    assert(!imported.pages.at(4).bindings_known);
    assert(decode_native_channel_pages(source({direct},0x03093c26),patch).assigned==1);
    assert(decode_native_channel_pages(source({direct},0x03093f0c),patch).state==NativeChannelPages::State::Unsupported);
    assert(decode_native_channel_pages(source({direct,direct}),patch).state==NativeChannelPages::State::Corrupt);
    auto truncated=source({direct});truncated.bytes.pop_back();assert(decode_native_channel_pages(truncated,patch).state==NativeChannelPages::State::Corrupt);
    ChannelPageStore store;assert(store.restore(imported.pages,imported.pool_complete).ok&&store.selected()==0);
    assert(store.select(2).ok&&store.selected()==2&&!store.fixture_at(2,7,patch));
    assert(!store.select(3).ok&&store.selected()==2);assert(store.select(4).ok&&!store.assign(4,1,1,patch).ok);
    assert(store.assign(2,7,1,patch).ok&&store.fixture_at(2,7,patch)==7);
    const auto bound=store.find(2)->faders[6];assert(bound.kind==ChannelFaderKind::Local&&bound.native_ref==0xffffffffu&&bound.channel_id==1);
    assert(!store.assign(2,31,1,patch).ok&&!store.assign(2,7,21,patch).ok&&store.find(2)->faders[6]==bound);
    // Logical ID vs raw DMX address and actual internal fixture key are all
    // different; revalidation must fail if patch identity becomes ambiguous.
    PatchEntry dup{8,4,50,1};dup.channel_id=1;assert(patch.set(dup));assert(!store.fixture_at(2,7,patch)&&!store.assign(2,8,1,patch).ok);assert(patch.erase(8));
    assert(store.fixture_at(2,7,patch)==7);a.channel_id=4;assert(patch.set(a));assert(!store.fixture_at(2,7,patch));a.channel_id=1;assert(patch.set(a));
    assert(store.select(2).ok&&store.label(2,"Local label").ok);
    std::ostringstream saved;std::string error;assert(write_channel_pages(saved,store,error));ChannelPageStore loaded;std::istringstream input(saved.str());assert(read_channel_pages(input,loaded,error));assert(loaded.pages()==store.pages()&&loaded.selected()==2&&loaded.fixture_at(2,7,patch)==7);
    auto bad=saved.str();bad.replace(bad.find("END_CHANNEL_PAGES"),17,"BROKEN");std::istringstream invalid(bad);assert(!read_channel_pages(invalid,loaded,error)&&loaded.pages()==store.pages());
    assert(loaded.unassign(2,7).ok&&!loaded.fixture_at(2,7,patch)&&!loaded.unassign(2,7).ok);
    // Fresh original pool is empty until explicit sequential storage, never
    // inferred from a fixture ID or a physical executor page.
    store.new_show();assert(store.pages().empty()&&store.selected()==0&&!store.store(2).ok);
    const Rect body{7,9,404,404};const PoolGridShape shape{4,4};const auto grid=pool_grid_layout(body,shape);ChannelPageWindowState ws;Theme theme;Surface before(420,420),after(420,420);
    render_channel_pages(before,theme,body,store,ws,shape);auto [x1,y1]=point(grid,0);auto [x2,y2]=point(grid,1);
    assert(!channel_page_click(store,ws,body,shape,x2,y2,1,PendingVerb::Store).ok);
    assert(channel_page_click(store,ws,body,shape,x1,y1,1,PendingVerb::Store).ok);
    assert(channel_page_click(store,ws,body,shape,x2,y2,1,PendingVerb::Store).ok);
    assert(channel_page_click(store,ws,body,shape,x2,y2,1,PendingVerb::None).ok&&store.selected()==2);
    render_channel_pages(after,theme,body,store,ws,shape);const auto r=pool_grid_rect(grid,1);bool green=false;
    for(int y=r.y;y<r.y+15;++y)for(int x=r.x+r.w-25;x<r.x+r.w;++x)if(after.data()[static_cast<std::size_t>(y)*420+static_cast<std::size_t>(x)]==0x00ff00)green=true;
    assert(green);assert(!channel_page_click(store,ws,body,shape,x1,y1,1,PendingVerb::Delete).ok&&store.find(1));
    assert(store.restore({},false).ok&&!store.store(1).ok&&!store.select(1).ok);
    std::cout<<"Direct native ChannelPage sparse identities/refs, safe local logical assignments, independent selection and own codec PASS\n";
}

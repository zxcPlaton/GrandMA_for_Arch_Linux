#include "gma2port/native_layouts.hpp"
#include <bit>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace {
void put(Bytes& b,std::uint64_t v,unsigned width=4){for(unsigned i=0;i<width;++i)b.push_back(static_cast<std::byte>((v>>(8*i))&255U));}
void set(Bytes& b,std::size_t at,std::uint64_t v,unsigned width=4){for(unsigned i=0;i<width;++i)b.at(at+i)=static_cast<std::byte>((v>>(8*i))&255U);}
void real(Bytes& b,std::size_t at,float v){set(b,at,std::bit_cast<std::uint32_t>(v));}
void lp(Bytes& b,const std::string& value){put(b,value.size());for(unsigned char c:value)b.push_back(static_cast<std::byte>(c));}
struct Node {unsigned cls=0;Bytes body;std::vector<Node> children;bool counted=true;};
void emit(Bytes& b,const Node& n){
    put(b,n.cls);if(!n.cls)return;
    const auto endpoint=b.size();put(b,0,8);
    b.insert(b.end(),n.body.begin(),n.body.end());
    if(n.counted){put(b,n.children.size());for(const auto& child:n.children)emit(b,child);}
    set(b,endpoint,b.size(),8);
}
gma2::Container make(std::vector<Node> roots,std::uint32_t version=0x03093f0b){
    Bytes b;for(char c:std::string("MA DATA"))b.push_back(static_cast<std::byte>(c));b.push_back(std::byte{0});put(b,version);
    for(const auto& n:roots)emit(b,n);
    return {gma2::parse_header(b),std::move(b),false};
}
Node fixture(std::string name,unsigned public_id,unsigned ref,unsigned address,bool sentinel=false,unsigned channels=1,bool wrong_parent=false){
    // Controlled inline class45 length/name and class46 child endpoint.
    // class47 raw byte-address is 0-based. This independently exercises the
    // existing canonical patch reader, not a decoder test-only resolver.
    std::vector<Node> children;
    for(unsigned i=0;i<channels;++i){
        Node ch{47,Bytes(32),{},false};set(ch.body,28,address==0xffffffffu?address:address+i);children.push_back(std::move(ch));
    }
    Node sub{46,Bytes(sentinel?204:40),std::move(children)};set(sub.body,28,0x90);set(sub.body,32,ref);set(sub.body,36,sentinel?0xffffffffu:ref);
    Node f{45,Bytes(24),{sub}};
    lp(f.body,name);const auto tail=f.body.size();f.body.resize(tail+60);
    set(f.body,tail,0x30);set(f.body,tail+4,public_id);set(f.body,tail+8,public_id);
    if(sentinel)set(f.body,tail+36,wrong_parent?ref+100:ref);
    return f;
}
struct Member {std::uint32_t ref;float x,y,w,h;};
Node layout(std::string name,const std::vector<std::uint32_t>& refs,const std::vector<Member>& elems,
            bool bad_tail=false,bool unknown_shapes=false,bool unfamiliar_style=false,bool unknown_settings=false){
    Node d{236,Bytes(84+elems.size()*76+8),{{289,Bytes(84),{},false},{unfamiliar_style?355U:289U,Bytes(84),{},false}}};
    set(d.body,32,36);set(d.body,36,1);set(d.body,40,unknown_settings?0xff123456u:0xff000000u);
    real(d.body,44,1);real(d.body,48,1);real(d.body,52,.5f);real(d.body,56,.5f);
    set(d.body,60,1);set(d.body,64,2);set(d.body,68,unknown_shapes?1U:0U);set(d.body,80,elems.size());
    for(std::size_t i=0;i<elems.size();++i){
        const auto at=84+i*76;const auto& e=elems[i];
        set(d.body,at,48);set(d.body,at+64,8);
        real(d.body,at+8,e.x);real(d.body,at+12,e.y);real(d.body,at+16,e.w);real(d.body,at+20,e.h);
        set(d.body,at+68,e.ref);
    }
    Node group{75,Bytes(48),{d}};
    lp(group.body,name);put(group.body,refs.size());for(auto ref:refs)put(group.body,ref);
    put(group.body,0);put(group.body,bad_tail?99U:0U);
    return group;
}
Node root(std::vector<Node> slots){return {299,Bytes(24),{{235,Bytes(24),std::move(slots)}}};}
PatchEntry patch_entry(int key,unsigned display,std::uint16_t address){
    PatchEntry p{key,1,address,1};p.fixture_id=display;p.channel_id=display;return p;
}
}

int main(){
    const std::vector<Member> members{{4,0,0,1,1},{3,1,0,1,1}};
    const auto controlled=root({layout("Synthetic controlled Layout",{4,3},members),{},layout("Sparse Layout",{3},{{3,10,-4,2,1.5f}})});
    // Original control uses two unpatched dummy fixtures. Their raw refs
    // are 4 and 3, not the public fixture IDs 1 and 2. Geometry and label
    // are real, but the current Console patch cannot represent either.
    auto unpatched=make({fixture("Dummy A",1,4,0xffffffffu),fixture("Dummy B",2,3,0xffffffffu),controlled});
    const auto original=unpatched.bytes;
    PatchTable empty;
    auto u=decode_native_layouts(unpatched,empty);
    assert(unpatched.bytes==original&&u.pool_complete&&u.objects.size()==2&&!u.objects.count(2));
    const auto& first=u.objects.at(1);
    assert(first.name=="Synthetic controlled Layout"&&first.completeness==LayoutCompleteness::Partial&&first.elements.size()==2&&first.unknown_items==2);
    assert(first.marker_visible&&first.background==0&&first.grid_x==1&&first.grid_y==1&&first.snap_x==.5&&first.snap_y==.5);
    assert(first.elements[0].x==0&&first.elements[1].x==1&&first.elements[0].y==0&&first.elements[1].y==0&&first.elements[0].width==1&&first.elements[1].height==1);
    assert(first.elements[0].kind==LayoutElementKind::Unresolved&&first.elements[0].target==0&&first.elements[0].display_id==1);
    assert(first.elements[1].target==0&&first.elements[1].display_id==2);
    assert(u.objects.at(3).elements[0].x==10&&u.objects.at(3).elements[0].y==-4);
    assert(u.resolved_elements==0&&u.unresolved_elements==3);
    LayoutStore store;assert(store.replace(u.objects,0,u.pool_complete).ok&&store.select(3).ok);
    // Actual canonical address-ordered patch on identical reference grammar.
    // Deliberately reverse source fixture order vs patch order and use
    // display IDs 101/202. No ID/range sorting shortcut can pass this.
    auto patched=make({fixture("Mapped B",202,3,29),fixture("Mapped A",101,4,10),controlled});
    PatchTable actual;assert(actual.set(patch_entry(1,101,11))&&actual.set(patch_entry(2,202,30)));
    auto p=decode_native_layouts(patched,actual);
    assert(p.pool_complete&&p.resolved_elements==3&&p.unresolved_elements==0);
    const auto& a=p.objects.at(1);
    assert(a.elements[0].kind==LayoutElementKind::Fixture&&a.elements[0].target==1&&a.elements[0].display_id==101);
    assert(a.elements[1].kind==LayoutElementKind::Fixture&&a.elements[1].target==2&&a.elements[1].display_id==202);
    assert(a.elements[0].target!=static_cast<int>(members[0].ref)&&a.elements[1].target!=a.elements[1].display_id);
    assert(a.completeness==LayoutCompleteness::Partial&&a.unknown_items==0); // styles unknown, not invented
    assert(store.replace(p.objects,0,p.pool_complete).ok);
    // Latest live controlled sentinel variant: source raw allocation 11..15
    // and 16 is NOT proof of original hardware patch (fixtures are unpatched
    // in the original). The exact class46 parent relation makes association
    // to the current canonical port internal fixture keys possible only.
    auto sentinel=make({fixture("Dummy First",1,4,16,true,1),fixture("Dummy Second",2,3,11,true,5),controlled});
    PatchTable canonical_control;auto control2=patch_entry(1,2,12);control2.footprint=5;
    assert(canonical_control.set(control2)&&canonical_control.set(patch_entry(2,1,17)));
    auto sc=decode_native_layouts(sentinel,canonical_control);
    assert(sc.objects.at(1).elements[0].target==2&&sc.objects.at(1).elements[0].display_id==1);
    assert(sc.objects.at(1).elements[1].target==1&&sc.objects.at(1).elements[1].display_id==2);
    auto mismatched_sentinel=make({fixture("Dummy First",1,4,16,true,1,true),fixture("Dummy Second",2,3,11,true,5),controlled});
    auto ms=decode_native_layouts(mismatched_sentinel,canonical_control);
    assert(ms.objects.at(1).elements[0].target==0&&ms.objects.at(1).elements[1].target==1);
    // A previous or arbitrary PatchTable with same addresses but wrong keys
    // or author IDs cannot be used to bind Layout geometry to wrong fixtures.
    PatchTable wrong_keys;assert(wrong_keys.set(patch_entry(41,101,11))&&wrong_keys.set(patch_entry(42,202,30)));
    auto w=decode_native_layouts(patched,wrong_keys);assert(w.resolved_elements==0&&w.objects.at(1).elements[0].target==0);
    PatchTable wrong_id;assert(wrong_id.set(patch_entry(1,909,11))&&wrong_id.set(patch_entry(2,202,30)));
    auto wi=decode_native_layouts(patched,wrong_id);assert(wi.objects.at(1).elements[0].target==0&&wi.objects.at(1).elements[1].target==2);

    // Independent slots survive bad Group metadata, unknown shape variant,
    // NaN geometry, style child class, unknown address, and sparse hole.
    auto mixed=make({fixture("Patched A",101,4,10),fixture("Patched B",202,3,29),root({
        layout("Malformed Group",{4},{{4,0,0,1,1}},true),
        {},
        layout("Unknown shapes",{4},{{4,0,0,1,1}},false,true),
        layout("Bad geometry",{4,3},{{4,std::numeric_limits<float>::quiet_NaN(),0,1,1},{3,7,2,1,1}}),
        layout("Unknown style",{4},{{4,0,0,1,1}},false,false,true),
        layout("Unknown settings",{4},{{4,0,0,1,1}},false,false,false,true),
        layout("Missing mapped reference",{333},{{333,3,3,1,1}}),
        layout("Missing element",{4,3},{{4,0,0,1,1}}),
        {777,Bytes(8),{},false},
        layout("Duplicate member",{4,4},{{4,0,0,1,1}}),
        layout("Still mapped",{3},{{3,8,2,1,1}})
    })});
    auto m=decode_native_layouts(mixed,actual);
    assert(!m.pool_complete&&m.objects.size()==10&&!m.objects.count(2));
    assert(m.objects.at(1).completeness==LayoutCompleteness::Unavailable&&m.objects.at(3).completeness==LayoutCompleteness::Unavailable);
    assert(m.objects.at(4).elements.size()==1&&m.objects.at(4).elements[0].target==2&&m.objects.at(4).unknown_items==1);
    assert(m.objects.at(5).elements.size()==1&&m.objects.at(5).elements[0].target==1&&m.objects.at(5).diagnostic.find("extra child")!=std::string::npos);
    assert(!m.objects.at(6).marker_visible&&m.objects.at(6).elements.size()==1&&m.objects.at(6).diagnostic.find("variant unknown")!=std::string::npos);
    assert(m.objects.at(7).elements[0].kind==LayoutElementKind::Unresolved&&m.objects.at(7).elements[0].target==0);
    assert(m.objects.at(8).unknown_items==1&&m.objects.at(8).elements[0].target==1);
    assert(m.objects.at(9).completeness==LayoutCompleteness::Unavailable&&m.objects.at(10).completeness==LayoutCompleteness::Unavailable);
    assert(m.objects.at(11).elements[0].target==2&&m.unavailable_layouts==4);
    assert(store.replace(m.objects,0,m.pool_complete).ok);
    bool raw_unknown=false,geometry_unknown=false,unknown_class=false;
    for(const auto& e:m.unknown){
        raw_unknown=raw_unknown||(e.slot==7&&e.subfixture_ref==333&&e.geometry_known);
        geometry_unknown=geometry_unknown||(e.slot==4&&e.element_index==1&&!e.geometry_known);
        unknown_class=unknown_class||(e.slot==9&&e.native_class==777);
        assert(e.source_offset<mixed.bytes.size());
    }
    assert(raw_unknown&&geometry_unknown&&unknown_class);
    for(const auto& d:m.diagnostics)assert(d.find("Patched A")==std::string::npos&&d.find("Synthetic controlled")==std::string::npos);
    auto unknown_kind=layout("Unknown kind",{4,3},members);set(unknown_kind.children.front().body,84+64,999);
    auto unknown_type=decode_native_layouts(make({fixture("A",101,4,10),fixture("B",202,3,29),root({unknown_kind})}),actual);
    assert(unknown_type.objects.at(1).elements.size()==1&&unknown_type.objects.at(1).elements[0].target==2&&unknown_type.objects.at(1).unknown_items==1);
    // Duplicate class46 native ID (even on an unpatched fixture) must refuse
    // only the ambiguous target; never select a coincidental public number.
    auto duplicate=make({fixture("First",101,4,10),fixture("Second",202,3,29),fixture("Duplicate",99,4,0xffffffffu),controlled});
    auto dup=decode_native_layouts(duplicate,actual);
    assert(dup.objects.at(1).elements[0].target==0&&dup.objects.at(1).elements[1].target==2);
    // Empty proven collection vs missing/ambiguous/corrupt container.
    auto absent=decode_native_layouts(make({fixture("No Layout",1,4,0xffffffffu)}),empty);
    assert(!absent.pool_complete&&absent.objects.empty());
    auto known_empty=decode_native_layouts(make({root({})}),empty);
    assert(known_empty.pool_complete&&known_empty.objects.empty());
    assert(!decode_native_layouts(make({root({}),root({})}),empty).pool_complete);
    assert(!decode_native_layouts(make({root({})},0x03093c04),empty).pool_complete);
    auto truncated=patched;truncated.bytes.pop_back();
    auto t=decode_native_layouts(truncated,actual);assert(!t.pool_complete&&t.objects.empty());
    std::cout<<"Native Layout: exact sparse 299/235/75/236, measured 76B geometry, true owner/canonical patch mapping, unknown and malformed refusal PASS\n";
}

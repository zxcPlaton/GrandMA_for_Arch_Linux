#include "gma2port/native_info_notes.hpp"
#include "gma2/cue.hpp"
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace gma2port;
using Bytes=std::vector<std::byte>;

namespace {
void check(bool good,const char* why){if(!good)throw std::runtime_error(why);}
void put(Bytes& b,std::uint64_t v,unsigned width=4){
    for(unsigned i=0;i<width;++i)b.push_back(static_cast<std::byte>((v>>(8*i))&255U));
}
void patch(Bytes& b,std::size_t p,std::uint64_t v,unsigned width=4){
    for(unsigned i=0;i<width;++i)b.at(p+i)=static_cast<std::byte>((v>>(8*i))&255U);
}
void string_field(Bytes& b,const std::string& value){
    put(b,value.size());
    for(unsigned char c:value)b.push_back(static_cast<std::byte>(c));
}
struct Node {
    unsigned cls=0;
    Bytes body;
    std::vector<Node> children;
    bool counted=true;
};
void record(Bytes& b,const Node& n){
    put(b,n.cls);
    if(!n.cls)return;
    const auto endpoint=b.size();
    put(b,0,8);
    b.insert(b.end(),n.body.begin(),n.body.end());
    if(n.counted){
        put(b,n.children.size());
        for(const auto& child:n.children)record(b,child);
    }
    patch(b,endpoint,b.size(),8);
}
Node part(std::string name,std::optional<std::string> note,bool invalid=false){
    Node p{96,Bytes(32),{},false};
    string_field(p.body,name);
    const auto base=p.body.size();
    p.body.resize(base+148);
    if(note){
        put(p.body,1);put(p.body,0);put(p.body,123456);
        put(p.body,invalid?123U:740341U);
        string_field(p.body,*note);
    }else put(p.body,0);
    put(p.body,0);put(p.body,0);
    return p;
}
Node cue(std::vector<Node> parts,std::size_t header=116){
    return {95,Bytes(header),std::move(parts)};
}
Node sequence(std::string name,std::optional<std::string> note,std::vector<Node> cues,
              bool bad_reserved=false,bool bad_tag=false){
    Node s{93,Bytes(48),std::move(cues)};
    string_field(s.body,name);
    const auto base=s.body.size();
    s.body.resize(base+32);
    patch(s.body,base+28,0xffffffffU);
    if(note){
        put(s.body,1);put(s.body,0);put(s.body,123456);
        put(s.body,bad_tag?123U:740341U);
        string_field(s.body,*note);
    }else put(s.body,0);
    put(s.body,bad_reserved?77U:0U);
    return s;
}
gma2::Container make_roots(std::vector<Node> roots,std::uint32_t vers=0x03093f0b){
    Bytes b;
    for(char c:std::string("MA DATA"))b.push_back(static_cast<std::byte>(c));
    b.push_back(std::byte{0});put(b,vers);
    for(const auto& root:roots)record(b,root);
    return {gma2::parse_header(b),std::move(b),false};
}
gma2::Container make(Node root,std::uint32_t vers=0x03093f0b){
    return make_roots({std::move(root)},vers);
}
Node sequence_root(std::vector<Node> slots){
    return {91,Bytes(24),{{92,Bytes(32),std::move(slots)}}};
}
InfoObjectKey seq(int n){return {InfoObjectKind::Sequence,n,0};}
InfoObjectKey cue_key(int s,int c){return {InfoObjectKind::Cue,s,c};}
}

int main(){
    try{
        const auto empty=std::nullopt;
        auto good=sequence_root({
            sequence("",std::string("Synthetic sequence\r\nsecond line"),
                {{},cue({part("Controlled cue",std::string("Synthetic cue note"))}),
                    cue({part("Longer cue part label",empty)},596)}),
            {}, // actual sequence position 2 is vacant, not compacted
            sequence("Long synthetic name",std::string("Sparse target sequence"),
                {{},cue({part("",std::string("Sparse target cue"))}),
                    cue({part("Malformed marker",std::string("synthetic"),true)}),
                    cue({part("Part 0",empty),part("Part 1",empty)})}),
            sequence("Bad reserved",empty,
                {{},cue({part("Still valid cue",std::string("Independent cue note"))})},true),
            sequence("Bad Info marker",std::string("unverified note"),
                {{},cue({part("",empty)})},false,true),
            sequence("Bad UTF-8",std::string("\xc0\xaf"),
                {{},cue({part("",std::string("\x01"))})})
        });
        auto source=make(good);const auto original=source.bytes;
        auto result=decode_native_info_notes(source);
        check(source.bytes==original,"native source modified");
        check(result.known_objects.count(seq(1))==1,"verified sequence absent");
        check(result.notes.text(seq(1))=="Synthetic sequence\nsecond line","sequence note/line-ending decode");
        // This is the actual hierarchy consumed by the existing native
        // Console loader. Source slots 1,3,4,5,6 become live addresses
        // 1,2,3,4,5. Notes must follow those exact record headers, not source
        // slots or a speculative name/order match.
        const auto canonical=gma2::read_sequences(source);
        check(canonical.size()==5&&canonical[1].position==2&&canonical[1].cues.size()==3,
              "controlled sparse hierarchy not decoded by the existing pipeline");
        check(result.source_sequence_slots==std::map<int,int>{{1,1},{3,2},{4,3},{5,4},{6,5}},
              "source positional evidence lost or wrong Console translation");
        check(!result.source_sequence_slots.contains(2),"sparse source sequence hole invented");
        check(result.known_objects.count(seq(2))==1&&result.notes.text(seq(2))=="Sparse target sequence",
              "source slot 3 note not translated to actual Console sequence 2");
        check(result.known_objects.count(cue_key(1,1))==1&&result.notes.text(cue_key(1,1))=="Synthetic cue note","first live cue note");
        check(result.known_objects.count(cue_key(1,2))==1&&result.notes.text(cue_key(1,2)).empty(),"variable cue framing / empty note");
        check(result.known_objects.count(cue_key(1,3))==0,"null raw cue slot must not shift live cue ordinal");
        check(result.known_objects.count(cue_key(2,1))==1&&result.notes.text(cue_key(2,1))=="Sparse target cue","translated sparse sequence cue note");
        check(result.known_objects.count(cue_key(2,2))==0,"unverified marker cannot be known empty");
        check(result.known_objects.count(cue_key(2,3))==0,"multi-part cue note unverified");
        check(result.known_objects.count(seq(3))==0&&result.known_objects.count(cue_key(3,1))==1,"bad sequence note must not discard independently framed cue");
        check(result.notes.text(cue_key(3,1))=="Independent cue note","cue note independent");
        check(result.known_objects.count(seq(4))==0&&result.known_objects.count(cue_key(4,1))==1,"unsupported optional marker unknown, valid cue retained");
        check(result.known_objects.count(seq(5))==0&&result.known_objects.count(cue_key(5,1))==0,"invalid UTF-8/control text accepted");
        check(result.known_objects.count(seq(6))==0,"raw source slot leaked into live object keys");
        check(result.notes.size()==5,"unexpected notes");
        check(!result.diagnostics.empty(),"unknown variants must be diagnosed");
        for(const auto& d:result.diagnostics)
            check(d.find("Synthetic cue note")==std::string::npos,"raw note leaked in diagnostic");

        // Deliberate competing hierarchy object outside the verified
        // sequence pool. The old hierarchy reader indexes it before the
        // real pool. Matching exact headers, not compact raw order, keeps
        // the real note on Console sequence 2 and refuses the unrelated one.
        auto mixed_source=make_roots({
            sequence("Not in verified pool",std::string("Do not import"),{{},cue({part("",empty)})}),
            sequence_root({sequence("Verified pool",std::string("Only exact header"),
                {{},cue({part("",std::string("Exact cue header"))})}),
                sequence("Second verified pool sequence",empty,{{},cue({part("",empty)})})})
        });
        auto mixed_hierarchy=gma2::read_sequences(mixed_source);
        auto mixed=decode_native_info_notes(mixed_source);
        // Two real class93 children ensure the existing longest-block
        // hierarchy parser recovers the pool rather than collapsing a
        // one-sequence collection into that sequence's cue block.
        check(mixed_hierarchy.size()==3&&mixed.source_sequence_slots==std::map<int,int>{{1,2},{2,3}},
              "canonical header identity not used for pool translation");
        check(!mixed.known_objects.contains(seq(1))&&mixed.notes.text(seq(2))=="Only exact header"
              &&mixed.notes.text(cue_key(2,1))=="Exact cue header",
              "wrong sequence note assigned when unrelated hierarchy record precedes pool");

        auto ambiguous_part=part("",empty);
        ambiguous_part.counted=true;
        ambiguous_part.children={part("",empty)};
        auto ambiguous=decode_native_info_notes(make(sequence_root({
            sequence("",empty,{{},cue({ambiguous_part})}),
            sequence("Second",empty,{{},cue({part("",empty)})})})));
        check(ambiguous.known_objects.count(seq(1))==1&&ambiguous.known_objects.count(cue_key(1,1))==0,
              "ambiguous exact cue part interpretations must be unknown");

        auto endpoint_part=part("",std::string("synthetic"));
        endpoint_part.body.push_back(std::byte{0});
        auto malformed=decode_native_info_notes(make(sequence_root({
            sequence("",empty,{{},cue({endpoint_part})}),
            sequence("Second",empty,{{},cue({part("",empty)})})})));
        check(malformed.known_objects.count(cue_key(1,1))==0,"unexpected cue-part tail accepted");

        auto duplicate_pool=sequence_root({sequence("",empty,{})});
        duplicate_pool.children.push_back(duplicate_pool.children.front());
        auto dup=decode_native_info_notes(make(duplicate_pool));
        check(dup.known_objects.empty()&&!dup.diagnostics.empty(),"ambiguous native pool mapping accepted");
        // Independently measured 3.9.60.38 has the identical empty
        // sequence and part endpoints, but no controlled nonempty note.
        // Confirm exact canonical sparse identities and admit ONLY the
        // flag-0 empty shape. Even structurally valid 3.9.63.11 text (or
        // a flag-1 zero-length string) is unknown on the older build.
        auto older_part_variant=part("",empty);
        older_part_variant.body.push_back(std::byte{0});
        auto older_source=make(sequence_root({
            sequence("",empty,{{},cue({part("",empty)})}),
            {},
            sequence("Name-bearing empty",empty,
                {{},cue({part("Name-bearing cue",empty)},596),
                    cue({part("Unverified present",std::string("Do not decode"))}),
                    cue({part("Unverified zero-length present",std::string(""))}),
                    cue({older_part_variant})}),
            sequence("Unverified present sequence",std::string("Do not decode"),
                {{},cue({part("",empty)})}),
            sequence("Unknown reserved sequence",empty,
                {{},cue({part("",empty)})},true),
            sequence("Presence flag alone unsupported",std::string(""),
                {{},cue({part("",empty)})})
        }),0x03093c26);
        const auto older_original=older_source.bytes;
        auto older=decode_native_info_notes(older_source);
        check(older_source.bytes==older_original&&older.notes.size()==0,"3.9.60.38 nonempty data decoded");
        check(older.source_sequence_slots==std::map<int,int>{{1,1},{3,2},{4,3},{5,4},{6,5}},
              "3.9.60.38 sparse sequence translation");
        check(older.known_objects.contains(seq(1))&&older.known_objects.contains(cue_key(1,1))
              &&older.known_objects.contains(seq(2))&&older.known_objects.contains(cue_key(2,1)),
              "3.9.60.38 measured empty shapes not accepted");
        check(!older.known_objects.contains(cue_key(2,2))&&!older.known_objects.contains(cue_key(2,3))
              &&!older.known_objects.contains(cue_key(2,4)),
              "3.9.60.38 present/variant cue fields treated as empty");
        check(!older.known_objects.contains(seq(3))&&!older.known_objects.contains(cue_key(3,1))
              &&!older.known_objects.contains(seq(4))&&older.known_objects.contains(cue_key(4,1))
              &&!older.known_objects.contains(seq(5))&&!older.known_objects.contains(cue_key(5,1)),
              "3.9.60.38 unknown sequence framing treated as empty");
        check(older.known_objects.size()==5&&!older.diagnostics.empty(),
              "3.9.60.38 availability count/refusal diagnostics");
        auto old_unknown=decode_native_info_notes(make(good,0x03093c25));
        check(old_unknown.known_objects.empty()&&old_unknown.notes.size()==0&&!old_unknown.diagnostics.empty(),
              "unverified older build accepted");
        auto other_build=decode_native_info_notes(make(good,0x03093f0a));
        check(other_build.known_objects.empty(),"unverified build accepted");
        source.bytes.pop_back();
        auto truncated=decode_native_info_notes(source);
        check(truncated.known_objects.empty()&&truncated.notes.size()==0,"truncated root left partial known objects");

        std::cout<<"Native Info sequence/cue notes passed controlled framing, sparse objects and refusal checks\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

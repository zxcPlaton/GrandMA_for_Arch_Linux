#include "gma2port/native_executor_import.hpp"
#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <vector>

using Bytes=std::vector<std::byte>;
using namespace gma2port;
using State=NativeExecutorImport::State;

namespace {
void u(Bytes& b,std::uint64_t x,unsigned n=4){
    for(unsigned i=0;i<n;++i)b.push_back(std::byte((x>>(8*i))&255U));
}
void zeros(Bytes& b,std::size_t n){b.resize(b.size()+n,std::byte{0});}
void patch(Bytes& b,std::size_t p,std::uint64_t x,unsigned n=4){
    for(unsigned i=0;i<n;++i)b.at(p+i)=std::byte((x>>(8*i))&255U);
}
void label(Bytes& b,const std::string& value){
    u(b,value.size());for(unsigned char c:value)b.push_back(std::byte(c));
}
std::size_t record(Bytes& b,unsigned kind,const std::function<void()>& content){
    auto start=b.size();u(b,kind);u(b,0,8);content();patch(b,start+4,b.size(),8);return start;
}
struct Assignment {
    std::size_t page=0,raw=0;
    unsigned cls=0,id=0;
    std::size_t length=657;
};
struct Fixture {
    gma2::Container container;
    std::vector<gma2::SequenceEntry> sequences;
};
Fixture make(std::uint32_t version,const std::vector<std::optional<std::string>>& pages,
             const std::vector<Assignment>& assignments,bool bad_width=false,
             bool unknown_full_header=false,bool sequence_root=true){
    Bytes b;for(char ch:std::string("MA DATA"))b.push_back(std::byte(ch));
    u(b,0,1);u(b,version);
    std::vector<gma2::SequenceEntry> seq;
    if(sequence_root)record(b,91,[&]{zeros(b,24);u(b,1);record(b,92,[&]{
        zeros(b,32);u(b,5);
        for(unsigned slot=0;slot<5;++slot){
            if(slot!=1&&slot!=4){u(b,0);continue;}
            unsigned id=slot==1?817:963;
            auto off=record(b,93,[&]{u(b,id);zeros(b,24);});
            gma2::SequenceEntry s;s.position=slot==1?2:9;s.header_offset=off;
            s.name=slot==1?"Two":"Nine";seq.push_back(s);
        }
    });});
    auto exec=[&](const Assignment& a){
        record(b,105,[&]{
            const auto body=b.size();
            zeros(b,a.length);
            if(a.length>=36)patch(b,body+32,a.cls);
            if(a.length>=40)patch(b,body+36,a.id);
        });
    };
    record(b,101,[&]{zeros(b,24);u(b,2);u(b,0);
        record(b,103,[&]{zeros(b,32);u(b,pages.size());
            for(std::size_t p=0;p<pages.size();++p){
                if(!pages[p]){u(b,0);continue;}
                record(b,104,[&]{
                    const auto body=b.size();
                    zeros(b,32);
                    // Named original page has an opaque nonzero +24
                    // word; actual LP32 name starts at +32.
                    if(!pages[p]->empty())patch(b,body+24,0xb6700951U);
                    label(b,*pages[p]);
                    zeros(b,12);
                    if(unknown_full_header&&p==0)
                        patch(b,body+36+pages[p]->size(),1);
                    const std::size_t width=bad_width&&p==0?219:220;
                    u(b,width);
                    for(std::size_t raw=0;raw<width;++raw){
                        auto it=std::find_if(assignments.begin(),assignments.end(),[&](const auto& a){
                            return a.page==p&&a.raw==raw;
                        });
                        if(it==assignments.end())u(b,0);else exec(*it);
                    }
                });
            }
        });
    });
    // The loader may already have the canonical entries in arbitrary
    // order. Assignment identity comes from exact record headers, not
    // canonical vector order or source pool position.
    std::reverse(seq.begin(),seq.end());
    return {{gma2::parse_header(b),std::move(b),false},std::move(seq)};
}

const std::vector<Assignment> controls{
    {0,0,93,963,789},{0,29,93,817},{0,100,93,963},{0,129,93,817},
    {0,200,93,963},{0,219,93,817},
    {0,206,93,555},{0,207,81,817},{0,105,0,0xffffffffU,109},
    {0,106,0,0,109},{0,30,93,963},{0,208,93,817,36},
    {2,0,93,817},{2,214,93,963}
};

void verify_full(const NativeExecutorImport& out){
    assert(out.state==State::Ok&&out.addressing==ExecutorAddressing::NativePhysical);
    assert(out.declared_pages==3&&out.slots.size()==660);
    assert((out.page_labels==std::map<std::size_t,std::string>{{0,""},{2,"DOT_PAGE_THREE"}}));
    assert(!out.page_labels.contains(1)); // null page distinct from present unnamed page
    assert(out.imported==8&&out.unresolved==5&&out.unassigned_records==1);
    assert(out.unverified_positions==1&&out.omitted_records==0);
    for(const auto idx:{0U,100U,200U,654U}){
        const auto& e=out.slots[idx];
        assert(e.sequence==9&&e.label=="Nine"&&e.native_record_present&&e.native_occupied);
        assert(e.native_target_class==93&&e.native_target_id==963&&!e.native_controls_verified);
    }
    for(const auto idx:{29U,129U,219U,440U}){
        const auto& e=out.slots[idx];
        assert(e.sequence==2&&e.label=="Two"&&e.native_record_present&&e.native_occupied);
        assert(!e.native_controls_verified);
    }
    const auto& unassigned=out.slots[105];
    assert(unassigned.native_record_present&&!unassigned.native_occupied
            &&unassigned.sequence==0&&unassigned.native_target_class==0
            &&unassigned.native_target_id==0xffffffffU&&!unassigned.native_controls_verified);
    for(const auto idx:{30U,106U,206U,207U,208U}){
        const auto& e=out.slots[idx];
        assert(e.native_record_present&&e.native_occupied&&e.sequence==0
               &&!e.label.empty()&&!e.native_controls_verified);
    }
    assert(out.slots[207].native_target_class==81&&out.slots[207].native_target_id==817);
    assert(out.slots[206].native_target_id==555);
    for(const auto idx:{1U,99U,220U,439U}){
        assert(!out.slots[idx].native_record_present&&!out.slots[idx].native_occupied
               &&out.slots[idx].sequence==0);
    }
}

void verify_fallback(const NativeExecutorImport& out){
    assert(out.state==State::Ok&&out.addressing==ExecutorAddressing::NativeButtons);
    assert(out.declared_pages==3&&out.slots.size()==90);
    assert((out.page_labels==std::map<std::size_t,std::string>{{0,""},{2,""}}));
    // 201..220 remain 30-wide legacy slots; other raw physical ranges
    // are not aliases and are explicitly counted as omitted.
    assert(out.imported==3&&out.unresolved==3&&out.omitted_records==8);
    assert(out.slots[0].sequence==9&&out.slots[19].sequence==2&&out.slots[74].sequence==9);
    assert(out.slots[6].native_occupied&&out.slots[6].sequence==0);
    assert(out.slots[7].native_occupied&&out.slots[7].native_target_class==81);
    assert(out.slots[8].native_occupied&&out.slots[8].sequence==0);
    assert(!out.slots[30].native_record_present);
}
} // namespace

int main(){
    const std::vector<std::optional<std::string>> named{{""},{},{"DOT_PAGE_THREE"}};
    const std::vector<std::optional<std::string>> unnamed{{""},{},{""}};
    auto fixture=make(0x03093f0b,named,controls); // controlled original 3.9.63.11
    auto original=fixture.container.bytes;
    auto decoded=decode_native_executors(fixture.container,fixture.sequences);
    verify_full(decoded);
    assert(fixture.container.bytes==original);
    ExecutorBank bank;
    bank.restore_slots(decoded.slots,decoded.addressing);
    assert(bank.set_page_labels(decoded.page_labels));
    assert(bank.display_slot(0,1)==std::size_t{0}&&bank.display_slot(0,30)==std::size_t{29});
    assert(bank.display_slot(0,101)==std::size_t{100}&&bank.display_slot(0,130)==std::size_t{129});
    assert(bank.display_slot(0,201)==std::size_t{200}&&bank.display_slot(0,220)==std::size_t{219});
    assert(!bank.display_slot(0,31)&&!bank.display_slot(0,131)&&!bank.display_slot(1,1));
    assert(bank.display_slot(2,1)==std::size_t{440});
    assert(bank.command_slot(101)==100&&bank.command_slot(201)==200&&bank.command_slot(441)==440);
    assert(bank.command_slot(31)==ExecutorBank::kInvalidSlot&&bank.command_slot(221)==ExecutorBank::kInvalidSlot);
    assert(bank.has_saved_slot(105)&&!bank.has_saved_slot(1));
    // Exact 3.9.60.38 has independently validated identical physical
    // page/record framing. Other builds must not acquire full addressing.
    auto older=make(0x03093c26,named,controls);
    verify_full(decode_native_executors(older.container,older.sequences));
    auto legacy=make(0x03093c25,unnamed,controls);
    verify_fallback(decode_native_executors(legacy.container,legacy.sequences));
    auto variant=make(0x03093f0b,unnamed,controls,false,true);
    verify_fallback(decode_native_executors(variant.container,variant.sequences));
    auto named_unknown=make(0x03093c25,named,controls);
    assert(decode_native_executors(named_unknown.container,named_unknown.sequences).state==State::Unsupported);
    // Real older source B has an occupied high page 289; its record must
    // not disappear at the old 9999-slot local-own capacity boundary.
    std::vector<std::optional<std::string>> high(293);
    high[0]="";high[288]="Synthetic high page";
    auto high_fixture=make(0x03093f0b,high,{{0,0,93,817},{288,219,93,963}});
    auto high_out=decode_native_executors(high_fixture.container,high_fixture.sequences);
    assert(high_out.state==State::Ok&&high_out.declared_pages==293
           &&high_out.slots.size()==289*220&&high_out.imported==2);
    assert(high_out.page_labels.size()==2&&high_out.page_labels.at(288)=="Synthetic high page"
           &&!high_out.page_labels.contains(287));
    assert(high_out.slots[288*220+219].sequence==9&&high_out.omitted_records==0);
    ExecutorBank high_bank;
    high_bank.restore_slots(high_out.slots,high_out.addressing);
    assert(high_bank.set_page_labels(high_out.page_labels));
    assert(high_bank.display_slot(288,220)==std::size_t{288*220+219}
           &&!high_bank.display_slot(287,220));
    // Ambiguous canonical position/ref mapping is retained unresolved.
    auto ambiguous=fixture;ambiguous.sequences[1].position=ambiguous.sequences[0].position;
    auto ambiguous_out=decode_native_executors(ambiguous.container,ambiguous.sequences);
    assert(ambiguous_out.state==State::Ok&&ambiguous_out.imported==0
           &&ambiguous_out.slots[0].native_occupied&&ambiguous_out.slots[0].sequence==0);
    auto missing_seq=make(0x03093f0b,named,controls,false,false,false);
    auto missing_out=decode_native_executors(missing_seq.container,missing_seq.sequences);
    assert(missing_out.state==State::Ok&&missing_out.imported==0&&missing_out.slots[0].native_occupied);
    auto malformed=make(0x03093f0b,named,controls,true);
    assert(decode_native_executors(malformed.container,malformed.sequences).state==State::Unsupported);
    auto unsupported=make(0x03093b0b,unnamed,controls);
    assert(decode_native_executors(unsupported.container,unsupported.sequences).state==State::Unsupported);
    fixture.container.bytes.pop_back();
    auto invalid=decode_native_executors(fixture.container,fixture.sequences);
    assert(invalid.state==State::Unsupported&&invalid.slots.empty());
    std::cout<<"Native executor import: full physical namespaces, named sparse pages, exact identities, unresolved/empty records, bounded high page and conservative fallback\n";
}

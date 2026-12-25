#include "gma2port/native_executor_import.hpp"
#include <cassert>
#include <functional>
#include <iostream>

using Bytes=std::vector<std::byte>;
static void u(Bytes& b,std::uint64_t x,unsigned n=4){for(unsigned i=0;i<n;++i)b.push_back(std::byte((x>>(8*i))&255U));}
static void zeros(Bytes& b,unsigned n){b.resize(b.size()+n,std::byte{0});}
static void patch(Bytes& b,std::size_t p,std::uint64_t x,unsigned n){for(unsigned i=0;i<n;++i)b[p+i]=std::byte((x>>(8*i))&255U);}
static std::size_t record(Bytes& b,unsigned kind,const std::function<void()>& content){
    auto start=b.size();u(b,kind);u(b,0,8);content();patch(b,start+4,b.size(),8);return start;
}
int main(){
    gma2::Container c{{3,9,63,11,false},{},false};auto& b=c.bytes;
    for(char ch:std::string("MA DATA"))b.push_back(std::byte(ch));
    u(b,0,1);u(b,0x03093f0b);
    std::vector<gma2::SequenceEntry> seq;
    record(b,91,[&]{zeros(b,24);u(b,1);record(b,92,[&]{zeros(b,32);u(b,5);
        for(unsigned slot=0;slot<5;++slot){
            if(slot!=1&&slot!=4){u(b,0);continue;}
            unsigned id=slot==1?817:963;
            auto off=record(b,93,[&]{u(b,id);zeros(b,24);});
            gma2::SequenceEntry s;s.position=slot==1?2:9;s.header_offset=off;s.name=slot==1?"Two":"Nine";seq.push_back(s);
        }
    });});
    auto exec=[&](unsigned target_class,unsigned id){
        record(b,105,[&]{zeros(b,32);u(b,target_class);u(b,id);zeros(b,8);});
    };
    record(b,101,[&]{zeros(b,24);u(b,2);u(b,0);
        record(b,103,[&]{zeros(b,32);u(b,3);
            for(unsigned page=0;page<3;++page){
                if(page==1){u(b,0);continue;}
                record(b,104,[&]{zeros(b,48);u(b,220);
                    for(unsigned slot=0;slot<220;++slot){
                        if(page==0&&slot==201)exec(93,963);
                        else if(page==0&&slot==205)exec(93,817);
                        else if(page==0&&slot==206)exec(93,555); // dangling
                        else if(page==0&&slot==207)exec(81,817); // never alias a nonsequence
                        else if(page==2&&slot==214)exec(93,817);
                        else if(slot==100)exec(93,963); // unsupported physical namespace
                        else u(b,0);
                    }
                });
            }
        });
    });
    // The loader's sequence list can have arbitrary order; match actual record
    // endpoints and identity, never name or sorted index.
    std::swap(seq[0],seq[1]);
    auto decoded=gma2port::decode_native_executors(c,seq);
    using State=gma2port::NativeExecutorImport::State;
    assert(decoded.state==State::Ok);
    assert(decoded.imported==3&&decoded.unresolved==2);
    assert(decoded.slots.size()==90);
    assert(decoded.slots[0].sequence==0&&decoded.slots[1].sequence==9&&decoded.slots[5].sequence==2);
    assert(decoded.slots[6].sequence==0&&decoded.slots[7].sequence==0&&decoded.slots[30].sequence==0);
    assert(decoded.slots[74].sequence==2&&decoded.slots[1].label=="Nine");
    c.version.patch=60;
    // The independently checked 3.9.60 shape has the same object framing.
    const auto old=gma2port::decode_native_executors(c,seq);
    assert(old.state==State::Ok&&old.imported==3&&old.slots[74].sequence==2);
    c.version.patch=59;
    assert(gma2port::decode_native_executors(c,seq).state==State::Unsupported);
    c.version.patch=63;
    c.bytes.pop_back();
    auto invalid=gma2port::decode_native_executors(c,seq);
    assert(invalid.state==State::Unsupported&&invalid.slots.empty());
    std::cout<<"Native executor import: sparse, identity-linked, malformed rejected\n";
}

#pragma once
#include "gma2/container.hpp"
#include "gma2/cue.hpp"
#include "gma2/record.hpp"
#include "gma2port/executor.hpp"
#include <map>
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <vector>

namespace gma2port {
// The current port shares a 30-slot bank between button and fader views.
// Import only the independently observed physical button range 201..220;
// other ranges are NOT aliases. Paging uses the existing 30-slot stride.
struct NativeExecutorImport {
    enum class State { Missing, Unsupported, Ok };
    State state=State::Missing;
    std::vector<Executor> slots;
    std::size_t unresolved=0, imported=0;
};
inline NativeExecutorImport decode_native_executors(const gma2::Container& c,
    const std::vector<gma2::SequenceEntry>& sequences) {
    NativeExecutorImport result;
    using R=gma2::RootRecord;
    try {
        auto roots=gma2::index_show_roots(c);
        const R* page=nullptr;
        const R* seq=nullptr;
        for(const auto& r:roots){
            if(r.class_id==101){if(page)throw std::runtime_error("duplicate page collect");page=&r;}
            if(r.class_id==91){if(seq)throw std::runtime_error("duplicate sequence collect");seq=&r;}
        }
        if(!page)return result;
        result.state=NativeExecutorImport::State::Unsupported;
        if(c.version.major!=3||c.version.minor!=9||(c.version.patch!=63&&c.version.patch!=60)||!seq)return result;
        auto get=[&](std::size_t p,std::size_t n,std::size_t e)->std::uint64_t{
            if(e>c.bytes.size()||p>e||n>e-p)throw std::runtime_error("truncated executor record");
            std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::to_integer<std::uint64_t>(c.bytes[p+i])<<(i*8);
            return v;
        };
        auto field=[&](const R& r,std::size_t off)->std::uint32_t{
            if(off>r.end_offset-r.payload_offset)throw std::runtime_error("invalid executor offset");
            return static_cast<std::uint32_t>(get(r.payload_offset+off,4,r.end_offset));
        };
        auto children=[&](const R& r,std::size_t off,unsigned expected,unsigned cap){
            const auto count=field(r,off);
            std::size_t p=r.payload_offset+off+4;
            if(count>cap||count>(r.end_offset-p)/4)throw std::runtime_error("invalid collection size");
            std::map<unsigned,R> out;
            for(unsigned i=0;i<count;++i){
                auto h=p;auto type=get(p,4,r.end_offset);p+=4;
                if(!type)continue;
                if(type!=expected)throw std::runtime_error("unexpected executor child");
                auto end=get(p,8,r.end_offset);p+=8;
                if(end<p||end>r.end_offset)throw std::runtime_error("invalid child endpoint");
                out.emplace(i,R{expected,h,p,static_cast<std::size_t>(end)});p=static_cast<std::size_t>(end);
            }
            if(p!=r.end_offset)throw std::runtime_error("unconsumed executor data");
            return out;
        };
        std::map<std::size_t,const gma2::SequenceEntry*> sequence_headers;
        for(const auto& s:sequences)sequence_headers.emplace(s.header_offset,&s);
        std::map<unsigned,const gma2::SequenceEntry*> refs;
        // Exact identity-bearing sequence records, linked by header to the
        // already loaded cue namespace, not by guessed ordinal.
        for(const auto& [pool_id,pool]:children(*seq,24,92,32)){
            (void)pool_id;
            for(const auto& [slot,s]:children(pool,32,93,10000)){
                (void)slot;
                auto it=sequence_headers.find(s.header_offset);
                if(it==sequence_headers.end())throw std::runtime_error("sequence identity not located");
                if(!refs.emplace(field(s,0),it->second).second)throw std::runtime_error("duplicate sequence identity");
            }
        }
        const auto pools=children(*page,24,103,32);
        auto pool=pools.find(1); // second positional collection: observed executor page namespace
        if(pool==pools.end())return result;
        auto pages=children(pool->second,32,104,999);
        for(const auto& [pg,r]:pages){
            // Only the verified unnamed page shape; named pages are not guessed.
            if(field(r,24)!=0)throw std::runtime_error("unverified named page encoding");
            auto records=children(r,48,105,220);
            if(field(r,48)!=220)throw std::runtime_error("unverified executor page width");
            for(const auto& [slot,e]:records){
                if(slot<200)continue;
                if(field(e,32)!=93){++result.unresolved;continue;}
                const auto ref=refs.find(field(e,36));
                if(ref==refs.end()){++result.unresolved;continue;}
                if(ref->second->position==0||ref->second->position>10000){++result.unresolved;continue;}
                auto index=static_cast<std::size_t>(pg)*30+slot-200;
                if(result.slots.size()<=index)result.slots.resize(index+1);
                auto& out=result.slots[index];
                out.sequence=static_cast<int>(ref->second->position);
                out.label=ref->second->name.value_or("SEQUENCE "+std::to_string(out.sequence));
                out.number=static_cast<int>(index+1);
                ++result.imported;
            }
        }
        // Every hole gets its own ordinal and stays unassigned.
        const auto n=std::max<std::size_t>(30,((result.slots.size()+29)/30)*30);
        result.slots.resize(n);
        for(std::size_t i=0;i<n;++i)if(result.slots[i].label.empty()){
            result.slots[i].sequence=0;result.slots[i].number=static_cast<int>(i+1);
        }
        result.state=NativeExecutorImport::State::Ok;
        return result;
    } catch(const std::exception&) {
        result.state=NativeExecutorImport::State::Unsupported;
        result.slots.clear();result.imported=0;
        return result;
    }
}
// No native page/unsupported page must never fabricate the one-sequence-per-
// executor fallback. An empty 30-slot view remains operable for local editing.
inline NativeExecutorImport install_native_executors(ExecutorBank& bank,
    const std::string& path, const std::vector<gma2::SequenceEntry>& sequences) {
    NativeExecutorImport result;
    try { result=decode_native_executors(gma2::read_container(path),sequences); }
    catch (const std::exception&) { result.state=NativeExecutorImport::State::Unsupported; }
    if(result.state==NativeExecutorImport::State::Ok)bank.restore_slots(result.slots, ExecutorAddressing::NativeButtons);
    else {
        std::vector<Executor> empty(30);
        for(std::size_t i=0;i<empty.size();++i){empty[i].number=static_cast<int>(i+1);empty[i].sequence=0;}
        bank.restore_slots(std::move(empty), ExecutorAddressing::NativeButtons);
    }
    return result;
}

}

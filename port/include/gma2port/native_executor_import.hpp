#pragma once

#include "gma2/container.hpp"
#include "gma2/cue.hpp"
#include "gma2/record.hpp"
#include "gma2port/executor.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace gma2port {

// Exact native assignments and page metadata. NativePhysical is a 220-wide
// positional page with the independently controlled 1..30, 101..130 and
// 201..220 domains, NOT aliases for a shared fader/button bank. A present
// native executor record can have no target, or an unresolved target.
// Function/fader/priority semantics are not decoded by assignment identity.
struct NativeExecutorImport {
    enum class State { Missing, Unsupported, Ok };
    State state=State::Missing;
    ExecutorAddressing addressing=ExecutorAddressing::NativeButtons;
    std::vector<Executor> slots;
    // Every explicitly present page, including unnamed/empty pages; an
    // absent key is a real null page, not another name for an empty page.
    std::map<std::size_t,std::string> page_labels;
    std::size_t unresolved=0,imported=0,unassigned_records=0;
    std::size_t declared_pages=0,omitted_pages=0,omitted_records=0,unverified_positions=0;
    std::vector<std::string> diagnostics;
};

namespace native_executor_detail {
using Record=gma2::RootRecord;
using Records=std::vector<Record>;

class Reader {
public:
    explicit Reader(const gma2::Container& source):bytes_(source.bytes){}
    [[nodiscard]] std::size_t size(const Record& r)const{
        return r.header_offset<=r.payload_offset&&r.payload_offset<=r.end_offset
               &&r.end_offset<=bytes_.size()?r.end_offset-r.payload_offset:0;
    }
    [[nodiscard]] bool has(const Record& r,std::size_t offset,std::size_t count)const{
        return r.header_offset<=r.payload_offset&&r.payload_offset<=r.end_offset
            &&r.end_offset<=bytes_.size()&&offset<=size(r)&&count<=size(r)-offset;
    }
    [[nodiscard]] std::optional<std::uint32_t> field(const Record& r,std::size_t offset)const{
        if(!has(r,offset,4))return {};
        return static_cast<std::uint32_t>(value(r.payload_offset+offset,4));
    }
    [[nodiscard]] bool is(const Record& r,std::size_t offset,std::uint32_t expected)const{
        const auto v=field(r,offset);return v&&*v==expected;
    }
    [[nodiscard]] std::optional<std::string> name(const Record& r,std::size_t offset)const{
        const auto n=field(r,offset);
        if(!n||*n>128||!has(r,offset+4,*n))return {};
        std::string result;result.reserve(*n);
        for(std::size_t i=0;i<*n;++i){
            const auto v=std::to_integer<unsigned char>(bytes_[r.payload_offset+offset+4+i]);
            if(v<32||v==127)return {};
            result.push_back(static_cast<char>(v));
        }
        return result;
    }
    // Counted positional records, including null slots. Modern absolute
    // u64 endpoints must stay inside and consume the exact parent record.
    [[nodiscard]] std::optional<Records> children(const Record& r,std::size_t offset,
                                      std::uint32_t expected,std::size_t cap)const{
        const auto n=field(r,offset);
        if(!n)return {};
        std::size_t p=r.payload_offset+offset+4;
        if(*n>cap||*n>(r.end_offset-p)/4)return {};
        Records result;result.reserve(*n);
        for(std::uint32_t i=0;i<*n;++i){
            if(r.end_offset-p<4)return {};
            const auto header=p;const auto type=static_cast<std::uint32_t>(value(p,4));p+=4;
            if(type==0){result.push_back({0,header,p,p});continue;}
            if(type!=expected||r.end_offset-p<8)return {};
            const auto end=value(p,8);p+=8;
            if(end<p||end>r.end_offset)return {};
            result.push_back({type,header,p,static_cast<std::size_t>(end)});
            p=static_cast<std::size_t>(end);
        }
        if(p!=r.end_offset)return {};
        return result;
    }
private:
    const std::vector<std::byte>& bytes_;
    [[nodiscard]] std::uint64_t value(std::size_t p,std::size_t n)const{
        std::uint64_t v=0;
        for(std::size_t i=0;i<n;++i)v|=std::to_integer<std::uint64_t>(bytes_[p+i])<<(i*8);
        return v;
    }
};

struct Page {
    std::string name;
    Records records;
};
using Pages=std::vector<std::optional<Page>>;

inline std::optional<Pages> parse_pages(const Reader& rd,const Records& pages,bool full){
    Pages result;result.reserve(pages.size());
    for(const auto& r:pages){
        if(!r.class_id){result.emplace_back();continue;}
        std::string name;
        std::size_t count_at=48;
        if(full){
            // Controlled named Page 2 proved LP32 at body+32. The three
            // reserved words after the name are zero; 220 child positions
            // follow at body+48+name.size(). body+24 is not the name length.
            auto label=rd.name(r,32);
            if(!label)return {};
            const auto after=36+label->size();
            if(!rd.is(r,after,0)||!rd.is(r,after+4,0)||!rd.is(r,after+8,0))return {};
            count_at=after+12;name=std::move(*label);
        }else{
            // The previously measured unnamed legacy button-only shape.
            // No named/other layout interpretation in this fallback.
            if(!rd.is(r,24,0)||!rd.is(r,32,0))return {};
        }
        auto records=rd.children(r,count_at,105,ExecutorBank::kPhysicalPageSize);
        if(!records||records->size()!=ExecutorBank::kPhysicalPageSize)return {};
        result.emplace_back(Page{std::move(name),std::move(*records)});
    }
    return result;
}

inline bool verified_physical(std::size_t zero){
    return zero<30||(zero>=100&&zero<130)||(zero>=200&&zero<220);
}
inline std::size_t present_span(const Pages& pages){
    for(auto i=pages.size();i>0;--i)if(pages[i-1])return i;
    return 0;
}

// Target identities are class93's own raw ID at body+0. Resolve only by
// that unique raw identity *and* its exact canonical sequence header; never
// by label, source positional slot, or vector ordering. A missing/ambiguous
// mapping leaves the independently present executor record unresolved.
inline std::map<std::uint32_t,const gma2::SequenceEntry*> sequence_refs(
        const Reader& rd,const Record* seq_root,
        const std::vector<gma2::SequenceEntry>& sequences,NativeExecutorImport& out){
    std::map<std::uint32_t,const gma2::SequenceEntry*> result;
    if(!seq_root){out.diagnostics.emplace_back("Native sequence identity collection unavailable");return result;}
    const auto pools=rd.children(*seq_root,24,92,32);
    if(!pools){out.diagnostics.emplace_back("Native sequence identity framing unsupported");return result;}
    std::map<std::size_t,const gma2::SequenceEntry*> canonical_headers;
    std::map<std::size_t,std::size_t> header_counts,positions;
    for(const auto& seq:sequences){
        ++header_counts[seq.header_offset];++positions[seq.position];
        canonical_headers.emplace(seq.header_offset,&seq);
    }
    std::map<std::uint32_t,std::vector<Record>> identities;
    for(const auto& pool:*pools){
        if(!pool.class_id)continue;
        const auto slots=rd.children(pool,32,93,10000);
        if(!slots){out.diagnostics.emplace_back("Native sequence pool framing unsupported");return {};}
        for(const auto& seq:*slots){
            if(!seq.class_id)continue;
            const auto id=rd.field(seq,0);
            if(!id){out.diagnostics.emplace_back("Native sequence identity is truncated");return {};}
            identities[*id].push_back(seq);
        }
    }
    for(const auto& [id,records]:identities){
        if(id==0||id==0xffffffffU||records.size()!=1)continue;
        const auto& raw=records.front();
        const auto it=canonical_headers.find(raw.header_offset);
        if(it==canonical_headers.end()||header_counts[raw.header_offset]!=1)continue;
        const auto* seq=it->second;
        if(seq->position==0||seq->position>10000||positions[seq->position]!=1)continue;
        result.emplace(id,seq);
    }
    return result;
}

inline void populate(NativeExecutorImport& result,const Reader& rd,const Record& r,
        std::size_t raw_slot,Executor& slot,
        const std::map<std::uint32_t,const gma2::SequenceEntry*>& refs){
    // Presence is not synonymous with a target. Controlled/older exact
    // class105 target class0/id=FFFFFFFF is the none sentinel. Keep that
    // record's existence and raw fields without inventing a sequence or a
    // verified function/control. Other nonzero or ambiguous targets are
    // explicitly occupied/unresolved, never a fake blank executor.
    slot.native_record_present=true;
    slot.native_controls_verified=false;
    const auto typ=rd.field(r,32);
    const auto id=rd.field(r,36);
    if(typ)slot.native_target_class=*typ;
    if(id)slot.native_target_id=*id;
    const bool verified_address=verified_physical(raw_slot);
    if(!verified_address)++result.unverified_positions;
    if(typ&&id&&*typ==0&&*id==0xffffffffU){
        slot.native_occupied=false;
        ++result.unassigned_records;
        return;
    }
    slot.native_occupied=true;
    if(!verified_address){
        slot.label="Native position (unverified)";++result.unresolved;return;
    }
    if(!typ||!id){
        slot.label="Native target (unreadable)";++result.unresolved;return;
    }
    if(*typ!=93){
        slot.label="Native target (unsupported)";++result.unresolved;return;
    }
    const auto target=refs.find(*id);
    if(target==refs.end()){
        slot.label="Native sequence (unresolved)";++result.unresolved;return;
    }
    slot.sequence=static_cast<int>(target->second->position);
    slot.label=target->second->name.value_or("SEQUENCE "+std::to_string(slot.sequence));
    if(slot.label.empty())slot.label="SEQUENCE "+std::to_string(slot.sequence);
    ++result.imported;
}
} // namespace native_executor_detail

inline NativeExecutorImport decode_native_executors(const gma2::Container& source,
        const std::vector<gma2::SequenceEntry>& sequences){
    using namespace native_executor_detail;
    NativeExecutorImport out;
    try{
        const auto roots=gma2::index_show_roots(source);
        const Record* page_root=nullptr;const Record* seq_root=nullptr;
        bool duplicate_sequence=false;
        for(const auto& r:roots){
            if(r.class_id==101){
                if(page_root)throw std::runtime_error("duplicate page collection");
                page_root=&r;
            }
            if(r.class_id==91){
                if(seq_root)duplicate_sequence=true;
                seq_root=&r;
            }
        }
        if(!page_root)return out;
        out.state=NativeExecutorImport::State::Unsupported;
        const auto v=gma2::parse_header(source.bytes);
        if(v.major!=3||v.minor!=9||v.legacy_encoding||(v.patch!=63&&v.patch!=60)){
            out.diagnostics.emplace_back("Native executor layout unsupported for this show version");
            return out;
        }
        // Controlled original 3.9.63.11 independently established both
        // physical domain endpoints and a distinctly named second page.
        // Authorized 3.9.60.38 source data independently corroborated every
        // full-width page/header/target offset, including all three domains.
        // Older same-patch builds without that exact evidence may still
        // use the conservative unnamed button-only decoder below.
        const bool full_version=(v.patch==63&&v.build==11)||(v.patch==60&&v.build==38);
        Reader rd(source);
        const auto pools=rd.children(*page_root,24,103,32);
        if(!pools||pools->size()<2||(*pools)[1].class_id!=103){
            out.diagnostics.emplace_back("Native executor page namespace unavailable");
            return out;
        }
        const auto raw_pages=rd.children((*pools)[1],32,104,999);
        if(!raw_pages){
            out.diagnostics.emplace_back("Native executor page collection framing unsupported");
            return out;
        }
        out.declared_pages=raw_pages->size();
        auto pages=full_version?parse_pages(rd,*raw_pages,true):std::optional<Pages>{};
        if(pages)out.addressing=ExecutorAddressing::NativePhysical;
        else{
            pages=parse_pages(rd,*raw_pages,false);
            if(!pages){
                out.diagnostics.emplace_back("Native executor page framing unsupported");
                return out;
            }
            out.addressing=ExecutorAddressing::NativeButtons;
            out.diagnostics.emplace_back("Native full physical executor framing not verified; button-only fallback");
        }
        const bool full=out.addressing==ExecutorAddressing::NativePhysical;
        const auto stride=full?ExecutorBank::kPhysicalPageSize:std::size_t{30};
        const auto limit=full?ExecutorBank::kMaxNativeSlots:ExecutorBank::kMaxSlots;
        const auto span=present_span(*pages);
        // Never truncate an authored high page or turn an explicit present
        // page into a null one. NativePhysical's independent bounded
        // capacity is large enough for all 999 native pages.
        if(span>limit/stride){
            out.omitted_pages=static_cast<std::size_t>(std::count_if(pages->begin(),pages->end(),
                [](const auto& p){return p.has_value();}));
            for(const auto& p:*pages)if(p)
                out.omitted_records+=static_cast<std::size_t>(std::count_if(
                    p->records.begin(),p->records.end(),[](const Record& r){return r.class_id!=0;}));
            out.diagnostics.emplace_back("Native executor page span exceeds supported capacity; no assignments projected");
            return out;
        }
        out.slots.resize(span*stride);
        for(std::size_t i=0;i<out.slots.size();++i)
            out.slots[i].number=static_cast<int>(i+1);
        auto refs=sequence_refs(rd,duplicate_sequence?nullptr:seq_root,sequences,out);
        for(std::size_t page=0;page<span;++page){
            if(!(*pages)[page])continue;
            const auto& p=*(*pages)[page];
            out.page_labels.emplace(page,p.name);
            for(std::size_t raw=0;raw<p.records.size();++raw){
                const auto& r=p.records[raw];
                if(!r.class_id)continue;
                if(!full&&raw<200){
                    ++out.omitted_records;continue;
                }
                const auto index=page*stride+(full?raw:raw-200);
                populate(out,rd,r,raw,out.slots[index],refs);
            }
        }
        if(out.omitted_records)
            out.diagnostics.emplace_back("Native executor records outside verified button-only fallback were not projected");
        if(out.unverified_positions)
            out.diagnostics.emplace_back("Native executor records at unverified physical positions retained unresolved/unassigned");
        out.state=NativeExecutorImport::State::Ok;
        return out;
    }catch(const std::exception&){
        out={};
        out.state=NativeExecutorImport::State::Unsupported;
        out.diagnostics.emplace_back("Native executor container framing unsupported");
        return out;
    }
}

// Unsupported/missing native framing must never fabricate one sequence per
// executor. Keep the prior editable empty fallback without claiming native
// assignments. Exact metadata remains in the decoder result.
inline NativeExecutorImport install_native_executors(ExecutorBank& bank,
        const std::string& path,const std::vector<gma2::SequenceEntry>& sequences){
    NativeExecutorImport out;
    try{out=decode_native_executors(gma2::read_container(path),sequences);}
    catch(const std::exception&){
        out.state=NativeExecutorImport::State::Unsupported;
        out.diagnostics.emplace_back("Native executor source unavailable");
    }
    if(out.state==NativeExecutorImport::State::Ok){
        bank.restore_slots(out.slots,out.addressing);
        if(out.addressing==ExecutorAddressing::NativePhysical){
            // Presence metadata is part of NativePhysical's addressing.
            // Legacy NativeButtons intentionally retains its former packed
            // page convention (the result still reports source presence).
            if(!bank.set_page_labels(out.page_labels)){
                out.state=NativeExecutorImport::State::Unsupported;
                out.diagnostics.emplace_back("Native executor page metadata could not be retained");
                std::vector<Executor> empty(30);
                for(std::size_t i=0;i<empty.size();++i)empty[i].number=static_cast<int>(i+1);
                bank.restore_slots(std::move(empty),ExecutorAddressing::NativeButtons);
            }
        }
    }else{
        std::vector<Executor> empty(30);
        for(std::size_t i=0;i<empty.size();++i)empty[i].number=static_cast<int>(i+1);
        bank.restore_slots(std::move(empty),ExecutorAddressing::NativeButtons);
        (void)bank.set_page_labels({});
    }
    return out;
}

} // namespace gma2port

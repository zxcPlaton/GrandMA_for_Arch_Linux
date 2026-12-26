#include "gma2port/native_info_notes.hpp"
#include "gma2/record.hpp"
#include "gma2/cue.hpp"
#include <algorithm>
#include <cstdint>
#include <exception>
#include <limits>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace gma2port {
namespace {
using R=gma2::RootRecord;
using Records=std::vector<R>;
using K=InfoObjectKind;

// Bounds mirror the independent native object decoders. In particular,
// never search arbitrary data for a marker string or infer a cue-part block
// from a plausible first record: its counted children must end exactly at
// the enclosing class95 endpoint.
constexpr std::size_t kMaxPoolSlots=32;
constexpr std::size_t kMaxSequenceSlots=10000;
constexpr std::size_t kMaxCueSlots=100000;
constexpr std::size_t kMaxPartSlots=1024;
constexpr std::size_t kMaxPartScan=16384;
constexpr std::size_t kDiagnosticLimit=4096;
constexpr std::size_t kMaxNameBytes=1024;
constexpr std::uint32_t kInfoTag=740341U;
enum class NoteVersion { ControlledFull, VerifiedEmptyOnly };

void diagnostic(NativeInfoNotes& out,std::string text) {
    if(out.diagnostics.size()<kDiagnosticLimit)
        out.diagnostics.push_back(std::move(text));
    else if(out.diagnostics.size()==kDiagnosticLimit)
        out.diagnostics.emplace_back("Additional native Info diagnostics suppressed");
}

std::string object_label(const InfoObjectKey& key) {
    std::string result=key.kind==K::Sequence?"Sequence ":"Cue ";
    result+=std::to_string(key.primary);
    if(key.kind==K::Cue)result+="."+std::to_string(key.secondary);
    return result;
}

class Reader {
public:
    explicit Reader(const gma2::Container& c):bytes_(c.bytes){}

    [[nodiscard]] bool valid(const R& r) const {
        return r.header_offset<=r.payload_offset&&r.payload_offset<=r.end_offset
            &&r.end_offset<=bytes_.size();
    }
    [[nodiscard]] std::size_t size(const R& r) const {
        return valid(r)?r.end_offset-r.payload_offset:0;
    }
    [[nodiscard]] bool has(const R& r,std::size_t off,std::size_t n) const {
        return valid(r)&&off<=size(r)&&n<=size(r)-off;
    }
    [[nodiscard]] std::optional<std::uint32_t> field(const R& r,std::size_t off) const {
        if(!has(r,off,4))return {};
        return static_cast<std::uint32_t>(value(r.payload_offset+off,4));
    }
    [[nodiscard]] std::optional<std::string_view> text(const R& r,std::size_t off,
                                                       std::size_t n) const {
        if(!has(r,off,n))return {};
        return std::string_view(reinterpret_cast<const char*>(bytes_.data()+r.payload_offset+off),n);
    }

    // Modern native counted block, including null slots. The endpoints are
    // absolute LE u64, not relative record lengths.
    [[nodiscard]] std::optional<Records> children(const R& r,std::size_t off,
                                      std::uint32_t expected,std::size_t cap) const {
        const auto count=field(r,off);
        if(!count)return {};
        std::size_t p=r.payload_offset+off+4;
        if(*count>cap||*count>(r.end_offset-p)/4)return {};
        Records result;result.reserve(*count);
        for(std::uint32_t i=0;i<*count;++i){
            if(r.end_offset-p<4)return {};
            const std::size_t header=p;
            const auto cls=static_cast<std::uint32_t>(value(p,4));
            p+=4;
            if(cls==0){result.push_back({0,header,p,p});continue;}
            if(cls!=expected||r.end_offset-p<8)return {};
            const auto end=value(p,8);
            p+=8;
            if(end<p||end>r.end_offset)return {};
            result.push_back({cls,header,p,static_cast<std::size_t>(end)});
            p=static_cast<std::size_t>(end);
        }
        if(p!=r.end_offset)return {};
        return result;
    }

private:
    const std::vector<std::byte>& bytes_;
    [[nodiscard]] std::uint64_t value(std::size_t p,std::size_t n) const {
        std::uint64_t out=0;
        for(std::size_t i=0;i<n;++i)
            out|=std::to_integer<std::uint64_t>(bytes_[p+i])<<(i*8);
        return out;
    }
};

bool is(const Reader& rd,const R& r,std::size_t off,std::uint32_t value){
    const auto f=rd.field(r,off);
    return f&&*f==value;
}

// Only the variable-length name field's *length* is needed; do not recover
// object names by searching for printable text in arbitrary body data.
std::optional<std::size_t> after_name(const Reader& rd,const R& r,std::size_t at) {
    const auto n=rd.field(r,at);
    if(!n||*n>kMaxNameBytes||!rd.has(r,at+4,*n))return {};
    return at+4+*n;
}

// Retain object availability only when the note itself passes UTF-8/control
// validation and storage limits. The refusal reason never includes text.
void install_note(NativeInfoNotes& out,const InfoObjectKey& key,std::string_view note) {
    std::string error;
    if(out.notes.set(key,note,error))out.known_objects.insert(key);
    else diagnostic(out,object_label(key)+": native Info text unsupported");
}

struct SequenceLayout {
    Records cues;
    std::optional<std::string_view> note;
};

// Controlled modern sequence grammar:
// name length +48, then base=52+name_len. At base+28 is the observed
// 0xffffffff sentinel; +32 is the presence flag. With flag 0 the following
// reserved u32 and the cue count are at +36/+40. With flag 1 the optional
// block is [1,0,variable,740341], then length at +48, text at +52,
// reserved u32, then the exact counted class95 cue records. The field
// immediately before the cue count was nonzero in one real sequence; its
// note is unknown even though its exact cue children can still be decoded.
std::optional<SequenceLayout> sequence_layout(const Reader& rd,const R& r,NoteVersion version) {
    const auto base=after_name(rd,r,48);
    if(!base||!is(rd,r,*base+28,0xffffffffU))return {};
    const auto flag=rd.field(r,*base+32);
    if(!flag||*flag>1)return {};
    std::size_t cue_offset=0;
    std::optional<std::string_view> note;
    if(*flag==0){
        cue_offset=*base+40;
        if(is(rd,r,*base+36,0))note=std::string_view{};
    }else{
        // 3.9.60.38 was independently checked against the exact empty
        // class93 shape only. Do not locate or expose a present note, or
        // infer its following cue count, using an unverified variant.
        if(version==NoteVersion::VerifiedEmptyOnly)return {};
        const auto len=rd.field(r,*base+48);
        if(!len||!rd.has(r,*base+52,*len))return {};
        const auto end=*base+52+*len;
        if(!rd.has(r,end,4))return {};
        cue_offset=end+4;
        if(*len<=2*kMaxInfoNoteBytes&&is(rd,r,*base+36,0)
                &&is(rd,r,*base+44,kInfoTag)&&is(rd,r,end,0))
            note=rd.text(r,*base+52,*len);
    }
    auto cues=rd.children(r,cue_offset,95,kMaxCueSlots);
    if(!cues)return {};
    return SequenceLayout{std::move(*cues),note};
}

// Cue payload contains variable data before its counted class96 part
// records. No invariant offset was established. Accept only one complete
// bounded child-block interpretation containing genuine part(s). Returning
// an empty/guessed block here would imply an unproven empty note.
std::optional<Records> unique_cue_parts(const Reader& rd,const R& cue) {
    std::optional<Records> found;
    if(rd.size(cue)<4)return {};
    const auto end=std::min(kMaxPartScan,rd.size(cue)-3);
    for(std::size_t off=0;off<end;++off){
        const auto count=rd.field(cue,off);
        if(!count||*count==0||*count>kMaxPartSlots
                ||*count>(rd.size(cue)-off-4)/4)continue;
        auto candidate=rd.children(cue,off,96,kMaxPartSlots);
        if(!candidate||std::none_of(candidate->begin(),candidate->end(),
                [](const R& r){return r.class_id==96;}))continue;
        if(found)return {}; // distinct exact interpretations: not verified
        found=std::move(candidate);
    }
    return found;
}

// Controlled single cue part: name length +32, base=36+name_len.
// Empty note: [0,0,0] at base+148..156 ending at base+160.
// Present note: [1,0,variable,740341] at base+148..160, length
// at +164, text at +168, two reserved zero u32s to the exact endpoint.
// Part variants without that framing are intentionally left unknown.
std::optional<std::string_view> part_note(const Reader& rd,const R& part,NoteVersion version) {
    const auto base=after_name(rd,part,32);
    if(!base)return {};
    const auto flag=rd.field(part,*base+148);
    if(!flag||*flag>1)return {};
    if(*flag==0){
        if(rd.size(part)!=*base+160||!is(rd,part,*base+152,0)
                ||!is(rd,part,*base+156,0))return {};
        return std::string_view{};
    }
    if(version==NoteVersion::VerifiedEmptyOnly)return {};
    if(!is(rd,part,*base+152,0)||!is(rd,part,*base+160,kInfoTag))return {};
    const auto len=rd.field(part,*base+164);
    if(!len||*len>2*kMaxInfoNoteBytes||!rd.has(part,*base+168,*len))return {};
    const auto end=*base+168+*len;
    if(rd.size(part)!=end+8||!is(rd,part,end,0)||!is(rd,part,end+4,0))return {};
    return rd.text(part,*base+168,*len);
}

} // namespace

NativeInfoNotes decode_native_info_notes(const gma2::Container& source) {
    NativeInfoNotes out;
    try{
        const auto v=gma2::parse_header(source.bytes);
        // The nonempty grammar was controlled in original 3.9.63.11.
        // Independent local structural validation of 3.9.60.38 proved
        // identical EMPTY sequence and single-part cue framing, but did
        // not establish its present-note variant. Never extrapolate it.
        if(v.major!=3||v.minor!=9||v.legacy_encoding){
            diagnostic(out,"Native Info note layout not verified for this show version");
            return out;
        }
        NoteVersion note_version;
        if(v.patch==63&&v.build==11)note_version=NoteVersion::ControlledFull;
        else if(v.patch==60&&v.build==38)note_version=NoteVersion::VerifiedEmptyOnly;
        else{
            diagnostic(out,"Native Info note layout not verified for this show version");
            return out;
        }
        const auto roots=gma2::index_show_roots(source);
        const R* root=nullptr;
        for(const auto& r:roots)if(r.class_id==91){
            if(root){diagnostic(out,"Duplicate native sequence collections");return out;}
            root=&r;
        }
        if(!root)return out;
        Reader rd(source);
        const auto pools=rd.children(*root,24,92,kMaxPoolSlots);
        if(!pools){diagnostic(out,"Native sequence collection layout unsupported");return out;}
        const R* pool=nullptr;
        for(const auto& r:*pools)if(r.class_id==92){
            if(pool){diagnostic(out,"Multiple native sequence pools not mapped");return out;}
            pool=&r;
        }
        if(!pool)return out;
        const auto sequences=rd.children(*pool,32,93,kMaxSequenceSlots);
        if(!sequences){diagnostic(out,"Native sequence pool framing unsupported");return out;}

        // The current Console's native cue loader numbers the canonical
        // live hierarchy, not the physical sparse pool slots. Rebuild that
        // same hierarchy from this exact immutable container and join the
        // independently validated records by absolute header offset. A raw
        // slot or a positional fallback would bind notes to a different
        // sequence after the first hole. Cue headers also have to match
        // inside their owning canonical sequence.
        const auto canonical=gma2::read_sequences(source);
        std::map<std::size_t,const gma2::SequenceEntry*> sequence_headers;
        for(std::size_t i=0;i<canonical.size();++i){
            const auto& entry=canonical[i];
            if(entry.position!=i+1
                    ||entry.position>static_cast<std::size_t>(std::numeric_limits<int>::max())
                    ||!sequence_headers.emplace(entry.header_offset,&entry).second){
                diagnostic(out,"Native Info canonical sequence addresses are ambiguous");
                return out;
            }
        }

        for(std::size_t slot=0;slot<sequences->size();++slot){
            const auto& r=(*sequences)[slot];
            if(r.class_id==0)continue;
            const auto source_slot=static_cast<int>(slot+1);
            const auto target=sequence_headers.find(r.header_offset);
            if(target==sequence_headers.end()){
                diagnostic(out,"Native Info source sequence slot "+std::to_string(source_slot)
                           +": no matching Console sequence header");
                continue;
            }
            const auto& entry=*target->second;
            const auto seq=static_cast<int>(entry.position);
            out.source_sequence_slots.emplace(source_slot,seq);
            const InfoObjectKey seq_key{K::Sequence,seq,0};
            auto layout=sequence_layout(rd,r,note_version);
            if(!layout){
                diagnostic(out,object_label(seq_key)+": native Info/sequence cue framing unsupported");
                continue;
            }
            if(layout->note)install_note(out,seq_key,*layout->note);
            else diagnostic(out,object_label(seq_key)+": native Info field framing unsupported");

            std::map<std::size_t,const gma2::CueEntry*> cue_headers;
            bool ambiguous=false;
            for(std::size_t i=0;i<entry.cues.size();++i){
                const auto& live=entry.cues[i];
                if(live.position!=i+1
                        ||live.position>static_cast<std::size_t>(std::numeric_limits<int>::max())
                        ||!cue_headers.emplace(live.header_offset,&live).second){
                    ambiguous=true;
                    break;
                }
            }
            if(ambiguous){
                diagnostic(out,object_label(seq_key)+": native Info canonical cue addresses are ambiguous");
                continue;
            }
            for(const auto& cue:layout->cues){
                if(cue.class_id==0)continue;
                const auto live=cue_headers.find(cue.header_offset);
                if(live==cue_headers.end()||live->second->body_size!=rd.size(cue)){
                    diagnostic(out,object_label(seq_key)+": native Info cue has no matching Console record");
                    continue;
                }
                const InfoObjectKey key{K::Cue,seq,static_cast<int>(live->second->position)};
                const auto parts=unique_cue_parts(rd,cue);
                if(!parts||parts->size()!=1||parts->front().class_id!=96){
                    diagnostic(out,object_label(key)+": native Info part layout unsupported");
                    continue;
                }
                const auto note=part_note(rd,parts->front(),note_version);
                if(note)install_note(out,key,*note);
                else diagnostic(out,object_label(key)+": native Info field framing unsupported");
            }
        }
        return out;
    }catch(const std::exception&){
        // Failed root indexing or another malformed native shape must never
        // leave a partial pool of supposedly known objects.
        out={};
        diagnostic(out,"Native Info container framing unsupported");
        return out;
    }
}
} // namespace gma2port

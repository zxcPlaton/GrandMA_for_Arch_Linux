#include "gma2port/native_layouts.hpp"
#include "gma2/record.hpp"
#include "gma2/tree.hpp"
#include "gma2/cue_levels.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace gma2port {
namespace {
using R=gma2::RootRecord;
using Records=std::vector<R>;
constexpr std::size_t kMaxDiagnostics=4096,kMaxUnknown=262144,kMaxTotalElements=262144;
constexpr std::size_t kMaxName=256,kGeometryStart=84,kGeometrySize=76;

class Reader {
public:
    explicit Reader(const gma2::Container& c):bytes_(c.bytes){}
    [[nodiscard]] bool valid(const R& r)const{
        return r.header_offset<=r.payload_offset&&r.payload_offset<=r.end_offset&&r.end_offset<=bytes_.size();
    }
    [[nodiscard]] std::size_t size(const R& r)const{return valid(r)?r.end_offset-r.payload_offset:0;}
    [[nodiscard]] bool has(const R& r,std::size_t off,std::size_t n)const{
        return valid(r)&&off<=size(r)&&n<=size(r)-off;
    }
    [[nodiscard]] std::optional<std::uint32_t> field(const R& r,std::size_t off)const{
        if(!has(r,off,4))return {};
        return static_cast<std::uint32_t>(value(r.payload_offset+off,4));
    }
    [[nodiscard]] std::optional<std::uint64_t> wide(const R& r,std::size_t off)const{
        if(!has(r,off,8))return {};
        return value(r.payload_offset+off,8);
    }
    [[nodiscard]] std::optional<float> real(const R& r,std::size_t off)const{
        auto f=field(r,off);if(!f)return {};return std::bit_cast<float>(*f);
    }
    [[nodiscard]] bool eq(const R& r,std::size_t off,std::uint32_t expected)const{return field(r,off)==expected;}
    [[nodiscard]] std::optional<std::string> name(const R& r,std::size_t off)const{
        const auto n=field(r,off);if(!n||*n>kMaxName||!has(r,off+4,*n))return {};
        std::string text; text.reserve(*n);
        for(std::size_t i=0;i<*n;++i){
            const auto c=std::to_integer<unsigned char>(bytes_[r.payload_offset+off+4+i]);
            if(c<32||c==127)return {};
            text.push_back(static_cast<char>(c));
        }
        // Inert bytes, not a locale/encoding guess. Existing renderer uses
        // its normal own text path. Never scan for a different candidate.
        return text;
    }
    // Counted modern children. Accept positional nulls; every non-null has
    // an absolute LE64 endpoint. The count must consume the enclosing record
    // EXACTLY. Unknown variant records can be preserved by class/location
    // without treating their payload as a known Layout or widget.
    [[nodiscard]] std::optional<Records> children(const R& r,std::size_t off,std::size_t cap)const{
        auto count=field(r,off);if(!count)return {};
        std::size_t p=r.payload_offset+off+4;
        if(*count>cap||*count>(r.end_offset-p)/4)return {};
        Records rows; rows.reserve(*count);
        for(std::uint32_t i=0;i<*count;++i){
            if(r.end_offset-p<4)return {};
            const std::size_t hdr=p;
            const auto cls=static_cast<std::uint32_t>(value(p,4));p+=4;
            if(!cls){rows.push_back({0,hdr,p,p});continue;}
            if(r.end_offset-p<8)return {};
            const auto end=value(p,8);p+=8;
            if(end<p||end>r.end_offset)return {};
            rows.push_back({cls,hdr,p,static_cast<std::size_t>(end)});
            p=static_cast<std::size_t>(end);
        }
        if(p!=r.end_offset)return {};
        return rows;
    }
private:
    const std::vector<std::byte>& bytes_;
    [[nodiscard]] std::uint64_t value(std::size_t p,std::size_t n)const{
        std::uint64_t v=0;
        for(std::size_t i=0;i<n;++i)v|=std::to_integer<std::uint64_t>(bytes_[p+i])<<(i*8);
        return v;
    }
};
void diagnostic(NativeLayouts& out,std::string text){
    if(out.diagnostics.size()<kMaxDiagnostics)out.diagnostics.push_back(std::move(text));
    else if(out.diagnostics.size()==kMaxDiagnostics)out.diagnostics.emplace_back("Additional native Layout diagnostics suppressed");
}
void unknown(NativeLayouts& out,const R& r,int slot,std::size_t element,std::uint32_t ref,bool geometry,std::string reason,
             std::optional<std::size_t> offset={}){
    if(out.unknown.size()<kMaxUnknown)out.unknown.push_back({slot,element,r.class_id,offset.value_or(r.header_offset),ref,geometry,std::move(reason)});
}
std::string prefix(int slot){return "Layout "+std::to_string(slot)+": ";}
void mark_unavailable(NativeLayouts& out,LayoutObject& o,const R& r,std::string why,std::size_t counted=0){
    o.completeness=LayoutCompleteness::Unavailable;o.elements.clear();o.unknown_items=counted;
    o.diagnostic=std::move(why);++out.unavailable_layouts;
    diagnostic(out,prefix(o.number)+o.diagnostic);
    unknown(out,r,o.number,0,0,false,o.diagnostic);
}

struct ResolvedReference {int key=0,public_id=0;bool channel=false;};
struct Owner {std::size_t fixture,record; ResolvedReference reference;};
using RefMap=std::map<std::uint32_t,ResolvedReference>;

// Public Fixture/Channel IDs occur in the measured class45 fixed prefix
// [LP32 name at +24, 0x30, fixture_id, channel_id]. A missing marker/name
// is not evidence that the object has ID zero. Identity/mapping comes from
// actual class46 reference plus canonical patch, never this display label.
ResolvedReference display_reference(const Reader& rd,const R& r){
    ResolvedReference ref;const auto name=rd.name(r,24);
    if(!name)return ref;
    const auto tail=28+name->size();
    if(!rd.eq(r,tail,0x30))return ref;
    const auto f=rd.field(r,tail+4),c=rd.field(r,tail+8);
    constexpr auto max=static_cast<std::uint32_t>(std::numeric_limits<int>::max());
    if(f&&*f&&*f<=max)ref.public_id=static_cast<int>(*f);
    else if(c&&*c&&*c<=max){ref.public_id=static_cast<int>(*c);ref.channel=true;}
    return ref;
}

// Cross-check the exact source's canonical internal fixture numbering (base
// order including refused known blocks) and the actual PatchTable. This is
// the same port interpretation as load_patch_from()/install_native_groups().
// Native class47 raw allocation values alone do NOT prove original actual
// physical DMX patch (the controlled fixtures were explicitly unpatched).
// An unpatched or multi-subfixture record is not representable by current
// programmer selection: retain its verified geometry but no active target.
RefMap references(const gma2::Container& source,const PatchTable& patch,NativeLayouts& out){
    const Reader rd(source);
    const auto tree=gma2::build_tree(source);
    auto blocks=gma2::resolve_native_patch(source,tree);
    std::vector<const gma2::NativeFixturePatch*> ordered;
    for(const auto& block:blocks)if(block.base)ordered.push_back(&block);
    std::stable_sort(ordered.begin(),ordered.end(),[](auto a,auto b){return a->base<b->base;});
    std::map<std::size_t,int> canonical_keys;
    for(std::size_t i=0;i<ordered.size();++i){
        const auto& b=*ordered[i];if(b.status!=gma2::NativePatchStatus::Valid||!b.fixture)continue;
        if(i>=static_cast<std::size_t>(std::numeric_limits<int>::max()))continue;
        const int key=static_cast<int>(i+1);
        const auto* entry=patch.find(key);
        if(!entry||entry->universe!=1||entry->address!=b.base||entry->footprint!=b.channels.size())continue;
        const auto display=display_reference(rd,b.fixture->record);
        // Where both sides carry a confirmed author-facing ID, they must
        // agree. Never substitute that displayed number for the internal key.
        if(display.public_id>0){
            const auto actual=display.channel?entry->channel_id:entry->fixture_id;
            if(actual&&actual!=static_cast<std::uint32_t>(display.public_id))continue;
        }
        canonical_keys.emplace(b.fixture->record.payload_offset,key);
    }
    std::map<std::uint32_t,std::vector<Owner>> owners;
    std::map<std::size_t,std::set<std::uint32_t>> fixture_links;
    std::set<std::size_t> bad;
    for(const auto& block:blocks){
        if(!block.fixture)continue;
        const auto& n=*block.fixture;const auto f=n.record.payload_offset;
        auto ref=display_reference(rd,n.record);
        if(auto it=canonical_keys.find(f);it!=canonical_keys.end()){
            ref.key=it->second;
            if(ref.public_id==0)if(const auto* entry=patch.find(ref.key)){
                const auto max=static_cast<std::uint32_t>(std::numeric_limits<int>::max());
                if(entry->fixture_id>0&&entry->fixture_id<=max)ref.public_id=static_cast<int>(entry->fixture_id);
                else if(entry->channel_id>0&&entry->channel_id<=max){ref.public_id=static_cast<int>(entry->channel_id);ref.channel=true;}
            }
        }
        std::optional<std::size_t> sentinel_inline;
        const auto own=[&](const R& sub){
            if(sub.class_id!=46||!rd.eq(sub,28,0x90)){bad.insert(f);return;}
            auto id=rd.field(sub,32);if(!id||!*id||*id==0xffffffffu){bad.insert(f);return;}
            bool identity=rd.eq(sub,36,*id);
            if(!identity&&rd.eq(sub,36,0xffffffffu)&&sentinel_inline==sub.payload_offset){
                // Independently controlled 3.9.63.11 sentinel variant:
                // the parent tail+36 holds the same native subfixture ID,
                // the class46 absolute endpoint is exact, and its +204
                // counted class47 children match the canonical port tree
                // by record header. No fallback to a raw ID or user ID.
                const auto channels=rd.children(sub,204,512);
                identity=channels&&!channels->empty()&&channels->size()==block.channels.size();
                if(identity)for(std::size_t i=0;i<channels->size();++i)
                    if((*channels)[i].class_id!=47||(*channels)[i].header_offset!=block.channels[i]->record.header_offset){identity=false;break;}
            }
            if(!identity){bad.insert(f);return;}
            auto& list=owners[*id];
            if(std::none_of(list.begin(),list.end(),[&](const Owner& old){return old.fixture==f&&old.record==sub.payload_offset;}))
                list.push_back({f,sub.payload_offset,ref});
            fixture_links[f].insert(*id);
        };
        // Same proven inline framing used by the existing Group/Stage
        // decoder. The generic tree may flatten a sole child, so also
        // validate its exact absolute endpoint independently.
        if(const auto len=rd.field(n.record,24);len&&rd.has(n.record,28,*len)){
            const std::size_t tail=28+static_cast<std::size_t>(*len);
            if(rd.has(n.record,tail,76)&&rd.eq(n.record,tail+64,46)){
                auto end=rd.wide(n.record,tail+68);
                if(end&&*end==n.record.end_offset){
                    const std::size_t header=f+tail+64;
                    const R sub{46,header,header+12,n.record.end_offset};
                    const auto id=rd.field(sub,32);
                    if(id&&*id&&rd.eq(n.record,tail,0x30)&&rd.eq(n.record,tail+36,*id)&&ref.public_id>0)
                        sentinel_inline=sub.payload_offset;
                    own(sub);
                }else bad.insert(f);
            }
        }
        for(const auto& child:n.children)if(child.record.class_id==46)own(child.record);
    }
    RefMap result;
    for(const auto& [id,list]:owners){
        if(list.size()!=1)continue;
        const auto& owner=list.front();
        auto ref=owner.reference;
        // A public label can remain known on an unpatched fixture, but
        // repeated native IDs or unknown part ownership must not acquire it.
        if(bad.count(owner.fixture)||fixture_links[owner.fixture].size()!=1)continue;
        result.emplace(id,ref);
    }
    if(!bad.empty())diagnostic(out,"Some native fixture substructure is ambiguous; unresolved Layout references remain inactive");
    return result;
}

struct GroupLayout {std::string name;std::vector<std::uint32_t> members;R data;};
std::optional<GroupLayout> group_layout(const Reader& rd,const R& group){
    auto name=rd.name(group,48);if(!name)return {};
    const std::size_t at=52+name->size();
    const auto count=rd.field(group,at);
    if(!count||*count>LayoutStore::kMaxElements||!rd.has(group,at+4,static_cast<std::size_t>(*count)*4))return {};
    std::vector<std::uint32_t> members;members.reserve(*count);
    std::set<std::uint32_t> seen;
    for(std::uint32_t i=0;i<*count;++i){
        auto id=rd.field(group,at+4+static_cast<std::size_t>(i)*4);
        if(!id||!*id||!seen.insert(*id).second)return {};
        members.push_back(*id);
    }
    const auto tail=at+4+static_cast<std::size_t>(*count)*4;
    if(!rd.eq(group,tail,0)||!rd.eq(group,tail+4,0))return {};
    const auto children=rd.children(group,tail+8,1);
    if(!children||children->size()!=1||children->front().class_id!=236)return {};
    return GroupLayout{std::move(*name),std::move(members),children->front()};
}
bool safe_geometry(LayoutElement& e,const Reader& rd,const R& data,std::size_t at){
    auto x=rd.real(data,at+8),y=rd.real(data,at+12),w=rd.real(data,at+16),h=rd.real(data,at+20);
    if(!x||!y||!w||!h)return false;
    e.x=*x;e.y=*y;e.width=*w;e.height=*h;
    // Before resolving a target, validate only as an explicit unknown
    // geometry placeholder. Never accept NaN/negative or invented extent.
    e.kind=LayoutElementKind::Unresolved;e.label="Unresolved native fixture";
    return e.valid();
}
bool controlled_prefix(const Reader& rd,const R& data){
    // Gauge/view-mode candidates were 1 and 2 in the controlled default.
    // The preceding shape/extra sections have no proven count grammar;
    // unknown nonzero values are refused rather than treating shifted
    // geometry as if it were the same 76-byte record sequence.
    return rd.eq(data,32,36)&&rd.eq(data,60,1)&&rd.eq(data,64,2)&&rd.eq(data,68,0)&&rd.eq(data,72,0)&&rd.eq(data,76,0);
}
bool known_settings(LayoutObject& o,const Reader& rd,const R& data){
    // Controlled XML verified black, visible marker and symmetric grid/snap
    // values. Axis assignment of unequal H/W and color semantics beyond
    // opaque black are not yet established. Keep explicit fallback here.
    auto gx=rd.real(data,44),gy=rd.real(data,48),sx=rd.real(data,52),sy=rd.real(data,56);
    if(!rd.eq(data,36,1)||!rd.eq(data,40,0xff000000u)||!gx||!gy||!sx||!sy||
       *gx!=*gy||*sx!=*sy||!std::isfinite(*gx)||!std::isfinite(*sx)||
       static_cast<double>(*gx)<.01||*gx>100000.f||static_cast<double>(*sx)<.01||*sx>100000.f){
        o.marker_visible=false;return false;
    }
    o.background=0;o.marker_visible=true;o.grid_x=*gx;o.grid_y=*gy;o.snap_x=*sx;o.snap_y=*sy;
    return true;
}

LayoutObject decode_group(const Reader& rd,const R& group,int number,const RefMap& refs,NativeLayouts& out,std::size_t& total){
    LayoutObject o;o.number=number;
    // Even when children are unsupported, keep the exact positively
    // recovered Group name and sparse occupied slot, not a fake empty slot.
    if(auto name=rd.name(group,48))o.name=std::move(*name);
    auto framed=group_layout(rd,group);
    if(!framed){mark_unavailable(out,o,group,"Native Layout Group framing unverified");return o;}
    const auto& data=framed->data;
    if(!controlled_prefix(rd,data)){
        mark_unavailable(out,o,data,"Native Layout shape or display-mode variant unverified; item count unknown");
        return o;
    }
    auto count=rd.field(data,80);
    if(!count||*count>LayoutStore::kMaxElements||static_cast<std::size_t>(*count)>kMaxTotalElements-total){
        mark_unavailable(out,o,data,"Native Layout fixture count outside verified budget");return o;
    }
    const std::size_t end=kGeometryStart+static_cast<std::size_t>(*count)*kGeometrySize;
    if(!rd.has(data,kGeometryStart,static_cast<std::size_t>(*count)*kGeometrySize)||
       !rd.eq(data,end,0)||!rd.eq(data,end+4,0)){
        mark_unavailable(out,o,data,"Native Layout fixture section endpoint unverified");return o;
    }
    auto styles=rd.children(data,end+8,LayoutStore::kMaxElements);
    if(!styles){mark_unavailable(out,o,data,"Native Layout style child framing unverified");return o;}
    bool unfamiliar_style=false;
    for(const auto& child:*styles)if(child.class_id!=0){
        if(child.class_id!=289){unfamiliar_style=true;unknown(out,child,number,0,0,false,"Native Layout extra/style child variant");}
        else unknown(out,child,number,0,0,false,"Native Layout style fields not decoded");
    }
    const bool settings=known_settings(o,rd,data);
    // Keep an exact fixture count from the counted list, but only use a
    // reference if the corresponding ID is present in the enclosing Group
    // member list and its own actual fixture owner was verified.
    const std::set<std::uint32_t> members(framed->members.begin(),framed->members.end());
    std::set<std::uint32_t> encountered,raw_seen;
    std::set<int> selected_keys;
    std::size_t unknown_count=0,unverified_records=0;
    for(std::uint32_t i=0;i<*count;++i){
        const std::size_t at=kGeometryStart+static_cast<std::size_t>(i)*kGeometrySize;
        // Controlled fixture record discriminator. Other kind/style
        // layouts may not share geometry offsets: preserve the position in
        // the source list and refuse the element without inventing a rect.
        if(!rd.eq(data,at,48)||!rd.eq(data,at+64,8)){
            ++unknown_count;++unverified_records;++out.unresolved_elements;
            unknown(out,data,number,static_cast<std::size_t>(i)+1,0,false,"Native Layout element kind/discriminator unverified",data.payload_offset+at);
            continue;
        }
        const auto ref=rd.field(data,at+68);
        if(ref)raw_seen.insert(*ref);
        LayoutElement e;e.element_id=i+1;
        if(!safe_geometry(e,rd,data,at)){
            ++unknown_count;++out.unresolved_elements;
            unknown(out,data,number,static_cast<std::size_t>(i)+1,ref.value_or(0),false,"Native Layout geometry invalid",data.payload_offset+at);
            continue;
        }
        auto resolved=ref?refs.find(*ref):refs.end();
        const bool member_ok=ref&&*ref&&members.count(*ref)&&encountered.insert(*ref).second;
        if(member_ok&&resolved!=refs.end()){
            e.display_id=resolved->second.public_id;
            if(resolved->second.key>0&&selected_keys.insert(resolved->second.key).second){
                e.kind=LayoutElementKind::Fixture;e.target=resolved->second.key;e.label.clear();
                ++out.resolved_elements;o.elements.push_back(std::move(e));continue;
            }
        }
        if(e.display_id>0){
            const bool channel=resolved!=refs.end()&&resolved->second.channel;
            e.label=std::string(channel?"Channel ":"Fixture ")+std::to_string(e.display_id)+" unresolved";
        }else e.label="Unresolved native reference "+std::to_string(ref.value_or(0));
        ++unknown_count;++out.unresolved_elements;
        unknown(out,data,number,static_cast<std::size_t>(i)+1,ref.value_or(0),true,"Native Layout reference has no unique represented fixture",data.payload_offset+at);
        o.elements.push_back(std::move(e));
    }
    // Include group members without a corresponding inline record. Their
    // references exist, but no geometry is invented for them.
    std::size_t unmatched_members=0;
    for(auto id:members)if(!raw_seen.count(id)){
        // An existing raw record with invalid geometry was already counted.
        // An unknown kind may be this same member, so do not sum overlapping
        // unknown counts as though they were distinct confirmed elements.
        ++unmatched_members;
        unknown(out,data,number,0,id,false,"Layout Group member has no verified inline geometry reference");
    }
    unknown_count+=unmatched_members>unverified_records?unmatched_members-unverified_records:0;
    total+=o.elements.size();
    // Even the default style wrappers have not been decoded. Preserve the
    // known geometry and real target selection, but do not claim a editable
    // round-trip of unverified native type/label/icon/other display fields.
    o.completeness=LayoutCompleteness::Partial;o.unknown_items=unknown_count;
    o.diagnostic="Native fixture geometry decoded; original style/options unverified";
    if(!settings)o.diagnostic+="; source grid/background variant unknown";
    if(unfamiliar_style)o.diagnostic+="; extra child variant retained as unknown";
    if(unknown_count)o.diagnostic+="; unresolved records/members at least "+std::to_string(unknown_count);
    diagnostic(out,prefix(number)+o.diagnostic);
    if(!o.valid()){
        // No malformed object may enter LayoutStore even if a future decoder
        // branch forgets to validate geometry or reference semantics.
        mark_unavailable(out,o,data,"Native Layout object failed model validation");
    }
    return o;
}
}

NativeLayouts decode_native_layouts(const gma2::Container& source,const PatchTable& patch){
    NativeLayouts out;
    try{
        const auto v=gma2::parse_header(source.bytes);
        if(v.major!=3||v.minor!=9||v.patch!=63||v.build!=11||v.legacy_encoding){
            diagnostic(out,"Native Layout grammar not verified for this show version");return out;
        }
        const auto roots=gma2::index_show_roots(source);
        const R* root=nullptr;
        for(const auto& r:roots)if(r.class_id==299){
            if(root){diagnostic(out,"Duplicate native Layout collections");return out;}
            root=&r;
        }
        if(!root){diagnostic(out,"Native Layout collection absent; pool availability unknown");return out;}
        const Reader rd(source);
        auto pools=rd.children(*root,24,1);
        if(!pools){diagnostic(out,"Native Layout collection framing unverified");return out;}
        if(pools->empty()||(pools->size()==1&&pools->front().class_id==0)){
            // Exact counted empty collection, not an absent root.
            out.pool_complete=true;return out;
        }
        if(pools->size()!=1||pools->front().class_id!=235){diagnostic(out,"Native Layout pool class unverified");return out;}
        const auto slots=rd.children(pools->front(),24,LayoutStore::kMaxLayouts);
        if(!slots){diagnostic(out,"Native Layout pool framing unverified");return out;}
        out.pool_complete=true;
        RefMap refs;
        if(std::any_of(slots->begin(),slots->end(),[](const R& r){return r.class_id==75;})){
            try{refs=references(source,patch,out);}
            catch(const std::exception&){diagnostic(out,"Native fixture ownership tree unavailable; preserving verified Layout geometry only");}
        }
        std::size_t total=0;
        for(std::size_t i=0;i<slots->size();++i){
            const auto& group=(*slots)[i];
            if(!group.class_id)continue;
            const int n=static_cast<int>(i+1);
            if(group.class_id!=75){
                LayoutObject o;o.number=n;out.pool_complete=false;
                mark_unavailable(out,o,group,"Native Layout pool slot class unverified");
                out.objects.emplace(n,std::move(o));continue;
            }
            auto o=decode_group(rd,group,n,refs,out,total);
            out.objects.emplace(n,std::move(o));
        }
        if(out.resolved_elements)diagnostic(out,"Native Layout targets use canonical port fixture identity only; original physical DMX patch state is not established by this decoder");
    }catch(const std::exception&){
        // A failed top-level parse is never a successful empty inventory.
        out.pool_complete=false;diagnostic(out,"Native Layout container or reference tree unavailable");
    }
    return out;
}

} // namespace gma2port

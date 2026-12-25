#include "gma2port/native_stage_positions.hpp"
#include <bit>
#include <cmath>
#include <functional>
#include <set>
#include <limits>
namespace gma2port {
namespace {
bool range(const gma2::Container& c,std::size_t begin,std::size_t end,std::size_t required){
    return begin<=end && end<=c.bytes.size() && required<=end-begin;
}
std::uint32_t u32(const gma2::Container& c,std::size_t pos){
    std::uint32_t v=0;
    for(unsigned i=0;i<4;++i)v|=std::to_integer<std::uint32_t>(c.bytes[pos+i])<<(i*8);
    return v;
}
std::uint64_t u64(const gma2::Container& c,std::size_t pos){
    return static_cast<std::uint64_t>(u32(c,pos))|(static_cast<std::uint64_t>(u32(c,pos+4))<<32);
}
float f32(const gma2::Container& c,std::size_t pos){return std::bit_cast<float>(u32(c,pos));}
std::optional<std::uint32_t> sub_id(const gma2::Container& c,std::size_t begin,std::size_t end){
    if(!range(c,begin,end,40)||u32(c,begin+28)!=0x90)return {};
    const auto id=u32(c,begin+32);
    if(!id||u32(c,begin+36)!=id)return {};
    return id;
}
}
std::map<std::size_t,StagePlacement> native_stage_positions(
    const gma2::Container& c,const std::vector<gma2::TreeNode>& roots){
    // One link must identify exactly one subfixture record and one position.
    // Deduplicate only the same structural byte offset, never repeated IDs.
    struct Ownership{std::size_t fixture,record;};
    std::map<std::uint32_t,std::vector<Ownership>> owners;
    std::map<std::size_t,std::set<std::uint32_t>> fixture_links;
    std::set<std::size_t> bad_fixtures;
    std::map<std::uint32_t,std::vector<std::optional<StagePlacement>>> positions;
    auto own=[&](std::size_t fixture,std::size_t start,std::size_t end){
        const auto id=sub_id(c,start,end);
        if(!id){bad_fixtures.insert(fixture);return;}
        auto& candidates=owners[*id];
        for(const auto& old:candidates)
            if(old.fixture==fixture&&old.record==start)return;
        candidates.push_back({fixture,start});
        fixture_links[fixture].insert(*id);
    };
    std::function<void(const gma2::TreeNode&)> visit=[&](const auto& n){
        const auto& r=n.record;const auto start=r.payload_offset,end=r.end_offset;
        if(r.class_id==45 && range(c,start,end,28)){
            const auto len=u32(c,start+24);
            if(len<=end-start-28){
                const auto tail=start+28+len;
                if(range(c,tail,end,76) && u32(c,tail+64)==46){
                    if(u64(c,tail+68)==end) own(start,tail+76,end);
                    else bad_fixtures.insert(start);
                }
            }
            for(const auto& child:n.children)
                if(child.record.class_id==46)
                    own(start,child.record.payload_offset,child.record.end_offset);
        }else if(r.class_id==59 && range(c,start,end,32)){
            // Shared StageItem layout: length-prefixed name, then fixed
            // fields. Validate the entire class59 tail, independent of name.
            const auto len=u32(c,start+28);
            if(len<=256 && len<=end-start-32){
                const auto tail=start+32+len;
                if(range(c,tail,end,88)){
                    const auto link=u32(c,tail+84);
                    if(link){
                        std::optional<StagePlacement> pos;
                        const float scale=f32(c,tail+64);
                        if(end-tail==96 && std::isfinite(scale) && scale>0 && scale<1000){
                            StagePlacement candidate{f32(c,tail+52),f32(c,tail+56),f32(c,tail+60),0,0,true};
                            if(valid_stage_placement(candidate))pos=candidate;
                        }
                        positions[link].push_back(pos);
                    }
                }
            }
        }
        for(const auto& child:n.children)visit(child);
    };
    for(const auto& root:roots)visit(root);
    std::map<std::size_t,StagePlacement> result;
    for(const auto& [fixture,links]:fixture_links){
        if(bad_fixtures.count(fixture))continue;
        std::optional<StagePlacement> placement;
        bool valid=true;
        for(auto id:links){
            const auto found=positions.find(id);
            if(owners[id].size()!=1 || found==positions.end() || found->second.size()!=1 ||
                !found->second.front()){valid=false;break;}
            const auto& p=*found->second.front();
            if(placement && *placement!=p){valid=false;break;}
            placement=p;
        }
        if(valid&&placement)result.emplace(fixture,*placement);
    }
    return result;
}
}

#include "gma2port/native_channel_attributes.hpp"
#include <functional>
#include <set>
namespace gma2port {
namespace {
bool readable(const gma2::Container& c,const gma2::RootRecord& r,std::size_t n){
    return r.payload_offset<=r.end_offset && r.end_offset<=c.bytes.size() &&
           n<=r.end_offset-r.payload_offset;
}
std::uint32_t word(const gma2::Container& c,std::size_t at){
    std::uint32_t v=0;
    for(unsigned i=0;i<4;++i)v|=std::to_integer<std::uint32_t>(c.bytes[at+i])<<(8*i);
    return v;
}
}
NativeChannelAttributes native_channel_definitions(
    const gma2::Container& c,const std::vector<gma2::TreeNode>& roots,
    const std::vector<std::string>& names,const std::vector<std::uint32_t>& ids){
    std::map<std::uint32_t,std::string> attributes;
    std::set<std::uint32_t> ambiguous_attrs, seen_ids, ambiguous_defs;
    if(names.size()!=ids.size())return {};
    for(std::size_t i=0;i<names.size();++i){
        if(ids[i]==0xffffffffu || names[i].empty())continue;
        if(!attributes.emplace(ids[i],names[i]).second)ambiguous_attrs.insert(ids[i]);
    }
    NativeChannelAttributes result;
    std::function<void(const gma2::TreeNode&)> visit=[&](const auto& n){
        const auto& r=n.record;
        if(r.class_id==38 && readable(c,r,36)){
            const auto p=r.payload_offset;
            const auto id=word(c,p+28);
            if(word(c,p+24)==0x34 && id!=0xffffffffu && word(c,p+32)==id){
                if(!seen_ids.insert(id).second)ambiguous_defs.insert(id);
                if(readable(c,r,84)){
                    const auto attr=word(c,p+80);
                    const auto found=attributes.find(attr);
                    if(found!=attributes.end()&&!ambiguous_attrs.count(attr))
                        result.emplace(id,found->second);
                }
            }
        }
        for(const auto& ch:n.children)visit(ch);
    };
    for(const auto& root:roots)visit(root);
    for(auto id:ambiguous_defs)result.erase(id);
    return result;
}
std::optional<std::string> native_channel_attribute(const gma2::Container& c,
    const gma2::TreeNode& n,const NativeChannelAttributes& definitions){
    const auto& r=n.record;
    if(r.class_id!=47 || !readable(c,r,40))return {};
    const auto p=r.payload_offset;
    if(word(c,p+24)!=0x20 || word(c,p+28)!=word(c,p+32))return {};
    const auto it=definitions.find(word(c,p+36));
    if(it==definitions.end())return {};
    return it->second;
}
}

#include "gma2/root_start.hpp"
#include "gma2/binary_reader.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>
namespace gma2 {
namespace {
bool is_version(const Version& v,unsigned major,unsigned minor){return v.major==major&&v.minor==minor&&v.patch==0&&v.build==0;}
std::uint32_t read_base(BinaryReader& reader,bool old,std::vector<std::byte>& destination){
 const auto base=reader.read_bytes(old?16:24);destination.assign(base.begin(),base.end());
 BinaryReader flags_reader(base.subspan(8,4));const auto flags=flags_reader.read_u32();
 if((flags&0x4000U)!=0)(void)reader.read_bytes(16);
 return flags;
}
std::array<std::uint32_t,2> read_time(BinaryReader& reader){const auto a=reader.read_u32(),b=reader.read_u32();return {a,b};}
std::vector<InfoEntry> read_info(BinaryReader& reader,std::size_t limit){
 // 1401a3b00's list vtable 140d8a388 +28 -> 1401a3de0, stored format 3.0.
 const auto count=reader.read_u32();
 if(count>limit||count>reader.remaining()/16)throw std::runtime_error("Invalid or oversized inherited-info count");
 std::vector<InfoEntry> entries;
 for(std::uint32_t i=0;i<count;i++){
  const auto field=reader.read_u32();const auto time=read_time(reader);auto text=reader.read_ma_string();
  entries.push_back({field,time,std::move(text)});
 }
 return entries;
}
std::vector<RootRecord> read_children(BinaryReader& reader,const RootRecord& parent,bool old,std::uint32_t flags,std::size_t limit){
 std::vector<RootRecord> children;
 if((flags&0x20000000U)!=0)return children;
 const auto count=reader.read_u32();
 if(count>limit||count>reader.remaining()/4)throw std::runtime_error("Invalid or oversized object child count");
 for(std::uint32_t i=0;i<count;i++){
  const auto offset=parent.payload_offset+reader.position();const auto id=reader.read_u32();
  if(id==0){const auto end=parent.payload_offset+reader.position();children.push_back({0,offset,end,end});continue;}
  const auto endpoint=old?static_cast<std::uint64_t>(reader.read_u32()):reader.read_u64();
  const auto payload=parent.payload_offset+reader.position();
  if(endpoint<payload||endpoint>parent.end_offset)throw std::runtime_error("Child endpoint lies outside its parent");
  const auto end=static_cast<std::size_t>(endpoint);children.push_back({id,offset,payload,end});(void)reader.read_bytes(end-payload);
 }
 return children;
}
void exact_end(const BinaryReader& reader){if(reader.remaining()!=0)throw std::runtime_error("Object grammar did not reach its exact end");}
}
ShowHistory read_show_history(const Container& container,const RootRecord& record,std::size_t max_children,std::size_t max_info_entries){
 if(!is_version(parse_header(container.bytes),3,0))throw std::runtime_error("Show-history decoder supports stored format 3.0.0.0 only");
 if(record.class_id!=258||record.header_offset>record.payload_offset||record.payload_offset-record.header_offset!=12||record.payload_offset>record.end_offset||record.end_offset>container.bytes.size())
  throw std::runtime_error("Invalid show-history record bounds/type");
 BinaryReader framing(std::span<const std::byte>(container.bytes).subspan(record.header_offset,12));
 if(framing.read_u32()!=258||framing.read_u64()!=record.end_offset)throw std::runtime_error("Show-history framing does not match the record");
 BinaryReader reader(std::span<const std::byte>(container.bytes).subspan(record.payload_offset,record.end_offset-record.payload_offset));
 ShowHistory result;result.record=record;result.flags=read_base(reader,false,result.base_header);
 // Virtual +278 -> 1402d7640; nested producer version has its own normalization.
 result.producer_version=decode_version_word(reader.read_u32());result.opaque_field=reader.read_u32();result.packed_time=read_time(reader);
 result.text=reader.read_ma_string();result.info=read_info(reader,max_info_entries);result.inherited_scalar=reader.read_u32();
 result.children=read_children(reader,record,false,result.flags,max_children);exact_end(reader);return result;
}
RootStartMetadata read_root_start(const Container& container,std::size_t max_children,std::size_t max_info_entries){
 const auto version=parse_header(container.bytes);const bool old=is_version(version,1,2),modern=is_version(version,3,0);
 if(!old&&!modern)throw std::runtime_error("Root-start decoder does not yet support this stored format version");
 const auto roots=index_show_roots(container);
 const auto found=std::find_if(roots.begin(),roots.end(),[](const RootRecord& record){return record.class_id==2;});
 if(found==roots.end())throw std::runtime_error("Show has no DB_ROOT_START record");
 const auto& root=*found;
 BinaryReader reader(std::span<const std::byte>(container.bytes).subspan(root.payload_offset,root.end_offset-root.payload_offset));
 RootStartMetadata result;result.format=version;result.flags=read_base(reader,old,result.base_header);
 // 1402d66d0 after the common base header, no identity words for this class/category.
 result.opaque_word=reader.read_u64();result.text=reader.read_ma_string();
 if(old)result.legacy_text=reader.read_ma_string();
 result.opaque_scalars[0]=reader.read_u32();
 if(modern){
  result.opaque_scalars[1]=reader.read_u32();result.opaque_scalars[2]=reader.read_u32();result.packed_time=read_time(reader);
  result.info=read_info(reader,max_info_entries);result.inherited_scalar=reader.read_u32();
 }
 result.children=read_children(reader,root,old,result.flags,max_children);exact_end(reader);
 if(modern)for(const auto& child:result.children)if(child.class_id==258)result.history.push_back(read_show_history(container,child,max_children,max_info_entries));
 return result;
}
}

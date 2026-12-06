#include "gma2/record.hpp"
#include "gma2/binary_reader.hpp"
#include <limits>
#include <stdexcept>
namespace gma2 {
namespace {
std::uint32_t packed_version(const Version& v){
 return (static_cast<std::uint32_t>(v.major)<<24U)|(static_cast<std::uint32_t>(v.minor)<<16U)|(static_cast<std::uint32_t>(v.patch)<<8U)|v.build;
}
}
std::vector<RootRecord> index_show_roots(const Container& container,std::size_t max_records){
 const auto version=parse_header(container.bytes);
 const auto width=packed_version(version)<0x02075300U?4U:8U;
 BinaryReader reader(std::span<const std::byte>(container.bytes).subspan(12));
 std::vector<RootRecord> records;
 while(reader.remaining()!=0){
  const auto offset=12+reader.position();
  if(records.size()>=max_records)throw std::runtime_error("Show exceeds configured root-record limit");
  const auto id=reader.read_u32();
  // Null children have a special grammar. This routine indexes non-null top-level records only.
  if(id==0)throw std::runtime_error("Null record is not a supported top-level object");
  const auto endpoint=width==4?static_cast<std::uint64_t>(reader.read_u32()):reader.read_u64();
  const auto payload=12+reader.position();
  if(endpoint>std::numeric_limits<std::size_t>::max()||endpoint>container.bytes.size()||endpoint<payload)
   throw std::runtime_error("Invalid absolute show record endpoint");
  const auto end=static_cast<std::size_t>(endpoint);
  records.push_back({id,offset,payload,end});
  (void)reader.read_bytes(end-payload);
 }
 return records;
}
}

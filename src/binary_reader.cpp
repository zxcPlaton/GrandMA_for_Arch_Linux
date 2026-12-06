#include "gma2/binary_reader.hpp"
#include <stdexcept>
namespace gma2 {
std::span<const std::byte> BinaryReader::read_bytes(std::size_t count){
 if(count>remaining())throw std::runtime_error("Truncated binary object field");
 const auto result=bytes_.subspan(position_,count);position_+=count;return result;
}
std::uint32_t BinaryReader::read_u32(){
 const auto bytes=read_bytes(4);std::uint32_t value=0;
 for(std::size_t i=0;i<bytes.size();i++)value|=static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[i]))<<(8U*i);
 return value;
}
std::uint64_t BinaryReader::read_u64(){
 const auto bytes=read_bytes(8);std::uint64_t value=0;
 for(std::size_t i=0;i<bytes.size();i++)value|=static_cast<std::uint64_t>(std::to_integer<unsigned char>(bytes[i]))<<(8U*i);
 return value;
}
std::optional<std::string> BinaryReader::read_ma_string(std::size_t max_bytes){
 auto count=read_u32();if((count>>24U)==0x53U)count&=0xffffffU;
 if(count==0||(count&0x80000000U)!=0)return std::nullopt;
 if(count>max_bytes)throw std::runtime_error("String exceeds configured byte limit");
 const auto data=read_bytes(count);
 return std::string(reinterpret_cast<const char*>(data.data()),data.size());
}
}

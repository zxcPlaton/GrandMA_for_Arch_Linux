#include "gma2/container.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <utility>
#include <zlib.h>
namespace gma2 {
std::string Version::text() const {
 return std::to_string(major)+"."+std::to_string(minor)+"."+std::to_string(patch)+"."+std::to_string(build);
}
Version decode_version_word(std::uint32_t word) {
 auto byte=[&](unsigned shift){return static_cast<std::uint8_t>((word>>shift)&255U);};
 if(byte(24)!=0)return {byte(24),byte(16),byte(8),byte(0),false};
 const auto legacy=word&0xffffU;
 return {byte(16),static_cast<std::uint8_t>(legacy/100U),static_cast<std::uint8_t>(legacy%100U),0,true};
}
Version parse_header(std::span<const std::byte> data) {
 constexpr std::array<std::byte,8> magic{std::byte{'M'},std::byte{'A'},std::byte{' '},std::byte{'D'},std::byte{'A'},std::byte{'T'},std::byte{'A'},std::byte{0}};
 if(data.size()<12)throw std::runtime_error("Truncated MA DATA header");
 if(!std::equal(magic.begin(),magic.end(),data.begin()))throw std::runtime_error("Invalid MA DATA signature");
 std::uint32_t word=0;
 for(unsigned i=0;i<4;i++)word|=static_cast<std::uint32_t>(std::to_integer<unsigned char>(data[8+i]))<<(i*8U);
 return decode_version_word(word);
}
Container read_container(const std::filesystem::path& file,std::size_t limit) {
 if(limit<12)throw std::invalid_argument("Container byte limit must allow its header");
 std::ifstream probe(file,std::ios::binary);std::array<unsigned char,2> prefix{};
 if(!probe.read(reinterpret_cast<char*>(prefix.data()),2))throw std::runtime_error("Cannot read container prefix");
 probe.close();
 const bool gzip=prefix[0]==0x1f&&prefix[1]==0x8b;
 using Stream=std::unique_ptr<gzFile_s,decltype(&gzclose)>;
 Stream stream(gzopen(file.c_str(),"rb"),&gzclose);
 if(!stream)throw std::runtime_error("Cannot open container");
 std::vector<std::byte> data;std::array<std::byte,65536> chunk{};
 for(;;){
  const int count=gzread(stream.get(),chunk.data(),static_cast<unsigned>(chunk.size()));
  if(count<0){int code=0;const char* error=gzerror(stream.get(),&code);throw std::runtime_error(std::string("Container decompression failed: ")+error);}
  if(count==0){
   int code=0;const char* error=gzerror(stream.get(),&code);
   if(code!=Z_OK&&code!=Z_STREAM_END)throw std::runtime_error(std::string("Incomplete container stream: ")+error);
   break;
  }
  const auto n=static_cast<std::size_t>(count);
  if(n>limit-data.size())throw std::runtime_error("Container exceeds configured byte limit");
  data.insert(data.end(),chunk.begin(),chunk.begin()+count);
 }
 const auto version=parse_header(data);
 return {version,std::move(data),gzip};
}
}

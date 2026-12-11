#include "gma2/binary_reader.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F action){bool thrown=false;try{action();}catch(const std::runtime_error&){thrown=true;}require(thrown,"Invalid binary field accepted");}
std::vector<std::byte> field(std::uint32_t length,std::initializer_list<unsigned char> data={}){
 std::vector<std::byte> result;
 for(unsigned i=0;i<4;i++)result.push_back(static_cast<std::byte>((length>>(8U*i))&255U));
 for(auto b:data)result.push_back(static_cast<std::byte>(b));
 return result;
}
}
int main(){try{
 const std::array<std::byte,8> little{std::byte{1},std::byte{2},std::byte{3},std::byte{4},std::byte{5},std::byte{6},std::byte{7},std::byte{8}};
 gma2::BinaryReader number(little);require(number.read_u64()==0x0807060504030201ULL,"64-bit endianness mismatch");
 rejects([&]{(void)number.read_u32();});require(number.position()==8,"Truncated fixed read advanced the cursor");
 for(auto count:{0U,0xffffffffU,0x80000000U,0x53000000U}){
  const auto bytes=field(count);gma2::BinaryReader reader(bytes);
  require(!reader.read_ma_string().has_value()&&reader.remaining()==0,"Null string representation mismatch");
 }
 for(auto count:{3U,0x53000003U}){
  const auto bytes=field(count,{'a',0,0xff});gma2::BinaryReader reader(bytes);const auto value=reader.read_ma_string();
  require(value&&*value==std::string("a\0\xff",3)&&reader.remaining()==0,"String bytes were changed");
 }
 for(std::size_t n=0;n<7;n++){
  auto bytes=field(3,{'a','b','c'});bytes.resize(n);gma2::BinaryReader reader(bytes);
  rejects([&]{(void)reader.read_ma_string();});
 }
 const auto bytes=field(3,{'a','b','c'});gma2::BinaryReader limited(bytes);
 rejects([&]{(void)limited.read_ma_string(2);});
 const auto huge=field(0x7fffffffU);gma2::BinaryReader bounded(huge);
 rejects([&]{(void)bounded.read_ma_string(std::numeric_limits<std::size_t>::max());});
 gma2::BinaryReader slice(little);require(slice.read_bytes(3).size()==3&&slice.position()==3&&slice.remaining()==5,"Slice position mismatch");
 rejects([&]{(void)slice.read_bytes(std::numeric_limits<std::size_t>::max());});require(slice.position()==3,"Failed slice advanced position");
 std::cout<<"Binary reader tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

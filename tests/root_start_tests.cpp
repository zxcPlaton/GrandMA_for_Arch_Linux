#include "gma2/root_start.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>
namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F action){bool rejected=false;try{action();}catch(const std::runtime_error&){rejected=true;}require(rejected,"Invalid root metadata accepted");}
void append(std::vector<std::byte>& bytes,std::uint64_t value,unsigned width){for(unsigned i=0;i<width;i++)bytes.push_back(static_cast<std::byte>((value>>(8U*i))&255U));}
void patch(std::vector<std::byte>& bytes,std::size_t offset,std::uint64_t value,unsigned width){for(unsigned i=0;i<width;i++)bytes.at(offset+i)=static_cast<std::byte>((value>>(8U*i))&255U);}
gma2::Container fixture(bool modern,bool extra,std::uint32_t child){
 std::vector<std::byte> b{std::byte{'M'},std::byte{'A'},std::byte{' '},std::byte{'D'},std::byte{'A'},std::byte{'T'},std::byte{'A'},std::byte{0}};
 append(b,modern?0x03000000U:0x01020000U,4);append(b,2,4);const unsigned width=modern?8:4;append(b,0,width);
 const auto base=b.size();
 for(unsigned i=0;i<(modern?24U:16U);++i)b.push_back(std::byte{0});
 if(extra){patch(b,base+8,0x4000,4);for(unsigned i=0;i<16;++i)b.push_back(std::byte{0});}
 append(b,0x1234567812345678ULL,8);append(b,0,4);if(!modern)append(b,0xffffffffU,4);append(b,123,4);
 if(modern){append(b,456,4);append(b,789,4);append(b,321,4);append(b,654,4);append(b,0,4);append(b,0,4);}
 append(b,child==1?0:1,4);
 if(child!=1){append(b,child,4);if(child!=0){append(b,b.size()+width+3,width);append(b,0xabcdef,3);}}
 patch(b,16,b.size(),width);return {gma2::parse_header(b),std::move(b),false};
}
}
int main(int argc,char** argv){try{
 for(bool modern:{false,true})for(bool extra:{false,true})for(auto child:{0U,1U,70000U}){
  const auto c=fixture(modern,extra,child);const auto root=gma2::read_root_start(c);
  require(root.opaque_word==0x1234567812345678ULL&&root.opaque_scalars[0]==123,"Decoded root scalar mismatch");
  require(!root.text&&(!modern?!root.legacy_text:true),"Null strings were changed");
  require(root.base_header.size()==(modern?24U:16U),"Base-header size mismatch");
  require(root.flags==(extra?0x4000U:0U),"Optional header flag mismatch");
  require(root.children.size()==(child==1?0U:1U),"Child count mismatch");
  if(child!=1)require(root.children.front().class_id==child&&root.children.front().end_offset==c.bytes.size(),"Child bounds/ID mismatch");
  if(modern)require(root.packed_time&&(*root.packed_time)[1]==654&&root.opaque_scalars[2]==789,"Modern fields mismatch");
 }
 for(bool modern:{false,true}){
  const auto original=fixture(modern,false,1);const unsigned width=modern?8:4;
  for(std::size_t n=16+width;n<original.bytes.size();n++){
   auto bad=original;bad.bytes.resize(n);patch(bad.bytes,16,n,width);rejects([&]{(void)gma2::read_root_start(bad);});
  }
  auto bad=fixture(modern,false,70000);rejects([&]{(void)gma2::read_root_start(bad,0);});
  patch(bad.bytes,bad.bytes.size()-3-width,0xffffffffffffffffULL,width);rejects([&]{(void)gma2::read_root_start(bad);});
  bad=original;patch(bad.bytes,bad.bytes.size()-4,0xffffffffU,4);rejects([&]{(void)gma2::read_root_start(bad);});
 }
 auto bad=fixture(true,false,1);patch(bad.bytes,bad.bytes.size()-12,1,4);rejects([&]{(void)gma2::read_root_start(bad);});
 bad=fixture(true,false,1);patch(bad.bytes,8,0x03010000U,4);rejects([&]{(void)gma2::read_root_start(bad);});
 if(argc==3){
  const auto old=gma2::read_root_start(gma2::read_container(argv[1]));
  const auto modern_container=gma2::read_container(argv[2]);
  const auto modern=gma2::read_root_start(modern_container);
  require(old.opaque_word==0x4a7b18b8aed01f00ULL&&old.flags==0x02000000U&&old.opaque_scalars[0]==2559&&old.children.empty(),"Old official root metadata mismatch");
  require(modern.opaque_word==0x5151fea16c8a6a20ULL&&modern.flags==0x10000U&&modern.opaque_scalars[0]==3282&&modern.opaque_scalars[2]==16235,"Modern official root fields mismatch");
  require(modern.children.size()==7&&modern.children.front().header_offset==92&&modern.children.back().end_offset==715,"Official history-child bounds mismatch");
  for(const auto& child:modern.children)require(child.class_id==258,"Official child is not DB_SHOW_HISTORY");
  require(modern.history.size()==7,"Official history was not decoded");
  const auto& first=modern.history.front();
  require(first.producer_version.text()=="2.8.0.0","Nested producer version mismatch");
  require(first.text&&first.text->size()==20&&first.text->substr(0,15)=="gma2_start_show","History filename bytes mismatch");
  for(std::size_t i=15;i<first.text->size();i++)require((*first.text)[i]=='\0',"History filename padding was changed");
  require(first.info.size()==1&&first.info.front().text=="Showfile Created","Official history note mismatch");
  rejects([&]{(void)gma2::read_root_start(modern_container,100000,0);});
  auto invalid_record=modern.children.front();invalid_record.class_id=0;
  rejects([&]{(void)gma2::read_show_history(modern_container,invalid_record);});
  invalid_record=modern.children.front();invalid_record.end_offset=invalid_record.payload_offset-1;
  rejects([&]{(void)gma2::read_show_history(modern_container,invalid_record);});
  invalid_record=modern.children.front();invalid_record.payload_offset++;
  rejects([&]{(void)gma2::read_show_history(modern_container,invalid_record);});
  auto invalid_container=modern_container;patch(invalid_container.bytes,first.record.header_offset,2,4);
  rejects([&]{(void)gma2::read_show_history(invalid_container,first.record);});
  std::cout<<"Official root-start metadata and seven history objects checked; exact text bytes and nested version verified\n";
 }else if(argc!=1)throw std::runtime_error("Expected no arguments or two official demos");
 std::cout<<"Root-start tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

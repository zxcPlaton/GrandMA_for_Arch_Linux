#include "gma2/record.hpp"
#include "gma2/class_catalog.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>
namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F action){bool thrown=false;try{action();}catch(const std::exception&){thrown=true;}require(thrown,"Malformed root stream accepted");}
void append(std::vector<std::byte>& bytes,std::uint64_t n,unsigned width){for(unsigned i=0;i<width;i++)bytes.push_back(static_cast<std::byte>((n>>(i*8U))&255U));}
gma2::Container make(std::uint32_t version,unsigned width){
 std::vector<std::byte> bytes{std::byte{'M'},std::byte{'A'},std::byte{' '},std::byte{'D'},std::byte{'A'},std::byte{'T'},std::byte{'A'},std::byte{0}};
 append(bytes,version,4);append(bytes,2,4);append(bytes,12+4+width+3,width);
 append(bytes,0xabcdef,3);append(bytes,0x10000,4);append(bytes,12+2*(4+width)+3,width);
 return {gma2::parse_header(bytes),std::move(bytes),false};
}
}
int main(int argc,char** argv){
 try{
  static_assert(gma2::lookup_class(2)->name=="DB_ROOT_START");
  static_assert(gma2::lookup_class(17)->name=="DB_NETWORK_CONFIG");
  require(gma2::lookup_class(0x10000)==nullptr,"Unknown class was guessed");
  for(const auto& [version,width]:{std::pair{0x020752ffU,4U},std::pair{0x02075300U,8U},std::pair{0x03093f0bU,8U}}){
   auto c=make(version,width);const auto records=gma2::index_show_roots(c);
   require(records.size()==2,"Record count mismatch");require(records[0].class_id==2&&records[1].class_id==0x10000,"Class IDs were changed");
   require(records[0].header_offset==12&&records[0].payload_offset==16+width,"Record offsets differ");
   require(records.back().end_offset==c.bytes.size(),"Index does not end at EOF");
   rejects([&]{(void)gma2::index_show_roots(c,1);});
   for(std::size_t n=13;n<16+width;n++){auto bad=c;bad.bytes.resize(n);rejects([&]{(void)gma2::index_show_roots(bad);});}
   auto bad=c;for(unsigned i=0;i<width;i++)bad.bytes[16+i]=std::byte{0xff};rejects([&]{(void)gma2::index_show_roots(bad);});
   bad=c;for(unsigned i=0;i<width;i++)bad.bytes[16+i]=std::byte{0};rejects([&]{(void)gma2::index_show_roots(bad);});
   bad=c;bad.bytes.pop_back();rejects([&]{(void)gma2::index_show_roots(bad);});
   bad=c;for(unsigned i=0;i<4;i++)bad.bytes[12+i]=std::byte{0};rejects([&]{(void)gma2::index_show_roots(bad);});
  }
  if(argc==3){
   const auto old=gma2::read_container(argv[1]),modern=gma2::read_container(argv[2]);
   const auto a=gma2::index_show_roots(old),b=gma2::index_show_roots(modern);
   require(old.version.text()=="1.2.0.0"&&a.size()==29,"Old vendor demo index mismatch");
   require(modern.version.text()=="3.0.0.0"&&b.size()==45,"Modern vendor demo index mismatch");
   require(a.front().class_id==2&&a.back().end_offset==299105,"Old demo coverage mismatch");
   require(b.front().class_id==2&&b.back().end_offset==949562,"Modern demo coverage mismatch");
   std::cout<<"Vendor root indices passed: 29 old-format and 45 new-format records\n";
  }else if(argc!=1)throw std::runtime_error("Expected no arguments or two official demo files");
  std::cout<<"Root index tests passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

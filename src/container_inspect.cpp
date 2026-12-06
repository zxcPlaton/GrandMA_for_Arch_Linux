#include "gma2/container.hpp"
#include "gma2/record.hpp"
#include "gma2/class_catalog.hpp"
#include <string_view>
#include <exception>
#include <filesystem>
#include <iostream>
int main(int argc,char** argv){
 const bool roots=argc==3&&std::string_view(argv[1])=="--roots";
 if(argc!=2&&!roots){std::cerr<<"Usage: gma2-container-inspect [--roots] <MA-DATA-file>\nThis is a diagnostic, not the grandMA2 application. --roots expects a binary show.\n";return 2;}
 try{
  const auto c=gma2::read_container(argv[roots?2:1]);
  const auto index=roots?gma2::index_show_roots(c):std::vector<gma2::RootRecord>{};
  std::cout<<"{\"signature\":\"MA DATA\",\"version\":\""<<c.version.text()<<"\",\"legacy_version\":"<<(c.version.legacy_encoding?"true":"false")<<",\"gzip\":"<<(c.gzip?"true":"false")<<",\"uncompressed_bytes\":"<<c.bytes.size()<<",\"payload_semantics\":\"not-yet-decoded\"";
  if(roots){
   std::cout<<",\"root_records\":[";
   bool first=true;
   for(const auto& record:index){
    if(!first)std::cout<<',';
    first=false;
    const auto* type=gma2::lookup_class(record.class_id);
    std::cout<<"{\"class_id\":"<<record.class_id<<",\"class_name\":";
    if(type)std::cout<<'\"'<<type->name<<'\"';else std::cout<<"null";
    std::cout<<",\"offset\":"<<record.header_offset<<",\"payload_offset\":"<<record.payload_offset<<",\"end\":"<<record.end_offset<<'}';
   }
   std::cout<<']';
  }
  std::cout<<"}\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

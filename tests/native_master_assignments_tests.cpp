#include "gma2port/native_master_assignments.hpp"
#include <cassert>
#include <functional>
#include <iostream>
#include <sstream>
#include <vector>
using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace {
void u(Bytes& b,std::uint64_t x,unsigned n=4){for(unsigned i=0;i<n;++i)b.push_back(std::byte((x>>(8*i))&255U));}
void zeros(Bytes& b,std::size_t n){b.resize(b.size()+n,std::byte{0});}
void patch(Bytes& b,std::size_t p,std::uint64_t x,unsigned n=4){for(unsigned i=0;i<n;++i)b.at(p+i)=std::byte((x>>(8*i))&255U);}
void text(Bytes& b,const std::string& value){u(b,value.size());for(unsigned char c:value)b.push_back(std::byte(c));}
void record(Bytes& b,unsigned kind,const std::function<void()>& content){const auto start=b.size();u(b,kind);u(b,0,8);content();patch(b,start+4,b.size(),8);}
gma2::Container make(bool duplicate=false,bool bad_target=false,std::uint32_t version=0x03093f0b){
    Bytes b;for(char ch:std::string("MA DATA"))b.push_back(std::byte(ch));u(b,0,1);u(b,version);
    constexpr unsigned gid=33554437,ga=2182436,sid=503316491,sa=1642224;
    record(b,73,[&]{zeros(b,24);u(b,1);record(b,74,[&]{zeros(b,32);u(b,3);u(b,0);if(duplicate)record(b,75,[&]{u(b,gid);u(b,ga);});else u(b,0);record(b,75,[&]{u(b,gid);u(b,ga);zeros(b,40);text(b,"Synthetic Group");u(b,1);u(b,4);zeros(b,12);});});});
    record(b,97,[&]{zeros(b,24);u(b,5);u(b,0);u(b,0);record(b,288,[&]{zeros(b,32);u(b,1);record(b,98,[&]{u(b,sid);u(b,sa);zeros(b,24);text(b,"Speed 1");u(b,12);u(b,0);u(b,64);u(b,0);u(b,20);u(b,0);zeros(b,332-36-24);});});u(b,0);u(b,0);});
    auto exec=[&](unsigned kind,unsigned id,unsigned aux,unsigned size){record(b,105,[&]{const auto p=b.size();zeros(b,size);patch(b,p+32,kind);patch(b,p+36,id);patch(b,p+40,aux);if(size>=96)for(unsigned j=0;j<13;++j)patch(b,p+44+j*4,100+j);});};
    record(b,101,[&]{zeros(b,24);u(b,2);u(b,0);record(b,103,[&]{zeros(b,32);u(b,2);u(b,0);record(b,104,[&]{zeros(b,32);text(b,"Second page");zeros(b,12);u(b,220);for(unsigned i=0;i<220;++i){if(i==4)exec(75,gid,bad_target?ga+1:ga,389);else if(i==5)exec(98,sid,sa,109);else if(i==30)exec(75,gid,ga,109);else if(i==200)exec(98,sid,sa,44);else u(b,0);}});});});
    return {gma2::parse_header(b),std::move(b),false};
}
}
int main(){const auto n=decode_native_master_assignments(make());assert(n.state==NativeMasterAssignments::State::Ok&&n.assignments.size()==4);
 const auto&a=n.assignments.at({2,5});assert(a.resolved&&a.slot==3&&!a.family&&a.label=="Synthetic Group"&&a.raw_controls_present&&a.raw_controls[12]==112);
 const auto&s=n.assignments.at({2,6});assert(s.resolved&&s.family==3&&s.slot==1&&s.label=="Speed 1"&&s.raw_controls_present);
 assert(!n.assignments.at({2,31}).resolved&&n.assignments.at({2,31}).raw_controls_present);
 assert(n.assignments.at({2,201}).resolved&&!n.assignments.at({2,201}).raw_controls_present);
 assert(!decode_native_master_assignments(make(true)).assignments.at({2,5}).resolved);
 assert(!decode_native_master_assignments(make(false,true)).assignments.at({2,5}).resolved);
 assert(decode_native_master_assignments(make(false,false,0x03093f0c)).state==NativeMasterAssignments::State::Unsupported);
 GroupMasterStore local,decoded;std::map<GroupMasterAddress,GroupMasterBinding> authored{{{1,1},{{1,1},3,GroupMasterMode::Positive,.4}}};assert(local.restore(authored).ok);
 std::stringstream io;assert(write_master_assignments(io,local,n));NativeMasterAssignments native;assert(read_master_assignments(io,decoded,native)&&native==n&&decoded.bindings()==authored);
 std::stringstream malformed("gma2port-master-assignments 1 1 3 0 \"\"\ngroupmaster 1 1 3 3 0.4\nend-master-assignments\n");assert(!read_master_assignments(malformed,decoded,native)&&native==n&&decoded.bindings()==authored);
 std::cout<<"Native exact group/special master target tuple, sparse pages, raw control retention, no native activation and local own roundtrip PASS\n";
}

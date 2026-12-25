#include "gma2port/native_view_import.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>
using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void put(Bytes&b,std::uint64_t n,unsigned width=4){for(unsigned i=0;i<width;++i)b.push_back(static_cast<std::byte>((n>>(i*8U))&255U));}
void zero(Bytes&b,unsigned count){b.resize(b.size()+count);}
void patch(Bytes&b,std::size_t p,std::uint64_t n,unsigned width=4){for(unsigned i=0;i<width;++i)b.at(p+i)=static_cast<std::byte>((n>>(i*8U))&255U);}
void label(Bytes&b,const std::string&s){put(b,s.size());for(auto c:s)b.push_back(static_cast<std::byte>(c));}
struct Node{unsigned cls=0;Bytes body;std::vector<Node> children;bool has_children=true;};
void record(Bytes&b,const Node&n){put(b,n.cls);if(!n.cls)return;auto ep=b.size();put(b,0,8);b.insert(b.end(),n.body.begin(),n.body.end());if(n.has_children){put(b,n.children.size());for(const auto&c:n.children)record(b,c);}patch(b,ep,b.size(),8);}
Node collection(unsigned cls,unsigned size,std::vector<Node> ch){Node n{cls,Bytes(size),std::move(ch)};return n;}
Node view(unsigned d,std::string name,bool bad=false){Node w{128,Bytes(24),{},false};put(w.body,64);put(w.body,0x53544745);put(w.body,d,2);put(w.body,bad?2:1,1);put(w.body,0,1);put(w.body,3);put(w.body,2);put(w.body,3);put(w.body,5);Node v{127,Bytes(24),{w}};label(v.body,name);put(v.body,1U<<d);zero(v.body,26);return v;}
Node profile(std::string name,bool bad=false,bool dangling=false){Node p{117,Bytes(24),std::vector<Node>(27)};label(p.body,name);zero(p.body,16);std::vector<Node> d(8),v(4),pages(11),buttons(20);d[1]=view(1,"Display",bad);v[0]=view(1,"First");v[3]=view(2,"Fourth");Node button{137,Bytes(24),{},false};put(button.body,127);put(button.body,0xffffffff);put(button.body,dangling?1:3);put(button.body,0);buttons[10]=button;Node page{136,Bytes(24),buttons};label(page.body,"Page");zero(page.body,8);pages[0]=std::move(page);p.children[4]=collection(126,24,d);p.children[5]=collection(126,24,v);p.children[9]=collection(135,24,pages);return p;}
gma2::Container make(Node n,std::uint32_t vers=0x03093f0b){Bytes b;for(char c:std::string("MA DATA"))b.push_back(static_cast<std::byte>(c));zero(b,1);put(b,vers);record(b,n);return {gma2::parse_header(b),b,false};}
}
int main(){try{auto c=make(collection(116,28,{profile("Alpha"),{},profile("Beta")}));auto r=decode_native_views(c);check(r.status==NativeViewImport::Status::Ok,"valid encoding rejected");check(r.profiles.size()==2&&r.profiles.at(3).name=="Beta","sparse profiles");auto&p=r.profiles.at(1);check(p.displays.size()==1&&p.displays.at(2).widgets.size()==1&&p.views.at(4).name=="Fourth","working/saved view indexing");auto&w=p.displays.at(2).widgets[0];check(w.type==0x53544745&&w.display==1&&w.focus&&w.x==3&&w.y==2&&w.rows==3&&w.cols==5,"widget geometry/type");check(p.pages.at(1).slot_count==20&&p.pages.at(1).buttons.at(11).view_slot==4,"button sparse zero-based ref");for(auto bad:{profile("Bad",true),profile("Dangling",false,true)}){auto d=decode_native_views(make(collection(116,28,{profile("Valid"),bad})));check(d.status==NativeViewImport::Status::Corrupt&&d.profiles.empty(),"bad record partially loaded");}c.bytes.pop_back();check(decode_native_views(c).status==NativeViewImport::Status::Corrupt,"truncated root accepted");auto old=make(collection(116,28,{profile("Old")}),0x03093e0b);check(decode_native_views(old).status==NativeViewImport::Status::Unsupported,"unverified version accepted");check(decode_native_views(make(collection(2,0,{}))).status==NativeViewImport::Status::Missing,"missing profile misreported");std::cout<<"Native view decoder synthetic checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}

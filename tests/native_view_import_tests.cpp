#include "gma2port/native_view_import.hpp"
#include <iostream>
#include <bit>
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

void test_widget_data(){
 auto fixture=profile("Widget data");
 auto& working=fixture.children[4].children[1].children[0];
 auto& saved=fixture.children[5].children[3].children[0];
 check(working.body.size()==52,"short fixture body changed");
 // A 96-byte Widget with an exact counted-empty child tail.
 std::array<std::uint32_t,4> selected{5,0,12,0}, fixed{5,1,12,0};
 auto measured=[](Node& widget,const std::array<std::uint32_t,4>& words){
  widget.body.resize(92);
  patch(widget.body,28,0x53494e46);
  for(unsigned i=0;i<words.size();++i)patch(widget.body,56+i*4,words[i]);
  widget.has_children=true;
 };
 measured(working,selected);measured(saved,fixed);
 auto result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok,"measured Widget Data rejected");
 auto& p=result.profiles.at(1);
 check(p.displays.at(2).widgets[0].data_words==selected&&p.displays.at(2).widgets[0].data_semantics_verified,"working Data words");
 check(p.views.at(4).widgets[0].data_words==fixed&&p.views.at(4).widgets[0].data_semantics_verified,"saved View Data words");
 check(!p.views.at(1).widgets[0].data_words&&!p.views.at(1).widgets[0].data_semantics_verified,"short Widget must not invent Data");
 // Structurally verified old exact version retains only opaque words.
 result=decode_native_views(make(collection(116,28,{fixture}),0x03093c26));
 check(result.status==NativeViewImport::DecodeState::Ok&&result.profiles.at(1).displays.at(2).widgets[0].data_words==selected&&!result.profiles.at(1).displays.at(2).widgets[0].data_semantics_verified,"old version Data semantics guessed");
 result=decode_native_views(make(collection(116,28,{fixture}),0x03093f0c));
 check(result.status==NativeViewImport::DecodeState::Ok&&!result.profiles.at(1).displays.at(2).widgets[0].data_words,"unverified build guessed Data");
 // Real counted child framing must consume the entire widget record.
 working.children={{237,Bytes(60),{},false}};
 result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok&&result.profiles.at(1).displays.at(2).widgets[0].data_words==selected,"valid counted child framing");
 working.children.clear();working.has_children=false;put(working.body,1); // child count but no child
 result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok&&!result.profiles.at(1).displays.at(2).widgets[0].data_words&&result.profiles.at(1).displays.at(2).widgets[0].x==3,"malformed optional tail must not invent Data or discard geometry");
 working.body.resize(96);patch(working.body,92,0);put(working.body,123); // trailing unconsumed word
 result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok&&!result.profiles.at(1).displays.at(2).widgets[0].data_words,"unconsumed optional tail accepted");
 working.body.resize(72); // complete raw words but no structural count
 result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok&&!result.profiles.at(1).displays.at(2).widgets[0].data_words,"unvalidated partial tail accepted");
}

void test_layout_widget_settings(){
 auto fixture=profile("Layout settings");
 auto& working=fixture.children[4].children[1].children[0];
 auto& saved=fixture.children[5].children[3].children[0];
 auto measured=[](Node& widget,std::uint32_t target){
  widget.body.resize(92);patch(widget.body,28,0x4c41594fU);widget.has_children=true;
  Node settings{237,Bytes(60),{},false};
  const std::array<std::uint32_t,9> raw{24,63536,0,target,191,2,0,0,0};
  for(std::size_t i=0;i<raw.size();++i)patch(settings.body,24+i*4,raw[i]);
  widget.children={settings,{61,Bytes(116),{},false},{256,Bytes(24),{},false}};
 };
 measured(working,0xffffffffU);measured(saved,0);
 auto result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok,"valid LAYO settings failed profile geometry");
 using Link=NativeLayoutWidgetSettings::Link;
 const auto& a=result.profiles.at(1).displays.at(2).widgets[0];
 const auto& b=result.profiles.at(1).views.at(4).widgets[0];
 check(a.layout_settings&&a.layout_settings->link==Link::Selected&&a.layout_settings->raw_target==0xffffffffU&&a.layout_settings->raw_words.has_value(),"verified selected layout metadata lost");
 check(b.layout_settings&&b.layout_settings->link==Link::Fixed&&b.layout_settings->fixed_slot==1&&b.layout_settings->raw_target==0,"verified fixed layout metadata lost");
 check(!result.profiles.at(1).views.at(1).widgets[0].layout_settings,"non-LAYO widget got layout settings");
 measured(saved,7);result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok&&result.profiles.at(1).views.at(4).widgets[0].layout_settings->link==Link::UnknownFixed&&!result.profiles.at(1).views.at(4).widgets[0].layout_settings->fixed_slot,"unknown fixed layout became a known target");
 patch(saved.children[0].body,32,1);result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok&&result.profiles.at(1).views.at(4).widgets[0].layout_settings->link==Link::Unavailable&&result.profiles.at(1).views.at(4).widgets[0].layout_settings->raw_words,"unverified variant must preserve only raw data");
 saved.children[0].body.resize(59);result=decode_native_views(make(collection(116,28,{fixture})));
 check(result.status==NativeViewImport::DecodeState::Ok&&result.profiles.at(1).views.at(4).widgets[0].layout_settings->link==Link::Unavailable&&!result.profiles.at(1).views.at(4).widgets[0].layout_settings->raw_words,"short layout must not discard view geometry");
 result=decode_native_views(make(collection(116,28,{fixture}),0x03093c26));
 check(result.status==NativeViewImport::DecodeState::Ok&&result.profiles.at(1).displays.at(2).widgets[0].layout_settings->link==Link::Unavailable,"old layout link semantics guessed");
}
}
int main(){try{test_widget_data();test_layout_widget_settings();auto c=make(collection(116,28,{profile("Alpha"),{},profile("Beta")}));auto r=decode_native_views(c);check(r.status==NativeViewImport::DecodeState::Ok,"valid encoding rejected");check(r.profiles.size()==2&&r.profiles.at(3).name=="Beta","sparse profiles");auto&p=r.profiles.at(1);check(p.displays.size()==1&&p.displays.at(2).widgets.size()==1&&p.views.at(4).name=="Fourth","working/saved view indexing");auto&w=p.displays.at(2).widgets[0];check(w.type==0x53544745&&w.display==1&&w.focus&&w.x==3&&w.y==2&&w.rows==3&&w.cols==5,"widget geometry/type");check(p.pages.at(1).slot_count==20&&p.pages.at(1).buttons.at(11).view_slot==4,"button sparse zero-based ref");for(auto bad:{profile("Bad",true),profile("Dangling",false,true)}){auto d=decode_native_views(make(collection(116,28,{profile("Valid"),bad})));check(d.status==NativeViewImport::DecodeState::Corrupt&&d.profiles.empty(),"bad record partially loaded");}c.bytes.pop_back();check(decode_native_views(c).status==NativeViewImport::DecodeState::Corrupt,"truncated root accepted");auto variable=profile("Variable");variable.children.resize(12);variable.children[4].children.resize(3);variable.children[9].children.resize(2);auto varied=decode_native_views(make(collection(116,28,{variable})));check(varied.status==NativeViewImport::DecodeState::Ok&&varied.profiles.at(1).displays.size()==1&&varied.profiles.at(1).pages.size()==1,"fixed collection size assumption");auto camera_profile=profile("Camera proof");Node camera{61,Bytes(119),{},false};patch(camera.body,40,3);camera.body[44]=std::byte{'S'};camera.body[45]=std::byte{'Y'};camera.body[46]=std::byte{'N'};patch(camera.body,51,std::bit_cast<std::uint32_t>(-9.f));patch(camera.body,55,std::bit_cast<std::uint32_t>(3.f));patch(camera.body,59,std::bit_cast<std::uint64_t>(1.0),8);patch(camera.body,91,std::bit_cast<std::uint32_t>(1.f));Node cams=collection(60,28,{{},{},camera});patch(cams.body,24,2);camera_profile.children[15]=cams;auto confirmed=decode_native_views(make(collection(116,28,{camera_profile}),0x03093c26));check(confirmed.status==NativeViewImport::DecodeState::Ok&&confirmed.profiles.at(1).default_camera&&confirmed.profiles.at(1).default_camera->wireframe,"independent version 60 profile and sparse selected camera");camera_profile.children[15].children[2].body.pop_back();auto damaged=decode_native_views(make(collection(116,28,{camera_profile})));check(damaged.status==NativeViewImport::DecodeState::Ok&&!damaged.profiles.at(1).default_camera&&!damaged.profiles.at(1).camera_diagnostic.empty(),"bad camera must not discard valid Views");auto old=make(collection(116,28,{profile("Old")}),0x03093e0b);check(decode_native_views(old).status==NativeViewImport::DecodeState::Unsupported,"unverified version accepted");check(decode_native_views(make(collection(2,0,{}))).status==NativeViewImport::DecodeState::Missing,"missing profile misreported");std::cout<<"Native view decoder synthetic checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}

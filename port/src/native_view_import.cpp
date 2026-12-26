#include "gma2port/native_view_import.hpp"
#include "gma2/record.hpp"
#include <limits>
#include <stdexcept>
namespace gma2port {
namespace {
using Rec=gma2::RootRecord;
struct Decoder {
 const std::vector<std::byte>& b;
 const gma2::Version& version;
 const gma2::Container& source;
 void require(bool ok,const char* why) const { if(!ok) throw std::runtime_error(why); }
 std::uint32_t val(std::size_t p,std::size_t n,std::size_t limit) const {
  require(p<=limit&&limit<=b.size()&&n<=limit-p,"truncated view field");std::uint32_t v=0;
  for(std::size_t i=0;i<n;++i)v|=std::to_integer<std::uint32_t>(b[p+i])<<(i*8);
  return v;
 }
 std::uint32_t u(const Rec&r,std::size_t p,std::size_t n=4) const {require(p<=r.end_offset-r.payload_offset,"invalid view field offset");return val(r.payload_offset+p,n,r.end_offset);}
 std::string name(const Rec&r)const {const auto n=u(r,24);require(n<=1024&&r.end_offset-r.payload_offset>=28&&n<=r.end_offset-r.payload_offset-28,"invalid view label length");const auto p=r.payload_offset+28;std::string s;for(std::size_t i=0;i<n;++i){auto c=std::to_integer<unsigned char>(b[p+i]);require(c>=32&&c!=127,"invalid view label character");s+=static_cast<char>(c);}return s;}
 // Read one exact, class-specific positional block. Null entries count as slots.
 std::vector<Rec> children(const Rec&r,std::size_t off,std::size_t limit)const {
  auto n=u(r,off);auto p=r.payload_offset+off+4;
  require(n<=limit&&n<=(r.end_offset-p)/4,"invalid view child count");std::vector<Rec> out;out.reserve(n);
  for(unsigned i=0;i<n;++i){auto h=p;auto c=val(p,4,r.end_offset);p+=4;
   if(!c){out.push_back({0,h,p,p});continue;}
   auto lo=val(p,4,r.end_offset), hi=val(p+4,4,r.end_offset);p+=8;
   require(hi==0&&lo>=p&&lo<=r.end_offset,"invalid view child endpoint");out.push_back({c,h,p,lo});p=lo;
  }
  require(p==r.end_offset,"unconsumed native view data");return out;
 }
 NativeView view(const Rec&r,unsigned slot)const {
  require(r.class_id==127,"unexpected view class");NativeView v;v.slot=slot;v.name=name(r);auto base=28+v.name.size();v.display_mask=u(r,base);
  auto w=u(r,base+16,2),h=u(r,base+18,2);require(w<=1024&&h<=1024,"oversized view bitmap");
  for(const auto& ch:children(r,base+30+std::size_t(w)*h*4,1024)){
   if(!ch.class_id)continue;
   require(ch.class_id==128&&u(ch,24)==64,"unknown view widget record");NativeViewWidget x;x.type=u(ch,28);x.display=u(ch,32,2);auto f=u(ch,34,1),sf=u(ch,35,1);require(f<=1&&sf<=1,"invalid widget focus");x.focus=f;x.scroll_focus=sf;
   // Unassigned display (0xffff) is preserved explicitly; UI must not invent its destination.

   auto bounded=[&](std::size_t off){auto z=u(ch,off);require(z<=4096,"invalid widget grid coordinate");return static_cast<int>(z);};
   x.x=bounded(36);x.y=bounded(40);x.rows=bounded(44);x.cols=bounded(48);require(x.rows>0&&x.cols>0,"empty widget geometry");
   // Exact 3.9.63.11 synthetic XML correlation and entire independently
   // checked 3.9.60.38/3.9.63.11 working/saved widget inventories:
   // four little-endian Data words +56..68, followed by separate opaque
   // metadata and a counted child block +92 ending at this widget's end.
   // Preserve geometrically valid short/variant widgets without guessing.
   const bool controlled=!version.legacy_encoding&&version.major==3&&version.minor==9&&version.patch==63&&version.build==11;
   const bool independently_framed=!version.legacy_encoding&&version.major==3&&version.minor==9&&version.patch==60&&version.build==38;
   if((controlled||independently_framed)&&ch.end_offset-ch.payload_offset>=96){
    try{
     (void)children(ch,92,128);
     x.data_words=std::array<std::uint32_t,4>{u(ch,56),u(ch,60),u(ch,64),u(ch,68)};
     x.data_semantics_verified=controlled;
    }catch(const std::runtime_error&){ /* Optional metadata unavailable. */ }
   }
   if(x.type==0x4c41594fU)x.layout_settings=decode_native_layout_widget_settings(source,ch);
   v.widgets.push_back(std::move(x));
  }return v;
 }
 NativeViewPage page(const Rec&r,unsigned slot,const NativeProfile& profile)const {
  require(r.class_id==136,"unexpected view button page class");NativeViewPage v;v.slot=slot;v.name=name(r);auto ch=children(r,36+v.name.size(),1024);v.slot_count=static_cast<unsigned>(ch.size());
  for(unsigned i=0;i<ch.size();++i){auto& c=ch[i];if(c.class_id==0)continue;require(c.class_id==137&&c.end_offset-c.payload_offset==40,"unsupported view button record");NativeViewButton button;button.slot=i+1;button.object_type=u(c,24);button.object_pool_index=u(c,28);button.object_index=u(c,32);
   if(button.object_type==127&&button.object_pool_index==0xffffffffU){require(button.object_index<std::numeric_limits<unsigned>::max(),"invalid view button reference");auto k=button.object_index+1;require(profile.views.count(k)==1,"dangling view button reference");button.view_slot=k;}
   v.buttons.emplace(button.slot,button);
  }return v;
 }
 NativeProfile profile(const Rec&r,unsigned slot)const {
  require(r.class_id==117,"unexpected profile class");NativeProfile p;p.slot=slot;p.name=name(r);auto ch=children(r,44+p.name.size(),128);
  require(ch.size()>=10&&ch[4].class_id==126&&ch[5].class_id==126&&ch[9].class_id==135,"unknown profile layout");
  auto displays=children(ch[4],24,32);
  for(unsigned i=0;i<displays.size();++i){if(!displays[i].class_id)continue;auto v=view(displays[i],i+1);require(v.display_mask==(1U<<i),"mismatched working display");p.displays.emplace(i+1,std::move(v));}
  auto views=children(ch[5],24,10000);for(unsigned i=0;i<views.size();++i) if(views[i].class_id)p.views.emplace(i+1,view(views[i],i+1));
  auto pages=children(ch[9],24,64);for(unsigned i=0;i<pages.size();++i)if(pages[i].class_id)p.pages.emplace(i+1,page(pages[i],i+1,p));
  // Class117 slot16 is the profile's camera collection, not a per-window override.
  // When its independent child grammar fails, keep the already decoded views and
  // explicitly fit the real scene instead of inventing a stored camera.
  if(ch.size()>15&&ch[15].class_id==60){p.camera_collection_present=true;
    try{const auto n=u(ch[15],24);const auto cameras=children(ch[15],28,4096);if(n<cameras.size()&&cameras[n].class_id==61){const auto& c=cameras[n];p.default_camera=decode_native_stage_camera(std::span<const std::byte>(b).subspan(c.payload_offset,c.end_offset-c.payload_offset));}if(!p.default_camera)p.camera_diagnostic="Default camera unavailable; Stage fitted to decoded geometry";}
    catch(const std::exception&){p.camera_diagnostic="Invalid camera collection; Stage fitted to decoded geometry";}
  }return p;
 }
};
}
NativeViewImport decode_native_views(const gma2::Container& c){
 NativeViewImport result;
 try {
  auto roots=gma2::index_show_roots(c);const Rec* root=nullptr;for(auto&r:roots)if(r.class_id==116){if(root)throw std::runtime_error("duplicate user profile root");root=&r;}
  if(!root){result.diagnostic="No stored user profiles";return result;}
  if(c.version.major!=3||c.version.minor!=9||(c.version.patch!=63&&c.version.patch!=60)){result.status=NativeViewImport::DecodeState::Unsupported;result.diagnostic="User profile encoding not verified for this show version";return result;}
  Decoder d{c.bytes,c.version,c};auto children=d.children(*root,28,1024);for(unsigned i=0;i<children.size();++i)if(children[i].class_id)result.profiles.emplace(i+1,d.profile(children[i],i+1));
  result.status=NativeViewImport::DecodeState::Ok;result.diagnostic="Stored profile records decoded; active profile and grid geometry require independent selection and mapping";
 }catch(const std::exception&e){result.profiles.clear();result.status=NativeViewImport::DecodeState::Corrupt;result.diagnostic=e.what();}return result;
}
}

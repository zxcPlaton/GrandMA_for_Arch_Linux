#include "gma2port/selection_pools_io.hpp"
#include <algorithm>
#include <iomanip>
#include <istream>
#include <ostream>
#include <sstream>
#include <stdexcept>
namespace gma2port {
namespace {
constexpr unsigned kSlots=10000,kProfiles=1024,kMembership=65536,kObjects=100000;
bool safe_text(const std::string&s,std::size_t n){return s.size()<=n&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
bool slot(unsigned s){return s>0&&s<=kSlots;}
bool profile_id(unsigned p){return p>0&&p<=kProfiles;}
template<class Map>bool reference(const Map& m,unsigned id){return id==0||m.count(id)==1;}
void validate_origin(const PoolOrigin&o,unsigned profile,unsigned id,std::uint32_t kind){
 require(o.slot==id&&o.profile==profile&&slot(id)&&(o.native?o.native_class==kind:o.native_class==0),"selection object identity mismatch");
}
template<class Object>void validate_object(const Object&o,unsigned profile,unsigned id,std::uint32_t kind){
 validate_origin(o.origin,profile,id,kind);
 require(safe_text(o.label,1024)&&safe_text(o.diagnostic,4096),"invalid selection object text");
}
void validate(const SavedSelectionPools& s){
 const auto&p=s.pools;
 require(s.attribute_names.size()==s.attribute_indices.size()&&s.attribute_names.size()<=kMembership,"invalid native attribute correspondence");
 for(const auto& n:s.attribute_names)require(safe_text(n,128),"invalid selection attribute name");
 require(p.filters.size()<=kSlots&&p.worlds.size()<=kSlots&&p.profiles.size()<=kProfiles&&s.states.size()<=kProfiles,"selection pools exceed bounds");
 std::size_t total=p.filters.size()+p.worlds.size();
 for(const auto& [id,o]:p.filters){validate_object(o,0,id,68);require(!o.definition||o.definition->valid(),"invalid Filter definition");}
 for(const auto& [id,o]:p.worlds){validate_object(o,0,id,68);require(!o.definition||(o.definition->valid()&&o.definition->fixtures.size()<=kObjects),"invalid World definition");}
 for(const auto& [id,pr]:p.profiles){
   require(profile_id(id)&&reference(pr.masks,pr.default_mask_slot)&&pr.masks.size()<=kSlots&&pr.matricks.size()<=kSlots,"invalid profile pools");
   total+=pr.masks.size()+pr.matricks.size();require(total<=kObjects,"too many selection pool objects");
   for(const auto& [n,o]:pr.masks){validate_object(o,id,n,256);require(!o.definition||o.definition->valid(),"invalid Mask definition");if(o.definition)for(const auto&r:o.definition->fixtures)require(r.fixture_ids.size()<=kObjects,"Mask fixture set exceeds bounds");}
   for(const auto& [n,o]:pr.matricks){validate_object(o,id,n,238);require(!o.definition||o.definition->valid(),"invalid MAtricks definition");require(!o.reset||(n==1&&o.definition&&o.definition->interleave==1&&o.locked),"invalid MAtricks Reset");}
 }
 for(const auto&[id,st]:s.states){
   auto pr=p.profiles.find(id);
   require(pr!=p.profiles.end()&&st.profile==id&&reference(p.filters,st.selected_filter)&&reference(p.worlds,st.selected_world)&&
      reference(pr->second.masks,st.selected_mask)&&reference(pr->second.matricks,st.selected_matricks),"selection references absent pool object");
 }
}
void membership(std::ostream& out,const AttributeMembership&m){
 if(m.all){out<<" A 0";return;}
 if(!m.names.empty()){
   out<<" N "<<m.names.size();for(const auto& n:m.names)out<<' '<<std::quoted(n);
 }else{
   out<<" I "<<m.indices.size();for(auto id:m.indices)out<<' '<<id;
 }
}
template<class T>void object_head(std::ostream&out,const char* tag,unsigned slot,const T&o){
 out<<tag<<' '<<slot<<' '<<static_cast<int>(o.origin.native)<<' '<<static_cast<int>(o.locked)
    <<' '<<std::quoted(o.label)<<' '<<std::quoted(o.diagnostic)<<' '<<static_cast<int>(o.definition.has_value());
}
void emit_rule(std::ostream&out,const MaskRule&r,char side,unsigned idx){
 out<<"sp-rule "<<side<<' '<<idx<<' '<<static_cast<unsigned>(r.predicate)<<' '<<static_cast<unsigned>(r.mode)
    <<' '<<static_cast<int>(r.invert)<<' '<<r.fixture_ids.size();
 for(int id:r.fixture_ids)out<<' '<<id;
 membership(out,r.attributes);out<<'\n';
}
struct Reader {
 std::istream& in;
 std::size_t line_no=0,total_bytes=0;
 std::istringstream line(const char* tag){
   std::string s;require(bool(std::getline(in,s)),"truncated selection pool section");
   ++line_no;total_bytes+=s.size();
   require(s.size()<=16u*1024u*1024u&&total_bytes<=128u*1024u*1024u,"selection pool section too large");
   std::istringstream is(s);std::string got;require(bool(is>>got)&&got==tag,"unexpected selection pool record");
   return is;
 }
 static void finish(std::istream&is){is>>std::ws;require(is.eof(),"extra selection pool fields");}
 static unsigned count(std::istream& is,unsigned maximum){unsigned n=0;require(bool(is>>n)&&n<=maximum,"invalid selection pool count");return n;}
 static bool boolean(std::istream&is){int v=-1;require(bool(is>>v)&&(v==0||v==1),"invalid selection pool bool");return v==1;}
 static std::string quoted(std::istream&is,std::size_t max){
   is>>std::ws;require(is.peek()=='"',"selection pool text must be quoted");std::string s;
   require(bool(is>>std::quoted(s))&&safe_text(s,max),"invalid selection pool string");return s;
 }
 static AttributeMembership membership(std::istream&is){
   char mode=0;require(bool(is>>mode),"missing attribute membership mode");
   auto n=count(is,kMembership);AttributeMembership m;
   if(mode=='A'){require(n==0,"All membership must not list attributes");m.all=true;}
   else if(mode=='N'){for(unsigned i=0;i<n;++i)require(m.names.insert(quoted(is,128)).second,"duplicate named attribute");}
   else if(mode=='I'){for(unsigned i=0;i<n;++i)require(m.indices.insert(count(is,65535)).second,"duplicate native attribute index");}
   else require(false,"unknown attribute membership");
   require(m.valid(),"invalid attribute membership");return m;
 }
 template<class T>static unsigned object_head(std::istream&is,T&o,unsigned profile,std::uint32_t cls,bool&defined){
   auto id=count(is,kSlots);require(slot(id),"invalid selection object slot");
   const auto native=boolean(is);o.origin={profile,id,native?cls:0,native,0,0};o.locked=boolean(is);
   o.label=quoted(is,1024);o.diagnostic=quoted(is,4096);defined=boolean(is);return id;
 }
};
} // namespace
bool write_selection_pools(std::ostream& out,const SavedSelectionPools&s,std::string& error){
 try {
   validate(s);std::ostringstream b;const auto&p=s.pools;
   b<<"selection-pools-v1 "<<p.filters.size()<<' '<<p.worlds.size()<<' '<<p.profiles.size()<<' '<<s.states.size()<<' '<<s.attribute_names.size()<<'\n';
   for(std::size_t n=0;n<s.attribute_names.size();++n)b<<"sp-attr "<<s.attribute_indices[n]<<' '<<std::quoted(s.attribute_names[n])<<'\n';
   for(const auto&[id,o]:p.filters){
     object_head(b,"sp-filter",id,o);
     if(o.definition){b<<' '<<(o.definition->layers?static_cast<int>(*o.definition->layers):-1);membership(b,o.definition->attributes);}
     b<<'\n';
   }
   for(const auto&[id,o]:p.worlds){
     object_head(b,"sp-world",id,o);
     if(o.definition){
       b<<' '<<static_cast<int>(o.definition->all_fixtures)<<' '<<o.definition->fixtures.size();
       for(int f:o.definition->fixtures)b<<' '<<f;
       membership(b,o.definition->attributes);
     }
     b<<'\n';
   }
   for(const auto&[id,pr]:p.profiles){
     b<<"sp-profile "<<id<<' '<<pr.default_mask_slot<<' '<<pr.masks.size()<<' '<<pr.matricks.size()<<'\n';
     for(const auto&[n,o]:pr.masks){
       object_head(b,"sp-mask",n,o);b<<'\n';
       if(o.definition){for(unsigned j=0;j<4;++j)emit_rule(b,o.definition->fixtures[j],'F',j);
                        for(unsigned j=0;j<4;++j)emit_rule(b,o.definition->attributes[j],'A',j);}
     }
     for(const auto&[n,o]:pr.matricks){
       object_head(b,"sp-matricks",n,o);b<<' '<<static_cast<int>(o.reset);
       if(o.definition)b<<' '<<o.definition->interleave;
       b<<'\n';
     }
   }
   for(const auto&[id,st]:s.states)
     b<<"sp-state "<<id<<' '<<st.selected_filter<<' '<<st.selected_mask<<' '<<st.selected_world<<' '<<st.selected_matricks<<'\n';
   b<<"end-selection-pools\n";auto encoded=b.str();require(encoded.size()<=128u*1024u*1024u,"selection pool section too large");out<<encoded;require(bool(out),"write selection pool section failed");error.clear();return true;
 }catch(const std::exception&e){error=e.what();return false;}
}
bool read_selection_pools_after_header(std::istream& in,const std::string& header,SavedSelectionPools& dst,std::string& error){
 try{
   Reader r{in};std::istringstream head(header);std::string tag;require(header.size()<=1024&&bool(head>>tag)&&tag=="selection-pools-v1","invalid selection pool header");
   auto nf=Reader::count(head,kSlots),nw=Reader::count(head,kSlots),np=Reader::count(head,kProfiles),ns=Reader::count(head,kProfiles),na=Reader::count(head,kMembership);
   Reader::finish(head);SavedSelectionPools next;auto& p=next.pools;
   for(unsigned i=0;i<na;++i){auto row=r.line("sp-attr");next.attribute_indices.push_back(Reader::count(row,0xffffffffu));next.attribute_names.push_back(Reader::quoted(row,128));Reader::finish(row);}
   std::size_t total=nf+nw;
   for(unsigned i=0;i<nf;++i){
     auto is=r.line("sp-filter");FilterPoolObject o;bool known=false;auto id=Reader::object_head(is,o,0,68,known);
     if(known){
       int flags=-2;require(bool(is>>flags)&&flags>=-1&&flags<=7,"invalid Filter layers");
       o.definition=FilterDefinition{Reader::membership(is),flags<0?std::optional<unsigned>{}:std::optional<unsigned>{static_cast<unsigned>(flags)}};
     }
     Reader::finish(is);require(p.filters.emplace(id,std::move(o)).second,"duplicate Filter slot");
   }
   for(unsigned i=0;i<nw;++i){
     auto is=r.line("sp-world");WorldPoolObject o;bool known=false;auto id=Reader::object_head(is,o,0,68,known);
     if(known){
       WorldDefinition d;d.all_fixtures=Reader::boolean(is);auto n=Reader::count(is,kObjects);
       for(unsigned k=0;k<n;++k){int f=0;require(bool(is>>f)&&f>0&&d.fixtures.insert(f).second,"invalid World fixture membership");}
       d.attributes=Reader::membership(is);o.definition=std::move(d);
     }
     Reader::finish(is);require(p.worlds.emplace(id,std::move(o)).second,"duplicate World slot");
   }
   for(unsigned i=0;i<np;++i){
     auto is=r.line("sp-profile");auto id=Reader::count(is,kProfiles);require(profile_id(id),"invalid selection profile");
     ProfileSelectionPools pr;pr.default_mask_slot=Reader::count(is,kSlots);
     auto nm=Reader::count(is,kSlots),nt=Reader::count(is,kSlots);Reader::finish(is);
     total+=nm+nt;require(total<=kObjects,"too many selection pool objects");
     for(unsigned j=0;j<nm;++j){
       auto row=r.line("sp-mask");MaskPoolObject o;bool known=false;auto key=Reader::object_head(row,o,id,256,known);Reader::finish(row);
       if(known){
         MaskDefinition d;
         for(char side:{'F','A'})for(unsigned k=0;k<4;++k){
           auto rv=r.line("sp-rule");char which=0;require(bool(rv>>which)&&which==side&&Reader::count(rv,3)==k,"invalid Mask rule position");
           auto pred=Reader::count(rv,static_cast<unsigned>(MaskPredicate::SavedAttributes)),mode=Reader::count(rv,1);
           MaskRule rule;rule.predicate=static_cast<MaskPredicate>(pred);rule.mode=static_cast<MaskRuleMode>(mode);rule.invert=Reader::boolean(rv);
           auto n=Reader::count(rv,kObjects);for(unsigned z=0;z<n;++z){int f=0;require(bool(rv>>f)&&f>0&&rule.fixture_ids.insert(f).second,"invalid Mask fixture set");}
           rule.attributes=Reader::membership(rv);Reader::finish(rv);
           require(rule.valid(side=='F'),"invalid Mask rule");(side=='F'?d.fixtures:d.attributes)[k]=std::move(rule);
         }
         o.definition=std::move(d);
       }
       require(pr.masks.emplace(key,std::move(o)).second,"duplicate Mask slot");
     }
     for(unsigned j=0;j<nt;++j){
       auto row=r.line("sp-matricks");MatricksPoolObject o;bool known=false;auto key=Reader::object_head(row,o,id,238,known);o.reset=Reader::boolean(row);
       if(known){auto d=Reader::count(row,1024);o.definition=MatricksDefinition{d};}
       Reader::finish(row);require(pr.matricks.emplace(key,std::move(o)).second,"duplicate MAtricks slot");
     }
     require(p.profiles.emplace(id,std::move(pr)).second,"duplicate selection profile");
   }
   for(unsigned i=0;i<ns;++i){
     auto row=r.line("sp-state");SelectionPoolState st;st.profile=Reader::count(row,kProfiles);
     st.selected_filter=Reader::count(row,kSlots);st.selected_mask=Reader::count(row,kSlots);
     st.selected_world=Reader::count(row,kSlots);st.selected_matricks=Reader::count(row,kSlots);Reader::finish(row);
     if(auto pr=p.profiles.find(st.profile);pr!=p.profiles.end()){
       auto mt=pr->second.matricks.find(st.selected_matricks);
       if(mt!=pr->second.matricks.end()&&mt->second.definition)st.matricks=*mt->second.definition;
     }
     require(next.states.emplace(st.profile,std::move(st)).second,"duplicate selection state");
   }
   auto end=r.line("end-selection-pools");Reader::finish(end);
   validate(next);dst=std::move(next);error.clear();return true;
 }catch(const std::exception&e){error=e.what();return false;}
}
bool read_selection_pools(std::istream& in,SavedSelectionPools& dst,std::string& error){
 std::string header;if(!std::getline(in,header)){error="missing selection pool header";return false;}
 return read_selection_pools_after_header(in,header,dst,error);
}
} // namespace gma2port

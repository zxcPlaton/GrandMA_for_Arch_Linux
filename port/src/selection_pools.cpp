#include "gma2port/selection_pools.hpp"
#include "gma2/record.hpp"
#include <algorithm>
#include <cctype>
#include <limits>
#include <stdexcept>
#include <utility>
namespace gma2port {
namespace {
constexpr unsigned kMaxSlot=10000;
bool slot_valid(unsigned s){return s&&s<=kMaxSlot;}
std::string folded(std::string s){for(char& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return s;}
bool label_valid(const std::string&s){return s.size()<=1024&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
SelectionPoolResult ok(){return {true,{}};}
SelectionPoolResult no(std::string why){return {false,std::move(why)};}
AttributeMembership all_attributes(){return {true,{}};}
FilterPoolObject all_filter(){return {{0,1,0,false},"All",true,FilterDefinition{all_attributes(),7u},{},0,{}};}
WorldPoolObject full_world(){return {{0,1,0,false},"Full",true,WorldDefinition{true,{},all_attributes()},{}};}
MaskRule rule(MaskPredicate predicate){MaskRule r;r.predicate=predicate;return r;}
MaskPoolObject factory_mask(unsigned profile,unsigned slot,std::string label, std::optional<MaskDefinition> d){
    auto diagnostic=d?std::string{}:"native mask rule behavior not independently measured";
    return {{profile,slot,0,false},std::move(label),true,std::move(d),false,{},{},std::move(diagnostic)};
}
MatricksPoolObject reset_matricks(unsigned profile){return {{profile,1,0,false},"Reset",true,true,false,{}, {},MatricksDefinition{}};}

using R=gma2::RootRecord;
struct Reader {
 const std::vector<std::byte>& b;
 static void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
 std::uint32_t word(std::size_t p,std::size_t end)const{
   require(p<=end&&end<=b.size()&&end-p>=4,"truncated selection pool field");
   std::uint32_t v=0;for(unsigned i=0;i<4;++i)v|=std::to_integer<std::uint32_t>(b[p+i])<<(i*8);
   return v;
 }
 std::uint32_t field(const R&r,std::size_t p)const{
   require(r.payload_offset<=r.end_offset&&p<=r.end_offset-r.payload_offset,"invalid selection pool field offset");
   return word(r.payload_offset+p,r.end_offset);
 }
 std::pair<std::string,std::size_t> name(const R&r,std::size_t offset)const{
   const auto n=field(r,offset);const auto p=r.payload_offset+offset+4;
   require(n<=1024&&p<=r.end_offset&&n<=r.end_offset-p,"invalid selection pool label");
   std::string s;for(std::size_t i=0;i<n;++i)s.push_back(static_cast<char>(std::to_integer<unsigned char>(b[p+i])));
   require(label_valid(s),"invalid selection pool label characters");return {s,p+n};
 }
 std::vector<R> children(const R&r,std::size_t offset,std::size_t limit=kMaxSlot)const{
   auto n=field(r,offset);auto p=r.payload_offset+offset+4;
   require(n<=limit&&n<=(r.end_offset-p)/4,"invalid selection pool child count");
   std::vector<R> out;out.reserve(n);
   for(unsigned i=0;i<n;++i){
     auto h=p;auto c=word(p,r.end_offset);p+=4;
     if(!c){out.push_back({0,h,p,p});continue;}
     auto e=word(p,r.end_offset),hi=word(p+4,r.end_offset);p+=8;
     require(hi==0&&p<=e&&e<=r.end_offset,"invalid selection pool child endpoint");
     out.push_back({c,h,p,e});p=e;
   }
   if(p!=r.end_offset)throw std::runtime_error("unconsumed selection pool data for class "+std::to_string(r.class_id));
   return out;
 }
};
struct RawFilter {
    std::string name;
    AttributeMembership attributes;
    std::uint32_t count=0;
    bool all_zero=false,standard_tail=false,simple_tail=false;
    std::optional<std::uint32_t> layer_word;
};
RawFilter raw_filter(const Reader&d,const R&r,unsigned slot){
    // Pooled users at +48, identified canonical first object at +32.
    // Unknown shapes are not guessed by searching all printable strings.
    auto [name,p]=d.name(r,slot==1?32:48);
    auto n=d.word(p,r.end_offset);p+=4;
    Reader::require(n<=1024,"native filter attribute count beyond verified bound");
    RawFilter out;out.name=std::move(name);out.count=n;out.all_zero=true;
    for(unsigned i=0;i<(n+31u)/32u;++i){auto w=d.word(p,r.end_offset);p+=4;out.all_zero&=w==0;
      for(unsigned j=0;j<32&&i*32+j<n;++j)if(w&(1u<<j))out.attributes.indices.insert(i*32+j);}
    if(r.end_offset-p==20)out.layer_word=d.word(p+4,r.end_offset);
    out.simple_tail=r.end_offset-p==20&&d.word(p,r.end_offset)==0&&
       d.word(p+8,r.end_offset)==0&&d.word(p+12,r.end_offset)==0&&d.word(p+16,r.end_offset)==0;
    out.standard_tail=out.simple_tail&&out.layer_word==7u;
    return out;
}
MaskPoolObject mask_object(const Reader&d,const R&r,unsigned profile,unsigned slot){
    MaskPoolObject out;out.origin={profile,slot,256,true,r.payload_offset,r.end_offset-r.payload_offset};
    auto [name,p]=d.name(r,24);out.label=std::move(name);
    // Exact structure of the shared stock masks is independently measured
    // in both 3.9.60 and 3.9.63. Do NOT infer custom flags from text names.
    const std::array<std::string,6> stock{"None","Prog Only","Active Only","Parked","Seq+","Seq-"};
    out.locked=slot<=stock.size();
    out.diagnostic="native mask rule encoding not independently verified";
    try{
       auto vector=[&](auto& rules,bool fixture_side){
         Reader::require(d.word(p,r.end_offset)==4,"unsupported native mask rule count");p+=4;
         for(auto& rr:rules){
           Reader::require(d.word(p,r.end_offset)==12,"unsupported native mask rule header");
           auto packed=d.word(p+4,r.end_offset);
           rr.discriminator=static_cast<std::uint8_t>(packed&255u);rr.flags=packed>>8;
           Reader::require(d.word(p+8,r.end_offset)==0xffff0000u&&d.word(p+12,r.end_offset)==0xffffffffu&&
              d.word(p+16,r.end_offset)==0,"native mask has nontrivial object/fixture reference");
           auto n=d.word(p+20,r.end_offset);
           if(!fixture_side){Reader::require(n==0,"native mask variable attribute rule reference not decoded");p+=24;continue;}
           Reader::require(n<=1024,"native mask auxiliary bit table beyond verified bound");rr.auxiliary_bit_count=n;p+=24;
           for(unsigned j=0;j<(n+31u)/32u;++j){rr.auxiliary_words.push_back(d.word(p,r.end_offset));p+=4;}
           Reader::require(d.word(p,r.end_offset)==0&&d.word(p+4,r.end_offset)==0,"native mask variable fixture reference not decoded");p+=8;
         }
       };
       // Controlled native fixture-only and attribute-only Selected masks
       // prove the serialized side order: ATTRIBUTE first, FIXTURE second.
       vector(out.raw_attributes,false);vector(out.raw_fixtures,true);
       Reader::require(r.end_offset>=p&&r.end_offset-p==24,"native mask trailer not verified");
       constexpr std::array<unsigned,6> trailer{0,4,0,0,0,0};
       for(unsigned j=0;j<trailer.size();++j)Reader::require(d.word(p+j*4,r.end_offset)==trailer[j],"native mask trailer not verified");
       out.native_simple_rules=true;
       MaskDefinition def;bool verified=true;
       auto convert=[&](const auto& raw,auto& dst,bool fixture_side){
           for(unsigned j=0;j<raw.size();++j){
              const auto& rr=raw[j];
              // Independent original Selected-only, Hide Selected and
              // inverted Selected controls prove byte1 Hide, byte2 Invert.
              if(rr.flags&~0x101u){verified=false;continue;}
              switch(rr.discriminator){
              case 0:break;
              // Public stock Active/Prog/Parked/Seq+ plus both controlled
              // Selected-side masks; Seq- attribute rule11 is at NonDefault,
              // observed as at Default with Invert enabled.
              case 1:dst[j]=rule(MaskPredicate::Active);break;
              case 2:dst[j]=rule(MaskPredicate::InProgrammer);break;
              case 3:dst[j]=rule(MaskPredicate::Parked);break;
              case 4:dst[j]=rule(MaskPredicate::UsedSelectedSequence);break;
              case 6:dst[j]=rule(MaskPredicate::Selected);break;
              case 11:
                 if(fixture_side){verified=false;break;}
                 dst[j]=rule(MaskPredicate::AtNonDefault);break;
              default:verified=false;break;
              }
              dst[j].mode=(rr.flags&1u)?MaskRuleMode::Hide:MaskRuleMode::Show;
              dst[j].invert=(rr.flags&0x100u)!=0;
           }
       };
       convert(out.raw_fixtures,def.fixtures,true);convert(out.raw_attributes,def.attributes,false);
       if(verified&&def.valid()){out.definition=std::move(def);out.diagnostic.clear();}
       else out.diagnostic="native mask contains a rule or flag not independently verified";
    }catch(const std::exception&){out.native_simple_rules=false;out.raw_fixtures={};out.raw_attributes={};}
    return out;
}
MatricksPoolObject matricks_object(const Reader&d,const R&r,unsigned profile,unsigned slot){
    MatricksPoolObject o;o.origin={profile,slot,238,true,r.payload_offset,r.end_offset-r.payload_offset};
    auto [n,p]=d.name(r,24);o.label=std::move(n);o.diagnostic="native MAtricks settings semantics not verified";
    if(r.end_offset-p==64&&d.word(p,r.end_offset)==48){
       o.native_settings_present=true;
       for(unsigned i=0;i<12;++i)o.raw_settings[i]=d.word(p+4+i*4,r.end_offset);
       // The locked stock Reset tuple and the exact synthetic original
       // Interleave2 control are measured. No inference about +4/+8 flags
       // or other settings/intervals from a similar-looking tuple.
       constexpr std::array<std::uint32_t,16> reset{48,0,0,0xffffffffu,0xffffffffu,1,1,1,1,1,1,0,0,0,0,0};
       constexpr std::array<std::uint32_t,16> interleave2{48,128,1,0xffffffffu,0xffffffffu,1,1,1,1,2,1,0,0,0,0,0};
       std::array<std::uint32_t,16> whole{};
       for(unsigned j=0;j<whole.size();++j)whole[j]=d.word(p+j*4,r.end_offset);
       if(slot==1&&o.label=="Reset"&&whole==reset){
          o.locked=o.reset=true;o.definition=MatricksDefinition{};o.diagnostic.clear();
       }else if(slot!=1&&whole==interleave2){
          o.definition=MatricksDefinition{2};o.diagnostic.clear();
       }
    }
    return o;
}
std::optional<bool> predicate(const MaskRule&r,const MaskFacts& f){
    switch(r.predicate){
       case MaskPredicate::None:return true;
       case MaskPredicate::Active:return f.active;
       case MaskPredicate::InProgrammer:return f.in_programmer;
       case MaskPredicate::Parked:return f.parked;
       case MaskPredicate::UsedSelectedSequence:return f.used_selected_sequence;
       case MaskPredicate::UsedShow:return f.used_show;
       case MaskPredicate::Selected:return f.selected;
       case MaskPredicate::DmxTested:return f.dmx_tested;
       case MaskPredicate::FadeDelay:return f.fade_delay;
       case MaskPredicate::Effect:return f.effect;
       case MaskPredicate::Look:return f.look;
       case MaskPredicate::Live:return f.live;
       case MaskPredicate::SavedSelection:if(f.fixture<=0)return {};return r.fixture_ids.count(f.fixture)!=0;
       case MaskPredicate::AtNonDefault:return f.at_nondefault;
       case MaskPredicate::CurrentPresetType:return f.current_preset;
       case MaskPredicate::CurrentFeatureType:return f.current_feature;
       case MaskPredicate::SavedAttributes:return r.attributes.matches(f.attribute,f.attribute_name);
    }
    return {};
}
} // namespace

bool AttributeMembership::valid()const{
    if((all&&(!indices.empty()||!names.empty()))||(!indices.empty()&&!names.empty())||
       indices.size()>65536||names.size()>65536||(!indices.empty()&&*indices.rbegin()>=65536))return false;
    std::set<std::string> seen;
    for(const auto& n:names)
        if(n.empty()||n.size()>128||!label_valid(n)||!seen.insert(folded(n)).second)return false;
    return true;
}
std::optional<bool> AttributeMembership::matches(std::optional<std::uint32_t> index,const std::string& name)const{
    if(all)return true;
    if(!names.empty()){
        if(name.empty())return {};
        const auto key=folded(name);
        return std::any_of(names.begin(),names.end(),[&](const auto& n){return folded(n)==key;});
    }
    if(indices.empty())return false;
    if(!index)return {};
    return indices.count(*index)!=0;
}
bool FilterDefinition::valid()const{return attributes.valid()&&(!layers||*layers<=7u);}
bool WorldDefinition::valid()const{return attributes.valid()&&(!all_fixtures||fixtures.empty())&&
   std::all_of(fixtures.begin(),fixtures.end(),[](int f){return f>0;});}
bool MaskRule::valid(bool fixture_side)const{
 const auto p=static_cast<unsigned>(predicate);
 if(p>static_cast<unsigned>(MaskPredicate::SavedAttributes)||static_cast<unsigned>(mode)>1||!attributes.valid())return false;
 if(predicate==MaskPredicate::SavedSelection){if(!fixture_side)return false;for(int f:fixture_ids)if(f<=0)return false;}
 else if(!fixture_ids.empty())return false;
 if(predicate==MaskPredicate::SavedAttributes){if(fixture_side)return false;}
 else if(attributes.all||!attributes.indices.empty()||!attributes.names.empty())return false;
 if(fixture_side&&(predicate==MaskPredicate::AtNonDefault||predicate==MaskPredicate::CurrentPresetType||predicate==MaskPredicate::CurrentFeatureType))return false;
 if(!fixture_side&&predicate==MaskPredicate::Live)return false;
 return true;
}
bool MaskDefinition::valid()const{
 return std::all_of(fixtures.begin(),fixtures.end(),[](const auto&r){return r.valid(true);})&&
        std::all_of(attributes.begin(),attributes.end(),[](const auto&r){return r.valid(false);});
}
SelectionPools SelectionPools::factory(unsigned profile){
 SelectionPools s;s.filters.emplace(1,all_filter());s.worlds.emplace(1,full_world());
 auto& p=s.profiles[profile];
 p.masks.emplace(1,factory_mask(profile,1,"None",MaskDefinition{}));
 // The original locked stock-mask editors and their decoded raw tuples
 // match these exact per-side rules, including the fixture Selected union.
 MaskDefinition prog;
 prog.fixtures[0]=rule(MaskPredicate::InProgrammer);prog.fixtures[1]=rule(MaskPredicate::Selected);
 prog.attributes[0]=rule(MaskPredicate::InProgrammer);
 p.masks.emplace(2,factory_mask(profile,2,"Prog Only",prog));
 MaskDefinition active;
 active.fixtures[0]=rule(MaskPredicate::Active);active.fixtures[1]=rule(MaskPredicate::Selected);
 active.attributes[0]=rule(MaskPredicate::Active);
 p.masks.emplace(3,factory_mask(profile,3,"Active Only",active));
 MaskDefinition parked;parked.fixtures[0]=rule(MaskPredicate::Parked);parked.attributes[0]=rule(MaskPredicate::Parked);
 p.masks.emplace(4,factory_mask(profile,4,"Parked",std::move(parked)));
 MaskDefinition seq;
 seq.fixtures[0]=rule(MaskPredicate::UsedSelectedSequence);seq.fixtures[1]=rule(MaskPredicate::InProgrammer);
 seq.fixtures[2]=rule(MaskPredicate::Selected);
 seq.attributes[0]=rule(MaskPredicate::UsedSelectedSequence);seq.attributes[1]=rule(MaskPredicate::InProgrammer);
 p.masks.emplace(5,factory_mask(profile,5,"Seq+",seq));
 // Official Seq- excludes default-valued attributes from the positive
 // union. The original edit dialog shows this as Hide if at Default.
 seq.attributes[2]=rule(MaskPredicate::AtNonDefault);seq.attributes[2].mode=MaskRuleMode::Hide;
 seq.attributes[2].invert=true;
 p.masks.emplace(6,factory_mask(profile,6,"Seq-",std::move(seq)));
 p.matricks.emplace(1,reset_matricks(profile));return s;
}
NativeSelectionPools decode_native_selection_pools(const gma2::Container& c){
 NativeSelectionPools out;
 try{
   auto roots=gma2::index_show_roots(c);
   const R *filters=nullptr,*worlds=nullptr,*profiles=nullptr;
   for(const auto&r:roots){
     auto set=[&](const R*&dst){Reader::require(!dst,"duplicate selection pool root");dst=&r;};
     if(r.class_id==66)set(filters);else if(r.class_id==67)set(worlds);else if(r.class_id==116)set(profiles);
   }
   if(!filters&&!worlds&&!profiles)return out;
   if(c.version.major!=3||c.version.minor!=9||(c.version.patch!=60&&c.version.patch!=63)){
      out.status=NativeSelectionPools::State::Unsupported;out.diagnostics.push_back("selection pool framing unsupported for this version");return out;
   }
   out.filters_present=filters!=nullptr;out.worlds_present=worlds!=nullptr;out.profiles_present=profiles!=nullptr;
   Reader d{c.bytes};
   if(filters) {
     auto cs=d.children(*filters,24);
     for(unsigned i=0;i<cs.size();++i){
       auto&r=cs[i];if(!r.class_id)continue;
       Reader::require(r.class_id==68,"unexpected Filter pool child class");
       auto slot=i+1;FilterPoolObject o;o.origin={0,slot,68,true,r.payload_offset,r.end_offset-r.payload_offset};
       try{
         auto f=raw_filter(d,r,slot);o.label=std::move(f.name);o.native_attribute_count=f.count;o.native_layer_word=f.layer_word;
         if(slot==1&&o.label=="All"&&f.all_zero&&f.standard_tail){o.locked=true;o.definition=FilterDefinition{all_attributes(),7u};}
         else if(f.simple_tail && f.layer_word && *f.layer_word<=7u){
           // Controlled original slots with independent Value, Value Times
           // and Effect toggles establish tail+4 bits 1/2/4. A DIM-only
           // control establishes positive attr bit polarity. No unknown
           // bits or variable tails are treated as part of this grammar.
           o.definition=FilterDefinition{std::move(f.attributes),*f.layer_word};
         } else {
           if(f.simple_tail)
             o.definition=FilterDefinition{std::move(f.attributes),{}};
           // An explicit assigned playback Filter uses attributes only.
           // Programmer selection/edit remains refused when layers are
           // unverified; variable record tails retain identity only.
           o.diagnostic="native Filter data layer/variable settings not independently verified";
         }
       }catch(const std::exception&){o.diagnostic="native Filter body framing not verified";}
       out.pools.filters.emplace(slot,std::move(o));
     }
   }
   if(worlds){
     auto cs=d.children(*worlds,24);
     for(unsigned i=0;i<cs.size();++i){
       auto&r=cs[i];if(!r.class_id)continue;
       Reader::require(r.class_id==68,"unexpected World pool child class");
       auto slot=i+1;WorldPoolObject o;o.origin={0,slot,68,true,r.payload_offset,r.end_offset-r.payload_offset};
       try{
         auto f=raw_filter(d,r,slot);o.label=std::move(f.name);
         if(slot==1&&o.label=="Full"&&f.all_zero&&f.standard_tail){o.locked=true;o.definition=WorldDefinition{true,{},all_attributes()};}
         else o.diagnostic="native World subfixture access membership not independently verified";
       }catch(const std::exception&){o.diagnostic="native World body framing not verified";}
       out.pools.worlds.emplace(slot,std::move(o));
     }
   }
   if(profiles){
     auto ps=d.children(*profiles,28,1024);
     for(unsigned i=0;i<ps.size();++i){
       auto&r=ps[i];if(!r.class_id)continue;Reader::require(r.class_id==117,"unexpected user profile class");
       auto [ignored,p]=d.name(r,24);(void)ignored;
       auto children=d.children(r,p-r.payload_offset+16,128);
       auto& profile=out.pools.profiles[i+1];bool found_masks=false,found_matrix=false;
       for(std::size_t ci=0;ci<children.size();++ci){
         const auto& pool=children[ci];
         if(pool.class_id==255){
           Reader::require(ci==23&&d.field(pool,24)==4,"unverified profile Mask pool position/header");
           Reader::require(!found_masks,"duplicate profile Mask pool");found_masks=true;
           auto cs=d.children(pool,32);
           const auto def=d.field(pool,28);
           for(unsigned k=0;k<cs.size();++k)if(cs[k].class_id){
             Reader::require(cs[k].class_id==256,"unexpected profile Mask object class");
             profile.masks.emplace(k+1,mask_object(d,cs[k],i+1,k+1));
           }
           if(def<kMaxSlot&&profile.masks.count(def+1))profile.default_mask_slot=def+1;
           else if(!profile.masks.count(1))profile.default_mask_slot=0;
         }else if(pool.class_id==239){
           Reader::require(ci==8,"unverified profile MAtricks pool position");
           Reader::require(!found_matrix,"duplicate profile MAtricks pool");found_matrix=true;
           auto cs=d.children(pool,24);
           for(unsigned k=0;k<cs.size();++k)if(cs[k].class_id){
             Reader::require(cs[k].class_id==238,"unexpected profile MAtricks object class");
             profile.matricks.emplace(k+1,matricks_object(d,cs[k],i+1,k+1));
           }
         }
       }
       if(!found_masks)profile.default_mask_slot=0;
     }
   }
   out.status=NativeSelectionPools::State::Ok;
 }catch(const std::exception& e){out={};out.status=NativeSelectionPools::State::Corrupt;out.diagnostics.push_back(std::string("native selection pool positional framing invalid: ")+e.what());}
 return out;
}
std::vector<SelectionPoolCard> selection_pool_cards(const SelectionPools&p,const SelectionPoolState&s,SelectionObjectKind kind){
 std::vector<SelectionPoolCard> out;
 if(kind==SelectionObjectKind::Filter){
   for(const auto&[slot,o]:p.filters)out.push_back({slot,o.label,o.locked,slot==s.selected_filter,s.called_filter==slot,
     bool(o.definition&&o.definition->layers),o.diagnostic});
 }else if(kind==SelectionObjectKind::World){
   for(const auto&[slot,o]:p.worlds)out.push_back({slot,o.label,o.locked,slot==s.selected_world,false,bool(o.definition),o.diagnostic});
 }else{
   auto it=p.profiles.find(s.profile);if(it==p.profiles.end())return out;
   if(kind==SelectionObjectKind::Mask){
     for(const auto&[slot,o]:it->second.masks)out.push_back({slot,o.label,o.locked,slot==s.selected_mask,false,bool(o.definition),o.diagnostic});
   }else if(kind==SelectionObjectKind::Matricks){
     for(const auto&[slot,o]:it->second.matricks)out.push_back({slot,o.label,o.locked,slot==s.selected_matricks,false,bool(o.definition),o.diagnostic});
   }
 }
 return out;
}
std::optional<FilterEditDraft> begin_filter_edit(const SelectionPools&p,unsigned slot){
 if(!slot_valid(slot)||slot==1)return {};
 auto it=p.filters.find(slot);
 if(it==p.filters.end())return FilterEditDraft{slot,false,{},FilterDefinition{all_attributes(),7u},{},{}};
 if(it->second.locked||!it->second.definition||!it->second.definition->layers)return {};
 return FilterEditDraft{slot,true,it->second.label,*it->second.definition,it->second.label,it->second.definition};
}
SelectionPoolResult finish_filter_edit(SelectionPools&p,FilterEditDraft d){
 // Reject a draft if slot occupancy changed while the editor was open.
 auto current=p.filters.find(d.slot);
 if((current!=p.filters.end())!=d.occupied||(d.occupied&&(current->second.label!=d.original_label||current->second.definition!=d.original_definition)))return no("Filter changed while editing");
 return put_filter(p,d.slot,std::move(d.label),std::move(d.definition),d.occupied);
}
std::optional<MaskEditDraft> begin_mask_edit(const SelectionPools&p,unsigned profile,unsigned slot){
 if(!slot_valid(slot))return {};
 auto pr=p.profiles.find(profile);if(pr==p.profiles.end())return {};
 auto it=pr->second.masks.find(slot);
 if(it==pr->second.masks.end())return MaskEditDraft{profile,slot,false,{},{},{},{}};
 if(it->second.locked||!it->second.definition)return {};
 return MaskEditDraft{profile,slot,true,it->second.label,*it->second.definition,it->second.label,it->second.definition};
}
SelectionPoolResult finish_mask_edit(SelectionPools&p,MaskEditDraft d){
 auto pr=p.profiles.find(d.profile);if(pr==p.profiles.end())return no("User Profile changed while editing");
 auto current=pr->second.masks.find(d.slot);
 if((current!=pr->second.masks.end())!=d.occupied||(d.occupied&&(current->second.label!=d.original_label||current->second.definition!=d.original_definition)))return no("Mask changed while editing");
 return put_mask(p,d.profile,d.slot,std::move(d.label),std::move(d.definition),d.occupied);
}
SelectionPoolResult select_filter(const SelectionPools&p,SelectionPoolState&s,unsigned slot){
 auto it=p.filters.find(slot);if(it==p.filters.end())return no("Filter slot is empty");
 if(!it->second.definition||!it->second.definition->layers)return no(it->second.diagnostic);
 s.selected_filter=slot;s.called_filter.reset();s.temporary_filter.reset();s.keep_temporary_until_clear=false;++s.filter_revision;return ok();
}
SelectionPoolResult call_filter(const SelectionPools&p,SelectionPoolState&s,unsigned slot){
 auto it=p.filters.find(slot);if(it==p.filters.end())return no("Filter slot is empty");
 if(!it->second.definition||!it->second.definition->layers)return no(it->second.diagnostic);
 s.called_filter=slot;s.temporary_filter.reset();s.keep_temporary_until_clear=false;++s.filter_revision;return ok();
}
std::optional<FilterDefinition> effective_command_filter(const SelectionPools&p,const SelectionPoolState&s){
 if(s.temporary_filter)return s.temporary_filter;
 const auto it=p.filters.find(s.called_filter.value_or(s.selected_filter));
 return it!=p.filters.end()?it->second.definition:std::optional<FilterDefinition>{};
}
SelectionPoolResult set_temporary_filter(SelectionPoolState&s,FilterDefinition d,bool keep){
 if(!d.valid()||!d.layers)return no("temporary Filter attributes/layers unavailable");
 s.temporary_filter=std::move(d);s.keep_temporary_until_clear=keep;s.called_filter.reset();++s.filter_revision;return ok();
}
void clear_temporary_filter(SelectionPoolState&s){
 if(s.temporary_filter||s.called_filter){s.temporary_filter.reset();s.called_filter.reset();s.keep_temporary_until_clear=false;++s.filter_revision;}
}
SelectionPoolResult store_temporary_filter_and_select(SelectionPools&p,SelectionPoolState&s,std::string label){
 auto d=effective_command_filter(p,s);
 if(!d||!d->layers)return no("effective Filter unavailable");
 unsigned slot=2;while(slot<=kMaxSlot&&p.filters.count(slot))++slot;
 auto result=put_filter(p,slot,std::move(label),*d);
 if(!result.ok)return result;
 return select_filter(p,s,slot);
}
SelectionPoolResult put_filter(SelectionPools&p,unsigned slot,std::string label,FilterDefinition def,bool replace){
 if(!slot_valid(slot)||!label_valid(label)||!def.valid()||!def.layers||slot==1)return no("invalid or locked Filter definition");
 auto it=p.filters.find(slot);if(it!=p.filters.end()&&(it->second.locked||!replace||!it->second.definition||!it->second.definition->layers))return no("Filter slot occupied, locked or undecoded");
 p.filters[slot]={{0,slot,0,false},std::move(label),false,std::move(def),{},0,{}};return ok();
}
SelectionPoolResult put_world(SelectionPools&p,unsigned slot,std::string label,WorldDefinition def,bool replace){
 if(!slot_valid(slot)||!label_valid(label)||!def.valid()||slot==1)return no("invalid or locked World definition");
 auto it=p.worlds.find(slot);if(it!=p.worlds.end()&&(it->second.locked||!replace||!it->second.definition))return no("World slot occupied, locked or undecoded");
 p.worlds[slot]={{0,slot,0,false},std::move(label),false,std::move(def),{}};return ok();
}
SelectionPoolResult put_mask(SelectionPools&p,unsigned profile,unsigned slot,std::string label,MaskDefinition def,bool replace){
 if(!slot_valid(slot)||!profile||!label_valid(label)||!def.valid())return no("invalid Mask definition");
 auto supported=[](const auto& rules){unsigned hide=0;for(const auto&r:rules)if(r.predicate!=MaskPredicate::None)hide+=r.mode==MaskRuleMode::Hide;return hide<=1;};
 if(!supported(def.fixtures)||!supported(def.attributes))return no("multiple Hide mask rules not independently verified");
 auto found=p.profiles.find(profile);if(found==p.profiles.end())return no("unknown User Profile");
 auto& masks=found->second.masks;auto it=masks.find(slot);
 if(it!=masks.end()&&(it->second.locked||!replace||!it->second.definition))return no("Mask slot occupied, locked or undecoded");
 masks[slot]={{profile,slot,0,false},std::move(label),false,std::move(def),false,{},{},{}};return ok();
}
SelectionPoolResult select_mask(const SelectionPools&p,SelectionPoolState&s,unsigned slot){
 auto pr=p.profiles.find(s.profile);if(pr==p.profiles.end())return no("unknown User Profile");
 auto it=pr->second.masks.find(slot);if(it==pr->second.masks.end())return no("Mask slot is empty");
 if(!it->second.definition)return no(it->second.diagnostic);
 s.selected_mask=slot;return ok();
}
SelectionPoolResult select_world(const SelectionPools&p,SelectionPoolState&s,unsigned slot,bool enforced){
 auto it=p.worlds.find(slot);if(it==p.worlds.end())return no("World slot is empty");
 if(!it->second.definition)return no(it->second.diagnostic);
 auto& def=*it->second.definition;
 if((!def.all_fixtures||!def.attributes.all)&&!enforced)return no("restricted World requires enforcement on all programming access routes");
 s.selected_world=slot;return ok();
}
SelectionPoolResult select_matricks_reset(const SelectionPools&p,SelectionPoolState&s,unsigned slot){
 auto pr=p.profiles.find(s.profile);if(pr==p.profiles.end())return no("unknown User Profile");
 auto it=pr->second.matricks.find(slot);if(it==pr->second.matricks.end())return no("MAtricks slot is empty");
 if(!it->second.reset)return no(it->second.diagnostic);
 s.selected_matricks=slot;s.matricks=MatricksDefinition{};return ok();
}
SelectionPoolResult put_matricks(SelectionPools&p,unsigned profile,unsigned slot,std::string label,MatricksDefinition d,bool replace){
 if(!slot_valid(slot)||slot==1||!label_valid(label)||!d.valid())return no("invalid or locked MAtricks definition");
 auto pr=p.profiles.find(profile);if(pr==p.profiles.end())return no("unknown User Profile");
 auto it=pr->second.matricks.find(slot);
 if(it!=pr->second.matricks.end()&&(it->second.locked||!replace||!it->second.definition))
   return no("MAtricks slot occupied, locked or undecoded");
 pr->second.matricks[slot]={{profile,slot,0,false},std::move(label),false,false,false,{}, {},d};return ok();
}
SelectionPoolResult select_matricks(const SelectionPools&p,SelectionPoolState&s,unsigned slot,bool enforced){
 auto pr=p.profiles.find(s.profile);if(pr==p.profiles.end())return no("unknown User Profile");
 auto it=pr->second.matricks.find(slot);if(it==pr->second.matricks.end())return no("MAtricks slot is empty");
 if(!it->second.definition)return no(it->second.diagnostic);
 if(!it->second.reset&&!enforced)return no("MAtricks needs actual ordered selection routing");
 s.selected_matricks=slot;s.matricks=*it->second.definition;return ok();
}
namespace {
std::size_t matrix_width(const MatricksCursor& c){
 return c.definition.interleave==1?std::max<std::size_t>(1,c.ordered_base.size()):c.definition.interleave;
}
std::size_t matrix_columns(const MatricksCursor& c){return std::min(matrix_width(c),c.ordered_base.size());}
std::size_t matrix_rows(const MatricksCursor& c){return (c.ordered_base.size()+matrix_width(c)-1)/matrix_width(c);}
}
std::optional<MatricksCursor> begin_matricks_selection(MatricksDefinition def,const std::vector<int>& base){
 if(!def.valid()||base.size()>100000)return {};
 std::set<int> unique;
 for(int f:base)if(f<=0||!unique.insert(f).second)return {};
 return MatricksCursor{def,base,{},{},false};
}
std::vector<int> matricks_selection(const MatricksCursor& c){
 if(c.temporarily_disabled)return c.ordered_base;
 std::vector<int> out;const auto width=matrix_width(c);
 for(std::size_t i=0;i<c.ordered_base.size();++i)
   if((!c.column||i%width==*c.column)&&(!c.row||i/width==*c.row))out.push_back(c.ordered_base[i]);
 return out;
}
SelectionPoolResult choose_matricks_column(MatricksCursor&c,std::optional<std::size_t> slot){
 if(slot&&*slot>=matrix_columns(c))return no("MAtricks column outside ordered selection");
 c.column=slot;c.temporarily_disabled=false;return ok();
}
SelectionPoolResult choose_matricks_row(MatricksCursor&c,std::optional<std::size_t> slot){
 if(slot&&(c.definition.interleave==1||*slot>=matrix_rows(c)))return no("MAtricks row outside interleave selection");
 c.row=slot;c.temporarily_disabled=false;return ok();
}
SelectionPoolResult move_matricks(MatricksCursor&c,MatricksMove m){
 if(m==MatricksMove::Toggle){c.temporarily_disabled=!c.temporarily_disabled;return ok();}
 if(m==MatricksMove::All){c.column.reset();c.row.reset();c.temporarily_disabled=false;return ok();}
 if(m==MatricksMove::AllRows)return choose_matricks_row(c,{});
 bool row=m==MatricksMove::NextRow||m==MatricksMove::PreviousRow;
 bool reverse=m==MatricksMove::Previous||m==MatricksMove::PreviousRow;
 if(row&&c.definition.interleave==1)return no("MAtricks Interleave is Off");
 auto pos=row?c.row:c.column;auto bound=row?matrix_rows(c):matrix_columns(c);
 if(!bound)return no("no ordered fixtures selected");
 if(!pos){if(reverse)return no("MAtricks Previous from all not independently specified");pos=0;}
 else if(reverse){if(*pos==0)return no("MAtricks selection starts here; All resets it");--*pos;}
 else{if(*pos+1>=bound)return no("MAtricks selection ends here; All resets it");++*pos;}
 return row?choose_matricks_row(c,pos):choose_matricks_column(c,pos);
}
SelectionPoolResult change_selection_profile(const SelectionPools&p,SelectionPoolState&s,unsigned profile){
 auto pr=p.profiles.find(profile);if(pr==p.profiles.end())return no("unknown User Profile");
 s.profile=profile;s.selected_mask=pr->second.default_mask_slot;s.selected_matricks=pr->second.matricks.count(1)?1u:0u;
 s.selected_filter=p.filters.count(1)?1u:0u;s.selected_world=p.worlds.count(1)?1u:0u;s.called_filter.reset();s.temporary_filter.reset();s.keep_temporary_until_clear=false;s.matricks=MatricksDefinition{};++s.filter_revision;
 return ok();
}
FilterDecision prepare_filter_use(const SelectionPools&p,const SelectionPoolState&s,const std::vector<ParameterIdentity>& data,FilterUse use,unsigned assigned){
 FilterDecision out;
 // Executing an assigned playback filter is independent of the selected
 // programmer filter and does not consume any called/temporary filter.
 out.temporary=use==FilterUse::ProgrammerAction&&s.temporary_filter.has_value();
 out.effective_filter=use==FilterUse::PlaybackAttributesOnly?assigned:(out.temporary?0:s.called_filter.value_or(s.selected_filter));
 out.revision=s.filter_revision;
 if(use==FilterUse::PlaybackAttributesOnly&&!assigned){out.diagnostic="playback filter assignment required";return out;}
 out.one_use=use==FilterUse::ProgrammerAction&&(out.temporary?!s.keep_temporary_until_clear:s.called_filter.has_value());
 auto it=p.filters.find(out.effective_filter);
 const FilterDefinition* fptr=out.temporary?&*s.temporary_filter:it!=p.filters.end()&&it->second.definition?&*it->second.definition:nullptr;
 if(!fptr){out.diagnostic="selected Filter definition unavailable";return out;}
 auto& f=*fptr;
 if(!f.valid()||(use==FilterUse::ProgrammerAction&&!f.layers)){out.diagnostic="Filter layer settings unavailable";return out;}
 for(std::size_t i=0;i<data.size();++i){
   const auto& v=data[i];unsigned layer=static_cast<unsigned>(v.layer);
   if(layer>2){out.permitted.clear();out.diagnostic="unknown parameter layer";return out;}
   if(use==FilterUse::ProgrammerAction&&!(*f.layers&(1u<<layer)))continue;
   const auto match=f.attributes.matches(v.attribute,v.attribute_name);
   if(!match){out.permitted.clear();out.diagnostic="parameter attribute identity unresolved";return out;}
   if(*match)out.permitted.push_back(i);
 }
 out.ok=true;return out;
}
void finish_filter_use(SelectionPoolState&s,const FilterDecision&d,bool success){
 if(success&&d.ok&&d.one_use&&s.filter_revision==d.revision){
    if(d.temporary&&s.temporary_filter){s.temporary_filter.reset();s.keep_temporary_until_clear=false;++s.filter_revision;}
    else if(!d.temporary&&s.called_filter==d.effective_filter){s.called_filter.reset();++s.filter_revision;}
 }
}
std::optional<bool> world_permits(const WorldDefinition&w,const ParameterIdentity& v){
 if(!w.valid())return {};
 if(!w.all_fixtures){if(v.fixture<=0)return {};if(!w.fixtures.count(v.fixture))return false;}
 return w.attributes.matches(v.attribute,v.attribute_name);
}
std::optional<std::uint32_t> selection_attribute_index(const std::vector<std::string>& names,
 const std::vector<std::uint32_t>& indices,const std::string& name){
 if(name.empty()||names.size()!=indices.size())return {};
 const auto key=folded(name);std::optional<std::uint32_t> out;
 for(std::size_t i=0;i<names.size();++i)if(folded(names[i])==key){
   if(indices[i]==0xffffffffu||out.has_value())return {}; // duplicates/unknown refuse native identity
   out=indices[i];
 }
 return out;
}
FilteredProgrammerValues prepare_programmer_value_filter(const SelectionPools&p,const SelectionPoolState&s,
 const Programmer& programmer,const std::vector<std::string>& names,const std::vector<std::uint32_t>& indices){
 FilteredProgrammerValues out;std::vector<ParameterIdentity> data;
 // Each remembered source descriptor corresponds exactly to a single map entry.
 enum class Source { Dimmer,Channel,Attribute };
 struct Ref{Source source;int key;std::string attr;};
 std::vector<Ref> refs;
 auto add=[&](Source source,int key,std::string name){
   refs.push_back({source,key,name});
   auto index=selection_attribute_index(names,indices,name);
   // Channel entries are intentionally raw address data in the programmer.
   data.emplace_back(source==Source::Channel?0:key,index,ParameterLayer::Value,std::move(name));
 };
 for(const auto&[key,unused]:programmer.raw_values()){(void)unused;add(Source::Dimmer,key,"dim");}
 for(const auto&[key,unused]:programmer.raw_channels()){(void)unused;add(Source::Channel,key,{});}
 for(const auto&[key,unused]:programmer.attributes()){(void)unused;add(Source::Attribute,key.first,key.second);}
 out.decision=prepare_filter_use(p,s,data,FilterUse::ProgrammerAction);
 if(!out.decision.ok)return out;
 for(auto i:out.decision.permitted){
   const auto& r=refs.at(i);
   switch(r.source){
      case Source::Dimmer:{
        out.dimmers.emplace(r.key,programmer.raw_values().at(r.key));
        auto link=programmer.preset_links().dimmers.find(r.key);
        if(link!=programmer.preset_links().dimmers.end())out.links.dimmers.emplace(*link);
        break;
      }
      case Source::Channel:out.channels.emplace(r.key,programmer.raw_channels().at(r.key));break;
      case Source::Attribute:{
        auto k=std::make_pair(r.key,r.attr);
        out.attributes.emplace(k,programmer.attributes().at(k));
        auto link=programmer.preset_links().attributes.find(k);
        if(link!=programmer.preset_links().attributes.end())out.links.attributes.emplace(*link);
        break;
      }
   }
 }
 return out;
}
namespace {
std::optional<bool> programmer_selected_fixture(const Programmer&p,int fixture){
 if(fixture<=0)return {};
 if(p.selection().empty())return false;
 if(p.selection_kind()!=ObjectKind::Fixture)return {}; // not a guessed Channel->Fixture mapping
 return std::find(p.selection().begin(),p.selection().end(),fixture)!=p.selection().end();
}
template<class Map>bool attr_has(const Map& attrs,int fixture,const std::string* name=nullptr){
 const auto key=name?folded(*name):std::string{};
 for(auto it=attrs.lower_bound({fixture,{}});it!=attrs.end()&&it->first.first==fixture;++it)
    if(!name||folded(it->first.second)==key)return true;
 return false;
}
}
MaskFacts fixture_programmer_mask_facts(const Programmer&p,int fixture){
 MaskFacts f;f.fixture=fixture;f.selected=programmer_selected_fixture(p,fixture);
 if(fixture<=0)return f;
 const bool active=p.raw_values().count(fixture)||attr_has(p.attributes(),fixture);
 const bool present=active||p.released_values().count(fixture)||attr_has(p.released_attributes(),fixture);
 // A raw-address channel may require a separate sheet/patch mapping.
 if(active||p.raw_channels().empty())f.active=active;
 if(present||(p.raw_channels().empty()&&p.released_channels().empty()))f.in_programmer=present;
 return f;
}
MaskFacts attribute_programmer_mask_facts(const Programmer&p,int fixture,std::string attribute,
 std::optional<std::uint32_t> native_index){
 MaskFacts f;f.fixture=fixture;f.attribute=native_index;f.attribute_name=attribute;
 f.selected=programmer_selected_fixture(p,fixture);
 if(fixture<=0||attribute.empty())return f;
 const bool dimmer=folded(attribute)=="dim"||folded(attribute)=="dimmer";
 const bool active=dimmer?p.raw_values().count(fixture)!=0:attr_has(p.attributes(),fixture,&attribute);
 const bool present=active||(dimmer?p.released_values().count(fixture)!=0:attr_has(p.released_attributes(),fixture,&attribute));
 if(active||p.raw_channels().empty())f.active=active;
 if(present||(p.raw_channels().empty()&&p.released_channels().empty()))f.in_programmer=present;
 return f;
}
MaskProjection apply_mask_side(const MaskDefinition&d,bool fixture_side,const std::vector<MaskFacts>& facts){
 MaskProjection out;if(!d.valid()){out.diagnostic="invalid Mask rule";return out;}
 const auto& rules=fixture_side?d.fixtures:d.attributes;
 std::size_t show=0,hide=0;
 for(const auto&r:rules)if(r.predicate!=MaskPredicate::None){
    if(r.mode==MaskRuleMode::Hide)++hide;else ++show;
 }
 // Original stock Seq- independently verifies a single Hide veto after
 // the positive union (Used Sequence OR In Programmer, minus default).
 // Multiple simultaneous Hide criteria still lack an observed control.
 if(hide>1){out.diagnostic="multiple Hide mask rules not independently verified";return out;}
 for(std::size_t i=0;i<facts.size();++i){
   bool keep=show==0,hide_match=false,unknown_show=false,unknown_hide=false;
   for(const auto&r:rules)if(r.predicate!=MaskPredicate::None){
      auto yes=predicate(r,facts[i]);
      if(!yes){if(r.mode==MaskRuleMode::Hide)unknown_hide=true;else unknown_show=true;continue;}
      bool match=*yes;if(r.invert)match=!match;
      if(r.mode==MaskRuleMode::Hide)hide_match|=match;else keep|=match;
   }
   if(hide_match||(!keep&&!unknown_show))continue;
   if(!keep||unknown_hide){
      out.visible.clear();out.diagnostic="Mask requires unavailable programmer/sheet facts";return out;
   }
   out.visible.push_back(i);
 }
 out.ok=true;return out;
}
MaskProjection apply_selected_mask(const SelectionPools&p,const SelectionPoolState&s,bool side,const std::vector<MaskFacts>& facts){
 auto pr=p.profiles.find(s.profile);if(pr==p.profiles.end())return {false,{},"unknown User Profile"};
 auto it=pr->second.masks.find(s.selected_mask);if(it==pr->second.masks.end()||!it->second.definition)return {false,{},"selected Mask rules unavailable"};
 return apply_mask_side(*it->second.definition,side,facts);
}
} // namespace gma2port

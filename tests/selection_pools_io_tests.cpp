#include "gma2port/selection_pools_io.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
using namespace gma2port;
namespace {
std::string insert_after(std::string text,const std::string& anchor,const std::string& insertion){
 auto p=text.find(anchor);assert(p!=text.npos);p=text.find('\n',p);assert(p!=text.npos);text.insert(p+1,insertion);return text;
}
std::string replaced(std::string text,const std::string& old,const std::string& next){
 auto p=text.find(old);assert(p!=text.npos);text.replace(p,old.size(),next);return text;
}
}
int main(){
 SavedSelectionPools source{SelectionPools::factory(),{},{"DIM","PAN","Unknown"},{0,8,0xffffffffu}};
 auto profile2=SelectionPools::factory(2);
 source.pools.profiles.emplace(2,std::move(profile2.profiles.at(2)));
 auto& p=source.pools;
 assert(put_filter(p,7,"Only \"Dim\"",{AttributeMembership{false,{},{"DIM"}},1u}).ok);
 assert(put_world(p,44,"Restricted",{false,{2,104},AttributeMembership{false,{1,22},{}}}).ok);
 MaskDefinition md;
 md.fixtures[1].predicate=MaskPredicate::SavedSelection;
 md.fixtures[1].fixture_ids={2,104};
 md.attributes[3].predicate=MaskPredicate::SavedAttributes;
 md.attributes[3].attributes={false,{},{"DIM","PAN"}};
 md.attributes[3].mode=MaskRuleMode::Hide;
 md.attributes[3].invert=true;
 assert(put_mask(p,2,81,"Fixture & attr",md).ok);
 assert(put_matricks(p,2,127,"Interleave 2",{2}).ok);
 FilterPoolObject opaque_filter;
 opaque_filter.origin={0,555,68,true,12345,678};
 opaque_filter.label="native unresolved";
 opaque_filter.diagnostic="unverified body";
 p.filters.emplace(555,opaque_filter);
 MaskPoolObject opaque_mask;
 opaque_mask.origin={1,803,256,true,66,100};
 opaque_mask.label="unknown mask";
 opaque_mask.diagnostic="unknown criterion";
 p.profiles.at(1).masks.emplace(803,opaque_mask);
 MatricksPoolObject opaque_mt;
 opaque_mt.origin={2,805,238,true,66,100};
 opaque_mt.label="unknown matrix";
 opaque_mt.diagnostic="settings not verified";
 p.profiles.at(2).matricks.emplace(805,opaque_mt);
 // Explicitly absent profile Mask/MAtricks pools stay absent, not stock-seeded.
 p.profiles[3].default_mask_slot=0;
 SelectionPoolState s1;
 s1.selected_filter=555;s1.selected_mask=803;s1.selected_world=1;
 s1.called_filter=7;
 assert(set_temporary_filter(s1,{AttributeMembership{false,{},{"PAN"}},1u},true).ok);
 source.states.emplace(1,s1);
 SelectionPoolState s2;
 s2.profile=2;s2.selected_filter=7;s2.selected_world=44;s2.selected_mask=81;
 assert(select_matricks(p,s2,127,true).ok);
 source.states.emplace(2,s2);
 SelectionPoolState s3;
 assert(change_selection_profile(p,s3,3).ok);
 source.states.emplace(3,s3);
 std::string error;std::ostringstream o;
 assert(write_selection_pools(o,source,error)&&error.empty());
 auto encoded=o.str();
 std::istringstream in(encoded+"follow-on own-show record\n");SavedSelectionPools loaded;
 assert(read_selection_pools(in,loaded,error)&&error.empty());
 std::string remaining;assert(std::getline(in,remaining)&&remaining=="follow-on own-show record");
 assert(loaded.attribute_names==source.attribute_names&&loaded.attribute_indices==source.attribute_indices);
 assert(loaded.pools.filters.size()==3&&loaded.pools.worlds.size()==2&&loaded.pools.profiles.size()==3);
 const auto& q=loaded.pools;
 assert(q.filters.count(2)==0&&q.filters.count(7)==1&&q.filters.at(7).label=="Only \"Dim\"");
 assert(q.filters.at(7).definition==p.filters.at(7).definition);
 assert(q.filters.at(555).origin.slot==555&&q.filters.at(555).origin.native_class==68&&q.filters.at(555).origin.native&&q.filters.at(555).origin.native_body_offset==0);
 assert(!q.filters.at(555).definition&&q.filters.at(555).diagnostic==opaque_filter.diagnostic);
 assert(q.worlds.at(44).definition->fixtures==std::set<int>({2,104})&&q.worlds.at(44).definition->attributes==p.worlds.at(44).definition->attributes);
 assert(q.profiles.at(2).masks.at(81).definition==md);
 assert(!q.profiles.at(1).masks.at(803).definition&&q.profiles.at(1).masks.at(803).origin.native_class==256);
 assert(!q.profiles.at(2).matricks.at(805).definition&&q.profiles.at(2).matricks.at(805).origin.profile==2);
 assert(q.profiles.at(3).masks.empty()&&q.profiles.at(3).matricks.empty()&&q.profiles.at(3).default_mask_slot==0);
 const auto& a=loaded.states.at(1);const auto& b=loaded.states.at(2);
 assert(a.selected_filter==555&&a.selected_mask==803&&a.selected_world==1&&!a.called_filter&&!a.temporary_filter&&!a.keep_temporary_until_clear&&!a.filter_revision);
 assert(b.selected_filter==7&&b.selected_mask==81&&b.selected_world==44&&b.selected_matricks==127&&b.matricks.interleave==2);
 assert(loaded.states.at(3).selected_mask==0&&loaded.states.at(3).selected_matricks==0);
 std::ostringstream canonical;assert(write_selection_pools(canonical,loaded,error)&&canonical.str()==encoded);
 // Corruption leaves the previous complete destination untouched.
 const auto bad=[&](const std::string& malformed){
   std::istringstream x(malformed);assert(!read_selection_pools(x,loaded,error)&&!error.empty());
   std::ostringstream y;assert(write_selection_pools(y,loaded,error)&&y.str()==encoded);
 };
 bad(replaced(encoded,"selection-pools-v1 3","selection-pools-v1 10001"));
 bad(replaced(encoded,"sp-filter 7 ","sp-filter 1 "));
 bad(replaced(encoded,"sp-filter 7 0 0","sp-filter 7 0 2"));
 bad(replaced(encoded," N 1 \"DIM\""," N 2 \"DIM\" \"DIM\""));
 bad(replaced(encoded,"sp-rule F 0 0 0 0 0 I 0","sp-rule F 0 99 0 0 0 I 0"));
 bad(replaced(encoded,"sp-state 2 7 81 44 127","sp-state 2 9999 81 44 127"));
 bad(replaced(encoded,"end-selection-pools\n","something else\n"));
 bad(replaced(encoded,"end-selection-pools\n","end-selection-pools extra\n"));
 bad(encoded.substr(0,encoded.size()/2));
 bad(insert_after(encoded,"sp-filter 1 ","sp-filter 1 0 1 \"Extra\" \"\" 0\n"));
 auto invalid=loaded;invalid.states.at(1).selected_filter=1234;
 std::ostringstream blocked;assert(!write_selection_pools(blocked,invalid,error)&&!error.empty()&&blocked.str().empty());
 std::cout<<"Selection pool IO: sparse native identities, authored definitions, per-profile choices, exact roundtrip and transactional rejection passed\n";
}

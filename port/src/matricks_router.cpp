#include "gma2port/matricks_router.hpp"
#include "gma2port/fixture_profile.hpp"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <sstream>
#include <limits>
namespace gma2port {
namespace {
using Action=MatricksRouteAction;
MatricksRouteResult failure(std::string msg){return {false,false,std::move(msg)};}
MatricksRouteResult success(std::string msg={},bool changed=false){return {true,changed,std::move(msg)};}
bool selected_kind(ObjectKind k){return k==ObjectKind::Fixture||k==ObjectKind::Channel;}
std::optional<MatricksDefinition> definition(const SelectionPools&p,const SelectionPoolState&s){
    if(!s.matricks.valid())return {};
    if(!s.selected_matricks)return s.matricks;
    auto pr=p.profiles.find(s.profile);if(pr==p.profiles.end())return {};
    auto slot=pr->second.matricks.find(s.selected_matricks);
    if(slot==pr->second.matricks.end()||!slot->second.definition||
       *slot->second.definition!=s.matricks)return {};
    return slot->second.definition;
}
std::size_t width(const MatricksCursor&c){return c.definition.interleave==1?std::max<std::size_t>(1,c.ordered_base.size()):c.definition.interleave;}
std::size_t rows(const MatricksCursor&c){return (c.ordered_base.size()+width(c)-1)/width(c);}
std::size_t columns(const MatricksCursor&c){return std::min(c.ordered_base.size(),width(c));}
std::optional<unsigned> positive(std::string_view text){
 unsigned n=0;if(text.empty())return {};
 auto r=std::from_chars(text.data(),text.data()+text.size(),n);
 return r.ec==std::errc{}&&r.ptr==text.data()+text.size()&&n>=1&&n<=1024?std::optional<unsigned>{n}:std::nullopt;
}
std::optional<MatricksDomain> valid_domain(std::optional<MatricksDomain> domain){
 if(!domain||!selected_kind(domain->kind)||domain->ordered_ids.size()>100000)return {};
 auto& ids=domain->ordered_ids;
 if(std::any_of(ids.begin(),ids.end(),[](int f){return f<=0;}))return {};
 if(std::set<int>(ids.begin(),ids.end()).size()!=ids.size())return {}; // retain actual public-ID order
 if(ids.empty())return {};
 return domain;
}
}
std::optional<MatricksDomain> matricks_patch_domain(const PatchTable& patch,ObjectKind public_kind,
 const std::optional<std::set<int>>& allowed){
 if(public_kind!=ObjectKind::Fixture&&public_kind!=ObjectKind::Channel)return {};
 if(public_kind==ObjectKind::Channel&&!patch.has_authored_channel_ids())return {};
 std::vector<std::pair<std::uint32_t,int>> ids;
 for(const auto& entry:patch.entries()){
    if(entry.fixture<=0||(allowed&&!allowed->count(entry.fixture)))continue;
    if(public_kind==ObjectKind::Fixture)ids.emplace_back(static_cast<std::uint32_t>(entry.fixture),entry.fixture);
    else if(entry.authored_channel_id&&entry.channel_id){
      if(entry.channel_id>static_cast<std::uint32_t>(std::numeric_limits<int>::max()))return {};
      const auto* exact=patch.find_authored_channel_id(static_cast<int>(entry.channel_id));
      if(!exact||exact->fixture!=entry.fixture||resolve_dimmer(patch,entry.fixture).kind==DimmerKind::Unavailable)return {};
      ids.emplace_back(entry.channel_id,entry.fixture);
    }
 }
 std::sort(ids.begin(),ids.end());
 MatricksDomain domain;domain.kind=ObjectKind::Fixture;
 std::uint32_t previous=0;
 for(const auto&[public_id,fixture]:ids){if(public_id==previous)return {};previous=public_id;domain.ordered_ids.push_back(fixture);}
 if(domain.ordered_ids.empty())return {};
 return valid_domain(domain);
}
MatrixCommandParse parse_matricks_route(std::string_view text){
 std::string lower;lower.reserve(text.size());for(unsigned char ch:text)lower.push_back(static_cast<char>(std::tolower(ch)));
 std::istringstream input(lower);std::vector<std::string> tokens;std::string word;
 while(input>>word)tokens.push_back(word);
 if(tokens.empty())return {};
 const auto& head=tokens[0];
 auto yes=[](Action a,unsigned w=1,unsigned col=0){return MatrixCommandParse{true,MatricksRouteCommand{a,w,col},{}};};
 auto no=[](std::string diagnostic){return MatrixCommandParse{true,{},std::move(diagnostic)};};
 auto simple=[&](Action a){return tokens.size()==1?yes(a):no("Unexpected MAtricks command operand");};
 if(head=="next")return simple(Action::Next);
 if(head=="prev"||head=="previous"||head=="previo")return simple(Action::Previous);
 if(head=="nextrow"||head=="nextr")return simple(Action::NextRow);
 if(head=="prevrow"||head=="prevr")return simple(Action::PreviousRow);
 if(head=="all")return simple(Action::All);
 if(head=="allrows"||head=="allr")return simple(Action::AllRows);
 if(head=="matricksreset"||head=="matricksr"||head=="mr")return simple(Action::Reset);
 if(head=="matricks"){
   if(tokens.size()<2)return {}; // object selector waiting for slot
   if(tokens[1]=="toggle"||tokens[1]=="on"||tokens[1]=="off"){
     if(tokens.size()!=2)return no("Unexpected MAtricks mode operand");
     return yes(tokens[1]=="toggle"?Action::Toggle:tokens[1]=="on"?Action::Enable:Action::Disable);
   }
   return {}; // MAtricks pool address or another object parser action
 }
 if(head=="matricksinterleave"||head=="matricksi"||head=="mi"){
   if(tokens.size()!=2)return no("MAtricksInterleave needs width, column.width, +, -, or Off");
   auto v=std::string_view(tokens[1]);
   if(v=="off")return yes(Action::Interleave,1);
   if(v=="+")return yes(Action::WidthUp);
   if(v=="-")return yes(Action::WidthDown);
   auto dot=v.find('.');
   if(dot==std::string_view::npos){auto w=positive(v);return w?yes(Action::Interleave,*w):no("Invalid MAtricks interleave width");}
   auto col=positive(v.substr(0,dot)),w=positive(v.substr(dot+1));
   if(!col||!w||*w<2||*col>*w)return no("Invalid MAtricks interleave column.width");
   return yes(Action::InterleaveColumn,*w,*col);
 }
 return {};
}
MatricksRouteResult MatricksRouter::adopt_external(const Programmer&p,const SelectionPools&pool,const SelectionPoolState&s){
 auto def=definition(pool,s);if(!def)return failure("Selected MAtricks settings unavailable; select Reset");
 const auto kind=p.selection_kind();
 if(!p.selection().empty()&&!selected_kind(kind))return failure("MAtricks requires Fixture or Channel selection");
 auto next=begin_matricks_selection(*def,p.selection());if(!next)return failure("Invalid ordered MAtricks base selection");
 cursor_=std::move(next);profile_=s.profile;kind_=kind;return success();
}
MatricksRouteResult MatricksRouter::reconcile(const Programmer&p,const SelectionPools&pool,const SelectionPoolState&s){
 auto def=definition(pool,s);if(!def)return failure("Selected MAtricks settings unavailable; select Reset");
 if(!cursor_||profile_!=s.profile||cursor_->definition!=*def||
    p.selection()!=matricks_selection(*cursor_)||(!p.selection().empty()&&p.selection_kind()!=kind_))
   return adopt_external(p,pool,s);
 return success();
}
MatricksRouteResult MatricksRouter::project(Programmer&p,const PatchTable* patch){
 if(!cursor_)return failure("No ordered MAtricks selection");
 const auto wanted=matricks_selection(*cursor_);
 if(!cursor_->ordered_base.empty()&&wanted.empty())return failure("No fixture occupies that MAtricks row/column");
 if(wanted==p.selection()&&(wanted.empty()||p.selection_kind()==kind_))return success("MAtricks selection unchanged");
 if(!selected_kind(kind_)||wanted.empty())return failure("MAtricks projection has no resolved selection namespace");
 if(kind_==ObjectKind::Channel&&patch&&patch->has_authored_channel_ids())
   return failure("Raw Channel selection conflicts with authored logical Channel IDs");
 Command select;select.kind=CommandKind::Select;select.target.kind=kind_;
 for(int id:wanted)select.target.ranges.push_back({id,id});
 Programmer candidate=p;auto result=candidate.apply(select,patch);
 if(!result.ok||candidate.selection()!=wanted||candidate.selection_kind()!=kind_)
    return failure(result.ok?"MAtricks projection did not resolve exact selection":result.message);
 p=std::move(candidate);return success("MAtricks selected "+std::to_string(wanted.size())+" of "+std::to_string(cursor_->ordered_base.size()),true);
}
MatricksRouteResult MatricksRouter::select_pool(const SelectionPools&pool,SelectionPoolState&s,unsigned slot,Programmer&p,const PatchTable* patch){
 auto next=*this;auto st=s;auto result=select_matricks(pool,st,slot,true);
 if(!result.ok)return failure(result.diagnostic);
 // Preserve the full selection base when applying a new known settings object.
 // An unresolved prior object must still permit recovery via Reset.
 if(auto prior=next.reconcile(p,pool,s);!prior.ok){auto base=begin_matricks_selection(st.matricks,p.selection());if(!base)return failure("Cannot resolve selection base");next.cursor_=std::move(base);next.kind_=p.selection_kind();}
 else{next.cursor_=begin_matricks_selection(st.matricks,next.cursor_->ordered_base);}
 next.profile_=st.profile;auto projection=next.project(p,patch);if(!projection.ok)return projection;
 s=std::move(st);*this=std::move(next);projection.message="MAtricks "+std::to_string(slot)+" applied";return projection;
}
MatricksRouteResult MatricksRouter::execute(const SelectionPools&pool,SelectionPoolState&s,const MatricksRouteCommand&cmd,Programmer&p,const PatchTable* patch,std::optional<MatricksDomain> domain){
 auto next=*this;auto st=s;
 if(cmd.action==Action::Reset){
   if(auto pr=pool.profiles.find(st.profile);pr!=pool.profiles.end()){
     auto reset=pr->second.matricks.find(1);if(reset!=pr->second.matricks.end()&&reset->second.reset)return select_pool(pool,s,1,p,patch);
   }
   // Explicit keyword resets runtime independently of an absent pool.
   st.selected_matricks=0;st.matricks={};
   if(auto prior=next.reconcile(p,pool,s);prior.ok)next.cursor_=begin_matricks_selection(st.matricks,next.cursor_->ordered_base);
   else{next.cursor_=begin_matricks_selection(st.matricks,p.selection());next.kind_=p.selection_kind();}
 }else{
   auto initial=next.reconcile(p,pool,st);if(!initial.ok)return initial;
   auto& c=*next.cursor_;
   const auto a=cmd.action;
   if(a==Action::Interleave||a==Action::InterleaveColumn||a==Action::WidthUp||a==Action::WidthDown){
      unsigned w=cmd.width;
      if(a==Action::WidthUp){if(c.definition.interleave>=1024)return failure("MAtricks interleave width limit");w=c.definition.interleave+1;}
      if(a==Action::WidthDown){if(c.definition.interleave<=1)return failure("MAtricks interleave already Off");w=c.definition.interleave-1;}
      MatricksDefinition def{w};if(!def.valid())return failure("Invalid MAtricks interleave width");
      auto base=begin_matricks_selection(def,c.ordered_base);
      if(!base)return failure("Invalid MAtricks base selection");
      if(a==Action::InterleaveColumn){
        if(!cmd.column||cmd.column>w||w==1)return failure("Invalid MAtricks column.width");
        auto r=choose_matricks_column(*base,cmd.column-1);if(!r.ok)return failure(r.diagnostic);
      }
      next.cursor_=std::move(base);st.matricks=def;st.selected_matricks=0;
   }else if(a==Action::Toggle||a==Action::Enable||a==Action::Disable){
      c.temporarily_disabled=a==Action::Toggle?!c.temporarily_disabled:a==Action::Disable;
   }else if(a==Action::All){
      // Original All is Single X=None; it does not erase Single Y.
      if(auto r=choose_matricks_column(c,{});!r.ok)return failure(r.diagnostic);
   }else if(a==Action::AllRows){
      if(c.definition.interleave==1)return failure("MAtricks Interleave is Off");
      if(auto r=choose_matricks_row(c,{});!r.ok)return failure(r.diagnostic);
   }else{
      const bool row=a==Action::NextRow||a==Action::PreviousRow;
      const bool reverse=a==Action::Previous||a==Action::PreviousRow;
      if(row&&c.definition.interleave==1)return failure("MAtricks Interleave is Off");
      // Original Next/Previous without a selection, or from a single
      // un-subselected fixture, use actual neighbouring fixture/channel IDs.
      const bool idle=!row&&c.definition.interleave==1&&!c.column&&!c.row&&c.ordered_base.size()<=1;
      if(idle){
        auto d=valid_domain(std::move(domain));if(!d)return failure("No authoritative accessible Fixture/Channel ID domain");
        if(!c.ordered_base.empty()&&d->kind!=next.kind_)return failure("MAtricks idle selection namespace differs from patch domain");
        auto& ids=d->ordered_ids;int id=0;
        if(c.ordered_base.empty())id=reverse?ids.back():ids.front();
        else{
          auto it=std::find(ids.begin(),ids.end(),c.ordered_base.front());
          if(it==ids.end())return failure("Current selection is absent from authoritative public-ID domain");
          if(reverse){if(it==ids.begin())return failure("Reached first accessible ID");id=*--it;}
          else{if(++it==ids.end())return failure("Reached last accessible ID");id=*it;}
        }
        next.cursor_=begin_matricks_selection(c.definition,{id});next.kind_=d->kind;
      }else{
        const auto bound=row?rows(c):columns(c);if(!bound)return failure("No ordered fixtures selected");
        auto position=row?c.row:c.column;
        if(!position)position=reverse?bound-1:0; // documented Previous/PrevRow from whole selection
        else if(reverse){if(*position==0)return failure("MAtricks starts here; use All/AllRows");--*position;}
        else {if(*position+1>=bound)return failure("MAtricks ends here; use All/AllRows");++*position;}
        auto r=row?choose_matricks_row(c,position):choose_matricks_column(c,position);
        if(!r.ok)return failure(r.diagnostic);
      }
   }
 }
 next.profile_=st.profile;
 auto r=next.project(p,patch);if(!r.ok)return r;
 s=std::move(st);*this=std::move(next);return r;
}
MatricksRouteResult MatricksRouter::store_simple(SelectionPools&p,const SelectionPoolState&s,unsigned slot,std::string label)const{
 auto def=definition(p,s);if(!def)return failure("MAtricks settings unavailable");
 if(cursor_&&profile_==s.profile&&(cursor_->column||cursor_->row||cursor_->temporarily_disabled))
   return failure("This MAtricks slot format only supports simple interleave width; reset Single X/Y and enable before storing");
 auto r=put_matricks(p,s.profile,slot,std::move(label),*def);
 return r.ok?success("Stored MAtricks "+std::to_string(slot)):failure(r.diagnostic);
}
void MatricksRouter::clear_all(const SelectionPools&p,SelectionPoolState&s){
 discard_runtime();s.selected_matricks=0;s.matricks={};
 auto pr=p.profiles.find(s.profile);
 if(pr!=p.profiles.end())if(auto it=pr->second.matricks.find(1);it!=pr->second.matricks.end()&&it->second.reset)s.selected_matricks=1;
}
} // namespace gma2port

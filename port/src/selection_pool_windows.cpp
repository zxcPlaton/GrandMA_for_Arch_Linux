#include "gma2port/selection_pool_windows.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <utility>
namespace gma2port {
namespace {
constexpr std::uint32_t kSelected=0x218323,kCalled=0x4ea154,kLock=0xcf2424;
std::string fold(std::string v){for(char& c:v)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return v;}
const char* title(SelectionWindowKind k){
 switch(k){case SelectionWindowKind::FilterPool:return "Filter";case SelectionWindowKind::MaskPool:return "Mask";
 case SelectionWindowKind::WorldPool:return "World";case SelectionWindowKind::MatricksPool:return "MAtricks";
 case SelectionWindowKind::CommandFilter:return "Command Filter";}return "";
}
SelectionObjectKind object_kind(SelectionWindowKind k){
 switch(k){case SelectionWindowKind::MaskPool:return SelectionObjectKind::Mask;
 case SelectionWindowKind::WorldPool:return SelectionObjectKind::World;
 case SelectionWindowKind::MatricksPool:return SelectionObjectKind::Matricks;default:return SelectionObjectKind::Filter;}
}
void fill(Surface&s,Rect r,std::uint32_t c){if(!r.empty())s.fill_rect(r.x,r.y,r.w,r.h,c);}
void frame(Surface&s,Rect r,std::uint32_t c){if(!r.empty())s.frame_rect(r.x,r.y,r.w,r.h,c);}
void text(Surface&s,Rect r,std::string v,std::uint32_t c,int size=12){
 if(r.w<9||r.h<8)return;
 size=std::clamp(size,7,std::max(7,r.h-4));
 while(size>7&&stroke_text_width(v,size)>r.w-6)--size;
 while(!v.empty()&&stroke_text_width(v,size)>r.w-6)v.pop_back();
 if(!v.empty())s.stroke_text_line(r.x+3,r.y+std::max(2,(r.h-size)/2),v,c,size);
}
void button(Surface&s,const Theme&t,Rect r,const std::string& v,bool on=false,bool available=true){
 if(r.empty())return;
 fill(s,r,t.well);frame(s,r,on?t.accent_dark:t.frame);
 text(s,r,v,available?(on?t.accent:t.text):t.text_muted,12);
}
void lock(Surface&s,Rect q){
 if(q.w<22||q.h<15)return;
 const int x=q.x+q.w-15,y=q.y+3;
 s.frame_rect(x+3,y,6,6,kLock);s.fill_rect(x+1,y+4,10,7,kLock);s.fill_rect(x+5,y+6,2,3,0);
}
SelectionWindowAction yes(std::string m={}){return {true,true,false,{},0,PendingVerb::None,std::move(m)};}
SelectionWindowAction fail(std::string m){return {true,false,false,{},0,PendingVerb::None,std::move(m)};}
SelectionWindowAction result(SelectionPoolWindowState& w,SelectionPoolResult r){
 w.notice=r.diagnostic;return r.ok?yes():fail(r.diagnostic);
}
const char* predicate_name(MaskPredicate p){
 switch(p){
 case MaskPredicate::None:return "(none)";
 case MaskPredicate::Active:return "Active";
 case MaskPredicate::InProgrammer:return "In Programmer";
 case MaskPredicate::Parked:return "Parked";
 case MaskPredicate::UsedSelectedSequence:return "Used in Sel.Seq";
 case MaskPredicate::UsedShow:return "Used in Show";
 case MaskPredicate::Selected:return "Selected";
 case MaskPredicate::DmxTested:return "DMX-tested";
 case MaskPredicate::FadeDelay:return "Fade/Delay";
 case MaskPredicate::Effect:return "Effect";
 case MaskPredicate::Look:return "Look";
 case MaskPredicate::Live:return "Live";
 case MaskPredicate::SavedSelection:return "In Saved Selection";
 case MaskPredicate::AtNonDefault:return "At NonDefault";
 case MaskPredicate::CurrentPresetType:return "Of Current PresetType";
 case MaskPredicate::CurrentFeatureType:return "Of Current FeatureType";
 case MaskPredicate::SavedAttributes:return "In Saved Attributes";
 }
 return "Unavailable";
}
bool predicate_available(MaskPredicate p,const SelectionPoolWindowContext& c){
 if(p==MaskPredicate::None)return true;
 if(c.mask_capabilities)return c.mask_capabilities->count(p)!=0;
 return p==MaskPredicate::Active||p==MaskPredicate::InProgrammer||p==MaskPredicate::Selected||
        p==MaskPredicate::SavedSelection||p==MaskPredicate::SavedAttributes;
}
MaskRule* mask_rule(SelectionPoolWindowState&w,SelectionRuleTarget target){
 if(!w.mask_draft||target.row>=4)return nullptr;
 return target.fixture_side?&w.mask_draft->definition.fixtures[target.row]:&w.mask_draft->definition.attributes[target.row];
}
const MaskRule* mask_rule(const SelectionPoolWindowState&w,SelectionRuleTarget target){
 if(!w.mask_draft||target.row>=4)return nullptr;
 return target.fixture_side?&w.mask_draft->definition.fixtures[target.row]:&w.mask_draft->definition.attributes[target.row];
}
std::optional<FilterDefinition> panel_definition(const SelectionPools&p,const SelectionPoolState&s,
 const SelectionPoolWindowState&w,FilterPanelMode mode){
 if(mode==FilterPanelMode::Command)return effective_command_filter(p,s);
 if(mode==FilterPanelMode::PoolEditor)return w.filter_draft?std::optional<FilterDefinition>{w.filter_draft->definition}:std::nullopt;
 if(w.mask_attribute_target&&w.mask_attribute_membership)
    return FilterDefinition{*w.mask_attribute_membership,7u};
 return {};
}
SelectionWindowAction update_definition(SelectionPoolState&s,SelectionPoolWindowState&w,
 FilterPanelMode mode,FilterDefinition d){
 if(!d.valid()||!d.layers)return fail("Filter values/layers unavailable");
 if(mode==FilterPanelMode::Command)return result(w,set_temporary_filter(s,std::move(d),s.keep_temporary_until_clear));
 if(mode==FilterPanelMode::PoolEditor&&w.filter_draft){w.filter_draft->definition=std::move(d);return yes();}
 if(mode==FilterPanelMode::MaskAttributes&&w.mask_attribute_target&&w.mask_attribute_membership){
   w.mask_attribute_membership=std::move(d.attributes);return yes();
 }
 return fail("Filter editor no longer refers to an object");
}
std::optional<bool> group_checked(const AttributeMembership& m,const FilterAttributeButton& b,
 const SelectionPoolWindowContext& c){
 bool all=true;
 for(auto idx:b.members){
   if(idx>=c.attributes.size())return {};
   const auto&a=c.attributes[idx];auto yes=m.matches(a.native_index,a.name);
   if(!yes)return {};
   all&=*yes;
 }
 return all;
}
bool catalog_indices(const SelectionPoolWindowContext& c){
 std::set<std::uint32_t> ids;
 return !c.attributes.empty()&&std::all_of(c.attributes.begin(),c.attributes.end(),[&](const auto&a){return a.native_index&&ids.insert(*a.native_index).second;});
}
std::optional<AttributeMembership> toggled_members(AttributeMembership m,const FilterAttributeButton& b,
 const SelectionPoolWindowContext& c){
 auto checked=group_checked(m,b,c);if(!checked)return {};
 const bool by_index=!m.indices.empty()||(m.names.empty()&&catalog_indices(c));
 if(m.all){
   if(!c.complete_attribute_catalog)return {};
   m.all=false;
   for(const auto&a:c.attributes){
     if(by_index){if(!a.native_index)return {};m.indices.insert(*a.native_index);}
     else {if(a.name.empty())return {};m.names.insert(fold(a.name));}
   }
 }
 for(const auto idx:b.members){
   const auto&a=c.attributes.at(idx);
   if(by_index){if(!a.native_index)return {};if(*checked)m.indices.erase(*a.native_index);else m.indices.insert(*a.native_index);}
   else{
     if(a.name.empty())return {};
     const auto name=fold(a.name);
     if(*checked){for(auto i=m.names.begin();i!=m.names.end();)if(fold(*i)==name)i=m.names.erase(i);else ++i;}
     else if(std::none_of(m.names.begin(),m.names.end(),[&](const auto&k){return fold(k)==name;}))m.names.insert(name);
   }
 }
 if(!m.valid())return {};
 return m;
}
void begin_label(SelectionPoolWindowState&w,SelectionLabelEdit k,std::string value){
 w.label_edit=k;w.label_buffer=std::move(value);w.caret=w.label_buffer.size();
}
void label_overlay(Surface&s,const Theme&t,Rect host,const SelectionPoolWindowState&w){
 if(w.label_edit==SelectionLabelEdit::None)return;
 Rect box{host.x+host.w/5,host.y+host.h/2-36,host.w*3/5,72};fill(s,box,t.panel);frame(s,box,t.accent_dark);
 text(s,{box.x+5,box.y+2,box.w-10,23},"Name (Please / Enter to confirm)",t.accent);
 Rect field{box.x+5,box.y+27,box.w-10,30};fill(s,field,t.well);frame(s,field,t.frame);
 text(s,field,w.label_buffer,t.text,14);
 int cx=field.x+3+stroke_text_width(w.label_buffer.substr(0,std::min(w.caret,w.label_buffer.size())),14);
 if(cx<field.x+field.w-4)s.fill_rect(cx,field.y+5,1,field.h-10,t.accent);
}
} // namespace

SelectionPoolLayout selection_pool_layout(Rect body,PoolGridShape shape,const SelectionPoolWindowState&w){
 SelectionPoolLayout l;l.body=body;l.grid=pool_grid_layout(body,shape);l.header=pool_grid_header(l.grid);
 for(int i=0;i<l.grid.slot_count();++i){
   const auto slot=w.first_slot+static_cast<unsigned>(i);
   if(slot<=10000)l.cells.push_back({pool_grid_rect(l.grid,i),slot});
 }return l;
}
Rect selection_pool_editor_rect(Rect host){
 if(host.w<200||host.h<140)return host;
 int w=std::min(host.w-12,960),h=std::min(host.h-12,620);
 return {host.x+(host.w-w)/2,host.y+(host.h-h)/2,w,h};
}
SelectionFilterLayout selection_filter_layout(Rect r,FilterPanelMode mode,const SelectionPoolWindowState&w,
 const SelectionPoolWindowContext& c){
 SelectionFilterLayout l;l.frame=r;if(r.empty())return l;
 const int top=std::min(std::clamp(r.h/18,20,34),std::max(1,r.w/5)),bottom=std::clamp(r.h/15,23,36),m=3;
 l.title={r.x,r.y,std::max(0,r.w-5*top),top};
 l.zoom_out={r.x+r.w-5*top,r.y,top,top};
 l.zoom_in={r.x+r.w-4*top,r.y,top,top};
 l.none={r.x+r.w-3*top,r.y,top,top};
 l.all={r.x+r.w-2*top,r.y,top,top};
 l.close=mode==FilterPanelMode::Command?Rect{}:Rect{r.x+r.w-top,r.y,top,top};
 if(r.w<180||r.h<100)return l;
 Rect work{r.x+m,r.y+top+m,std::max(0,r.w-2*m),std::max(0,r.h-top-bottom-2*m)};
 l.notice={r.x+m,r.y+r.h-bottom,std::max(0,r.w-6*m),bottom};
 if(work.w<160||work.h<45)return l;
 const int right=mode==FilterPanelMode::MaskAttributes?0:std::clamp(work.w/5,75,170);
 const int left=std::max(0,work.w-right-(right?m:0)),group=std::max(24,left/5);
 const int attr_width=std::max(1,left-2*group-3*m),columns=std::clamp(attr_width/94,1,4);
 const int cell_h=std::clamp(w.row_height,19,48);
 l.visible_rows=static_cast<unsigned>(std::max(1,work.h/cell_h));
 std::vector<std::pair<std::string,std::vector<std::size_t>>> presets,features;
 auto add=[](auto& groups,const std::string& label,std::size_t i){
   auto p=std::find_if(groups.begin(),groups.end(),[&](const auto&g){return g.first==label;});
   if(p==groups.end())groups.push_back({label,{i}});else p->second.push_back(i);
 };
 for(std::size_t i=0;i<c.attributes.size();++i){
   const auto&a=c.attributes[i];
   add(presets,a.preset_type.empty()?"Other":a.preset_type,i);
   add(features,(a.preset_type.empty()?std::string("Other"):a.preset_type)+"/"+(a.feature.empty()?"Other":a.feature),i);
 }
 auto groups=[&](auto& src,auto& dst,int x,bool short_name){
   for(unsigned j=0;j<l.visible_rows&&w.filter_scroll+j<src.size();++j){
      const auto& g=src[w.filter_scroll+j];std::string n=g.first;
      if(short_name){auto at=n.find('/');if(at!=std::string::npos)n=n.substr(at+1);}
      dst.push_back({{x,work.y+static_cast<int>(j)*cell_h,group-m,cell_h-m},n,g.second});
   }
 };
 groups(presets,l.preset_buttons,work.x,false);
 groups(features,l.feature_buttons,work.x+group,true);
 const auto start=static_cast<std::size_t>(w.filter_scroll)*static_cast<std::size_t>(columns);
 const int aw=std::max(1,attr_width/columns),ax=work.x+2*group+m;
 for(unsigned row=0;row<l.visible_rows;++row)for(int col=0;col<columns;++col){
   auto i=start+static_cast<std::size_t>(row)*static_cast<std::size_t>(columns)+static_cast<std::size_t>(col);
   if(i>=c.attributes.size())continue;
   l.attribute_buttons.push_back({{ax+col*aw,work.y+static_cast<int>(row)*cell_h,aw-m,cell_h-m},c.attributes[i].name,{i}});
 }
 if(right){
   int x=work.x+work.w-right;
   int h=std::max(14,std::min(40,(work.h-4*m)/5));
   for(int i=0;i<3;++i)l.layers[static_cast<std::size_t>(i)]={x,work.y+i*(h+m),right,h};
   if(mode==FilterPanelMode::Command){
      l.keep={x,work.y+3*(h+m),right,h};
      l.store={x,work.y+4*(h+m),right,h};
   }
 }
 if(mode!=FilterPanelMode::Command){
   int bw=std::max(40,r.w/5);
   l.save={r.x+r.w-bw-m,r.y+r.h-bottom,bw,bottom-m};
   l.cancel={l.save.x-bw-m,l.save.y,bw,bottom-m};
   if(mode==FilterPanelMode::PoolEditor)l.label={l.cancel.x-bw-m,l.cancel.y,bw,bottom-m};
   l.notice.w=std::max(0,(mode==FilterPanelMode::PoolEditor?l.label.x:l.cancel.x)-l.notice.x-m);
 }
 return l;
}
SelectionMaskLayout selection_mask_layout(Rect r,const SelectionPoolWindowState&w){
 SelectionMaskLayout l;l.frame=r;if(r.empty())return l;
 const int top=std::clamp(r.h/17,20,32),bottom=std::clamp(r.h/12,26,40),m=3,half=r.w/2;
 l.title={r.x,r.y,r.w-top,top};l.close={r.x+r.w-top,r.y,top,top};
 if(r.w<280||r.h<160)return l;
 l.fixture_header={r.x+m,r.y+top+m,half-2*m,top};
 l.attribute_header={r.x+half+m,r.y+top+m,r.w-half-2*m,top};
 const int y=r.y+2*top+2*m,row_h=std::max(12,(r.h-2*top-2*bottom-5*m)/4);
 for(unsigned side=0;side<2;++side){
   auto& rows=side?l.attribute:l.fixture;
   int x=r.x+static_cast<int>(side)*half+m,ww=(side?r.w-half:half)-2*m;
   for(unsigned j=0;j<4;++j){
     int yy=y+static_cast<int>(j)*row_h;
     int a=ww*23/100,b=ww*13/100,c=ww*45/100;
     rows[j]={{x,yy,a-m,row_h-m},{x+a,yy,b-m,row_h-m},{x+a+b,yy,c-m,row_h-m},{x+a+b+c,yy,ww-a-b-c,row_h-m}};
   }
 }
 const int yy=r.y+r.h-2*bottom,bw=std::max(30,r.w/7);
 l.clear_fixtures={r.x+m,yy,bw-m,bottom-m};
 l.copy_to_attributes={r.x+bw,yy,bw-m,bottom-m};
 l.copy_to_fixtures={r.x+2*bw,yy,bw-m,bottom-m};
 l.clear_attributes={r.x+3*bw,yy,bw-m,bottom-m};
 l.label={r.x+4*bw,yy,bw-m,bottom-m};
 l.cancel={r.x+5*bw,yy,bw-m,bottom-m};
 l.save={r.x+6*bw,yy,std::max(0,r.w-6*bw-m),bottom-m};
 l.notice={r.x+m,r.y+r.h-bottom,r.w-2*m,bottom-m};
 if(w.rule_chooser){
   const bool fixture=w.rule_chooser->fixture_side;
   l.chooser={r.x+r.w/5,r.y+top+r.h/12,3*r.w/5,r.h*3/4};
   int ph=std::max(1,l.chooser.h/10),pw=l.chooser.w/2;
   unsigned n=0;
   for(unsigned i=0;i<=static_cast<unsigned>(MaskPredicate::SavedAttributes);++i){
     auto p=static_cast<MaskPredicate>(i);MaskRule rule;rule.predicate=p;if(!rule.valid(fixture))continue;
     int column=static_cast<int>(n%2),row=static_cast<int>(n/2);++n;
     l.choices.push_back({p,{l.chooser.x+column*pw+2,l.chooser.y+row*ph+2,pw-4,ph-4}});
   }
 }
 return l;
}
namespace {
void draw_filter(Surface&s,const Theme&t,Rect r,FilterPanelMode mode,const SelectionPools&p,
 const SelectionPoolState& st,const SelectionPoolWindowState&w,const SelectionPoolWindowContext& c){
 auto l=selection_filter_layout(r,mode,w,c);fill(s,r,t.well);frame(s,r,t.frame);fill(s,{r.x,r.y,r.w,l.title.h},t.background);
 text(s,l.title,mode==FilterPanelMode::Command?"Command Filter":mode==FilterPanelMode::PoolEditor?"Edit Filter":"Define Mask",t.text,13);
 button(s,t,l.zoom_out,"-");button(s,t,l.zoom_in,"+");button(s,t,l.none,"None");button(s,t,l.all,"All");
 if(!l.close.empty())button(s,t,l.close,"X");
 auto def=panel_definition(p,st,w,mode);
 if(!def||!def->layers){
   text(s,{r.x+4,r.y+l.title.h+4,r.w-8,std::max(0,std::min(34,r.h-l.title.h-4))},"Filter definition unavailable",t.warn);
 }else{
   auto draw=[&](const auto& buttons){
      for(const auto& b:buttons){
       auto on=group_checked(def->attributes,b,c);
       button(s,t,b.rect,b.label,on.value_or(false),on.has_value());
      }
   };
   draw(l.preset_buttons);draw(l.feature_buttons);draw(l.attribute_buttons);
   if(c.attributes.empty())text(s,{r.x+6,r.y+l.title.h+10,r.w-12,std::max(0,std::min(25,r.h-l.title.h-10))},"Attribute catalog unavailable",t.warn);
   static constexpr const char* labels[]={"Values","Value Times","Effects"};
   for(unsigned j=0;j<3;++j)if(!l.layers[j].empty())button(s,t,l.layers[j],labels[j],(*def->layers&(1u<<j))!=0);
   if(mode==FilterPanelMode::Command){
     button(s,t,l.keep,"Keep until Clear",st.keep_temporary_until_clear);
     button(s,t,l.store,"Store Filter and Select");
   }
 }
 if(!l.label.empty())button(s,t,l.label,"Label");
 if(!l.save.empty())button(s,t,l.save,"Save");
 if(!l.cancel.empty())button(s,t,l.cancel,"Cancel");
 std::string status=w.notice;
 if(status.empty()&&mode==FilterPanelMode::Command)status=st.temporary_filter?"Temporary filter":
     "Filter "+std::to_string(st.called_filter.value_or(st.selected_filter));
 text(s,l.notice,status,w.notice.empty()?t.text_dim:t.warn);
}
void draw_mask(Surface&s,const Theme&t,Rect r,const SelectionPoolWindowState&w,const SelectionPoolWindowContext& c){
 auto l=selection_mask_layout(r,w);fill(s,r,t.well);frame(s,r,t.accent_dark);
 fill(s,{r.x,r.y,r.w,l.title.h},t.background);text(s,l.title,"Edit Mask",t.text,14);button(s,t,l.close,"X");
 text(s,l.fixture_header,"Fixture Mask",t.accent);text(s,l.attribute_header,"Attribute Mask",t.accent);
 for(unsigned side=0;side<2;++side){
   const bool fixture=side==0;auto& rows=fixture?l.fixture:l.attribute;
   for(unsigned j=0;j<4;++j){
     auto* rule=mask_rule(w,{fixture,j});if(!rule)continue;
     auto& a=rows[j];button(s,t,a.mode,rule->mode==MaskRuleMode::Show?"Show if":"Hide if",rule->mode==MaskRuleMode::Hide);
     button(s,t,a.invert,"Invert",rule->invert);
     button(s,t,a.predicate,predicate_name(rule->predicate),rule->predicate!=MaskPredicate::None,predicate_available(rule->predicate,c));
     if(rule->predicate==MaskPredicate::SavedSelection)button(s,t,a.auxiliary,"Take Selection",!rule->fixture_ids.empty(),c.selected_fixtures.has_value());
     else if(rule->predicate==MaskPredicate::SavedAttributes)button(s,t,a.auxiliary,"Define Mask",true);
   }
 }
 button(s,t,l.clear_fixtures,"Clear");button(s,t,l.copy_to_attributes,"Copy >");
 button(s,t,l.copy_to_fixtures,"< Copy");button(s,t,l.clear_attributes,"Clear");
 button(s,t,l.label,"Label");button(s,t,l.cancel,"Cancel");button(s,t,l.save,"Save");
 text(s,l.notice,w.notice,t.warn);
 if(w.rule_chooser){fill(s,l.chooser,t.background);frame(s,l.chooser,t.accent_dark);
   for(const auto& [p,rect]:l.choices)button(s,t,rect,predicate_name(p),false,predicate_available(p,c));}
}
void leave_mask_attributes(SelectionPoolWindowState&w,bool commit){
 if(commit&&w.mask_attribute_target&&w.mask_attribute_membership)
    if(auto* rule=mask_rule(w,*w.mask_attribute_target))rule->attributes=*w.mask_attribute_membership;
 w.editor=SelectionEditor::Mask;w.mask_attribute_target.reset();w.mask_attribute_membership.reset();
}
SelectionWindowAction filter_click(SelectionPools&p,SelectionPoolState&state,SelectionPoolWindowState&w,
 Rect r,FilterPanelMode mode,int x,int y,int mouse,const SelectionPoolWindowContext&c){
 if(mouse==4||mouse==5){if(mouse==4&&w.filter_scroll) --w.filter_scroll;else if(mouse==5&&w.filter_scroll<1024)++w.filter_scroll;return yes();}
 auto l=selection_filter_layout(r,mode,w,c);
 if(l.zoom_out.contains(x,y)){w.row_height=std::max(19,w.row_height-3);return yes();}
 if(l.zoom_in.contains(x,y)){w.row_height=std::min(48,w.row_height+3);return yes();}
 if(l.close.contains(x,y)||l.cancel.contains(x,y)){
   if(mode==FilterPanelMode::MaskAttributes)leave_mask_attributes(w,false);
   else if(mode==FilterPanelMode::PoolEditor)selection_pool_cancel_transient(w);
   return yes();
 }
 if(l.label.contains(x,y)&&w.filter_draft){begin_label(w,SelectionLabelEdit::Filter,w.filter_draft->label);return yes();}
 if(l.save.contains(x,y)){
   if(mode==FilterPanelMode::MaskAttributes){leave_mask_attributes(w,true);return yes();}
   if(w.filter_draft){auto a=result(w,finish_filter_edit(p,*w.filter_draft));if(a.ok)selection_pool_cancel_transient(w);return a;}
 }
 auto d=panel_definition(p,state,w,mode);if(!d||!d->layers)return fail("Filter definition unavailable");
 if(l.all.contains(x,y)||l.none.contains(x,y)){
   d->attributes=AttributeMembership{l.all.contains(x,y),{}};
   return update_definition(state,w,mode,std::move(*d));
 }
 for(unsigned i=0;i<3;++i)if(l.layers[i].contains(x,y)){
   *d->layers^=1u<<i;return update_definition(state,w,mode,std::move(*d));
 }
 if(l.keep.contains(x,y))return result(w,set_temporary_filter(state,*d,!state.keep_temporary_until_clear));
 if(l.store.contains(x,y)){begin_label(w,SelectionLabelEdit::StoreTemporary,"");return yes();}
 for(const auto* arr:{&l.preset_buttons,&l.feature_buttons,&l.attribute_buttons})
   for(const auto& b:*arr)if(b.rect.contains(x,y)){
     auto m=toggled_members(d->attributes,b,c);if(!m)return fail("attribute identity/catalog incomplete; filter unchanged");
     d->attributes=std::move(*m);return update_definition(state,w,mode,std::move(*d));
   }
 return yes();
}
SelectionWindowAction mask_click(SelectionPools&p,SelectionPoolWindowState&w,Rect r,int x,int y,
 const SelectionPoolWindowContext&c){
 auto l=selection_mask_layout(r,w);if(!w.mask_draft)return fail("Mask editor unavailable");
 if(w.rule_chooser){
    for(const auto& [pr,rect]:l.choices)if(rect.contains(x,y)){
       if(!predicate_available(pr,c))return fail("Mask criterion backend unavailable");
       auto* rule=mask_rule(w,*w.rule_chooser);if(!rule)return fail("Mask rule unavailable");
       auto oldmode=rule->mode;bool oldinvert=rule->invert;*rule={};rule->predicate=pr;rule->mode=oldmode;rule->invert=oldinvert;
       w.rule_chooser.reset();return yes();
    }
    w.rule_chooser.reset();return yes();
 }
 if(l.close.contains(x,y)||l.cancel.contains(x,y)){selection_pool_cancel_transient(w);return yes();}
 if(l.label.contains(x,y)){begin_label(w,SelectionLabelEdit::Mask,w.mask_draft->label);return yes();}
 if(l.save.contains(x,y)){auto a=result(w,finish_mask_edit(p,*w.mask_draft));if(a.ok)selection_pool_cancel_transient(w);return a;}
 auto& d=w.mask_draft->definition;
 if(l.clear_fixtures.contains(x,y)){d.fixtures={};return yes();}
 if(l.clear_attributes.contains(x,y)){d.attributes={};return yes();}
 if(l.copy_to_attributes.contains(x,y)){
   d.attributes={};for(unsigned i=0;i<4;++i)if(d.fixtures[i].valid(false))d.attributes[i]=d.fixtures[i];return yes();
 }
 if(l.copy_to_fixtures.contains(x,y)){
   d.fixtures={};for(unsigned i=0;i<4;++i)if(d.attributes[i].valid(true))d.fixtures[i]=d.attributes[i];return yes();
 }
 for(unsigned side=0;side<2;++side){const bool f=side==0;auto& rows=f?l.fixture:l.attribute;
   for(unsigned j=0;j<4;++j){
      auto& a=rows[j];auto* rule=mask_rule(w,{f,j});if(!rule)continue;
      if(a.mode.contains(x,y)){rule->mode=rule->mode==MaskRuleMode::Show?MaskRuleMode::Hide:MaskRuleMode::Show;return yes();}
      if(a.invert.contains(x,y)){rule->invert=!rule->invert;return yes();}
      if(a.predicate.contains(x,y)){w.rule_chooser=SelectionRuleTarget{f,j};return yes();}
      if(a.auxiliary.contains(x,y)){
         if(rule->predicate==MaskPredicate::SavedSelection){
           if(!c.selected_fixtures)return fail("no resolved fixture selection for Take Selection");
           if(std::any_of(c.selected_fixtures->begin(),c.selected_fixtures->end(),[](int id){return id<=0;}))
             return fail("invalid fixture selection");
           rule->fixture_ids=std::set<int>(c.selected_fixtures->begin(),c.selected_fixtures->end());return yes();
         }
         if(rule->predicate==MaskPredicate::SavedAttributes){
            w.mask_attribute_target=SelectionRuleTarget{f,j};w.mask_attribute_membership=rule->attributes;
            w.editor=SelectionEditor::MaskAttributes;w.filter_scroll=0;return yes();
         }
      }
   }
 }
 return yes();
}
} // namespace

void render_selection_pool_window(Surface&s,const Theme&t,Rect body,SelectionWindowKind k,
 const SelectionPools&p,const SelectionPoolState& st,const SelectionPoolWindowState&w,
 const SelectionPoolWindowContext& c,PoolGridShape shape){
 if(k==SelectionWindowKind::CommandFilter){draw_filter(s,t,body,FilterPanelMode::Command,p,st,w,c);return;}
 const auto kind=object_kind(k);auto cards=selection_pool_cards(p,st,kind);auto l=selection_pool_layout(body,shape,w);
 fill(s,body,t.well);fill(s,l.header,t.panel);frame(s,l.header,t.frame);
 text(s,l.header,title(k),t.accent,11);
 // Common header tile and physical slot geometry; selected/called overlays
 // follow actual original Filter/Mask conventions (not preset-Go aliases).
 for(const auto& cell:l.cells){
   auto it=std::lower_bound(cards.begin(),cards.end(),cell.slot,[](const auto& a,unsigned value){return a.slot<value;});
   bool present=it!=cards.end()&&it->slot==cell.slot;
   Rect q=cell.rect;fill(s,q,present?t.well:t.panel_dark);frame(s,q,t.frame);
   int top=std::min(q.h,std::max(9,q.h/3)),bottom=std::max(1,q.h-top);
   text(s,{q.x+1,q.y,q.w-2,top},std::to_string(cell.slot),t.text_dim,9);
   if(!present||q.h<15)continue;
   bool available=it->available;
   if(kind==SelectionObjectKind::World){
      const auto object=p.worlds.find(cell.slot);
      if(object!=p.worlds.end()&&object->second.definition){const auto& d=*object->second.definition;
        available=available&&(d.all_fixtures||c.world_routes_enforced)&&(d.attributes.all||c.world_attribute_routes_enforced);}
   }else if(kind==SelectionObjectKind::Matricks){
      const auto profile=p.profiles.find(st.profile);
      if(profile!=p.profiles.end()){const auto object=profile->second.matricks.find(cell.slot);
        if(object!=profile->second.matricks.end())available=available&&(object->second.reset||c.matricks_routes_enforced);}
   }
   const bool applied=kind==SelectionObjectKind::Filter&&!st.temporary_filter&&
       st.called_filter.value_or(st.selected_filter)==cell.slot;
   fill(s,{q.x+1,q.y+top,q.w-2,bottom-1},it->selected&&available?kSelected:t.panel);
   if(applied)fill(s,{q.x+1,q.y+top-3,q.w-2,3},kCalled);
   text(s,{q.x+1,q.y+top,q.w-2,bottom-1},it->label.empty()?"(unnamed)":it->label,
       available?t.text:t.text_dim,10);
   if(it->locked)lock(s,q);
   if(!available&&q.w>24)text(s,{q.x+q.w-14,q.y,13,top},"?",t.warn,9);
   if(kind==SelectionObjectKind::Filter){
      auto f=p.filters.find(cell.slot);
      if(f!=p.filters.end()&&f->second.definition&&f->second.definition->layers&&*f->second.definition->layers!=7u){
         static constexpr std::array<std::uint32_t,3> colors{0xffff00,0x55cc55,0xff55bb};
         unsigned bits=*f->second.definition->layers;
         for(unsigned j=0;j<3;++j)if(bits&(1u<<j)&&q.w>static_cast<int>(j)*8+9)
            fill(s,{q.x+3+static_cast<int>(j)*8,q.y+top-2,6,3},colors[j]);
      }
      // Exact attributes, using the supplied catalog. A single DIM-only
      // native Filter marks just its corresponding segment; absent catalog
      // identities are not fabricated.
      if(f!=p.filters.end()&&f->second.definition&&!c.attributes.empty()&&q.h>=30){
         const auto n=std::min<std::size_t>(c.attributes.size(),16);
         const int pitch=std::max(1,(q.w-4)/static_cast<int>(n));
         for(std::size_t i=0;i<n;++i){
            auto& a=c.attributes[i];auto matches=f->second.definition->attributes.matches(a.native_index,a.name);
            if(q.x+2+static_cast<int>(i)*pitch>=q.x+q.w-2)break;
            fill(s,{q.x+2+static_cast<int>(i)*pitch,q.y+q.h-4,std::max(1,pitch-1),2},matches.value_or(false)?t.accent:t.frame);
         }
      }
   }
 }
}
void render_selection_pool_editor(Surface&s,const Theme&t,Rect host,const SelectionPools&p,const SelectionPoolState& st,
 const SelectionPoolWindowState&w,const SelectionPoolWindowContext& c){
 auto r=selection_pool_editor_rect(host);
 if(w.editor==SelectionEditor::Mask)draw_mask(s,t,r,w,c);
 else if(w.editor==SelectionEditor::MaskAttributes)draw_filter(s,t,r,FilterPanelMode::MaskAttributes,p,st,w,c);
 else if(w.editor==SelectionEditor::Filter)draw_filter(s,t,r,FilterPanelMode::PoolEditor,p,st,w,c);
 if(w.label_edit!=SelectionLabelEdit::None)label_overlay(s,t,host,w);
}
SelectionWindowAction selection_pool_window_click(SelectionPools&p,SelectionPoolState&st,SelectionPoolWindowState&w,
 SelectionWindowKind k,Rect body,Rect host,int x,int y,int mouse,PendingVerb pending,const SelectionPoolWindowContext&c,PoolGridShape shape){
 if(w.label_edit!=SelectionLabelEdit::None)return yes();
 if(w.editor!=SelectionEditor::Closed){
   Rect r=selection_pool_editor_rect(host);
   if(!r.contains(x,y))return yes(); // modal, cannot click through
   SelectionWindowAction a;
   if(w.editor==SelectionEditor::Mask)a=mask_click(p,w,r,x,y,c);
   else a=filter_click(p,st,w,r,w.editor==SelectionEditor::Filter?FilterPanelMode::PoolEditor:FilterPanelMode::MaskAttributes,x,y,mouse,c);
   if(!a.ok)w.notice=a.message;
   return a;
 }
 if(!body.contains(x,y))return {};
 if(k==SelectionWindowKind::CommandFilter){
    auto a=filter_click(p,st,w,body,FilterPanelMode::Command,x,y,mouse,c);if(!a.ok)w.notice=a.message;return a;
 }
 auto l=selection_pool_layout(body,shape,w);
 if(mouse==4||mouse==5){
    unsigned step=static_cast<unsigned>(std::max(1,l.grid.columns));
    if(mouse==4)w.first_slot=w.first_slot>step?w.first_slot-step:1u;
    else w.first_slot=std::min(10000u,w.first_slot+step);
    return yes();
 }
 const auto it=std::find_if(l.cells.begin(),l.cells.end(),[&](const auto& a){return a.rect.contains(x,y);});
 if(it==l.cells.end())return yes();
 unsigned slot=it->slot;auto kind=object_kind(k);
 if(mouse==3||pending==PendingVerb::Edit){
    if(kind==SelectionObjectKind::Filter){
      auto d=begin_filter_edit(p,slot);if(!d)return fail("Filter is locked or native data unavailable");
      w.filter_draft=std::move(d);w.editor=SelectionEditor::Filter;w.filter_scroll=0;return yes();
    }
    if(kind==SelectionObjectKind::Mask){
      auto d=begin_mask_edit(p,st.profile,slot);if(!d)return fail("Mask is locked or native rules unavailable");
      w.mask_draft=std::move(d);w.editor=SelectionEditor::Mask;return yes();
    }
    return {true,true,true,kind,slot,PendingVerb::Edit,{}};
 }
 if(pending!=PendingVerb::None&&pending!=PendingVerb::Select)
    return {true,true,true,kind,slot,pending,{}};
 if(kind==SelectionObjectKind::Filter)
    return result(w,pending==PendingVerb::Select?select_filter(p,st,slot):call_filter(p,st,slot));
 if(kind==SelectionObjectKind::Mask)return result(w,select_mask(p,st,slot));
 // World and MAtricks change the real programmer/ordered cursor, not merely
 // the selected tile. Route both through the Console transaction.
 return {true,true,true,kind,slot,pending,{}};
}
SelectionWindowAction selection_pool_window_edit_key(SelectionPools&p,SelectionPoolState&s,SelectionPoolWindowState&w,
 SelectionEditKey key,std::string_view value){
 if(w.label_edit==SelectionLabelEdit::None){
   if(key==SelectionEditKey::Escape&&w.rule_chooser){w.rule_chooser.reset();return yes();}
   if(key==SelectionEditKey::Escape&&w.editor==SelectionEditor::MaskAttributes){leave_mask_attributes(w,false);return yes();}
   if(key==SelectionEditKey::Escape&&w.editor!=SelectionEditor::Closed){selection_pool_cancel_transient(w);return yes();}
   return {};
 }
 auto prev=[&](){if(w.caret){--w.caret;while(w.caret&&(static_cast<unsigned char>(w.label_buffer[w.caret])&0xc0)==0x80)--w.caret;}};
 auto next=[&](){if(w.caret<w.label_buffer.size()){++w.caret;while(w.caret<w.label_buffer.size()&&(static_cast<unsigned char>(w.label_buffer[w.caret])&0xc0)==0x80)++w.caret;}};
 w.caret=std::min(w.caret,w.label_buffer.size());
 switch(key){
 case SelectionEditKey::Text:
    if(w.label_buffer.size()+value.size()>1024||std::any_of(value.begin(),value.end(),[](unsigned char c){return c<32||c==127;}))
       return fail("invalid name text");
    w.label_buffer.insert(w.caret,value);w.caret+=value.size();break;
 case SelectionEditKey::Backspace:{auto old=w.caret;prev();w.label_buffer.erase(w.caret,old-w.caret);break;}
 case SelectionEditKey::Delete:{auto old=w.caret;next();w.label_buffer.erase(old,w.caret-old);w.caret=old;break;}
 case SelectionEditKey::Left:prev();break;case SelectionEditKey::Right:next();break;
 case SelectionEditKey::Home:w.caret=0;break;case SelectionEditKey::End:w.caret=w.label_buffer.size();break;
 case SelectionEditKey::Escape:w.label_edit=SelectionLabelEdit::None;break;
 case SelectionEditKey::Accept:
    if(w.label_edit==SelectionLabelEdit::Filter&&w.filter_draft)w.filter_draft->label=w.label_buffer;
    else if(w.label_edit==SelectionLabelEdit::Mask&&w.mask_draft)w.mask_draft->label=w.label_buffer;
    else if(w.label_edit==SelectionLabelEdit::StoreTemporary){
       if(w.label_buffer.empty())return fail("name required for Store Filter and Select");
       auto a=result(w,store_temporary_filter_and_select(p,s,w.label_buffer));if(!a.ok)return a;
    }
    w.label_edit=SelectionLabelEdit::None;break;
 }
 return yes();
}
void selection_pool_cancel_transient(SelectionPoolWindowState&w){
 w.editor=SelectionEditor::Closed;w.filter_draft.reset();w.mask_draft.reset();w.rule_chooser.reset();
 w.mask_attribute_target.reset();w.mask_attribute_membership.reset();w.label_edit=SelectionLabelEdit::None;
 w.label_buffer.clear();w.caret=0;w.notice.clear();
}
} // namespace gma2port

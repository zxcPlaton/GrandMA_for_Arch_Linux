#include "gma2port/selection_pool_windows.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
namespace {
const SelectionPoolWindowContext context(){
 SelectionPoolWindowContext c;
 c.attributes={{"Dimmer","Dimmer","DIM",0},{"Color","RGB","COLORRGB1",1},{"Color","RGB","COLORRGB2",2}};
 c.complete_attribute_catalog=true;c.selected_fixtures=std::vector<int>{5,7};
 c.mask_capabilities=std::set<MaskPredicate>{MaskPredicate::None,MaskPredicate::Selected,
  MaskPredicate::Active,MaskPredicate::InProgrammer,MaskPredicate::SavedSelection,MaskPredicate::SavedAttributes};
 return c;
}
struct Harness {
 SelectionPools p=SelectionPools::factory();
 SelectionPoolState s;
 SelectionPoolWindowState w;
 SelectionPoolWindowContext c=context();
 Rect body{50,40,550,300},host{10,10,1120,700};
 PoolGridShape shape{5,3};
 Theme t;
 SelectionWindowAction click(SelectionWindowKind kind,Rect q,int button=1,PendingVerb verb=PendingVerb::None){
   assert(!q.empty());return selection_pool_window_click(p,s,w,kind,body,host,q.x+q.w/2,q.y+q.h/2,button,verb,c,shape);
 }
 Rect slot(unsigned id){
   auto l=selection_pool_layout(body,shape,w);
   for(const auto&cell:l.cells)if(cell.slot==id)return cell.rect;
   std::abort();
 }
 Rect popup(){return selection_pool_editor_rect(host);}
 void key(SelectionEditKey k,std::string_view value={}){
   auto a=selection_pool_window_edit_key(p,s,w,k,value);assert(a.consumed&&a.ok);
 }
};
void filter_tiles_and_commands(){
 Harness h;
 assert(put_filter(h.p,3,"Color",{{false,{1,2}},7u}).ok);
 assert(h.click(SelectionWindowKind::FilterPool,h.slot(3)).ok);
 assert(h.s.selected_filter==1&&h.s.called_filter==3);
 Surface image(1180,760);
 render_selection_pool_window(image,h.t,h.body,SelectionWindowKind::FilterPool,h.p,h.s,h.w,h.c,h.shape);
 auto a=h.slot(1),b=h.slot(3);
 // Selected original name-field green and called original applied band green,
 // drawn at exact real grid cells, not by compact item position.
 assert(image.at(a.x+a.w-4,a.y+std::max(9,a.h/3)+2)==0x218323u);
 assert(image.at(b.x+b.w-4,b.y+std::max(9,b.h/3)-1)==0x4ea154u);
 assert(h.click(SelectionWindowKind::FilterPool,h.slot(3),1,PendingVerb::Select).ok);
 assert(h.s.selected_filter==3&&!h.s.called_filter);
 auto route=h.click(SelectionWindowKind::FilterPool,h.slot(3),1,PendingVerb::Copy);
 assert(route.central_action&&route.kind==SelectionObjectKind::Filter&&route.slot==3&&route.pending==PendingVerb::Copy);
 assert(!h.click(SelectionWindowKind::FilterPool,h.slot(1),3).ok);
 assert(h.click(SelectionWindowKind::FilterPool,h.slot(5),3).ok&&h.w.editor==SelectionEditor::Filter);
 // Modal click outside does not create, select, or call another underlying pool.
 assert(h.click(SelectionWindowKind::FilterPool,{0,0,5,5}).consumed&&!h.p.filters.count(5)&&h.s.selected_filter==3);
 auto l=selection_filter_layout(h.popup(),FilterPanelMode::PoolEditor,h.w,h.c);
 assert(h.click(SelectionWindowKind::FilterPool,l.none).ok);
 auto dim=l.attribute_buttons.at(0);assert(dim.label=="DIM");
 assert(h.click(SelectionWindowKind::FilterPool,dim.rect).ok);
 assert(h.click(SelectionWindowKind::FilterPool,l.layers[2]).ok);
 assert(h.click(SelectionWindowKind::FilterPool,l.label).ok);
 h.key(SelectionEditKey::Text,"Dim draft");h.key(SelectionEditKey::Accept);
 Surface editor(1180,760);
 render_selection_pool_editor(editor,h.t,h.host,h.p,h.s,h.w,h.c);
 assert(editor.at(l.frame.x,l.frame.y)!=0);
 assert(h.click(SelectionWindowKind::FilterPool,l.save).ok&&h.w.editor==SelectionEditor::Closed);
 auto f=h.p.filters.at(5);assert(f.label=="Dim draft"&&f.definition->attributes.indices==std::set<std::uint32_t>{0}
       &&f.definition->layers==3u);
}
void command_filter(){
 Harness h;h.body={20,20,1050,600};
 auto l=selection_filter_layout(h.body,FilterPanelMode::Command,h.w,h.c);
 assert(h.click(SelectionWindowKind::CommandFilter,l.attribute_buttons[0].rect).ok);
 assert(h.s.temporary_filter&&h.s.temporary_filter->attributes.indices==std::set<std::uint32_t>({1,2}));
 assert(h.click(SelectionWindowKind::CommandFilter,l.layers[1]).ok);
 assert(h.s.temporary_filter->layers==5u);
 auto d=prepare_filter_use(h.p,h.s,{{1,0,ParameterLayer::Value},{1,1,ParameterLayer::Value},{1,1,ParameterLayer::ValueTimes}},FilterUse::ProgrammerAction);
 assert(d.ok&&d.temporary&&d.one_use&&d.permitted==std::vector<std::size_t>{1});
 assert(h.click(SelectionWindowKind::CommandFilter,l.keep).ok&&h.s.keep_temporary_until_clear);
 d=prepare_filter_use(h.p,h.s,{{1,1,ParameterLayer::Value}},FilterUse::ProgrammerAction);
 finish_filter_use(h.s,d,true);assert(h.s.temporary_filter);
 assert(h.click(SelectionWindowKind::CommandFilter,l.store).ok&&h.w.label_edit==SelectionLabelEdit::StoreTemporary);
 h.key(SelectionEditKey::Text,"No Dim");h.key(SelectionEditKey::Accept);
 assert(h.s.selected_filter==2&&!h.s.temporary_filter&&h.p.filters.at(2).label=="No Dim");
 assert(h.p.filters.at(2).definition->attributes.indices==std::set<std::uint32_t>({1,2}));
 Surface image(1180,760);
 render_selection_pool_window(image,h.t,h.body,SelectionWindowKind::CommandFilter,h.p,h.s,h.w,h.c);
 assert(image.at(l.frame.x,l.frame.y)!=0);
}
void mask_edit_and_paint(){
 Harness h;
 assert(h.click(SelectionWindowKind::MaskPool,h.slot(8),3).ok&&h.w.editor==SelectionEditor::Mask);
 auto layout=selection_mask_layout(h.popup(),h.w);
 assert(h.click(SelectionWindowKind::MaskPool,layout.fixture[0].predicate).ok);
 layout=selection_mask_layout(h.popup(),h.w);
 for(const auto&[predicate,r]:layout.choices)if(predicate==MaskPredicate::SavedSelection){assert(h.click(SelectionWindowKind::MaskPool,r).ok);break;}
 layout=selection_mask_layout(h.popup(),h.w);
 assert(h.click(SelectionWindowKind::MaskPool,layout.fixture[0].auxiliary).ok);
 assert(h.w.mask_draft->definition.fixtures[0].fixture_ids==std::set<int>({5,7}));
 assert(h.click(SelectionWindowKind::MaskPool,layout.attribute[0].predicate).ok);
 layout=selection_mask_layout(h.popup(),h.w);
 for(const auto&[predicate,r]:layout.choices)if(predicate==MaskPredicate::SavedAttributes){assert(h.click(SelectionWindowKind::MaskPool,r).ok);break;}
 layout=selection_mask_layout(h.popup(),h.w);
 assert(h.click(SelectionWindowKind::MaskPool,layout.attribute[0].auxiliary).ok);
 auto fl=selection_filter_layout(h.popup(),FilterPanelMode::MaskAttributes,h.w,h.c);
 assert(h.click(SelectionWindowKind::MaskPool,fl.attribute_buttons[2].rect).ok);
 assert(h.click(SelectionWindowKind::MaskPool,fl.cancel).ok&&h.w.editor==SelectionEditor::Mask);
 assert(h.w.mask_draft->definition.attributes[0].attributes.indices.empty()); // Cancel discards inner draft
 layout=selection_mask_layout(h.popup(),h.w);
 assert(h.click(SelectionWindowKind::MaskPool,layout.attribute[0].auxiliary).ok);
 fl=selection_filter_layout(h.popup(),FilterPanelMode::MaskAttributes,h.w,h.c);
 assert(h.click(SelectionWindowKind::MaskPool,fl.attribute_buttons[1].rect).ok);
 assert(h.click(SelectionWindowKind::MaskPool,fl.save).ok&&h.w.editor==SelectionEditor::Mask);
 layout=selection_mask_layout(h.popup(),h.w);
 assert(h.click(SelectionWindowKind::MaskPool,layout.label).ok);
 h.key(SelectionEditKey::Text,"Mask 5+7 RGB1");h.key(SelectionEditKey::Accept);
 Surface image(1180,760);
 render_selection_pool_editor(image,h.t,h.host,h.p,h.s,h.w,h.c);
 assert(image.at(layout.frame.x,layout.frame.y)!=0);
 assert(h.click(SelectionWindowKind::MaskPool,layout.save).ok);
 assert(h.click(SelectionWindowKind::MaskPool,h.slot(8)).ok&&h.s.selected_mask==8);
 MaskFacts f1,f2,f3;f1.fixture=5;f2.fixture=6;f3.fixture=7;f1.attribute=0;f2.attribute=1;f3.attribute=2;
 auto rows=apply_selected_mask(h.p,h.s,true,{f1,f2,f3});
 auto cols=apply_selected_mask(h.p,h.s,false,{f1,f2,f3});
 assert(rows.ok&&rows.visible==std::vector<std::size_t>({0,2}));
 assert(cols.ok&&cols.visible==std::vector<std::size_t>({1}));
}
void world_matricks_central_dispatch(){
 Harness h;
 assert(put_world(h.p,7,"Only 5",{false,{5},AttributeMembership{true}}).ok);
 assert(put_matricks(h.p,1,8,"Two",{2}).ok);
 const auto world=h.click(SelectionWindowKind::WorldPool,h.slot(7));
 assert(world.consumed&&world.ok&&world.central_action&&world.kind==SelectionObjectKind::World&&world.slot==7&&h.s.selected_world==1);
 const auto mt=h.click(SelectionWindowKind::MatricksPool,h.slot(8));
 assert(mt.consumed&&mt.ok&&mt.central_action&&mt.kind==SelectionObjectKind::Matricks&&mt.slot==8&&h.s.selected_matricks==1);
 const auto store=h.click(SelectionWindowKind::MatricksPool,h.slot(9),1,PendingVerb::Store);
 assert(store.central_action&&store.kind==SelectionObjectKind::Matricks&&store.pending==PendingVerb::Store&&store.slot==9);
 // An occupied decoded definition is not proof the live access routes are
 // implemented. Selected but unexecutable must not paint an active green tile.
 assert(put_world(h.p,9,"Only dim",{true,{},AttributeMembership{false,{}, {"DIM"}}}).ok);
 Surface image(1180,760);
 auto green=[&](SelectionWindowKind kind,unsigned slot){render_selection_pool_window(image,h.t,h.body,kind,h.p,h.s,h.w,h.c,h.shape);auto r=h.slot(slot);return image.at(r.x+r.w-4,r.y+std::max(9,r.h/3)+2)==0x218323u;};
 h.s.selected_world=7;assert(!green(SelectionWindowKind::WorldPool,7));h.c.world_routes_enforced=true;assert(green(SelectionWindowKind::WorldPool,7));
 h.s.selected_world=9;assert(!green(SelectionWindowKind::WorldPool,9));h.c.world_attribute_routes_enforced=true;assert(green(SelectionWindowKind::WorldPool,9));
 h.s.selected_matricks=8;assert(!green(SelectionWindowKind::MatricksPool,8));h.c.matricks_routes_enforced=true;assert(green(SelectionWindowKind::MatricksPool,8));
}

}
int main(){filter_tiles_and_commands();command_filter();mask_edit_and_paint();world_matricks_central_dispatch();std::cout<<"Selection window paint/hit: real Filter call/select/edit, Command Filter, Mask draft and exact visibility passed\n";}

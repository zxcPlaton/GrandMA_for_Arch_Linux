#include "gma2port/console.hpp"
#include "gma2port/stage_3d.hpp"
#include "gma2port/layout_window.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/sequence_window.hpp"
#include <memory>
#include <cassert>
#include <iostream>
using namespace gma2port;
namespace {
Console::Result run(Console& c,Programmer& p,const std::string& line){
 const auto cmd=parse_command(line,{"dim","red","pan"});
 const auto first=c.apply_programmer(cmd,p);const auto second=c.apply(cmd,p);
 return second.message.empty()?Console::Result{first.ok,first.message}:second;
}
void yes(Console& c,Programmer& p,const std::string& line){auto r=run(c,p,line);if(!r.ok)std::cerr<<line<<": "<<r.message<<'\n';assert(r.ok);}
void no(Console& c,Programmer& p,const std::string& line){auto r=run(c,p,line);if(r.ok)std::cerr<<"unexpected success "<<line<<'\n';assert(!r.ok);}
void expect(const Programmer& p,std::initializer_list<int> values){assert(p.selection()==std::vector<int>(values));}
}
int main(){
 Console c;Programmer p;
 // A real patched show, with intentionally non-numeric selection order.
 yes(c,p,"Patch Fixture 1 At Universe 1 Address 1 Type RGBW");
 yes(c,p,"Patch Fixture 2 At Universe 1 Address 11 Type RGBW");
 yes(c,p,"Patch Fixture 3 At Universe 1 Address 21 Type RGBW");
 yes(c,p,"Patch Fixture 4 At Universe 1 Address 31 Type RGBW");
 yes(c,p,"Fixture 4 + 1 + 3 + 2");expect(p,{4,1,3,2});
 no(c,p,"MAtricksInterleave 2");
 assert(put_world(c.selection_pools(),9,"Attributes only",{true,{},AttributeMembership{false,{}, {"DIM"}}}).ok);
 // The readiness flags below test the implemented backend adapter, not the
 // independent application sheet/render routes. UI readiness is tested separately.
 c.set_programming_access_readiness({true,true,false});
 yes(c,p,"MAtricksInterleave 2");expect(p,{4,1,3,2});
 yes(c,p,"Store MAtricks 7");assert(c.selection_pools().profiles.at(1).matricks.at(7).definition->interleave==2);
 yes(c,p,"MAtricks 7");expect(p,{4,1,3,2});
 yes(c,p,"Next");expect(p,{4,3});
 yes(c,p,"At 40");assert(p.raw_values().count(1)==0&&p.raw_values().at(4)==40&&p.raw_values().at(3)==40);
 yes(c,p,"Next");expect(p,{1,2});
 yes(c,p,"Prev");expect(p,{4,3});
 yes(c,p,"All");expect(p,{4,1,3,2});
 yes(c,p,"NextRow");expect(p,{4,1});
 yes(c,p,"AllRows");expect(p,{4,1,3,2});
 yes(c,p,"Next");expect(p,{4,3});
 yes(c,p,"MAtricks Toggle");expect(p,{4,1,3,2});
 yes(c,p,"MAtricks Toggle");expect(p,{4,3});
 yes(c,p,"Fixture 4 + 3"); // same visible subset, but now intentionally newly authored base
 yes(c,p,"All");expect(p,{4,3});
 yes(c,p,"Store Group 7");assert(p.group_members(7)==std::vector<int>({4,3}));
 yes(c,p,"ClearAll");expect(p,{});assert(!p.has_clearable_content()&&c.selection_pool_state().selected_matricks==1);
 // Author actual World membership from selection with no active attributes.
 yes(c,p,"Fixture 1 + 3");yes(c,p,"Store World 7");
 const auto& world=*c.selection_pools().worlds.at(7).definition;
 assert(!world.all_fixtures&&world.fixtures==std::set<int>({1,3})&&world.attributes.all);
 no(c,p,"World 9");
 yes(c,p,"Fixture 2 At 90");yes(c,p,"Fixture 2 At Red 13");
 yes(c,p,"Fixture 1 + 2 + 3");yes(c,p,"Store Group 8");
 yes(c,p,"Store Layout 7");yes(c,p,"Layout 7");
 const auto scene_before=stage_3d_scene(c,p.selection());assert(scene_before.fixtures.size()==4);
 auto session=std::make_unique<SessionState>();session->console=&c;session->programmer=&p;
 session->selection_pools=&c.selection_pools();session->selection_pool_state=&c.selection_pool_state();
 ShowSummary summary;refresh_channel_rows(*session,summary,true);
 session->channel_rows.push_back({0,400,0,{}}); // exact unresolved/raw row; never guess its World fixture.
 assert((fixture_visible_rows(*session,summary)==std::vector<std::size_t>{0,1,2,3}));
 assert(channel_visible_rows(*session,summary).size()==session->channel_rows.size());
 const auto* original_layout=c.layouts().find(7);assert(original_layout&&original_layout->elements.size()==3);
 const auto original_elements=original_layout->elements;
 LayoutViewState layout_state;const Rect layout_frame{20,20,700,400};
 const auto layout_geometry=layout_window_geometry(layout_frame,layout_state);
 const auto transform=layout_transform(layout_geometry.canvas,original_layout,layout_state.settings);
 const auto denied=transform.project(original_layout->elements[1]);
 const auto permitted=transform.project(original_layout->elements[0]);
 const int hidden_x=denied.x+denied.w/2,hidden_y=denied.y+denied.h/2;
 Surface full(750,450),restricted(750,450);Theme theme;
 render_layout_view(full,theme,layout_frame,c.layouts(),c,&p,layout_state);
 yes(c,p,"World 7");expect(p,{1,3});assert(c.selection_pool_state().selected_world==7);
 const auto scoped_scene=stage_3d_scene(c,p.selection());assert(scoped_scene.fixtures.size()==2&&scoped_scene.fixtures[0].fixture==1&&scoped_scene.fixtures[1].fixture==3);
 assert(scoped_scene.fixtures[0].position==scene_before.fixtures[0].position&&scoped_scene.fixtures[1].position==scene_before.fixtures[2].position);
 assert((fixture_visible_rows(*session,summary)==std::vector<std::size_t>{0,2}));
 auto check_channel_scope=[&]{const auto rows=channel_visible_rows(*session,summary);assert(!rows.empty());for(auto i:rows)assert(session->channel_rows[i].fixture==1||session->channel_rows[i].fixture==3);};
 check_channel_scope();
 // The selected Mask is unresolved. Its deliberately visible fallback must
 // still be bounded by World, including the channel sheet's raw address row.
 c.selection_pool_state().selected_mask=999;
 session->fixture_display.enable_mask=session->fixture_display.follow_mask=true;
 session->channel_display.enable_mask=session->channel_display.follow_mask=true;
 assert((fixture_visible_rows(*session,summary)==std::vector<std::size_t>{0,2}));check_channel_scope();
 assert(!sheet_follow_mask_notice(*session,true).empty()&&!sheet_follow_mask_notice(*session,false).empty());
 c.selection_pool_state().selected_mask=1;
 session->fixture_display.enable_mask=session->fixture_display.follow_mask=false;
 session->channel_display.enable_mask=session->channel_display.follow_mask=false;

 render_layout_view(restricted,theme,layout_frame,c.layouts(),c,&p,layout_state);
 // The denied fixture is not painted, but allowed geometry remains in place.
 assert(full.at(denied.x,denied.y)!=restricted.at(denied.x,denied.y));
 assert(full.at(permitted.x,permitted.y)==restricted.at(permitted.x,permitted.y));
 auto pointer=[&](LayoutPointerPhase phase,int x,int y){return layout_view_pointer(c.layouts(),c,p,layout_state,layout_frame,phase,x,y);};
 assert(pointer(LayoutPointerPhase::Press,hidden_x,hidden_y).consumed&&pointer(LayoutPointerPhase::Release,hidden_x,hidden_y).ok);expect(p,{1,3});
 const auto canvas=layout_geometry.canvas;
 assert(pointer(LayoutPointerPhase::Press,canvas.x+2,canvas.y+2).consumed);
 assert(pointer(LayoutPointerPhase::Motion,canvas.x+canvas.w-2,canvas.y+canvas.h-2).ok);
 assert(pointer(LayoutPointerPhase::Release,canvas.x+canvas.w-2,canvas.y+canvas.h-2).ok);expect(p,{1,3});
 const auto setup=layout_geometry.setup;assert(!pointer(LayoutPointerPhase::Press,setup.x+setup.w/2,setup.y+setup.h/2).ok&&!layout_state.setup);
 LayoutPoolState pool_state;const Rect pool_rect{10,10,600,300};const PoolGridShape shape{5,3};
 const auto tile=pool_grid_rect(pool_grid_layout(pool_rect,shape),0);
 assert(!layout_pool_click(c.layouts(),p,c.patch(),pool_state,pool_rect,shape,tile.x+2,tile.y+2,1,PendingVerb::Store,&c).ok);
 assert(c.layouts().find(7)->elements==original_elements&&!c.layouts().find(1));
 no(c,p,"Fixture 2");expect(p,{1,3});
 yes(c,p,"Group 8");expect(p,{1,3});
 assert(put_filter(c.selection_pools(),4,"Only Red",{AttributeMembership{false,{}, {"RED"}},1}).ok);
 yes(c,p,"Filter 4");no(c,p,"Fixture 2 At Red 60");assert(c.selection_pool_state().called_filter==4);
 yes(c,p,"Fixture 1 + 2 + 3 At Red 60");expect(p,{1,3});
 assert(!c.selection_pool_state().called_filter&&p.attributes().at({2,"red"})==13&&p.attributes().at({1,"red"})==60&&p.attributes().at({3,"red"})==60);
 yes(c,p,"Fixture 1 + 2 + 3 At 65");assert(p.raw_values().at(2)==90&&p.raw_values().at(1)==65&&p.raw_values().at(3)==65);
 yes(c,p,"Store Cue 1");auto cue=c.find_cue(1,1);assert(cue&&cue->values.size()==2&&cue->values.count(2)==0&&cue->attributes.size()==2);
 no(c,p,"Store Cue 1");yes(c,p,"Fixture 1 At 71");yes(c,p,"Update Cue 1");assert(c.find_cue(1,1)->values.at(1)==71);
 no(c,p,"Store Group 8");assert(p.group_members(8)==std::vector<int>({1,2,3}));
 no(c,p,"Delete Group 8");assert(p.group_members(8)==std::vector<int>({1,2,3}));
 no(c,p,"Delete Cue 1");assert(c.find_cue(1,1));
 no(c,p,"Cue 1 Fade 3");assert(c.find_cue(1,1)->timing.fade!=3);
 no(c,p,"Patch Fixture 5 At Universe 1 Address 51 Type RGBW");assert(!c.patch().find(5));
 assert(!c.unpatch_selected(p).ok&&!c.programming_access_guard(ProgrammingAccessRoute::DmxTesterWrite).empty());
 no(c,p,"Solo On");
 // Playback stays an independent operation; scoped Clear leaves the live
 // outside-world programmer contributions untouched and resets MAtricks only
 // when the accessible programmer is fully cleared.
 yes(c,p,"Go Cue 1");yes(c,p,"ClearAll");expect(p,{});
 assert(p.raw_values().size()==1&&p.raw_values().at(2)==90&&p.attributes().size()==1&&p.attributes().at({2,"red"})==13);
 assert(c.selection_pool_state().selected_matricks==1);
 no(c,p,"Off Fixture 2");assert(p.raw_values().at(2)==90);
 yes(c,p,"World 1");assert(c.selection_pool_state().selected_world==1);
 yes(c,p,"Fixture 2 At 99");assert(p.raw_values().at(2)==99);
 // Content and Tracking are actual stored cue sheets with independent
 // metadata; their projected parameter axes cannot leak or retarget denied
 // fixture/raw records. The native raw key stays the actual source address.
 Console sc;Programmer sp;ExecutorBank bank;bank.new_show();sc.set_executors(&bank);
 yes(sc,sp,"Patch Fixture 11 At Universe 1 Address 1 Type Dimmer");
 yes(sc,sp,"Patch Fixture 22 At Universe 1 Address 2 Type Dimmer");
 sc.patch().set_channel_attribute(11,0,"DIM");sc.patch().set_channel_attribute(22,0,"DIM");
 assert(bank.assign_sequence(0,1)&&sc.select_executor_slot(0));
 StoredCue a;a.sequence=1;a.number=1;a.label="One";a.values={{11,61},{22,72}};a.channels={{1,23},{2,45},{400,90}};sc.put_cue(a);
 StoredCue b;b.sequence=1;b.number=2;b.label="Two";b.values={{22,42}};sc.put_cue(b);
 sc.set_programming_access_readiness({true,true,false});yes(sc,sp,"Fixture 11");yes(sc,sp,"Store World 7");yes(sc,sp,"World 7");
 SequenceSheetState track,content;content.settings.cue_mode=SequenceCueMode::Manual;content.settings.manual_cue=1;
 const auto tracking=sequence_matrix(sc,&sp,track,SequenceWindowKind::Tracking);
 assert(tracking.rows.size()==2&&tracking.rows[0].cue==1&&tracking.rows[1].cue==2&&tracking.columns.size()==2);
 const auto matrix=sequence_matrix(sc,&sp,content,SequenceWindowKind::Content);
 assert(matrix.rows.size()==1&&matrix.rows[0].fixture==11&&matrix.content_exact_only&&matrix.columns.size()==2);
 bool saw_raw=false,saw_fixture=false;
 for(std::size_t j=0;j<matrix.columns.size();++j){const auto target=matrix.target(0,j);assert(target);
   if(target->parameter.kind==CueParameterKind::RawDmx){assert(target->parameter.id==1);saw_raw=true;}
   else{assert(target->parameter.id==11);saw_fixture=true;}}
 assert(saw_raw&&saw_fixture);
 const SequenceCellTarget denied_target{1,1,{CueParameterKind::FixtureDimmer,22,{}}};
 assert(!sequence_cell_value(sc,matrix,denied_target,{}).percent);
 const Rect seq_body{0,0,500,280};auto grid=sequence_sheet_geometry(seq_body);const auto cell=grid.cell(0,0);
 const auto edit=sequence_window_click(sc,&sp,content,SequenceWindowKind::Content,seq_body,cell.x+2,cell.y+2,3,false,1000);
 assert(edit.consumed&&!edit.ok&&!content.editing);
 content.editing=denied_target;content.edit_buffer="0";
 assert(!sequence_window_edit_key(sc,content,SequenceEditKey::Enter).ok&&!content.editing&&sc.find_cue(1,1)->values.at(22)==72);
 // New Show resets authored objects, selected IDs, cursor and programmer,
 // not process capability readiness. Follow the actual new Console route.
 sc.new_show(sp);const auto ready=sc.programming_access_readiness();
 assert(ready.matricks&&ready.fixture_world&&!ready.attribute_world&&sc.patch().size()==0&&sc.cues().empty());
 assert(sc.selection_pool_state().selected_world==1&&sc.selection_pool_state().selected_matricks==1&&!sc.matricks_router().cursor());
 yes(sc,sp,"Patch Fixture 11 At Universe 1 Address 1 Type Dimmer");yes(sc,sp,"Patch Fixture 22 At Universe 1 Address 2 Type Dimmer");
 yes(sc,sp,"Fixture 22 + 11");yes(sc,sp,"MAtricksInterleave 2");yes(sc,sp,"Next");expect(sp,{22});
 std::cout<<"Console typed entry: explicit ordered MAtricks/Store/Next/Prev/Rows/Toggle, authored World, real combined Filter/World Store/Update, safe direct guard and scoped Clear pass\n";
}

#include "gma2port/sequence_window.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
static void run(Console& c,Programmer& p,const char* text){auto cmd=parse_command(text);auto a=c.apply_programmer(cmd,p);auto b=c.apply(cmd,p);assert(a.ok||b.ok);}
int main(){
  Console c;Programmer p;ExecutorBank bank;bank.assign_sequences({"Synthetic sequence"});c.set_executors(&bank);assert(c.select_executor_slot(0));
  run(c,p,"Fixture 1 At 30");run(c,p,"Store Cue 1");
  run(c,p,"Clear");run(c,p,"Clear");run(c,p,"Clear");
  run(c,p,"Fixture 2 At 50");run(c,p,"Store Cue 2");
  run(c,p,"Clear");run(c,p,"Clear");run(c,p,"Clear");
  SequenceSheetState state;state.settings.cue_mode=SequenceCueMode::Manual;state.settings.manual_cue=2;
  auto content=sequence_matrix(c,&p,state,SequenceWindowKind::Content);
  assert(content.sequence==1&&content.cue==2&&content.rows.size()==1&&content.columns.size()==1);auto target=content.target(0,0);assert(target&&target->parameter.id==2&&target->cue==2);
  assert(sequence_cell_value(c,content,*target,{}).percent==50);
  state.settings.tracking=true;content=sequence_matrix(c,&p,state,SequenceWindowKind::Content);
  assert(content.rows.size()==2);auto inherited=content.target(0,0);assert(inherited&&inherited->parameter.id==1);
  auto picture=tracked_picture(c.cues(),1,2);auto value=sequence_cell_value(c,content,*inherited,picture);assert(value.percent==30&&value.origin==SequenceValueOrigin::Tracked);
  state.settings.vertical=true;content=sequence_matrix(c,&p,state,SequenceWindowKind::Content);assert(content.rows.size()==1&&content.columns.size()==2);
  state.settings.vertical=false;state.settings.auto_scroll=false;
  auto tracking=sequence_matrix(c,&p,state,SequenceWindowKind::Tracking);assert(tracking.rows.size()==2&&tracking.columns.size()==2);
  auto t=tracking.target(1,0);assert(t&&t->cue==2&&t->parameter.id==1);assert(sequence_cell_value(c,tracking,*t,picture).origin==SequenceValueOrigin::Tracked);
  auto original_live=p.raw_values();assert(c.edit_cue_parameter(1,2,{CueParameterKind::FixtureDimmer,2,{}},65).ok&&p.raw_values()==original_live);assert(c.cues()[1].values.at(2)==65);
  assert(c.edit_cue_parameter(1,1,{CueParameterKind::FixtureDimmer,1,{}},45,true).ok);assert(c.cues()[0].values.at(1)==45&&c.cues()[1].values.at(1)==30);
  assert(!c.edit_cue_parameter(1,999,{CueParameterKind::FixtureDimmer,1,{}},20).ok);assert(!c.edit_cue_parameter(1,1,{CueParameterKind::RawDmx,513,{}},20).ok);
  run(c,p,"Go Cue 1");run(c,p,"Go Cue 2");assert(c.current_cue_of(1)==2&&c.previous_cue_of(1)==1);
  state.settings.cue_mode=SequenceCueMode::Previous;assert(sequence_matrix(c,&p,state,SequenceWindowKind::Content).cue==1);
  state.settings.cue_mode=SequenceCueMode::Manual;state.settings.manual_cue=2;
  const Rect body{0,0,800,400};const auto l=sequence_sheet_geometry(body);auto cell=l.cell(1,1);assert(!cell.empty());
  auto click=sequence_window_click(c,&p,state,SequenceWindowKind::Tracking,body,cell.x+2,cell.y+2,3,false,1000);assert(click.consumed&&state.editing);
  assert(sequence_window_edit_key(c,state,SequenceEditKey::Insert,"80").ok);assert(sequence_window_edit_key(c,state,SequenceEditKey::Enter).ok);assert(!state.editing&&c.cues()[1].values.at(2)==80&&p.raw_values()==original_live);
  Surface surface(800,400);Theme theme;render_sequence_window(surface,theme,body,c,&p,state,SequenceWindowKind::Tracking);
  // Native U1 data retains its storage key even when the real patch proves
  // a fixture/attribute display identity; unverified raw addresses stay raw.
  PatchEntry lamp{33,1,100,2,"Mapped fixture"};lamp.fixture_id=501;assert(c.patch().set(lamp));c.patch().set_channel_attribute(33,0,"DIM");c.patch().set_channel_attribute(33,1,"COLORRGB1");
  StoredCue raw;raw.sequence=1;raw.number=4;raw.channels={{100,40},{101,61},{200,17}};c.put_cue(raw);
  c.set_source_show("synthetic-native.show.gz");state.settings.cue_mode=SequenceCueMode::Manual;state.settings.manual_cue=4;state.settings.tracking=false;
  auto mapped=sequence_matrix(c,&p,state,SequenceWindowKind::Content);assert(mapped.rows.size()==2&&mapped.rows.front().label.find("F 501")!=std::string::npos);
  assert(mapped.columns.front().label=="Dimmer");auto dim=mapped.target(0,0);assert(dim&&(dim->parameter==CueParameterKey{CueParameterKind::RawDmx,100,{}}));
  assert(c.edit_cue_parameter(dim->sequence,dim->cue,dim->parameter,48).ok&&c.find_cue(1,4)->channels.at(100)==48&&c.find_cue(1,4)->values.empty());
  assert(!mapped.target(1,0));assert(bank.clear_assignment(0));assert(sequence_matrix(c,&p,state,SequenceWindowKind::Content).sequence==0);
  assert(c.frames_sent()==0);std::cout<<"Sequence Content/Tracking: actual cue picture, inherited/recorded distinction, direct transactional edit, Cue Only, real link and previous Go PASS\n";
}

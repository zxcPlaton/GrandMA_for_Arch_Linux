#include "gma2port/agenda_media_io.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
using namespace gma2port;
namespace {
std::shared_ptr<const ImageAsset> frame(){auto x=std::make_shared<ImageAsset>();x->width=x->height=1;x->rgba={11,22,33,255};return x;}
gma2::Container native_agenda(){
 // Independently generated current envelope with sparse occupied class110.
 std::vector<std::byte> bytes;
 auto put=[&](std::uint64_t n,unsigned count=4){for(unsigned i=0;i<count;++i)bytes.push_back(std::byte((n>>(8*i))&255U));};
 auto set=[&](std::size_t p,std::uint64_t n){for(unsigned i=0;i<8;++i)bytes.at(p+i)=std::byte((n>>(8*i))&255U);};
 for(char c:std::string("MA DATA"))bytes.push_back(std::byte(c));
 bytes.push_back(std::byte{0});put(0x03093f0b);put(109);const auto root=bytes.size();put(0,8);bytes.resize(bytes.size()+24);put(3);
 put(110);const auto first=bytes.size();put(0,8);bytes.resize(bytes.size()+8);set(first,bytes.size());put(0);
 put(110);const auto third=bytes.size();put(0,8);bytes.resize(bytes.size()+8);set(third,bytes.size());set(root,bytes.size());
 return {gma2::parse_header(bytes),std::move(bytes),false};
}

}
int main(){
 AgendaMediaState state;auto& a=state.agenda();auto& p=state.pixel();
 AgendaDefinition d{{2026,12,26},{2026,12,30},3600,AgendaRepeat::Daily,{0,3,101,TimecodeAction::Go,0,0},"Owned"};
 assert(a.add(d,7).ok&&p.add_area(2,"Local Area",2.5,1.25).ok);
 PixelOutput o;o.id=4;o.name="Local tiles";o.x=.125;o.w=.5;o.y=.25;o.h=.5;o.columns=9;o.rows=7;
 assert(p.add_output(2,o).ok);
 assert(state.frames().configure_provider(15,"Authorized local frame",MediaSourceKind::AuthorizedOutput,3).ok);
 assert(state.frames().receive(15,{frame(),1,1000}).ok);
 assert(a.start({d.first,3599}).ok&&state.needs_tick());
 int dispatches=0;auto dispatch=[&](const TimecodeEvent& e){assert(e==d.event);++dispatches;return TimecodeResult{true,"ok"};};
 state.observe({d.first,3600},dispatch);assert(dispatches==1);state.observe({d.first,3600},dispatch);assert(dispatches==1);
 const auto saved=state.snapshot();std::ostringstream file;std::string error;assert(write_agenda_media_records(file,saved,error));
 AgendaMediaRecords reader;std::istringstream input(file.str());std::string line;while(std::getline(input,line))assert(reader.read(line,error)==AgendaMediaRecordStatus::Accepted);
 assert(reader.finish(error)&&reader.seen&&reader.data==saved);
 // Actual restoration transaction never arms scheduler/frames. It doesn't
 // require caller to remember a separate stop or disconnect step.
 assert(state.restore(reader.data).ok&&!state.needs_tick()&&state.frames().sources().empty());
 state.observe({{2026,12,27},3600},dispatch);assert(dispatches==1);
 assert(state.pixel().output(2,4)&&*state.pixel().output(2,4)==o);
 assert(state.test(7,dispatch).ok&&dispatches==2);
 assert(!state.test(999,dispatch).ok&&dispatches==2);
 // Malformed state fails without altering existing live definitions.
 auto broken=saved;broken.pixel->areas.at(2).outputs.at(4).rows=0;
 assert(!state.restore(broken).ok&&state.snapshot()==saved);
 AgendaMediaRecords partial;assert(partial.read("agenda-media-meta 1 1",error)==AgendaMediaRecordStatus::Accepted&&!partial.finish(error));
 AgendaMediaRecords duplicate;assert(duplicate.read("agenda-media-meta 1 0",error)==AgendaMediaRecordStatus::Accepted&&duplicate.read("agenda-media-meta 1 0",error)==AgendaMediaRecordStatus::Rejected);
 AgendaMediaRecords legacy;assert(legacy.read("cue 1 1",error)==AgendaMediaRecordStatus::NotMine&&legacy.finish(error)&&!legacy.seen);
 assert(state.restore(legacy.data).ok&&state.agenda().objects().empty()&&state.pixel().areas().empty()&&!state.native_pixel_mapping_unknown());
 state.mark_native_unavailable();assert(!state.agenda().complete()&&state.native_pixel_mapping_unknown()&&!state.needs_tick()&&state.native_save_error().empty());
 assert(!state.agenda().add(d).ok&&!state.test(1,dispatch).ok);
 assert(state.pixel().add_area(1).ok&&state.native_save_error().find("Pixel Mapper")!=std::string::npos);
 auto converted=state.snapshot();AgendaMediaState converted_state;assert(converted_state.restore(converted).ok&&converted_state.native_pixel_mapping_unknown()&&converted_state.pixel().area(1)&&converted_state.native_save_error().empty());
 state.new_show();assert(state.agenda().complete()&&state.pixel().areas().empty()&&!state.native_pixel_mapping_unknown());
 auto source=native_agenda();const auto source_bytes=source.bytes;
 assert(state.install_native(source).ok&&source.bytes==source_bytes&&state.agenda().complete()&&state.agenda().objects().size()==2&&state.agenda().find(1)&&state.agenda().find(3));
 assert(!state.agenda().find(1)->local&&!state.test(1,dispatch).ok&&!state.needs_tick()&&state.native_save_error().empty());
 assert(state.agenda().add(d,2).ok&&state.native_save_error().find("Agenda")!=std::string::npos);
 assert(state.snapshot().native_pixel_mapping_unknown);
 std::cout<<"Agenda/media own state: atomic lifecycle, disabled reload, strict sections, no provider/replay, typed dispatch and native guard PASS\n";
}

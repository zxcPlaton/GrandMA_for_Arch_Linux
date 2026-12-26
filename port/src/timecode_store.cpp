#include "gma2port/timecode_store.hpp"
#include "gma2port/native_executor_import.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
namespace gma2port {
namespace {
TimecodeResult ok(std::string text){return {true,std::move(text)};}
TimecodeResult fail(std::string text){return {false,std::move(text)};}
bool valid_name(const std::string& n){return n.size()<=128&&std::none_of(n.begin(),n.end(),[](unsigned char c){return c<32||c==127;});}
bool valid_source(TimecodeSource s,unsigned n){return (s==TimecodeSource::Internal||s==TimecodeSource::SelectedSlot)?n==0:s==TimecodeSource::FixedSlot&&n>=1&&n<=TimecodeStore::slot_count;}
bool valid_object(const TimecodeObject& o){
    if(!o.slot||o.slot>TimecodeStore::max_objects||!valid_name(o.name)||!valid_source(o.source,o.source_slot)||o.duration<0||o.duration>TimecodeStore::max_tick||o.events.size()>100000)return false;
    if(!o.events_known)return o.native&&o.events.empty();
    if(o.native)return false; // no native event body yet independently decoded
    std::int64_t last=-1;for(const auto&e:o.events){if(!valid_timecode_event(e)||e.tick<last||e.tick>o.duration)return false;last=e.tick;}
    return true;
}
std::size_t after_tick(const TimecodeObject& o,std::int64_t t){return static_cast<std::size_t>(std::upper_bound(o.events.begin(),o.events.end(),t,[](auto x,const auto&e){return x<e.tick;})-o.events.begin());}
}
bool valid_timecode_event(const TimecodeEvent& e){
    if(e.tick<0||e.tick>TimecodeStore::max_tick||e.page<1||e.page>999||!((e.executor>=1&&e.executor<=30)||(e.executor>=101&&e.executor<=130)||(e.executor>=201&&e.executor<=220)))return false;
    if(e.action==TimecodeAction::Goto)return e.cue>=1&&e.cue<=100000&&e.fader==0;
    if(e.action==TimecodeAction::Fader)return e.cue==0&&std::isfinite(e.fader)&&e.fader>=0&&e.fader<=1;
    return (e.action==TimecodeAction::Go||e.action==TimecodeAction::GoBack||e.action==TimecodeAction::Off||e.action==TimecodeAction::Pause)&&e.cue==0&&e.fader==0;
}
std::string timecode_text(std::int64_t tick){tick=std::clamp<std::int64_t>(tick,0,TimecodeStore::max_tick);const auto sec=tick/100;char b[32];std::snprintf(b,sizeof b,"%lld:%02lld:%02lld.%02lld",static_cast<long long>(sec/3600),static_cast<long long>((sec/60)%60),static_cast<long long>(sec%60),static_cast<long long>(tick%100));return b;}
NativeTimecodePool decode_native_timecode_pool(const gma2::Container& source){
    using namespace native_executor_detail;NativeTimecodePool out;try{
        const auto roots=gma2::index_show_roots(source);const Record* root=nullptr;for(const auto&r:roots)if(r.class_id==111){if(root){out.state=NativeTimecodePool::State::Corrupt;out.diagnostic="Duplicate native Timecode pool";return out;}root=&r;}if(!root)return out;
        const auto v=gma2::parse_header(source.bytes);if(v.major!=3||v.minor!=9||v.legacy_encoding||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38))){out.state=NativeTimecodePool::State::Unsupported;out.diagnostic="Unverified native Timecode version";return out;}
        Reader rd(source);
        // Exact independently corroborated empty-pool framing has a 40-byte
        // settings block and a counted positional vector. Do not assign field
        // meanings or claim native event semantics based on its class code.
        if(!rd.is(*root,24,40)){out.state=NativeTimecodePool::State::Unsupported;out.diagnostic="Native Timecode settings framing unavailable";return out;}
        auto a=rd.children(*root,68,112,TimecodeStore::max_objects);if(!a){out.state=NativeTimecodePool::State::Unsupported;out.diagnostic="Native Timecode object framing unavailable";return out;}
        for(std::size_t i=0;i<a->size();++i)if((*a)[i].class_id){TimecodeObject o;o.slot=static_cast<unsigned>(i+1);o.native=true;o.events_known=false;out.objects.emplace(o.slot,std::move(o));}
        out.state=NativeTimecodePool::State::Ok;if(!out.objects.empty())out.diagnostic="Native Timecode event bodies unavailable; retained exact slots";return out;
    }catch(const std::exception&){out.state=NativeTimecodePool::State::Corrupt;out.diagnostic="Unreadable native Timecode collection";return out;}
}
const TimecodeObject* TimecodeStore::find(unsigned n)const{auto p=objects_.find(n);return p==objects_.end()?nullptr:&p->second;}
const TimecodeRuntime* TimecodeStore::runtime(unsigned n)const{auto p=runtime_.find(n);return p==runtime_.end()?nullptr:&p->second;}
const TimecodeSlotClock* TimecodeStore::clock(unsigned n)const{return n>=1&&n<=slot_count?&clocks_[n-1]:nullptr;}
void TimecodeStore::reset(){*this=TimecodeStore{};}
TimecodeResult TimecodeStore::restore(std::map<unsigned,TimecodeObject> objects,bool complete,unsigned sel,unsigned cs){
    if(cs<1||cs>slot_count||(sel&&!objects.count(sel)))return fail("Invalid Timecode selection");
    for(const auto&[n,o]:objects)if(n!=o.slot||!valid_object(o))return fail("Invalid Timecode object");
    reset();objects_=std::move(objects);native_pool_complete_=complete;selected_=sel;selected_clock_=cs;
    for(const auto&[n,o]:objects_){(void)o;runtime_.emplace(n,TimecodeRuntime{});}
    return ok("Restored Timecode pool (stopped)");
}
bool TimecodeStore::editable(unsigned n)const{const auto*o=find(n);const auto*r=runtime(n);return o&&r&&!o->native&&o->events_known&&r->transport==TimecodeTransport::Stopped;}
TimecodeResult TimecodeStore::store(unsigned n,std::string name){if(!native_pool_complete_)return fail("Native Timecode slot availability unknown");if(n<1||n>max_objects||find(n)||!valid_name(name))return fail("Invalid or occupied Timecode slot");TimecodeObject o;o.slot=n;o.name=std::move(name);objects_.emplace(n,std::move(o));runtime_.emplace(n,TimecodeRuntime{});return ok("Stored local Timecode");}
TimecodeResult TimecodeStore::select(unsigned n){if(!find(n))return fail("Timecode slot empty or unavailable");selected_=n;return ok("Selected Timecode "+std::to_string(n));}
TimecodeResult TimecodeStore::label(unsigned n,std::string name){if(!editable(n)||!valid_name(name))return fail("Timecode object not editable");objects_.at(n).name=std::move(name);return ok("Labeled local Timecode");}
TimecodeResult TimecodeStore::erase(unsigned n){if(!editable(n))return fail("Timecode object not editable");objects_.erase(n);runtime_.erase(n);if(selected_==n)selected_=0;return ok("Deleted local Timecode");}
TimecodeResult TimecodeStore::copy(unsigned f,unsigned t){if(!native_pool_complete_||!editable(f)||t<1||t>max_objects||find(t))return fail("Source or destination unavailable");auto o=*find(f);o.slot=t;objects_.emplace(t,std::move(o));runtime_.emplace(t,TimecodeRuntime{});return ok("Copied local Timecode");}
TimecodeResult TimecodeStore::author(unsigned n,TimecodeSource s,unsigned fixed,std::int64_t len,std::vector<TimecodeEvent> events){if(!editable(n))return fail("Timecode object not editable");auto o=*find(n);o.source=s;o.source_slot=fixed;o.duration=len;o.events=std::move(events);if(!valid_object(o))return fail("Invalid timecode events or source");objects_.at(n)=std::move(o);runtime_.at(n)={};return ok("Updated local Timecode events");}
unsigned TimecodeStore::source_clock(const TimecodeObject&o)const{return o.source==TimecodeSource::Internal?0:o.source==TimecodeSource::SelectedSlot?selected_clock_:o.source_slot;}
TimecodeResult TimecodeStore::select_clock(unsigned n){if(!clock(n))return fail("Invalid Timecode slot");for(const auto&[id,o]:objects_)if(o.source==TimecodeSource::SelectedSlot&&runtime_.at(id).transport!=TimecodeTransport::Stopped)return fail("Stop linked Timecode before switching slot");selected_clock_=n;return ok("Selected Timecode slot");}
TimecodeResult TimecodeStore::start_clock(unsigned n){if(!clock(n))return fail("Invalid Timecode slot");clocks_[n-1].generated=true;return ok("Internal local Timecode generator running");}
TimecodeResult TimecodeStore::stop_clock(unsigned n){if(!clock(n))return fail("Invalid Timecode slot");clocks_[n-1].generated=false;return ok("Local Timecode generator stopped");}
TimecodeResult TimecodeStore::seek_clock(unsigned n,std::int64_t tick){if(!clock(n)||tick<0||tick>max_tick)return fail("Invalid Timecode slot position");for(const auto&[id,o]:objects_)if(source_clock(o)==n&&runtime_.at(id).transport!=TimecodeTransport::Stopped)return fail("Stop linked Timecode before seeking source");clocks_[n-1].tick=tick;return ok("Local generator positioned");}
TimecodeResult TimecodeStore::play(unsigned n){auto*o=find(n);if(!o||o->native||!o->events_known||!o->duration)return fail("No executable authored Timecode");auto&r=runtime_.at(n);if(r.transport==TimecodeTransport::Recording)return fail("Stop recording first");const auto sc=source_clock(*o);if(sc){const auto*c=clock(sc);if(!c||!c->generated)return fail("No enabled local time signal; external LTC/MTC unavailable");if(c->tick>=o->duration)return fail("Time signal outside authored show");const auto first=after_tick(*o,c->tick-1);r.next_event=r.transport==TimecodeTransport::Paused?std::max(r.next_event,first):first;r.tick=c->tick;}else if(r.tick>=o->duration){r.tick=0;r.next_event=0;}r.transport=TimecodeTransport::Playing;r.error.clear();return ok("Playing local Timecode");}
TimecodeResult TimecodeStore::pause(unsigned n){auto i=runtime_.find(n);if(i==runtime_.end()||i->second.transport!=TimecodeTransport::Playing)return fail("Timecode not playing");i->second.transport=TimecodeTransport::Paused;return ok("Timecode paused");}
TimecodeResult TimecodeStore::stop(unsigned n){auto i=runtime_.find(n);if(i==runtime_.end())return fail("Timecode unavailable");i->second={};return ok("Timecode stopped (no additional executor actions)");}
TimecodeResult TimecodeStore::seek(unsigned n,std::int64_t t){auto*o=find(n);if(!o||o->native||t<0||t>o->duration||o->source!=TimecodeSource::Internal)return fail("Local internal Timecode position unavailable");auto&r=runtime_.at(n);if(r.transport==TimecodeTransport::Recording)return fail("Stop recording first");r.tick=t;r.next_event=after_tick(*o,t-1);if(r.transport==TimecodeTransport::Playing)r.transport=TimecodeTransport::Paused;return ok("Positioned without replaying prior events");}
TimecodeResult TimecodeStore::record(unsigned n){if(!editable(n))return fail("Timecode unavailable for recording");auto&o=objects_.at(n);if(o.source!=TimecodeSource::Internal||!o.events.empty())return fail("Record requires empty internal local Timecode");for(const auto&[id,r]:runtime_)if(r.transport==TimecodeTransport::Recording)return fail("Another local Timecode is recording");o.duration=0;runtime_.at(n)={TimecodeTransport::Recording,0,0,{}};return ok("Recording successful supported executor actions");}
TimecodeResult TimecodeStore::record_event(TimecodeEvent e){for(auto&[n,r]:runtime_)if(r.transport==TimecodeTransport::Recording){auto&o=objects_.at(n);e.tick=r.tick;if(!valid_timecode_event(e)||o.events.size()>=100000)return fail("Unsupported recorded executor action");o.events.push_back(e);o.duration=std::max({o.duration,r.tick,std::int64_t{1}});return ok("Recorded executor action");}return fail("No local Timecode recording");}
void TimecodeStore::advance(std::int64_t delta,const Dispatch& dispatch){if(delta<=0||delta>max_tick)return;for(auto&c:clocks_)if(c.generated){c.tick=std::min(max_tick,c.tick+delta);if(c.tick==max_tick)c.generated=false;}for(auto&[n,r]:runtime_){auto&o=objects_.at(n);if(r.transport==TimecodeTransport::Recording){r.tick=std::min(max_tick,r.tick+delta);o.duration=std::max(o.duration,r.tick);if(r.tick==max_tick)r.transport=TimecodeTransport::Stopped;continue;}if(r.transport!=TimecodeTransport::Playing)continue;const auto sc=source_clock(o);if(sc&&!clocks_[sc-1].generated){r.transport=TimecodeTransport::Paused;r.error="Local source stopped";continue;}const auto next=std::min(o.duration,sc?clocks_[sc-1].tick:r.tick+delta);if(next<r.tick){r.transport=TimecodeTransport::Paused;r.error="Time signal moved backwards";continue;}while(r.next_event<o.events.size()&&o.events[r.next_event].tick<=next){const auto&event=o.events[r.next_event];if(!dispatch){r.transport=TimecodeTransport::Stopped;r.error="No executor dispatcher";break;}auto result=dispatch(event);if(!result.ok){r.transport=TimecodeTransport::Stopped;r.error=result.message;break;}++r.next_event;}r.tick=next;if(r.transport==TimecodeTransport::Playing&&next==o.duration)r.transport=TimecodeTransport::Paused;}}
}

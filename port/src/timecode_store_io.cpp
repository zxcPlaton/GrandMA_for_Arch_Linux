#include "gma2port/timecode_store_io.hpp"
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
namespace gma2port {
namespace {
constexpr std::size_t kMaxEvents=100000;
bool done(std::istringstream& s){std::string extra;return !(s>>extra);}
bool line(std::istream& i,std::istringstream& s){std::string b;if(!std::getline(i,b)||b.size()>4096)return false;s.clear();s.str(b);s.imbue(std::locale::classic());return true;}
}
bool write_timecode_store(std::ostream& out,const TimecodeStore& t,std::string& error){
    TimecodeStore checked;auto v=checked.restore(t.objects(),t.native_pool_complete(),t.selected(),t.selected_slot());if(!v.ok){error=v.message;return false;}
    std::ostringstream data;data.imbue(std::locale::classic());data<<std::setprecision(std::numeric_limits<double>::max_digits10);
    data<<"TIMECODE_STORE 1 "<<t.native_pool_complete()<<' '<<t.selected()<<' '<<t.selected_slot()<<' '<<t.objects().size()<<'\n';
    std::size_t count=0;
    for(const auto&[n,o]:t.objects()){
        if(o.events.size()>kMaxEvents-count){error="Too many local Timecode events";return false;}count+=o.events.size();
        data<<"timecode "<<n<<' '<<std::quoted(o.name)<<' '<<o.native<<' '<<o.events_known<<' '<<static_cast<int>(o.source)<<' '<<o.source_slot<<' '<<o.duration<<' '<<o.events.size()<<'\n';
        for(const auto&e:o.events)data<<"event "<<e.tick<<' '<<e.page<<' '<<e.executor<<' '<<static_cast<int>(e.action)<<' '<<e.cue<<' '<<e.fader<<'\n';
    }
    data<<"END_TIMECODE_STORE\n";out<<data.str();if(!out){error="Timecode write failed";return false;}return true;
}
bool read_timecode_store(std::istream& in,TimecodeStore& out,std::string& error){
    std::string header;if(!std::getline(in,header)||header.size()>4096){error="Invalid Timecode header";return false;}
    return read_timecode_store_after_header(in,header,out,error);
}
bool read_timecode_store_after_header(std::istream& in,const std::string& header,TimecodeStore& out,std::string& error){
    auto fail=[&](std::string msg){error=std::move(msg);return false;};std::istringstream row(header);row.imbue(std::locale::classic());std::string tag;int version=0;bool complete=false;unsigned selected=0,clock=0;std::size_t count=0;
    if(header.size()>4096||!(row>>tag>>version>>complete>>selected>>clock>>count)||tag!="TIMECODE_STORE"||version!=1||count>TimecodeStore::max_objects||!done(row))return fail("Invalid Timecode header");
    std::map<unsigned,TimecodeObject> objects;std::size_t events=0;
    for(std::size_t i=0;i<count;++i){TimecodeObject o;int source=0;std::size_t n=0;if(!line(in,row)||!(row>>tag>>o.slot>>std::quoted(o.name)>>o.native>>o.events_known>>source>>o.source_slot>>o.duration>>n)||tag!="timecode"||source<0||source>2||n>kMaxEvents-events||!done(row)||objects.count(o.slot))return fail("Invalid Timecode object");o.source=static_cast<TimecodeSource>(source);events+=n;o.events.reserve(n);
        for(std::size_t j=0;j<n;++j){TimecodeEvent e;int action=0;if(!line(in,row)||!(row>>tag>>e.tick>>e.page>>e.executor>>action>>e.cue>>e.fader)||tag!="event"||action<0||action>5||!done(row))return fail("Invalid Timecode event");e.action=static_cast<TimecodeAction>(action);o.events.push_back(e);}objects.emplace(o.slot,std::move(o));
    }
    if(!line(in,row)||!(row>>tag)||tag!="END_TIMECODE_STORE"||!done(row))return fail("Truncated Timecode section");
    TimecodeStore candidate;auto v=candidate.restore(std::move(objects),complete,selected,clock);if(!v.ok)return fail(v.message);out=std::move(candidate);return true;
}
}

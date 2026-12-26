#include "gma2port/stage6_show_state.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <streambuf>
#include <utility>
namespace gma2port {
namespace {
constexpr std::size_t line_limit=4096, max_master_lines=250000, max_agenda_lines=21000, max_block_bytes=128u*1024u*1024u;
Stage6ShowResult ok(std::string s){return {true,std::move(s)};}
Stage6ShowResult fail(std::string s){return {false,std::move(s)};}
bool safe(const std::string& s,std::size_t lim){return s.size()<=lim&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
bool done(std::istringstream& s){std::string extra;return !(s>>extra);}
bool row(std::istream& i,std::string& b){b.clear();char c=0;while(i.get(c)){if(c=='\n')return true;if(b.size()==line_limit)return false;b.push_back(c);}return false;}
bool image_equal(const ImagePoolObject& a,const ImagePoolObject& b){return a.slot==b.slot&&a.name==b.name&&a.native==b.native&&a.locked==b.locked&&a.diagnostic==b.diagnostic&&bool(a.asset)==bool(b.asset)&&(!a.asset||(a.asset->width==b.asset->width&&a.asset->height==b.asset->height&&a.asset->encoded_png==b.asset->encoded_png&&a.asset->rgba==b.asset->rgba));}
bool images_equal(const ImagePoolStore& a,const ImagePoolStore& b,bool selection){
    if(a.pool_complete()!=b.pool_complete()||(selection&&a.selected()!=b.selected())||a.objects().size()!=b.objects().size())return false;
    for(const auto&[n,o]:a.objects()){const auto* p=b.find(n);if(!p||!image_equal(o,*p))return false;}return true;
}
bool plugins_equal(const PluginPoolStore& a,const PluginPoolStore& b,bool selection){return a.complete()==b.complete()&&(!selection||a.selected()==b.selected())&&a.objects()==b.objects();}
bool channels_equal(const ChannelPageStore& a,const ChannelPageStore& b,bool selection){return a.pool_complete()==b.pool_complete()&&(!selection||a.selected()==b.selected())&&a.pages()==b.pages();}
bool special_equal(const SpecialMasterRecord& a,const SpecialMasterRecord& b){return a.family==b.family&&a.slot==b.slot&&a.native_id==b.native_id&&a.name==b.name&&a.raw_level==b.raw_level&&a.native==b.native&&a.framing_verified==b.framing_verified;}
bool specials_equal(const SpecialMasterInventory& a,const SpecialMasterInventory& b){
    if(a.state!=b.state||a.diagnostic!=b.diagnostic)return false;
    for(std::size_t i=0;i<5;++i){if(a.families[i].size()!=b.families[i].size())return false;for(std::size_t j=0;j<a.families[i].size();++j)if(!special_equal(a.families[i][j],b.families[i][j]))return false;}return true;
}
bool specials_valid(const SpecialMasterInventory& s){
    const auto code=static_cast<int>(s.state);if(code<0||code>3||!safe(s.diagnostic,512))return false;
    const auto local=local_special_master_identities();bool has_native=false,has_local=false;
    for(std::size_t i=0;i<5;++i){if(s.families[i].size()>1000)return false;unsigned previous=0;
        for(const auto& o:s.families[i]){
            if(o.family!=i+1||!o.slot||o.slot>1000||o.slot<=previous||!safe(o.name,128))return false;
            previous=o.slot;
            if(o.native){has_native=true;if(o.framing_verified){if(!o.raw_level||!std::isfinite(std::bit_cast<float>(*o.raw_level)))return false;}else if(o.raw_level||!o.name.empty())return false;}
            else {has_local=true;const auto& expected=local.families[i];if(o.slot>expected.size()||!special_equal(o,expected[o.slot-1]))return false;}
        }
    }
    if(has_local){if(has_native||s.state!=SpecialMasterInventory::State::Ok)return false;for(std::size_t i=0;i<5;++i)if(s.families[i].size()!=local.families[i].size())return false;}
    if(has_native&&s.state==SpecialMasterInventory::State::Missing)return false;
    return true;
}
class NullBuffer:public std::streambuf {int_type overflow(int_type c)override{return traits_type::not_eof(c);}};
bool masters_valid(const GroupMasterStore& local,const NativeMasterAssignments& native){
    if(!safe(native.diagnostic,512))return false;
    GroupMasterStore check;if(!check.restore(local.bindings()).ok)return false;
    NullBuffer sink;std::ostream stream(&sink);return write_master_assignments(stream,local,native);
}
bool write_block(std::ostream& out,const char* tag,const std::string& bytes,std::size_t limit){
    const auto count=static_cast<std::size_t>(std::count(bytes.begin(),bytes.end(),'\n'));
    if(count>limit||bytes.size()>max_block_bytes||(!bytes.empty()&&bytes.back()!='\n'))return false;
    std::size_t n=0;for(char c:bytes){if(c=='\n')n=0;else if(++n>line_limit)return false;}
    out<<tag<<' '<<count<<'\n'<<bytes;return bool(out);
}
bool read_block(std::istream& in,const char* expected,std::size_t limit,std::string& bytes){
    std::string line;if(!row(in,line))return false;std::istringstream h(line);std::string tag;std::size_t count=0;if(!(h>>tag>>count)||tag!=expected||count>limit||!done(h))return false;
    bytes.clear();for(std::size_t i=0;i<count;++i){if(!row(in,line)||line.size()+1>max_block_bytes-bytes.size())return false;bytes+=line;bytes+='\n';}return true;
}
bool write_special(std::ostream& out,const SpecialMasterInventory& s){
    if(!specials_valid(s))return false;
    std::size_t count=0;for(const auto& f:s.families)count+=f.size();std::ostringstream bytes;bytes.imbue(std::locale::classic());bytes<<"SPECIAL_MASTERS 1 "<<static_cast<int>(s.state)<<' '<<count<<' '<<std::quoted(s.diagnostic)<<'\n';
    for(const auto& f:s.families)for(const auto& o:f)bytes<<"specialmaster "<<o.family<<' '<<o.slot<<' '<<o.native<<' '<<o.native_id<<' '<<o.framing_verified<<' '<<o.raw_level.has_value()<<' '<<o.raw_level.value_or(0)<<' '<<std::quoted(o.name)<<'\n';
    bytes<<"END_SPECIAL_MASTERS\n";out<<bytes.str();return bool(out);
}
bool read_special(std::istream& in,SpecialMasterInventory& out){
    std::string line,tag;if(!row(in,line))return false;std::istringstream s(line);int version=0,state=0;unsigned n=0;SpecialMasterInventory candidate;
    if(!(s>>tag>>version>>state>>n>>std::quoted(candidate.diagnostic))||tag!="SPECIAL_MASTERS"||version!=1||state<0||state>3||n>5000||!done(s))return false;
    candidate.state=static_cast<SpecialMasterInventory::State>(state);
    for(unsigned i=0;i<n;++i){SpecialMasterRecord r;bool raw=false;std::uint32_t v=0;if(!row(in,line))return false;s.clear();s.str(line);
        if(!(s>>tag>>r.family>>r.slot>>r.native>>r.native_id>>r.framing_verified>>raw>>v>>std::quoted(r.name))||tag!="specialmaster"||r.family<1||r.family>5||(!raw&&v)||!done(s))return false;
        if(raw)r.raw_level=v;
        candidate.families[r.family-1].push_back(std::move(r));
    }
    if(!row(in,line)||line!="END_SPECIAL_MASTERS"||!specials_valid(candidate))return false;
    out=std::move(candidate);return true;
}
bool aux_valid(const AuxiliaryPools& a){NullBuffer sink;std::ostream stream(&sink);std::string e;return write_auxiliary_pools(stream,a,e);}
bool timer_inventory_valid(const NativeTimerInventory& t){
    const auto code=static_cast<int>(t.state);if(code<0||code>3||!safe(t.diagnostic,512)||t.objects.size()>9999||(t.state!=NativeTimerInventory::State::Ok&&!t.objects.empty()))return false;
    std::size_t known=0,unavailable=0;
    for(const auto& [n,o]:t.objects){if(n!=o.slot||!valid_native_timer_object(o))return false;if(o.supported())++known;else ++unavailable;}
    return known==t.known&&unavailable==t.unavailable;
}
bool verified_local_factory(const SavedStage6Show& s){
    // v1 wrapper had no origin bit. Only exact measured LOCAL special
    // catalogue plus absent native Timer metadata proves a local factory.
    if(s.auxiliary.native_timers.state!=NativeTimerInventory::State::Missing||!s.auxiliary.native_timers.objects.empty()||s.special_masters.state!=SpecialMasterInventory::State::Ok)return false;
    const auto local=local_special_master_identities();
    for(std::size_t i=0;i<5;++i){if(s.special_masters.families[i].size()!=local.families[i].size())return false;for(std::size_t j=0;j<local.families[i].size();++j)if(!special_equal(s.special_masters.families[i][j],local.families[i][j]))return false;}
    return true;
}
}
bool SavedStage6Show::operator==(const SavedStage6Show& b)const{
    return local_factory_stopwatch==b.local_factory_stopwatch&&images_equal(auxiliary.images,b.auxiliary.images,true)&&plugins_equal(auxiliary.plugins,b.auxiliary.plugins,true)&&auxiliary.native_timers==b.auxiliary.native_timers&&channels_equal(channel_pages,b.channel_pages,true)&&agenda_media==b.agenda_media&&group_masters.bindings()==b.group_masters.bindings()&&native_masters==b.native_masters&&specials_equal(special_masters,b.special_masters);
}
Stage6ShowState::Stage6ShowState(){new_show();}
void Stage6ShowState::new_show(){auxiliary={};
    // The independently observed original factory slot1 is a locked LUA
    // identity. Preserve that identity, not a copied implementation or a
    // claim that its proprietary execution environment exists here.
    PluginPoolObject lua;lua.slot=1;lua.name="LUA";lua.locked=true;lua.diagnostic="Measured factory LUA identity; runtime unavailable";
    (void)auxiliary.plugins.restore({{1,std::move(lua)}},true);
    channel_pages.new_show();agenda_media.new_show();group_masters={};native_masters={};special_masters=local_special_master_identities();local_factory_stopwatch=true;devices={};sound={};native_baseline_.reset();}
SavedStage6Show Stage6ShowState::snapshot()const{return {auxiliary,channel_pages,agenda_media.snapshot(),group_masters,native_masters,special_masters,local_factory_stopwatch};}
Stage6ShowResult Stage6ShowState::restore(const SavedStage6Show& saved){
    // Validate every member first. Never stop or replace a currently live
    // previous show until the whole new own state has proved valid.
    if((saved.local_factory_stopwatch&&!verified_local_factory(saved))||!aux_valid(saved.auxiliary)||!masters_valid(saved.group_masters,saved.native_masters)||!specials_valid(saved.special_masters))return fail("Invalid saved Stage6 auxiliary/master inventory");
    AuxiliaryPools a;auto ir=a.images.restore(saved.auxiliary.images.objects(),saved.auxiliary.images.pool_complete(),saved.auxiliary.images.selected());if(!ir.ok)return fail(ir.message);
    auto pr=a.plugins.restore(saved.auxiliary.plugins.objects(),saved.auxiliary.plugins.complete(),saved.auxiliary.plugins.selected());if(!pr.ok)return fail(pr.message);a.native_timers=saved.auxiliary.native_timers;
    ChannelPageStore channels;auto cr=channels.restore(saved.channel_pages.pages(),saved.channel_pages.pool_complete(),saved.channel_pages.selected());if(!cr.ok)return fail(cr.message);
    AgendaMediaState agenda;auto ar=agenda.restore(saved.agenda_media);if(!ar.ok)return fail(ar.message);
    GroupMasterStore masters;auto mr=masters.restore(saved.group_masters.bindings());if(!mr.ok)return fail(mr.message);
    auxiliary=std::move(a);channel_pages=std::move(channels);agenda_media=std::move(agenda);group_masters=std::move(masters);native_masters=saved.native_masters;special_masters=saved.special_masters;local_factory_stopwatch=saved.local_factory_stopwatch;
    devices={};sound={};native_baseline_.reset();return ok("Stage6 definitions restored; Agenda stopped, media/device/PCM providers disconnected");
}
void Stage6ShowState::mark_native_unavailable(){
    new_show();local_factory_stopwatch=false;(void)auxiliary.images.restore({},false);(void)auxiliary.plugins.restore({},false);
    auxiliary.native_timers.state=NativeTimerInventory::State::Unsupported;auxiliary.native_timers.diagnostic="Native Timer source unavailable";
    (void)channel_pages.restore({},false);agenda_media.mark_native_unavailable();
    native_masters.state=NativeMasterAssignments::State::Unsupported;native_masters.diagnostic="Native master assignment source unavailable";
    special_masters={};special_masters.state=SpecialMasterInventory::State::Unsupported;special_masters.diagnostic="Native special master source unavailable";
    native_baseline_=snapshot();
}
Stage6ShowResult Stage6ShowState::install_native(const gma2::Container& data,const PatchTable& patch){
    // New native Show resolves on a staged object. Parse independent sources
    // only; an unknown pool is unavailable, not a fictional empty stock pool.
    Stage6ShowState next;next.local_factory_stopwatch=false;std::string diagnostics;
    const auto note=[&](const std::string& value){if(!diagnostics.empty())diagnostics+="; ";diagnostics+=value;};
    auto images=decode_native_images(data);auto plugins=decode_native_plugins(data);auto channels=decode_native_channel_pages(data,patch);
    const auto ir=next.auxiliary.images.restore(std::move(images.objects),images.state==NativeImagePool::State::Ok);
    if(!ir.ok||std::any_of(next.auxiliary.images.objects().begin(),next.auxiliary.images.objects().end(),[](const auto& pair){return !safe(pair.second.diagnostic,512);})){
        (void)next.auxiliary.images.restore({},false);note("Images validation failed; only Images unavailable");
    }else if(images.state!=NativeImagePool::State::Ok)note("Images source unavailable");
    else if(images.unavailable)note("Some native Image bodies unavailable");
    const auto pr=next.auxiliary.plugins.restore(std::move(plugins.objects),plugins.state==NativePluginPool::State::Ok);
    if(!pr.ok||std::any_of(next.auxiliary.plugins.objects().begin(),next.auxiliary.plugins.objects().end(),[](const auto& pair){return !safe(pair.second.diagnostic,512);})){
        (void)next.auxiliary.plugins.restore({},false);note("Plug-in validation failed; only Plug-ins unavailable");
    }else if(plugins.state!=NativePluginPool::State::Ok)note("Plug-in source unavailable");
    next.auxiliary.native_timers=decode_native_timer_inventory(data);
    if(!timer_inventory_valid(next.auxiliary.native_timers)){
        next.auxiliary.native_timers={};next.auxiliary.native_timers.state=NativeTimerInventory::State::Corrupt;next.auxiliary.native_timers.diagnostic="Native Timer validation failed";
        note("Timer validation failed; only Timers unavailable");
    }else if(next.auxiliary.native_timers.state!=NativeTimerInventory::State::Ok)note("Timer source unavailable");
    else if(next.auxiliary.native_timers.unavailable)note("Some native Timer settings unavailable");
    const auto cr=next.channel_pages.restore(std::move(channels.pages),channels.pool_complete);
    if(!cr.ok){(void)next.channel_pages.restore({},false);note("ChannelPage validation failed; only ChannelPages unavailable");}
    else if(channels.state!=NativeChannelPages::State::Ok)note("ChannelPage source unavailable");
    else if(channels.unresolved||channels.unavailable_pages)note("Some native ChannelFader references unavailable");
    const auto ar=next.agenda_media.install_native(data);
    if(!ar.ok){next.agenda_media.mark_native_unavailable();note("Agenda/media validation failed; only Agenda/media unavailable");}
    else if(!next.agenda_media.agenda().complete())note("Native Agenda definitions unavailable");
    if(next.agenda_media.native_pixel_mapping_unknown())note("Native VPU mapping unavailable");
    next.native_masters=decode_native_master_assignments(data);
    if(!masters_valid(next.group_masters,next.native_masters)){
        next.native_masters={};next.native_masters.state=NativeMasterAssignments::State::Corrupt;next.native_masters.diagnostic="Native master assignment validation failed";note("Master assignment validation failed; only native master assignments unavailable");
    }else if(next.native_masters.state!=NativeMasterAssignments::State::Ok)note("Native master assignment source unavailable");
    next.special_masters=decode_native_special_masters(data);
    if(!specials_valid(next.special_masters)){
        next.special_masters={};next.special_masters.state=SpecialMasterInventory::State::Corrupt;next.special_masters.diagnostic="Native special master validation failed";note("Special master validation failed; only special masters unavailable");
    }else if(next.special_masters.state!=SpecialMasterInventory::State::Ok)note("Native special master source unavailable or partial");
    next.native_baseline_=next.snapshot();*this=std::move(next);
    return ok("Native Stage6 inventory installed; no native actions or external providers activated"+(diagnostics.empty()?std::string{}:"; "+diagnostics));
}
std::string Stage6ShowState::native_save_error()const{
    if(!native_baseline_)return {};
    const auto& base=*native_baseline_;
    // Selections and externally supplied runtime data are not show edits.
    if(local_factory_stopwatch!=base.local_factory_stopwatch)return "Timer factory origin changed; save an independent show";
    if(!images_equal(auxiliary.images,base.auxiliary.images,false))return "Images changes cannot be written to a native show; save an independent show";
    if(!plugins_equal(auxiliary.plugins,base.auxiliary.plugins,false))return "Plug-in inventory changes cannot be written to a native show; save an independent show";
    if(auxiliary.native_timers!=base.auxiliary.native_timers)return "Native Timer metadata changed; save an independent show";
    if(!channels_equal(channel_pages,base.channel_pages,false))return "ChannelPage changes cannot be written to a native show; save an independent show";
    if(auto error=agenda_media.native_save_error();!error.empty())return error;
    const auto now=agenda_media.snapshot();if(now!=base.agenda_media)return "Agenda/media definitions changed; save an independent show";
    if(group_masters.bindings()!=base.group_masters.bindings()||native_masters!=base.native_masters||!specials_equal(special_masters,base.special_masters))return "Master definitions changed; save an independent show";
    return {};
}
bool write_stage6_show(std::ostream& out,const SavedStage6Show& saved,std::string& error){
    Stage6ShowState checked;auto v=checked.restore(saved);if(!v.ok){error=v.message;return false;}
    // Group and Agenda child blocks remain independently versioned and
    // retain their own validators. Counted bounded wrappers prevent a bad
    // child parser from consuming subsequent unrelated own-show sections.
    std::ostringstream a,m;a.imbue(std::locale::classic());m.imbue(std::locale::classic());
    if(!write_agenda_media_records(a,saved.agenda_media,error)||!write_master_assignments(m,saved.group_masters,saved.native_masters)){if(error.empty())error="Invalid Stage6 Agenda/master section";return false;}
    out<<"STAGE6_SHOW 2 "<<static_cast<int>(saved.local_factory_stopwatch)<<'\n';
    if(!write_auxiliary_pools(out,saved.auxiliary,error)||!write_channel_pages(out,saved.channel_pages,error)||!write_block(out,"AGENDA_MEDIA_BLOCK",a.str(),max_agenda_lines)||!write_block(out,"MASTER_ASSIGNMENTS_BLOCK",m.str(),max_master_lines)||!write_special(out,saved.special_masters)){if(error.empty())error="Invalid or unwritable Stage6 section";return false;}
    out<<"END_STAGE6_SHOW\n";if(!out){error="Stage6 write failed";return false;}return true;
}
bool read_stage6_show(std::istream& in,SavedStage6Show& saved,std::string& error){std::string header;if(!row(in,header)){error="Missing Stage6 header";return false;}return read_stage6_show_after_header(in,header,saved,error);}
bool read_stage6_show_after_header(std::istream& in,const std::string& header,SavedStage6Show& saved,std::string& error){
    auto bad=[&](std::string s){error=std::move(s);return false;};
    std::istringstream h(header);std::string tag;int version=0;SavedStage6Show candidate;
    if(header.size()>line_limit||!(h>>tag>>version)||tag!="STAGE6_SHOW"||(version!=1&&version!=2)||(version==2&&!(h>>candidate.local_factory_stopwatch))||!done(h))return bad("Invalid Stage6 header");
    std::string bytes,line;
    if(!read_auxiliary_pools(in,candidate.auxiliary,error)||!read_channel_pages(in,candidate.channel_pages,error))return false;
    if(!read_block(in,"AGENDA_MEDIA_BLOCK",max_agenda_lines,bytes))return bad("Invalid Agenda/media block");
    AgendaMediaRecords agenda;std::istringstream a(bytes);while(row(a,line)){if(agenda.read(line,error)!=AgendaMediaRecordStatus::Accepted)return bad(error.empty()?"Unexpected Agenda/media record":error);}
    if(!agenda.finish(error))return false;
    candidate.agenda_media=std::move(agenda.data);
    if(!read_block(in,"MASTER_ASSIGNMENTS_BLOCK",max_master_lines,bytes))return bad("Invalid master definitions block");
    std::istringstream m(bytes);m.imbue(std::locale::classic());if(!read_master_assignments(m,candidate.group_masters,candidate.native_masters))return bad("Invalid master definitions");m>>std::ws;if(!m.eof()||m.bad())return bad("Trailing master definitions");
    if(!read_special(in,candidate.special_masters)||!row(in,line)||line!="END_STAGE6_SHOW")return bad("Invalid Stage6 endpoint");
    if(version==1)candidate.local_factory_stopwatch=verified_local_factory(candidate);
    Stage6ShowState checked;const auto r=checked.restore(candidate);if(!r.ok)return bad(r.message);saved=std::move(candidate);return true;
}
} // namespace gma2port

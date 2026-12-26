#include "gma2port/auxiliary_pools_io.hpp"
#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <span>
#include <string_view>
#include <utility>
#include <vector>
namespace gma2port {
namespace {
constexpr std::size_t chunk_bytes=1024, max_line=4096;
constexpr auto hex="0123456789abcdef";
bool done(std::istringstream& s){std::string extra;return !(s>>extra);}
bool row(std::istream& i,std::istringstream& s){
    // Bounded line read: don't allocate arbitrary input before checking cap.
    std::string b;b.reserve(256);char c=0;
    while(i.get(c)){if(c=='\n')break;if(b.size()==max_line)return false;b.push_back(c);}
    if(c!='\n')return false;
    s.clear();s.str(b);s.imbue(std::locale::classic());return true;
}
bool inert_text(const std::string& s,std::size_t limit){return s.size()<=limit&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
void encode(std::ostream& out,std::span<const std::byte> bytes){
    for(std::size_t p=0;p<bytes.size();){const auto n=std::min(chunk_bytes,bytes.size()-p);std::string line;line.reserve(n*2);
        for(std::size_t j=0;j<n;++j){auto v=std::to_integer<unsigned>(bytes[p+j]);line.push_back(hex[v>>4u]);line.push_back(hex[v&15u]);}out<<"blob "<<line<<'\n';p+=n;}
}
int digit(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;return -1;}
bool decode(std::istream& in,std::size_t count,std::vector<std::byte>& bytes){
    bytes.clear();bytes.reserve(count);std::istringstream r;
    while(bytes.size()<count){std::string tag,value;const auto want=std::min(chunk_bytes,count-bytes.size());if(!row(in,r)||!(r>>tag>>value)||tag!="blob"||value.size()!=want*2||!done(r))return false;
        for(std::size_t i=0;i<value.size();i+=2){const auto a=digit(value[i]),b=digit(value[i+1]);if(a<0||b<0)return false;bytes.push_back(std::byte((a<<4)|b));}}
    return true;
}
bool timer_ok(const NativeTimerInventory& t){
    const auto state=static_cast<int>(t.state);if(state<0||state>3||t.objects.size()>9999||!inert_text(t.diagnostic,512)||(t.state!=NativeTimerInventory::State::Ok&&!t.objects.empty()))return false;
    std::size_t known=0,unavailable=0;for(const auto& [n,o]:t.objects){if(n!=o.slot||!valid_native_timer_object(o))return false;if(o.supported())++known;else ++unavailable;}
    return known==t.known&&unavailable==t.unavailable;
}
}
bool write_auxiliary_pools(std::ostream& out,const AuxiliaryPools& pools,std::string& error){
    ImagePoolStore images;auto ir=images.restore(pools.images.objects(),pools.images.pool_complete(),pools.images.selected());
    PluginPoolStore plugins;auto pr=plugins.restore(pools.plugins.objects(),pools.plugins.complete(),pools.plugins.selected());
    if(!ir.ok||!pr.ok||!timer_ok(pools.native_timers)){error="Invalid auxiliary pool state";return false;}
    for(const auto&[n,o]:images.objects()){(void)n;if(!inert_text(o.diagnostic,512)){error="Invalid Image metadata";return false;}}
    for(const auto&[n,o]:plugins.objects()){(void)n;if(!inert_text(o.diagnostic,512)){error="Invalid Plug-in metadata";return false;}}
    std::ostringstream header;header.imbue(std::locale::classic());header<<std::setprecision(std::numeric_limits<double>::max_digits10);
    const auto&t=pools.native_timers;
    header<<"AUXILIARY_POOLS 2 "<<images.pool_complete()<<' '<<images.selected()<<' '<<images.objects().size()<<' '<<plugins.complete()<<' '<<plugins.selected()<<' '<<plugins.objects().size()<<' '<<static_cast<int>(t.state)<<' '<<t.objects.size()<<' '<<std::quoted(t.diagnostic)<<'\n';out<<header.str();
    for(const auto&[n,o]:images.objects()){
        std::ostringstream r;r.imbue(std::locale::classic());const auto bytes=o.asset?o.asset->encoded_png.size():0;
        r<<"image "<<n<<' '<<o.native<<' '<<std::quoted(o.name)<<' '<<std::quoted(o.diagnostic)<<' '<<bytes<<' '<<o.locked<<'\n';out<<r.str();if(o.asset)encode(out,o.asset->encoded_png);if(!out){error="Image write failed";return false;}
    }
    for(const auto&[n,o]:plugins.objects()){
        std::ostringstream r;r.imbue(std::locale::classic());const auto bytes=o.source?o.source->size():0;
        r<<"plugin "<<n<<' '<<o.native<<' '<<o.locked<<' '<<std::quoted(o.name)<<' '<<std::quoted(o.diagnostic)<<' '<<bytes<<'\n';out<<r.str();if(o.source)encode(out,std::as_bytes(std::span<const char>(o.source->data(),o.source->size())));if(!out){error="Plug-in write failed";return false;}
    }
    for(const auto&[n,o]:t.objects){
        std::ostringstream r;r.imbue(std::locale::classic());r<<std::setprecision(std::numeric_limits<double>::max_digits10);
        r<<"nativetimer "<<n<<' '<<std::quoted(o.name)<<' '<<o.factory_stopwatch<<' '<<std::quoted(o.diagnostic)<<' '<<o.settings.has_value()<<' '<<(o.settings?o.settings->countdown:false)<<' '<<(o.settings?o.settings->when_restarting_reset:false)<<' '<<(o.settings?o.settings->countdown_time:0.0)<<' '<<o.scalars.has_value();
        if(o.scalars){r<<' '<<o.scalars->native_version<<' '<<o.scalars->form_marker<<' '<<o.scalars->before_name.size();for(auto v:o.scalars->before_name)r<<' '<<v;for(auto v:o.scalars->after_name)r<<' '<<v;}r<<'\n';out<<r.str();
    }
    out<<"END_AUXILIARY_POOLS\n";if(!out){error="Auxiliary pools write failed";return false;}return true;
}
bool read_auxiliary_pools(std::istream& in,AuxiliaryPools& pools,std::string& error){std::istringstream r;if(!row(in,r)){error="Invalid auxiliary header";return false;}return read_auxiliary_pools_after_header(in,r.str(),pools,error);}
bool read_auxiliary_pools_after_header(std::istream& in,const std::string& header,AuxiliaryPools& pools,std::string& error){
    auto fail=[&](std::string s){error=std::move(s);return false;};std::istringstream r(header);r.imbue(std::locale::classic());std::string tag;int version=0,state=0;bool ic=false,pc=false;unsigned is=0,ps=0;std::size_t ni=0,np=0,nt=0;AuxiliaryPools candidate;
    if(header.size()>max_line||!(r>>tag>>version>>ic>>is>>ni>>pc>>ps>>np>>state>>nt>>std::quoted(candidate.native_timers.diagnostic))||tag!="AUXILIARY_POOLS"||(version!=1&&version!=2)||ni>ImagePoolStore::max_objects||np>PluginPoolStore::max_slots||state<0||state>3||nt>9999||!done(r))return fail("Invalid auxiliary header");
    std::map<unsigned,ImagePoolObject> images;std::size_t image_used=0;std::vector<std::byte> bytes;
    for(std::size_t i=0;i<ni;++i){ImagePoolObject o;std::size_t n=0;if(!row(in,r)||!(r>>tag>>o.slot>>o.native>>std::quoted(o.name)>>std::quoted(o.diagnostic)>>n)||(version==2&&!(r>>o.locked))||tag!="image"||!inert_text(o.diagnostic,512)||n>kImageMaxEncoded||n>kImagePoolMaxBytes-image_used||!done(r)||images.count(o.slot))return fail("Invalid Image record");
        if(n){if(!decode(in,n,bytes))return fail("Malformed Image bytes");auto d=decode_image_png(bytes);if(!d.asset||d.asset->memory_bytes()>kImagePoolMaxBytes-image_used)return fail("Image PNG invalid or pool budget exceeded");image_used+=d.asset->memory_bytes();o.asset=std::move(d.asset);}images.emplace(o.slot,std::move(o));
    }
    auto ir=candidate.images.restore(std::move(images),ic,is);if(!ir.ok)return fail(ir.message);
    std::map<unsigned,PluginPoolObject> plugins;std::size_t plugin_used=0;
    for(std::size_t i=0;i<np;++i){PluginPoolObject o;std::size_t n=0;if(!row(in,r)||!(r>>tag>>o.slot>>o.native>>o.locked>>std::quoted(o.name)>>std::quoted(o.diagnostic)>>n)||tag!="plugin"||!inert_text(o.diagnostic,512)||n>PluginPoolStore::max_source||n>PluginPoolStore::max_pool_bytes-plugin_used||!done(r)||plugins.count(o.slot))return fail("Invalid Plug-in record");
        if(n){if(o.native||o.locked||!decode(in,n,bytes))return fail("Malformed or disallowed Plug-in text");o.source=std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size());plugin_used+=n;}plugins.emplace(o.slot,std::move(o));
    }
    auto pr=candidate.plugins.restore(std::move(plugins),pc,ps);if(!pr.ok)return fail(pr.message);
    auto&t=candidate.native_timers;t.state=static_cast<NativeTimerInventory::State>(state);
    for(std::size_t i=0;i<nt;++i){NativeTimerObject o;bool known=false,scalar=false;NativeTimerSettings settings;
        if(!row(in,r)||!(r>>tag>>o.slot>>std::quoted(o.name)>>o.factory_stopwatch>>std::quoted(o.diagnostic)>>known>>settings.countdown>>settings.when_restarting_reset>>settings.countdown_time>>scalar)||tag!="nativetimer"||t.objects.count(o.slot))return fail("Invalid native Timer record");
        if(known)o.settings=settings;else if(settings.countdown||settings.when_restarting_reset||settings.countdown_time!=0.0)return fail("Unverified Timer settings present");
        if(scalar){NativeTimerScalars scalars;std::size_t n=0;if(!(r>>scalars.native_version>>scalars.form_marker>>n)||(n!=16&&n!=20))return fail("Invalid native Timer scalar framing");scalars.before_name.resize(n);for(auto&v:scalars.before_name)if(!(r>>v))return fail("Truncated native Timer prefix");for(auto&v:scalars.after_name)if(!(r>>v))return fail("Truncated native Timer tail");o.scalars=std::move(scalars);}
        if(!done(r)||!valid_native_timer_object(o))return fail("Unverified native Timer metadata");
        if(o.supported())++t.known;else ++t.unavailable;t.objects.emplace(o.slot,std::move(o));
    }
    if(!timer_ok(t)||!row(in,r)||!(r>>tag)||tag!="END_AUXILIARY_POOLS"||!done(r))return fail("Invalid auxiliary pool endpoint");
    pools=std::move(candidate);return true;
}
} // namespace gma2port

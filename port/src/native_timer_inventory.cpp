#include "gma2port/native_timer_inventory.hpp"
#include "gma2port/native_executor_import.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>
namespace gma2port {
namespace {
constexpr std::uint32_t modern=0x03093f0b,old=0x03093c26;
constexpr std::array<std::uint32_t,16> factory_header{0,0,36,1,0,0,2,1,2,0,1092616192U,0,0,0,0,0};
constexpr std::array<std::uint32_t,9> fixed_tail{20,0,0,0xffffffffU,0,0,0,0,0};
bool label_ok(const std::string& n){return n.size()<=128&&std::none_of(n.begin(),n.end(),[](unsigned char c){return c<32||c==127;});}
bool tail_ok(const NativeTimerScalars& s){for(std::size_t k=0;k<fixed_tail.size();++k)if(k==5?s.after_name[k]==0:s.after_name[k]!=fixed_tail[k])return false;return true;}
bool factory_ok(const NativeTimerObject& o){return o.slot==1&&o.name=="Stopwatch"&&o.scalars&&o.scalars->before_name.size()==factory_header.size()&&std::equal(factory_header.begin(),factory_header.end(),o.scalars->before_name.begin())&&tail_ok(*o.scalars);}
std::optional<NativeTimerSettings> countdown(const NativeTimerObject& o){
    if(o.slot<2||o.name.empty()||!o.scalars)return {};
    const auto& s=*o.scalars;
    // Controlled original 3.9.63.11 custom Timer3: extended header has
    // marker+12==10 and exact LP at +104, fixed 36 block at+48. Mode=0,
    // Continue, 1/100 Seconds, Not Linked, no alerts; other variants are
    // retained but not executable. No raw action, callback, or link runs.
    if(s.native_version!=modern||s.form_marker!=10||s.before_name.size()!=20||!tail_ok(s))return {};
    constexpr std::array<std::uint32_t,14> fields{36,0,0,0,2,1,0,0,0,0,0,0,0,0};
    for(std::size_t k=0;k<fields.size();++k)if(k!=8&&s.before_name[k+6]!=fields[k])return {};
    const auto seconds=std::bit_cast<float>(s.before_name[14]);
    if(!std::isfinite(seconds)||seconds<.01f||seconds>86399.99f)return {};
    const auto centis=std::round(static_cast<double>(seconds)*100.0);
    // Native value is f32, the UI resolution independently measured 1/100s.
    // Round only floating-point quantization within one f32 spacing.
    const auto distance=std::abs(static_cast<double>(seconds)-centis/100.0);
    const auto spacing=static_cast<double>(std::nextafter(seconds,std::numeric_limits<float>::infinity()))-seconds;
    if(distance>std::max(1e-8,spacing)||centis<1||centis>8639999)return {};
    return NativeTimerSettings{true,false,centis/100.0};
}
}
bool valid_native_timer_object(const NativeTimerObject& o){
    if(o.slot==0||o.slot>9999||!label_ok(o.name)||o.diagnostic.size()>512||std::any_of(o.diagnostic.begin(),o.diagnostic.end(),[](unsigned char c){return c<32||c==127;}))return false;
    if(o.scalars&&((o.scalars->native_version!=old&&o.scalars->native_version!=modern)||(o.scalars->before_name.size()!=16&&o.scalars->before_name.size()!=20)))return false;
    if(o.factory_stopwatch&&(!factory_ok(o)||o.settings))return false;
    if(o.settings&&countdown(o)!=o.settings)return false;
    return true;
}
NativeTimerInventory decode_native_timer_inventory(const gma2::Container& source){
    using namespace native_executor_detail;
    NativeTimerInventory out;
    try{
        const auto roots=gma2::index_show_roots(source);
        const Record* root=nullptr;
        for(const auto& r:roots)if(r.class_id==296){if(root){out.state=NativeTimerInventory::State::Corrupt;out.diagnostic="Duplicate native Timer pool";return out;}root=&r;}
        if(!root)return out;
        const auto v=gma2::parse_header(source.bytes);const auto version=(static_cast<std::uint32_t>(v.major)<<24u)|(static_cast<std::uint32_t>(v.minor)<<16u)|(static_cast<std::uint32_t>(v.patch)<<8u)|v.build;
        if(v.legacy_encoding||(version!=old&&version!=modern)){out.state=NativeTimerInventory::State::Unsupported;out.diagnostic="Unverified native Timer version";return out;}
        Reader rd(source);
        if(!rd.is(*root,24,36)){out.state=NativeTimerInventory::State::Unsupported;out.diagnostic="Native Timer pool prefix unavailable";return out;}
        const auto records=rd.children(*root,88,297,9999);
        if(!records){out.state=NativeTimerInventory::State::Corrupt;out.diagnostic="Invalid native Timer slots";return out;}
        for(std::size_t i=0;i<records->size();++i){
            const auto& q=(*records)[i];if(!q.class_id)continue;
            NativeTimerObject o;o.slot=static_cast<unsigned>(i+1);o.diagnostic="Native Timer settings unavailable";
            // Exactly two controlled LP locations; reject records that admit
            // both, rather than choosing an ambiguous layout. Stock framing
            // is independently corroborated old; extended custom only modern.
            std::optional<std::size_t> at;
            for(const auto lp:{std::size_t{88},std::size_t{104}}){
                if(lp==104&&(version!=modern||!rd.is(q,12,10)))continue;
                const auto n=rd.name(q,lp);if(!n||!rd.is(q,lp-56,36))continue;
                const auto end=lp+4+n->size();if(rd.size(q)!=end+36||!rd.is(q,end,20))continue;
                if(at){at.reset();break;}at=lp;
            }
            if(at){
                o.name=*rd.name(q,*at);const auto after=*at+4+o.name.size();NativeTimerScalars scalars;scalars.native_version=version;scalars.form_marker=rd.field(q,12).value_or(0);
                for(std::size_t k=24;k<*at;k+=4)scalars.before_name.push_back(*rd.field(q,k));
                for(std::size_t k=0;k<9;++k)scalars.after_name[k]=*rd.field(q,after+4*k);
                o.scalars=std::move(scalars);o.factory_stopwatch=factory_ok(o);o.settings=countdown(o);
                if(o.supported())o.diagnostic.clear();
            }
            if(o.supported())++out.known;else ++out.unavailable;
            out.objects.emplace(o.slot,std::move(o));
        }
        out.state=NativeTimerInventory::State::Ok;
        if(out.unavailable)out.diagnostic="Some native Timer settings are unavailable; exact slots retained";
        return out;
    }catch(const std::exception&){out.objects.clear();out.known=out.unavailable=0;out.state=NativeTimerInventory::State::Corrupt;out.diagnostic="Unreadable native Timer pool";return out;}
}
} // namespace gma2port

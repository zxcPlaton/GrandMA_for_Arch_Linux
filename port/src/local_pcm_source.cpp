#include "gma2port/local_pcm_source.hpp"
#include <bit>
#include <algorithm>
#include <cmath>
#include <fstream>
namespace gma2port {
namespace {
constexpr std::size_t max_file=32*1024*1024;
std::uint32_t le(std::span<const std::byte> bytes,std::size_t p,unsigned n){std::uint32_t v=0;for(unsigned i=0;i<n;++i)v|=std::to_integer<std::uint32_t>(bytes[p+i])<<(i*8);return v;}
bool tag(std::span<const std::byte> bytes,std::size_t p,const char* s){return p+4<=bytes.size()&&std::to_integer<char>(bytes[p])==s[0]&&std::to_integer<char>(bytes[p+1])==s[1]&&std::to_integer<char>(bytes[p+2])==s[2]&&std::to_integer<char>(bytes[p+3])==s[3];}
bool valid(const LocalPcmData& d){return d.rate>=8000&&d.rate<=192000&&(d.channels==1||d.channels==2)&&!d.samples.empty()&&d.samples.size()%d.channels==0&&d.samples.size()<=max_file/sizeof(float)&&std::none_of(d.samples.begin(),d.samples.end(),[](float v){return !std::isfinite(v)||std::abs(v)>1.f;});}
}
LocalPcmDecode decode_local_pcm_wav(std::span<const std::byte> b){
    auto fail=[](std::string m){return LocalPcmDecode{{},std::move(m)};};
    if(b.size()<12||b.size()>max_file||!tag(b,0,"RIFF")||!tag(b,8,"WAVE")||le(b,4,4)!=b.size()-8)return fail("Unsupported or truncated local WAV container");
    unsigned format=0,channels=0,rate=0,bits=0,align=0;std::size_t data_pos=0,data_len=0;bool fmt=false,data=false;
    for(std::size_t p=12;p<b.size();){if(b.size()-p<8)return fail("Truncated WAV chunk");const auto n=static_cast<std::size_t>(le(b,p+4,4));const auto start=p+8;if(n>b.size()-start||n+(n&1)>b.size()-start)return fail("WAV chunk exceeds file");
        if(tag(b,p,"fmt ")){if(fmt||n<16)return fail("Invalid PCM format chunk");fmt=true;format=le(b,start,2);channels=le(b,start+2,2);rate=le(b,start+4,4);const auto byte_rate=le(b,start+8,4);align=le(b,start+12,2);bits=le(b,start+14,2);if((format!=1&&format!=3)||(channels!=1&&channels!=2)||rate<8000||rate>192000||(format==1&&(bits!=8&&bits!=16&&bits!=24&&bits!=32))||(format==3&&bits!=32)||align!=channels*(bits/8)||byte_rate!=rate*align)return fail("Only bounded mono/stereo PCM WAV is supported");}
        else if(tag(b,p,"data")){if(data||!n)return fail("Invalid or multiple PCM data chunks");data=true;data_pos=start;data_len=n;}
        p=start+n+(n&1);
    }
    if(!fmt||!data||!align||data_len%align)return fail("Incomplete PCM WAV data");
    const auto width=bits/8;const auto samples=data_len/width;if(samples>max_file/sizeof(float))return fail("Decoded PCM exceeds analysis limit");
    LocalPcmData d;d.rate=rate;d.channels=channels;d.samples.reserve(samples);
    for(std::size_t i=0;i<samples;++i){const auto raw=le(b,data_pos+i*width,width);float value=0;if(format==3)value=std::bit_cast<float>(raw);else if(bits==8)value=static_cast<float>((static_cast<int>(raw)-128)/128.);else if(bits==16)value=static_cast<float>(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(raw))/32768.);else if(bits==24){const auto signed_raw=(raw&0x800000u)?static_cast<std::int32_t>(raw)-16777216:static_cast<std::int32_t>(raw);value=static_cast<float>(signed_raw/8388608.);}else value=static_cast<float>(std::bit_cast<std::int32_t>(raw)/2147483648.);if(!std::isfinite(value)||std::abs(value)>1.f)return fail("Invalid non-finite/out-of-range PCM sample");d.samples.push_back(value);}
    return {std::move(d),{}};
}
SoundInputResult LocalPcmSource::configure(LocalPcmData d,std::string name,SoundInputModel&m){if(!valid(d))return {false,"Invalid local PCM source"};auto r=m.configure(std::move(name),d.rate,d.channels);if(!r.ok)return r;data_=std::move(d);next_frame_=0;fraction_=0;running_=false;return {true,"Local WAV analysis source ready (no audio playback)"};}
SoundInputResult LocalPcmSource::open(const std::filesystem::path& path,SoundInputModel&m){std::error_code e;if(path.empty()||!std::filesystem::is_regular_file(path,e)||e)return {false,"Choose an explicit local WAV file"};const auto size=std::filesystem::file_size(path,e);if(e||!size||size>max_file)return {false,"Local WAV exceeds analysis size limit"};std::ifstream in(path,std::ios::binary);if(!in)return {false,"Cannot read chosen WAV"};std::vector<std::byte> bytes(static_cast<std::size_t>(size));if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size))||in.peek()!=std::char_traits<char>::eof())return {false,"Chosen WAV changed or unreadable"};auto r=decode_local_pcm_wav(bytes);if(!r.data)return {false,r.diagnostic};return configure(std::move(*r.data),path.filename().string(),m);}
SoundInputResult LocalPcmSource::start(){if(data_.samples.empty())return {false,"No local WAV selected"};if(next_frame_>=data_.samples.size()/data_.channels)next_frame_=0;fraction_=0;running_=true;return {true,"Local WAV analysis running"};}
void LocalPcmSource::stop(SoundInputModel&m){running_=false;fraction_=0;m.stop();}
SoundInputResult LocalPcmSource::advance(double delta,SoundInputModel&m){if(!running_)return {true,{}};if(!std::isfinite(delta)||delta<0||delta>2){stop(m);return {false,"Local PCM analysis paused on clock discontinuity"};}const double requested=delta*data_.rate+fraction_;const auto n=static_cast<std::size_t>(std::floor(requested));fraction_=requested-static_cast<double>(n);const auto left=data_.samples.size()/data_.channels-next_frame_;const auto frames=std::min(n,left);if(!frames)return {true,{}};const auto start=next_frame_*data_.channels;auto r=m.submit_pcm(std::span<const float>(data_.samples).subspan(start,frames*data_.channels));if(!r.ok){stop(m);return r;}next_frame_+=frames;if(next_frame_>=data_.samples.size()/data_.channels){running_=false;m.stop();}return {true,running_?"":"Local WAV analysis completed"};}
}

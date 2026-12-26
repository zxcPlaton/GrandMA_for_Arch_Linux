#include "gma2port/sound_input_window.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace gma2port {
namespace {
SoundInputResult ok(std::string m){return {true,std::move(m)};}
SoundInputResult fail(std::string m){return {false,std::move(m)};}
bool percent(double v){return std::isfinite(v)&&v>=0&&v<=1;}
std::optional<double> tempo(const std::vector<double>& intervals){if(intervals.size()<3)return {};auto sorted=intervals;std::sort(sorted.begin(),sorted.end());double middle=sorted[sorted.size()/2];if(middle<.25||middle>2)return {};for(double d:sorted)if(std::abs(d-middle)>.18*middle)return {};return 60./middle;}
void push(std::vector<double>& v,double value){if(v.size()>=6)v.erase(v.begin());v.push_back(value);}
void box(Surface&s,const Theme&t,Rect r,std::string text={}){if(r.empty())return;s.fill_rect(r.x,r.y,r.w,r.h,t.well);s.frame_rect(r.x,r.y,r.w,r.h,t.frame);while(!text.empty()&&stroke_text_width(text,10)>r.w-8)text.pop_back();if(r.h>=14)s.stroke_text_line(r.x+4,r.y+4,text,t.text,10);}
}
SoundInputResult SoundInputModel::configure(std::string source,unsigned rate,unsigned channels){
    if(source.empty()||source.size()>128||rate<8000||rate>192000||(channels!=1&&channels!=2)||std::any_of(source.begin(),source.end(),[](unsigned char c){return c<32||c==127;}))return fail("Invalid explicit PCM source");
    source_name_=std::move(source);rate_=rate;channels_=channels;source_state_=SoundSourceState::Stopped;sample_count_=envelope_count_=0;envelope_sum_=baseline_=0;last_onset_=-100;rms_={};peak_={};spectrum_={};waveform_.clear();audio_intervals_.clear();detected_bpm_.reset();return ok("Local PCM source configured (no automatic capture)");
}
void SoundInputModel::stop(){source_state_=rate_?SoundSourceState::Stopped:SoundSourceState::Unavailable;rms_={};peak_={};waveform_.clear();spectrum_={};detected_bpm_.reset();audio_intervals_.clear();baseline_=envelope_sum_=0;envelope_count_=0;last_onset_=-100;}
SoundInputResult SoundInputModel::set_gain(double v){if(!percent(v))return fail("Invalid local input gain");gain_=v;return ok("Local input gain changed");}
SoundInputResult SoundInputModel::set_smoothing(double v){if(!percent(v))return fail("Invalid local meter smoothing");smoothing_=v;return ok("Local meter smoothing changed");}
void SoundInputModel::envelope(double level,double time){
    baseline_=.98*baseline_+.02*level;
    // Measured pulse onsets, not invented BPM. A quiet or irregular source
    // yields no stable estimate. Remain refractory for a quarter second.
    if(level>std::max(.03,baseline_*2.0)&&time-last_onset_>=.25){
        const double delta=time-last_onset_;if(delta>=.25&&delta<=2.)push(audio_intervals_,delta);else audio_intervals_.clear();
        last_onset_=time;detected_bpm_=tempo(audio_intervals_);
    }else if(time-last_onset_>2.5){audio_intervals_.clear();detected_bpm_.reset();}
}
SoundInputResult SoundInputModel::submit_pcm(std::span<const float> samples){
    if(!rate_||!channels_||samples.empty()||samples.size()%channels_||samples.size()>static_cast<std::size_t>(rate_)*channels_*4)return fail("No valid PCM provider block");
    if(std::any_of(samples.begin(),samples.end(),[](float v){return !std::isfinite(v)||std::abs(v)>1.f;}))return fail("Invalid PCM samples");
    std::array<double,2> energy{},peaks{};const auto frames=samples.size()/channels_;const auto frame_size=std::max(1u,rate_/100);
    const auto kept=std::min<std::size_t>(frames,512);if(waveform_.size()+kept>512)waveform_.erase(waveform_.begin(),waveform_.begin()+static_cast<std::ptrdiff_t>(waveform_.size()+kept-512));
    for(std::size_t i=0;i<frames;++i){double mono=0;for(unsigned c=0;c<channels_;++c){double x=samples[i*channels_+c]*gain_;energy[c]+=x*x;peaks[c]=std::max(peaks[c],std::abs(x));mono+=x/static_cast<double>(channels_);}if(i>=frames-kept)waveform_.push_back(static_cast<float>(mono));++sample_count_;envelope_sum_+=mono*mono;if(++envelope_count_>=frame_size){envelope(std::sqrt(envelope_sum_/static_cast<double>(envelope_count_)),static_cast<double>(sample_count_)/rate_);envelope_count_=0;envelope_sum_=0;}}
    for(unsigned c=0;c<channels_;++c){rms_[c]=smoothing_*rms_[c]+(1-smoothing_)*std::sqrt(energy[c]/static_cast<double>(frames));peak_[c]=peaks[c];}if(channels_==1){rms_[1]=0;peak_[1]=0;}
    spectrum_={};if(waveform_.size()>=2){const auto n=waveform_.size();for(std::size_t k=0;k<spectrum_.size();++k){double real=0,imag=0;const double bin=static_cast<double>(k+1);for(std::size_t j=0;j<n;++j){const double phase=2*std::numbers::pi*static_cast<double>(j)/static_cast<double>(n);const double v=waveform_[j]*(.5-.5*std::cos(phase));real+=v*std::cos(bin*phase);imag-=v*std::sin(bin*phase);}spectrum_[k]=std::clamp(4*std::hypot(real,imag)/static_cast<double>(n),0.,1.);}}
    source_state_=SoundSourceState::Receiving;return ok("Actual PCM sample block received");
}
SoundInputResult SoundInputModel::tap(double t){if(!std::isfinite(t)||t<0)return fail("Invalid monotonic tap time");if(last_tap_){const auto dt=t-*last_tap_;if(dt<=0)return fail("Tap time must increase");if(dt<.25||dt>2.)tap_intervals_.clear();else push(tap_intervals_,dt);}last_tap_=t;manual_bpm_=tempo(tap_intervals_);tempo_scale_=1;return ok(manual_bpm_?"Local manual tempo learned":"Tap a steady pulse");}
std::optional<double> SoundInputModel::effective_bpm()const{auto b=manual_bpm_?manual_bpm_:detected_bpm_;if(!b)return {};return *b*tempo_scale_;}
SoundInputResult SoundInputModel::adjust_tempo(int direction){if(direction!=1&&direction!=-1)return fail("Invalid tempo adjustment");if(!effective_bpm())return fail("No measured or learned tempo");const auto value=tempo_scale_*(direction>0?2.:.5);if(value<.125||value>8.)return fail("Local tempo adjustment limit");tempo_scale_=value;return ok("Local tempo multiplier changed");}
SoundInputLayout sound_input_layout(Rect r){SoundInputLayout l;l.pane=r;if(r.w<70||r.h<75)return l;const int h=std::max(15,std::min(25,r.h/8));l.title={r.x,r.y,r.w,h};l.source={r.x,r.y+h,r.w,h};l.source_open={r.x,r.y+h,r.w/3,h};l.source_run={r.x+r.w/3,r.y+h,r.w/4,h};l.source_status={l.source_run.x+l.source_run.w,r.y+h,r.w-r.w/3-r.w/4,h};const int top=r.y+2*h;const int graph=std::max(1,r.h-4*h);l.wave={r.x,top,r.w/2,graph};l.spectrum={r.x+r.w/2,top,r.w-r.w/2,graph};const int base=top+graph;const int w=r.w/4;l.meters={r.x,base,w,h};l.gain={r.x+w,base,w,h};l.smoothing={r.x+2*w,base,w,h};l.bpm={r.x+3*w,base,r.w-3*w,h};l.half={r.x,base+h,w,h};l.learn={r.x+w,base+h,2*w,h};l.double_speed={r.x+3*w,base+h,r.w-3*w,h};return l;}
void render_sound_input_window(Surface&s,const Theme&t,Rect body,const SoundInputModel&m){
    const auto l=sound_input_layout(body);box(s,t,l.pane);box(s,t,l.title,"Sound Input");
    const char* status=m.source_state()==SoundSourceState::Unavailable?"No authorized PCM provider configured":m.source_state()==SoundSourceState::Stopped?"Source configured; no PCM received":"Receiving local PCM";box(s,t,l.source_open,"Open WAV");box(s,t,l.source_run,m.source_state()==SoundSourceState::Receiving?"Stop":"Start");box(s,t,l.source_status,status);box(s,t,l.wave);box(s,t,l.spectrum);
    if(!l.wave.empty()&&m.waveform().size()>1){const auto& data=m.waveform();int ox=l.wave.x,oy=l.wave.y+l.wave.h/2;for(std::size_t i=0;i<data.size();++i){int x=l.wave.x+static_cast<int>(i*static_cast<std::size_t>(l.wave.w-1)/(data.size()-1));int y=l.wave.y+l.wave.h/2-static_cast<int>(std::lround(data[i]*(l.wave.h/2-1)));if(i)s.thick_line(static_cast<float>(ox),static_cast<float>(oy),static_cast<float>(x),static_cast<float>(y),1.f,t.ok);ox=x;oy=y;}}
    if(!l.spectrum.empty())for(std::size_t k=0;k<m.spectrum().size();++k){int x=l.spectrum.x+static_cast<int>(k*static_cast<std::size_t>(l.spectrum.w)/32);int next=l.spectrum.x+static_cast<int>((k+1)*static_cast<std::size_t>(l.spectrum.w)/32);const int h=static_cast<int>(m.spectrum()[k]*(l.spectrum.h-2));if(h>0)s.fill_rect(x,l.spectrum.y+l.spectrum.h-h-1,std::max(1,next-x-1),h,t.accent);}
    box(s,t,l.meters,"RMS "+std::to_string(static_cast<int>(m.rms()[0]*100))+"%");box(s,t,l.gain,"Snd In "+std::to_string(static_cast<int>(m.gain()*100))+"%");box(s,t,l.smoothing,"Local fade "+std::to_string(static_cast<int>(m.smoothing()*100))+"%");box(s,t,l.bpm,m.effective_bpm()?"BPM "+std::to_string(static_cast<int>(std::lround(*m.effective_bpm()))):"BPM ---");box(s,t,l.half,"HS");box(s,t,l.learn,"Learn (local tap)");box(s,t,l.double_speed,"DS");
}
SoundInputAction sound_input_click(SoundInputModel&m,Rect r,int x,int y,int button,double now){if(!r.contains(x,y))return {};if(button!=1&&button!=4&&button!=5)return {true,false,"Unsupported local Sound Input action"};const auto l=sound_input_layout(r);SoundInputResult result=ok("");
    if(l.gain.contains(x,y))result=m.set_gain(button==1?std::clamp(static_cast<double>(x-l.gain.x)/std::max(1,l.gain.w-1),0.,1.):std::clamp(m.gain()+(button==4?.05:-.05),0.,1.));
    else if(l.smoothing.contains(x,y))result=m.set_smoothing(button==1?std::clamp(static_cast<double>(x-l.smoothing.x)/std::max(1,l.smoothing.w-1),0.,1.):std::clamp(m.smoothing()+(button==4?.05:-.05),0.,1.));
    else if(button==1&&l.learn.contains(x,y))result=m.tap(now);else if(button==1&&l.half.contains(x,y))result=m.adjust_tempo(-1);else if(button==1&&l.double_speed.contains(x,y))result=m.adjust_tempo(1);
    else if(l.source.contains(x,y))result=fail("No implicit microphone access; configure a supported explicit PCM provider");
    return {true,result.ok,std::move(result.message)};
}
}

#pragma once
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>
namespace gma2port {
// No capture device is implicitly opened by a window. An explicitly
// configured authorized PCM provider supplies actual samples to this model.
// Local tap tempo is separate from measured audio tempo.
enum class SoundSourceState { Unavailable, Stopped, Receiving };
struct SoundInputResult {bool ok=false;std::string message;};
class SoundInputModel {
public:
    [[nodiscard]] SoundInputResult configure(std::string source,unsigned sample_rate,unsigned channels);
    void stop();
    [[nodiscard]] SoundInputResult submit_pcm(std::span<const float> interleaved);
    [[nodiscard]] SoundInputResult set_gain(double value);
    [[nodiscard]] SoundInputResult set_smoothing(double value);
    [[nodiscard]] SoundInputResult tap(double monotonic_seconds);
    [[nodiscard]] SoundInputResult adjust_tempo(int direction);
    [[nodiscard]] SoundSourceState source_state()const{return source_state_;}
    [[nodiscard]] const std::string& source_name()const{return source_name_;}
    [[nodiscard]] double gain()const{return gain_;}
    [[nodiscard]] double smoothing()const{return smoothing_;}
    [[nodiscard]] const std::array<double,2>& rms()const{return rms_;}
    [[nodiscard]] const std::array<double,2>& peak()const{return peak_;}
    [[nodiscard]] const std::array<double,32>& spectrum()const{return spectrum_;}
    [[nodiscard]] const std::vector<float>& waveform()const{return waveform_;}
    [[nodiscard]] std::optional<double> detected_bpm()const{return detected_bpm_;}
    [[nodiscard]] std::optional<double> manual_bpm()const{return manual_bpm_;}
    [[nodiscard]] std::optional<double> effective_bpm()const;
    [[nodiscard]] unsigned sample_rate()const{return rate_;}
private:
    void envelope(double level,double computed_time);
    SoundSourceState source_state_=SoundSourceState::Unavailable;
    std::string source_name_;
    unsigned rate_=0,channels_=0;
    std::size_t sample_count_=0,envelope_count_=0;
    double gain_=1,smoothing_=.2,envelope_sum_=0,baseline_=0,last_onset_=-100,tempo_scale_=1;
    std::array<double,2> rms_{},peak_{};
    std::array<double,32> spectrum_{};
    std::vector<float> waveform_;
    std::vector<double> audio_intervals_,tap_intervals_;
    std::optional<double> detected_bpm_,manual_bpm_,last_tap_;
};
struct SoundInputLayout {Rect pane,title,source,source_open,source_run,source_status,wave,spectrum,meters,gain,smoothing,bpm,half,learn,double_speed;};
[[nodiscard]] SoundInputLayout sound_input_layout(Rect body);
void render_sound_input_window(Surface&,const Theme&,Rect body,const SoundInputModel&);
struct SoundInputAction {bool consumed=false,ok=true;std::string message;};
[[nodiscard]] SoundInputAction sound_input_click(SoundInputModel&,Rect body,int x,int y,int button,double monotonic_seconds);
}

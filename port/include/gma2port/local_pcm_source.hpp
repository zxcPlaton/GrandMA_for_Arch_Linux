#pragma once
#include "gma2port/sound_input_window.hpp"
#include <filesystem>
namespace gma2port {
// Explicitly selected local WAV analysis source. Samples are never played to
// speakers or transmitted; no microphone, network or file auto-discovery.
struct LocalPcmData { unsigned rate=0,channels=0;std::vector<float> samples;};
struct LocalPcmDecode {std::optional<LocalPcmData> data;std::string diagnostic;};
[[nodiscard]] LocalPcmDecode decode_local_pcm_wav(std::span<const std::byte>);
class LocalPcmSource {
public:
    [[nodiscard]] SoundInputResult open(const std::filesystem::path& explicitly_chosen_wav,SoundInputModel&);
    [[nodiscard]] SoundInputResult configure(LocalPcmData,std::string name,SoundInputModel&);
    [[nodiscard]] SoundInputResult start();
    void stop(SoundInputModel&);
    [[nodiscard]] bool running()const{return running_;}
    [[nodiscard]] SoundInputResult advance(double delta_seconds,SoundInputModel&);
private:
    LocalPcmData data_;std::size_t next_frame_=0;double fraction_=0;bool running_=false;
};
}

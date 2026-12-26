#pragma once
#include <string>
#include <algorithm>
namespace gma2port {
enum class MonitorClockMode { System, Timecode, Timer };
enum class MonitorClockReadout { Digital24, Digital12, Analog, DateDMY, DateMDY };
enum class MonitorPlaybackTab { All, Sequence, Chaser, Effect, Macro, Timecode, Timer, Plugin };
enum class MonitorEffectMode { Observe, Release, Stomp, Off };
enum class MonitorSequenceLink { Selected, LastGo };

struct MonitorWindowSettings {
    MonitorClockMode clock_mode=MonitorClockMode::System;
    MonitorClockReadout clock_readout=MonitorClockReadout::Digital24;
    int clock_offset_minutes=0;
    int timer_number=0; // 0=Link Selected (predefined Stopwatch 1 when no timer selected)
    std::string clock_label;
    MonitorPlaybackTab playback_tab=MonitorPlaybackTab::All;
    bool my_playbacks=false,preview_playbacks=false,link_encoders=false,off_mode=false,show_info=false;
    int font_size=12;
    bool follow_selection=false,show_executor_effects=true,show_pool_effects=true;
    MonitorEffectMode effect_mode=MonitorEffectMode::Observe;
    MonitorSequenceLink sequence_link=MonitorSequenceLink::Selected;
    bool auto_scroll=true,show_empty=true;
    bool operator==(const MonitorWindowSettings&)const=default;
    [[nodiscard]] bool valid()const {
        return static_cast<int>(clock_mode)>=0&&static_cast<int>(clock_mode)<=2&&
            static_cast<int>(clock_readout)>=0&&static_cast<int>(clock_readout)<=4&&
            clock_offset_minutes>=-1439&&clock_offset_minutes<=1439&&timer_number>=0&&timer_number<=9999&&
            clock_label.size()<=128&&std::none_of(clock_label.begin(),clock_label.end(),[](unsigned char c){return c<32||c==127;})&&
            static_cast<int>(playback_tab)>=0&&static_cast<int>(playback_tab)<=7&&font_size>=10&&font_size<=22&&
            static_cast<int>(effect_mode)>=0&&static_cast<int>(effect_mode)<=3&&
            static_cast<int>(sequence_link)>=0&&static_cast<int>(sequence_link)<=1&&!(off_mode&&link_encoders);
    }
};

}

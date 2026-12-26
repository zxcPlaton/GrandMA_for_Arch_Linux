#pragma once
#include "gma2port/surface.hpp"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gma2port {
class Console;
enum class SystemWindowKind { DeskStatus, SystemMonitor, MessageCenter, Performance };
enum class SystemSeverity { Info, Warning, Error };
enum class SystemTimingLane { Tick, Screen1, Screen2, Screen3, Screen4, Screen5, Screen6 };
using SystemSteadyClock = std::chrono::steady_clock;

struct SystemMessage {
    std::uint64_t id=0;
    std::time_t timestamp=0;
    SystemSeverity severity=SystemSeverity::Info;
    std::string category,subcategory,sender,text;
};
struct SystemTimingSample {
    SystemTimingLane lane=SystemTimingLane::Tick;
    SystemSteadyClock::time_point ended;
    double elapsed_ms=0;
};
struct SystemDeskCounts {
    std::optional<std::size_t> assigned_executors,running_executors;
    std::size_t cues=0,sequences=0,active_sequences=0,fixtures=0,patched_dmx_slots=0;
    std::size_t active_effects=0,active_timers=0;
    bool operator==(const SystemDeskCounts&)const=default;
};
[[nodiscard]] SystemDeskCounts system_desk_counts(const Console&);

struct SystemResourceUsage {
    std::uint64_t total_bytes=0,available_bytes=0,used_bytes=0;
    bool operator==(const SystemResourceUsage&)const=default;
};
struct SystemStatusSnapshot {
    bool sampled=false;
    std::string app_version;
    SystemSteadyClock::time_point sampled_at;
    SystemDeskCounts counts;
    std::optional<SystemResourceUsage> memory,disk;
    std::optional<std::uint64_t> resident_bytes;
    // Process CPU time / elapsed wall time: 100% = one logical CPU,
    // not licensed realtime workload or machine-wide CPU percentage.
    std::optional<double> process_cpu_percent;
    std::optional<bool> output_enabled;
    std::optional<std::uint64_t> frames_sent;
};

// One local runtime source shared by every host. No disk reads on paint,
// no network discovery/requests, no native hardware/MA-Net estimates.
class SystemDiagnostics {
public:
    static constexpr std::size_t max_messages=512,max_message_bytes=4096,max_journal_bytes=512*1024,
                                 max_timings=2048;
    void record_message(SystemSeverity,std::string_view category,std::string_view subcategory,
                        std::string_view sender,std::string_view text,std::time_t wall=std::time(nullptr));
    void record_feedback(std::string_view command,std::string_view result,bool ok,
                         std::time_t wall=std::time(nullptr));
    void record_timing(SystemTimingLane,double elapsed_ms,
                       SystemSteadyClock::time_point ended=SystemSteadyClock::now());
    // Returns true only for a newly captured sample. Main must call it even
    // without an open status pane if diagnostics should retain continuous data.
    bool sample_status(const Console&,const std::filesystem::path& path,
                       std::optional<bool> output_enabled={},std::string_view app_version={},
                       SystemSteadyClock::time_point now=SystemSteadyClock::now());
    [[nodiscard]] const auto& messages()const{return messages_;}
    [[nodiscard]] const auto& timings()const{return timings_;}
    [[nodiscard]] const auto& status()const{return status_;}
    [[nodiscard]] std::uint64_t latest_message_id()const{return next_id_-1;}
    [[nodiscard]] std::size_t journal_bytes()const{return journal_bytes_;}
private:
    std::deque<SystemMessage> messages_;
    std::deque<SystemTimingSample> timings_;
    std::size_t journal_bytes_=0;
    std::uint64_t next_id_=1;
    SystemStatusSnapshot status_;
    std::optional<double> previous_cpu_seconds_;
};

// Filters are exact values from real entries; empty = Any. The UI can retain
// its filters through a named-view or own-profile round trip without saving
// private diagnostic text or stale process samples.
struct SystemWindowSettings {
    std::array<std::string,4> filters{}; // category, subcategory, type, sender
    bool performance_draw=false;
    bool operator==(const SystemWindowSettings&)const=default;
    [[nodiscard]] bool valid()const;
};
struct SystemWindowState {
    SystemWindowSettings settings;
    // scroll is rows from the tail. Sequence IDs are stable through journal eviction.
    std::size_t scroll=0,horizontal=0,detail_scroll=0,filter_scroll=0;
    std::uint64_t selected_id=0,seen_through=0;
    int open_filter=-1;
    bool paused=false;
    std::deque<SystemTimingSample> frozen_timings;
    SystemSteadyClock::time_point frozen_now{};
};
struct SystemPerformanceStats {
    std::size_t samples=0;
    double mean_ms=0,peak_ms=0,last_ms=0,busy_percentage=0;
};
[[nodiscard]] std::vector<const SystemMessage*> system_filtered_messages(const SystemDiagnostics&,
                                                    const SystemWindowSettings&);
[[nodiscard]] std::vector<std::string> system_filter_choices(const SystemDiagnostics&,
                                              const SystemWindowSettings&,std::size_t filter);
[[nodiscard]] std::optional<SystemPerformanceStats> system_performance_stats(
    const std::deque<SystemTimingSample>&,SystemTimingLane,SystemSteadyClock::time_point now);
struct SystemWindowLayout {
    Rect frame,title,options,body,status,table_header,rows,detail,scroll_up,scroll_down,
         scroll_track,horizontal_left,horizontal_right,horizontal_track,filter_menu,
         pause,mode;
    std::array<Rect,4> filters{};
    std::array<Rect,6> columns{};
    int font=12,row_height=20;
    [[nodiscard]] std::size_t visible_rows()const;
    [[nodiscard]] Rect row_rect(std::size_t row)const;
    [[nodiscard]] Rect filter_row_rect(std::size_t row)const;
};
[[nodiscard]] SystemWindowLayout system_window_layout(Rect frame,SystemWindowKind,
                                                       const SystemWindowState&);
void render_system_window(Surface&,const Theme&,Rect frame,SystemWindowKind,
                          const SystemDiagnostics&,const SystemWindowState&,
                          SystemSteadyClock::time_point now=SystemSteadyClock::now());
struct SystemWindowAction {
    bool consumed=false,ok=true;
    std::string message;
};
// Purely local UI interaction, never commands, playback, device IO or mutates telemetry.
SystemWindowAction system_window_click(const SystemDiagnostics&,SystemWindowState&,SystemWindowKind,
                                       Rect frame,int x,int y,int button,
                                       SystemSteadyClock::time_point now=SystemSteadyClock::now());
void system_window_cancel_transient(SystemWindowState&);
} // namespace gma2port

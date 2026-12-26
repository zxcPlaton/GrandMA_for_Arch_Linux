#pragma once
#include "gma2port/agenda_window.hpp"
#include "gma2port/media_preview.hpp"
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

namespace gma2port {
// Show-owned authored appointment definitions and local preview geometry.
// Providers, frame bytes, receipt times, live transports, input authorization
// and runtime clock advancement are deliberately absent. Native VPU mapping
// remains explicitly unknown, not an empty or reconstructed output mapping.
struct SavedAgendaMedia {
    std::optional<SavedAgenda> agenda;
    std::optional<SavedPixelPreview> pixel;
    bool native_pixel_mapping_unknown=false;
    bool operator==(const SavedAgendaMedia&)const=default;
};
enum class AgendaMediaRecordStatus {NotMine,Accepted,Rejected};
struct AgendaMediaRecords {
    bool seen=false;
    SavedAgendaMedia data;
    AgendaMediaRecordStatus read(std::string_view,std::string& error);
    [[nodiscard]] bool finish(std::string& error);
private:
    bool meta_seen_=false;
    AgendaRecords agenda_;
    PixelPreviewRecords pixel_;
};
bool write_agenda_media_records(std::ostream&,const SavedAgendaMedia&,std::string& error);

// A single show-owned state object for Console integration. All six hosts
// read the same model; only each window's UI settings differ. The dispatcher
// is supplied by the existing typed executor action route, never a script.
class AgendaMediaState {
public:
    [[nodiscard]] AgendaStore& agenda(){return agenda_;}
    [[nodiscard]] const AgendaStore& agenda()const{return agenda_;}
    [[nodiscard]] PixelMapperStore& pixel(){return pixel_;}
    [[nodiscard]] const PixelMapperStore& pixel()const{return pixel_;}
    [[nodiscard]] MediaFrameHub& frames(){return frames_;}
    [[nodiscard]] const MediaFrameHub& frames()const{return frames_;}
    [[nodiscard]] bool native_pixel_mapping_unknown()const{return native_pixel_mapping_unknown_;}
    [[nodiscard]] SavedAgendaMedia snapshot()const;
    MediaPreviewResult restore(const SavedAgendaMedia&);
    MediaPreviewResult install_native(const gma2::Container&);
    void mark_native_unavailable();
    void new_show();
    // An authored local change cannot be serialized back into a native
    // show by the existing cue-only writer. Empty means safe for this gate.
    [[nodiscard]] std::string native_save_error()const;
    // The host must call this with actual civil wall-clock observations
    // while armed, independently of window visibility. No catch-up.
    void observe(AgendaClock now,const AgendaStore::Dispatch& dispatch);
    // Explicit Test pointer action only; validates source remains a local
    // authored appointment at invocation, no unavailable native CMD.
    [[nodiscard]] AgendaResult test(unsigned slot,const AgendaStore::Dispatch& dispatch)const;
    [[nodiscard]] bool needs_tick()const{return agenda_.running();}
private:
    AgendaStore agenda_;
    PixelMapperStore pixel_;
    MediaFrameHub frames_;
    bool native_pixel_mapping_unknown_=false;
    std::optional<SavedAgendaMedia> native_baseline_;
};
} // namespace gma2port

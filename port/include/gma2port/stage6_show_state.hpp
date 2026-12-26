#pragma once
#include "gma2port/agenda_media_io.hpp"
#include "gma2port/auxiliary_pools_io.hpp"
#include "gma2port/channel_pages.hpp"
#include "gma2port/device_windows.hpp"
#include "gma2port/group_master.hpp"
#include "gma2port/master_window.hpp"
#include "gma2port/native_master_assignments.hpp"
#include "gma2port/sound_input_window.hpp"
#include <iosfwd>
#include <optional>
#include <string>
namespace gma2port {
// Persisted definitions and inert native availability metadata. No runtime
// device observations, provider frames, sound samples or running clock.
struct SavedStage6Show {
    AuxiliaryPools auxiliary;
    ChannelPageStore channel_pages;
    SavedAgendaMedia agenda_media;
    GroupMasterStore group_masters;
    NativeMasterAssignments native_masters;
    SpecialMasterInventory special_masters;
    // Differentiate an authored local factory from a native source whose
    // Timer pool is absent/unavailable. No synthetic native Stopwatch.
    bool local_factory_stopwatch=false;
    bool operator==(const SavedStage6Show&)const;
};
struct Stage6ShowResult {bool ok=false;std::string message;};
class Stage6ShowState {
public:
    Stage6ShowState();
    AuxiliaryPools auxiliary;
    ChannelPageStore channel_pages;
    AgendaMediaState agenda_media;
    GroupMasterStore group_masters;
    NativeMasterAssignments native_masters;
    SpecialMasterInventory special_masters;
    bool local_factory_stopwatch=true;
    DeviceSnapshotStore devices; // external runtime only
    SoundInputModel sound; // authorized PCM runtime only
    void new_show();
    [[nodiscard]] Stage6ShowResult install_native(const gma2::Container&,const PatchTable& freshly_loaded_patch);
    void mark_native_unavailable();
    [[nodiscard]] SavedStage6Show snapshot()const;
    [[nodiscard]] Stage6ShowResult restore(const SavedStage6Show&);
    [[nodiscard]] std::string native_save_error()const;
    [[nodiscard]] bool native_source()const{return native_baseline_.has_value();}
private:
    std::optional<SavedStage6Show> native_baseline_;
};
[[nodiscard]] bool write_stage6_show(std::ostream&,const SavedStage6Show&,std::string& error);
[[nodiscard]] bool read_stage6_show(std::istream&,SavedStage6Show&,std::string& error);
[[nodiscard]] bool read_stage6_show_after_header(std::istream&,const std::string& header,SavedStage6Show&,std::string& error);
} // namespace gma2port

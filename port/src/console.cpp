#include "gma2port/console.hpp"
#include "gma2port/timecode_console.hpp"
#include "gma2port/native_info_notes.hpp"
#include "gma2port/native_layouts.hpp"
#include "gma2port/artnet.hpp"
#include "gma2port/native_save.hpp"
#include "gma2port/native_executor_import.hpp"
#include "gma2port/show_save.hpp"
#include "gma2port/effect.hpp"
#include "gma2port/show_load.hpp"
#include "gma2port/fixture_profile.hpp"
#include "gma2port/discovery.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <charconv>
#include <sstream>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <type_traits>

namespace gma2port {

namespace {
std::string timer_seconds_text(double seconds) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f s", seconds < 0.0 ? 0.0 : seconds);
  return buf;
}
} // namespace

// Reconstruct the picture by cue order, not operator traversal history. A port
// Block cue contains a full look. Native block flags are not decoded, so native
// cues retain their measured delta semantics. Engine and sheets share this.
CuePicture tracked_picture(const std::vector<StoredCue>& cues, int sequence, int number) {
  std::vector<const StoredCue*> chain;
  for (const auto& c : cues)
    if (c.sequence == sequence && c.number <= number)
      chain.push_back(&c);
  std::sort(chain.begin(), chain.end(), [](const auto* a, const auto* b) {
    return a->number < b->number;
  });
  CuePicture picture;
  for (const auto* cue : chain) {
    if (cue->block)
      picture = {};
    for (const auto& [key, level] : cue->values)
      picture.values[key] = level;
    for (const auto& [key, level] : cue->channels)
      picture.channels[key] = level;
    for (const auto& [key, level] : cue->attributes)
      picture.attributes[key] = level;
  }
  return picture;
}

Console::Console(std::shared_ptr<OutputSink> output) : output_(std::move(output)) {
  // Timer 1 is the predefined stopwatch and is not editable (official Timer keyword help, 3.9).
  TimerState t;
  t.number = 1;
  t.name = "Stopwatch";
  timers_[1] = t;
  (void)restore_camera_forms({},{});
}

Console::Result Console::restore_timecode(const std::optional<TimecodeStore>& saved){
  TimecodeStore staged;
  if(saved){const auto r=staged.restore(saved->objects(),saved->native_pool_complete(),saved->selected(),saved->selected_slot());if(!r.ok)return {false,r.message};}
  timecode_store_=std::move(staged);native_timecode_baseline_.reset();native_timecode_complete_=false;
  timecode_now_.reset();timecode_fraction_=0;timecode_dispatching_=false;
  return {true,"Timecode pool restored stopped"};
}
void Console::mark_native_timecode_unavailable(){
  (void)timecode_store_.restore({},false);native_timecode_baseline_=timecode_store_.objects();native_timecode_complete_=false;
  timecode_now_.reset();timecode_fraction_=0;timecode_dispatching_=false;
}
void Console::install_native_timecode(const gma2::Container& data){
  const auto native=decode_native_timecode_pool(data);
  const bool complete=native.state==NativeTimecodePool::State::Ok;
  const auto r=timecode_store_.restore(native.objects,complete);
  if(!r.ok){mark_native_timecode_unavailable();return;}
  native_timecode_baseline_=timecode_store_.objects();native_timecode_complete_=complete;
  timecode_now_.reset();timecode_fraction_=0;timecode_dispatching_=false;
  std::fprintf(stderr,"native-timecode: state=%d objects=%zu complete=%d; native events not executed\n",static_cast<int>(native.state),native.objects.size(),complete?1:0);
}
bool Console::timecode_active()const{
  for(const auto&[id,o]:timecode_store_.objects()){(void)o;const auto*r=timecode_store_.runtime(id);if(r&&(r->transport==TimecodeTransport::Playing||r->transport==TimecodeTransport::Recording))return true;}
  for(unsigned n=1;n<=TimecodeStore::slot_count;++n)if(timecode_store_.clock(n)->generated)return true;
  return false;
}
void Console::record_timecode_event(const std::optional<TimecodeEvent>& event){
  if(timecode_dispatching_||!event)return;
  for(const auto&[id,o]:timecode_store_.objects()){(void)o;const auto*r=timecode_store_.runtime(id);if(r&&r->transport==TimecodeTransport::Recording){const auto written=timecode_store_.record_event(*event);if(!written.ok)std::fprintf(stderr,"timecode-record: %s\n",written.message.c_str());return;}}
}
void Console::record_timecode_fader(std::size_t index){
  if(executors_&&index<executors_->size())record_timecode_event(timecode_record_fader(*executors_,index,executors_->fader(index),true));
}
void Console::advance_timecode(double now,Programmer& programmer){
  if(!std::isfinite(now))return;
  if(!timecode_now_){timecode_now_=now;return;}
  const auto elapsed=now-*timecode_now_;timecode_now_=now;
  if(elapsed<=0||!timecode_active()){timecode_fraction_=0;return;}
  // Avoid firing a catch-up burst of physical actions after a suspended or
  // discontinuous local clock. Resume explicitly at operator discretion.
  if(elapsed>2.0){
    for(const auto&[id,o]:timecode_store_.objects()){(void)o;const auto*r=timecode_store_.runtime(id);if(r->transport==TimecodeTransport::Playing)(void)timecode_store_.pause(id);else if(r->transport==TimecodeTransport::Recording)(void)timecode_store_.stop(id);}
    for(unsigned n=1;n<=TimecodeStore::slot_count;++n)if(timecode_store_.clock(n)->generated)(void)timecode_store_.stop_clock(n);
    timecode_fraction_=0;last_message_="Local Timecode paused on clock discontinuity";std::fprintf(stderr,"timecode: clock discontinuity; playback paused\n");dirty_=true;return;
  }
  const double ticks=elapsed*100+timecode_fraction_;const auto whole=static_cast<std::int64_t>(std::floor(ticks));timecode_fraction_=ticks-static_cast<double>(whole);
  if(whole<=0)return;
  timecode_dispatching_=true;
  timecode_store_.advance(whole,[&](const TimecodeEvent& e){
    if(!executors_)return TimecodeResult{false,"Timecode has no executor bank"};
    const auto result=dispatch_timecode_event(*this,*executors_,programmer,e);
    std::fprintf(stderr,"timecode-event: page=%u executor=%u action=%d ok=%d\n",e.page,e.executor,static_cast<int>(e.action),result.ok?1:0);
    if(!result.ok)last_message_="Timecode stopped: "+result.message;
    return result;
  });
  timecode_dispatching_=false;
}
SavedCameraProfiles Console::snapshot_camera_profiles()const{
  SavedCameraProfiles saved;saved.active=camera_profile_;
  for(const auto& [id,p]:camera_profiles_)saved.profiles.emplace(id,SavedCameraPool{p.objects(),p.selected(),p.pool_complete()});
  return saved;
}
SavedFormPool Console::snapshot_form_pool()const{return {form_pool_.objects(),form_pool_.selected(),form_pool_.pool_complete()};}
std::map<int,StoredEffectCurve> Console::snapshot_effect_curves()const{
  std::map<int,StoredEffectCurve> out;
  for(const auto& e:effects_.effects()){
    int source=0;
    if(const auto old=effect_curve_provenance_.find(e.number);old!=effect_curve_provenance_.end()&&old->second==StoredEffectCurve{old->second.source_form,e.curve})source=old->second.source_form;
    out.emplace(e.number,StoredEffectCurve{source,e.curve});
  }
  return out;
}
Console::Result Console::restore_camera_forms(const std::optional<SavedCameraProfiles>& cameras,const std::optional<SavedFormPool>& forms){
  std::map<unsigned,CameraStore> staged;FormStore staged_forms;
  unsigned active=1;
  if(cameras){
    active=cameras->active;
    if(!active||!cameras->profiles.count(active))return {false,"Camera profile unavailable"};
    for(const auto& [id,p]:cameras->profiles){
      if(!id||id>1024)return {false,"Invalid Camera profile"};
      CameraStore c;auto r=c.replace(p.objects,p.selected,p.complete);if(!r.ok)return {false,r.message};staged.emplace(id,std::move(c));
    }
  }else{
    // Independent port-owned shows have no source camera selection yet.
    // Keep every stock camera available, but preserve Stage's initial fitted
    // virtual preview until the operator explicitly chooses a Camera card.
    // Native imports and saved camera profiles retain their actual selection.
    CameraStore c;auto r=c.replace(camera_factory_library(),0,true);if(!r.ok)return {false,r.message};staged.emplace(1,std::move(c));
  }
  auto r=forms?staged_forms.replace(forms->objects,forms->selected,forms->complete):staged_forms.replace(form_factory_library(),0,true);
  if(!r.ok)return {false,r.message};
  camera_profiles_=std::move(staged);camera_profile_=active;form_pool_=std::move(staged_forms);
  native_camera_baseline_.reset();native_form_baseline_.reset();
  return {true,"Camera and Form pools restored"};
}
CameraResult Console::set_camera_profile(unsigned id){
  if(!id||id>1024)return {false,"Camera profile unavailable"};
  if(!camera_profiles_.count(id)){
    // An absent source profile cannot inherit camera state from the other
    // profile. In a native session expose its incomplete pool explicitly.
    if(!native_camera_baseline_)return {false,"Camera User Profile unavailable"};
    CameraStore unknown;(void)unknown.replace({},0,false);camera_profiles_.emplace(id,std::move(unknown));
    native_camera_baseline_->profiles.emplace(id,SavedCameraPool{{},0,false});
    camera_profile_=id;return {false,"Camera User Profile data unavailable"};
  }
  camera_profile_=id;return {true,"Camera User Profile selected"};
}
Console::Result Console::apply_form_to_effect(int effect,int form){
  if(auto error=programming_access_guard(ProgrammingAccessRoute::FormEffectEdit);!error.empty())return {false,error};
  const auto r=form_pool_.apply_to_effect(effects_,effect,form,true);
  if(r.ok){if(const auto* e=effects_.find(effect))effect_curve_provenance_[effect]={form,e->curve};dirty_=true;last_message_=r.message;}
  return {r.ok,r.message};
}
void Console::mark_native_camera_forms_unavailable(){
  SavedCameraProfiles cameras{1,{{1,{{},0,false}}}};
  (void)restore_camera_forms(cameras,SavedFormPool{{},0,false});
  native_camera_baseline_=snapshot_camera_profiles();native_form_baseline_=snapshot_form_pool();
}
void Console::install_native_camera_forms(const gma2::Container& data,unsigned profile){
  auto cameras=decode_native_camera_profiles(data);auto forms=decode_native_forms(data);
  SavedCameraProfiles saved;
  for(auto& [id,p]:cameras.profiles)saved.profiles.emplace(id,SavedCameraPool{std::move(p.objects),p.selected,p.pool_complete});
  if(!profile||profile>1024)profile=1;
  if(!saved.profiles.count(profile)){
    // No original camera metadata available for this actual selected profile.
    saved.profiles.emplace(profile,SavedCameraPool{{},0,false});
  }
  saved.active=profile;
  const auto form_count=forms.objects.size();
  auto result=restore_camera_forms(saved,SavedFormPool{std::move(forms.objects),0,forms.pool_complete});
  if(!result.ok){mark_native_camera_forms_unavailable();return;}
  native_camera_baseline_=snapshot_camera_profiles();native_form_baseline_=snapshot_form_pool();
  std::fprintf(stderr,"native-camera: profiles=%zu active=%u complete=%d; native-forms: objects=%zu complete=%d approximated=%zu unavailable=%zu\n",
    camera_profiles_.size(),profile,cameras.complete?1:0,form_count,forms.pool_complete?1:0,forms.approximated,forms.unavailable);
}
void Console::new_show(Programmer& programmer) {
  Console fresh(output_);
  fresh.master_ = master_;
  fresh.set_programming_access_readiness(programming_access_readiness());
  fresh.executors_ = executors_;
  fresh.load_revision_ = load_revision_ + 1;
  // An empty path denotes a genuinely unsaved show, not a file named Untitled.show.
  programmer = Programmer{};
  if (executors_)
    executors_->new_show();
  *this = std::move(fresh);
  if (executors_) (void)select_executor_slot(0);
}

// Shared by both Load formats. A successful show change must release ALL previous
// programmer, playback, tester and timing contributions, not just the Programmer UI.
void Console::reset_show_playback(Programmer& programmer) {
  reset_programming_access_runtime();
  programmer.clear_all();
  programmer_values_.clear();
  channels_.clear();
  attributes_.clear();
  tester_.clear();
  tracked_.clear();
  tracked_channels_.clear();
  tracked_attrs_.clear();
  seats_.clear();
  attr_seats_.clear();
  channel_seats_.clear();
  while (!flashes_.empty())
    cancel_flash(flashes_.begin()->first);
  paused_sequences_.clear();
  masters_.clear();
  last_output_.clear();
  last_default_intensities_.clear();
  last_raw_.clear();
  last_attrs_.clear();
  cue_started_.clear();
  cue_finished_.clear();
  auto_trigger_faults_.clear();
  parameter_stamps_.clear();playback_executor_.clear();playback_stamp_=0;
  pending_timing_ = {};
  selected_effect_ = 0;
  playhead_ = 0;
  playheads_.clear();
  previous_playheads_.clear();last_started_sequence_=last_started_cue_=0;
  playhead_sequence_ = 1;
  selected_sequence_ = 0;
  selected_executor_slot_.reset();
  selected_timer_ = 0;
  last_go_executor_ = -1;
  effect_speed_ = 1.0;
  effect_clock_ = 0.0;
  has_clock_ = false;
  highlight_on_ = false;
  solo_on_ = false;
  view_selection_.clear();
  view_selection_kind_ = ObjectKind::None;
  preview_loaded_ = false;
  preview_edit_ = false;
  preview_sequence_ = 0;
  preview_cue_ = 0;
  preview_values_.clear();
  preview_channels_.clear();
  preview_attributes_ = {};
  // Keep the physical grand master position (including Blackout) across a show change.
  dirty_ = true;
}

void Console::restore_saved_executor_masters() {
  if (executors_ == nullptr)
    return;
  for (std::size_t i = 0; i < executors_->size(); ++i) {
    const auto sequence = executors_->sequence_of(i);
    if (sequence <= 0)
      continue;
    const auto current = masters_.find(sequence);
    const auto level = executors_->fader(i);
    if (current == masters_.end() || level > current->second)
      masters_[sequence] = level;
  }
}

const Console::TimerState* Console::timer(int number) const {
  const auto it = timers_.find(number);
  return it == timers_.end() ? nullptr : &it->second;
}

double Console::timer_value(int number) const {
  const auto* t = timer(number);
  if (t == nullptr)
    return 0.0;
  if (!t->countdown)
    return t->elapsed;
  return std::max(0.0, t->countdown_time - t->elapsed);
}

void Console::put_cue(const StoredCue& cue) {
  if (const auto error = validate_imported_levels(patch_, cue.values, cue.attributes); !error.empty()) {
    last_message_ = "Rejected cue: " + error;
    std::fprintf(stderr, "%s\n", last_message_.c_str());
    return;
  }
  const auto existing = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
    return c.number == cue.number && c.sequence == cue.sequence;
  });
  if (existing != cues_.end())
    *existing = cue;
  else
    cues_.push_back(cue);
}

std::size_t Console::release_sequence(int sequence) {
  // Every tracker a sequence can hold: the dimmer fade, the tracked fixture picture, the
  // tracked raw channels, the tracked attributes, the attribute fade, and the cue-start /
  // cue-finish clocks that drive Time and Follow triggers.
  //
  // Off removes ALL of them. Stopping only the fade engine would leave the tracked picture
  // in place, so the sequence would look released while its values kept reaching the wire --
  // which is the exact "Off does nothing" failure this fixes.
  cancel_flash(sequence);
  paused_sequences_.erase(sequence);
  auto_trigger_faults_.erase(sequence);
  parameter_stamps_.erase(sequence);playback_executor_.erase(sequence);
  std::size_t released = 0;
  released += seats_.erase(sequence);
  released += attr_seats_.erase(sequence);
  released += channel_seats_.erase(sequence);
  released += tracked_.erase(sequence);
  released += tracked_channels_.erase(sequence);
  released += tracked_attrs_.erase(sequence);
  released += cue_started_.erase(sequence);
  released += cue_finished_.erase(sequence);
  // The sequence master is deliberately KEPT. Off releases the playback, it does not reset
  // the fader: pulling Off on an executor and then pressing Go again should resume at the
  // level the operator set, not at whatever the fader happened to be before.
  //
  // The POSITION is kept too, but marked stalled: a released sequence that is Go'd again starts
  // from its FIRST cue, not from "the cue after the one it stopped on". Before this, Off left the
  // playhead at cue 1, and the next Go searched for a cue AFTER 1, found none, and reported "no
  // cue after 1" -- so an executor could be stopped and never started again without a Goto.
  if (released != 0) {
    playheads_[sequence] = 0;
    dirty_ = true;
  }
  return released;
}

// §A5 DMX Tester: a manual level parked on an address, layered over the show and independent of it.
void Console::set_tester_level(int address, double percent) {
  if(!programming_access_guard(ProgrammingAccessRoute::DmxTesterWrite).empty())return;
  if (address <= 0)
    return;
  tester_[address] = std::clamp(percent, 0.0, 100.0);
  dirty_ = true;
}

void Console::clear_tester() {
  // Release All is what the DMX Sheet's key sends. It drops the TESTER only: the programmer, the
  // cues, the executors and the masters all keep doing exactly what they were doing, because the
  // spec says release does not switch the show off.
  if (tester_.empty())
    return;
  tester_.clear();
  dirty_ = true;
}

bool Console::sequence_active(int sequence) const {
  return current_cue_of(sequence) > 0 &&
         (seats_.count(sequence) != 0 || channel_seats_.count(sequence) != 0 ||
          attr_seats_.count(sequence) != 0);
}

std::size_t Console::delete_cue(int sequence, int number) {
  if(!programming_access_guard(ProgrammingAccessRoute::WholeCueEdit).empty())return 0;
  const auto before = cues_.size();
  cues_.erase(std::remove_if(cues_.begin(), cues_.end(),
                             [&](const StoredCue& c) {
                               return c.sequence == sequence && c.number == number;
                             }),
              cues_.end());
  return before - cues_.size();
}

std::size_t Console::copy_cue(int sequence, int from, int to, bool move) {
  if(!programming_access_guard(ProgrammingAccessRoute::WholeCueEdit).empty())return 0;
  // Same cue on both sides is not "missing": it is a no-op the operator should hear about, because
  // the old code returned 0 and the caller turned that into "no such cue" -- a false statement
  // about a cue that exists.
  if (from == to)
    return 2;
  const auto src = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
    return c.sequence == sequence && c.number == from;
  });
  if (src == cues_.end())
    return 0;

  // Copy first, then delete the source for a move. This order means a move onto an
  // existing cue overwrites it and then removes the source, which is what the
  // console does; deleting first would lose the data if the copy failed.
  StoredCue copy = *src;
  copy.number = to;
  const auto dst = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
    return c.sequence == sequence && c.number == to;
  });
  // The destination was OCCUPIED. The spec forbids replacing an existing object without handling
  // the conflict, and a silent overwrite is exactly that: the operator loses a cue and never learns
  // why. The write still happens (a real desk overwrites), but the result now reports it, and the
  // caller can say so. Return 3 distinguishes "replaced" from a fresh write so nothing has to guess.
  const bool replaced = dst != cues_.end();
  if (replaced)
    *dst = copy;
  else
    cues_.push_back(copy);

  if (move)
    static_cast<void>(delete_cue(sequence, from));
  return replaced ? 3 : 1;
}

bool Console::label_cue(int sequence, int number, const std::string& label) {
  if(!programming_access_guard(ProgrammingAccessRoute::WholeCueEdit).empty())return false;
  const auto it = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
    return c.sequence == sequence && c.number == number;
  });
  if (it == cues_.end())
    return false;
  it->label = label;
  return true;
}

bool Console::set_cue_timing(int sequence, int number, const std::string& field, double seconds) {
  if(!programming_access_guard(ProgrammingAccessRoute::WholeCueEdit).empty())return false;
  if (!std::isfinite(seconds) || seconds<0.0) return false;
  const auto it = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
    return c.sequence == sequence && c.number == number;
  });
  if (it == cues_.end())
    return false;
  if (field == "fade")
    it->timing.fade = seconds;
  else if (field == "delay")
    it->timing.delay = seconds;
  else if (field == "outfade" || field == "out_fade")
    it->timing.out_fade=seconds;
  else if (field == "outdelay" || field == "out_delay")
    it->timing.out_delay=seconds;
  else if (field == "trigger_time")
    it->timing.trigger_time = seconds;
  else
    return false; // an unknown field is refused, not written to the wrong one
  dirty_=true;
  return true;
}

bool Console::set_cue_trigger(int sequence,int number,CueTrigger trigger){
  if(!programming_access_guard(ProgrammingAccessRoute::WholeCueEdit).empty())return false;
  if(trigger!=CueTrigger::Go&&trigger!=CueTrigger::Time&&trigger!=CueTrigger::Follow)return false;
  auto it=std::find_if(cues_.begin(),cues_.end(),[&](const StoredCue& c){return c.sequence==sequence&&c.number==number;});
  if(it==cues_.end())return false;
  it->timing.trigger=trigger;
  if(trigger==CueTrigger::Go)it->timing.trigger_time.reset();
  dirty_=true;
  return true;
}

// Sequence-aware lookup. A cue number is only unique inside its sequence, so the
// previous number-only lookup returned the first cue 1 it found and made
// `Go Sequence 2 Cue 1` play sequence 1's cue instead.
const StoredCue* Console::find_cue(int sequence, int number) const {
  for (const auto& c : cues_) {
    if (c.number == number && c.sequence == sequence)
      return &c;
  }
  return nullptr;
}

int Console::current_cue_of(int sequence) const {
  const auto it = playheads_.find(sequence);
  return it == playheads_.end() ? 0 : it->second;
}

// Which cues the programmer could actually update.
//
// The desk lights the Update key only when there is something to update, so the port needs the same
// fact. A cue qualifies when it ALREADY HOLDS one of the fixtures or attributes the programmer is
// holding -- that is the case Update would change. The comparison is on the fixture/attribute, NOT
// on the level: cue 1 at 50 and a programmer at 30 is exactly the edit Update exists for, and
// requiring equal values made the key dark precisely when a change was pending.
//
// A cue that shares no fixture with the programmer would not be touched, so it stays unlit rather
// than offering itself for an update that would change nothing.
std::vector<Console::UpdatableCue> Console::updatable_cues(const Programmer& programmer) const {
  std::vector<UpdatableCue> result;
  if (programmer.empty())
    return result;
  for (const auto& c : cues_) {
    std::size_t matches = 0;
    for (const auto& [fixture, percent] : programmer.raw_values()) {
      static_cast<void>(percent);
      if (c.values.find(fixture) != c.values.end())
        ++matches;
    }
    for (const auto& [key, percent] : programmer.attributes()) {
      static_cast<void>(percent);
      if (c.attributes.find(key) != c.attributes.end())
        ++matches;
    }
    for (const auto& [address, percent] : programmer.raw_channels()) {
      static_cast<void>(percent);
      if (c.channels.count(address)) ++matches;
    }
    if (matches > 0)
      result.push_back(UpdatableCue{c.sequence, c.number, matches});
  }
  return result;
}

bool Console::select_executor_slot(std::size_t index) {
  if (!executors_ || index>=executors_->size()) return false;
  selected_executor_slot_=index;
  selected_sequence_=executors_->sequence_of(index);
  return true;
}

void Console::refresh_cue_preset_links(Programmer& programmer) {
  programmer.refresh_preset_links();
  for (auto& cue:cues_)
    resolve_preset_links(cue.preset_links,cue.values,cue.attributes,programmer.presets());
  // Programmer's active linked values reflect refreshed preset data immediately;
  // running sequences keep their current picture until the next Go/Goto.
  programmer_values_=programmer.output_values();
  channels_=programmer.output_channels();
  attributes_=programmer.output_attributes();
  dirty_=true;
}

Console::Result Console::store(const Command& cmd, const Programmer& programmer) {
  if (const auto error = validate_imported_levels(patch_, programmer.raw_values(), programmer.attributes());
      !error.empty())
    return {false, error};

  // `Store Cue 3` or `Store Sequence 1 Cue 3`. The outer object, when given, is
  // the sequence; the inner one is the cue.
  ObjectKind cue_kind = cmd.container.kind;
  std::vector<NumberRange> cue_ranges = cmd.container.ranges;
  int sequence = implicit_cue_sequence();
  std::optional<std::size_t> assign_slot;
  if (cmd.target.empty() && selected_executor_slot_ && executors_) {
    const auto slot=*selected_executor_slot_;
    if (slot>=executors_->size()) return {false,"Store: selected executor no longer exists"};
    if(executors_->executors()[slot].group_master>0)return {false,"Store: selected executor is a Group Master; select a sequence executor"};
    const int assigned=executors_->sequence_of(slot);
    if (assigned>0) sequence=assigned;
    else {
      if(executors_->executors()[slot].native_occupied)
        return {false,"Store: selected native executor has an unresolved assignment; explicitly reassign it first"};
      // A selected empty executor gets a new unoccupied sequence only after
      // Store succeeds; an empty programmer must not allocate anything.
      if (cmd.store_method==Command::StoreMethod::Remove || cmd.store_method==Command::StoreMethod::Release)
        return {false,"Store: empty executor has no cue to edit"};
      std::set<int> used;
      for (const auto& c:cues_) used.insert(c.sequence);
      for (std::size_t n=0;n<executors_->size();++n) used.insert(executors_->sequence_of(n));
      sequence=1;
      while (used.count(sequence) && sequence<std::numeric_limits<int>::max()) ++sequence;
      if (used.count(sequence)) return {false,"Store: no available sequence number"};
      assign_slot=slot;
    }
  }

  if (!cmd.target.empty()) {
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Store: only cues can be stored"};
    cue_kind = ObjectKind::Cue;
    cue_ranges = cmd.target.ranges;
    if (cmd.container.kind != ObjectKind::Sequence)
      return {false, "Store: the outer object must be a sequence"};
    sequence = cmd.container.ranges.front().from;
  }
  if (cue_kind != ObjectKind::Cue)
    return {false, "Store: only cues can be stored"};

  if (cmd.store_next) {
    int highest=0;
    for (const auto& cue:cues_) if (cue.sequence==sequence) highest=std::max(highest,cue.number);
    if (highest==std::numeric_limits<int>::max()) return {false,"Store: no next integer cue number"};
    cue_ranges={{highest+1,highest+1}};
  }
  const auto numbers = cue_ranges.empty() ? std::vector<int>{}
                                          : [&] {
                                              Selector s;
                                              s.kind = ObjectKind::Cue;
                                              s.ranges = cue_ranges;
                                              return s.numbers();
                                            }();
  if (numbers.empty())
    return {false, "Store: no cue number"};
  // Restricted Overwrite of an occupied cue may remove stored parameters
  // excluded by the current Filter. The independently established examples
  // cover new cues, Merge and Update, not that destructive edge case.
  // Validate all addressed cues before modifying any.
  if (!unrestricted_filter() && cmd.store_method==Command::StoreMethod::Overwrite &&
      std::any_of(numbers.begin(),numbers.end(),[&](int n){return find_cue(sequence,n)!=nullptr;}))
    return {false,"Restricted Filter: existing cue Overwrite not verified; use Merge or Update"};

  // Storing nothing would create an empty cue, which the console does not do from an
  // empty programmer either. A block cue is the exception only when the sequence
  // already holds a picture: capturing that picture with no programmer change is
  // exactly what a block is for. Remove and Release act on a stored cue and need no
  // programmer at all, so they are excluded from this check.
  const bool needs_programmer = cmd.store_method == Command::StoreMethod::Overwrite ||
                               cmd.store_method == Command::StoreMethod::Merge ||
                               cmd.store_method == Command::StoreMethod::StatusMerge;
  const bool has_tracked = !tracked_[sequence].empty() ||
                           !tracked_channels_[sequence].empty() ||
                           !tracked_attrs_[sequence].empty();
  if (needs_programmer && programmer.empty() && !(cmd.block && has_tracked))
    return {false, "Store: programmer is empty, nothing to store"};

  int stored = 0;
  for (int n : numbers) {
    const auto existing = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
      return c.number == n && c.sequence == sequence;
    });
    // ---- Remove / Release: act on what is already stored ----------------------------
    // Both name an existing cue. Remove takes the stored values away; Release drops only the
    // programmer's contribution, leaving the cue's own recorded picture. Telling them apart
    // matters: an operator uses Release to undo a change without losing the cue.
    if (cmd.store_method == Command::StoreMethod::Remove ||
        cmd.store_method == Command::StoreMethod::Release) {
      if (existing == cues_.end())
        continue; // nothing stored there: not an error, and not a success either
      if (cmd.store_method == Command::StoreMethod::Remove) {
        existing->values.clear();
        existing->attributes.clear();
        existing->preset_links={};
        existing->channels.clear();
      } else {
        for (const auto& [fixture, percent] : programmer.raw_values()) {
          const auto it = existing->values.find(fixture);
          if (it != existing->values.end() && it->second == percent) {
            existing->values.erase(it);
            existing->preset_links.dimmers.erase(fixture);
          }
        }
        for (const auto& [address, percent] : programmer.raw_channels()) {
          const auto it = existing->channels.find(address);
          if (it != existing->channels.end() && it->second == percent)
            existing->channels.erase(it);
        }
      }
      ++stored;
      continue;
    }
    StoredCue cue;
    cue.sequence = sequence;
    cue.number = n;
    cue.block = cmd.block;
    // Merge keeps what the cue already holds and writes the programmer over it, instead of
    // replacing the cue wholesale. A cue with no previous values merges as well as overwrites,
    // which is correct: there was nothing to merge with.
    // Store replaces values, never the cue's name: dropping the existing label on an
    // overwrite also made native save refuse the cue ("label differs from the show").
    if (existing != cues_.end()) {
      cue.label = existing->label;
      cue.command = existing->command;
    }
    if (cmd.store_method == Command::StoreMethod::Merge ||
        cmd.store_method == Command::StoreMethod::StatusMerge) {
      if (existing != cues_.end()) {
        cue.values = existing->values;
        cue.channels = existing->channels;
        cue.attributes = existing->attributes;
        cue.preset_links=existing->preset_links;
        cue.timing = existing->timing;
      }
    }
    // A block cue captures the whole picture: the sequence's tracked state with the
    // programmer's changes written over it. A normal cue stores only the programmer,
    // which is a delta. Without this a block cue would still be a delta and would not
    // break the tracking chain it exists to start.
    if (cmd.block) {
      cue.values = tracked_[sequence];
      cue.channels = tracked_channels_[sequence];
      cue.attributes = tracked_attrs_[sequence];
      cue.preset_links={};
    }
    for (const auto& [fixture, percent] : programmer.raw_values())
      cue.values[fixture] = percent;
    // Raw channels are stored in their own address-keyed map. Skipping them made
    // `Channel 1 At 50 -> Store Cue 1` answer "Stored 1 cue(s)" with an empty cue.
    for (const auto& [address, percent] : programmer.raw_channels())
      cue.channels[address] = percent;
    for (const auto& [key, percent] : programmer.attributes())
      cue.attributes[key] = percent;
    replace_parameter_links(cue.preset_links,programmer.preset_links(),programmer.raw_values(),programmer.attributes());
    // Merge keeps the cue's own timing, as the desk does: merging values must not silently
    // rewrite when the cue runs.
    const bool keep_timing = (cmd.store_method == Command::StoreMethod::Merge ||
                              cmd.store_method == Command::StoreMethod::StatusMerge) &&
                             existing != cues_.end();
    if (!keep_timing)
      cue.timing = pending_timing_;
    if (cmd.store_timing.fade) cue.timing.fade=cmd.store_timing.fade;
    if (cmd.store_timing.delay) cue.timing.delay=cmd.store_timing.delay;
    if (cmd.store_timing.out_fade) cue.timing.out_fade=cmd.store_timing.out_fade;
    if (cmd.store_timing.out_delay) cue.timing.out_delay=cmd.store_timing.out_delay;
    if (existing != cues_.end())
      *existing = cue;
    else
      cues_.push_back(cue);
    ++stored;
  }

  if (assign_slot && stored>0) {
    // Slot validity and sequence availability were checked before changes.
    static_cast<void>(executors_->assign_sequence(*assign_slot,sequence));
    selected_sequence_=sequence;
  }
  const char* verb = cmd.store_method == Command::StoreMethod::Merge          ? "Merged"
                     : cmd.store_method == Command::StoreMethod::StatusMerge  ? "Status-merged"
                     : cmd.store_method == Command::StoreMethod::Remove       ? "Removed"
                     : cmd.store_method == Command::StoreMethod::Release      ? "Released"
                                                                              : "Stored";
  last_message_ = std::string(verb) + " " + std::to_string(stored) + " cue(s)";
  dirty_ = true;
  return {true, last_message_};
}

// Update merges the programmer into cues that already exist. This is the
// difference that matters on a console: Store replaces a cue and takes the
// pending timing, while Update keeps the cue's own timing and only touches the
// fixtures the programmer actually holds.
Console::Result Console::update(const Command& cmd, const Programmer& programmer) {
  return update_values(cmd,programmer.raw_values(),programmer.raw_channels(),programmer.attributes(),programmer.preset_links());
}

Console::Result Console::update_values(const Command& cmd,const std::map<int,double>& edit_values,
                                       const std::map<int,double>& edit_channels,const CueAttributes& edit_attributes,
                                       const PresetLinks& edit_links) {
  if (const auto error = validate_imported_levels(patch_, edit_values,edit_attributes);
      !error.empty())
    return {false, error};

  ObjectKind cue_kind = cmd.container.kind;
  std::vector<NumberRange> cue_ranges = cmd.container.ranges;
  int sequence = implicit_cue_sequence();

  if (!cmd.target.empty()) {
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Update: only cues can be updated"};
    cue_kind = ObjectKind::Cue;
    cue_ranges = cmd.target.ranges;
    if (cmd.container.kind != ObjectKind::Sequence)
      return {false, "Update: the outer object must be a sequence"};
    sequence = cmd.container.ranges.front().from;
  }
  if (cue_kind != ObjectKind::Cue)
    return {false, "Update: only cues can be updated"};

  if (cue_ranges.empty())
    return {false, "Update: no cue number"};
  Selector s;
  s.kind = ObjectKind::Cue;
  s.ranges = cue_ranges;
  const auto numbers = s.numbers();
  if (numbers.empty())
    return {false, "Update: no cue number"};

  // Updating with nothing staged would be a no-op that reports success, which is
  // worse than an error: the user would believe the cue changed.
  if (edit_values.empty()&&edit_channels.empty()&&edit_attributes.empty())
    return {false, "Update: programmer is empty, nothing to merge"};

  // Cue Only edits one cue, restoring each changed inherited parameter in the
  // next cue unless it already expressly supplies that parameter or is a Block.
  // Build a candidate first: failure never leaves partially shielded cue data.
  if (cmd.tracking_shield)
    return {false, "Update: Tracking Shield not implemented"};
  if (cmd.cue_only && (numbers.size()!=1 || !source_show_.empty()))
    return {false, "Update Cue Only: one own-format cue required"};
  auto candidate = cues_;
  int updated = 0;
  int missing = 0;
  for (const int n : numbers) {
    auto it = std::find_if(candidate.begin(), candidate.end(), [&](const StoredCue& c) {
      return c.number == n && c.sequence == sequence;
    });
    if (it == candidate.end()) { ++missing; continue; }

    auto filtered = [&](const auto& input, const auto& original) {
      auto result=input;
      if (cmd.update_original_only)
        std::erase_if(result,[&](const auto& entry){return !original.count(entry.first);});
      return result;
    };
    const auto dims=filtered(edit_values,it->values);
    const auto channels=filtered(edit_channels,it->channels);
    const auto attrs=filtered(edit_attributes,it->attributes);
    if (dims.empty() && channels.empty() && attrs.empty()) continue;

    if (cmd.cue_only) {
      auto next=candidate.end();
      for (auto k=candidate.begin();k!=candidate.end();++k)
        if(k->sequence==sequence && k->number>n &&
           (next==candidate.end()||k->number<next->number)) next=k;
      if (next!=candidate.end() && !next->block) {
        const auto old=tracked_picture(cues_,sequence,next->number);
        // Trace original source identity from the last authored entry after
        // the most recent block, preserving its preset link where applicable.
        const auto preserve=[&](const auto& edits,auto& next_values,const auto& old_values,
                                 auto member,auto links_member) {
          for(const auto& [key,level]:edits) {
            static_cast<void>(level);
            if(next_values.count(key)) continue;
            const auto prior=old_values.find(key);
            // The own-format engine cannot express a release tombstone:
            // a synthetic zero would affect another sequence, so refuse.
            if(prior==old_values.end()) return false;
            next_values[key]=prior->second;
            if constexpr (!std::is_same_v<decltype(links_member),std::nullptr_t>) {
              const StoredCue* author=nullptr;
              int block=0;
              for(const auto& c:cues_)
                if(c.sequence==sequence&&c.number<=next->number&&c.block)
                  block=std::max(block,c.number);
              for(const auto& c:cues_)
                if(c.sequence==sequence&&c.number>=block&&c.number<=next->number&&
                   (c.*member).count(key)&&(!author||c.number>author->number)) author=&c;
              auto& links=next->preset_links.*links_member;
              if(author) {
                const auto& refs=author->preset_links.*links_member;
                const auto ref=refs.find(key);
                if(ref!=refs.end()) links[key]=ref->second;
              }
            }
          }
          return true;
        };
        if(!preserve(dims,next->values,old.values,&StoredCue::values,&PresetLinks::dimmers) ||
           !preserve(channels,next->channels,old.channels,&StoredCue::channels,nullptr) ||
           !preserve(attrs,next->attributes,old.attributes,&StoredCue::attributes,&PresetLinks::attributes))
          return {false,"Update Cue Only: cannot restore an originally absent parameter in the next cue"};
      }
    }
    for (const auto& [fixture, level] : dims) it->values[fixture]=level;
    for (const auto& [address, level] : channels) it->channels[address]=level;
    for (const auto& [key, level] : attrs) it->attributes[key]=level;
    replace_parameter_links(it->preset_links,edit_links,dims,attrs);
    ++updated;
  }
  if (updated>0) {
    cues_=std::move(candidate);
    // Refresh a settled current Cue Only picture without performing another
    // Go, moving the playhead, or restarting Time/Follow trigger clocks.
    // In-progress and paused fades retain their existing transition.
    const auto play=playheads_.find(sequence);
    if(cmd.cue_only && play!=playheads_.end() && play->second==numbers.front() &&
       !paused_sequences_.count(sequence) && seats_.count(sequence) &&
       !seats_[sequence].running() && !channel_seats_[sequence].running() &&
       !attr_seats_[sequence].running()) {
      const auto picture=tracked_picture(cues_,sequence,play->second);
      tracked_[sequence]=picture.values;
      tracked_channels_[sequence]=picture.channels;
      tracked_attrs_[sequence]=picture.attributes;
      seats_[sequence].set_values(picture.values);
      channel_seats_[sequence].set_values(picture.channels);
      attr_seats_[sequence].set_values(picture.attributes);
    }
  }

  if (updated == 0) {
    if(cmd.update_original_only && missing==0)
      return {false,"Update: no matching original cue content"};
    return {false, "Update: no such cue" +
                       (missing > 0 ? " (" + std::to_string(missing) + " missing)"
                                    : std::string())};
  }
  dirty_ = true;
  last_message_ = std::string(cmd.cue_only ? "Updated Cue Only " : "Updated ") + std::to_string(updated) + " cue(s)";
  if (missing > 0)
    last_message_ += ", " + std::to_string(missing) + " missing";
  return {true, last_message_};
}

int Console::previous_cue_of(int sequence) const {
  const auto found=previous_playheads_.find(sequence);
  return found==previous_playheads_.end()?0:found->second;
}
Console::Result Console::edit_cue_parameter(int sequence,int cue,const CueParameterKey& parameter,double percent,bool cue_only) {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::DirectCueParameterEdit);!error.empty())return {false,error};
  if(sequence<=0||cue<=0||parameter.id<=0||!std::isfinite(percent)||percent<0||percent>100)
    return {false,"Cue cell edit: invalid target or percent"};
  std::map<int,double> values,channels;
  CueAttributes attributes;
  switch(parameter.kind){
  case CueParameterKind::FixtureDimmer:values.emplace(parameter.id,percent);break;
  case CueParameterKind::FixtureAttribute:
    if(parameter.attribute.empty())return {false,"Cue cell edit: missing attribute"};
    attributes.emplace(std::pair{parameter.id,parameter.attribute},percent);break;
  case CueParameterKind::RawDmx:
    if(parameter.id>512)return {false,"Cue cell edit: raw U1 address outside 1..512"};
    channels.emplace(parameter.id,percent);break;
  }
  Command cmd;cmd.kind=CommandKind::Update;cmd.container.kind=ObjectKind::Sequence;
  cmd.container.ranges.push_back({sequence,sequence});cmd.target.kind=ObjectKind::Cue;
  cmd.target.ranges.push_back({cue,cue});cmd.cue_only=cue_only;
  return update_values(cmd,values,channels,attributes,{});
}

Console::Result Console::stop_effects(const std::vector<int>& numbers){
  if(numbers.empty())return {false,"Off Effect needs a number"};
  const std::set<int> unique(numbers.begin(),numbers.end());
  for(int n:unique)if(!effects_.find(n))return {false,"No executable local Effect "+std::to_string(n)};
  for(int n:unique)(void)effects_.set_active(n,false);
  dirty_=true;last_message_="Stopped "+std::to_string(unique.size())+" effect(s); definitions retained";return {true,last_message_};
}
Console::Result Console::go(int cue_number, double now) {
  return go(implicit_cue_sequence(), cue_number, now);
}

void Console::set_master(double level) {
  // Clamped rather than rejected: a fader is a physical control and its range is
  // 0..1 by construction, so a value outside it is a caller bug, not user input.
  master_ = std::clamp(level, 0.0, 1.0);
  // A master move changes what should be on the wire even when no fade runs.
  dirty_ = true;
}

void Console::set_sequence_master(int sequence, double level) {
  // Bank fader changes during a held Flash alter the authored value, not the
  // virtual Flash master. cancel_flash applies the authored level on release.
  if (sequence <= 0 || flashes_.count(sequence))
    return;
  masters_[sequence] = std::clamp(level, 0.0, 1.0);
  dirty_ = true;
}

void Console::set_effect_speed(double factor) {
  // Clamped to a small positive range: zero would freeze the clock, which is a
  // different feature (hold) and would look like a broken effect. The upper bound
  // stops a mistyped value from stepping past a whole cycle per frame.
  effect_speed_ = std::clamp(factor, 0.01, 16.0);
  dirty_ = true;
}

const std::map<int, double>& Console::tracked_values(int sequence) const {
  static const std::map<int, double> kEmpty;
  const auto it = tracked_.find(sequence);
  return it == tracked_.end() ? kEmpty : it->second;
}

void Console::append_macro(int number, const std::string& command) {
  macros_[number].push_back(command);
}

Console::Result Console::run_macro(int number, Programmer& programmer) {
  const auto it = macros_.find(number);
  if (it == macros_.end() || it->second.empty())
    return {false, "Macro " + std::to_string(number) + " does not exist"};
  // A macro that calls itself would recurse until the process dies. Naming the
  // running macro makes the refusal say which one, which a depth counter would not.
  if (std::find(running_macros_.begin(), running_macros_.end(), number) !=
      running_macros_.end()) {
    return {false, "Macro " + std::to_string(number) + " calls itself"};
  }
  // Own the stack entry locally: a macro that Loads a show makes Console::load clear
  // running_macros_ (the recursive check must not keep the old show's frames). The old frame
  // then did `running_macros_.pop_back()` on an EMPTY vector -- undefined behaviour, and the
  // outer frame(s) were lost from the stack. The pop below is guarded by whether the stack
  // still ends with THIS number and was not cleared by a Load.
  running_macros_.push_back(number);
  const std::size_t stack_depth = running_macros_.size();
  std::size_t ok_count = 0;
  std::string failure;
  // Copy the command list: a macro that stores another command would reallocate the
  // vector being iterated, which is a real crash and not a theoretical one.
  const auto commands = it->second;
  const auto revision = load_revision_;
  for (const auto& line : commands) {
    const auto parsed = parse_command(line);
    const auto prog_r = apply_programmer(parsed, programmer);
    const auto con_r = apply(parsed, programmer);
    // Whichever layer spoke owns the verdict: the console takes precedence because it
    // is the one that can actually store and play. Falling back to the programmer is
    // what lets `Fixture 1 At Full` succeed inside a macro.
    const bool ok = con_r.message.empty() ? prog_r.ok : con_r.ok;
    if (!ok) {
      failure = line;
      if (!con_r.message.empty())
        failure += " (" + con_r.message + ")";
      else if (!prog_r.message.empty())
        failure += " (" + prog_r.message + ")";
      break;
    }
    ++ok_count;
    if (revision != load_revision_)
      break; // a Load replaced the macro pool; no old tail commands in the new show
  }
  if (running_macros_.size() >= stack_depth && !running_macros_.empty() &&
      running_macros_.back() == number)
    running_macros_.pop_back();
  if (!failure.empty()) {
    last_message_ = "Macro " + std::to_string(number) + " stopped at \"" + failure +
                    "\" after " + std::to_string(ok_count) + " command(s)";
    return {false, last_message_};
  }
  last_message_ = "Macro " + std::to_string(number) + " ran " +
                  std::to_string(ok_count) + " command(s)";
  return {true, last_message_};
}

Console::Result Console::plan_cue_actions(int sequence,int cue,std::vector<CuePlanStep>& plan,
                                         const std::optional<CueGoto>* replacement) const {
  std::set<std::pair<int,int>> visited;
  std::optional<std::size_t> slot;
  for(std::size_t step=0;step<64;++step) {
    if(!visited.emplace(sequence,cue).second)
      return {false,"Cue CMD: cyclic Goto chain refused"};
    const auto* source=find_cue(sequence,cue);
    if(!source) return {false,"Cue CMD: target cue "+std::to_string(cue)+" in sequence "+
                             std::to_string(sequence)+" does not exist"};
    plan.push_back({sequence,cue,slot});
    const auto& action=(step==0 && replacement) ? *replacement : source->command;
    if(!action) return {true,{}};
    if(!action->valid() || !executors_) return {false,"Cue CMD: invalid target or no executor bank"};
    const auto index=executor_slot(action->executor);
    if(index>=executors_->size() || executors_->sequence_of(index)<=0)
      return {false,"Cue CMD: executor "+std::to_string(action->executor)+" has no assigned sequence"};
    slot=index;
    sequence=executors_->sequence_of(index);
    cue=action->cue;
  }
  return {false,"Cue CMD: Goto chain exceeds 64 cues"};
}

Console::Result Console::set_cue_command(int sequence,int number,const std::string& text) {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::WholeCueEdit);!error.empty())return {false,error};
  if(!source_show_.empty()) return {false,"Cue CMD: native-container edits are not supported"};
  auto source=std::find_if(cues_.begin(),cues_.end(),[&](const auto& c){
      return c.sequence==sequence && c.number==number;
  });
  if(source==cues_.end()) return {false,"Cue CMD: source cue does not exist"};
  std::istringstream input(text);
  std::string verb,kind,cue_word,exec_kind,executor_word,extra;
  if(!(input>>verb)) {
    source->command.reset(); dirty_=true; return {true,"Cue CMD cleared"};
  }
  const auto lower=[](std::string word){
    for(char& c:word) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return word;
  };
  if(!(input>>kind>>cue_word>>exec_kind>>executor_word) || (input>>extra) ||
      lower(verb)!="goto" || lower(kind)!="cue" || lower(exec_kind)!="executor")
    return {false,"Cue CMD: only Goto Cue N Executor N is supported"};
  const auto parse=[](const std::string& word,int& value) {
    const auto result=std::from_chars(word.data(),word.data()+word.size(),value);
    return result.ec==std::errc{} && result.ptr==word.data()+word.size();
  };
  CueGoto action;
  if(!parse(cue_word,action.cue) || !parse(executor_word,action.executor) || !action.valid())
    return {false,"Cue CMD: positive integer cue and executor required"};
  std::optional<CueGoto> replacement=action;
  std::vector<CuePlanStep> plan;
  const auto checked=plan_cue_actions(sequence,number,plan,&replacement);
  if(!checked.ok) return checked;
  source->command=action;
  dirty_=true;
  return {true,action.text()};
}

Console::Result Console::go(int sequence,int cue_number,double now,const char* verb,bool snap) {
  // Fast path keeps ordinary missing-cue diagnostics and behavior unchanged.
  const auto* cue=find_cue(sequence,cue_number);
  const bool automatic=std::string_view(verb)=="Auto";
  if(!cue || !cue->command) {
    auto result=go_single(sequence,cue_number,now,verb,snap);
    if(result.ok && !automatic) auto_trigger_faults_.erase(sequence);
    return result;
  }
  // Preflight the entire bounded chain first, including current executor
  // assignments. No partial playback if an edited/loaded chain now cycles or
  // has an invalid target; no general command parser or external dispatch.
  std::vector<CuePlanStep> plan;
  const auto checked=plan_cue_actions(sequence,cue_number,plan);
  if(!checked.ok) { last_message_=checked.message; return checked; }
  auto result=go_single(sequence,cue_number,now,verb,snap);
  if(!automatic) for(const auto& step:plan) auto_trigger_faults_.erase(step.sequence);
  for(std::size_t i=1;i<plan.size();++i) {
    const auto& step=plan[i];
    const auto triggered=go_single(step.sequence,step.cue,now,"Cue CMD",false);
    if(!triggered.ok) return triggered;
    if(step.executor) {
      set_sequence_master(step.sequence,executors_->authored_fader(*step.executor));
      playback_executor_[step.sequence]=*step.executor;
      last_go_executor_=static_cast<int>(*step.executor);
    }
  }
  result.message+="; Cue CMD executed "+std::to_string(plan.size()-1)+" internal Goto(s)";
  last_message_=result.message;
  return result;
}

Console::Result Console::go_single(int sequence, int cue_number, double now, const char* verb, bool snap) {
  const StoredCue* cue = find_cue(sequence, cue_number);
  if (cue == nullptr) {
    return {false, std::string(verb) + ": cue " + std::to_string(cue_number) + " in sequence " +
                       std::to_string(sequence) + " does not exist"};
  }

  // Go/Goto/GoBack and Preview share the same ordered picture. Skipped cues still
  // track; going backwards can no longer leave a value from a later cue on stage.
  const auto picture = tracked_picture(cues_, sequence, cue_number);
  auto& tracked = tracked_[sequence];
  auto& tracked_ch = tracked_channels_[sequence];
  auto& tracked_attr = tracked_attrs_[sequence];
  // Track recency per authored/changed parameter. A later cue that merely
  // tracks an earlier value does not steal it from another LTP playback.
  auto& stamps=parameter_stamps_[sequence];
  const auto serial=++playback_stamp_;
  const auto mark=[&](const auto& next,const auto& prior,const auto& authored,auto& keys) {
    for(const auto& [key,level]:next) {
      const auto old=prior.find(key);
      if(old==prior.end()||old->second!=level||authored.count(key)||!keys.count(key))keys[key]=serial;
    }
  };
  mark(picture.values,tracked,cue->values,stamps.fixtures);
  mark(picture.channels,tracked_ch,cue->channels,stamps.channels);
  mark(picture.attributes,tracked_attr,cue->attributes,stamps.attributes);
  tracked = picture.values;
  tracked_ch = picture.channels;
  tracked_attr = picture.attributes;
  FadeTiming timing = snap ? FadeTiming{} : cue->timing;
  paused_sequences_.erase(sequence);
  // For a parameter with a declared default, an absent cue key originates at
  // that fallback; release a disappearing key when its fade completes, rather
  // than leave a synthetic zero in this playback's tracked contribution.
  std::map<int,double> dim_fallback;
  AttributeLevels attr_fallback;
  const auto collect_dim = [&](const auto& levels) {
    for (const auto& [id,level] : levels)
      if (const auto initial = imported_default_percent(patch_, id, "dim"))
        dim_fallback[id] = *initial;
  };
  const auto collect_attr = [&](const auto& levels) {
    for (const auto& [key,level] : levels)
      if (const auto initial = imported_default_percent(patch_, key.first, key.second))
        attr_fallback[key] = *initial;
  };
  collect_dim(seats_[sequence].values()); collect_dim(tracked);
  collect_attr(attr_seats_[sequence].values()); collect_attr(tracked_attr);
  seats_[sequence].start(FadeTarget{timing, tracked}, now, dim_fallback);
  channel_seats_[sequence].start(FadeTarget{timing, tracked_ch}, now);
  attr_seats_[sequence].start(AttributeFadeTarget{timing, tracked_attr}, now, attr_fallback);
  const int old_playhead=current_cue_of(sequence);
  if(old_playhead>0&&old_playhead!=cue_number)previous_playheads_[sequence]=old_playhead;
  last_started_sequence_=sequence;last_started_cue_=cue_number;
  playhead_ = cue_number;
  playhead_sequence_ = sequence;
  playheads_[sequence] = cue_number;
  // Remember when this cue started and when its fade will be done, so a Time or
  // Follow trigger on the next cue has a reference. Both are needed: a Time chain is
  // measured from the start, a Follow chain from the finish, and using one for the
  // other would make a Follow chain drift by exactly its fade time.
  cue_started_[sequence] = now;
  {
    cue_finished_[sequence] = now + std::max({seats_[sequence].duration(),
        channel_seats_[sequence].duration(),attr_seats_[sequence].duration()});
  }
  // A snap cue finishes its fade immediately, so the UI's "fade is running" test
  // would never emit a frame for it. Marking the state dirty is what makes a snap
  // cue actually reach the rig.
  dirty_ = true;

  last_message_ = "Go cue " + std::to_string(cue_number);
  // A bare "Go cue N" is not a diagnosis. The audit saw identical frames for cues with no
  // levels at all and could not tell that apart from a broken fade engine -- both said
  // "Go cue N". The engine itself is fine: measured, a 4s cue on fixture 101 yields
  // 0/25/50/75/100 at t=0..4 and stops running at 5s.
  //
  // The test is on the TRACKED picture, not on this cue's own maps. A cue that stores only
  // what it changes is normal, and calling it empty when tracking already holds a lit stage
  // would be a false alarm -- exactly the kind of plausible-but-wrong report to avoid.
  // Nothing is invented and nothing is marked running: this only describes what is there.
  const bool picture_is_empty = tracked.empty() && tracked_ch.empty() && tracked_attr.empty();
  if (picture_is_empty) {
    last_message_ += " - nothing to output (tracked state is empty)";
    return {true, last_message_};
  }
  if (seats_[sequence].duration()<=0 && channel_seats_[sequence].duration()<=0 &&
      attr_seats_[sequence].duration()<=0) {
    // A snap cue legitimately finishes at once; naming it avoids looking broken.
    last_message_ += " - snap (no fade time)";
  }
  return {true, last_message_};
}
int Console::adjacent_cue(int sequence, int number, bool forward) const {
  int chosen = 0;
  for (const auto& cue : cues_) {
    if (cue.sequence != sequence)
      continue;
    if (forward && cue.number > number && (chosen == 0 || cue.number < chosen))
      chosen = cue.number;
    if (!forward && cue.number < number && cue.number > chosen)
      chosen = cue.number;
  }
  return chosen;
}

double Console::sequence_master(int sequence) const {
  if (flashes_.count(sequence))
    return 1.0;
  const auto it = masters_.find(sequence);
  return it == masters_.end() ? 1.0 : it->second;
}

void Console::cancel_flash(int sequence) {
  const auto it = flashes_.find(sequence);
  if (it == flashes_.end())
    return;
  const auto hold = it->second;
  flashes_.erase(it);
  if (executors_ && hold.index < executors_->size()) {
    executors_->set_flash(hold.index, false);
    const auto authored = executors_->authored_fader(hold.index);
    if (authored != hold.authored) {
      masters_[sequence] = authored;
      dirty_ = true;
      return;
    }
  }
  if (hold.previous_master)
    masters_[sequence] = *hold.previous_master;
  else
    masters_.erase(sequence);
  dirty_ = true;
}

Console::Result Console::pause_sequence(int sequence, int switch_state) {
  if (!sequence_active(sequence))
    return {false, "Pause: Sequence " + std::to_string(sequence) + " is not running"};
  const auto found = paused_sequences_.find(sequence);
  const bool paused = found != paused_sequences_.end();
  const bool want = switch_state == -1 ? !paused : switch_state == 1;
  if (want != paused) {
    // All three planes must pause together with the Time/Follow clocks.
    if (want) {
      paused_sequences_[sequence] = last_now_;
      seats_[sequence].pause(last_now_);
      channel_seats_[sequence].pause(last_now_);
      attr_seats_[sequence].pause(last_now_);
    } else {
      const auto elapsed = std::max(0.0, last_now_ - found->second);
      if (auto t = cue_started_.find(sequence); t != cue_started_.end())
        t->second += elapsed;
      if (auto t = cue_finished_.find(sequence); t != cue_finished_.end())
        t->second += elapsed;
      paused_sequences_.erase(found);
      seats_[sequence].resume(last_now_);
      channel_seats_[sequence].resume(last_now_);
      attr_seats_[sequence].resume(last_now_);
    }
    dirty_ = true;
  }
  return {true, "Sequence " + std::to_string(sequence) + (want ? ": paused" : ": resumed")};
}

Console::Result Console::press_executor(std::size_t index, bool pressed, bool force_flash) {
  if (!executors_ || index >= executors_->size())
    return {false, "Executor does not exist"};
  if (!pressed) {
    const auto sequence = executors_->sequence_of(index);
    const auto hold = flashes_.find(sequence);
    if (hold != flashes_.end() && hold->second.index == index)
      return executor_action(index, ButtonFunction::Flash, 0);
    return {true, {}};
  }
  const auto function = force_flash ? ButtonFunction::Flash
                                    : executors_->executors()[index].button_function;
  return executor_action(index, function, function == ButtonFunction::Flash ? 1 : -1);
}

Console::Result Console::executor_action(std::size_t index, ButtonFunction function,
                                         int switch_state) {
  const auto result=executor_action_impl(index,function,switch_state);
  if(executors_)record_timecode_event(timecode_record_button(*executors_,index,function,result.ok,switch_state));
  return result;
}
Console::Result Console::executor_action_impl(std::size_t index, ButtonFunction function,
                                              int switch_state) {
  if (!executors_ || index >= executors_->size())
    return {false, "Executor does not exist"};
  const int seq = executors_->sequence_of(index);
  if (seq <= 0){
    if(executors_->executors()[index].native_occupied)return {false,"Executor "+std::to_string(executors_->command_number(index))+": native assigned object is not executable"};
    return {false, "Executor " + std::to_string(executors_->command_number(index)) + ": no sequence assigned"};
  }
  const int current = current_cue_of(seq);
  switch (function) {
  case ButtonFunction::Flash: {
    const auto existing = flashes_.find(seq);
    const bool own = existing != flashes_.end() && existing->second.index == index;
    if (existing != flashes_.end() && !own)
      return {false, "Flash: another executor already holds this shared sequence"};
    const bool want = switch_state == -1 ? !own : switch_state == 1;
    if (want == own)
      return {true, want ? "Flash already active" : "Flash already released"};
    if (!want) {
      const bool temporary = existing->second.temporary;
      cancel_flash(seq);
      if (temporary)
        static_cast<void>(release_sequence(seq));
      return {true, "Flash Off Executor " + std::to_string(executors_->command_number(index))};
    }
    const bool temporary = !sequence_active(seq);
    if (temporary) {
      const auto first = adjacent_cue(seq, 0, true);
      if (first == 0)
        return {false, "Flash: empty sequence"};
      const auto result = go(seq, first, last_now_, "Flash", true);
      if (!result.ok)
        return result;
      playback_executor_[seq]=index;
    }
    FlashHold hold;
    hold.index = index;
    hold.temporary = temporary;
    hold.authored = executors_->authored_fader(index);
    if (const auto it = masters_.find(seq); it != masters_.end())
      hold.previous_master = it->second;
    flashes_[seq] = hold;
    executors_->set_flash(index, true);
    dirty_ = true;
    return {true, "Flash On Executor " + std::to_string(executors_->command_number(index))};
  }
  case ButtonFunction::Pause:
    return pause_sequence(seq, switch_state);
  case ButtonFunction::Off:
    static_cast<void>(release_sequence(seq));
    return {true, "Off Sequence " + std::to_string(seq)};
  case ButtonFunction::Toggle: {
    const bool active = sequence_active(seq);
    const bool want = switch_state == -1 ? !active : switch_state == 1;
    if (!want) {
      static_cast<void>(release_sequence(seq));
      return {true, "Off Sequence " + std::to_string(seq)};
    }
    if (active)
      return {true, "Sequence " + std::to_string(seq) + " already On"};
    const auto first = adjacent_cue(seq, 0, true);
    if (!first)
      return {false, "On: empty sequence"};
    const auto result = go(seq, first, last_now_, "On");
    if (result.ok) {
      set_sequence_master(seq,executors_->authored_fader(index));
      playback_executor_[seq]=index;
    }
    return result;
  }
  case ButtonFunction::Go:
  case ButtonFunction::GoBack: {
    const bool forwards = function == ButtonFunction::Go;
    const auto next = adjacent_cue(seq, current, forwards);
    if (next == 0)
      return {false, std::string(button_function_name(function)) + ": no adjacent cue in Sequence " +
                     std::to_string(seq)};
    const auto result = go(seq, next, last_now_, button_function_name(function));
    if (result.ok) {
      set_sequence_master(seq, executors_->authored_fader(index));
      playback_executor_[seq]=index;
      last_go_executor_ = static_cast<int>(index);
    }
    return result;
  }
  }
  return {false, "Unsupported executor function"};
}

Console::Result Console::unpatch_selected(const Programmer& programmer) {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::PatchMutation);!error.empty())return {false,error};
  if (programmer.selection_kind() != ObjectKind::Fixture || programmer.selection().empty())
    return {false, "Unpatch: select fixtures, not raw channels"};
  const auto& selection = programmer.selection();
  std::vector<const PatchEntry*> removing;
  for (const int fixture : selection) {
    const auto* entry = patch_.find(fixture);
    if (!entry)
      return {false, "Unpatch: fixture " + std::to_string(fixture) + " is not patched"};
    if (std::find(removing.begin(), removing.end(), entry) == removing.end())
      removing.push_back(entry);
  }
  // With no patch the current engine deliberately falls back to identity output.
  // Removing the last entry must not re-enable previously unpatched fixture IDs.
  const bool last_patch = removing.size() == patch_.size();
  const auto affects = [&](int fixture) {
    return last_patch || std::find(selection.begin(), selection.end(), fixture) != selection.end();
  };
  const auto referenced_values = [&](const std::map<int, double>& values) {
    return std::any_of(values.begin(), values.end(), [&](const auto& item) { return affects(item.first); });
  };
  const auto referenced_attrs = [&](const AttributeLevels& attrs) {
    return std::any_of(attrs.begin(), attrs.end(), [&](const auto& item) { return affects(item.first.first); });
  };
  const auto referenced_list = [&](const std::vector<int>& fixtures) {
    return std::any_of(fixtures.begin(), fixtures.end(), affects);
  };
  const auto raw_span = [&](const std::map<int, double>& raw) {
    return std::any_of(removing.begin(), removing.end(), [&](const PatchEntry* e) {
      if (e->universe != 1)
        return false;
      const auto it = raw.lower_bound(e->address);
      return it != raw.end() && it->first < static_cast<int>(e->address) + e->footprint;
    });
  };
  for (const auto& cue : cues_) {
    if (referenced_values(cue.values) || referenced_attrs(cue.attributes) || raw_span(cue.channels))
      return {false, "Unpatch: affected fixture or raw span is referenced by stored cue " +
                        std::to_string(cue.sequence) + "." + std::to_string(cue.number)};
  }
  for (const auto& [number, preset] : programmer.presets())
    if (referenced_values(preset.values) || referenced_attrs(preset.attributes))
      return {false, "Unpatch: affected fixture is referenced by stored preset " +
                        Programmer::preset_address_text(number)};
  for (const auto& [number, fixtures] : programmer.groups()) {
    if(programmer.group_kind(number)==ObjectKind::Channel){
      std::map<int,double> raw;
      for(int id:fixtures)raw[id]=0;
      if(raw_span(raw))return {false,"Unpatch: affected raw span is referenced by Channel group "+std::to_string(number)};
    }else if(referenced_list(fixtures))
      return {false, "Unpatch: affected fixture is referenced by stored group " + std::to_string(number)};
  }
  for (const auto& effect : effects_.effects())
    if (referenced_list(effect.fixtures))
      return {false, "Unpatch: affected fixture is referenced by effect " + std::to_string(effect.number)};
  if (referenced_values(programmer.raw_values()) || referenced_values(programmer.released_values()) ||
      referenced_values(programmer_values_) || referenced_attrs(programmer.attributes()) ||
      referenced_attrs(attributes_) || raw_span(programmer.raw_channels()) ||
      raw_span(channels_) || raw_span(tester_))
    return {false, "Unpatch: affected fixture or raw span has manual/programmer/tester values"};
  if (referenced_values(preview_values_) || referenced_attrs(preview_attributes_) ||
      raw_span(preview_channels_))
    return {false, "Unpatch: affected fixture or raw span has preview levels"};
  if ((highlight_on_ || solo_on_) &&
      (last_patch || (view_selection_kind_ == ObjectKind::Fixture && referenced_list(view_selection_))))
    return {false, "Unpatch: switch off Highlight/Solo before removing affected fixtures"};
  auto last_authored_values = last_output_;
  for (const int fixture : last_default_intensities_) last_authored_values.erase(fixture);
  if (referenced_values(last_authored_values) || referenced_attrs(last_attrs_) || raw_span(last_raw_))
    return {false, "Unpatch: affected fixture or raw span has live output"};
  for (const auto& [sequence, values] : tracked_)
    if (referenced_values(values))
      return {false, "Unpatch: affected fixture has tracked sequence levels"};
  for (const auto& [sequence, attrs] : tracked_attrs_)
    if (referenced_attrs(attrs))
      return {false, "Unpatch: affected fixture has tracked attribute levels"};
  for (const auto& [sequence, raw] : tracked_channels_)
    if (raw_span(raw))
      return {false, "Unpatch: affected span has tracked raw channel levels"};
  for (const auto& [sequence, seat] : seats_)
    if (referenced_values(seat.values()))
      return {false, "Unpatch: affected fixture has active fade levels"};
  for (const auto& [sequence, seat] : attr_seats_)
    if (referenced_attrs(seat.values()))
      return {false, "Unpatch: affected fixture has active attribute fades"};
  for (const auto& [sequence, seat] : channel_seats_)
    if (raw_span(seat.values()))
      return {false, "Unpatch: affected span has active raw fades"};

  PatchTable candidate = patch_;
  for (const auto* entry : removing)
    if (!candidate.erase(entry->fixture))
      return {false, "Unpatch: patch changed during validation"};
  if(!group_master_patch_change_allowed(candidate))return {false,"Unpatch: Group Master membership patch is bound; release assignment first"};
  patch_ = std::move(candidate);
  dirty_ = true;
  last_message_ = "Unpatched " + std::to_string(removing.size()) + " fixture(s)";
  return {true, last_message_};
}

ExecutorPriority Console::sequence_priority(int sequence) const {
  if(!executors_)return ExecutorPriority::LegacyMax;
  const auto active=playback_executor_.find(sequence);
  if(active!=playback_executor_.end()&&executors_->sequence_of(active->second)==sequence)
    return executors_->executors()[active->second].priority;
  // Direct sequence playback with a sole assigned executor can use that
  // assignment. Ambiguous shared slots have no inferred priority.
  std::optional<ExecutorPriority> only;
  for(const auto& e:executors_->executors())if(e.sequence==sequence) {
    if(only)return ExecutorPriority::LegacyMax;
    only=e.priority;
  }
  return only.value_or(ExecutorPriority::LegacyMax);
}

Console::PlaybackLevels Console::playback_levels() const {
  PlaybackLevels out;
  struct Value {double percent;ExecutorPriority priority;std::uint64_t stamp;};
  const auto merge=[&](const auto& seats,auto member,auto& values,auto& explicit_keys) {
    using Key=typename std::decay_t<decltype(values)>::key_type;
    std::map<Key,Value> winners;
    for(const auto& [sequence,seat]:seats) {
      const auto priority=sequence_priority(sequence);
      for(const auto& [key,level]:seat.values()) {
        double factor=sequence_master(sequence);
        if constexpr(std::is_same_v<Key,AttributeKey>)
          if(priority!=ExecutorPriority::LegacyMax&&!is_dimmer_attribute(key.second)) factor=1;
        const double percent=std::clamp(level*factor,0.0,100.0);
        std::uint64_t stamp=0;
        const auto seq_stamps=parameter_stamps_.find(sequence);
        if(seq_stamps!=parameter_stamps_.end()) {
          const auto& keys=seq_stamps->second.*member;
          const auto found=keys.find(key);
          if(found!=keys.end())stamp=found->second;
        }
        auto it=winners.find(key);
        if(it==winners.end() || priority>it->second.priority ||
           (priority==it->second.priority &&
            (priority==ExecutorPriority::LegacyMax?percent>it->second.percent:stamp>it->second.stamp)))
          winners.insert_or_assign(key,Value{percent,priority,stamp});
      }
    }
    for(const auto& [key,value]:winners) {
      values[key]=value.percent;
      if(value.priority!=ExecutorPriority::LegacyMax)explicit_keys.insert(key);
    }
  };
  merge(seats_,&ParameterStamps::fixtures,out.values.fixtures,out.explicit_fixtures);
  merge(channel_seats_,&ParameterStamps::channels,out.values.channels,out.explicit_channels);
  merge(attr_seats_,&ParameterStamps::attributes,out.values.attributes,out.explicit_attributes);
  return out;
}

namespace {
bool selection_object_kind(ObjectKind k){return k==ObjectKind::Filter||k==ObjectKind::Mask||k==ObjectKind::World||k==ObjectKind::Matricks;}
std::string encoded_selection_pools(const SavedSelectionPools& p){
  std::ostringstream out;std::string error;return write_selection_pools(out,p,error)?out.str():std::string{};
}
}
SavedSelectionPools Console::snapshot_selection_pools()const{
  auto states=selection_states_;
  if(selection_pools_.profiles.count(selection_state_.profile))states[selection_state_.profile]=selection_state_;
  return {selection_pools_,std::move(states),selection_attr_names_,selection_attr_indices_};
}
void Console::restore_selection_pools(SavedSelectionPools saved){
  selection_pools_=std::move(saved.pools);selection_states_=std::move(saved.states);
  selection_attr_names_=std::move(saved.attribute_names);selection_attr_indices_=std::move(saved.attribute_indices);
  selection_state_={};selection_state_.profile=0;selection_state_.selected_filter=selection_state_.selected_mask=selection_state_.selected_world=selection_state_.selected_matricks=0;
  if(!selection_pools_.profiles.empty())(void)set_selection_profile(selection_pools_.profiles.begin()->first);
  native_selection_baseline_.clear();
}
SelectionPoolResult Console::set_selection_profile(unsigned profile){
  if(selection_state_.profile!=profile)reset_programming_access_runtime();
  if(!selection_pools_.profiles.count(profile)){
    if(selection_pools_.profiles.count(selection_state_.profile))selection_states_[selection_state_.profile]=selection_state_;
    selection_state_.profile=profile;selection_state_.selected_mask=selection_state_.selected_matricks=0;
    selection_state_.matricks={};clear_temporary_filter(selection_state_);++selection_state_.filter_revision;
    return {false,"selection pools: User Profile unavailable"};
  }
  if(selection_state_.profile==profile)return {true,{}};
  if(selection_pools_.profiles.count(selection_state_.profile))selection_states_[selection_state_.profile]=selection_state_;
  if(auto it=selection_states_.find(profile);it!=selection_states_.end()){
     selection_state_=it->second;selection_state_.temporary_filter.reset();selection_state_.called_filter.reset();selection_state_.keep_temporary_until_clear=false;++selection_state_.filter_revision;
  }else
     (void)change_selection_profile(selection_pools_,selection_state_,profile);
  return {true,{}};
}
void Console::install_native_selection_pools(NativeSelectionPools decoded,std::vector<std::string> names,std::vector<std::uint32_t> ids,unsigned profile){
  // A native source without any pool roots cannot supply a native selection
  // profile. The existing local unrestricted programmer is a local baseline,
  // not a claim that native objects were decoded.
  if(decoded.status==NativeSelectionPools::State::Missing)decoded.pools=SelectionPools::factory(profile);
  else if(decoded.status==NativeSelectionPools::State::Ok){
    auto local=SelectionPools::factory(profile);
    if(!decoded.filters_present)decoded.pools.filters=std::move(local.filters);
    if(!decoded.worlds_present)decoded.pools.worlds=std::move(local.worlds);
    if(!decoded.profiles_present)decoded.pools.profiles=std::move(local.profiles);
  }
  if(decoded.status!=NativeSelectionPools::State::Ok&&decoded.status!=NativeSelectionPools::State::Missing)
    std::fprintf(stderr,"native selection pools unavailable: structural decode not verified\n");
  SavedSelectionPools saved; saved.pools=std::move(decoded.pools);saved.attribute_names=std::move(names);saved.attribute_indices=std::move(ids);
  for(const auto&[n,data]:saved.pools.profiles){(void)data;SelectionPoolState st;if(change_selection_profile(saved.pools,st,n).ok)saved.states.emplace(n,st);}
  restore_selection_pools(std::move(saved));if(selection_pools_.profiles.count(profile))(void)set_selection_profile(profile);
  native_selection_baseline_=encoded_selection_pools(snapshot_selection_pools());
}
void Console::note_public_selection_namespace(ObjectKind kind){access_.note_public_selection_namespace(kind);}
bool Console::unrestricted_filter()const{return access_.unrestricted_scope(programming_access_view());}
std::pair<Programmer,FilterDecision> Console::filtered_store_source(const Programmer& p)const{
 auto prepared=access_.prepare_store(programming_access_view(),p,true);
 if(!prepared.ok){prepared.filter.ok=false;prepared.filter.diagnostic=prepared.diagnostic;}
 return {std::move(prepared.programmer),std::move(prepared.filter)};
}
std::string Console::selection_access_error()const{return access_.guard(programming_access_view(),ProgrammingAccessRoute::Selection);}
Programmer::Result Console::filter_programmer_edit(Programmer& edited,const Programmer& before){
 return access_.commit_value_edit(programming_access_context(),edited,before);
}
void Console::sync_access_selection(const Programmer& programmer){
 if(highlight_on_||solo_on_){view_selection_=programmer.selection();view_selection_kind_=programmer.selection_kind();dirty_=true;}
}
Console::Result Console::selection_object_action(const Command& cmd,Programmer& programmer){
 const auto exact=[](const Selector& s){return s.ranges.size()==1&&s.ranges.front().from==s.ranges.front().to&&s.ranges.front().from>0?static_cast<unsigned>(s.ranges.front().from):0u;};
 const auto result=[](const SelectionPoolResult& r){return Result{r.ok,r.diagnostic};};
 if(cmd.kind==CommandKind::Select&&exact(cmd.target)){
   const auto slot=exact(cmd.target);
   switch(cmd.target.kind){
    case ObjectKind::Filter:return result(cmd.explicit_select?select_filter(selection_pools_,selection_state_,slot):call_filter(selection_pools_,selection_state_,slot));
    case ObjectKind::Mask:return result(select_mask(selection_pools_,selection_state_,slot));
    case ObjectKind::World:{
      const auto w=selection_pools_.worlds.find(slot);
      if(w!=selection_pools_.worlds.end()&&w->second.definition&&(!w->second.definition->all_fixtures||!w->second.definition->attributes.all)&&(solo_on_||preview_edit_))
        return {false,"Switch off Solo/Preview Edit before activating a restricted World"};
      auto r=access_.activate_world(programming_access_context(),slot,programmer);if(r.ok)sync_access_selection(programmer);return {r.ok,r.message};
    }
    case ObjectKind::Matricks:{auto r=access_.select_matricks_pool(programming_access_context(),slot,programmer);if(r.ok)sync_access_selection(programmer);return {r.ok,r.message};}
    default:break;
   }
 }
 if(cmd.kind==CommandKind::Store&&cmd.target.empty()&&exact(cmd.container)&&!cmd.block&&!cmd.cue_only&&!cmd.tracking_shield&&
    cmd.store_method==Command::StoreMethod::Overwrite){
   const auto slot=exact(cmd.container);
   if(cmd.container.kind==ObjectKind::World){auto r=access_.store_world(programming_access_context(),programmer,slot,{});return {r.ok,r.message};}
   if(cmd.container.kind==ObjectKind::Matricks){auto r=access_.store_matricks(programming_access_context(),slot,{});return {r.ok,r.message};}
 }
 // The disposable original Mask copy measurement verifies ordinary pool
 // Copy without activating either object. Keep unknown body definitions opaque.
 const auto kind=cmd.kind==CommandKind::Copy||cmd.kind==CommandKind::Move?cmd.container.kind:cmd.target.kind;
 const auto source=cmd.kind==CommandKind::Copy||cmd.kind==CommandKind::Move?exact(cmd.container):exact(cmd.target);
 const auto dest=exact(cmd.target);
 if(source&&(cmd.kind==CommandKind::Copy||cmd.kind==CommandKind::Label)){
   if(cmd.kind==CommandKind::Copy&&(!dest||kind!=cmd.target.kind||source==dest))return {false,"Selection pool Copy: name distinct exact slots of the same pool"};
   auto edit=[&](const auto& map,auto put)->Result{
     auto it=map.find(source);if(it==map.end()||!it->second.definition)return {false,"Selection pool object or decoded definition unavailable"};
     if(cmd.kind==CommandKind::Label&&it->second.locked)return {false,"Selection pool object is locked"};
     const auto r=put(cmd.kind==CommandKind::Copy?dest:source,cmd.kind==CommandKind::Copy?it->second.label:cmd.label,*it->second.definition,cmd.kind==CommandKind::Label);
     return {r.ok,r.ok?std::string(object_kind_name(kind))+(cmd.kind==CommandKind::Copy?" copied":" labeled"):r.diagnostic};
   };
   if(kind==ObjectKind::Filter)return edit(selection_pools_.filters,[&](unsigned slot,std::string name,FilterDefinition d,bool replace){return put_filter(selection_pools_,slot,std::move(name),std::move(d),replace);});
   if(kind==ObjectKind::World)return edit(selection_pools_.worlds,[&](unsigned slot,std::string name,WorldDefinition d,bool replace){return put_world(selection_pools_,slot,std::move(name),std::move(d),replace);});
   auto profile=selection_pools_.profiles.find(selection_state_.profile);
   if(profile==selection_pools_.profiles.end())return {false,"User Profile unavailable"};
   if(kind==ObjectKind::Mask)return edit(profile->second.masks,[&](unsigned slot,std::string name,MaskDefinition d,bool replace){return put_mask(selection_pools_,selection_state_.profile,slot,std::move(name),std::move(d),replace);});
   if(kind==ObjectKind::Matricks)return edit(profile->second.matricks,[&](unsigned slot,std::string name,MatricksDefinition d,bool replace){return put_matricks(selection_pools_,selection_state_.profile,slot,std::move(name),std::move(d),replace);});
 }
 return {false,"Selection pool: action unavailable; use supported Select/Call, Copy, Label or editor"};
}
Programmer::Result Console::apply_programmer(const Command& cmd, Programmer& programmer) {
  if(cmd.target.kind==ObjectKind::Layout||cmd.container.kind==ObjectKind::Layout||
      selection_object_kind(cmd.target.kind)||selection_object_kind(cmd.container.kind)||cmd.kind==CommandKind::MatricksAction||cmd.select_if_output)
    return programmer.set_command_result({true,""});
  if(cmd.kind==CommandKind::Clear)return access_.clear(programming_access_context(),programmer,cmd.clear_all);
  if(cmd.kind==CommandKind::Off&&(cmd.target.empty()||cmd.target.kind==ObjectKind::Fixture||cmd.target.kind==ObjectKind::Channel))
    return access_.off(programming_access_context(),programmer,cmd);
  const auto explicit_selection=[](ObjectKind k){return k==ObjectKind::Fixture||k==ObjectKind::Channel||k==ObjectKind::Group;};
  if(cmd.kind==CommandKind::Select&&explicit_selection(cmd.target.kind)){
    Programmer candidate=programmer;
    auto staged=candidate.apply(cmd,&patch_);if(!staged.ok)return programmer.set_command_result(staged);
    auto result=access_.commit_external_selection(programming_access_context(),candidate,programmer,cmd.target.kind);
    if(result.ok)programmer=std::move(candidate);
    return programmer.set_command_result(result);
  }
  const bool filtered_edit=cmd.kind==CommandKind::SetAt||(cmd.kind==CommandKind::Select&&cmd.target.kind==ObjectKind::Preset);
  if(filtered_edit){
    Programmer before=programmer,candidate=before;
    Programmer::Result staged;
    if(cmd.kind==CommandKind::SetAt&&(cmd.at.mode==AtMode::RelativeAdd||cmd.at.mode==AtMode::RelativeSub)){
      const auto base=playback_levels();staged=candidate.apply(cmd,&patch_,&base.values);
    }else staged=candidate.apply(cmd,&patch_);
    if(!staged.ok)return programmer.set_command_result(staged);
    const auto target=cmd.kind==CommandKind::SetAt&&explicit_selection(cmd.target.kind)&&!cmd.target.ranges.empty()?std::optional<ObjectKind>{cmd.target.kind}:std::nullopt;
    auto filtered=access_.commit_value_edit(programming_access_context(),candidate,before,target);
    if(!filtered.ok)return programmer.set_command_result(filtered);
    programmer=std::move(candidate);return filtered;
  }
  if(cmd.kind==CommandKind::Store&&cmd.container.kind==ObjectKind::Preset){
    auto [candidate,decision]=filtered_store_source(programmer);
    if(!decision.ok)return programmer.set_command_result({false,decision.diagnostic});
    if(candidate.empty())return programmer.set_command_result({false,"Filter permits no stored preset values"});
    // Filtered overwrite of a linked existing preset can erase excluded source
    // values. Until its native overwrite rules are measured, refuse this case.
    if(!unrestricted_filter()){
      if(cmd.container.ranges.size()!=1||cmd.container.ranges.front().from!=cmd.container.ranges.front().to||cmd.container.preset_addresses.size()>1)
        return programmer.set_command_result({false,"Restricted Filter: Store one exact preset"});
      int key=cmd.container.ranges.front().from;
      if(!cmd.container.preset_addresses.empty()){auto [t,n]=cmd.container.preset_addresses.front();if(Programmer::preset_key_valid(t,n))key=Programmer::preset_key(t,n);}
      if(programmer.presets().count(key))return programmer.set_command_result({false,"Restricted Filter: existing preset overwrite not verified; Update matching values or use a new slot"});
    }
    auto r=candidate.apply(cmd,&patch_);
    if(r.ok){programmer.set_presets(candidate.presets());finish_filter_use(selection_state_,decision,true);}
    return programmer.set_command_result(r);
  }
  if(cmd.kind==CommandKind::Store&&cmd.container.kind==ObjectKind::Group){
    auto prepared=access_.prepare_store(programming_access_view(),programmer,false);
    if(!prepared.ok)return programmer.set_command_result({false,prepared.diagnostic});
    if(const auto world=programming_world_policy();world&&!world->unrestricted())
      for(int n:cmd.container.numbers())if(programmer.groups().count(n))return programmer.set_command_result({false,"Restricted World: replacing an existing Group is not scoped; select Full"});
    auto result=prepared.programmer.apply(cmd,&patch_);
    if(result.ok){
      if(!group_master_group_change_allowed(programmer,prepared.programmer))return programmer.set_command_result({false,"Store Group: active Group Master membership is bound; release assignment before changing members"});
      programmer.set_groups(prepared.programmer.groups(),prepared.programmer.channel_groups());programmer.set_group_labels(prepared.programmer.group_labels());
      group_master_sync_programmer(programmer);
    }
    return programmer.set_command_result(result);
  }
  return programmer.apply(cmd,&patch_);
}

Console::Result Console::apply(const Command& cmd, Programmer& programmer) {
  if (!cmd.error.empty() && cmd.kind != CommandKind::Incomplete)
    return {false, cmd.error};
  if(cmd.kind==CommandKind::Stage6ObjectAction)return stage6_object_action(cmd,programmer);
  // The caller has applied the command to the programmer. Both view modes
  // follow changes in the current selection without modifying its values.
  if ((highlight_on_ || solo_on_) &&
      (view_selection_ != programmer.selection() ||
       view_selection_kind_ != programmer.selection_kind())) {
    view_selection_ = programmer.selection();
    view_selection_kind_ = programmer.selection_kind();
    dirty_ = true;
  }
  if (cmd.kind==CommandKind::Select && cmd.select_if_output) {
    if(auto error=selection_access_error();!error.empty())return {false,error};
    std::vector<int> fixtures,channels;
    for (const auto& [id,level]:last_output_) {
      if (level>0 && (patch_.size()==0 ||
          (patch_.find(id) && resolve_dimmer(patch_,id).kind!=DimmerKind::Unavailable)))
        fixtures.push_back(id);
    }
    for (const auto& [id,level]:last_raw_) if (level>0 && id>=1 && id<=512) channels.push_back(id);
    // One selection in the present model has exactly one namespace. Never
    // conflate a raw address with a fixture ID or discard half a mixed look.
    if (!fixtures.empty() && !channels.empty())
      return {false,"IfOutput: mixed fixture/raw-channel selection is not supported"};
    if (!channels.empty() && patch_.has_authored_channel_ids())
      return {false,"IfOutput: legacy raw output alongside logical Channels cannot be selected by public Channel IDs"};
    Command selection;
    selection.kind=CommandKind::Select;
    selection.target.kind=channels.empty()?ObjectKind::Fixture:ObjectKind::Channel;
    for (int id:channels.empty()?fixtures:channels) selection.target.ranges.push_back({id,id});
    Programmer candidate=programmer;
    const auto staged=candidate.apply(selection,&patch_);if(!staged.ok)return {false,staged.message};
    const auto result=access_.commit_external_selection(programming_access_context(),candidate,programmer,selection.target.kind);
    if(!result.ok)return {false,result.message};
    programmer=std::move(candidate);sync_access_selection(programmer);
    return {true,"IfOutput: "+std::to_string(programmer.selection().size())+" selected"};
  }
  if(cmd.kind==CommandKind::MatricksAction){
    if(!cmd.matricks_action)return {false,"MAtricks command unavailable"};
    auto r=access_.matricks_action(programming_access_context(),*cmd.matricks_action,programmer,cmd.matricks_default_keyword);
    if(r.ok)sync_access_selection(programmer);
    return {r.ok,r.message};
  }
  if(selection_object_kind(cmd.target.kind)||selection_object_kind(cmd.container.kind))return selection_object_action(cmd,programmer);
  if(cmd.target.kind==ObjectKind::Layout||cmd.container.kind==ObjectKind::Layout){
    const auto exact=[](const Selector& sel){return sel.ranges.size()==1&&sel.ranges.front().from==sel.ranges.front().to?sel.ranges.front().from:0;};
    const auto result=[](const LayoutResult& r){return Result{r.ok,r.message};};
    if(cmd.kind!=CommandKind::Select){if(auto error=programming_access_guard(ProgrammingAccessRoute::LayoutMutation);!error.empty())return {false,error};}
    if(cmd.kind==CommandKind::Select&&cmd.target.kind==ObjectKind::Layout&&exact(cmd.target))return result(layouts_.select(exact(cmd.target)));
    if(cmd.kind==CommandKind::Store&&cmd.container.kind==ObjectKind::Layout&&exact(cmd.container)&&cmd.target.empty()&&!cmd.block){
      if(cmd.store_method_explicit&&cmd.store_method!=Command::StoreMethod::Merge&&cmd.store_method!=Command::StoreMethod::Overwrite)return {false,"Layout Store supports Create, Merge or Overwrite"};
      const auto method=!cmd.store_method_explicit?LayoutStoreMethod::CreateOnly:cmd.store_method==Command::StoreMethod::Merge?LayoutStoreMethod::Merge:LayoutStoreMethod::Overwrite;
      return result(layouts_.store(exact(cmd.container),programmer,patch_,method));
    }
    if(cmd.kind==CommandKind::Delete&&cmd.target.kind==ObjectKind::Layout&&exact(cmd.target))return result(layouts_.erase(exact(cmd.target)));
    if(cmd.kind==CommandKind::Label&&cmd.target.kind==ObjectKind::Layout&&exact(cmd.target))return result(layouts_.label(exact(cmd.target),cmd.label));
    if((cmd.kind==CommandKind::Copy||cmd.kind==CommandKind::Move)&&cmd.container.kind==ObjectKind::Layout&&cmd.target.kind==ObjectKind::Layout&&exact(cmd.container)&&exact(cmd.target))
      return result(layouts_.copy(exact(cmd.container),exact(cmd.target),cmd.kind==CommandKind::Move));
    return {false,"Layout: name one valid object and supported action"};
  }
  if (cmd.kind==CommandKind::Select && cmd.target.kind==ObjectKind::Executor) {
    const auto nums=cmd.target.numbers();
    if (nums.size()!=1) return {false,"Select Executor: name one slot"};
    const int n=nums.front();
    if (executors_ && n>0) (void)executors_->make_physical_page_available(static_cast<std::size_t>(n-1)/ExecutorBank::kPhysicalPageSize);
    const auto index=executor_slot(n);
    if (!select_executor_slot(index)) return {false,"Select Executor: no such slot"};
    return {true,"Selected Executor "+std::to_string(n)};
  }
  if(cmd.kind==CommandKind::Delete||cmd.kind==CommandKind::Label||cmd.kind==CommandKind::Copy||cmd.kind==CommandKind::Move){
    const auto k=cmd.target.kind;
    if(k==ObjectKind::Group||k==ObjectKind::Preset){if(auto e=programming_access_guard(ProgrammingAccessRoute::WholePresetGroupEdit);!e.empty())return {false,e};}
    if(k==ObjectKind::Cue||k==ObjectKind::Sequence){if(auto e=programming_access_guard(ProgrammingAccessRoute::WholeCueEdit);!e.empty())return {false,e};}
    if(k==ObjectKind::Effect){if(auto e=programming_access_guard(ProgrammingAccessRoute::EffectAuthoring);!e.empty())return {false,e};}
  }
  switch (cmd.kind) {
  case CommandKind::Timing: {
    // The command carries which timing it is in `label`.
    //
    // With a cue selector (`Cue 3 Fade 2`) the timing belongs to that cue. Before
    // this was handled, the selector was parsed and then ignored, so the command
    // silently re-set the pending timing for the *next* Store instead -- the cue
    // the user named was never touched while the answer said it was set.
    if (cmd.target.kind == ObjectKind::Cue) {
      if(auto error=programming_access_guard(ProgrammingAccessRoute::WholeCueEdit);!error.empty())return {false,error};
      if (cmd.target.ranges.empty())
        return {false, "Timing: no cue number"};
      Selector s;
      s.kind = ObjectKind::Cue;
      s.ranges = cmd.target.ranges;
      const auto numbers = s.numbers();
      if (numbers.empty())
        return {false, "Timing: no cue number"};
      int changed = 0;
      for (const int n : numbers) {
        const auto it = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
          return c.number == n && c.sequence == implicit_cue_sequence();
        });
        if (it == cues_.end())
          continue;
        if (cmd.label == "fade")
          it->timing.fade = cmd.timing_seconds;
        else if (cmd.label == "delay")
          it->timing.delay = cmd.timing_seconds;
        else if (cmd.label=="outfade") it->timing.out_fade=cmd.timing_seconds;
        else if (cmd.label=="outdelay") it->timing.out_delay=cmd.timing_seconds;
        else
          return {false, "Timing: unknown kind"};
        ++changed;
      }
      if (changed == 0)
        return {false, "Timing: no such cue"};
      dirty_ = true;
      last_message_ = cmd.label + " " + std::to_string(cmd.timing_seconds) +
                      "s on " + std::to_string(changed) + " cue(s)";
      return {true, last_message_};
    }
    if (cmd.target.kind != ObjectKind::None)
      return {false, "Timing: only cues or a bare Fade/Delay are supported"};

    if (cmd.label == "fade")
      pending_timing_.fade = cmd.timing_seconds;
    else if (cmd.label == "delay")
      pending_timing_.delay = cmd.timing_seconds;
    else if (cmd.label=="outfade") pending_timing_.out_fade=cmd.timing_seconds;
    else if (cmd.label=="outdelay") pending_timing_.out_delay=cmd.timing_seconds;
    else
      return {false, "Timing: unknown kind"};
    last_message_ = cmd.label + " " + std::to_string(cmd.timing_seconds) + "s set for next Store";
    return {true, last_message_};
  }
  case CommandKind::Trigger: {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::WholeCueEdit);!error.empty())return {false,error};
    // How each cue starts. A trigger with no interval fires as soon as its condition
    // holds; with an interval it waits that long. Go clears any interval, because a
    // left-over number would look like a Time that is not being used.
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Trigger: needs a cue"};
    Selector s;
    s.kind = ObjectKind::Cue;
    s.ranges = cmd.target.ranges;
    const auto numbers = s.numbers();
    if (numbers.empty())
      return {false, "Trigger: no cue number"};
    int changed = 0;
    for (const int n : numbers) {
      const auto it = std::find_if(cues_.begin(), cues_.end(), [&](const StoredCue& c) {
        return c.number == n && c.sequence==implicit_cue_sequence();
      });
      if (it == cues_.end())
        continue;
      it->timing.trigger = cmd.trigger;
      it->timing.trigger_time = cmd.trigger == CueTrigger::Go ? std::nullopt
                                                              : cmd.trigger_time;
      ++changed;
    }
    if (changed == 0)
      return {false, "Trigger: no such cue"};
    dirty_ = true;
    const char* name = cmd.trigger == CueTrigger::Go     ? "Go"
                       : cmd.trigger == CueTrigger::Time ? "Time"
                                                          : "Follow";
    last_message_ = std::string("Trigger ") + name + " on " + std::to_string(changed) +
                    " cue(s)";
    return {true, last_message_};
  }
  case CommandKind::Store:
    if(auto error=selection_access_error();!error.empty())return {false,error};
    // `Store Group n` is handled by the programmer, which owns groups; the
    // console only deals with cues.
    // Groups and presets are owned by the programmer. An empty message means "not handled here,
    // keep the programmer's answer" -- the old explicit refusal overwrote a successful Store with
    // ok=0 and the same command immediately read the object back (audit R3 §4.2).
    if (cmd.container.kind == ObjectKind::Preset) {
      if(!programmer.last_ok())return {false,programmer.last_message()};
      refresh_cue_preset_links(programmer);
      return {true,""};
    }
    if (cmd.container.kind == ObjectKind::Group) return {programmer.last_ok(),programmer.last_ok()?std::string{}:programmer.last_message()};
    {
      if(!unrestricted_filter()&&(cmd.block||cmd.store_method==Command::StoreMethod::Remove||cmd.store_method==Command::StoreMethod::Release||cmd.store_method==Command::StoreMethod::StatusMerge))
        return {false,"Restricted Filter: this Store method's native layer behavior is not verified"};
      auto [filtered,decision]=filtered_store_source(programmer);
      if(!decision.ok)return {false,decision.diagnostic};
      auto r=store(cmd,filtered);finish_filter_use(selection_state_,decision,r.ok&&r.message.find(" 0 cue(s)")==std::string::npos);return r;
    }
  case CommandKind::Update:
    if(auto error=selection_access_error();!error.empty())return {false,error};
    if (cmd.container.kind==ObjectKind::Preset) {
      if(const auto world=programming_world_policy();world&&!world->unrestricted())return {false,"Restricted World: Update Preset may change links outside World; select Full"};
      if(cmd.cue_only || cmd.tracking_shield)
        return {false,"Update Preset: cue tracking mode is not applicable"};
      if (!cmd.target.empty() || cmd.container.ranges.size()!=1 ||
          cmd.container.ranges.front().from!=cmd.container.ranges.front().to)
        return {false,"Update Preset: name one exact preset"};
      int key=cmd.container.ranges.front().from;
      if (!cmd.container.preset_addresses.empty()) {
        const auto [type,slot]=cmd.container.preset_addresses.front();
        if (slot<=0 || !Programmer::preset_key_valid(type,slot)) return {false,"Update Preset: invalid address"};
        key=Programmer::preset_key(type,slot);
      } else if (!Programmer::flat_preset_number_valid(key)) return {false,"Update Preset: invalid address"};
      if (const auto error=validate_imported_levels(patch_,programmer.raw_values(),programmer.attributes());!error.empty())
        return {false,error};
      auto [filtered,decision]=filtered_store_source(programmer);
      if(!decision.ok)return {false,decision.diagnostic};
      const auto count=filtered.update_preset_original(key);
      if (!count) return {false,"Update Preset: no matching original content"};
      programmer.set_presets(filtered.presets());finish_filter_use(selection_state_,decision,true);
      refresh_cue_preset_links(programmer);
      return {true,"Updated preset "+Programmer::preset_address_text(key)};
    }
    {
      if(!unrestricted_filter()&&(cmd.cue_only||cmd.tracking_shield))return {false,"Restricted Filter: cue tracking shields not verified"};
      auto [filtered,decision]=filtered_store_source(programmer);
      if(!decision.ok)return {false,decision.diagnostic};
      auto r=update(cmd,filtered);finish_filter_use(selection_state_,decision,r.ok);return r;
    }
  case CommandKind::PlaybackFunction: {
    if (cmd.target.empty() && cmd.playback_function == ButtonFunction::Pause)
      return pause_sequence(implicit_cue_sequence(), cmd.playback_switch);
    if (cmd.target.ranges.empty())
      return {false, "Playback function needs a target"};
    std::vector<std::size_t> indices;
    for (int number : cmd.target.numbers()) {
      if (number <= 0)
        return {false, "Playback function: invalid object number"};
      if (cmd.target.kind == ObjectKind::Sequence) {
        if (cmd.playback_function != ButtonFunction::Pause)
          return {false, "Only Pause is supported on sequences here"};
        if (!sequence_active(number))
          return {false, "Pause: sequence is not running"};
        continue;
      }
      const auto index = executor_slot(number);
      if (!executors_ || index >= executors_->size() || executors_->sequence_of(index) <= 0)
        return {false, "Executor " + std::to_string(number) + ": no assigned sequence"};
      if (std::find(indices.begin(), indices.end(), index) == indices.end())
        indices.push_back(index);
    }
    if (cmd.target.kind == ObjectKind::Sequence) {
      Result result;
      for (int number : cmd.target.numbers())
        result = pause_sequence(number, cmd.playback_switch);
      return result;
    }
    Result result;
    std::size_t performed = 0;
    for (const auto index : indices) {
      result = executor_action(index, cmd.playback_function, cmd.playback_switch);
      if (!result.ok) {
        if (performed != 0)
          result.message += " (" + std::to_string(performed) + " earlier executor(s) changed)";
        return result;
      }
      ++performed;
    }
    return result;
  }
  case CommandKind::Go:
  case CommandKind::Goto: {
    if(cmd.target.kind==ObjectKind::Effect){
      if(cmd.kind==CommandKind::Goto)return {false,"Goto Effect has no cue list"};
      const auto requested=cmd.target.numbers();if(requested.empty())return {false,"Go Effect needs a number"};
      const std::set<int> ids(requested.begin(),requested.end());
      for(int id:ids)if(!effects_.find(id))return {false,"No executable local Effect "+std::to_string(id)};
      for(int id:ids)(void)effects_.set_active(id,true);
      dirty_=true;last_message_="Started "+std::to_string(ids.size())+" effect(s)";return {true,last_message_};
    }
    // `Go Timer N` starts a timer; timers are not cues and do not touch seats_/playheads_.
    if (cmd.target.kind == ObjectKind::Timer) {
      if (cmd.target.ranges.empty())
        return {false, "Go Timer needs a number"};
      const int number = cmd.target.ranges.front().from;
      auto found = timers_.find(number);
      if (found == timers_.end()) {
        return {false, "Timer " + std::to_string(number) +
                           " does not exist (create it with Assign Timer N /param = value)"};
      }
      auto& t = found->second;
      if (t.running)
        return {true, "Timer " + std::to_string(number) + ": already running"};
      if (t.countdown && t.elapsed >= t.countdown_time)
        t.elapsed = 0.0;
      t.running = true;
      t.paused = false;
      dirty_ = true;
      last_message_ = "Timer " + std::to_string(number) + ": running";
      return {true, last_message_};
    }
    // `Go Sequence 2 Cue 1` names both. `Go Sequence 3` names only the sequence
    // and means "next cue of sequence 3". A bare cue follows the selected
    // assignment, and cannot start another sequence from a selected empty slot.
    int seq = implicit_cue_sequence();
    std::optional<std::size_t> addressed_executor;
    // `Goto Cue 5 Executor 201`: the executor decides WHICH sequence the cue number belongs to.
    // Checked first because it is the most specific thing the operator named -- letting the generic
    // "sequence 1" default win here would jump cue 5 of the wrong sequence, which is the exact
    // confusion Goto exists to avoid.
    if (cmd.executor.kind == ObjectKind::Executor && !cmd.executor.ranges.empty()) {
      const int executor_number = cmd.executor.ranges.front().from;
      if (executors_ == nullptr)
        return {false, "Goto Executor: no executor bank in this session"};
      const std::size_t index = executor_slot(executor_number);
      if (index >= executors_->size())
        return {false, "Goto Executor " + std::to_string(executor_number) +
                           ": no such executor"};
      const int assigned = executors_->sequence_of(index);
      if (assigned <= 0)
        return {false, "Goto Executor " + std::to_string(executor_number) +
                           ": no sequence assigned"};
      seq = assigned;
      addressed_executor = index;
    } else if (cmd.container.kind == ObjectKind::Sequence && !cmd.container.ranges.empty())
      seq = cmd.container.ranges.front().from;
    else if (cmd.target.kind == ObjectKind::Sequence && !cmd.target.ranges.empty())
      seq = cmd.target.ranges.front().from;
    else if (cmd.target.kind == ObjectKind::Executor && !cmd.target.ranges.empty()) {
      if (cmd.kind == CommandKind::Goto)
        return {false, "Goto needs a cue number"};
      const auto n = cmd.target.ranges.front().from;
      if (n <= 0)
        return {false, "Go: invalid executor"};
      const auto index = executor_slot(n);
      return executor_action(index, ButtonFunction::Go);
    }
    const bool sequence_only = cmd.target.kind == ObjectKind::Sequence;
    // A resolved executor behaves exactly like `Go Sequence N`: advance to its next cue. The
    // executor branch above already turned the number into a sequence, so the "only cues" refusal
    // below must not fire for it.
    const bool executor_only = cmd.target.kind == ObjectKind::Executor;
    // GOTO means "go to exactly this cue". It has no "advance" form: `Goto` with nothing named is
    // an incomplete command, not a request for the next cue. Letting it fall through the advance
    // branch below made `Goto Sequence 1` silently behave like `Go` -- the one thing Goto must not
    // do. Refused here so the operator is told the argument is missing.
    if (cmd.kind == CommandKind::Goto &&
        (cmd.target.empty() || sequence_only || executor_only))
      return {false, "Goto needs a cue number, e.g. Goto Cue 5 (use Go to advance)"};
    // Go with no number advances to the next cue after THIS sequence's playhead. Using the
    // shared playhead made `Go Sequence 2` search past sequence 1's position.
    const auto playhead_it = playheads_.find(seq);
    const int seq_playhead = playhead_it != playheads_.end() ? playhead_it->second : 0;
    if (cmd.target.empty() || sequence_only || executor_only) {
      const auto next = adjacent_cue(seq, seq_playhead, true);
      if (next == 0)
        return {false, "Go: no cue after " + std::to_string(seq_playhead) + " in sequence " +
                           std::to_string(seq)};
      // Advancing to the next cue is GO's own behaviour and only Go can do it: a Goto that finds
      // nothing must refuse, not slide to the following cue.
      const auto result=go(seq,next,last_now_,"Go");
      if(executors_&&cmd.target.empty()&&cmd.container.empty()&&selected_executor_slot_&&executors_->sequence_of(*selected_executor_slot_)==seq)
        record_timecode_event(timecode_record_button(*executors_,*selected_executor_slot_,ButtonFunction::Go,result.ok));
      return result;
    }
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Go: only cues can be triggered"};
    // Name the verb the operator typed, so a failed Goto does not report itself as a Go.
    const auto result = go(seq, cmd.target.ranges.front().from, last_now_,
                           cmd.kind == CommandKind::Goto ? "Goto" : "Go",cmd.goto_snap);
    if (result.ok && addressed_executor) {
      set_sequence_master(seq, executors_->authored_fader(*addressed_executor));
      playback_executor_[seq]=*addressed_executor;
      last_go_executor_ = static_cast<int>(*addressed_executor);
    }
    if(executors_){auto target=addressed_executor;if(!target&&cmd.container.empty()&&selected_executor_slot_&&executors_->sequence_of(*selected_executor_slot_)==seq)target=selected_executor_slot_;
      if(target)record_timecode_event(timecode_record_goto(*executors_,*target,cmd.target.ranges.front().from,result.ok,cmd.goto_snap));}
    return result;
  }
  case CommandKind::Empty:
    return {true, {}};
  case CommandKind::Delete: {
    // §C5/C6: Delete must work on the same objects Copy/Move do, or the operator can duplicate a member
    // and never be rid of it. Each branch names the object it deleted, so a success is not inferred from
    // the absence of an error.
    if(cmd.target.kind==ObjectKind::Group){
      Programmer candidate=programmer;std::size_t removed=0;
      for(int n:cmd.target.numbers())removed+=candidate.delete_group(n);
      if(!removed)return {false,"Delete Group: no stored group"};
      if(!group_master_group_change_allowed(programmer,candidate))return {false,"Delete Group: active Group Master membership is bound; release assignment first"};
      programmer=std::move(candidate);group_master_sync_programmer(programmer);
      last_message_="Deleted "+std::to_string(removed)+" group(s)";
      return {true,last_message_};
    }
    if (cmd.target.kind == ObjectKind::Preset) {
      // A typed address (`Delete Preset 5.1`) names slot 1 of type 5, NOT flat preset 5. The
      // parser keeps the address in preset_addresses; using ranges.front() here deleted an
      // unrelated flat preset 5 (measured: preset 5 and pv 1 37 vanished).
      std::vector<int> keys;
      if (!cmd.target.preset_addresses.empty()) {
        for (const auto& [type, slot] : cmd.target.preset_addresses) {
          // Validate BEFORE any mutation: an out-of-range slot used to wrap into another type's
          // key (audit R3 P0-A: typed 5.1001 == typed 6.1).
          if (!Programmer::preset_key_valid(type, slot))
            return {false, "Delete Preset " + std::to_string(type) + "." + std::to_string(slot) +
                               " is out of range (type 0.." +
                               std::to_string(Programmer::kMaxType) + ", slot 0.." +
                               std::to_string(Programmer::kSlotStride - 1) + ")"};
          keys.push_back(Programmer::preset_key(type, slot));
        }
      } else if (!cmd.target.ranges.empty()) {
        keys = cmd.target.numbers();
        for (const int n : keys) {
          if (!Programmer::flat_preset_number_valid(n))
            return {false, "Delete Preset " + std::to_string(n) +
                               " is out of range (flat presets are 0.." +
                               std::to_string(Programmer::kTypedPresetBase - 1) +
                               "; typed addresses use t.s)"};
        }
      }
      if (keys.empty())
        return {false, "Delete: no preset number"};
      std::size_t removed = 0;
      for (const int n : keys)
        removed += programmer.delete_preset(n);
      if (removed == 0) {
        return {false, "Delete Preset: preset " +
                           (cmd.target.preset_addresses.empty()
                                ? (cmd.target.ranges.empty()
                                       ? std::string("0")
                                       : std::to_string(cmd.target.ranges.front().from))
                                : Programmer::preset_address_text(keys.front())) +
                           " has no stored values in this port, so there is nothing to delete"};
      }
      refresh_cue_preset_links(programmer);
      last_message_ = "Deleted " + std::to_string(removed) + " preset(s)";
      return {true, last_message_};
    }
    if (cmd.target.kind == ObjectKind::Sequence) {
      if (cmd.target.ranges.empty())
        return {false, "Delete: no sequence number"};
      std::size_t removed_total = 0;
      for (const int seq : cmd.target.numbers()) {
        const auto before = cues_.size();
        cues_.erase(std::remove_if(cues_.begin(), cues_.end(),
                                   [&](const StoredCue& c) { return c.sequence == seq; }),
                    cues_.end());
        const auto removed_here = before - cues_.size();
        if (removed_here != 0) static_cast<void>(release_sequence(seq));
        removed_total += removed_here;
      }
      if (removed_total == 0)
        return {false, "Delete Sequence: no sequence " +
                           std::to_string(cmd.target.ranges.front().from)};
      last_message_ = "Deleted " + std::to_string(removed_total) + " cue(s) with the sequence";
      return {true, last_message_};
    }
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Delete: cues, presets and sequences can be deleted"};
    if (cmd.target.ranges.empty())
      return {false, "Delete: no cue number"};
    // Which sequence the cue lives in. `Delete Sequence 95 Cue 1` names it in the
    // container; a bare cue follows the selected assignment. The historical
    // sequence-1 default applies only when no physical executor is selected.
    int seq_for_delete = implicit_cue_sequence();
    if (cmd.container.kind == ObjectKind::Sequence && !cmd.container.ranges.empty())
      seq_for_delete = cmd.container.ranges.front().from;
    Selector s;
    s.kind = ObjectKind::Cue;
    s.ranges = cmd.target.ranges;
    std::size_t removed = 0;
    for (int n : s.numbers())
      removed += delete_cue(seq_for_delete, n);
    if (removed == 0)
      return {false, "Delete: no such cue"};
    last_message_ = "Deleted " + std::to_string(removed) + " cue(s) from sequence " +
                    std::to_string(seq_for_delete);
    return {true, last_message_};
  }
  case CommandKind::Label: {
    // `Label Group N "name"`. Groups are named in almost every real show ("back
    // truss", "floor"), so refusing here meant the operator could store a selection
    // and never recognise it again. The label lives in the programmer because that
    // is where the groups are.
    if (cmd.target.kind == ObjectKind::Group) {
      if (cmd.target.ranges.empty())
        return {false, "Label: no group number"};
      const int number = cmd.target.ranges.front().from;
      if (programmer.group_members(number).empty())
        return {false, "Label: group " + std::to_string(number) + " does not exist"};
      programmer.label_group(number, cmd.label);group_master_sync_programmer(programmer);sync_group_master_bank();
      last_message_ = "Labelled group " + std::to_string(number);
      return {true, last_message_};
    }
    if (cmd.target.kind == ObjectKind::Preset) {
      // §A1: `Label Preset 1.2 "red"`. The preset pool is the largest pool in a real show, and this
      // used to refuse while Group worked -- not because a preset cannot be named, but because no store
      // existed. A typed address and a flat number resolve to different keys, so 1.2 and 12 stay apart.
      if (cmd.target.ranges.empty() && cmd.target.preset_addresses.empty())
        return {false, "Label: no preset number"};
      // Prefer the TYPED address when the operator typed one: `1.2` means preset 1.2, not preset 1.
      int key = 0;
      if (!cmd.target.preset_addresses.empty()) {
        const auto& pa = cmd.target.preset_addresses.front();
        if (!Programmer::preset_key_valid(pa.first, pa.second))
          return {false, "Label Preset " + std::to_string(pa.first) + "." + std::to_string(pa.second) +
                             " is out of range (type 0.." +
                             std::to_string(Programmer::kMaxType) + ", slot 0.." +
                             std::to_string(Programmer::kSlotStride - 1) + ")"};
        key = Programmer::preset_key(pa.first, pa.second);
      } else {
        key = cmd.target.ranges.front().from;
        if (!Programmer::flat_preset_number_valid(key))
          return {false, "Label Preset " + std::to_string(key) +
                             " is out of range (flat presets are 0.." +
                             std::to_string(Programmer::kTypedPresetBase - 1) +
                             "; typed addresses use t.s)"};
      }
      if (programmer.presets().find(key) == programmer.presets().end())
        return {false, "Label: preset does not exist"};
      programmer.label_preset(key, cmd.label);
      last_message_ = "Labelled preset " + Programmer::preset_address_text(key);
      return {true, last_message_};
    }
    if (cmd.target.kind != ObjectKind::Cue)
      return {false, "Label: only cues, groups and presets can be labelled"};
    if (cmd.target.ranges.empty())
      return {false, "Label: no cue number"};
    if (!label_cue(implicit_cue_sequence(), cmd.target.ranges.front().from, cmd.label))
      return {false, "Label: no such cue"};
    last_message_ = "Labelled cue " + std::to_string(cmd.target.ranges.front().from);
    return {true, last_message_};
  }
  case CommandKind::Copy:
  case CommandKind::Move: {
    const bool move = cmd.kind == CommandKind::Move;
    const char* verb = move ? "Move" : "Copy";

    // §C5/C6 for GROUPS. Groups already exist in the Programmer, so refusing them was a limit of
    // the command path, not of the model. `Copy Group 1 At Group 2` uses the same source and
    // destination ranges as the cue form.
    if (cmd.target.kind == ObjectKind::Group) {
      if (cmd.container.ranges.empty() || cmd.target.ranges.empty())
        return {false, std::string(verb) + " Group: needs a source and a destination group"};
      const int from = cmd.container.ranges.front().from;
      const int to = cmd.target.ranges.front().from;
      Programmer candidate=programmer;
      const std::size_t outcome = candidate.copy_group(from, to, move);
      if (outcome == 0)
        return {false, std::string(verb) + " Group: no such group " + std::to_string(from)};
      if (outcome == 2) {
        last_message_ =
            std::string(verb) + " Group " + std::to_string(from) + " -> itself: nothing to do";
        return {true, last_message_};
      }
      if(!group_master_group_change_allowed(programmer,candidate))return {false,"Copy/Move Group: active Group Master membership is bound; release assignment first"};
      programmer=std::move(candidate);group_master_sync_programmer(programmer);
      last_message_ = std::string(move ? "Moved" : "Copied") + " group " +
                      std::to_string(from) + " -> " + std::to_string(to);
      // C6: an occupied destination is replaced and the operator is TOLD.
      if (outcome == 3)
        last_message_ += " (replaced the existing group " + std::to_string(to) + ")";
      return {true, last_message_};
    }

    // §C5/C6 for EXECUTORS. An executor here is a SLOT in the bank holding a sequence link, so copying
    // one copies that link. Refusing was a limit of the command path: sequence_of() and
    // assign_sequence() already exist and are what Assign itself uses.
    if (cmd.target.kind == ObjectKind::Executor) {
      if (executors_ == nullptr)
        return {false, std::string(verb) + " Executor: no executor bank in this view"};
      const int from = cmd.container.ranges.front().from;
      const int to = cmd.target.ranges.front().from;
      if (from < 1 || to < 1)
        return {false, std::string(verb) + " Executor: executor numbers start at 1"};
      if (from == to) {
        last_message_ = std::string(move ? "Move" : "Copy") + " executor " +
                        std::to_string(from) + " -> itself: nothing to do";
        return {true, last_message_};
      }
      const auto src = executor_slot(from);
      const auto dst = executor_slot(to);
      if (src >= executors_->size())
        return {false, std::string(verb) + " Executor: no executor " + std::to_string(from)};
      if (dst >= executors_->size())
        return {false, std::string(verb) + " Executor: no executor " + std::to_string(to)};
      if (src == dst)
        return {true,"Same executor slot: nothing to do"};
      if (executors_->flashing(src) || executors_->flashing(dst))
        return {false, "Release Flash before copying or moving executors"};
      const int seq = executors_->sequence_of(src);
      // An executor pointing at nothing has nothing to copy: reporting a copy would leave the operator
      // with a destination that still plays nothing.
      if (seq <= 0)
        return {false, std::string(verb) + " Executor: executor " + std::to_string(from) +
                           " has no sequence assigned, so there is nothing to copy"};
      const bool replaced = executors_->sequence_of(dst) > 0;
      if (!executors_->assign_sequence(dst, seq))
        return {false, std::string(verb) + " Executor: assignment refused"};
      static_cast<void>(executors_->assign_button(dst, executors_->executors()[src].button_function));
      static_cast<void>(executors_->assign_priority(dst,executors_->executors()[src].priority));
      executors_->set_fader(dst, executors_->authored_fader(src));
      // A MOVE clears the source; a COPY leaves it, which is legal on the desk (several executors may
      // drive one sequence).
      if (move) {
        static_cast<void>(executors_->clear_assignment(src));
        static_cast<void>(executors_->assign_button(src, ButtonFunction::Go));
      }
      dirty_ = true;
      last_message_ = std::string(move ? "Moved" : "Copied") + " executor " +
                      std::to_string(from) + " -> " + std::to_string(to) + " (sequence " +
                      std::to_string(seq) + ")";
      if (replaced)
        last_message_ += " (replaced the existing assignment on " + std::to_string(to) + ")";
      return {true, last_message_};
    }

    if (cmd.target.kind != ObjectKind::Cue && cmd.target.kind != ObjectKind::Preset &&
        cmd.target.kind != ObjectKind::Sequence)
      return {false, std::string(verb) + ": only cues, groups, presets and sequences are supported"};
    if (cmd.container.ranges.empty() || cmd.target.ranges.empty())
      return {false, "Copy/Move: needs a source and a destination"};

    // §C5/C6 for PRESETS.
    if (cmd.target.kind == ObjectKind::Preset) {
      // Same address rule as Delete: `Copy Preset 5.1 At Preset 6.1` moves the typed address,
      // never flat 5 -> 6.
      const auto preset_sel_key = [&](const Selector& sel, const char* role, bool& ok,
                                      std::string& why) -> int {
        if (!sel.preset_addresses.empty()) {
          const auto& pa = sel.preset_addresses.front();
          if (!Programmer::preset_key_valid(pa.first, pa.second)) {
            why = std::string(verb) + " Preset " + role + " " + std::to_string(pa.first) + "." +
                  std::to_string(pa.second) + " is out of range (type 0.." +
                  std::to_string(Programmer::kMaxType) + ", slot 0.." +
                  std::to_string(Programmer::kSlotStride - 1) + ")";
            ok = false;
            return -1;
          }
          return Programmer::preset_key(pa.first, pa.second);
        }
        const int n = sel.ranges.empty() ? 0 : sel.ranges.front().from;
        if (!Programmer::flat_preset_number_valid(n)) {
          why = std::string(verb) + " Preset " + role + " " + std::to_string(n) +
                " is out of range (flat presets are 0.." +
                std::to_string(Programmer::kTypedPresetBase - 1) +
                "; typed addresses use t.s)";
          ok = false;
          return -1;
        }
        return n;
      };
      bool address_ok = true;
      std::string address_error;
      const int from = preset_sel_key(cmd.container, "source", address_ok, address_error);
      const int to = preset_sel_key(cmd.target, "destination", address_ok, address_error);
      if (!address_ok)
        return {false, address_error};
      const auto src=programmer.presets().find(from),dst=programmer.presets().find(to);
      const bool src_scoped=src!=programmer.presets().end()&&src->second.scope!=PresetScope::Legacy;
      const bool dst_scoped=dst!=programmer.presets().end()&&dst->second.scope!=PresetScope::Legacy;
      if(from!=to&&(src_scoped||dst_scoped)){
        int from_type=0,from_slot=0,to_type=0,to_slot=0;
        if(!src_scoped||dst!=programmer.presets().end()||
           !Programmer::preset_address_of(from,from_type,from_slot)||
           !Programmer::preset_address_of(to,to_type,to_slot)||from_type!=to_type||to_slot<=0)
          return {false,"Scoped preset Copy/Move requires empty slot of same preset type"};
      }
      const std::size_t outcome = programmer.copy_preset(from, to, move);
      if (outcome == 0)
        // §C5/C6 honesty: this port decodes preset NUMBERS and NAMES from the show (they appear in the
        // preset pool) but not their stored values, so the programmer's preset store starts empty.
        // "no such preset" would then read as "the show has no preset 1", which is false -- the show
        // may well have it. Say where the lookup happened instead of blaming the show.
        return {false, std::string(verb) + " Preset: preset " +
                           Programmer::preset_address_text(from) +
                           " has no stored values in this port (the show's preset levels are not "
                           "decoded), so there is nothing to copy"};
      if (move && from!=to)
        for (auto& cue:cues_) cue.preset_links.rekey(from,to);
      refresh_cue_preset_links(programmer);
      last_message_ = std::string(move ? "Moved" : "Copied") + " preset " +
                      Programmer::preset_address_text(from) + " -> " +
                      Programmer::preset_address_text(to);
      if (outcome == 2) {
        last_message_ += ": itself, nothing to do";
        return {true, last_message_};
      }
      if (outcome == 3)
        last_message_ += " (replaced the existing preset " +
                         Programmer::preset_address_text(to) + ")";
      return {true, last_message_};
    }

    // §C5/C6 for SEQUENCES. A sequence here is the set of cues carrying that sequence number, so
    // copying one means copying every cue and renumbering the copies. Refusing was a limit of the
    // command path: the cues are all present.
    if (cmd.target.kind == ObjectKind::Sequence) {
      const int from = cmd.container.ranges.front().from;
      const int to = cmd.target.ranges.front().from;
      if (from == to) {
        last_message_ = std::string(move ? "Move" : "Copy") + " sequence " +
                        std::to_string(from) + " -> itself: nothing to do";
        return {true, last_message_};
      }
      std::vector<StoredCue> moving;
      for (const auto& c : cues_)
        if (c.sequence == from)
          moving.push_back(c);
      if (moving.empty())
        return {false, std::string(verb) + " Sequence: no sequence " + std::to_string(from)};
      // A destination that already has cues is REPLACED and reported (§C6). Clearing it first keeps a
      // sequence a SET rather than a merge of two sequences' cues.
      const bool replaced = std::any_of(cues_.begin(), cues_.end(),
                                        [&](const StoredCue& c) { return c.sequence == to; });
      if (replaced)
        cues_.erase(std::remove_if(cues_.begin(), cues_.end(),
                                   [&](const StoredCue& c) { return c.sequence == to; }),
                    cues_.end());
      for (auto c : moving) {
        c.sequence = to;
        cues_.push_back(c);
      }
      if (move)
        cues_.erase(std::remove_if(cues_.begin(), cues_.end(),
                                   [&](const StoredCue& c) { return c.sequence == from; }),
                    cues_.end());
      last_message_ = std::string(move ? "Moved" : "Copied") + " sequence " +
                      std::to_string(from) + " -> " + std::to_string(to) + " (" +
                      std::to_string(moving.size()) + " cue(s))";
      if (replaced)
        last_message_ += " (replaced the existing sequence " + std::to_string(to) + ")";
      return {true, last_message_};
    }

    if (cmd.target.kind != ObjectKind::Cue)
      return {false, std::string(verb) + ": only cues, groups, presets and sequences are supported"};
    if (cmd.container.ranges.empty() || cmd.target.ranges.empty())
      return {false, "Copy/Move: needs a source and a destination cue"};
    const int from = cmd.container.ranges.front().from;
    const int to = cmd.target.ranges.front().from;
    const std::size_t outcome = copy_cue(implicit_cue_sequence(), from, to, move);
    if (outcome == 0)
      return {false, std::string(move ? "Move" : "Copy") + ": no such cue " +
                         std::to_string(from)};
    if (outcome == 2) {
      // Source and destination are the same cue: say so instead of claiming it is missing.
      last_message_ = std::string(move ? "Move" : "Copy") + " cue " + std::to_string(from) +
                      " -> itself: nothing to do";
      return {true, last_message_};
    }
    last_message_ = std::string(move ? "Moved" : "Copied") + " cue " +
                    std::to_string(from) + " -> " + std::to_string(to);
    // C6: an occupied destination is REPLACED, and the operator is told. A silent overwrite of a
    // cue is the conflict the spec says must be handled rather than ignored.
    if (outcome == 3)
      last_message_ += " (replaced the existing cue " + std::to_string(to) + ")";
    return {true, last_message_};
  }
  case CommandKind::StagePosition: {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::PatchMutation);!error.empty())return {false,error};
    const PatchEntry* found = nullptr;
    for (const auto& entry : patch_.entries()) {
      if ((entry.fixture_id ? entry.fixture_id : static_cast<unsigned>(entry.fixture)) !=
          static_cast<unsigned>(cmd.stage_fixture)) continue;
      if(found) return {false,"StagePosition: ambiguous fixture ID"};
      found=&entry;
    }
    if(!found || cmd.stage_fixture<=0) return {false,"StagePosition: fixture is not patched"};
    auto entry=*found;
    if(cmd.stage_auto) entry.stage_position.reset();
    else entry.stage_position=StagePlacement{cmd.stage_x,cmd.stage_y,cmd.stage_z,cmd.stage_yaw,cmd.stage_pitch};
    if(!patch_.set(entry)) return {false,patch_.error()};
    return {true,cmd.stage_auto?"StagePosition: automatic preview layout":"StagePosition: preview placement saved"};
  }
  case CommandKind::Patch: {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::PatchMutation);!error.empty())return {false,error};
    if (!cmd.error.empty())
      return {false, cmd.error};
    if (cmd.target.kind != ObjectKind::Fixture || cmd.target.ranges.size() != 1 ||
        cmd.target.ranges.front().from != cmd.target.ranges.front().to)
      return {false, "Patch: needs one fixture number"};
    const int fixture = cmd.target.ranges.front().from;
    const PatchEntry* previous = patch_.find(fixture);
    // Copy every identity field and the actual footprint; moving a fixture does not
    // recreate it or reinterpret its native/custom channel layout.
    PatchEntry entry = previous ? *previous : PatchEntry{};
    entry.fixture = fixture;
    entry.universe = cmd.patch_universe;
    entry.address = cmd.patch_address;
    const std::string old_type = patch_.type_of(fixture);
    std::string new_type = old_type;
    const FixtureProfile* profile = nullptr;
    if (!cmd.patch_type.empty()) {
      profile = find_profile(cmd.patch_type);
      if (!profile)
        return {false, "Patch: unknown fixture type " + cmd.patch_type};
      new_type = profile->name;
    } else {
      profile = find_profile(old_type);
    }
    const bool type_changed = new_type != old_type &&
                              !(profile && find_profile(old_type) == profile);
    if (profile && cmd.patch_has_footprint) {
      const auto min = profile->footprint();
      if ((profile->imported && cmd.patch_footprint < min) ||
          (!profile->imported && cmd.patch_footprint != min &&
           (type_changed || !cmd.patch_type.empty() || !previous || cmd.patch_footprint != previous->footprint)))
        return {false, "Patch: explicit footprint disagrees with fixture type (minimum " +
                           std::to_string(min) + ")"};
    }
    if (type_changed) {
      entry.footprint = cmd.patch_has_footprint ? cmd.patch_footprint : profile->footprint();
    } else if (cmd.patch_has_footprint) {
      entry.footprint = cmd.patch_footprint;
    }
    if (profile && profile->imported && entry.footprint < profile->footprint())
      return {false, "Patch: imported fixture footprint does not cover its declared offsets"};
    if (previous && !type_changed && entry.footprint < previous->footprint) {
      for (const auto& [key, name] : patch_.channel_attributes())
        if (key.first == fixture && key.second >= entry.footprint)
          return {false, "Patch: resized footprint would discard mapped attribute " + name};
    }
    // A profile replacement cannot silently discard a recorded attribute look or
    // alter how a staged colour is interpreted. There is no native conversion of
    // fixture modes/attribute identifiers here, so refuse replacement until those
    // looks are removed. A pure address move retains them unchanged.
    if (previous && type_changed) {
      for(const auto& [key,preset]:programmer.presets()){
        if(preset.scope==PresetScope::Legacy)continue;
        if(preset.values.count(fixture))
          return {false,"Patch: fixture type used by scoped preset"};
        for(const auto& cue:cues_){
          const auto it=cue.preset_links.dimmers.find(fixture);
          if(it!=cue.preset_links.dimmers.end()&&it->second.preset==key)
            return {false,"Patch: fixture type used by scoped cue link"};
        }
        const auto live=programmer.preset_links().dimmers.find(fixture);
        if(live!=programmer.preset_links().dimmers.end()&&live->second.preset==key)
          return {false,"Patch: fixture type used by scoped programmer link"};
      }
      const auto has_attributes = [fixture](const AttributeLevels& levels) {
        return std::any_of(levels.begin(), levels.end(), [fixture](const auto& item) {
          return item.first.first == fixture;
        });
      };
      bool used = has_attributes(programmer.attributes()) || has_attributes(attributes_) ||
                  has_attributes(last_attrs_) || has_attributes(preview_attributes_);
      for (const auto& cue : cues_)
        used = used || has_attributes(cue.attributes);
      for (const auto& [number, preset] : programmer.presets())
        used = used || has_attributes(preset.attributes);
      for (const auto& [sequence, attrs] : tracked_attrs_)
        used = used || has_attributes(attrs);
      for (const auto& [sequence, seat] : attr_seats_)
        used = used || has_attributes(seat.values());
      if (used)
        return {false, "Patch: changing fixture type would reinterpret stored or active attribute levels"};
    }

    if (profile && profile->imported && !profile->has("dim")) {
      bool has_intensity = programmer.raw_values().count(fixture) || programmer_values_.count(fixture) ||
                           preview_values_.count(fixture) ||
                           (last_output_.count(fixture) && !last_default_intensities_.count(fixture));
      for (const auto& cue : cues_) has_intensity = has_intensity || cue.values.count(fixture);
      for (const auto& [number, preset] : programmer.presets())
        has_intensity = has_intensity || preset.values.count(fixture);
      for (const auto& [sequence, values] : tracked_)
        has_intensity = has_intensity || values.count(fixture);
      for (const auto& effect : effects_.effects())
        has_intensity = has_intensity || std::find(effect.fixtures.begin(), effect.fixtures.end(), fixture) != effect.fixtures.end();
      if (has_intensity)
        return {false, "Patch: imported type has no declared dimmer for existing intensity data"};
    }

    // Validate the entire candidate patch before changing the real table.
    PatchTable candidate = patch_;
    if (type_changed)
      candidate.clear_channel_attributes(fixture);
    if (!candidate.set(entry))
      return {false, candidate.error()};
    candidate.set_type(fixture, new_type);
    if (profile && profile->imported && !imported_mapping_valid(candidate, fixture))
      return {false, "Patch: imported profile conflicts with existing explicit channel map"};

    if (profile && profile->imported) {
      // Adding the first profile to a previously unpatched fixture is also a
      // type change: reject old alias/intensity keys rather than silently
      // introducing noncanonical tracking data into the new physical layout.
      const auto check = [&](const auto& values, const auto& attrs) {
        return validate_imported_levels(candidate, values, attrs);
      };
      std::string error = check(programmer.raw_values(), programmer.attributes());
      if (error.empty()) error = check(programmer_values_, attributes_);
      if (error.empty()) error = check(preview_values_, preview_attributes_);
      auto last_authored_values = last_output_;
      for (const int id : last_default_intensities_) last_authored_values.erase(id);
      if (error.empty()) error = check(last_authored_values, last_attrs_);
      for (const auto& cue : cues_)
        if (error.empty()) error = check(cue.values, cue.attributes);
      for (const auto& [number, preset] : programmer.presets())
        if (error.empty()) error = check(preset.values, preset.attributes);
      for (const auto& [sequence, attrs] : tracked_attrs_)
        if (error.empty()) error = check(std::map<int, double>{}, attrs);
      if (!error.empty())
        return {false, "Patch: " + error};
    }

    // Raw channels bypass the fixture map. A move, resize or mode change cannot
    // safely relocate those values and a native Save cannot rewrite the patch.
    // Refuse affected old/new spans (the current raw channel namespace is U1).
    if ((!previous || previous->address != entry.address || previous->universe != entry.universe ||
         previous->footprint != entry.footprint || type_changed)) {
      const auto touches = [&](const std::map<int, double>& levels) {
        const auto intersects = [&](const PatchEntry& p) {
          if (p.universe != 1)
            return false;
          const auto it = levels.lower_bound(p.address);
          return it != levels.end() && it->first < static_cast<int>(p.address) + p.footprint;
        };
        return intersects(entry) || (previous && intersects(*previous));
      };
      bool raw = touches(programmer.raw_channels()) || touches(channels_) ||
                 touches(last_raw_) || touches(preview_channels_) || touches(tester_);
      for (const auto& cue : cues_)
        raw = raw || touches(cue.channels);
      for (const auto& [sequence, levels] : tracked_channels_)
        raw = raw || touches(levels);
      for (const auto& [sequence, seat] : channel_seats_)
        raw = raw || touches(seat.values());
      if (raw)
        return {false, "Patch: affected span has absolute raw channel levels; no safe remap is available"};
    }
    if(!group_master_patch_change_allowed(candidate))return {false,"Patch: Group Master membership patch is bound; release assignment first"};
    patch_ = std::move(candidate);
    dirty_ = true;
    last_message_ = "Patched fixture " + std::to_string(fixture) + " to universe " +
                    std::to_string(entry.universe) + " address " + std::to_string(entry.address) +
                    " footprint " + std::to_string(entry.footprint);
    if (!new_type.empty())
      last_message_ += " type " + new_type;
    if (profile && profile->imported) {
      last_message_ += " (known physical minimum " + std::to_string(profile->footprint()) +
                       " channels; no undeclared slots assigned";
      if (entry.footprint > profile->footprint())
        last_message_ += ", reserved " + std::to_string(entry.footprint - profile->footprint()) +
                         " extra channel(s)";
      last_message_ += ")";
    }

    return {true, last_message_};
  }
  case CommandKind::Effect: {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::EffectAuthoring);!error.empty())return {false,error};
    // §A2 Effect Layers (row 56): a parameter-only command (`Effect n Low ..`, `Effect n Form ..`)
    // edits an EXISTING effect in place. A new effect still requires fixtures, because one with
    // nothing to move would appear in the list and look like it works.
    const Effect* existing = cmd.effect_has_fixtures ? nullptr : effects_.find(cmd.effect_number);
    if (!cmd.effect_has_fixtures && existing == nullptr)
      return {false, "Effect " + std::to_string(cmd.effect_number) +
                         " does not exist; `Effect n Fixture ...` creates it"};
    Effect e = existing != nullptr ? *existing : Effect{};
    e.number = cmd.effect_number;
    if (cmd.effect_has_fixtures)
      e.fixtures = cmd.effect_fixtures;
    for (const int fixture : e.fixtures) {
      const auto* profile = find_profile(patch_.type_of(fixture));
      if (profile && profile->imported &&
          resolve_dimmer(patch_, fixture).kind == DimmerKind::Unavailable)
        return {false, "Effect: imported fixture " + std::to_string(fixture) +
                       " has no usable dimmer"};
    }
    if (cmd.effect_has_period)
      e.period = cmd.effect_period;
    if (cmd.effect_has_width)
      e.width = cmd.effect_width;
    if (cmd.effect_has_base)
      e.base = cmd.effect_base;
    if (cmd.effect_has_phase)
      e.phase = cmd.effect_phase;
    // Low/High are bounds over the existing swing unless the command restated base/width. Low
    // edits keep High exact and High edits keep Low exact (set_effect_low/high); an inversion
    // (Low > High) is refused, not silently swapped.
    if (cmd.effect_has_low || cmd.effect_has_high) {
      const double low = cmd.effect_has_low ? cmd.effect_low : effect_low(e);
      const double high = cmd.effect_has_high ? cmd.effect_high : effect_high(e);
      if (low > high)
        return {false, "Effect " + std::to_string(e.number) +
                           ": Low " + std::to_string(low) + " cannot be greater than High " +
                           std::to_string(high)};
      e.base = (low + high) / 2.0;
      e.width = high - low;
    }
    if (cmd.effect_has_form) {
      const auto factory = curve_for_form(cmd.effect_form);
      if (factory == nullptr)
        return {false, "Effect: unknown form '" + cmd.effect_form + "'"}; // refusal, not a silent triangle
      e.curve = factory();
      e.form = effect_form_at(effect_form_index(cmd.effect_form));
    } else if (existing == nullptr) {
      e.curve = default_lfo_curve();
      e.form = "Lfo";
    }
    // put(), not add(): re-authoring Effect 1 must replace it. Two effects with
    // the same number would double the swing and look like a different effect
    // than the one asked for.
    if(cmd.effect_has_form||existing==nullptr)effect_curve_provenance_.erase(e.number);
    effects_.put(e);
    selected_effect_ = e.number;
    dirty_ = true;
    last_message_ = "Effect " + std::to_string(e.number) + " period " +
                    std::to_string(e.period) + "s on " +
                    std::to_string(e.fixtures.size()) + " fixture(s)";
    return {true, last_message_};
  }
  case CommandKind::Invert: {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::PatchMutation);!error.empty())return {false,error};
    // Named fixtures win; otherwise the programmer's selection is used, which is what
    // `Fixture 1 Thru 4` then `Invert Pan` means on a console. An unpatched fixture is
    // refused rather than remembered for later: inversion is a property of a patched
    // output, and storing it on a fixture that has no channels would look like it
    // worked and then do nothing.
    std::vector<int> fixtures = cmd.target.numbers();
    if (fixtures.empty())
      fixtures = programmer.selection();
    if (fixtures.empty())
      return {false, "Invert: nothing selected"};
    std::size_t changed = 0;
    for (const int f : fixtures) {
      const auto* e = patch_.find(f);
      if (e == nullptr)
        continue;
      // Keep the axis that is not named exactly as it was. Forcing the other axis to
      // false would make `Invert Pan` silently un-invert a tilt someone had set.
      const bool pan = cmd.invert_pan ? !patch_.pan_inverted(f) : patch_.pan_inverted(f);
      const bool tilt =
          cmd.invert_tilt ? !patch_.tilt_inverted(f) : patch_.tilt_inverted(f);
      patch_.set_inverted(f, pan, tilt);
      ++changed;
    }
    if (changed == 0)
      return {false, "Invert: none of those fixtures are patched"};
    dirty_ = true;
    std::string what;
    if (cmd.invert_pan && cmd.invert_tilt)
      what = "pan and tilt";
    else
      what = cmd.invert_pan ? "pan" : "tilt";
    last_message_ = "Inverted " + what + " on " + std::to_string(changed) + " fixture(s)";
    return {true, last_message_};
  }
  // `List` prints what the CONSOLE owns: the cues and their sequences. Groups and presets are
  // printed by the programmer, which owns them; a desk answers both because the command line
  // runs both.
  case CommandKind::List: {
    // `List Fixture` answers a different question than `List Cue`, and until the argument
    // was parsed both printed the cue list. The patch is the console's, so this is the only
    // place the fixture list can be answered.
    if (cmd.target.kind == ObjectKind::Fixture) {
      if (patch_.size() == 0)
        return {true, "no fixtures patched"};
      std::string out = "Fixtures: ";
      for (const auto& e : patch_.entries())
        out += std::to_string(e.fixture) + "@U" + std::to_string(e.universe) + ":" +
               std::to_string(e.address) + "(" + std::to_string(e.footprint) + ") ";
      last_message_ = out;
      return {true, last_message_};
    }
    // Groups, presets, macros and executors live in the programmer, which answers those
    // itself. Listing them here too would print the cue list under a Groups heading.
    //
    // ok=true with no message means "handled elsewhere", NOT a failure: the programmer already
    // answered `List Group` successfully, and reporting ok=false here would make a working command
    // look refused to anything that reads the ok flag without checking for an empty message.
    if (cmd.target.kind == ObjectKind::Group || cmd.target.kind == ObjectKind::Preset ||
        cmd.target.kind == ObjectKind::Macro || cmd.target.kind == ObjectKind::Executor)
      return {true, {}};
    if (cues_.empty()) {
      last_message_ = "no cues stored";
      return {true, last_message_};
    }
    std::map<int, std::size_t> per_sequence;
    for (const auto& c : cues_)
      ++per_sequence[c.sequence];
    std::string out = "Cues: ";
    for (const auto& [sequence, count] : per_sequence)
      out += "Sequence " + std::to_string(sequence) + " (" + std::to_string(count) + ") ";
    last_message_ = out;
    return {true, last_message_};
  }
  case CommandKind::Timer: {
    if (cmd.target.kind != ObjectKind::Timer || cmd.target.ranges.empty())
      return {false, "Timer: needs a timer number"};
    const int number = cmd.target.ranges.front().from;
    const auto* t = timer(number);
    if (t == nullptr)
      return {false, "Timer " + std::to_string(number) + " does not exist"};
    selected_timer_ = number;
    last_message_ = "Timer " + std::to_string(number) + " " + t->name + " " +
                    timer_seconds_text(timer_value(number)) +
                    (t->running ? " running" : (t->paused ? " paused" : " stopped"));
    return {true, last_message_};
  }
  case CommandKind::Pause: {
    if (cmd.target.kind != ObjectKind::Timer || cmd.target.ranges.empty())
      return {false, "Pause: only Pause Timer is implemented in this port"};
    const int number = cmd.target.ranges.front().from;
    auto found = timers_.find(number);
    if (found == timers_.end())
      return {false, "Timer " + std::to_string(number) + " does not exist"};
    auto& t = found->second;
    if (cmd.pause_explicit && cmd.pause_on) {
      if (!t.running && !t.paused)
        return {false, "Timer " + std::to_string(number) + " is not running"};
      t.running = false;
      t.paused = true;
      dirty_ = true;
      last_message_ = "Timer " + std::to_string(number) + ": paused";
      return {true, last_message_};
    }
    if (cmd.pause_explicit && !cmd.pause_on) {
      if (!t.paused)
        return {true, "Timer " + std::to_string(number) + ": not paused"};
      t.paused = false;
      t.running = true;
      dirty_ = true;
      last_message_ = "Timer " + std::to_string(number) + ": resumed";
      return {true, last_message_};
    }
    // Bare `Pause Timer N` toggles between pause on and pause off (official Pause help).
    if (!t.running && !t.paused)
      return {false, "Timer " + std::to_string(number) + " is not running"};
    t.paused = !t.paused;
    t.running = !t.paused;
    dirty_ = true;
    last_message_ = "Timer " + std::to_string(number) + (t.paused ? ": paused" : ": resumed");
    return {true, last_message_};
  }
  case CommandKind::Top: {
    if (cmd.target.kind == ObjectKind::Executor && !cmd.target.ranges.empty()) {
      const auto n = cmd.target.ranges.front().from;
      if (n <= 0 || !executors_)
        return {false, "Top: no executor"};
      const auto index = executor_slot(n);
      const auto seq = executors_->sequence_of(index);
      const auto first = adjacent_cue(seq, 0, true);
      if (seq <= 0 || first <= 0)
        return {false, "Top: no assigned cue"};
      auto result = go(seq, first, last_now_, "Top");
      if(result.ok) {
        set_sequence_master(seq,executors_->authored_fader(index));
        playback_executor_[seq]=index;
      }
      return result;
    }
    if (cmd.target.kind != ObjectKind::Timer || cmd.target.ranges.empty())
      return {false, "Top: only Top Timer is implemented in this port"};
    const int number = cmd.target.ranges.front().from;
    auto found = timers_.find(number);
    if (found == timers_.end())
      return {false, "Timer " + std::to_string(number) + " does not exist"};
    auto& t = found->second;
    t.elapsed = 0.0;
    t.running = false;
    t.paused = false;
    dirty_ = true;
    last_message_ = "Timer " + std::to_string(number) + ": top (" +
                    timer_seconds_text(timer_value(number)) + ")";
    return {true, last_message_};
  }
  case CommandKind::Restart: {
    if (cmd.target.kind != ObjectKind::Timer || cmd.target.ranges.empty())
      return {false, "Restart: only Restart Timer is implemented in this port"};
    const int number = cmd.target.ranges.front().from;
    auto found = timers_.find(number);
    if (found == timers_.end())
      return {false, "Timer " + std::to_string(number) + " does not exist"};
    auto& t = found->second;
    if (t.when_restarting_reset)
      t.elapsed = 0.0;
    t.running = true;
    t.paused = false;
    dirty_ = true;
    last_message_ = "Timer " + std::to_string(number) + ": restarted" +
                    (t.when_restarting_reset ? " (reset)" : " (continue)");
    return {true, last_message_};
  }
  // `Black` drives the grand master to zero and back. It is a toggle rather than a plain
  // blackout because a panic key you cannot undo from the same key is a trap on a live desk.
  case CommandKind::Black: {
    if (master_ == 0.0) {
      set_master(1.0);
      last_message_ = "Black off, grand master at 100";
    } else {
      set_master(0.0);
      last_message_ = "Black: grand master at 0";
    }
    return {true, last_message_};
  }
  case CommandKind::Preview:
  case CommandKind::PreviewEdit: {
    // Preview is a VIEW of the cue data: it loads the accumulated picture at a cue into its own
    // fields and never touches seats_, playheads_, tracked_ or anything else tick() reads, so
    // the output frame is unchanged by a preview (measured in console_tests).
    if (cmd.kind == CommandKind::PreviewEdit) {
      const bool target = cmd.preview_edit_explicit ? cmd.preview_edit_on : !preview_edit_;
      if(target){if(auto e=programming_access_guard(ProgrammingAccessRoute::PreviewEdit);!e.empty())return {false,e};}
      if (target && !preview_loaded_)
        return {false, "PreviewEdit: no cue loaded in Preview"};
      preview_edit_ = target;
      last_message_ = std::string("PreviewEdit ") + (target ? "on" : "off");
      return {true, last_message_};
    }
    int sequence = selected_sequence();
    // Before the first Go, legacy implicit Preview addresses Sequence 1.
    // That is a command default, not an assignment in an explicitly empty slot.
    if (!selected_executor_slot_ && sequence==0) sequence=1;
    int cue_number = 0;
    if (cmd.target.kind == ObjectKind::Cue && !cmd.target.ranges.empty()) {
      cue_number = cmd.target.ranges.front().from;
      sequence = implicit_cue_sequence();
    } else if (cmd.target.kind == ObjectKind::Executor && !cmd.target.ranges.empty()) {
      const int executor_number = cmd.target.ranges.front().from;
      if (executors_ == nullptr)
        return {false, "Preview Executor: no executor bank in this session"};
      const std::size_t index = executor_slot(executor_number);
      if (index >= executors_->size())
        return {false, "Preview Executor " + std::to_string(executor_number) +
                           ": no such executor"};
      const int assigned = executors_->sequence_of(index);
      if (assigned <= 0)
        return {false, "Preview Executor " + std::to_string(executor_number) +
                           ": no sequence assigned"};
      sequence = assigned;
      cue_number = current_cue_of(sequence);
      if (cue_number <= 0) {
        // No playhead on that executor yet: the first cue of its sequence is what the desk
        // previews when the executor has not been started.
        for (const auto& c : cues_) {
          if (c.sequence == sequence && (cue_number == 0 || c.number < cue_number))
            cue_number = c.number;
        }
      }
    } else {
      // Bare `Preview`: the current cue of the selected executor's sequence.
      cue_number = current_cue_of(sequence);
      if (cue_number <= 0) {
        for (const auto& c : cues_) {
          if (c.sequence == sequence && (cue_number == 0 || c.number < cue_number))
            cue_number = c.number;
        }
      }
    }
    if (cue_number <= 0)
      return {false, "Preview: no cue to load"};
    if (find_cue(sequence, cue_number) == nullptr)
      return {false, "Preview: cue " + std::to_string(cue_number) + " in sequence " +
                         std::to_string(sequence) + " does not exist"};
    auto picture = tracked_picture(cues_, sequence, cue_number);
    preview_values_ = std::move(picture.values);
    preview_channels_ = std::move(picture.channels);
    preview_attributes_ = std::move(picture.attributes);
    preview_sequence_ = sequence;
    preview_cue_ = cue_number;
    preview_loaded_ = true;
    preview_edit_ = true;
    last_message_ = "Preview cue " + std::to_string(cue_number) + " in sequence " +
                    std::to_string(sequence) + " (" +
                    std::to_string(preview_values_.size() + preview_channels_.size()) +
                    " level(s))";
    return {true, last_message_};
  }
  case CommandKind::Highlight: {
    // MA2 3.9 Highlight applies highlight values to the current selection;
    // Solo is the separate function that darkens unselected intensities.
    const bool target = cmd.highlight_explicit ? cmd.highlight_on : !highlight_on_;
    if(target){if(auto e=programming_access_guard(ProgrammingAccessRoute::Selection);!e.empty())return {false,e};}
    highlight_on_ = target;
    view_selection_ = programmer.selection();
    view_selection_kind_ = programmer.selection_kind();
    dirty_ = true;
    last_message_ = std::string("Highlight ") + (target ? "on" : "off");
    return {true, last_message_};
  }
  case CommandKind::Solo: {
    const bool target=cmd.highlight_explicit ? cmd.highlight_on : !solo_on_;
    if(target){if(auto e=programming_access_guard(ProgrammingAccessRoute::Solo);!e.empty())return {false,e};}
    solo_on_=target;
    view_selection_ = programmer.selection();
    view_selection_kind_ = programmer.selection_kind();
    dirty_ = true;
    last_message_ = std::string("Solo ") + (solo_on_ ? "on" : "off");
    return {true, last_message_};
  }
  case CommandKind::Speed: {
    set_effect_speed(cmd.speed_factor);
    last_message_ = "Speed " + std::to_string(effect_speed_);
    return {true, last_message_};
  }
  case CommandKind::Macro: {
    const auto numbers = cmd.target.numbers();
    if (numbers.empty())
      return {false, "Macro: needs a number"};
    const int number = numbers.front();
    // A quoted command means "store"; no command means "run". That distinction is
    // the whole interface, so it is made explicit rather than guessed.
    if (!cmd.label.empty()) {
      append_macro(number, cmd.label);
      last_message_ = "Macro " + std::to_string(number) + " now has " +
                      std::to_string(macros_[number].size()) + " command(s)";
      return {true, last_message_};
    }
    return run_macro(number, programmer);
  }
  case CommandKind::Nodes: {
    // Bounded wait, then report exactly what answered. An empty result is stated as
    // "no nodes answered" rather than silently printing nothing, because silence and
    // an empty list look identical in a log and mean different things.
    const int timeout_ms = cmd.timing_seconds > 0.0
                               ? static_cast<int>(cmd.timing_seconds)
                               : 1000;
    // The address may carry a port (`host:port`). Without that a test or a rig behind
    // a forwarded port could not be asked, since discovery would only ever send to 6454.
    std::string broadcast = cmd.path.empty() ? "255.255.255.255" : cmd.path;
    std::uint16_t port = 6454;
    const auto colon = broadcast.rfind(':');
    if (colon != std::string::npos) {
      const std::string p = broadcast.substr(colon + 1);
      if (!p.empty())
        port = static_cast<std::uint16_t>(std::stoi(p));
      broadcast = broadcast.substr(0, colon);
    }
    const auto nodes = discover_artnet_nodes(timeout_ms, broadcast, port);
    if (nodes.empty()) {
      last_message_ = "No Art-Net nodes answered in " + std::to_string(timeout_ms) + "ms";
      return {true, last_message_};
    }
    std::string msg = std::to_string(nodes.size()) + " node(s): ";
    for (std::size_t i = 0; i < nodes.size(); ++i) {
      if (i != 0)
        msg += "; ";
      const auto& n = nodes[i];
      msg += n.ip + " " + (n.short_name.empty() ? n.long_name : n.short_name);
      if (!n.universes.empty()) {
        msg += " u";
        for (std::size_t k = 0; k < n.universes.size(); ++k) {
          if (k != 0)
            msg += ",";
          msg += std::to_string(n.universes[k]);
        }
      }
    }
    last_message_ = msg;
    return {true, last_message_};
  }
  case CommandKind::Assign: {
    if (cmd.target.kind == ObjectKind::Timer) {
      // `Assign Timer N /param = value` (official Timer keyword help, 3.9). Timer 1 is the
      // predefined stopwatch and is not editable; parameters outside the modelled set are
      // refused by name rather than accepted and ignored.
      if (cmd.target.ranges.empty())
        return {false, "Assign Timer needs a number"};
      const int number = cmd.target.ranges.front().from;
      if (number == 1)
        return {false, "Timer 1 is a predefined stopwatch and not editable"};
      if (number < 1 || number > 9999)
        return {false, "Timer " + std::to_string(number) + ": pool number out of range (1..9999)"};
      const auto& native_timers=stage6_.auxiliary.native_timers;
      if(const auto src=native_timers.objects.find(static_cast<unsigned>(number));src!=native_timers.objects.end()&&!src->second.supported())
        return {false,"Timer source settings unavailable; cannot overwrite native identity"};
      if(!stage6_.local_factory_stopwatch&&native_timers.state!=NativeTimerInventory::State::Ok)return {false,"Timer source pool availability unverified"};
      TimerState candidate;
      auto found = timers_.find(number);
      if (found != timers_.end())
        candidate = found->second;
      else {
        candidate.number = number;
        candidate.name = "Timer " + std::to_string(number);
      }
      for (const auto& [raw_param, raw_value] : cmd.timer_params) {
        std::string param;
        for (char ch : raw_param)
          param.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        std::string value = raw_value;
        while (value.size() >= 2 && value.front() == '"' && value.back() == '"')
          value = value.substr(1, value.size() - 2);
        std::string lowered;
        for (char ch : value)
          lowered.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        if (param == "name") {
          if (value.empty())
            return {false, "Assign Timer: /name needs a non-empty timer name"};
          candidate.name = value;
        } else if (param == "timermode") {
          if (lowered == "stopwatch")
            candidate.countdown = false;
          else if (lowered == "countdown")
            candidate.countdown = true;
          else
            return {false, "Assign Timer: /timermode must be Stopwatch or Countdown"};
        } else if (param == "whenrestarting") {
          if (lowered == "continue")
            candidate.when_restarting_reset = false;
          else if (lowered == "reset")
            candidate.when_restarting_reset = true;
          else
            return {false, "Assign Timer: /whenrestarting must be Continue or Reset"};
        } else if (param == "countdowntime") {
          double seconds = 0.0;
          try {
            std::size_t consumed = 0;
            seconds = std::stod(lowered, &consumed);
            if (consumed != lowered.size())
              return {false, "Assign Timer: /countdowntime must be a number of seconds (H:M:S.ff not decoded)"};
          } catch (...) {
            return {false, "Assign Timer: /countdowntime must be a number of seconds"};
          }
          // Manual: 0.01 s .. 23H59M59.99S (= 86399.99 s).
          if (!(seconds >= 0.01 && seconds <= 86399.99))
            return {false, "Assign Timer: /countdowntime out of range (0.01 s..86399.99 s)"};
          candidate.countdown_time = seconds;
          candidate.elapsed = 0.0;
        } else {
          return {false, "Assign Timer: /" + raw_param +
                             " is not modelled in this port (name, timermode, whenrestarting, countdowntime are)"};
        }
      }
      timers_[number] = candidate;
      dirty_ = true;
      last_message_ = "Timer " + std::to_string(number) + " " + candidate.name + " " +
                      (candidate.countdown ? "countdown " : "stopwatch ");
      if (candidate.countdown)
        last_message_ += timer_seconds_text(candidate.countdown_time);
      return {true, last_message_};
    }
    const auto numbers = cmd.target.numbers();
    if (numbers.empty())
      return {false, "Assign: needs an executor"};
    if (executors_ == nullptr)
      return {false, "Assign: no executor bank in this view"};
    // Explicit addressed Assign can create an otherwise untouched independent
    // page. This only exposes empty controls, and is clipped by the file limit.
    if (!cmd.assign_priority && !numbers.empty()) {
      const auto highest=*std::max_element(numbers.begin(),numbers.end());
      if (highest>0) (void)executors_->make_physical_page_available(static_cast<std::size_t>(highest-1)/ExecutorBank::kPhysicalPageSize);
    }
    if(cmd.assign_priority) {
      std::set<std::size_t> slots;
      for(const int n:numbers) {
        const auto idx=executor_slot(n);
        if(idx>=executors_->size()||executors_->sequence_of(idx)<=0||executors_->flashing(idx))
          return {false,"Assign Priority: needs a valid assigned non-flashing executor"};
        slots.insert(idx);
      }
      for(auto idx:slots)(void)executors_->assign_priority(idx,*cmd.assign_priority);
      dirty_=true;
      return {true,std::string("Priority ")+executor_priority_name(*cmd.assign_priority)};
    }
    if (cmd.assign_button_function || cmd.assign_empty) {
      std::vector<std::size_t> indices;
      for (const auto n : numbers) {
        const auto i = executor_slot(n);
        if (i >= executors_->size())
          return {false, "Assign: no executor " + std::to_string(n)};
        if (executors_->flashing(i))
          return {false, "Assign: release Flash before changing the executor"};
        if(!cmd.assign_empty&&executors_->executors()[i].group_master>0)return {false,"Assign: remove local Group Master first"};
        if (std::find(indices.begin(), indices.end(), i) == indices.end())
          indices.push_back(i);
      }
      for (const auto i : indices) {
        if (cmd.assign_empty) {
          if(executors_->executors()[i].group_master>0){const GroupMasterAddress a{static_cast<unsigned>(i/ExecutorBank::kPhysicalPageSize+1),static_cast<unsigned>(i%ExecutorBank::kPhysicalPageSize+1)};(void)stage6_.group_masters.erase(a);(void)executors_->clear_group_master(i);}
          const auto old = executors_->sequence_of(i);
          static_cast<void>(executors_->clear_assignment(i));
          const auto& all = executors_->executors();
          if (old > 0 && std::none_of(all.begin(), all.end(), [old](const auto& e) {
                return e.sequence == old;
              }))
            static_cast<void>(release_sequence(old));
        } else {
          static_cast<void>(executors_->assign_button(i, *cmd.assign_button_function));
        }
      }
      dirty_ = true;
      return {true, std::string("Assigned ") + (cmd.assign_empty ? "Empty" :
                          button_function_name(*cmd.assign_button_function)) + " to " +
                        std::to_string(indices.size()) + " executor(s)"};
    }
    if (cmd.assign_sequence <= 0)
      return {false, "Assign: needs a sequence"};
    for(int number:numbers){const auto slot=executor_slot(number);if(slot<executors_->size()&&executors_->executors()[slot].group_master>0)return {false,"Assign: remove local Group Master first"};}
    int moved = 0;
    for (const int n : numbers) {
      if (n <= 0)
        continue;
      const auto idx = executor_slot(n);
      if (idx >= executors_->size() || executors_->flashing(idx))
        continue;
      if(executors_->executors()[idx].group_master>0)return {false,"Assign: remove local Group Master first"};
      const auto old = executors_->sequence_of(idx);
      if (executors_->assign_sequence(idx, cmd.assign_sequence)) {
        ++moved;
        const auto& all = executors_->executors();
        if (old > 0 && old != cmd.assign_sequence &&
            std::none_of(all.begin(), all.end(), [old](const auto& e) { return e.sequence == old; }))
          static_cast<void>(release_sequence(old));
      }
    }
    if (moved == 0)
      return {false, "Assign: no executor " + std::to_string(numbers.front())};
    dirty_ = true;
    last_message_ = "Executor " + std::to_string(numbers.front()) + " -> Sequence " +
                    std::to_string(cmd.assign_sequence);
    return {true, last_message_};
  }
  case CommandKind::Save:
  case CommandKind::Load: {
    SavedShow saved;
    std::string error;
    if (cmd.kind == CommandKind::Save) {
      saved.camera_profiles=snapshot_camera_profiles();saved.forms=snapshot_form_pool();saved.effect_curves=snapshot_effect_curves();
      saved.selection_pools=snapshot_selection_pools();saved.timecodes=timecode_store_;saved.stage6=stage6_.snapshot();
      saved.layouts=layouts_.objects();saved.selected_layout=layouts_.selected();saved.layout_pool_complete=layouts_.pool_complete();
      saved.info_notes=info_notes_;saved.info_notes_complete=info_notes_complete_;saved.info_known_objects=info_known_objects_;
      // Executor levels are a UI concern and are saved by the window layer when
      // it has a bank; the console owns cues and effects.
      for (const auto& c : cues_) {
        SavedCue sc;
        sc.sequence = c.sequence;
        sc.number = c.number;
        sc.timing = c.timing;
        sc.values = c.values;
        sc.channels = c.channels;
        // Colour, position and block flag are cue data. Omitting them here meant a
        // saved show reloaded with every colour gone -- the attributes line existed in
        // the format but this path never filled it in.
        sc.attributes = c.attributes;
        sc.preset_links=c.preset_links;
        sc.command=c.command;
        sc.block = c.block;
        // The name is cue data too. Leaving it out here was the actual cause of the
        // lost labels: the format had no field, and this path would not have filled
        // it anyway. Both halves are fixed together.
        sc.label = c.label;
        saved.cues.push_back(sc);
      }
      for (const auto& e : effects_.effects()) {
        SavedEffect se;
        se.number = e.number;
        se.name = e.name;
        se.fixtures = e.fixtures;
        se.base = e.base;
        se.width = e.width;
        se.period = e.period;
        se.phase = e.phase;
        se.form = e.form;se.active=effects_.active(e.number);
        saved.effects.push_back(se);
      }
      // The patch belongs to the show; leaving it out meant every save lost it.
      for (const auto& p : patch_.entries())
        saved.patches.push_back(p);
      // Patch types, name and pan/tilt inversion are show data too. Without them a reloaded RGBW
      // lost its colour layout and an inverted mover pointed the wrong way (audit R3 §3.3).
      saved.patch_types = patch_.types();
      std::set<std::string> embedded;
      for (const auto& [fixture, type] : saved.patch_types) {
        static_cast<void>(fixture);
        if (const auto* profile = find_profile(type); profile && profile->imported &&
            embedded.insert(profile->name).second)
          saved.fixture_profiles.push_back(*profile);
      }

      saved.channel_attributes = patch_.channel_attributes();
      for (const auto& p : patch_.entries()) {
        unsigned char bits = 0;
        if (patch_.pan_inverted(p.fixture))
          bits = static_cast<unsigned char>(bits | 1);
        if (patch_.tilt_inverted(p.fixture))
          bits = static_cast<unsigned char>(bits | 2);
        if (bits != 0)
          saved.patch_inverted[p.fixture] = bits;
      }
      // Which sequence each executor drives is show data: without it a reloaded show
      // put every executor back on sequence N and the operator's layout was gone.
      if (executors_ != nullptr) {
        saved.executor_addressing=executors_->addressing();
        if(saved.executor_addressing==ExecutorAddressing::NativePhysical){saved.native_executor_page_span=executors_->size()/ExecutorBank::kPhysicalPageSize;saved.native_executor_pages=executors_->page_labels();}
        for (std::size_t i = 0; i < executors_->size(); ++i) {
          if (!executors_->has_saved_slot(i)) continue;
          SavedExecutor sx;
          sx.number = static_cast<int>(i) + 1;
          sx.sequence = executors_->sequence_of(i);
          sx.label = executors_->executors()[i].label;
          sx.fader = executors_->authored_fader(i);
          sx.button_on = false; // running executor latches are not authored show data
          sx.button_function = executors_->executors()[i].button_function;
          const auto& authored=executors_->executors()[i];sx.priority=authored.priority;
          sx.native_record_present=authored.native_record_present;sx.native_occupied=authored.native_occupied;sx.native_target_class=authored.native_target_class;sx.native_target_id=authored.native_target_id;sx.native_controls_verified=authored.native_controls_verified;
          saved.executors.push_back(sx);
        }
      }
      // Groups and presets live in the programmer, but they are show data and were
      // being dropped on every save: a reloaded show answered `Group 1 does not
      // exist` and lost every recorded look.
      saved.macros = macros_;
      for (const auto& [number, timer] : timers_)
        if (number != 1)
          saved.timers[number] = SavedTimer{timer.name, timer.countdown,
                                           timer.when_restarting_reset, timer.countdown_time};
      saved.groups = programmer.groups();
      saved.channel_groups = programmer.channel_groups();
      saved.group_labels = programmer.group_labels();
      // §A1: preset names travel with the presets for the same reason group names travel with groups.
      saved.preset_labels = programmer.preset_labels();
      for (const auto& [number, preset] : programmer.presets()) {
        SavedPreset sp;
        sp.values = preset.values;
        sp.attributes = preset.attributes;
        sp.scope=preset.scope;sp.global_profile=preset.global_profile;
        saved.presets[number] = std::move(sp);
      }
      // A `.show.gz` target is grandMA2's own format. Writing it is only possible because the
      // envelope is byte-reversible and each cue level is a fixed 20-byte record, so this edits
      // the file the show was loaded from instead of building one. Records cannot be added, so
      // it reports what it could not represent rather than pretending a full save.
      //
      // The suffix is EIGHT characters. Comparing nine against an eight-character literal made
      // this condition false for every path, so a save to *.show.gz silently wrote the port's
      // own text format instead -- measured live: the reply read "Saved 314 cue(s)" and the file
      // began with "gma2port-show 1".
      // Decide the target format from the WHOLE file name, case-insensitively, and never let a
      // boundary name slip through: `size() > suffix.size()` was false for exactly `.show.gz`, and a
      // case-sensitive compare missed `TAKE.SHOW.GZ` -- both then fell into the text writer and
      // replaced an existing native container with "gma2port-show 1" (audit R3 P0-C). `show.gz`
      // without the leading dot is still ambiguous, so the format of an EXISTING file is also read
      // from its own bytes below.
      auto has_native_suffix = [](const std::string& p) {
        constexpr std::string_view kNativeSuffix = ".show.gz";
        if (p.size() < kNativeSuffix.size())
          return false;
        std::string tail = p.substr(p.size() - kNativeSuffix.size());
        for (char& ch : tail)
          ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return tail == kNativeSuffix;
      };
      bool existing_native = false;
      bool existing_readable = false;
      {
        std::ifstream probe(cmd.path, std::ios::binary);
        if (probe) {
          unsigned char magic[2] = {0, 0};
          probe.read(reinterpret_cast<char*>(magic), 2);
          if (probe.gcount() == 2) {
            existing_readable = true;
            existing_native = magic[0] == 0x1f && magic[1] == 0x8b;
          }
        }
      }
      if (existing_readable && existing_native && !has_native_suffix(cmd.path)) {
        // The bytes say this is a gzip/native container even though the name does not. Overwriting
        // it with the port's text format would silently destroy it; refuse rather than guess which
        // format the operator meant (audit R3 P0-C, e.g. `show.gz` / `TAKE.SHOW.GZ` / unknown name).
        return {false, "Save: refusing to replace " + cmd.path +
                           ": the existing file is a gzip/native container but its name is not "
                           ".show.gz; choose a .show.gz target to edit it or another name to write "
                           "a port show"};
      }
      const bool wants_native = has_native_suffix(cmd.path);
      if(wants_native){const auto issue=stage6_.native_save_error();if(!issue.empty())return {false,"Save: "+issue};}
      if(wants_native&&native_timecode_baseline_&&(timecode_store_.objects()!=*native_timecode_baseline_||timecode_store_.native_pool_complete()!=native_timecode_complete_))return {false,"Save: native Timecode changes cannot be written; save an independent show"};
      if(wants_native&&native_camera_baseline_){
        auto now=snapshot_camera_profiles();auto baseline=*native_camera_baseline_;
        // Merely changing User Profile or selecting an existing static
        // viewpoint is runtime UI state; authored objects cannot be written.
        now.active=baseline.active;
        for(auto& [id,p]:now.profiles)if(baseline.profiles.count(id))p.selected=baseline.profiles.at(id).selected;
        if(now!=baseline)return {false,"Save: native Camera changes cannot be written; save an independent show"};
      }
      if(wants_native&&native_form_baseline_){
        auto now=snapshot_form_pool();now.selected=native_form_baseline_->selected;
        if(now!=*native_form_baseline_)return {false,"Save: native Form changes cannot be written; save an independent show"};
      }
      if(wants_native&&!native_selection_baseline_.empty()&&native_selection_baseline_!=encoded_selection_pools(snapshot_selection_pools()))return {false,"Save: native selection pool changes cannot be written; save an independent show"};
      if(wants_native&&info_notes_!=native_info_baseline_)return {false,"Save: native Info note changes cannot be written; save an independent show"};
      if(wants_native&&(layouts_.objects()!=native_layouts_||layouts_.pool_complete()!=native_layouts_complete_))return {false,"Save: native Layout changes cannot be written; save an independent show"};
      if (wants_native && source_show_.empty()) {
        // A .show.gz target is the native container: the writer edits the source file's level
        // records. With no source there is nothing to edit, and falling through to save_show()
        // overwrote someone's real show with the port's text format ("gma2port-show 1") while
        // answering "Saved N cue(s)". Refuse before opening the target.
        return {false, "Save: refusing to write native " + cmd.path +
                           ": no source show is loaded to edit (the port's own text format "
                           "cannot be written to a .show.gz)"};
      }
      if (wants_native) {
        if(std::any_of(cues_.begin(),cues_.end(),[](const auto& cue){return cue.command.has_value();}))
          return {false,"Save: native format cannot encode Cue CMD"};
        if (!effects_.effects().empty())
          return {false,
                  "Save: the native format does not carry effects; refusing rather than dropping " +
                      std::to_string(effects_.effects().size()) + " effect(s)"};
        // Groups, presets and their labels are show data the native writer cannot edit. Before
        // this, Store Group -> native Save answered "Saved" and reloading the file lost the
        // group. Compare against what the source show carried and refuse on any difference.
        {
          auto same_attrs = [](const AttributeLevels& a, const AttributeLevels& b) {
            if (a.size() != b.size())
              return false;
            for (const auto& kv : a) {
              const auto it = b.find(kv.first);
              if (it == b.end() || it->second != kv.second)
                return false;
            }
            return true;
          };
          auto same_presets = [&](const std::map<int, Programmer::Preset>& a,
                                  const std::map<int, Programmer::Preset>& b) {
            if (a.size() != b.size())
              return false;
            for (const auto& [number, pa] : a) {
              const auto it = b.find(number);
              if (it == b.end())
                return false;
              const auto& pb = it->second;
              if (pa.values != pb.values || !same_attrs(pa.attributes, pb.attributes) ||
                  pa.scope!=pb.scope || pa.global_profile!=pb.global_profile)
                return false;
            }
            return true;
          };
          if (programmer.groups() != native_groups_ ||
              programmer.channel_groups() != native_channel_groups_ ||
              programmer.group_labels() != native_group_labels_ ||
              programmer.preset_labels() != native_preset_labels_ ||
              !same_presets(programmer.presets(), native_presets_))
            return {false,
                    "Save: refusing native " + cmd.path +
                        ": groups/presets changed since Load. The native writer edits cue "
                        "levels only and cannot carry the pool objects; save to a port show "
                        "file or use the port's own format instead"};
          // Audit R3 §3.2: Patch/Macro/Assign Timer were accepted, answered "Saved" and left the
          // source SHA unchanged, so the reply claimed an effect that did not happen. The native
          // writer cannot edit patch records, macro bodies or timer state; refuse by name when
          // they differ from what Load carried.
          bool patch_same = patch_.entries().size() == native_patch_entries_.size();
          if (patch_same) {
            for (std::size_t i = 0; i < patch_.entries().size(); ++i) {
              const auto& a = patch_.entries()[i];
              const auto& b = native_patch_entries_[i];
              if (a.fixture != b.fixture || a.universe != b.universe || a.address != b.address ||
                  a.footprint != b.footprint || a.name != b.name || a.fixture_id != b.fixture_id ||
                  a.channel_id != b.channel_id || a.authored_channel_id != b.authored_channel_id ||
                  a.stage_position != b.stage_position) {
                patch_same = false;
                break;
              }
            }
          }
          if (!patch_same)
            return {false, "Save: refusing native " + cmd.path +
                               ": the patch changed since Load. The native writer edits cue levels "
                               "only and cannot write patch records; save to a port show instead"};
          for (const auto& entry : patch_.entries()) {
            const auto found = native_patch_inverted_.find(entry.fixture);
            if (found == native_patch_inverted_.end() ||
                found->second.first != patch_.pan_inverted(entry.fixture) ||
                found->second.second != patch_.tilt_inverted(entry.fixture))
              return {false, "Save: refusing native " + cmd.path +
                                 ": patch inversion changed; the native writer cannot write it"};
          }
          if (patch_.types() != native_patch_types_)
            return {false, "Save: refusing native " + cmd.path +
                               ": fixture types changed since Load. The native writer cannot write "
                               "them; save to a port show instead"};
          if (patch_.channel_attributes() != native_channel_attributes_)
            return {false, "Save: refusing native " + cmd.path +
                               ": channel attributes changed since Load. The native writer cannot "
                               "write them; save to a port show instead"};
          if (executors_) {
            if(std::any_of(executors_->executors().begin(),executors_->executors().end(),[](const auto& e){
              return e.priority!=ExecutorPriority::LegacyMax;}))
              return {false,"Save: native format cannot encode executor priority"};
            std::map<int,NativeExecutorAssignment> assignments;
            for(const auto& e:executors_->executors()){
              if(executors_->addressing()==ExecutorAddressing::NativePhysical&&!executors_->has_saved_slot(static_cast<std::size_t>(e.number-1)))continue;
              assignments[e.number]={e.sequence,e.label,e.button_function,e.native_record_present,e.native_occupied,e.native_target_class,e.native_target_id,e.native_controls_verified,executors_->authored_fader(static_cast<std::size_t>(e.number-1))};
            }
            if(assignments!=native_executor_assignments_||executors_->page_labels()!=native_executor_page_labels_||executors_->addressing()!=native_executor_addressing_||executors_->size()!=native_executor_size_)
              return {false, "Save: refusing native " + cmd.path +
                                 ": executor assignments changed; native writer cannot write them"};
          }
          if (macros_ != native_macros_)
            return {false, "Save: refusing native " + cmd.path +
                               ": macros changed since Load. The native writer cannot write macro "
                               "records; save to a port show instead"};
          if (timers_.size() != native_timers_.size())
            return {false, "Save: refusing native " + cmd.path +
                               ": timers changed since Load. The native writer cannot write timer "
                               "state; save to a port show instead"};
          for (const auto& [number, t] : timers_) {
            const auto it = native_timers_.find(number);
            if (it == native_timers_.end() || it->second.name != t.name ||
                it->second.countdown != t.countdown ||
                it->second.when_restarting_reset != t.when_restarting_reset ||
                it->second.countdown_time != t.countdown_time) {
              return {false, "Save: refusing native " + cmd.path +
                                 ": timers changed since Load. The native writer cannot write timer "
                                 "state; save to a port show instead"};
            }
          }
        }
        NativeSaveReport report;
        // delete_missing = true: the console holds the WHOLE show (measured on mean girls --
        // 314 installed, 314 decoded in file, 0 sequences short), so a cue the console does not
        // know about was deleted by the operator and must not come back on reload.
        if (!save_show_native(source_show_, cmd.path, cues_, error, report, true))
          return {false, "Save: " + error};
        if (report.levels_wrong_after_write != 0)
          return {false, "Save: " + std::to_string(report.levels_wrong_after_write) +
                             " level(s) did not match after writing"};
        last_message_ = "Saved " + std::to_string(report.cues_written) + " cue(s), " +
                        std::to_string(report.levels_verified) + " level(s) verified in " +
                        cmd.path;
        if (report.cues_added != 0)
          last_message_ += ", " + std::to_string(report.cues_added) + " added";
        if (report.cues_deleted != 0)
          last_message_ += ", " + std::to_string(report.cues_deleted) + " deleted";
        if (report.cues_not_in_file != 0)
          last_message_ += ", " + std::to_string(report.cues_not_in_file) +
                           " cue(s) not in the file (adding records is not supported)";
        return {true, last_message_};
      }

      // Non-native targets: write the port's own text format to a temp file first, read it back,
      // and only then replace the target. A failed write no longer truncates an existing show.
      // The temp file is created EXCLUSIVELY beside the target (mkstemp), never at the predictable
      // `target + ".tmp"`, which destroyed an operator-owned foo.tmp (audit R3 P0-B).
      {
        std::string tmp_error;
        const std::string tmp = create_exclusive_temp_near(cmd.path, tmp_error);
        if (tmp.empty())
          return {false, "Save: " + tmp_error};
        std::string werr;
        bool saved_ok = save_show(tmp, saved, werr);
        SavedShow check;
        if (saved_ok)
          saved_ok = load_show(tmp, check, werr);
        if (saved_ok && !same_show_data(check, saved)) {
          werr = "the written show differs from the authored objects on re-read";
          saved_ok = false;
        }
        if (!saved_ok) {
          std::error_code ec;
          std::filesystem::remove(tmp, ec);
          return {false, "Save: " + werr};
        }
        std::error_code ec;
        std::filesystem::rename(tmp, cmd.path, ec);
        if (ec) {
          std::error_code ec2;
          std::filesystem::remove(tmp, ec2);
          return {false, "Save: cannot replace " + cmd.path + ": " + ec.message()};
        }
      }
      last_message_ = "Saved " + std::to_string(saved.cues.size()) + " cue(s) to " + cmd.path;
      return {true, last_message_};
    }
    // A `.show.gz` is grandMA2's own format: it is read with the same show decoder the window
    // uses (summary -> console cues/patch/presets), not with the port's text reader. Before
    // this, `Save x.show.gz` wrote a native file and `Load x.show.gz` answered "not a gma2port
    // show", so the round-trip the A/B table asks for could never be performed.
    auto has_native_suffix = [](const std::string& p) {
      constexpr std::string_view kNativeSuffix = ".show.gz";
      if (p.size() < kNativeSuffix.size())
        return false;
      std::string tail = p.substr(p.size() - kNativeSuffix.size());
      for (char& ch : tail)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      return tail == kNativeSuffix;
    };
    const bool is_native = has_native_suffix(cmd.path);
    if (is_native) {
      // Decode into a TEMPORARY model first. A missing or corrupt file throws inside
      // load_summary(); before this the exception reached main() and killed the process (SIGABRT),
      // and even a caught failure must not have erased the running session's cues/patch.
      ShowSummary summary;
      try {
        summary = load_summary(cmd.path);
      } catch (const std::exception& e) {
        return {false, "Load: " + cmd.path + ": " + e.what()};
      }
      Console staged;
      const std::size_t installed = load_cues_into(staged, summary);
      if(installed==0){
        // A genuine empty native show can still contain many stored Views and
        // pools. Do not equate absence of cues with a damaged show. Permit
        // only exact modern counted sequence framing known independently;
        // any unreadable occupied sequence or undecoded cue still refuses.
        bool verified_empty=false;
        try{
          using namespace native_executor_detail;
          const auto data=gma2::read_container(cmd.path);const auto version=gma2::parse_header(data.bytes);
          if(!version.legacy_encoding&&version.major==3&&version.minor==9&&((version.patch==63&&version.build==11)||(version.patch==60&&version.build==38))){
            const auto roots=gma2::index_show_roots(data);Reader rd(data);const Record* seq_root=nullptr;bool duplicate=false;
            for(const auto& r:roots)if(r.class_id==91){if(seq_root)duplicate=true;seq_root=&r;}
            if(seq_root&&!duplicate)if(auto pools=rd.children(*seq_root,24,92,32)){
              bool complete=true;std::size_t occupied=0;
              for(const auto& pool:*pools)if(pool.class_id){auto slots=rd.children(pool,32,93,10000);if(!slots){complete=false;break;}for(const auto& r:*slots)occupied+=r.class_id!=0;}
              verified_empty=complete&&occupied==summary.hierarchy.size()&&std::all_of(summary.hierarchy.begin(),summary.hierarchy.end(),[](const auto& seq){return seq.cues.empty();})&&summary.cues.empty();
            }
          }
        }catch(const std::exception&){}
        if(!verified_empty)return {false,"Load: "+cmd.path+" empty sequence inventory not independently verified; no show replaced"};
      }
      PatchTable staged_patch;
      const std::size_t patched = load_patch_from(summary, staged_patch);
      // Channel attribute map: rebuild from the new show's own table, keyed by the new patch.
      {
        std::map<std::pair<int, int>, std::string> chan_attrs;
        static_cast<void>(load_channel_attributes(summary, staged_patch, chan_attrs));
        for (const auto& [key, name] : chan_attrs)
          staged_patch.set_channel_attribute(key.first, key.second, name);
      }
      // Presets live in the programmer; replace its pool with the show's, never merge.
      Programmer staged_prog;
      const std::size_t presets = load_presets_into(staged_prog, summary, staged_patch);
      NativeInfoNotes notes;
      try{notes=decode_native_info_notes(gma2::read_container(cmd.path));}
      catch(const std::exception&){std::fprintf(stderr,"native-info: source unavailable; object note data unknown\n");}
      std::fprintf(stderr,"native-info: known=%zu diagnostics=%zu\n",notes.known_objects.size(),notes.diagnostics.size());
      NativeSelectionPools selection;try{selection=decode_native_selection_pools(gma2::read_container(cmd.path));}catch(const std::exception&){selection.status=NativeSelectionPools::State::Corrupt;}
      NativeLayouts layouts;
      try{layouts=decode_native_layouts(gma2::read_container(cmd.path),staged_patch);}
      catch(const std::exception&){std::fprintf(stderr,"native-layouts: source unavailable\n");}
      std::fprintf(stderr,"native-layouts: objects=%zu complete=%d resolved=%zu unresolved=%zu unavailable=%zu diagnostics=%zu\n",layouts.objects.size(),layouts.pool_complete?1:0,layouts.resolved_elements,layouts.unresolved_elements,layouts.unavailable_layouts,layouts.diagnostics.size());
      // Everything decoded: now swap into the live session in one step.
      cues_ = staged.cues_;
      effects_.clear();effect_curve_provenance_.clear();
      patch_ = std::move(staged_patch);
      {
        std::map<int, Programmer::Preset> empty;
        programmer.set_presets(empty);
      }
      programmer.set_presets(staged_prog.presets());
      programmer.set_preset_labels(staged_prog.preset_labels());
      programmer.set_groups(staged_prog.groups(),staged_prog.channel_groups());
      programmer.set_group_labels(staged_prog.group_labels());
      macros_.clear();
      source_show_ = cmd.path;
      try{const auto data=gma2::read_container(cmd.path);install_native_camera_forms(data);install_native_timecode(data);install_native_stage6(data);}catch(const std::exception&){mark_native_camera_forms_unavailable();mark_native_timecode_unavailable();mark_native_stage6_unavailable();}
      (void)install_native_layouts(std::move(layouts.objects),layouts.pool_complete);
      install_native_info_notes(std::move(notes.notes),std::move(notes.known_objects));
      install_native_selection_pools(std::move(selection),summary.attribute_names,summary.attribute_indices);
      reset_show_playback(programmer);
      install_native_timer_states();
      if (executors_ != nullptr) {
        const auto imported=install_native_executors(*executors_,cmd.path,summary.hierarchy);
        std::fprintf(stderr,"native-executors: state=%d imported=%zu unresolved=%zu addressing=%s declared_pages=%zu present_pages=%zu unassigned_records=%zu omitted=%zu (native control functions unverified; port local defaults)\n",
          static_cast<int>(imported.state),imported.imported,imported.unresolved,executors_->addressing()==ExecutorAddressing::NativePhysical?"physical":"button-fallback",imported.declared_pages,imported.page_labels.size(),imported.unassigned_records,imported.omitted_records);
        for(const auto& d:imported.diagnostics)std::fprintf(stderr,"native-executors: %s\n",d.c_str());
      }
      record_native_pool_baseline(programmer);
      loaded_file_ = cmd.path;
      ++load_revision_;
      last_message_ = "Loaded " + std::to_string(installed) + " cue(s) from " + cmd.path +
                      " (native show, " + std::to_string(patched) + " patch entr(y/ies), " +
                      std::to_string(presets) + " preset(s))";
      return {true, last_message_};
    }
    if (!load_show(cmd.path, saved, error))
      return {false, "Load: " + error};
    // Validate EVERYTHING into staged objects BEFORE touching the live session. The old path
    // cleared cues/effects/patch and cleared the programmer first and only then asked patch_.set()
    // whether each entry was valid, so a rejected Load (duplicate address, bad number, too long a
    // footprint) left 14->0 cues, 70->1 patch entries and a dead effect engine behind (audit R3
    // P0-D). A failed Load now leaves the previous session exactly as it was.
    std::vector<StoredCue> staged_cues;
    staged_cues.reserve(saved.cues.size());
    for (const auto& sc : saved.cues) {
      StoredCue c;
      c.sequence = sc.sequence;
      c.number = sc.number;
      c.timing = sc.timing;
      c.values = sc.values;
      c.channels = sc.channels;
      c.attributes = sc.attributes;
      c.preset_links=sc.preset_links;
      c.command=sc.command;
      resolve_preset_links(c.preset_links,c.values,c.attributes,saved.presets);
      c.block = sc.block;
      c.label = sc.label;
      staged_cues.push_back(c);
    }
    EffectEngine staged_effects;
    for (const auto& se : saved.effects) {
      Effect e;
      e.number = se.number;
      e.name = se.name;
      e.fixtures = se.fixtures;
      e.base = se.base;
      e.width = se.width;
      e.period = se.period;
      e.phase = se.phase;
      e.form = se.form.empty() ? "Lfo" : se.form;
      if(const auto it=saved.effect_curves.find(e.number);it!=saved.effect_curves.end())e.curve=it->second.curve;
      else if(const auto factory=curve_for_form(e.form);factory)e.curve=factory();
      else return {false,"Load: missing exact effect curve"};
      staged_effects.add(e);if(!se.active)(void)staged_effects.set_active(e.number,false);
    }
    // Replace the patch rather than merging it: a leftover entry from the previous
    // show would drive channels the loaded show never patched.
    PatchTable staged_patch;
    for (const auto& p : saved.patches) {
      if (!staged_patch.set(p))
        return {false, "Load: patch rejected: " + staged_patch.error()};
      const auto t = saved.patch_types.find(p.fixture);
      if (t != saved.patch_types.end())
        staged_patch.set_type(p.fixture, t->second);
      const auto inv = saved.patch_inverted.find(p.fixture);
      if (inv != saved.patch_inverted.end())
        staged_patch.set_inverted_bits(p.fixture, inv->second);
    }
    for (const auto& [key, name] : saved.channel_attributes)
      staged_patch.set_channel_attribute(key.first, key.second, name);
    std::map<int, Programmer::Preset> staged_presets;
    for (const auto& [number, sp] : saved.presets) {
      Programmer::Preset preset;
      preset.values = sp.values;
      preset.attributes = sp.attributes;
      preset.scope=sp.scope;preset.global_profile=sp.global_profile;
      staged_presets[number] = std::move(preset);
    }
    LayoutStore staged_layouts;
    if(const auto layout=staged_layouts.replace(saved.layouts,saved.selected_layout,saved.layout_pool_complete);!layout.ok)return {false,"Load: "+layout.message};
    // The parser validated exact embedded mappings, and patch overlap checks
    // above are complete. Only now add those definitions to the live registry.
    const auto registered = register_fixture_profiles(saved.fixture_profiles);
    if (!registered.ok)
      return {false, "Load: " + registered.message};
    // Stage6 restore validates before the live session is replaced.
    Stage6ShowState staged_stage6;
    if(saved.stage6){const auto r=staged_stage6.restore(*saved.stage6);if(!r.ok)return {false,"Load: "+r.message};}
    auto staged_bank=make_saved_bank(saved);
    Programmer staged_group_programmer;staged_group_programmer.set_groups(saved.groups,saved.channel_groups);staged_group_programmer.set_group_labels(saved.group_labels);
    if(!staged_stage6.group_masters.bindings().empty()&&!executors_)return {false,"Load: Group Masters require a physical executor bank"};
    for(const auto&[address,binding]:staged_stage6.group_masters.bindings()){
      if(!staged_bank.make_physical_page_available(address.page-1))return {false,"Load: Group Master page unavailable"};
      const auto i=staged_bank.display_slot(address.page-1,static_cast<int>(address.executor));const auto card=staged_stage6.group_masters.card(staged_bank,staged_group_programmer,address);
      if(!i||!card.available||!staged_bank.reserve_group_master(*i,binding.group,card.label,binding.level))return {false,"Load: invalid Group Master physical binding"};
      for(int fixture:card.members)if(!staged_patch.find(fixture)||resolve_dimmer(staged_patch,fixture).kind==DimmerKind::Unavailable)return {false,"Load: Group Master fixture dimmer unavailable"};
    }
    // Everything loaded and validated: now swap into the live session in one step.
    if(const auto r=restore_camera_forms(saved.camera_profiles,saved.forms);!r.ok)return {false,"Load: "+r.message};
    if(const auto r=restore_timecode(saved.timecodes);!r.ok)return {false,"Load: "+r.message};
    stage6_=std::move(staged_stage6);
    restore_effect_curve_provenance(saved.effect_curves);
    cues_ = std::move(staged_cues);
    effects_ = std::move(staged_effects);
    patch_ = std::move(staged_patch);
    macros_ = std::move(saved.macros);
    layouts_=std::move(staged_layouts);native_layouts_.clear();native_layouts_complete_=true;
    native_groups_.clear();
    native_channel_groups_.clear();
    native_group_labels_.clear();
    native_preset_labels_.clear();
    native_presets_.clear();
    native_patch_entries_.clear();
    native_patch_types_.clear();
    native_patch_inverted_.clear();
    native_channel_attributes_.clear();
    native_macros_.clear();
    native_timers_.clear();
    native_executor_assignments_.clear();native_executor_page_labels_.clear();native_executor_size_=0;
    source_show_.clear();
    restore_info_notes(std::move(saved.info_notes),saved.info_notes_complete,std::move(saved.info_known_objects));
    restore_selection_pools(saved.selection_pools?std::move(*saved.selection_pools):SavedSelectionPools{SelectionPools::factory(),{},{},{}});
    programmer.set_groups(saved.groups,saved.channel_groups);
    programmer.set_group_labels(saved.group_labels);
    programmer.set_preset_labels(saved.preset_labels);
    programmer.set_presets(std::move(staged_presets));
    reset_show_playback(programmer);
    if (executors_ != nullptr) {
      *executors_ = std::move(staged_bank);
      restore_saved_executor_masters();
    }
    group_master_sync_programmer(programmer);
    timers_.clear();
    const auto timer1=stage6_.auxiliary.native_timers.objects.find(1);
    if(!saved.stage6||stage6_.local_factory_stopwatch||(timer1!=stage6_.auxiliary.native_timers.objects.end()&&timer1->second.factory_stopwatch)){
      TimerState t;
      t.number = 1;
      t.name = "Stopwatch";
      timers_[1] = t;
    }
    for (const auto& [number, saved_timer] : saved.timers) {
      TimerState timer;
      timer.number = number;
      timer.name = saved_timer.name;
      timer.countdown = saved_timer.countdown;
      timer.when_restarting_reset = saved_timer.when_restarting_reset;
      timer.countdown_time = saved_timer.countdown_time;
      timers_[number] = timer;
    }
    loaded_file_ = cmd.path;
    ++load_revision_;
    last_message_ = "Loaded " + std::to_string(saved.cues.size()) + " cue(s) from " +
                    cmd.path +
                    (saved.patches.empty()
                         ? std::string()
                         : " with " + std::to_string(saved.patches.size()) + " patch entr(y/ies)");
    return {true, last_message_};
  }
  case CommandKind::Off: {
    if(cmd.target.kind==ObjectKind::Effect)return stop_effects(cmd.target.numbers());
    // Timers are separate objects. Validate the whole requested list before stopping any.
    if (cmd.target.kind == ObjectKind::Timer) {
      const auto numbers = cmd.target.numbers();
      if (numbers.empty()) return {false, "Off Timer needs a number"};
      for (const int number : numbers)
        if (timers_.find(number) == timers_.end())
          return {false, "Timer " + std::to_string(number) + " does not exist"};
      std::size_t active = 0;
      for (const int number : numbers) {
        auto& t = timers_.at(number);
        if (t.running || t.paused || t.elapsed > 0) ++active;
        t.running = false; t.paused = false; t.elapsed = 0;
      }
      dirty_ = true;
      last_message_ = numbers.size() == 1
          ? "Timer " + std::to_string(numbers.front()) + (active ? ": off" : ": already off")
          : "Off " + std::to_string(numbers.size()) + " timer(s)";
      return {true, last_message_};
    }
    // `Off Preview` / `Off Prvw` closes the preview and leaves the live show alone. It is a
    // single state (the loaded cue), not a pool entry, so it needs no object number.
    if (cmd.target.kind == ObjectKind::Preview) {
      const bool was = preview_loaded_;
      preview_loaded_ = false;
      preview_edit_ = false;
      preview_sequence_ = 0;
      preview_cue_ = 0;
      preview_values_.clear();
      preview_channels_.clear();
      preview_attributes_.clear();
      last_message_ = was ? "Preview closed" : "Preview: not active";
      return {true, last_message_};
    }
    // `Off Channel N` / `Off Fixture N` acts on the programmer's own contribution. The
    // programmer has already removed the entry (see Programmer::off); the console keeps its
    // own copy `channels_`, and without this branch `Off Channel 1` fell through to the
    // sequence branch, answered "Off Sequence 1" and left the typed channel on the wire.
    //
    // The map the programmer edits is the only authority on WHICH namespace the command
    // targets: `Channel 1` is a raw address, `Fixture 1` is a patched fixture. The worker
    // deletes the matching entries from that map and refreshes both.
    if (cmd.target.kind == ObjectKind::Fixture || cmd.target.kind == ObjectKind::Channel) {
      if (!programmer.last_ok()) return {false, programmer.last_message()};
      // The programmer's own answer is 0 when nothing was staged, which is legal. The
      // console's copies must nevertheless be refreshed: the programmer just removed the
      // entries, and the wire still carried them from `channels_` / `attributes_`.
      channels_ = programmer.output_channels();
      attributes_ = programmer.output_attributes();
      programmer_values_ = programmer.output_values();
      dirty_ = true;
      last_message_ = std::string("Off ") +
                      (cmd.target.kind == ObjectKind::Channel ? "Channel " : "Fixture ") +
                      std::to_string(cmd.target.ranges.empty() ? 0 : cmd.target.ranges.front().from) +
                      " (programmer)";
      return {true, last_message_};
    }
    // Explicit object kinds must never fall back to the last-played sequence. Validate the full
    // requested address list, then release only those named sequences/executor assignments.
    std::vector<int> sequences;
    if (cmd.target.empty()) {
      if(!programmer.last_ok())return {false,programmer.last_message()};
      sequences.push_back(playhead_sequence_);
      // Bare Off retains the port's documented action (last playhead and programmer).
      channels_ = programmer.output_channels();
      attributes_ = programmer.output_attributes();
      programmer_values_ = programmer.output_values();
      dirty_ = true;
    } else if (cmd.target.kind == ObjectKind::Sequence) {
      sequences = cmd.target.numbers();
      if (sequences.empty() || std::any_of(sequences.begin(), sequences.end(), [](int n) { return n <= 0; }))
        return {false, "Off Sequence needs valid sequence numbers"};
    } else if (cmd.target.kind == ObjectKind::Executor) {
      const auto numbers = cmd.target.numbers();
      if (numbers.empty() || !executors_) return {false, "Off Executor needs an assigned executor"};
      for (const int number : numbers) {
        if (number <= 0) return {false, "Off Executor: invalid number"};
        const auto index = executor_slot(number);
        if (index >= executors_->size() || executors_->sequence_of(index) <= 0)
          return {false, "Off Executor " + std::to_string(number) + ": no sequence assigned"};
        const int sequence = executors_->sequence_of(index);
        if (std::find(sequences.begin(), sequences.end(), sequence) == sequences.end())
          sequences.push_back(sequence);
      }
    } else {
      return {false, std::string("Off: unsupported target ") + object_kind_name(cmd.target.kind)};
    }
    std::size_t released = 0;
    for (const int seq : sequences)
      if (release_sequence(seq) != 0) ++released;
    last_message_ = sequences.size() == 1
        ? "Off Sequence " + std::to_string(sequences.front()) + (released ? "" : ": was not running")
        : "Off " + std::to_string(sequences.size()) + " sequence(s), " + std::to_string(released) + " running sequence(s) released";
    return {true, last_message_};
  }
  case CommandKind::Select:
  case CommandKind::SetAt:
  case CommandKind::Clear:
    if(!programmer.last_ok())return {false,programmer.last_message()};
    // The programmer's own levels live in their own layer, NOT in sequence 1's fade engine.
    // Writing them into seats_[1] meant selecting another fixture or `Off Fixture 1` replaced
    // the levels cue 999 was playing from the same map, so the running sequence went dark
    // (audit R3 §3.3: 94/128 -> 0/128 after `Fixture 2`).
    if (const auto error = validate_imported_levels(patch_, programmer.output_values(), programmer.output_attributes());
        !error.empty())
      return {false, error};
    programmer_values_ = programmer.output_values();
    // Raw channels bypass the patch and go straight to the wire, so they are
    // carried separately from the fixture map.
    channels_ = programmer.output_channels();
    attributes_ = programmer.output_attributes();
    dirty_ = true;
    // These cases are handled here, so the result must say so. Returning false made
    // every `Fixture 1 At 50` report an error to the user even though the value was
    // staged and sent.
    return {true, {}};
  default:
    // Everything else is handled by the programmer, or refused there. Saying so
    // here as well would double-report.
    //
    // Incomplete is the exception: the verb was understood and is only waiting for its argument, so
    // the console must not report failure. It does nothing, and the programmer reports the waiting
    // message. Spec C8.
    if (cmd.kind == CommandKind::Incomplete)
      return {true, {}};
    return {false, {}};
  }
}

std::vector<std::uint8_t> Console::dmx_frame(std::uint16_t universe) const {
  // Same conversion the sinks call, over the SAME cached frame that tick() handed the
  // sink: one calculation, two readers. Converting live maps here instead made the
  // monitor disagree with the wire whenever a fade, a master or a cue changed values
  // between ticks.
  auto effective = last_output_;
  // Before the first tick of a newly patched/loaded fixture there is no
  // cached intensity. Do not let a nonzero default bypass the master.
  for (const auto& entry : patch_.entries())
    if (entry.universe == universe && imported_default_percent(patch_, entry.fixture, "dim"))
      effective.try_emplace(entry.fixture, 0.0);
  auto levels = patch_.size() == 0
                    ? (universe == 1 ? percent_to_dmx(effective)
                                     : std::vector<std::uint8_t>(512, 0))
                    : percent_to_dmx_patched(effective, patch_, universe, last_attrs_);
  if (universe == 1)
    apply_raw_channels(levels, last_raw_);
  return levels;
}

// The frame loop asks this before deciding to stop. A sequence waiting on a Time or
// Follow trigger is doing work that only happens inside tick(), so a loop that stops
// ticking because nothing is fading freezes the sequence forever -- the exact failure
// the effect layer had before it was added to needs_frame().
bool Console::trigger_pending() const {
  for (const auto& [seq, started] : cue_started_) {
    static_cast<void>(started);
    if (auto_trigger_faults_.count(seq) || paused_sequences_.count(seq) ||
        (flashes_.count(seq) && flashes_.at(seq).temporary))
      continue;
    // This sequence's OWN position: a shared playhead made a trigger chain in sequence 2
    // look up sequence 1's cue numbers.
    const auto ph = playheads_.find(seq);
    const auto* cur = ph != playheads_.end() ? find_cue(seq, ph->second) : nullptr;
    if (cur == nullptr)
      continue;
    const auto* next = find_cue(seq, adjacent_cue(seq, cur->number, true));
    if (next == nullptr)
      continue;
    if (next->timing.trigger != CueTrigger::Go)
      return true;
  }
  return false;
}

std::map<int, double> Console::tick(double now, bool emit) {
  if (!has_clock_) {
    has_clock_ = true;
    last_now_ = now;
  }
  // Advance the effect clock by the scaled frame delta, not by `now`. Using
  // `now * speed` would make the phase jump every time the speed master moves, so
  // riding a speed fader would flick the rig instead of changing its rate.
  if (now > last_now_) {
    const double dt = now - last_now_;
    effect_clock_ += dt * effect_speed_;
    // Running timers advance on the same wall-clock delta. A countdown stops when it reaches
    // its countdown time; a stopwatch runs until paused, topped or switched off.
    for (auto& [number, t] : timers_) {
      static_cast<void>(number);
      if (!t.running)
        continue;
      t.elapsed += dt;
      if (t.countdown && t.elapsed >= t.countdown_time) {
        t.elapsed = t.countdown_time;
        t.running = false;
        t.paused = false;
        dirty_ = true;
      }
    }
  }
  last_now_ = std::max(last_now_, now);

  // Time and Follow triggers. Walk each sequence's playhead forward while the next
  // cue's trigger condition holds. A `while` rather than an `if` because a chain of
  // zero-interval Follow cues has to collapse in one tick; an `if` would advance one
  // cue per frame and stretch a 10-cue chain over 10 frames, which at 30fps is a
  // third of a second of unintended slowness.
  for (const auto& [seq, started] : cue_started_) {
    static_cast<void>(started);
    if (auto_trigger_faults_.count(seq) || paused_sequences_.count(seq) ||
        (flashes_.count(seq) && flashes_.at(seq).temporary))
      continue;
    // Bound the walk: a malformed show could otherwise chain forever inside one tick
    // and hang the window.
    std::set<int> automatic_targets;
    for (int guard = 0; guard < 512; ++guard) {
      // This sequence's OWN position: a shared playhead made a trigger chain in sequence 2
    // look up sequence 1's cue numbers.
    const auto ph = playheads_.find(seq);
    const auto* cur = ph != playheads_.end() ? find_cue(seq, ph->second) : nullptr;
      if (cur == nullptr)
        break;
      const auto* next = find_cue(seq, adjacent_cue(seq, cur->number, true));
      if (next == nullptr)
        break;
      if (next->timing.trigger == CueTrigger::Go)
        break;
      const double span = next->timing.trigger_time.value_or(0.0);
      const double base = next->timing.trigger == CueTrigger::Time
                              ? cue_started_[seq]
                              : cue_finished_[seq];
      if (now < base + span)
        break;
      if(!automatic_targets.insert(next->number).second) {
        auto_trigger_faults_.insert(seq);
        last_message_="Cue CMD: repeated automatic cue trigger refused (manual Go to continue)";
        std::fprintf(stderr,"%s\n",last_message_.c_str());
        break;
      }
      const auto r = go(seq, next->number, now,"Auto");
      if (!r.ok) {
        auto_trigger_faults_.insert(seq);
        std::fprintf(stderr,"automatic trigger refused: %s\n",r.message.c_str());
        break;
      }
      dirty_ = true;
      // Going a cue rewrites cue_started_/cue_finished_, so loop again with the new
      // reference rather than trusting a stale `base`.
    }
  }

  // Advance each independent fade before evaluating the same parameter
  // arbitration used by relative programmer entry.
  for(auto& [seq,fade]:seats_) (void)fade.tick(now);
  for(auto& [seq,fade]:channel_seats_) (void)fade.tick(now);
  for(auto& [seq,fade]:attr_seats_) (void)fade.tick(now);
  const auto playback=playback_levels();
  auto values=playback.values.fixtures;
  for(const auto& [key,level]:programmer_values_) {
    const auto old=values.find(key);
    if(old==values.end()||playback.explicit_fixtures.count(key)||level>old->second)
      values[key]=std::clamp(level,0.0,100.0);
  }
  // Effects are layered on the combined cue output before it leaves the console,
  // so a running effect reaches the rig on the same frames as the fades.
  const auto merged =
      effects_.size() == 0 ? values : effects_.apply(values, effect_clock_);

  auto selected_number = [&](int id) {
    return std::find(view_selection_.begin(), view_selection_.end(), id) !=
           view_selection_.end();
  };
  // Resolve only U1 intensity addresses whose relationship is known. A loaded
  // raw address may be a pan/colour parameter, so a multi-channel fixture's
  // unknown offsets must not be blindly set to zero.
  auto dimmer_address = [&](int fixture) -> int {
    if (patch_.size() == 0)
      return fixture >= 1 && fixture <= 512 ? fixture : 0;
    const auto* entry = patch_.find(fixture);
    if (!entry || entry->universe != 1)
      return 0;
    const auto dimmer = resolve_dimmer(patch_, fixture);
    if (dimmer.kind == DimmerKind::Physical)
      return entry->address + dimmer.offset;
    return 0;
  };
  auto selected_fixture = [&](int fixture) {
    if (view_selection_kind_ == ObjectKind::Fixture)
      return selected_number(fixture);
    if (view_selection_kind_ == ObjectKind::Channel) {
      const int address = dimmer_address(fixture);
      return address != 0 && selected_number(address);
    }
    return false;
  };

  // Highlight is a non-destructive selection overlay using the supported
  // dimmer value Full. Solo independently suppresses unselected dimmers.
  std::map<int, double> merged_view = merged;
  last_default_intensities_.clear();
  // Only an absent intensity receives its fallback. Add it after real HTP
  // and effects, but before Solo/Highlight and the grand master, otherwise a
  // nonzero physical dimmer default could bypass a blackout.
  for (const auto& entry : patch_.entries())
    if (const auto initial = imported_default_percent(patch_, entry.fixture, "dim");
        initial && merged_view.try_emplace(entry.fixture, *initial).second)
      last_default_intensities_.insert(entry.fixture);

  if (highlight_on_ && view_selection_kind_ == ObjectKind::Fixture)
    for (const int fixture : view_selection_) {
      merged_view[fixture] = 100.0;
      last_default_intensities_.erase(fixture);
    }
  if (solo_on_)
    for (auto& [fixture, level] : merged_view)
      if (!selected_fixture(fixture))
        level = 0.0;

  AttributeLevels attrs=playback.values.attributes;
  for(const auto& [key,level]:attributes_) {
    const auto old=attrs.find(key);
    if(old==attrs.end()||playback.explicit_attributes.count(key)||level>old->second)
      attrs[key]=level;
  }
  if (solo_on_) {
    for (auto& [key, level] : attrs) {
      const auto& [fixture, attribute] = key;
      if (selected_fixture(fixture))
        continue;
      if (is_dimmer_attribute(attribute))
        level = 0.0;
      // This port's known RGB/RGBW fixture profiles implement dimming as
      // multiplication of their colour levels. Supply a temporary zero master
      // even when the source has colour values but no explicit dimmer key.
      if (resolve_dimmer(patch_, fixture).kind == DimmerKind::Virtual)
        merged_view[fixture] = 0.0;
    }
  }
  // Local authored Group Masters act on actual fixture intensity after
  // Highlight/Solo, before the grand master. Unknown native masters never
  // enter this calculation. For virtual dimmers, the renderer's implicit
  // default is 100; materialize only the limited fixture master, not a
  // fabricated colour. Preserve raw multi-byte intensity conflict safety.
  GroupMasterPicture group_picture;
  if(!stage6_.group_masters.bindings().empty()){
    std::map<int,double> reference=merged_view;
    bool invalid=!executors_||!group_master_patch_change_allowed(patch_);
    for(const auto&[address,binding]:stage6_.group_masters.bindings()){
      (void)address;
      for(int fixture:group_master_programmer_.group_fixtures(binding.group)){
        const auto mapping=resolve_dimmer(patch_,fixture);
        if(mapping.kind==DimmerKind::Unavailable){invalid=true;continue;}
        const bool suppressed=solo_on_&&!selected_fixture(fixture);
        reference.try_emplace(fixture,mapping.kind==DimmerKind::Virtual&&!suppressed?100.:0.);
        const auto address_in_u1=dimmer_address(fixture);
        if(address_in_u1&&(mapping.fine_offset>=0||mapping.ultra_offset>=0)){
          const auto* entry=patch_.find(fixture);
          for(int offset:{mapping.offset,mapping.fine_offset,mapping.ultra_offset})if(offset>=0&&entry&&(playback.values.channels.count(entry->address+offset)||channels_.count(entry->address+offset)))invalid=true;
        }
      }
    }
    if(invalid){last_message_="Group Master: unresolved dimmer binding or raw multi-byte intensity conflict; previous frame retained";dirty_=true;return last_output_;}
    group_picture=stage6_.group_masters.apply(*executors_,group_master_programmer_,reference);
    if(!group_picture.ok()){last_message_="Group Master: invalid binding; previous frame retained";dirty_=true;return last_output_;}
    for(const auto&[fixture,level]:group_picture.intensities){
      const bool suppressed=solo_on_&&!selected_fixture(fixture);
      if(merged_view.count(fixture)||group_picture.factors.count(fixture)||group_picture.additive.count(fixture))
        merged_view[fixture]=suppressed?0.:level;
    }
  }
  const auto group_level=[&](int fixture,double level){const auto f=group_picture.factors.find(fixture),a=group_picture.additive.find(fixture);return std::clamp(std::max(level,a==group_picture.additive.end()?0.:a->second)*(f==group_picture.factors.end()?1.:f->second),0.,100.);};
  // Explicit intensity attributes use the same view and grand master as the
  // fixture dimmer map; non-intensity attributes remain untouched.
  for (auto& [key, level] : attrs) {
    if (!is_dimmer_attribute(key.second))
      continue;
    if (highlight_on_ && selected_fixture(key.first))
      level = 100.0;
    if(!solo_on_||selected_fixture(key.first))level=group_level(key.first,level);
    level = std::clamp(level * master_, 0.0, 100.0);
  }
  // The grand master scales the whole rig. Applying it before the sink is what
  // makes a master at 0 actually dark rather than merely drawn.
  std::map<int, double> scaled = merged_view;
  if (master_ < 1.0) {
    for (auto& [fixture, percent] : scaled) {
      static_cast<void>(fixture);
      percent = std::clamp(percent * master_, 0.0, 100.0);
    }
  }

  // Raw addresses are their own supported parameter namespace; apply the
  // global intensity master once to the winning value.
  auto raw=playback.values.channels;
  for(const auto& [key,level]:channels_) {
    const auto old=raw.find(key);
    if(old==raw.end()||playback.explicit_channels.count(key)||level>old->second)raw[key]=level;
  }
  for(auto& [key,level]:raw){if(!stage6_.group_masters.bindings().empty())for(const auto& entry:patch_.entries())if(entry.universe==1&&dimmer_address(entry.fixture)==key){level=group_level(entry.fixture,level);break;}level=std::clamp(level*master_,0.0,100.0);}
  // Raw channels remain distinct. A fixture selection can address a raw
  // contributor only where the patch maps that fixture's physical dimmer.
  if (highlight_on_) {
    for (const int id : view_selection_) {
      if (view_selection_kind_ == ObjectKind::Channel && id >= 1 && id <= 512) {
        {double level=100.;for(const auto& entry:patch_.entries())if(entry.universe==1&&dimmer_address(entry.fixture)==id){level=group_level(entry.fixture,level);break;}raw[id]=level*master_;}
      } else if (view_selection_kind_ == ObjectKind::Fixture) {
        const int address = dimmer_address(id);
        if (address != 0 && raw.count(address))
          raw[address] = group_level(id,100.)*master_;
      }
    }
  }
  if (solo_on_) {
    for (auto& [address, level] : raw) {
      const PatchEntry* owner = nullptr;
      for (const auto& entry : patch_.entries()) {
        if (entry.universe == 1 && address >= entry.address &&
            address < entry.address + entry.footprint) {
          owner = &entry;
          break;
        }
      }
      // Unpatched raw addresses are scalar levels in the port's Channel layer.
      // Within a patched multi-channel fixture, do not assume a raw attribute
      // is intensity without a usable dimmer mapping.
      if (owner && dimmer_address(owner->fixture) != address)
        continue;
      const bool selected = view_selection_kind_ == ObjectKind::Channel
                                ? selected_number(address)
                            : view_selection_kind_ == ObjectKind::Fixture
                                ? (owner ? selected_fixture(owner->fixture)
                                         : patch_.size() == 0 && selected_number(address))
                                : false;
      if (!selected)
        level = 0.0;
    }
  }
  // §A5 DMX Tester: layered LAST, over the show AND the programmer, because the tester is a manual
  // override an operator parks on a channel to find it -- not another contributor competing HTP.
  // A tester at 0 must be able to darken a channel the show holds at 100, which HTP could not do.
  // The tester is a local test output, deliberately outside the grand master.
  for (const auto& [address, percent] : tester_)
    raw[address] = percent;
  // Cache the exact picture handed to the sink so dmx_frame() converts the same values.
  last_attrs_ = attrs;
  last_raw_ = raw;
  if (emit) {
    if (output_)
      // The patch table is always supplied; an empty table falls back to the
      // identity mapping, so a show with no patch still behaves.
      // Every universe the patch uses, not just universe 1: a show spanning
      // several universes would otherwise lose all its other fixtures. The sink
      // decides the wire format, so this path serves Art-Net and sACN alike.
      // Raw channel levels are passed separately because they bypass the patch.
      output_->send_frame(scaled, patch_, raw, attrs);
    else
      ++frames_computed_;
  }
  // The frame just sent reflects the current state, so nothing is pending.
  dirty_ = false;
  last_output_ = scaled;
  last_raw_ = std::move(raw);
  return scaled;
}

PatchBatchResult Console::add_patch_batch(const PatchBatchRequest& request,const Programmer& programmer) {
  if(auto error=programming_access_guard(ProgrammingAccessRoute::PatchMutation);!error.empty())return {false,{},error};
  const auto refuse=[](std::string reason){return PatchBatchResult{false,{},std::move(reason)};};
  if(!source_show_.empty())
    return refuse("Patch wizard: native source patch cannot be rewritten; reopen a saved port-format copy first");
  PatchTable candidate=patch_;
  auto result=candidate.add_batch(request);
  if(!result.ok)return result;
  // Empty-table identity previously routed every Fixture level to U1.
  // Switching to an explicit map changes all of them, including numbers
  // outside the proposed batch. Existing nonempty maps also cannot activate
  // previously unpatched authored keys merely by allocating a new fixture.
  const bool first=patch_.size()==0;
  const std::set<int> new_ids(result.fixtures.begin(),result.fixtures.end());
  const auto affected=[&](int fixture){return first||new_ids.count(fixture)!=0;};
  const auto values=[&](const auto& map){
    return std::any_of(map.begin(),map.end(),[&](const auto& kv){return affected(kv.first);});
  };
  const auto attrs=[&](const auto& map){
    return std::any_of(map.begin(),map.end(),[&](const auto& kv){return affected(kv.first.first);});
  };
  const auto selected=[&](const auto& ids){return std::any_of(ids.begin(),ids.end(),affected);};
  const auto raw_span=[&](const auto& levels){
    for(const int id:result.fixtures){
      const auto* entry=candidate.find(id);
      if(!entry||entry->universe!=1)continue;
      const auto it=levels.lower_bound(entry->address);
      if(it!=levels.end()&&it->first<static_cast<int>(entry->address)+entry->footprint)return true;
    }
    return false;
  };
  for(const auto& cue:cues_)
    if(values(cue.values)||attrs(cue.attributes)||raw_span(cue.channels))
      return refuse("Patch wizard: affected fixture or raw span is referenced by stored cue "+std::to_string(cue.sequence)+"."+std::to_string(cue.number));
  for(const auto& [number,preset]:programmer.presets())
    if(values(preset.values)||attrs(preset.attributes))
      return refuse("Patch wizard: affected fixture is referenced by stored preset "+Programmer::preset_address_text(number));
  for(const auto& [number,fixtures]:programmer.groups()){
    if(programmer.group_kind(number)==ObjectKind::Channel){
      std::map<int,double> raw;
      for(int id:fixtures)raw[id]=0;
      if(raw_span(raw))return refuse("Patch wizard: affected raw span is referenced by Channel group "+std::to_string(number));
    }else if(selected(fixtures))
      return refuse("Patch wizard: affected fixture is referenced by stored group "+std::to_string(number));
  }
  for(const auto& effect:effects_.effects())
    if(selected(effect.fixtures))
      return refuse("Patch wizard: affected fixture is referenced by an effect");
  if(values(programmer.raw_values())||values(programmer.released_values())||
     values(programmer_values_)||attrs(programmer.attributes())||
     attrs(programmer.released_attributes())||attrs(attributes_)||
     raw_span(programmer.raw_channels())||raw_span(programmer.released_channels())||
     raw_span(channels_)||raw_span(tester_))
    return refuse("Patch wizard: affected fixture or raw span has programmer/tester values");
  if(values(preview_values_)||attrs(preview_attributes_)||raw_span(preview_channels_))
    return refuse("Patch wizard: affected fixture or raw span has preview levels");
  if((highlight_on_||solo_on_)&&(first||
      (view_selection_kind_==ObjectKind::Fixture&&selected(view_selection_))))
    return refuse("Patch wizard: switch off Highlight/Solo before changing affected fixtures");
  auto authored=last_output_;
  for(int id:last_default_intensities_)authored.erase(id);
  if(values(authored)||attrs(last_attrs_)||raw_span(last_raw_))
    return refuse("Patch wizard: affected fixture or raw span has live output");
  for(const auto& [seq,map]:tracked_)if(values(map))return refuse("Patch wizard: affected fixture has tracked sequence levels");
  for(const auto& [seq,map]:tracked_attrs_)if(attrs(map))return refuse("Patch wizard: affected fixture has tracked attributes");
  for(const auto& [seq,map]:tracked_channels_)if(raw_span(map))return refuse("Patch wizard: affected span has tracked raw channel levels");
  for(const auto& [seq,seat]:seats_)if(values(seat.values()))return refuse("Patch wizard: affected fixture has active fade levels");
  for(const auto& [seq,seat]:attr_seats_)if(attrs(seat.values()))return refuse("Patch wizard: affected fixture has active attribute fades");
  for(const auto& [seq,seat]:channel_seats_)if(raw_span(seat.values()))return refuse("Patch wizard: affected span has active raw fades");
  if(!group_master_patch_change_allowed(candidate))return refuse("Patch wizard: Group Master membership patch is bound; release assignment first");
  patch_=std::move(candidate);
  dirty_=true;
  last_message_=result.message;
  return result;
}

} // namespace gma2port

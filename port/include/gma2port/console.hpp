    #pragma once
#include "gma2port/output.hpp"
#include "gma2port/command.hpp"
#include "gma2port/selection_pools_io.hpp"
#include "gma2port/console_programming_access.hpp"
#include "gma2port/effect.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/fade.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/info_window.hpp"
#include "gma2port/layout_window.hpp"
#include "gma2port/camera_form_io.hpp"
#include "gma2port/timecode_store.hpp"
#include "gma2port/stage6_show_state.hpp"

#include <cstdint>
#include <map>
#include <set>
#include <tuple>
#include <memory>
#include <string>
#include <vector>

namespace gma2port {

// Attribute levels stored in a cue, keyed by (fixture, attribute). Kept next to
// `values` rather than inside it because a colour level is not a dimmer level:
// storing one in the other map would overwrite the fixture's intensity.
using CueAttributes = std::map<std::pair<int, std::string>, double>;

// A cue-triggered internal Goto only. No shell, macro, file, network,
// or general command string is stored or evaluated.
struct CueGoto {
    int cue=0;
    int executor=0;
    bool operator==(const CueGoto&) const = default;
    [[nodiscard]] bool valid() const { return cue>0 && cue<=1000000 && executor>0 && executor<=9999; }
    [[nodiscard]] std::string text() const {
        return "Goto Cue "+std::to_string(cue)+" Executor "+std::to_string(executor);
    }
};

// A cue the port itself stored: a snapshot of the programmer plus its timing.
struct StoredCue {
    int sequence = 1;
    int number = 1;
    std::map<int, double> values;
    // Raw DMX addresses, 1-based, bypassing the patch table. A show file stores
    // channel levels as DMX addresses, not fixture numbers: nothing in it says
    // "fixture 101 dimmer". Putting those addresses into `values` made the console
    // look them up as fixture numbers, find nothing in the patch, and emit a fully
    // dark frame while the cues, the patch and the fade were all correct. Measured:
    // theatre_demo_show, Go cue 2, universe 1 nonzero = 0.
    //
    // Kept separate rather than merged into `values` because the two key spaces are
    // different, and silently interchangeable only until the first show where they
    // disagree -- which is every real show.
    std::map<int, double> channels;
    // Colour/position levels. Without this a cue stored only the dimmer, so every
    // colour command was silently discarded at Store.
    CueAttributes attributes;
    FadeTiming timing;
    // Name set by `Label`. Empty means the cue has no stored label, which the
    // console shows as a bare cue number.
    std::string label;
    // True for a block cue: this cue holds the whole stage picture, not a delta. The
    // stored values are already absolute either way; the flag records the intent so a
    // reloaded show and an operator can tell the two apart.
    bool block = false;
    PresetLinks preset_links;
    std::optional<CueGoto> command;
};

// Read-only cue data used by the playback evaluator and the real Sequence
// Content/Tracking sheets. Raw DMX, fixture dimmers, and other attributes
// are separate key spaces throughout; a sheet never reinterprets an address.
struct CuePicture {
    std::map<int,double> values;
    std::map<int,double> channels;
    CueAttributes attributes;
};
[[nodiscard]] CuePicture tracked_picture(const std::vector<StoredCue>& cues,int sequence,int number);
enum class CueParameterKind { FixtureDimmer, FixtureAttribute, RawDmx };
struct CueParameterKey {
    CueParameterKind kind=CueParameterKind::FixtureDimmer;
    int id=0;
    std::string attribute;
    auto operator<=>(const CueParameterKey&) const=default;
};

// The running console: cues, a playhead, a fade, and an output.
//
// This is the smallest thing that can honestly be called a console rather than a
// show viewer: it stores what the programmer holds, advances on Go, moves values
// over the cue's fade time, and pushes frames out as Art-Net.
//
// What it is not: no effects beyond a single LFO layer, no show saving in the
// grandMA format, no MA-Net/sACN/timecode.
class Console {
public:
    // `output` may be null, in which case frames are computed and counted but not
    // sent. That keeps the timing behaviour testable with no network at all.
    // Takes any OutputSink, so Art-Net and sACN share the cue engine instead of
    // each needing its own copy of the fade and patch logic.
    explicit Console(std::shared_ptr<OutputSink> output = nullptr);

    // Applies a parsed command. Timing commands (Fade/Delay) set the values the
    // next Store records; they do not change the playhead.
    struct Result {
        bool ok = false;
        std::string message;
    };
    // Non-const programmer: saving and loading must carry groups and presets, which
    // live in the programmer because it owns the selection. A const parameter forced
    // them to be silently dropped from the show file.
    [[nodiscard]] Result apply(const Command& cmd, Programmer& programmer);
    [[nodiscard]] Programmer::Result apply_programmer(const Command& cmd, Programmer& programmer);
    // One shared show-owned inventory and active per-profile selection.
    [[nodiscard]] SelectionPools& selection_pools(){return selection_pools_;}
    [[nodiscard]] const SelectionPools& selection_pools()const{return selection_pools_;}
    [[nodiscard]] SelectionPoolState& selection_pool_state(){return selection_state_;}
    [[nodiscard]] const SelectionPoolState& selection_pool_state()const{return selection_state_;}
    [[nodiscard]] const std::vector<std::string>& selection_attribute_names()const{return selection_attr_names_;}
    [[nodiscard]] const std::vector<std::uint32_t>& selection_attribute_indices()const{return selection_attr_indices_;}
    [[nodiscard]] SelectionPoolResult set_selection_profile(unsigned);
    void install_native_selection_pools(NativeSelectionPools,std::vector<std::string>,std::vector<std::uint32_t>,unsigned profile=1);
    [[nodiscard]] SavedSelectionPools snapshot_selection_pools()const;
    void restore_selection_pools(SavedSelectionPools);
    [[nodiscard]] CameraStore& camera_pool(){return camera_profiles_.at(camera_profile_);}
    [[nodiscard]] const CameraStore& camera_pool()const{return camera_profiles_.at(camera_profile_);}
    [[nodiscard]] FormStore& form_pool(){return form_pool_;}
    [[nodiscard]] const FormStore& form_pool()const{return form_pool_;}
    [[nodiscard]] CameraResult set_camera_profile(unsigned);
    [[nodiscard]] Result apply_form_to_effect(int effect,int form);
    void install_native_camera_forms(const gma2::Container&,unsigned profile=1);
    void mark_native_camera_forms_unavailable();
    [[nodiscard]] TimecodeStore& timecode_store(){return timecode_store_;}
    [[nodiscard]] const TimecodeStore& timecode_store()const{return timecode_store_;}
    void install_native_timecode(const gma2::Container&);
    void mark_native_timecode_unavailable();
    [[nodiscard]] Result restore_timecode(const std::optional<TimecodeStore>&);
    [[nodiscard]] Stage6ShowState& stage6(){return stage6_;}
    [[nodiscard]] const Stage6ShowState& stage6()const{return stage6_;}
    [[nodiscard]] AgendaMediaState& agenda_media(){return stage6_.agenda_media;}
    [[nodiscard]] const AgendaMediaState& agenda_media()const{return stage6_.agenda_media;}
    void advance_agenda(AgendaClock,Programmer&);
    [[nodiscard]] Result agenda_test(unsigned,Programmer&);
    void install_native_stage6(const gma2::Container&);
    void mark_native_stage6_unavailable();
    [[nodiscard]] Result restore_stage6(const std::optional<SavedStage6Show>&);
    void install_native_timer_states();
    [[nodiscard]] bool group_master_group_change_allowed(const Programmer&,const Programmer&)const;
    [[nodiscard]] bool group_master_patch_change_allowed(const PatchTable&)const;
    void group_master_sync_programmer(const Programmer&);
    [[nodiscard]] Result assign_group_master(GroupMasterAddress,int,Programmer&);
    [[nodiscard]] Result set_physical_fader(std::size_t,double);
    void sync_group_master_bank();
    [[nodiscard]] bool restore_group_master_bank(const Programmer&);
    [[nodiscard]] Result stage6_object_action(const Command&,Programmer&);


    void advance_timecode(double now,Programmer&);
    [[nodiscard]] bool timecode_active()const;
    void record_timecode_fader(std::size_t actual_slot);
    [[nodiscard]] SavedCameraProfiles snapshot_camera_profiles()const;
    [[nodiscard]] SavedFormPool snapshot_form_pool()const;
    [[nodiscard]] std::map<int,StoredEffectCurve> snapshot_effect_curves()const;
    [[nodiscard]] Result restore_camera_forms(const std::optional<SavedCameraProfiles>&,
                                              const std::optional<SavedFormPool>&);
    void restore_effect_curve_provenance(std::map<int,StoredEffectCurve> curves){effect_curve_provenance_=std::move(curves);}
    void clear_command_filter(){clear_temporary_filter(selection_state_);}
    // Use after compound UI edits performed by a tested real programmer helper.
    // On refusal the previous programmer is restored with exact selection and links.
    [[nodiscard]] Programmer::Result filter_programmer_edit(Programmer&,const Programmer& before);
    void set_programming_access_readiness(ProgrammingAccessReadiness r){access_.set_readiness(r);}
    [[nodiscard]] ProgrammingAccessReadiness programming_access_readiness()const{return access_.readiness();}
    [[nodiscard]] std::optional<WorldAccessPolicy> programming_world_policy()const{return access_.policy(programming_access_view());}
    [[nodiscard]] std::string programming_access_guard(ProgrammingAccessRoute route)const{return access_.guard(programming_access_view(),route);}
    [[nodiscard]] const MatricksRouter& matricks_router()const{return access_.router();}
    void reset_programming_access_runtime(){access_.discard_runtime();}
    // Explicit actual public selection source for a resolved logical Channel
    // sheet click which the existing compatibility path expresses as Fixture.
    void note_public_selection_namespace(ObjectKind);



    // Advances the fade to `now` and emits one frame. Call this from the UI loop.
    // Returns the values currently on output.
    std::map<int, double> tick(double now, bool emit = true);

    [[nodiscard]] const std::map<int, double>& output_values() const {
        return last_output_;
    }
    // The DMX bytes the sink would send for universe `universe`, computed through the
    // same percent_to_dmx_patched the sinks use. A DMX monitor that re-derived
    // levels from percentages would show values that could disagree with the wire,
    // which defeats the point of a monitor.
    [[nodiscard]] std::vector<std::uint8_t> dmx_frame(std::uint16_t universe) const;
    [[nodiscard]] const std::vector<StoredCue>& cues() const { return cues_; }
    [[nodiscard]] int current_cue() const { return playhead_; }
    [[nodiscard]] int previous_cue_of(int sequence) const;
    // Direct stored-cue edit used by the two sequence data sheets. This uses
    // the same transactional merge and Cue Only shield as Update, without
    // altering the live programmer or selecting/playing an executor.
    [[nodiscard]] Result edit_cue_parameter(int sequence,int cue,const CueParameterKey& parameter,double percent,bool cue_only=false);
    // Sequence the playhead is in. Needed so an executor knows which sequence it is
    // playing: without it every executor button fired `Go Cue 1` regardless of the
    // sequence it was assigned to.
    [[nodiscard]] int current_sequence() const { return playhead_ > 0 ? playhead_sequence_ : 0; }

    // §F2: "Выбор исполнителя должен ... Менять цель команд, относящихся к выбранному
    // исполнителю." The click stored `selected_executor` on the SESSION, and the console never heard of
    // it -- so selecting an executor changed a green rectangle and retargeted nothing. The console owns
    // the command target, so the selection has to reach it.
    void select_executor_sequence(int sequence) { selected_sequence_ = sequence; selected_executor_slot_.reset(); }
    [[nodiscard]] bool select_executor_slot(std::size_t index);
    [[nodiscard]] std::optional<std::size_t> selected_executor_slot() const {
        return selected_executor_slot_;
    }
    [[nodiscard]] int selected_sequence() const {
        // With a selected physical slot its assignment is authoritative, even
        // when empty, moved, or re-assigned without selecting it again.
        if (selected_executor_slot_ && executors_)
            return executors_->sequence_of(*selected_executor_slot_);
        return selected_sequence_ > 0 ? selected_sequence_ : current_sequence();
    }

    // The state a sequence is currently holding, after tracking: every fixture any
    // cue in that sequence has touched, at its latest value. Exposed because tracking
    // is invisible otherwise, and "why is that fixture lit" is the question an
    // operator actually asks when it goes wrong.
    [[nodiscard]] const std::map<int, double>& tracked_values(int sequence) const;

    // Master level applied to the cue output, 0..1, as an executor fader does.
    // 1.0 means "no scaling". The fader scales what the fade engine computes
    // before it reaches the sink, so a fader at 0 really is darkness and not just
    // a drawn bar.
    void set_master(double level);
    // A sequence's own master from its executor fader. Separate from the grand
    // master so executor 3's fader cannot dim every other sequence.
    void set_sequence_master(int sequence, double level);
    // Speed master for the effect layer: a multiplier on effect time. 1.0 is the
    // authored speed, 2.0 twice as fast, 0.5 half speed. Zero is refused rather than
    // treated as "stopped", because holding an effect still is a separate feature and
    // silently freezing motion would look like a broken effect.
    void set_effect_speed(double factor);
    [[nodiscard]] double effect_speed() const { return effect_speed_; }
    // The effect clock, for tests and the status bar. It advances by the scaled frame
    // delta, not by wall-clock time.
    [[nodiscard]] double effect_clock() const { return effect_clock_; }
    [[nodiscard]] double master() const { return master_; }
    [[nodiscard]] bool highlight_on() const { return highlight_on_; }
    [[nodiscard]] bool solo_on() const { return solo_on_; }
    // Preview is a view of a cue, not a playback: loading one must leave every seat, playhead,
    // tracked state and therefore the DMX frame untouched. The desk's Preview editor shows the
    // accumulated (tracked) picture at the chosen cue while live output keeps running.
    [[nodiscard]] bool preview_loaded() const { return preview_loaded_; }
    [[nodiscard]] bool preview_edit() const { return preview_edit_; }
    [[nodiscard]] int preview_sequence() const { return preview_sequence_; }
    [[nodiscard]] int preview_cue() const { return preview_cue_; }
    [[nodiscard]] const std::map<int, double>& preview_values() const { return preview_values_; }
    [[nodiscard]] const std::map<int, double>& preview_channels() const {
        return preview_channels_;
    }
    [[nodiscard]] const CueAttributes& preview_attributes() const { return preview_attributes_; }

    // Timers (official Timer keyword and Timer Pool help, 3.9). Timer 1 is the predefined,
    // non-editable stopwatch. Others are created by `Assign Timer N /param = value`.
    struct TimerState {
        int number = 1;
        std::string name;
        bool countdown = false;
        bool running = false;
        bool paused = false;
        bool when_restarting_reset = false;
        double countdown_time = 0.0;
        double elapsed = 0.0;
    };
    [[nodiscard]] const TimerState* timer(int number) const;
    [[nodiscard]] bool timer_exists(int number) const { return timer(number) != nullptr; }
    // Seconds shown for a timer: elapsed for a stopwatch, remaining for a countdown. 0 for an
    // unknown timer.
    [[nodiscard]] double timer_value(int number) const;
    [[nodiscard]] int selected_timer() const { return selected_timer_; }
    [[nodiscard]] const std::map<int, TimerState>& timers() const { return timers_; }
    [[nodiscard]] bool fade_running() const {
        for (const auto& [seq, f] : seats_) {
            static_cast<void>(seq);
            if (f.running())
                return true;
        }
        for (const auto& [seq, f] : channel_seats_) {
            static_cast<void>(seq);
            if (f.running())
                return true;
        }
        return false;
    }
    [[nodiscard]] double fade_progress(double now) const {
        double best = 1.0;
        for (const auto& [seq, f] : seats_) {
            static_cast<void>(seq);
            best = std::min(best, f.progress(now));
        }
        for (const auto& [seq, f] : channel_seats_) {
            static_cast<void>(seq);
            best = std::min(best, f.progress(now));
        }
        return best;
    }
    [[nodiscard]] std::uint64_t frames_sent() const {
        return output_ ? output_->frames_sent() : frames_computed_;
    }
    // True when something changed that has not reached the wire yet: a stored cue,
    // a Go, a programmer edit, or a patch. The UI loop emits on this even when no
    // fade is running, so a snap cue actually sends a frame.
    [[nodiscard]] bool needs_frame() const { return dirty_ || effects_active(); }
    // A running effect is motion: it has to be re-sampled every frame or it stands
    // still. It previously set neither a fade nor a dirty flag, so an effect only
    // advanced when some other command forced a frame -- on a rig it looked frozen.
    [[nodiscard]] bool effects_active() const { return effects_.running_count() != 0; }
    [[nodiscard]] Result stop_effects(const std::vector<int>& numbers);
    // True while a cue in this sequence is waiting on a Time or Follow trigger. The
    // frame loop must keep running or the trigger can never fire: the advance happens
    // in tick(), and a loop that stops ticking because nothing is fading leaves the
    // sequence frozen forever. This is the same failure the effect layer had.
    [[nodiscard]] bool trigger_pending() const;
    [[nodiscard]] const std::string& last_message() const { return last_message_; }

    // The file the cues were loaded from, if any. Needed to save back into grandMA2's own
    // format: that writer edits the file it was given (the envelope, every endpoint and each
    // cue level are writable, but records cannot be added), so without a source file there is
    // nothing to edit and the save must fall back to the port's own format rather than pretend.
    void set_source_show(std::string path) { source_show_ = std::move(path);if(!source_show_.empty()){info_notes_complete_=false;(void)install_native_layouts({},false);mark_native_camera_forms_unavailable();mark_native_timecode_unavailable();} }
    [[nodiscard]] LayoutStore& layouts(){return layouts_;}
    [[nodiscard]] const LayoutStore& layouts()const{return layouts_;}
    [[nodiscard]] LayoutResult install_native_layouts(std::map<int,LayoutObject> objects,bool complete){
        auto result=layouts_.replace(std::move(objects),0,complete);if(!result.ok)(void)layouts_.replace({},0,false);
        native_layouts_=layouts_.objects();native_layouts_complete_=layouts_.pool_complete();return result;
    }
    [[nodiscard]] const InfoNoteStore& info_notes()const{return info_notes_;}
    [[nodiscard]] InfoNoteStore& info_notes(){return info_notes_;}
    [[nodiscard]] bool info_notes_complete()const{return info_notes_complete_;}
    [[nodiscard]] const std::set<InfoObjectKey>& info_known_objects()const{return info_known_objects_;}
    [[nodiscard]] bool info_note_known(const InfoObjectKey& key)const{return info_notes_complete_||info_known_objects_.count(key)>0||info_notes_.find(key)!=nullptr;}
    void restore_info_notes(InfoNoteStore notes,bool complete,std::set<InfoObjectKey> known={}){info_notes_=std::move(notes);info_notes_complete_=complete;info_known_objects_=std::move(known);native_info_baseline_.clear();}
    // Native decode may know individual empty notes without claiming coverage
    // of every object family. Retain the baseline for safe native Save refusal.
    void install_native_info_notes(InfoNoteStore notes,std::set<InfoObjectKey> known){restore_info_notes(std::move(notes),false,std::move(known));native_info_baseline_=info_notes_;}
    [[nodiscard]] std::optional<InfoObjectKey> last_started_info_object()const{
        if(last_started_sequence_>0&&last_started_cue_>0)return InfoObjectKey{InfoObjectKind::Cue,last_started_sequence_,last_started_cue_};
        return {};
    }
    [[nodiscard]] const std::string& source_show() const { return source_show_; }
    // Changes on EVERY successful Load, even when reloading the same file.
    // Explicit New Show action: replace all authored content and playback, but
    // retain physical master and configured output connection.
    void new_show(Programmer& programmer);
    [[nodiscard]] std::uint64_t load_revision() const { return load_revision_; }
    [[nodiscard]] const std::string& loaded_file() const { return loaded_file_; }
    // Snapshot the groups/presets that came with the source show. The native writer edits cue
    // levels only; Save refuses when any of these changed since the snapshot. Startup loaders
    // call this once after loading the show's pools into the programmer.
    void record_native_pool_baseline(const Programmer& programmer) {
        native_groups_ = programmer.groups();
        native_channel_groups_ = programmer.channel_groups();
        native_group_labels_ = programmer.group_labels();
        native_preset_labels_ = programmer.preset_labels();
        native_presets_ = programmer.presets();
        native_patch_entries_ = patch_.entries();
        native_patch_types_ = patch_.types();
        native_channel_attributes_ = patch_.channel_attributes();
        native_patch_inverted_.clear();
        for (const auto& entry : patch_.entries()) {
            native_patch_inverted_[entry.fixture] =
                {patch_.pan_inverted(entry.fixture), patch_.tilt_inverted(entry.fixture)};
        }
        native_macros_ = macros_;
        native_timers_ = timers_;
        native_executor_assignments_.clear();native_executor_page_labels_.clear();
        if (executors_){
            native_executor_page_labels_=executors_->page_labels();native_executor_addressing_=executors_->addressing();native_executor_size_=executors_->size();
            for (const auto& e : executors_->executors()){
                if(executors_->addressing()==ExecutorAddressing::NativePhysical&&!executors_->has_saved_slot(static_cast<std::size_t>(e.number-1)))continue;
                native_executor_assignments_[e.number] = {e.sequence,e.label,e.button_function,e.native_record_present,e.native_occupied,e.native_target_class,e.native_target_id,e.native_controls_verified,executors_->authored_fader(static_cast<std::size_t>(e.number-1))};
            }
        }
    }

    // Timing the next Store will record, as set by Fade/Delay.
    [[nodiscard]] const FadeTiming& pending_timing() const { return pending_timing_; }

    // Effects are layered on top of the cue output each frame. Exposed so the
    // command line and tests can add one without a second engine instance.
    [[nodiscard]] EffectEngine& effects() { return effects_; }
    [[nodiscard]] const EffectEngine& effects() const { return effects_; }
    // The effect most recently authored or edited. The Eff.Layer encoders (row 56) adjust the
    // selected effect, and the engine is otherwise keyed by number only. 0 = none selected.
    [[nodiscard]] int selected_effect() const { return selected_effect_; }
    void set_selected_effect(int n) { selected_effect_ = n; }

    // Puts a cue into the store directly. Used when restoring a saved show: the
    // Store command path goes through the programmer, which has no values yet at
    // load time. An existing cue with the same sequence and number is replaced.
    void put_cue(const StoredCue& cue);

    // Looks up one cue by sequence and number, or null. Public because loading a show
    // and testing the result both need to ask "did this cue actually arrive, with the
    // timing the file carried" -- and checking that through the cue list means
    // re-implementing the same search outside the class.
    [[nodiscard]] const StoredCue* find_cue(int sequence, int number) const;

    // The cue number each sequence's own playhead sits on, or 0 when that sequence has not been
    // started. Separate from current_cue() because that reports the LAST-Go sequence only; the
    // executor grid asks about EVERY executor at once, and answering with the global playhead made
    // every card show the same cue (FIX-23).
    [[nodiscard]] int current_cue_of(int sequence) const;

    // Cue numbers whose stored values already cover everything the programmer is holding, i.e.
    // cues that `Update` would actually change. The desk LIGHTS the Update key when there is
    // something to update, and that is a fact about the show and the programmer -- not a guess.
    //
    // Returned as (sequence, cue) pairs so a multi-sequence show cannot light Update for a cue in
    // the wrong sequence. Empty means "nothing to update", which is what makes the key dark.
    struct UpdatableCue {
        int sequence = 1;
        int number = 0;
        std::size_t matches = 0; // how many staged fixtures the cue already holds
    };
    [[nodiscard]] std::vector<UpdatableCue> updatable_cues(const Programmer& programmer) const;

    // Editing operations. They return the number of cues affected so the caller
    // can report a real count instead of a cheerful acknowledgement. Each refuses
    // to act on a cue that does not exist.
    [[nodiscard]] std::size_t delete_cue(int sequence, int number);
    [[nodiscard]] std::size_t copy_cue(int sequence, int from, int to, bool move);
    [[nodiscard]] bool label_cue(int sequence, int number, const std::string& label);
    // Edits one stored general timing value, including downward intensity times.
    [[nodiscard]] bool set_cue_timing(int sequence, int number, const std::string& field,
                                      double seconds);
    [[nodiscard]] bool set_cue_trigger(int sequence,int number,CueTrigger trigger);
    [[nodiscard]] Result set_cue_command(int sequence,int number,const std::string& text);

    // Releases one sequence's influence on the output, which is what `Off Executor N`
    // does. The sequence stops contributing; its cues, its fader and its assignment
    // are all kept, because Off is not Delete. Other sequences and the programmer keep
    // driving the fixtures they were driving, which is the whole point: Off on one
    // executor must not black out a rig another executor is still holding.
    //
    // Returns the number of trackers released (0 when the sequence was not running), so
    // a caller can tell a real release from an Off on something already off.
    [[nodiscard]] std::size_t release_sequence(int sequence);
    // True when this sequence is currently holding the output. The UI needs it to draw
    // an executor as running without guessing from a button flag.
    [[nodiscard]] bool sequence_active(int sequence) const;
    [[nodiscard]] bool sequence_paused(int sequence) const {
        return paused_sequences_.count(sequence) != 0;
    }
    [[nodiscard]] int adjacent_cue(int sequence, int number, bool forward) const;
    [[nodiscard]] Result press_executor(std::size_t index, bool pressed, bool force_flash = false);
    [[nodiscard]] Result executor_action(std::size_t index, ButtonFunction function,
                                        int switch_state = -1);

    // Patch table. Fixtures are patched to real universe/address pairs so output
    // addresses the right channels instead of assuming fixture N is channel N,
    // which is wrong for every real show.
    // Structural removal is an all-or-nothing operation on the current fixture
    // selection. It refuses references that would lose or reroute existing output.
    [[nodiscard]] Result unpatch_selected(const Programmer& programmer);
    [[nodiscard]] PatchBatchResult add_patch_batch(const PatchBatchRequest&, const Programmer&);
    [[nodiscard]] PatchTable& patch() { return patch_; }
    [[nodiscard]] const PatchTable& patch() const { return patch_; }

    // Executor bank the `Assign` command edits. Optional: a front end that shows no
    // executors (the offscreen renderer, most tests) leaves it null and Assign then
    // reports that honestly instead of pretending to have moved something.
    void set_executors(ExecutorBank* bank) { executors_ = bank; }
    [[nodiscard]] ExecutorBank* executors() const { return executors_; }

    // §A4 Link Last Go: the executor whose Go was pressed LAST, as an index into the bank, or -1.
    //
    // This lives on the console rather than only in the UI because a Go can arrive two ways -- a click
    // on the executor key and the command `Go Executor 201` -- and §A4 says "the executor on which this
    // user pressed Go last", not "the executor they clicked last". Keeping it only in the click handler
    // made the link mode work by mouse and silently fail from the command line.
    [[nodiscard]] std::optional<std::size_t> playback_executor_of(int sequence)const{
        const auto i=playback_executor_.find(sequence);
        if(i==playback_executor_.end()||!executors_||i->second>=executors_->size()||executors_->sequence_of(i->second)!=sequence)return {};
        return i->second;
    }
    [[nodiscard]] double playback_master_of(int sequence)const{return sequence_master(sequence);}
    [[nodiscard]] int last_go_executor() const { return last_go_executor_; }
    void note_go_executor(int index) { last_go_executor_ = index; }

    // §A5: "Release All снимает воздействие DMX Tester, а не выключает всё шоу."
    //
    // So a DMX Tester has to EXIST for that sentence to mean anything, and the port did not
    // have one: `Release All` on the DMX Sheet sent `Clear`, which pushes the programmer to
    // the wire -- the opposite of what the spec describes. It turned the show on and called
    // that releasing.
    //
    // The Tester is a manual level parked on an address, layered ON TOP of everything else
    // (programmer, cues, masters) and independent of all of them. Setting one changes nothing
    // in the show; clearing them changes nothing in the show either. That is the whole point of
    // the distinction the spec draws.
    void set_tester_level(int address, double percent);
    void clear_tester();
    [[nodiscard]] bool tester_active() const { return !tester_.empty(); }
    [[nodiscard]] const std::map<int, double>& tester_levels() const { return tester_; }

    // Macros: named sequences of commands, stored as the text the user typed and
    // re-parsed when run. Re-parsing is deliberate: one representation cannot drift
    // from what the command line accepts.
    [[nodiscard]] const std::map<int, std::vector<std::string>>& macros() const {
        return macros_;
    }
    // Appends one command to macro `number`.
    void append_macro(int number, const std::string& command);
    // Runs macro `number`. Returns the number of commands that succeeded, and false
    // when the macro does not exist or hit a failure. Refuses to recurse into itself:
    // a macro that calls itself would otherwise loop until the process dies.
    [[nodiscard]] Result run_macro(int number, Programmer& programmer);

private:
    [[nodiscard]] Result executor_action_impl(std::size_t,ButtonFunction,int);
    void record_timecode_event(const std::optional<TimecodeEvent>&);
    Stage6ShowState stage6_;
    Programmer group_master_programmer_; // actual group membership snapshot, no live programmer values
    TimecodeStore timecode_store_;
    std::optional<std::map<unsigned,TimecodeObject>> native_timecode_baseline_;
    bool native_timecode_complete_=false,timecode_dispatching_=false;
    std::optional<double> timecode_now_;
    double timecode_fraction_=0;
    SelectionPools selection_pools_=SelectionPools::factory();
    SelectionPoolState selection_state_;
    std::map<unsigned,SelectionPoolState> selection_states_;
    std::vector<std::string> selection_attr_names_;
    std::vector<std::uint32_t> selection_attr_indices_;
    std::string native_selection_baseline_;
    ConsoleProgrammingAccess access_;
    [[nodiscard]] ProgrammingAccessContext programming_access_context(){return {selection_pools_,selection_state_,patch_,selection_attr_names_,selection_attr_indices_};}
    [[nodiscard]] ProgrammingAccessView programming_access_view()const{return {selection_pools_,selection_state_,patch_,selection_attr_names_,selection_attr_indices_};}
    [[nodiscard]] std::pair<Programmer,FilterDecision> filtered_store_source(const Programmer&)const;
    [[nodiscard]] bool unrestricted_filter()const;
    [[nodiscard]] std::string selection_access_error()const;
    void sync_access_selection(const Programmer&);
    [[nodiscard]] Result selection_object_action(const Command&,Programmer&);
    [[nodiscard]] std::size_t executor_slot(int number) const {
        return executors_ ? executors_->command_slot(number) : ExecutorBank::kInvalidSlot;
    }
    [[nodiscard]] int implicit_cue_sequence() const {
        return selected_executor_slot_ ? selected_sequence() : (selected_sequence_ > 0 ? selected_sequence_ : 1);
    }

    Result store(const Command& cmd, const Programmer& programmer);
    // Merges the programmer into an existing cue instead of replacing it, keeping
    // that cue's own timing. Rejecting nothing here would let Update invent a cue.
    Result update(const Command& cmd, const Programmer& programmer);
    Result update_values(const Command& cmd,const std::map<int,double>& values,
                         const std::map<int,double>& channels,const CueAttributes& attributes,
                         const PresetLinks& links);
    void refresh_cue_preset_links(Programmer& programmer);
    Result go(int cue_number, double now);
    // Sequence-aware Go: a cue number is only unique inside its sequence.
    //
    // `verb` names the command the operator actually typed ("Goto" or "Go"). Both share this
    // path because the JUMP is the same, but a Goto that fails must not report itself as a Go:
    // the operator typed Goto precisely because they wanted the named cue and nothing else.
    Result go(int sequence, int cue_number, double now, const char* verb = "Go",
              bool snap = false);
    struct CuePlanStep { int sequence; int cue; std::optional<std::size_t> executor; };
    [[nodiscard]] Result plan_cue_actions(int sequence,int cue,std::vector<CuePlanStep>& plan,
                                          const std::optional<CueGoto>* replacement=nullptr) const;
    Result go_single(int sequence,int cue,double now,const char* verb,bool snap);
    Result pause_sequence(int sequence, int switch_state);
    void cancel_flash(int sequence);
    [[nodiscard]] double sequence_master(int sequence) const;
    [[nodiscard]] ExecutorPriority sequence_priority(int sequence) const;
    struct PlaybackLevels {
        ProgrammerPlaybackBase values;
        std::set<int> explicit_fixtures,explicit_channels;
        std::set<AttributeKey> explicit_attributes;
    };
    [[nodiscard]] PlaybackLevels playback_levels() const;
    struct ParameterStamps {
        std::map<int,std::uint64_t> fixtures,channels;
        std::map<AttributeKey,std::uint64_t> attributes;
    };
    std::map<int,ParameterStamps> parameter_stamps_;
    std::uint64_t playback_stamp_=0;
    std::map<int,std::size_t> playback_executor_;


    std::vector<StoredCue> cues_;
    PatchTable patch_;
    // Raw channel levels from `Channel n At v`, kept apart from fixtures because
    // they address the wire directly instead of going through the patch.
    std::map<int, double> channels_;
    // Per-attribute levels staged by the programmer, forwarded to the sink.
    AttributeLevels attributes_;
    std::shared_ptr<OutputSink> output_;
    // One fade engine per sequence, so two sequences can play at once. Keyed by
    // sequence number; created on first use.
    std::map<int, FadeEngine> seats_;
    // Tracked state per sequence: the accumulated picture after the last Go. A cue
    // stores only what it changes, so playing cue 2 must keep cue 1's untouched
    // fixtures alive. Replacing the state with just the cue's own values is what
    // makes every cue a blackout of everything it does not mention.
    std::map<int, std::map<int, double>> tracked_;
    // Raw DMX tracking, per sequence, keyed by 1-based address. A show cue carries
    // addresses, so its picture is tracked here and not in `tracked_`, which is keyed
    // by fixture number. Mixing the two is what made every loaded show play dark.
    std::map<int, std::map<int, double>> tracked_channels_;
    std::map<int, AttributeLevels> tracked_attrs_;
    // Attribute fades, one per sequence, so colour moves over the cue's fade time
    // instead of snapping at the start while the dimmer creeps.
    std::map<int, AttributeFadeEngine> attr_seats_;
    // Raw-channel fades, one per sequence. Native cues carry their timing (fade/delay), and
    // `tracked_channels_` alone snapped every raw DMX cue at Go regardless of the cue's fade time.
    std::map<int, FadeEngine> channel_seats_;
    // Per-sequence master from its executor fader, 0..1.
    std::map<int, double> masters_;
    std::map<int, double> paused_sequences_;
    struct FlashHold {
        std::size_t index = 0;
        bool temporary = false;
        double authored = 1.0;
        std::optional<double> previous_master;
    };
    std::map<int, FlashHold> flashes_;
    // Last frame handed to the caller, for output_values().
    std::map<int, double> last_output_;
    // Effective fallback intensity is cached for output, never authored data.
    std::set<int> last_default_intensities_;
    // Raw channel levels and attribute levels of the same last ticked frame. dmx_frame()
    // converts these instead of rebuilding a second picture from live maps, so the monitor
    // and the sink can never disagree about what was sent.
    std::map<int, double> last_raw_;
    AttributeLevels last_attrs_;
    EffectEngine effects_;
   int selected_effect_ = 0;
    // Optional executor bank, used only by Assign. Null when the front end shows no
    // executors.
    ExecutorBank* executors_ = nullptr;
    // §A4 Link Last Go: index of the executor whose Go fired last, -1 when none.
    int last_go_executor_ = -1;
    // §A5 DMX Tester: manual levels keyed by 1-based absolute address, layered over the show.
    // Separate from `channels_` (which IS the programmer's raw contribution) because the two are
    // cleared by different keys and one must never be mistaken for the other.
    std::map<int, double> tester_;
    // Snapshot of the groups/presets/labels that came with the native source show. The native
    // writer edits cue levels only; if the operator changed any of these since Load, Save must
    // refuse instead of replying "Saved" over a file that silently kept the old pool objects.
    std::map<int, std::vector<int>> native_groups_;
    std::set<int> native_channel_groups_;
    std::map<int, std::string> native_group_labels_;
    std::map<int, std::string> native_preset_labels_;
    std::map<int, Programmer::Preset> native_presets_;
    // Patch, macros and timers are show data the native writer also cannot edit. Their baseline
    // at Load is compared at Save so `Patch Fixture 999`, `Macro 999 ...` and `Assign Timer 4`
    // cannot answer "Saved" with the source SHA unchanged (audit R3 §3.2).
    std::vector<PatchEntry> native_patch_entries_;
    std::map<int, std::string> native_patch_types_;
    std::map<int, std::pair<bool, bool>> native_patch_inverted_;
    std::map<std::pair<int, int>, std::string> native_channel_attributes_;
    std::map<int, std::vector<std::string>> native_macros_;
    std::map<int, TimerState> native_timers_;
    using NativeExecutorAssignment=std::tuple<int,std::string,ButtonFunction,bool,bool,std::uint32_t,std::uint32_t,bool,double>;
    std::map<int,NativeExecutorAssignment> native_executor_assignments_;
    std::map<std::size_t,std::string> native_executor_page_labels_;
    ExecutorAddressing native_executor_addressing_=ExecutorAddressing::Legacy;
    std::size_t native_executor_size_=0;
    // The programmer's contribution to the output. It used to be written straight into
    // seats_[1].set_values(), which is also sequence 1's fade engine: selecting another fixture
    // or `Off Fixture 1` wiped the level cue 999 was playing (audit R3 §3.3). Kept apart and
    // merged HTP with the sequence engines in tick().
    std::map<int, double> programmer_values_;
    // Macros, keyed by number. Commands are kept as text.
    std::map<int, std::vector<std::string>> macros_;
    // Macros currently running, so a self-call is caught instead of recursing. A
    // depth counter would also work but would allow a whole chain of loops; naming
    // the running macro makes the refusal say which one.
    std::vector<int> running_macros_;
    FadeTiming pending_timing_;
    int playhead_ = 0;
    int playhead_sequence_ = 1;
    // §F2: the sequence the SELECTED executor is assigned to. 0 means "nothing selected", and then
    // selected_sequence() falls back to the playhead so existing callers keep their meaning.
    int selected_sequence_ = 0;
    std::optional<std::size_t> selected_executor_slot_;
    // One playhead per sequence. A single shared playhead meant `Go Sequence 2` looked for a cue
    // AFTER sequence 1's cue number, so a show whose sequences both start at cue 1 could only ever
    // play the first one: the second Go answered "no cue after 1 in sequence 2". A console runs
    // sequences independently, so the position has to be independent too.
    std::map<int, int> playheads_;
    std::map<int,int> previous_playheads_;
    // Executor master, 0..1. Scales cue output before it reaches the sink.
    double master_ = 1.0;
    // Effect time multiplier and the accumulated effect clock. The clock is summed
    // per tick rather than computed as `now * speed` because changing the speed
    // mid-run must not teleport the phase, which is what scaling wall-clock does.
    double effect_speed_ = 1.0;
    double effect_clock_ = 0.0;
    // Current selection copied during apply(), not stored levels. Highlight is a view.
    bool highlight_on_ = false;
    bool solo_on_ = false;
    std::vector<int> view_selection_;
    ObjectKind view_selection_kind_ = ObjectKind::None;
    // Preview: a loaded cue and its editor latch, kept in their own fields so nothing in tick()
    // reads them. A preview that touched the live trackers would be a playback, not a view.
    bool preview_loaded_ = false;
    // Timers, keyed by number. Timer 1 is seeded in the constructor as the predefined stopwatch.
    std::map<int, TimerState> timers_;
    int selected_timer_ = 0;
    bool preview_edit_ = false;
    int preview_sequence_ = 0;
    int preview_cue_ = 0;
    std::map<int, double> preview_values_;
    std::map<int, double> preview_channels_;
    CueAttributes preview_attributes_;
    // When each sequence's current cue started and finished fading, for the Time and
    // Follow triggers. Without these a trigger would be a stored setting nothing acts
    // on -- the cue list would claim a cue follows and the desk would sit there.
    std::map<int, double> cue_started_;
    std::map<int, double> cue_finished_;
    std::set<int> auto_trigger_faults_; // disarmed after failed/repeated automatic action until manual Go
    std::uint64_t frames_computed_ = 0;
    // Set when an edit or a Go changed what should be on the wire. A snap cue
    // finishes its fade immediately, so without this flag nothing would ever be
    // sent for it: the UI only emits while a fade is running.
    bool dirty_ = true;
    std::string last_message_;
    // Source show file, so a save can edit it in grandMA2's own format. Empty means no source,
    // and the save then uses the port's own format.
    std::string source_show_;
    std::map<unsigned,CameraStore> camera_profiles_;
    unsigned camera_profile_=1;
    FormStore form_pool_;
    std::optional<SavedCameraProfiles> native_camera_baseline_;
    std::optional<SavedFormPool> native_form_baseline_;
    std::map<int,StoredEffectCurve> effect_curve_provenance_;
    LayoutStore layouts_;
    std::map<int,LayoutObject> native_layouts_;
    bool native_layouts_complete_=true;
    InfoNoteStore info_notes_,native_info_baseline_;
    std::set<InfoObjectKey> info_known_objects_;
    bool info_notes_complete_=true;
    int last_started_sequence_=0,last_started_cue_=0;
    std::string loaded_file_;
    std::uint64_t load_revision_ = 0;
    void reset_show_playback(Programmer& programmer);
    void restore_saved_executor_masters();
    bool has_clock_ = false;
    double last_now_ = 0.0;
};

} // namespace gma2port

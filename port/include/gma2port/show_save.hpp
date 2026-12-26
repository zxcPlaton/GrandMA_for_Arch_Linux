#pragma once
#include "gma2port/console.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/executor.hpp"

#include <string>
#include <set>
#include <vector>

namespace gma2port {

// The port's own show format.
//
// This is NOT grandMA2's format and makes no attempt to be. The original show
// container is a compressed binary object graph whose property layer is
// populated at runtime; writing it back would be a claim the port cannot back.
// Instead the port saves what it can actually own: stored cues with their
// timings, effects, and executor levels.
//
// The file is a small, readable text format so a user can inspect and diff it,
// and so a mismatch is obvious rather than hidden inside a binary blob.
//
// Layout:
//   gma2port-show 2  (reader also accepts version 1)
//   cue <seq> <number> fade=<f|-> delay=<d|->
//   v <fixture> <percent>
//   ...
//   effect <number> "name" base=<b> width=<w> period=<p> phase=<ph>
//   efixture <fixture>
//   ...
//   executor <number> "label" seq=<n> fader=<level> on=<0|1>
//   macro <number> "one command"
//   timer <number> "name" <countdown> <restart_reset> <seconds>
struct SavedCue {
    bool operator==(const SavedCue&) const = default;
    int sequence = 1;
    int number = 1;
    FadeTiming timing;
    std::map<int, double> values;
    // Raw DMX addresses (1-based), bypassing the patch table. Leaving them out meant a cue
    // stored from `Channel 1 At 50` reloaded empty even though Store reported it.
    std::map<int, double> channels;
    // Colour/position levels. Saving only `values` would drop every colour a cue
    // holds, so a reloaded show would play intensity from memory and colour from
    // nothing.
    std::map<std::pair<int, std::string>, double> attributes;
    // Block flag. A block cue holds the whole picture; without this a reloaded show
    // could not tell a block from a delta, so the intent would be lost even though
    // the values themselves survive.
    bool block = false;
    // Name set by `Label`. Missing here for a long time, and the consequence was
    // visible in the product, not just in code: a show saved through the port came
    // back with every cue label gone, because the writer had no field to write and
    // the reader had no field to fill. Measured on a two-cue file: in memory
    // label='second', after reload no label at all.
    std::string label;
    PresetLinks preset_links;
    std::optional<CueGoto> command;
};

struct SavedExecutor {
    bool operator==(const SavedExecutor&) const = default;
    int number = 1;
    // Sequence this executor drives. Without it a reloaded show reset every executor
    // to sequence N and the operator's assignment vanished.
    int sequence = 1;
    std::string label;
    double fader = 1.0;
    bool button_on = false;
    ButtonFunction button_function = ButtonFunction::Go;
    ExecutorPriority priority=ExecutorPriority::LegacyMax;
    bool native_record_present=false,native_occupied=false;
    std::uint32_t native_target_class=0,native_target_id=0;
    bool native_controls_verified=false;
};

struct SavedEffect {
    bool operator==(const SavedEffect&) const = default;
    int number = 1;
    std::string name;
    std::vector<int> fixtures;
    double base = 0.0;
    double width = 100.0;
    double period = 1.0;
    double phase = 0.0;
    // Waveform form. Missing from the file until audit R3 §3.3: a Ramp effect reloaded as the
    // default Lfo and produced a different light curve (43/94/145/94 instead of 43/69/94/120).
    std::string form = "Lfo";
    bool active=true; // old own files preserve their established running default
};

// A stored look as written to the show file: the dimmer levels and the attribute
// levels of each recorded fixture.
struct SavedPreset {
    bool operator==(const SavedPreset&) const = default;
    std::map<int, double> values;
    std::map<std::pair<int, std::string>, double> attributes;
    PresetScope scope=PresetScope::Legacy;
    std::string global_profile;
};

// Authored timer settings, not a running clock. Loaded timers always start stopped.
struct SavedTimer {
    bool operator==(const SavedTimer&) const = default;
    std::string name;
    bool countdown = false;
    bool when_restarting_reset = false;
    double countdown_time = 0.0;
};

struct SavedShow {
    ExecutorAddressing executor_addressing = ExecutorAddressing::Legacy; // absent from older files
    std::size_t native_executor_page_span=0;
    std::map<std::size_t,std::string> native_executor_pages; // every real page, unnamed included
    std::vector<SavedCue> cues;
    std::vector<SavedEffect> effects;
    std::vector<SavedExecutor> executors;
    // Patch entries. Without these the patch is lost on every save, and a reloaded
    // show would light fixture N on channel N instead of its real address.
    std::vector<PatchEntry> patches;
    // Fixture names by fixture number, collected while reading and applied to `patches` once the whole
    // file is in. They arrive as their own `fxname` record because the `patch` line is whitespace-
    // tokenised and a real name has spaces in it ("WALL COLOR 2 R").
    std::map<int, std::string> patch_names;
    // Fixture types keyed by fixture. Kept parallel to `patches` rather than inside
    // PatchEntry so that struct stays a four-field aggregate; without this a saved
    // RGBW would reload as a plain dimmer and its colours would go dark.
    std::map<int, std::string> patch_types;
    std::vector<FixtureProfile> fixture_profiles; // exact imported profiles used by this show
    // Pan/tilt inversion, keyed by fixture: bit 1 pan, bit 2 tilt. A mirrored axis is
    // a property of how a mover is hung, so it is show data. Losing it on reload would
    // point every mover the wrong way and look like a broken patch.
    std::map<int, unsigned char> patch_inverted;
    // Groups: an operator's fixture selections ("the back truss"). They live in the
    // programmer, and leaving them out of the file meant every save silently lost
    // them -- a reloaded show answered `Group 1 does not exist`.
    std::map<int, std::vector<int>> groups;
    // Group names. Kept beside the fixture lists rather than inside them, so an
    // unnamed group stays absent instead of carrying a fake empty name.
    std::map<int, std::string> group_labels;
    std::set<int> channel_groups; // explicit typed U1 channel groups
    // Presets: stored looks, keyed by preset number. A preset is show data, not
    // transient programmer state, so losing one costs the whole recorded look.
    std::map<int, SavedPreset> presets;
    // §A1: preset names, keyed by preset_key(type, slot) exactly as the programmer holds them. Written
    // as a separate `plabel` record for the same reason group names are: the `preset` line keeps its
    // shape, and a name containing spaces cannot trip a list reader.
    std::map<int, std::string> preset_labels;
    // Channel → attribute map (fixture, channel offset) -> attribute name. Without it a port-format
    // save/reload lost the Fixture Sheet's attribute columns and the channel-attribute links the
    // native load rebuilt from the file (audit R3 §3.3 "связи 349 -> 0").
    std::map<std::pair<int, int>, std::string> channel_attributes;
    std::map<int, std::vector<std::string>> macros;
    std::map<int, SavedTimer> timers; // user timers 2..9999; stopwatch 1 is predefined
    // Object-owned Info notes, not transient editor text or window settings.
    // Native note decode is partial; conversion preserves that
    // uncertainty rather than claiming the original show had no notes.
    std::map<int,LayoutObject> layouts;
    int selected_layout=0;
    bool layout_pool_complete=true;
    InfoNoteStore info_notes;
    std::set<InfoObjectKey> info_known_objects;
    bool info_notes_complete=true;
    std::optional<SavedCameraProfiles> camera_profiles;
    std::optional<SavedFormPool> forms;
    std::map<int,StoredEffectCurve> effect_curves;
    std::optional<SavedSelectionPools> selection_pools; // absent in earlier own shows
    std::optional<TimecodeStore> timecodes; // authored definitions only in the file; restore stopped
    std::optional<SavedStage6Show> stage6; // definitions/opaque source metadata only; no external runtime

};

// Compare all serialized show data, excluding patch_names (a parser scratch index already
// applied to patches). A cue count alone cannot detect lost fixture/colour/timer settings.
[[nodiscard]] bool same_show_data(const SavedShow& lhs, const SavedShow& rhs);
[[nodiscard]] ExecutorBank make_saved_bank(const SavedShow& show);

// Writes the show. Returns false and sets `error` on failure instead of throwing,
// so a failed save can be reported in the command line response.
[[nodiscard]] bool save_show(const std::string& path, const SavedShow& show,
                             std::string& error);

// Reads a show written by save_show. Returns false on a malformed file; a partial
// file must never load as if it were complete.
[[nodiscard]] bool load_show(const std::string& path, SavedShow& out, std::string& error);

// Bridges the live console into the saved representation and back.
[[nodiscard]] SavedShow snapshot(const Console& console, const ExecutorBank& bank);
void restore(const SavedShow& show, Console& console, ExecutorBank& bank);

} // namespace gma2port

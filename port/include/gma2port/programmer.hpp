#pragma once
#include "gma2port/command.hpp"
#include "gma2port/preset_links.hpp"
#include "gma2port/patch.hpp"

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gma2port {

// One fixture's or channel's value in the programmer.
struct ProgrammerValue {
    int number = 0;
    double percent = 0.0;
    bool is_zero = false;    // meaningful for Zero vs absolute 0
    bool is_fixture = true;  // false means this is a raw DMX channel
    // Empty for a dimmer level, otherwise the attribute name. Without it the
    // programmer panel showed nothing after `At Red Full`, so a colour command
    // looked like it had done nothing even though the wire changed.
    std::string attribute;
};

// A snapshot of the current playback layer before Grand Master, highlight,
// solo, and effects. The three key spaces are intentionally distinct.
struct ProgrammerPlaybackBase {
    std::map<int,double> fixtures;
    std::map<int,double> channels;
    AttributeLevels attributes;
};

// The programmer: values staged for output.
//
// Scope is stated plainly because it matters: this is an **in-memory** model
// used by the port's UI. It does not drive DMX, does not talk to MA-Net and does
// not write to a show file. It exists so the command line behaves like the real
// one (At, Clear, Off, selection feedback), not so the port can control rigs.
enum class ProgrammerParameterKind { Dimmer, RawChannel, Attribute };
struct ProgrammerParameterKey {
    ProgrammerParameterKind kind=ProgrammerParameterKind::Dimmer;
    int number=0;
    std::string attribute;
    auto operator<=>(const ProgrammerParameterKey&)const=default;
};
class Programmer {
public:
    // Applies a parsed command and returns the console-style response line.
    // Commands this programmer cannot perform return an explicit failure text
    // rather than a cheerful acknowledgement.
    struct Result {
        bool ok = false;
        std::string message;
    };
    [[nodiscard]] Result apply(const Command& cmd, const PatchTable* patch = nullptr,
                               const ProgrammerPlaybackBase* playback = nullptr);

    // Console filtering uses a candidate programmer and exact edited parameter keys.
    // Restore denied keys including active/released state and source links; do not
    // change the selection or unrelated pool objects.
    [[nodiscard]] std::set<ProgrammerParameterKey> parameter_edits_since(const Programmer&) const;
    void restore_parameter_keys(const Programmer& from,const std::set<ProgrammerParameterKey>&);
    void retain_active_parameters(const std::set<ProgrammerParameterKey>&);
    Result set_command_result(Result result){last_ok_=result.ok;last_message_=result.message;return result;}

    // Current selection, as the console shows it above the command line.
    [[nodiscard]] const std::vector<int>& selection() const { return selection_; }
    [[nodiscard]] ObjectKind selection_kind() const {
        return selection_.empty() ? ObjectKind::None : selection_kind_;
    }

    // Values currently in the programmer, ordered by fixture number.
    [[nodiscard]] std::vector<ProgrammerValue> values() const;

    [[nodiscard]] std::size_t value_count() const { return values_.size(); }
    // Attributes count as content: `Fixture 1 At Red Full` stages a colour and
    // nothing else, so a dimmer-and-channel-only test called that programmer empty and
    // refused to store it.
    [[nodiscard]] bool empty() const {
        return values_.empty() && channels_.empty() && attributes_.empty();
    }
    [[nodiscard]] const std::string& last_message() const { return last_message_; }
    [[nodiscard]] bool last_ok() const { return last_ok_; }

    // Clears the last answer. The programmer replies "needs the console" to every
    // verb it does not own; when the console then executes that verb successfully,
    // the programmer's refusal is stale. Leaving it in place made a working command
    // look failed to anything reading last_message().
    void clear_last_message() {
        last_message_.clear();
        last_ok_ = true;
    }

    // Active-only access used by the console when it records a cue. Values are percents in 0..100, keyed by fixture.
    [[nodiscard]] const std::map<int, double>& raw_values() const { return values_; }

    // Second Clear deactivates values for Store but retains them in the
    // programmer and on output (official MA2 3.9 quick-start chapter 04).
    // Third Clear removes the inactive values. A direct edit reactivates
    // just the touched parameter; the others continue to output.
    [[nodiscard]] const std::map<int, double>& released_values() const { return released_; }
    [[nodiscard]] const std::map<int, double>& released_channels() const { return released_channels_; }
    [[nodiscard]] const AttributeLevels& released_attributes() const { return released_attributes_; }
    [[nodiscard]] std::map<int, double> output_values() const;
    [[nodiscard]] std::map<int, double> output_channels() const;
    [[nodiscard]] AttributeLevels output_attributes() const;

    [[nodiscard]] bool has_clearable_content() const {
        return !empty() || !released_.empty() || !released_channels_.empty() ||
               !released_attributes_.empty();
    }

    // Raw DMX channels, kept apart from fixtures. `Channel 10 At 50` writes here
    // and goes straight to channel 10 of universe 1, bypassing the patch, which
    // is what a channel layer does on the console.
    [[nodiscard]] const std::map<int, double>& raw_channels() const { return channels_; }

    // Per-attribute levels, keyed by (fixture, attribute). Kept apart from the
    // dimmer map because setting red must not overwrite the dimmer: one map for
    // both would make `At 50` and `At Red Full` fight over one slot.
    [[nodiscard]] const AttributeLevels& attributes() const { return attributes_; }

    // §A2 Display: Preset Readout. "Preset Readout is used to change how the preset ID is displayed
    // in sheets. This is relevant when an attribute gets its values from a preset." Preset recall
    // records which preset supplied each (fixture, attribute) and the fixture's dimmer, so the
    // sheets can print the preset ID instead of the raw value. Empty when the value was typed
    // directly (no preset), never an invented ID. Values are preset keys (see preset_key()).
    [[nodiscard]] int dimmer_preset_of(int fixture) const;
    [[nodiscard]] int attribute_preset_of(int fixture, const std::string& attribute) const;
    [[nodiscard]] const std::map<int, int>& dimmer_preset_sources() const { return dimmer_preset_; }
    [[nodiscard]] const std::map<std::pair<int, std::string>, int>& attribute_preset_sources() const {
        return attribute_preset_;
    }
    // Operator-facing ID for a preset key: "type.slot" for typed keys, "N" for flat ones, plus the
    // optional name, in the three documented Preset Readout forms.
    enum class PresetReadoutFormat { Names, Numbers, NumbersAndNames };
    [[nodiscard]] std::string preset_readout_text(int key, PresetReadoutFormat format) const;

    // Saved fixture selections. On a real console an operator works with groups
    // ("the back truss"), not with raw fixture numbers, so `Group 1` has to resolve
    // to the fixtures it was stored with.
    [[nodiscard]] const std::map<int, std::vector<int>>& groups() const { return groups_; }
    // Stores the current selection as group `number`. Returns how many fixtures.
    std::size_t store_group(int number);
    // Fixtures of a group, or an empty vector when it does not exist.
    [[nodiscard]] std::vector<int> group_fixtures(int number) const;
    [[nodiscard]] std::vector<int> group_members(int number) const;
    [[nodiscard]] ObjectKind group_kind(int number) const;
    [[nodiscard]] const std::set<int>& channel_groups() const { return channel_groups_; }
    std::size_t delete_group(int number);
    // Copies or moves group `from` to `to`. Returns 0 when the source is missing, 1 for a fresh
    // write, 2 when source and destination are the same (a no-op, not a missing object), and 3 when
    // an existing group was replaced. The same codes as Console::copy_cue, so a caller never has to
    // infer the outcome from how many groups exist afterwards.
    std::size_t copy_group(int from, int to, bool move);

    // Group names. On a real console a group is called "back truss", not "3", and the
    // operator reads that name in the pool. Names travel with Save/Load for the same
    // reason the fixtures do: a reloaded show that forgot them is a different show
    // to work with.
    void label_group(int number, const std::string& label);
    [[nodiscard]] std::string group_label(int number) const;
    [[nodiscard]] const std::map<int, std::string>& group_labels() const {
        return group_labels_;
    }
    // Replaces the names wholesale at Load time, like the other collections.
    void set_group_labels(std::map<int, std::string> labels);

    // A stored look: the levels captured from the programmer. Declared before the
    // accessors so they can name it.
    struct Preset {
        std::map<int, double> values; // fixture -> percent
        AttributeLevels attributes;   // (fixture, attribute) -> percent
        PresetScope scope=PresetScope::Legacy;
        std::string global_profile;
    };
    // Saves the staged levels as preset `number`; returns the entry count.
    std::size_t store_preset(int number);
    // Saves as a TYPED preset address, "<type>.<slot>" -- the form goal.txt:530 uses
    // (`Store Preset 1.2`). Kept beside the integer overload because a flat store already exists and
    // must keep working: redefining every preset as typed would change the meaning of every show this
    // port has already saved.
    //
    // Typed presets are keyed by preset_key(type, slot). The key spaces cannot collide: a flat preset
    // N lands on key N (0 <= N < kTypedPresetBase), a typed one on a key that is always >=
    // kTypedPresetBase. The flat space used to be unbounded and the slot stride 1000, so flat 105001
    // and typed 5.1 were the same map entry and typed 5.1001 collided with 6.1 (audit R3 P0-A).
    // A typed address that does not fit its slot field is REFUSED by preset_key_valid() before any
    // mutation instead of silently wrapping into another type.
    std::size_t store_preset_at(int type, int slot);
    Result store_scoped_preset(int type,int slot,PresetScope scope,const PatchTable& patch);
    std::vector<int> preset_eligible(int key,const PatchTable& patch) const;
    // Applies a TYPED preset address to `targets`.
    Result apply_preset_at(int type, int slot, const std::vector<int>& targets, const PatchTable* patch = nullptr);
    // The key a "<type>.<slot>" address maps to in presets(). Exposed so the pool, the command path and
    // Save/Load share one formula instead of three copies that can drift.
    [[nodiscard]] static int preset_key(int type, int slot);
    // True when (type, slot) is a representable typed address: 0 <= type, 0 <= slot < kSlotStride,
    // and type < kTypeCount so the packed key stays inside int. Callers validate BEFORE mutating;
    // a caller that ignores this gets a key outside the typed range, which preset_address_of() then
    // reports as NOT a typed address rather than misreading it as another preset.
    [[nodiscard]] static bool preset_key_valid(int type, int slot);
    // Inverse of preset_key(); false when the key is a flat preset or malformed.
    [[nodiscard]] static bool preset_address_of(int key, int& type, int& slot);
    // True when `number` is a valid flat preset key: 0 <= number < kTypedPresetBase. A flat number
    // at or above the base would alias a typed address (flat 105001 == typed 5.1); callers refuse it
    // before mutating rather than letting the two address spaces overlap.
    [[nodiscard]] static bool flat_preset_number_valid(int number);
    // Operator-facing form of a preset key: "type.slot" for a typed key, "N" for a flat one.
    [[nodiscard]] static std::string preset_address_text(int key);
    // The base typed keys start at, unchanged from the format already saved by this port so old
    // `.show` files keep loading (`plabel 101002 red` still means preset 1.2). Flat numbers are
    // strictly 0..kTypedPresetBase-1 and refused above it, and slots are 0..kSlotStride-1 and refused
    // beyond: without those two bounds flat 105001 aliased typed 5.1 and typed 5.1001 aliased typed
    // 6.1 (audit R3 P0-A).
    static constexpr int kTypedPresetBase = 100000;
    // Slot field width. Slots 0..999 fit, and the packing base + type*stride + slot stays inside int
    // for every type up to kMaxType inclusive (100000 + 2000000*1000 + 999 < INT_MAX).
    static constexpr int kSlotStride = 1000;
    static constexpr int kMaxType = 2000000;
    // Applies preset `number` to `targets`, in stored order. Applying in order is
    // what makes a preset reusable across rig positions instead of pinned to the
    // fixture numbers it was recorded from.
    Result apply_preset(int number, const std::vector<int>& targets, const PatchTable* patch = nullptr);
    [[nodiscard]] const std::map<int, Preset>& presets() const { return presets_; }
    [[nodiscard]] const PresetLinks& preset_links() const { return preset_links_; }
    void refresh_preset_links();
    std::size_t update_preset_original(int key);

    // Copies or moves preset `from` to `to`. Same return codes as copy_group: 0 missing source,
    // 1 fresh write, 2 source==destination, 3 replaced an existing preset. §C5/C6 asks for Copy/Move
    // on presets; the model already holds them, so refusing was a gap in the command path.
    std::size_t copy_preset(int from, int to, bool move);
    // Erases preset `number`. Returns how many presets were removed (0 or 1), so a caller cannot
    // report "deleted" for a number that was never stored.
    std::size_t delete_preset(int number);

    // Bulk replacement, used when a saved show is loaded. Loading replaces rather
    // than merges: a leftover group from the previous show would resolve to fixtures
    // the new show never had.
    void set_groups(std::map<int, std::vector<int>> groups, std::set<int> channel_groups = {});
    void set_presets(std::map<int, Preset> presets);

    // §A1: preset names. The preset pool is the largest pool in a real show (84 objects in
    // theatre_demo), and `Label Preset 1.2 "red"` was refused while `Label Group` worked -- not because
    // a preset cannot be named, but because no store existed. Kept apart from presets_ for the same
    // reason group names are kept apart from their fixtures: an unnamed preset is simply absent here,
    // never holding a fake empty string.
    //
    // Keyed by preset_key(type, slot), so a typed address and a flat number cannot collide.
    void label_preset(int key, const std::string& label);
    [[nodiscard]] std::string preset_label(int key) const;
    [[nodiscard]] const std::map<int, std::string>& preset_labels() const { return preset_labels_; }
    void set_preset_labels(std::map<int, std::string> labels);

    // Drops the staged values, released levels and selection (the `Clear` command). Public so a
    // Load can reset the programmer to match the newly loaded show instead of carrying the previous
    // show's manual levels into it (audit R3 §3.1). Pools are separate and replaced by set_* above.
    Result clear_all();

private:
    Result select(const Command& cmd);
    Result set_at(const Command& cmd, const PatchTable* patch, const ProgrammerPlaybackBase* playback);
    Result off(const Command& cmd);
    // The map an edit targets: fixtures or raw channels.
    [[nodiscard]] std::map<int, double>& edit_map(ObjectKind kind);
    [[nodiscard]] const std::map<int, double>& edit_map(ObjectKind kind) const;

    std::vector<int> selection_;
    // Keyed by fixture number so listing is stable regardless of edit order.
    std::map<int, double> values_;
    // Released (visible, inactive) levels -- see released_values().
    std::map<int, double> released_;
    // Raw channel levels, a separate namespace from fixtures.
    std::map<int, double> channels_;
    // Attribute levels, (fixture, attribute) -> percent.
    AttributeLevels attributes_;
    // Which preset supplied a staged value (fixture -> preset key; (fixture, attribute) -> key).
    // Maintained only by apply_preset(); a direct At command erases its entry, because the value no
    // longer comes from that preset and printing its ID would be a lie.
    std::map<int, int> dimmer_preset_;
    std::map<std::pair<int, std::string>, int> attribute_preset_;
    // Group number -> fixture numbers, captured from the selection at Store time.
    std::map<int, std::vector<int>> groups_;
    std::set<int> channel_groups_;
    // Group number -> operator-facing name. Kept apart from groups_ so a group can be
    // named without its fixture list being copied around, and so an unnamed group is
    // simply absent here instead of holding a fake empty name.
    std::map<int, std::string> group_labels_;
    // Preset number -> stored look.
    std::map<int, Preset> presets_;
    // preset_key(type, slot) -> operator-facing name. Typed keys only appear here, so a flat preset 7
    // and a typed 1.7 are separate labels as well as separate looks.
    std::map<int, std::string> preset_labels_;
    std::string last_message_;
    bool last_ok_ = true;
    ObjectKind selection_kind_ = ObjectKind::Fixture;
    std::map<int, double> released_channels_;
    AttributeLevels released_attributes_;
    PresetLinks preset_links_;
    std::set<ProgrammerParameterKey> last_parameter_edits_;
};

} // namespace gma2port

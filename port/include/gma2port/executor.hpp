#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <string>
#include <vector>

namespace gma2port {

// Older independent shows stored one dense bank, and allowed 201 as an alias
// for its first slot. Native imports only know physical buttons 201..220 and
// keep those in 30-wide pages. New independent shows keep full physical
// numbers: selecting fader 1 must not select or assign buttons 101 or 201.
enum class ExecutorAddressing { Legacy, NativeButtons, Physical, NativePhysical };

enum class ButtonFunction { Go, GoBack, Pause, Off, Toggle, Flash };
constexpr std::size_t kButtonFunctionCount = 6;
[[nodiscard]] const char* button_function_name(ButtonFunction f);
[[nodiscard]] std::optional<ButtonFunction> parse_button_function(std::string_view word);

// LegacyMax preserves the old port's behavior and is not MA HTP.
enum class ExecutorPriority { LegacyMax, Ltp, High };
[[nodiscard]] const char* executor_priority_name(ExecutorPriority p);
[[nodiscard]] std::optional<ExecutorPriority> parse_executor_priority(std::string_view word);

// One executor: a fader and a button, as on the console's right-hand column.
//
// The fader scales whatever the executor is playing (its master level). The
// primary button is assignable (Go by default). The playback engine handles
// its action, rather than approximating the button as a command-line label.
struct Executor {
    int number = 1;
    int sequence = 0; // an unassigned physical executor is not a sequence
    std::string label;
    double fader = 1.0; // 0..1 master applied to this sequence's output
    bool button_on = false;
    ButtonFunction button_function = ButtonFunction::Go;
    ExecutorPriority priority=ExecutorPriority::LegacyMax;
    // Actual source assignment identity is distinct from a resolved, playable
    // sequence. A class105 unassigned record and a missing record are not
    // interchangeable; unrecognized occupied objects never become fake empty.
    bool native_record_present=false,native_occupied=false;
    std::uint32_t native_target_class=0,native_target_id=0;
    bool native_controls_verified=false;
    int group_master=0; // local authored group-master reservation, never a sequence/native target
};

// A bank of independently assignable physical or imported executors.
//
// The fader scales the sequence's values; `flash` temporarily forces a fader to
// full while held, which is what the console's Flash button does. Levels are
// combined by taking the maximum per fixture (HTP), stated here because LTP
// would behave differently and the choice is a design decision, not a fact.
class ExecutorBank {
public:
    // Explicit legacy/synthetic fixture: assign one executor per supplied sequence.
    // Never used to infer assignments from a new or native show. Takes labels rather than
    // PoolItem so this header does not depend on the UI: the previous include was
    // a cycle, which forced a cast on an incomplete type and hid the dependency.
    void assign_sequences(const std::vector<std::string>& labels);
    // Restores exact authored slots and levels; never starts playback.
    void restore_slots(std::vector<Executor> slots,
                       ExecutorAddressing addressing = ExecutorAddressing::Legacy);
    // Physical slots are addressable controls, not evidence that any sequence exists.
    static constexpr std::size_t kPhysicalPageSize = 220;
    static constexpr std::size_t kMaxSlots = 9999; // existing local/legacy own-format bound
    static constexpr std::size_t kMaxNativeSlots = 999*kPhysicalPageSize; // bounded native page pool
    static constexpr std::size_t kInvalidSlot = static_cast<std::size_t>(-1);
    [[nodiscard]] ExecutorAddressing addressing() const { return addressing_; }
    [[nodiscard]] bool native_addressing() const{return addressing_==ExecutorAddressing::NativeButtons||addressing_==ExecutorAddressing::NativePhysical;}
    [[nodiscard]] bool physical_addressing()const{return addressing_==ExecutorAddressing::Physical||addressing_==ExecutorAddressing::NativePhysical;}
    // For NativePhysical every key is an actually stored page, even if its
    // authored label is empty. Positional null pages stay absent.
    bool set_page_labels(std::map<std::size_t,std::string> labels);
    [[nodiscard]] const std::map<std::size_t,std::string>& page_labels()const{return page_labels_;}
    // A printed number on a specified page; no result for an unimplemented
    // domain or a page which the loaded show does not carry.
    [[nodiscard]] std::optional<std::size_t> display_slot(std::size_t page_zero, int number) const;
    // Called on intentional interaction, not painting. Pages contain no show
    // records until a control has something to save. Legacy/native banks are
    // always left at their original size.
    [[nodiscard]] bool make_physical_page_available(std::size_t page_zero);
    [[nodiscard]] bool has_saved_slot(std::size_t index) const;
    // The existing command parser takes a single integer. These two helpers
    // preserve that convention on old shows without aliasing physical slots.
    [[nodiscard]] std::size_t command_slot(int number) const;
    [[nodiscard]] int command_number(std::size_t index) const;
    void new_show();
    [[nodiscard]] double authored_fader(std::size_t index) const;

    [[nodiscard]] const std::vector<Executor>& executors() const { return executors_; }
    [[nodiscard]] std::size_t size() const { return executors_.size(); }

    // Fader position for executor `index`, clamped to 0..1. Out-of-range indices
    // are ignored rather than silently resizing the bank.
    void set_fader(std::size_t index, double level);
    [[nodiscard]] double fader(std::size_t index) const;

    // Points executor `index` at sequence `sequence`. A show may put multiple
    // executors on the same sequence or leave any physical position unassigned. Returns false for an
    // out-of-range index or a non-positive sequence rather than doing nothing quietly.
    [[nodiscard]] bool assign_sequence(std::size_t index, int sequence);
    [[nodiscard]] bool reserve_group_master(std::size_t index,int group,std::string label,double level);
    [[nodiscard]] bool clear_group_master(std::size_t index);

    // Empties executor `index`, so it drives nothing. Separate from assign_sequence() because that one
    // refuses a non-positive sequence -- which made `Move Executor 2 At Executor 4` unable to clear its
    // source, so the bank ended with TWO executors on one sequence and the reply still said "Moved".
    [[nodiscard]] bool clear_assignment(std::size_t index);
    // Sequence executor `index` drives, or 0 when the index does not exist.
    [[nodiscard]] int sequence_of(std::size_t index) const;
    [[nodiscard]] bool assign_button(std::size_t index, ButtonFunction function);
    [[nodiscard]] bool assign_priority(std::size_t index,ExecutorPriority priority);
    [[nodiscard]] bool flashing(std::size_t index) const {
        return index < flashing_.size() && flashing_[index];
    }

    // Press/release the flash button. While held the executor goes to full and
    // the previous level is restored on release.
    void set_flash(std::size_t index, bool on);

    // Combines the given sequence outputs through their faders. Fixtures absent
    // from a sequence contribute nothing; the result is the per-fixture maximum.
    [[nodiscard]] std::map<int, double>
    combine(const std::vector<std::map<int, double>>& sequence_outputs) const;

private:
    ExecutorAddressing addressing_ = ExecutorAddressing::Legacy;
    std::vector<Executor> executors_;
    std::map<std::size_t,std::string> page_labels_;
    std::vector<double> saved_fader_; // level to restore after a flash
    std::vector<bool> flashing_;
};

} // namespace gma2port

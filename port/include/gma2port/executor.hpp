#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace gma2port {

// One executor: a fader and a button, as on the console's right-hand column.
//
// The fader scales whatever the executor is playing (its master level). The
// button is Go. This is the part of grandMA a user touches constantly, so it is
// modelled directly instead of being approximated by the command line.
struct Executor {
    int number = 1;
    int sequence = 1;
    std::string label;
    double fader = 1.0; // 0..1 master applied to this sequence's output
    bool button_on = false;
};

// A bank of executors, one per sequence.
//
// The fader scales the sequence's values; `flash` temporarily forces a fader to
// full while held, which is what the console's Flash button does. Levels are
// combined by taking the maximum per fixture (HTP), stated here because LTP
// would behave differently and the choice is a design decision, not a fact.
class ExecutorBank {
public:
    // One executor per sequence, which is the console's default assignment, so a
    // loaded show is immediately playable without setup. Takes labels rather than
    // PoolItem so this header does not depend on the UI: the previous include was
    // a cycle, which forced a cast on an incomplete type and hid the dependency.
    void assign_sequences(const std::vector<std::string>& labels);
    // Restores exact authored slots and levels; never starts playback.
    void restore_slots(std::vector<Executor> slots);
    // One ordinary 12-slot page for an independent new show; unused slots have no assignment.
    void new_show();
    [[nodiscard]] double authored_fader(std::size_t index) const;

    [[nodiscard]] const std::vector<Executor>& executors() const { return executors_; }
    [[nodiscard]] std::size_t size() const { return executors_.size(); }

    // Fader position for executor `index`, clamped to 0..1. Out-of-range indices
    // are ignored rather than silently resizing the bank.
    void set_fader(std::size_t index, double level);
    [[nodiscard]] double fader(std::size_t index) const;

    // Points executor `index` at sequence `sequence`. The default assignment is one
    // executor per sequence, but a real show puts several executors on one sequence
    // or leaves numbers unused, so the link has to be settable. Returns false for an
    // out-of-range index or a non-positive sequence rather than doing nothing quietly.
    [[nodiscard]] bool assign_sequence(std::size_t index, int sequence);
    // Empties executor `index`, so it drives nothing. Separate from assign_sequence() because that one
    // refuses a non-positive sequence -- which made `Move Executor 2 At Executor 4` unable to clear its
    // source, so the bank ended with TWO executors on one sequence and the reply still said "Moved".
    [[nodiscard]] bool clear_assignment(std::size_t index);
    // Sequence executor `index` drives, or 0 when the index does not exist.
    [[nodiscard]] int sequence_of(std::size_t index) const;

    // Press/release the flash button. While held the executor goes to full and
    // the previous level is restored on release.
    void set_flash(std::size_t index, bool on);

    // Combines the given sequence outputs through their faders. Fixtures absent
    // from a sequence contribute nothing; the result is the per-fixture maximum.
    [[nodiscard]] std::map<int, double>
    combine(const std::vector<std::map<int, double>>& sequence_outputs) const;

private:
    std::vector<Executor> executors_;
    std::vector<double> saved_fader_; // level to restore after a flash
    std::vector<bool> flashing_;
};

} // namespace gma2port

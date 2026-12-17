#pragma once
// Pool semantics (§B4): a pool cell responds to the CURRENT HARDWARE COMMAND, not to a fixed action.
//
// The spec's example is the Group Pool, and the rule generalises to every pool:
//
//   plain click on an existing group -> select that group's fixtures
//   Store  + cell                   -> store into that cell
//   Delete + cell                   -> delete it
//   Copy   + source then target     -> copy
//   Move   + source then target     -> move
//   Edit   + cell                   -> edit
//
// "Не реализовывай все пулы как одинаковый набор кнопок Go." So the action is derived from the
// pending command AND the pool's object kind -- a preset cell and a group cell do different things
// even though both are cells in a pool.
#include <cstddef>
#include <string>

namespace gma2port {

// What kind of objects a pool holds. The kind changes what a plain click means.
enum class PoolKind { Group, Preset, Sequence, Macro, Effect, Fixture, Timer };

const char* pool_kind_name(PoolKind k);
// The command keyword for the kind, as the parser knows it ("group", "preset", ...).
const char* pool_kind_keyword(PoolKind k);
// Resolves a typed window/command word ("Group", "FixturePool", "macro", ...) to the pool kind
// it names. Shared by the live window and the offscreen replay: before this only main.cpp knew
// the spellings, so `Window 1 Group` and `Window 1 Macro` opened a Pool window whose kind was
// still the default and both frames were identical.
bool pool_kind_from_name(const std::string& word, PoolKind& out);

// The result of clicking a pool cell.
enum class PoolAction {
    None,
    Select,  // make the cell's objects current (selection / recall)
    Store,   // write the programmer into the cell
    Delete,
    Copy,    // the click supplies one side of a copy
    Move,
    Edit,
    // The click cannot do anything honest in this state, and the reason must be reported rather
    // than a silent no-op or a guessed action.
    Refused,
};

const char* pool_action_name(PoolAction a);

// A pending command, as the command line holds it. Empty means no pending command.
//
// This is deliberately a small enum rather than the whole Command type: a pool cell only needs to
// know which hardware verb is waiting, and coupling it to the parser would make the pool untestable
// without a full parse.
enum class PendingVerb { None, Store, Delete, Copy, Move, Edit, Update, Off, Select };

PendingVerb pending_verb_from_word(const std::string& word);

// What a click on a cell does. `has_objects` is whether the cell currently holds anything: storing
// into an empty cell and selecting an empty cell are different, and deleting an empty cell is a
// refusal rather than a silent success.
struct PoolClick {
    PoolAction action = PoolAction::None;
    // Set when action == Refused: what the user needs to know.
    const char* reason = nullptr;
    // True when the click supplied the SOURCE of a copy/move; the next click supplies the target.
    bool expects_target = false;
};

PoolClick pool_click(PoolKind kind, PendingVerb verb, bool has_objects);

// Whether the pool kind offers a "Go" at all. A group or a preset has no playhead, so a pool full of
// Go buttons would be exactly the uniform fake the spec forbids.
bool pool_kind_has_go(PoolKind k);

// ---- pool cell geometry ---------------------------------------------------------------------
//
// A pool draws a 15px header and then one row per item at a fixed pitch. The click handler must use
// the SAME numbers, or a click selects the row above the one under the pointer -- on a pool that
// means recalling the wrong preset.
struct PoolLayout {
    int rows_top = 0; // first row's y
    int row_h = 15;
    int max_rows = 0;
};
PoolLayout pool_layout(int pool_y, int pool_h);

// Item index at `py`, or -1 in the header, above the first row, below the last drawn row, or
// outside the pool. `item_count` is how many items the pool actually holds.
int pool_item_at_point(const PoolLayout& layout, int pool_y, std::size_t item_count, int px,
                       int py);

} // namespace gma2port

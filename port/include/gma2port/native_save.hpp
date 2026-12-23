#pragma once
#include "gma2port/console.hpp"

#include <string>
#include <vector>

namespace gma2port {

// What a native save actually did. Counts are reported rather than summarised into a
// boolean because "0 cues written" and "0 levels written" mean very different things, and a
// cheerful "saved" over a file that received nothing is the failure this type exists to
// prevent.
struct NativeSaveReport {
    std::size_t cues_written = 0;
    // Cues appended to a sequence that did not contain them. The record is inserted, every
    // absolute endpoint after it moves, and the parent's count grows -- so this is the one
    // write that changes the file's length.
    std::size_t cues_added = 0;
    // Cues the source file does not contain AND that cannot be added: either their sequence has
    // no existing cue whose payload could be copied, or the insertion was refused.
    std::size_t cues_not_in_file = 0;
    // Cues present in the file but absent from the caller's list, i.e. deleted in the console.
    // Only non-zero when the caller passes `delete_missing = true`.
    std::size_t cues_deleted = 0;
    std::size_t levels_written = 0;
    // A level the decoder showed in the cue but whose record could not be rewritten.
    std::size_t levels_missing = 0;
    // Levels re-read from the written file and found equal to what was asked for.
    std::size_t levels_verified = 0;
    // Levels re-read and found different. Non-zero means the writer is broken and the caller
    // must report a failure, not a save.
    std::size_t levels_wrong_after_write = 0;
};

// Saves the running console's cues back into grandMA2's own show format.
//
// `source_path` is the show the cues came from: this writer edits that file (its envelope, the
// absolute endpoints and each cue level are all writable) rather than building one from
// nothing. Records cannot be added or removed, so a cue that the source file does not already
// contain is counted in `cues_not_in_file` and not invented.
//
// `delete_missing` removes cues that exist in the file but not in `cues`. It exists as a separate
// flag, and defaults to false, because the operation can destroy data: a caller that passes a
// PARTIAL list (one sequence, or only the cues it happened to touch) would silently erase every
// cue it did not mention. The console passes true because it loads the whole show first --
// measured on mean girls: installed=314, decoded in file=314, sequences where the console holds
// fewer cues than the file = 0.
//
// Returns false with a reason on I/O or format failure. Reads its own output back and compares
// every written level, because a writer that reports success on bytes nobody can decode would
// be worse than refusing.
[[nodiscard]] bool save_show_native(const std::string& source_path,
                                    const std::string& target_path,
                                    const std::vector<StoredCue>& cues, std::string& error,
                                    NativeSaveReport& report, bool delete_missing = false);

// Creates a NEW temporary file beside `target_path` and returns its path, or an empty string with
// `error` set. Uses O_CREAT|O_EXCL (mkstemp) in the target's own directory, because the previous
// predictable `target + ".tmp"` overwrote a file the operator already had there and then renamed it
// over the target (audit R3 P0-B). The caller owns the file and must remove it or rename it.
[[nodiscard]] std::string create_exclusive_temp_near(const std::string& target_path,
                                                     std::string& error);

} // namespace gma2port

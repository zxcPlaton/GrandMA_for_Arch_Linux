#pragma once
#include "gma2port/ui.hpp"
#include "gma2port/patch.hpp"
#include <map>
#include <string>
#include <utility>

namespace gma2port {

// Builds the port's view of a real show file.
//
// This lives in its own unit because both the live window and the offscreen
// renderer must draw the *same* data. When the offscreen renderer carried its
// own synthetic numbers, a screenshot could look right while the window showed
// something else entirely.
[[nodiscard]] ShowSummary load_summary(const std::string& path);

// Fills `patch` with the fixture addresses the show file actually carries.
//
// Returns how many fixtures were patched. Only fixtures whose subfixture names a
// real address are added: measured on real shows, a fixture with no subfixture, or
// whose subfixture address is all ones, has no patch anywhere in the file, and
// inventing one would put light on the wrong channels. A small return value
// therefore means "this show is mostly unpatched", which is information, not a
// failure.
std::size_t load_patch_from(const ShowSummary& summary, PatchTable& patch);

// Fills `out` with which attribute each channel of each fixture drives, keyed by
// (fixture number, 0-based channel offset inside the fixture).
//
// This is the link that makes a show's own vocabulary usable: without it the port can
// read 233 attribute names and still not know that channel 5 of a mover is GOBO1. The
// index lives in the channel record at +36 and refers to the show's attribute table
// (class 33), which ShowSummary::attribute_names carries.
//
// `patch` must already be filled by load_patch_from(): the fixture numbers are read
// from it rather than recomputed, so the two cannot disagree about which fixture a
// channel belongs to.
std::size_t load_channel_attributes(const ShowSummary& summary, const PatchTable& patch,
                                    std::map<std::pair<int, int>, std::string>& out);

// §B4: decodes a GROUP record's fixture list from its raw payload.
//
// Measured, not guessed: the name text sits inside the payload and immediately after it (no padding)
// comes a 32-bit count, then that many 32-bit fixture ids. The rule is checked end-to-end -- count in
// 1..1999, the whole array inside the record, every id in 1..100000 -- because a half-matching layout
// would return a plausible but wrong fixture set, which is worse than none.
//
// Returns an empty list when the record does not fit, so the caller must say the membership is
// unknown rather than select something.
[[nodiscard]] std::vector<int> decode_group_members(const std::vector<std::byte>& bytes,
                                                    std::size_t payload_offset,
                                                    std::size_t end_offset,
                                                    const std::string& name);

} // namespace gma2port

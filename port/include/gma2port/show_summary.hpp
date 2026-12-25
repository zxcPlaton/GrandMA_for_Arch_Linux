#pragma once
#include "gma2port/ui.hpp"
#include "gma2port/filters.hpp"
#include "gma2port/patch.hpp"
#include "gma2/tree.hpp"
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
[[nodiscard]] bool is_port_show(const std::string& path);
[[nodiscard]] ShowSummary summarize_port(const std::string& path, const Console& console,
                                        const Programmer& programmer, const ExecutorBank& bank);
[[nodiscard]] ShowSummary load_port_summary(const std::string& path);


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

// The desk's EFFECT POOL, read from its own object chain: DB_EFFECT_POOL_COLLECT (79) ->
// DB_EFFECT_POOL (80) -> DB_EFFECT (81).
//
// The chain is read here rather than taken from the generic tree because the tree's rule ("the largest
// child block that ends exactly at the parent's end") collapses the 80 level for this class: the pool
// record's payload opens with its own child count, so the flat interpretation starts four bytes later
// and still lands on the parent's endpoint. Both readings are structurally valid; only the nested one
// gives the desk's slot numbers.
//
// Slot numbers are the pool array's 1-based positions, and an empty slot KEEPS its number. Measured
// against the desk on one show: slots 1 and 15 empty, 4 = "Dimmer Sin", 12 = "RGB Chase",
// 27 = "P/T Circle".
//
// Returns an empty list when the show carries no class-79 record or its shape is not the measured one,
// so a pool that cannot be numbered says nothing rather than inventing numbers.
[[nodiscard]] std::vector<PoolItem> decode_effect_pool(const gma2::Container& container,
                                                       const std::vector<gma2::TreeNode>& roots);

// The Macro pool: show-registry says DB_MACRO_POOL_COLLECT = 87, DB_MACRO_POOL = 88, DB_MACRO = 89,
// DB_MACRO_LINE_OBJECT = 90. In practice every show stores the macros as direct class-89 children
// of the class-87 collect (with class-0 empty slots), and `mean girls` stores an empty class-88
// pool instead. Reading the pool by POSITION keeps empty slots so slot numbers match the desk.
// `collect_names(93)` used to populate `out.macros` -- class 93 is DB_SEQUENCE, so the Macro pool
// was showing sequence names ("SEQUENCE 1") while the show's real macros were never listed.
[[nodiscard]] std::vector<PoolItem> decode_macro_pool(const gma2::Container& container,
                                                      const std::vector<gma2::TreeNode>& roots);

// Exact modern 73 -> 74 -> sparse 75 pool. Returns false when framing is not verified;
// malformed individual records are omitted with a diagnostic; valid slots never compact.
[[nodiscard]] bool decode_native_group_pool(const gma2::Container& container,
                                            ShowSummary& out);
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

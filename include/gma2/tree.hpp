#pragma once
#include "gma2/binary_reader.hpp"
#include "gma2/container.hpp"
#include "gma2/record.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gma2 {

// One object in the show tree. `children` is populated for the classes whose
// payload grammar we have actually recovered; empty otherwise, which is an
// honest "not decoded yet", not "no children".
struct TreeNode {
    RootRecord record;
    std::vector<TreeNode> children;
    bool children_decoded = false;
};

// Recovers child objects for one record by trying every candidate position
// where a child block could start. A candidate is accepted only if the whole
// child block ends EXACTLY at the parent's end offset and every child record
// is well formed. That structural proof is why this works without a recovered
// per-class property schema: the original writer finishes every object exactly
// at its endpoint, and a wrong start cannot reproduce that.
//
// Returns false when no position produced a provably exact child block.
[[nodiscard]] bool decode_children(const Container& container, const RootRecord& parent,
                                   std::vector<RootRecord>& out, std::size_t max_children = 100000);

// Walks the whole show: every root, then children recursively where provable.
// Depth is bounded; records that cannot be proven are left with empty children.
[[nodiscard]] std::vector<TreeNode> build_tree(const Container& container,
                                               std::size_t max_depth = 8,
                                               std::size_t max_nodes = 200000);

// Counts nodes at each depth; used for reporting what was actually recovered.
struct TreeStats {
    std::size_t roots = 0;
    std::size_t nodes = 0;
    std::size_t decoded_children = 0;
    std::size_t max_depth = 0;
};
[[nodiscard]] TreeStats stats_of(const std::vector<TreeNode>& roots);

} // namespace gma2

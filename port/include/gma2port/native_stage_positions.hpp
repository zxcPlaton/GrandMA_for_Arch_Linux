#pragma once
#include "gma2port/patch.hpp"
#include "gma2/tree.hpp"
#include <map>
namespace gma2port {
// Exact subfixture links only; keyed by the owning class45 payload offset.
[[nodiscard]] std::map<std::size_t,StagePlacement> native_stage_positions(
    const gma2::Container&, const std::vector<gma2::TreeNode>&);
}

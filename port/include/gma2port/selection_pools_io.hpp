#pragma once
#include "gma2port/selection_pools.hpp"
#include <iosfwd>
namespace gma2port {
// Owned-format snapshot. Persistent IDs/settings only; called filters,
// temporary command filters, editor drafts and cursor subset are runtime.
// Unknown native objects preserve class/profile/slot/label and diagnostic,
// not private original record bytes or invalidated source-file offsets.
struct SavedSelectionPools {
    SelectionPools pools;
    std::map<unsigned,SelectionPoolState> states;
    std::vector<std::string> attribute_names;
    std::vector<std::uint32_t> attribute_indices;
};
// Counted versioned section, safe to embed in an own-show file. Reader
// consumes exactly one section, leaves any following line unread. Both
// validation and decoding are transactional; no partial inventory on failure.
[[nodiscard]] bool write_selection_pools(std::ostream&,const SavedSelectionPools&,std::string& error);
[[nodiscard]] bool read_selection_pools(std::istream&,SavedSelectionPools&,std::string& error);
[[nodiscard]] bool read_selection_pools_after_header(std::istream&,const std::string& header,SavedSelectionPools&,std::string& error);
} // namespace gma2port

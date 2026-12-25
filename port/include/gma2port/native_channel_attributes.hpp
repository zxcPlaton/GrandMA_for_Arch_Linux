#pragma once
#include "gma2/tree.hpp"
#include <map>
#include <optional>
#include <string>
namespace gma2port {
// Exact native channel-definition IDs, not class33 row order or subattribute IDs.
using NativeChannelAttributes = std::map<std::uint32_t,std::string>;
[[nodiscard]] NativeChannelAttributes native_channel_definitions(
    const gma2::Container&,const std::vector<gma2::TreeNode>&,
    const std::vector<std::string>& attribute_names,const std::vector<std::uint32_t>& attribute_ids);
[[nodiscard]] std::optional<std::string> native_channel_attribute(
    const gma2::Container&,const gma2::TreeNode&,const NativeChannelAttributes&);
}

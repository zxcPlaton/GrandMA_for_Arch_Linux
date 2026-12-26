#pragma once
#include "gma2port/image_pool.hpp"
#include "gma2port/plugin_pool.hpp"
#include "gma2port/native_timer_inventory.hpp"
#include <iosfwd>
#include <string>
namespace gma2port {
// Single optional own-show section. Image raw PNG is user-provided data,
// revalidated on load; Plugin text is inert, not auto-run. Native Timer
// availability/metadata is separate from Console's authored SavedTimer data.
struct AuxiliaryPools {
    ImagePoolStore images;
    PluginPoolStore plugins;
    NativeTimerInventory native_timers;
};
[[nodiscard]] bool write_auxiliary_pools(std::ostream&,const AuxiliaryPools&,std::string& error);
[[nodiscard]] bool read_auxiliary_pools(std::istream&,AuxiliaryPools&,std::string& error);
[[nodiscard]] bool read_auxiliary_pools_after_header(std::istream&,const std::string& header,AuxiliaryPools&,std::string& error);
} // namespace gma2port

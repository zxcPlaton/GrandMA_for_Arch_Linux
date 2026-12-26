#pragma once
#include "gma2port/patch.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace gma2port {

// Universe pool shows real patch usage. Native configured output/universe
// objects and MA licensing/routes have not been decoded by this model.
// The global protocol flag is NOT per-universe routing or proof of a signal.
struct UniverseWindowContext {
    const PatchTable* patch=nullptr;
    std::uint16_t selected_universe=1; // shared DMX/Setup display, not an output toggle
    const char* active_protocol=nullptr; // live console's existing active protocol
};
struct UniverseWindowState {int first_slot=1;};
struct UniverseUsage {
    std::size_t fixtures=0,patched_slots=0;
    bool operator==(const UniverseUsage&)const=default;
};
using UniverseInventory=std::map<std::uint16_t,UniverseUsage>;
struct UniverseCard {
    int number=0;
    std::optional<UniverseUsage> usage; // null if patch itself unavailable
    bool selected=false;
};
inline constexpr int kUniversePoolMax=65535;
[[nodiscard]] UniverseInventory universe_inventory(const PatchTable&);
[[nodiscard]] UniverseCard universe_window_card(int one_based,const UniverseWindowContext&,
                                                 const UniverseInventory&);
[[nodiscard]] int universe_window_slot_at(Rect body,PoolGridShape,const UniverseWindowState&,int x,int y);
void render_universe_window(Surface&,const Theme&,Rect body,const UniverseWindowState&,
                            const UniverseWindowContext&,PoolGridShape={});
struct UniverseWindowAction {
    bool consumed=false,ok=true;
    std::optional<std::uint16_t> selected_universe; // caller updates display selection only
    std::string message;
};
// Selection is the port's already available shared DMX monitor universe.
// It cannot start a sender or change any address/protocol route.
[[nodiscard]] UniverseWindowAction universe_window_click(Rect body,PoolGridShape,
                    UniverseWindowState&,const UniverseWindowContext&,int x,int y,int button,PendingVerb);
} // namespace gma2port


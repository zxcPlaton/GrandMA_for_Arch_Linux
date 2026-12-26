#pragma once
#include "gma2port/selection_pools.hpp"
namespace gma2port {
// Exact selected World authority. An opaque/absent world never becomes Full.
struct WorldAccessPolicy {
    unsigned slot=0;
    WorldDefinition definition;
    std::vector<std::string> native_attribute_names;
    std::vector<std::uint32_t> native_attribute_indices;
    [[nodiscard]] bool unrestricted()const{return definition.all_fixtures&&definition.attributes.all;}
    [[nodiscard]] std::optional<bool> fixture_visible(int fixture)const;
    [[nodiscard]] std::optional<bool> attribute_visible(const std::string&)const;
    [[nodiscard]] std::optional<bool> parameter_allowed(const ProgrammerParameterKey&)const;
};
struct WorldRouteResult {
    bool ok=false,changed=false;
    std::string message;
    bool scope_fully_cleared=false; // only set by scoped Clear completion
};
[[nodiscard]] std::optional<WorldAccessPolicy> selected_world_policy(const SelectionPools&,const SelectionPoolState&,
    const std::vector<std::string>& names={},const std::vector<std::uint32_t>& indices={});
struct WorldSelectionProjection {
    bool ok=false;
    std::vector<int> allowed;
    std::string diagnostic;
};
[[nodiscard]] WorldSelectionProjection project_world_selection(const WorldAccessPolicy&,ObjectKind,const std::vector<int>& ordered);
// Exact creation from actual selected rows + active attributes. No active
// attributes means All, not an empty filter. All-fixtures mode is explicit,
// never guessed from an empty selection. Raw unresolved channels refuse.
[[nodiscard]] std::pair<WorldRouteResult,std::optional<WorldDefinition>> capture_authored_world(const Programmer&,bool all_fixtures=false);
[[nodiscard]] WorldRouteResult store_authored_world(SelectionPools&,const Programmer&,unsigned slot,std::string label,bool all_fixtures=false);
// Activation must require *all* live programming/display routes enforced.
// Selection is trimmed but existing programmer values/links and playbacks stay
// intact. This module by itself does not authorize enabling restricted worlds.
[[nodiscard]] WorldRouteResult activate_world(const SelectionPools&,SelectionPoolState&,unsigned slot,Programmer&,
    const PatchTable*,bool all_routes_enforced,const std::vector<std::string>& names={},const std::vector<std::uint32_t>& indices={});
struct WorldStoreSource {bool ok=false;Programmer programmer;std::string diagnostic;};
// Scope Store/Update/Preset capture before applying a separate Filter.
[[nodiscard]] WorldStoreSource prepare_world_store_source(const WorldAccessPolicy&,const Programmer&);
// Used on an actual candidate direct At/preset edit before Console sync;
// known denied parameters are rolled back; unresolved identities abort.
[[nodiscard]] WorldRouteResult enforce_world_edit(const WorldAccessPolicy&,Programmer& candidate,const Programmer& before,const PatchTable* patch=nullptr);
// Clear in a restricted world is evaluated on actual accessible programmer
// content only. Denied active and inactive records and exact links are restored.
[[nodiscard]] WorldRouteResult clear_world_programmer(const WorldAccessPolicy&,Programmer&,bool full_clear=false);
} // namespace gma2port

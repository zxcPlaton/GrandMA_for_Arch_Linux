#pragma once
#include "gma2port/selection_pools.hpp"
#include "gma2port/matricks_command.hpp"
#include <optional>
#include <string_view>
namespace gma2port {
// An actual authoritative fallback domain from patch + selected World access.
// Fixture vs raw Channel must stay distinct. Logical authored Channel IDs have
// already been translated to Fixture IDs in the Programmer and use Fixture.
struct MatricksDomain {
    ObjectKind kind=ObjectKind::None;
    // Actual resolved IDs in caller-verified ascending public-ID order. For
    // authored logical Channels this may be nonascending Fixture IDs.
    std::vector<int> ordered_ids;
};
// Build an exact idle domain from actual declared patch. Fixture IDs and
// authored logical Channel IDs remain separate public namespaces. A legacy
// raw-Channel domain must be supplied explicitly by its real sheet/command
// caller; it is not guessed from fixture IDs or physical addresses.
[[nodiscard]] std::optional<MatricksDomain> matricks_patch_domain(const PatchTable&,ObjectKind public_kind,
    const std::optional<std::set<int>>& accessible_fixtures={});
struct MatricksRouteResult {
    bool ok=false,selection_changed=false;
    std::string message;
};
// This router is session-local, not a second selection engine. Every successful
// projection runs the actual Programmer Select operation on a candidate and
// commits the resulting selection without touching values/preset links.
// The Console caller synchronizes Highlight/Solo/output state via its normal
// Select path after success; this module never transmits or ticks.
class MatricksRouter {
public:
    // Explicit external selection replaces the base even when its IDs equal a
    // previously projected subset. Call ONLY for a real external select/At
    // with an explicit target, not for rendering or our own projection.
    [[nodiscard]] MatricksRouteResult adopt_external(const Programmer&,const SelectionPools&,const SelectionPoolState&);
    [[nodiscard]] MatricksRouteResult select_pool(const SelectionPools&,SelectionPoolState&,unsigned slot,
        Programmer&,const PatchTable* patch=nullptr);
    [[nodiscard]] MatricksRouteResult execute(const SelectionPools&,SelectionPoolState&,const MatricksRouteCommand&,
        Programmer&,const PatchTable* patch=nullptr,std::optional<MatricksDomain> domain={});
    // Save only the implemented simple width setting. Refuse nondefault Single
    // X/Y while the object format cannot encode those settings.
    [[nodiscard]] MatricksRouteResult store_simple(SelectionPools&,const SelectionPoolState&,unsigned slot,std::string label)const;
    void clear_all(const SelectionPools&,SelectionPoolState&);
    void discard_runtime(){cursor_.reset();kind_=ObjectKind::None;profile_=0;}
    [[nodiscard]] const std::optional<MatricksCursor>& cursor()const{return cursor_;}
    [[nodiscard]] ObjectKind selection_kind()const{return kind_;}
private:
    std::optional<MatricksCursor> cursor_;
    ObjectKind kind_=ObjectKind::None;
    unsigned profile_=0;
    [[nodiscard]] MatricksRouteResult reconcile(const Programmer&,const SelectionPools&,const SelectionPoolState&);
    [[nodiscard]] MatricksRouteResult project(Programmer&,const PatchTable*);
};
} // namespace gma2port

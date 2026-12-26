#pragma once
#include "gma2port/matricks_router.hpp"
#include "gma2port/world_access_router.hpp"
namespace gma2port {
// Owned by the Console, never per-window. All flags default false. Only the
// application integration may assert a readiness flag once every relevant
// selection/programming and display route is guarded and tested.
struct ProgrammingAccessReadiness {
    bool matricks=false;
    bool fixture_world=false;    // fixture membership + All attributes
    bool attribute_world=false;  // dynamic attribute fixture/channel/sheet/control visibility
};
struct ProgrammingAccessView {
    const SelectionPools& pools;
    const SelectionPoolState& selection;
    const PatchTable& patch;
    const std::vector<std::string>& attribute_names;
    const std::vector<std::uint32_t>& attribute_indices;
};
struct ProgrammingAccessContext {
    SelectionPools& pools;
    SelectionPoolState& selection;
    const PatchTable& patch;
    const std::vector<std::string>& attribute_names;
    const std::vector<std::uint32_t>& attribute_indices;
    operator ProgrammingAccessView()const{return {pools,selection,patch,attribute_names,attribute_indices};}
};
// Direct operations outside the ordinary programmer transaction are
// deliberately classified. They cannot accidentally become permitted merely
// by enabling fixture-only World selection.
enum class ProgrammingAccessRoute {
    ReadOnly, Playback, SafetyRelease, SelectionObject, ShowLifecycle,
    Selection, ValueEdit, Store, Update, ScopedClear, ProgrammerOff,
    DirectCueParameterEdit, WholeCueEdit, PatchMutation, FixtureEdit,
    DmxTesterWrite, LayoutMutation, EffectAuthoring, FormEffectEdit,
    PreviewEdit, Solo, WholePresetGroupEdit
};
struct AccessStoreSource {
    bool ok=false,uses_filter=false;
    Programmer programmer;
    FilterDecision filter;
    std::string diagnostic;
};
class ConsoleProgrammingAccess {
public:
    void set_readiness(ProgrammingAccessReadiness r){readiness_=r;}
    [[nodiscard]] ProgrammingAccessReadiness readiness()const{return readiness_;}
    [[nodiscard]] std::optional<WorldAccessPolicy> policy(const ProgrammingAccessView&)const;
    [[nodiscard]] bool world_ready(const WorldAccessPolicy&)const;
    [[nodiscard]] bool unrestricted_scope(const ProgrammingAccessView&)const;
    // Refuse unknown scopes and unintegrated direct mutation operations. The
    // explicitly implemented operations below also validate their exact values.
    [[nodiscard]] std::string guard(const ProgrammingAccessView&,ProgrammingAccessRoute)const;
    // A real explicit Selection already applied to a candidate. Validate
    // actual resolved IDs, project through World, and adopt as the new
    // ordered base, even when equal to an old MAtricks subset.
    [[nodiscard]] Programmer::Result commit_external_selection(const ProgrammingAccessContext&,Programmer& candidate,
        const Programmer& before,ObjectKind public_kind);
    // Single exact World + Filter intersection. Candidate already contains
    // actual edits. No intermediate stale touched-key recomputation. Refusal
    // restores the entire original programmer and preserves call/selection.
    // public_target is set only for a user explicit Fixture/Channel/Group
    // target. Internal helper selections are not external rebases.
    [[nodiscard]] Programmer::Result commit_value_edit(const ProgrammingAccessContext&,Programmer& candidate,
        const Programmer& before,std::optional<ObjectKind> public_target={},bool apply_filter=true);
    [[nodiscard]] AccessStoreSource prepare_store(const ProgrammingAccessView&,const Programmer&,bool apply_filter=true)const;
    void finish_store(const ProgrammingAccessContext&,const AccessStoreSource&,bool actual_success)const;
    [[nodiscard]] Programmer::Result activate_world(const ProgrammingAccessContext&,unsigned slot,Programmer&);
    [[nodiscard]] Programmer::Result select_matricks_pool(const ProgrammingAccessContext&,unsigned slot,Programmer&);
    [[nodiscard]] Programmer::Result matricks_action(const ProgrammingAccessContext&,const MatricksRouteCommand&,Programmer&,
        ObjectKind default_public=ObjectKind::Fixture,std::optional<MatricksDomain> explicit_raw_domain={});
    [[nodiscard]] Programmer::Result store_world(const ProgrammingAccessContext&,const Programmer&,unsigned slot,std::string label,bool all_fixtures=false);
    [[nodiscard]] Programmer::Result store_matricks(const ProgrammingAccessContext&,unsigned slot,std::string label);
    [[nodiscard]] Programmer::Result clear(const ProgrammingAccessContext&,Programmer&,bool full_clear=false);
    [[nodiscard]] Programmer::Result off(const ProgrammingAccessContext&,Programmer&,const Command&);
    // Show/profile changes discard only session runtime. Stored selected IDs
    // and object definitions stay owned by the show's selection state.
    void discard_runtime(){router_.discard_runtime();public_kind_=ObjectKind::None;}
    [[nodiscard]] const MatricksRouter& router()const{return router_;}
    [[nodiscard]] ObjectKind public_selection_kind()const{return public_kind_;}
    void note_public_selection_namespace(ObjectKind k){if(k==ObjectKind::Fixture||k==ObjectKind::Channel)public_kind_=k;}
private:
    ProgrammingAccessReadiness readiness_;
    MatricksRouter router_;
    ObjectKind public_kind_=ObjectKind::None;
    [[nodiscard]] std::string matricks_error(const ProgrammingAccessView&)const;
};
} // namespace gma2port

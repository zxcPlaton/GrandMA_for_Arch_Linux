#pragma once

#include "gma2/container.hpp"
#include "gma2port/programmer.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <utility>

namespace gma2port {

// Global Filter and World pools are different objects from the Mask and
// MAtricks pools in a User Profile. Exact one-based native slot identity is
// independent of names, sorting, null slots, view layout and current playback.
struct PoolOrigin {
    unsigned profile=0; // 0 = show-global
    unsigned slot=0;
    std::uint32_t native_class=0;
    bool native=false;
    std::size_t native_body_offset=0,native_body_size=0; // source provenance; never printed as object text
};
enum class ParameterLayer : unsigned { Value=0, ValueTimes=1, Effect=2 };
struct AttributeMembership {
    bool all=false;
    std::set<std::uint32_t> indices;
    // Own shows do not necessarily have original class33 numeric IDs.
    // Authored filters can use canonical attribute identities instead.
    // Do not mix the two domains in a single membership.
    std::set<std::string> names;
    AttributeMembership()=default;
    AttributeMembership(bool a,std::set<std::uint32_t> i={},std::set<std::string> n={})
      :all(a),indices(std::move(i)),names(std::move(n)){}
    [[nodiscard]] bool valid()const;
    bool operator==(const AttributeMembership&)const=default;
    [[nodiscard]] std::optional<bool> matches(std::optional<std::uint32_t> index,const std::string& name)const;
};
struct FilterDefinition {
    AttributeMembership attributes;
    // Explicit authored Value / Value Times / Effect bits. Native unknown
    // layer fields stay unverified rather than silently permitting Store.
    std::optional<unsigned> layers;
    bool operator==(const FilterDefinition&)const=default;
    [[nodiscard]] bool valid()const;
};
struct FilterPoolObject {
    PoolOrigin origin;
    std::string label;
    bool locked=false;
    std::optional<FilterDefinition> definition;
    std::string diagnostic;
    std::uint32_t native_attribute_count=0;
    std::optional<std::uint32_t> native_layer_word;
};
struct WorldDefinition {
    bool all_fixtures=false;
    std::set<int> fixtures;
    AttributeMembership attributes;
    [[nodiscard]] bool valid()const;
};
struct WorldPoolObject {
    PoolOrigin origin;
    std::string label;
    bool locked=false;
    std::optional<WorldDefinition> definition;
    std::string diagnostic;
};

enum class MaskPredicate {
    None, Active, InProgrammer, Parked, UsedSelectedSequence, UsedShow,
    Selected, DmxTested, FadeDelay, Effect, Look, Live, SavedSelection,
    AtNonDefault, CurrentPresetType, CurrentFeatureType, SavedAttributes
};
enum class MaskRuleMode { Show, Hide };
struct MaskRule {
    MaskPredicate predicate=MaskPredicate::None;
    MaskRuleMode mode=MaskRuleMode::Show;
    bool invert=false;
    std::set<int> fixture_ids;               // SavedSelection only
    AttributeMembership attributes;          // SavedAttributes only
    bool operator==(const MaskRule&)const=default;
    [[nodiscard]] bool valid(bool fixture_side)const;
};
struct MaskDefinition {
    std::array<MaskRule,4> fixtures{},attributes{};
    bool operator==(const MaskDefinition&)const=default;
    [[nodiscard]] bool valid()const;
};
struct NativeMaskRule {
    std::uint8_t discriminator=0;
    std::uint32_t flags=0;
    // Extra bit table in the second (fixture-side) native record.
    // Its meaning is not assigned to a rule until independently verified.
    std::uint32_t auxiliary_bit_count=0;
    std::vector<std::uint32_t> auxiliary_words;
};
struct MaskPoolObject {
    PoolOrigin origin;
    std::string label;
    bool locked=false;
    std::optional<MaskDefinition> definition;
    // Only the exact validated simple rule framing is exposed. Variable
    // object/selection/reference tails retain slot identity but are not guessed.
    bool native_simple_rules=false;
    std::array<NativeMaskRule,4> raw_fixtures{},raw_attributes{};
    std::string diagnostic;
};
// Only simple interval settings whose semantics are known. A native custom
// object is resolved only on an exact independently controlled settings tuple.
struct MatricksDefinition {
    unsigned interleave=1; // 1 = Off
    [[nodiscard]] bool valid()const{return interleave>=1&&interleave<=1024;}
    bool operator==(const MatricksDefinition&)const=default;
};
struct MatricksPoolObject {
    PoolOrigin origin;
    std::string label;
    bool locked=false;
    bool reset=false;
    bool native_settings_present=false;
    // Class238's length-prefixed 48-byte settings block, not yet assigned
    // invented meanings. Nothing in this inventory activates a selection.
    std::array<std::uint32_t,12> raw_settings{};
    std::string diagnostic;
    std::optional<MatricksDefinition> definition;
};
struct ProfileSelectionPools {
    std::map<unsigned,MaskPoolObject> masks;
    std::map<unsigned,MatricksPoolObject> matricks;
    unsigned default_mask_slot=1;
};
struct SelectionPools {
    std::map<unsigned,FilterPoolObject> filters;
    std::map<unsigned,WorldPoolObject> worlds;
    std::map<unsigned,ProfileSelectionPools> profiles;
    [[nodiscard]] static SelectionPools factory(unsigned profile=1);
};
struct NativeSelectionPools {
    enum class State { Missing, Unsupported, Corrupt, Ok };
    State status=State::Missing;
    bool filters_present=false,worlds_present=false,profiles_present=false;
    SelectionPools pools;
    std::vector<std::string> diagnostics;
};
[[nodiscard]] NativeSelectionPools decode_native_selection_pools(const gma2::Container& data);

// A session/user selection refers to show-owned objects by ID, never by
// display label. A called Filter is one-use and must not be consumed on a
// failed/non-filtering command. Selecting a filter persists until changed.
struct SelectionPoolState {
    unsigned profile=1, selected_filter=1, selected_world=1, selected_mask=1, selected_matricks=1;
    std::optional<unsigned> called_filter;
    std::optional<FilterDefinition> temporary_filter;
    bool keep_temporary_until_clear=false;
    MatricksDefinition matricks;
    std::uint64_t filter_revision=0;
};
struct SelectionPoolResult {
    bool ok=false;
    std::string diagnostic;
};

enum class SelectionObjectKind { Filter, Mask, World, Matricks };
struct SelectionPoolCard {
    unsigned slot=0;
    std::string label;
    bool locked=false,selected=false,called=false,available=false;
    std::string diagnostic;
};
// Cards retain actual sparse positions; callers render empty cells from the
// requested slot, not by indexing/compacting this inventory vector.
[[nodiscard]] std::vector<SelectionPoolCard> selection_pool_cards(
    const SelectionPools&,const SelectionPoolState&,SelectionObjectKind);
[[nodiscard]] SelectionPoolResult select_filter(const SelectionPools&,SelectionPoolState&,unsigned slot);
[[nodiscard]] SelectionPoolResult call_filter(const SelectionPools&,SelectionPoolState&,unsigned slot);
[[nodiscard]] std::optional<FilterDefinition> effective_command_filter(const SelectionPools&,const SelectionPoolState&);
[[nodiscard]] SelectionPoolResult set_temporary_filter(SelectionPoolState&,FilterDefinition,bool keep_until_clear=false);
void clear_temporary_filter(SelectionPoolState&);
[[nodiscard]] SelectionPoolResult store_temporary_filter_and_select(SelectionPools&,SelectionPoolState&,std::string label);
// A new/edited object must be explicit, valid, unlocked and occupied only
// when replacing. Never silently overwrite or modify a native read-only body.
[[nodiscard]] SelectionPoolResult put_filter(SelectionPools&,unsigned slot,std::string label,
                                              FilterDefinition,bool replace=false);
[[nodiscard]] SelectionPoolResult put_world(SelectionPools&,unsigned slot,std::string label,WorldDefinition,bool replace=false);
[[nodiscard]] SelectionPoolResult put_mask(SelectionPools&,unsigned profile,unsigned slot,
                                            std::string label,MaskDefinition,bool replace=false);
[[nodiscard]] SelectionPoolResult select_mask(const SelectionPools&,SelectionPoolState&,unsigned slot);
// Restricted worlds must not be selected until the caller can guarantee
// all programming paths and sheets enforce access. Playback is independent.
[[nodiscard]] SelectionPoolResult select_world(const SelectionPools&,SelectionPoolState&,unsigned slot,
                                               bool all_programming_routes_enforced);
[[nodiscard]] SelectionPoolResult select_matricks_reset(const SelectionPools&,SelectionPoolState&,unsigned slot);
[[nodiscard]] SelectionPoolResult put_matricks(SelectionPools&,unsigned profile,unsigned slot,
    std::string label,MatricksDefinition,bool replace=false);
[[nodiscard]] SelectionPoolResult select_matricks(const SelectionPools&,SelectionPoolState&,unsigned slot,bool selection_routes_enforced);
enum class MatricksMove { Next,Previous,NextRow,PreviousRow,All,AllRows,Toggle };
struct MatricksCursor {
    MatricksDefinition definition;
    std::vector<int> ordered_base;
    std::optional<std::size_t> column,row;
    bool temporarily_disabled=false;
};
[[nodiscard]] std::optional<MatricksCursor> begin_matricks_selection(MatricksDefinition,const std::vector<int>& ordered_selection);
[[nodiscard]] std::vector<int> matricks_selection(const MatricksCursor&);
[[nodiscard]] SelectionPoolResult move_matricks(MatricksCursor&,MatricksMove);
[[nodiscard]] SelectionPoolResult choose_matricks_column(MatricksCursor&,std::optional<std::size_t> column);
[[nodiscard]] SelectionPoolResult choose_matricks_row(MatricksCursor&,std::optional<std::size_t> row);
[[nodiscard]] SelectionPoolResult change_selection_profile(const SelectionPools&,SelectionPoolState&,unsigned profile);

// Draft helpers used by a real editor. Opening an occupied unknown native
// object refuses editing rather than replacing it with a fabricated dialog.
struct FilterEditDraft {
    unsigned slot=0;
    bool occupied=false;
    std::string label;
    FilterDefinition definition;
    std::string original_label;
    std::optional<FilterDefinition> original_definition;
};
[[nodiscard]] std::optional<FilterEditDraft> begin_filter_edit(const SelectionPools&,unsigned slot);
[[nodiscard]] SelectionPoolResult finish_filter_edit(SelectionPools&,FilterEditDraft);
struct MaskEditDraft {
    unsigned profile=0,slot=0;
    bool occupied=false;
    std::string label;
    MaskDefinition definition;
    std::string original_label;
    std::optional<MaskDefinition> original_definition;
};
[[nodiscard]] std::optional<MaskEditDraft> begin_mask_edit(const SelectionPools&,unsigned profile,unsigned slot);
[[nodiscard]] SelectionPoolResult finish_mask_edit(SelectionPools&,MaskEditDraft);

struct ParameterIdentity {
    int fixture=0; // 0 raw/unresolved
    std::optional<std::uint32_t> attribute;
    ParameterLayer layer=ParameterLayer::Value;
    std::string attribute_name;
    ParameterIdentity()=default;
    ParameterIdentity(int f,std::optional<std::uint32_t> a,ParameterLayer l,std::string name={})
      :fixture(f),attribute(a),layer(l),attribute_name(std::move(name)){}
};
enum class FilterUse { ProgrammerAction, PlaybackAttributesOnly };
struct FilterDecision {
    bool ok=false;
    unsigned effective_filter=0;
    std::uint64_t revision=0;
    bool one_use=false,temporary=false;
    std::vector<std::size_t> permitted;
    std::string diagnostic;
};
[[nodiscard]] FilterDecision prepare_filter_use(const SelectionPools&,const SelectionPoolState&,
                                                const std::vector<ParameterIdentity>&,FilterUse,
                                                unsigned assigned_playback_filter=0);
// Invoke only after the actual backend action finishes. Other actions and
// failures preserve the called filter. Stale tokens cannot consume a new call.
void finish_filter_use(SelectionPoolState&,const FilterDecision&,bool backend_succeeded);
[[nodiscard]] std::optional<bool> world_permits(const WorldDefinition&,const ParameterIdentity&);

// Value snapshot adapter for the actual active programmer. It keeps numeric
// values AND the precise preset links for retained parameters. Timing/effect
// records (if a caller supports those layers) use prepare_filter_use()
// with their own exact identities. Raw DMX is not guessed to be a fixture
// attribute; a restricted filter refuses an unresolved value.
struct FilteredProgrammerValues {
    FilterDecision decision;
    std::map<int,double> dimmers,channels;
    AttributeLevels attributes;
    PresetLinks links;
};
[[nodiscard]] FilteredProgrammerValues prepare_programmer_value_filter(
    const SelectionPools&,const SelectionPoolState&,const Programmer&,
    const std::vector<std::string>& attribute_names,const std::vector<std::uint32_t>& attribute_indices);
[[nodiscard]] std::optional<std::uint32_t> selection_attribute_index(
    const std::vector<std::string>& names,const std::vector<std::uint32_t>& indices,const std::string& name);
// Facts are supplied from actual programmer/cue/patch state. Missing facts
// are not false. Evaluation never changes selection or physical output.
struct MaskFacts {
    int fixture=0;
    std::optional<std::uint32_t> attribute;
    std::string attribute_name;
    std::optional<bool> active,in_programmer,parked,used_selected_sequence,used_show,
        selected,dmx_tested,fade_delay,effect,look,live,at_nondefault,current_preset,current_feature;
};
// Exact actual programmer data for simple masks, with other facts left
// unavailable for the caller to populate from selected sequence/patch/etc.
[[nodiscard]] MaskFacts fixture_programmer_mask_facts(const Programmer&,int fixture);
[[nodiscard]] MaskFacts attribute_programmer_mask_facts(const Programmer&,int fixture,
    std::string attribute,std::optional<std::uint32_t> native_attribute_index={});
struct MaskProjection {
    bool ok=false;
    std::vector<std::size_t> visible;
    std::string diagnostic;
};
[[nodiscard]] MaskProjection apply_mask_side(const MaskDefinition&,bool fixture_side,
                                             const std::vector<MaskFacts>&);
// Select/apply a pool mask only when its decoded/edited rule definition is
// available; follow-selected and local copies can call the same evaluator.
[[nodiscard]] MaskProjection apply_selected_mask(const SelectionPools&,const SelectionPoolState&,
                                                 bool fixture_side,const std::vector<MaskFacts>&);

} // namespace gma2port

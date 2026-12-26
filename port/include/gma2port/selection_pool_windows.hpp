#pragma once
#include "gma2port/selection_pools.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
namespace gma2port {
// Exact caller-provided fixture/show vocabulary, never synthetic labels
// or guessed native indices. An incomplete catalog prevents materializing All.
struct SelectionFilterAttribute {
    std::string preset_type,feature,name;
    std::optional<std::uint32_t> native_index;
};
struct SelectionPoolWindowContext {
    std::vector<SelectionFilterAttribute> attributes;
    bool complete_attribute_catalog=false;
    std::optional<std::vector<int>> selected_fixtures;
    std::optional<std::set<MaskPredicate>> mask_capabilities;
    bool world_routes_enforced=false,world_attribute_routes_enforced=false,matricks_routes_enforced=false;
};
enum class SelectionWindowKind { FilterPool, MaskPool, WorldPool, MatricksPool, CommandFilter };
enum class SelectionEditKey { Text, Backspace, Delete, Left, Right, Home, End, Accept, Escape };
enum class SelectionEditor { Closed, Filter, Mask, MaskAttributes };
enum class SelectionLabelEdit { None, Filter, Mask, StoreTemporary };
struct SelectionRuleTarget { bool fixture_side=false;unsigned row=0; };
struct SelectionPoolWindowState {
    unsigned first_slot=1,filter_scroll=0;
    int row_height=27;
    SelectionEditor editor=SelectionEditor::Closed;
    std::optional<FilterEditDraft> filter_draft;
    std::optional<MaskEditDraft> mask_draft;
    std::optional<SelectionRuleTarget> rule_chooser,mask_attribute_target;
    std::optional<AttributeMembership> mask_attribute_membership;
    SelectionLabelEdit label_edit=SelectionLabelEdit::None;
    std::string label_buffer,notice;
    std::size_t caret=0;
};
struct SelectionCell {Rect rect;unsigned slot=0;};
struct SelectionPoolLayout {Rect body,header;PoolGridLayout grid;std::vector<SelectionCell> cells;};
[[nodiscard]] SelectionPoolLayout selection_pool_layout(Rect body,PoolGridShape,const SelectionPoolWindowState&);
struct FilterAttributeButton {Rect rect;std::string label;std::vector<std::size_t> members;};
struct SelectionFilterLayout {
    Rect frame,title,zoom_out,zoom_in,all,none,close,notice,label,save,cancel,keep,store;
    std::array<Rect,3> layers{};
    std::vector<FilterAttributeButton> preset_buttons,feature_buttons,attribute_buttons;
    unsigned visible_rows=0;
};
enum class FilterPanelMode { Command,PoolEditor,MaskAttributes };
[[nodiscard]] SelectionFilterLayout selection_filter_layout(Rect,FilterPanelMode,const SelectionPoolWindowState&,const SelectionPoolWindowContext&);
struct SelectionMaskRowLayout {Rect mode,invert,predicate,auxiliary;};
struct SelectionMaskLayout {
    Rect frame,title,close,fixture_header,attribute_header,notice;
    std::array<SelectionMaskRowLayout,4> fixture{},attribute{};
    Rect clear_fixtures,clear_attributes,copy_to_attributes,copy_to_fixtures,label,save,cancel,chooser;
    std::vector<std::pair<MaskPredicate,Rect>> choices;
};
[[nodiscard]] SelectionMaskLayout selection_mask_layout(Rect,const SelectionPoolWindowState&);
[[nodiscard]] Rect selection_pool_editor_rect(Rect host);
// Ordinary grid content (body) and separately clipped modal editor (host).
void render_selection_pool_window(Surface&,const Theme&,Rect body,SelectionWindowKind,
    const SelectionPools&,const SelectionPoolState&,const SelectionPoolWindowState&,
    const SelectionPoolWindowContext&,PoolGridShape={});
void render_selection_pool_editor(Surface&,const Theme&,Rect host,const SelectionPools&,
    const SelectionPoolState&,const SelectionPoolWindowState&,const SelectionPoolWindowContext&);
struct SelectionWindowAction {
    bool consumed=false,ok=true,central_action=false;
    std::optional<SelectionObjectKind> kind;
    unsigned slot=0;PendingVerb pending=PendingVerb::None;
    std::string message;
};
// Hardware commands outside this module retain actual kind/slot for the
// central route. Mouse 3 Edit; 4/5 wheel. Modal body never click-through.
SelectionWindowAction selection_pool_window_click(SelectionPools&,SelectionPoolState&,
    SelectionPoolWindowState&,SelectionWindowKind,Rect body,Rect host,int x,int y,int button,
    PendingVerb,const SelectionPoolWindowContext&,PoolGridShape={});
SelectionWindowAction selection_pool_window_edit_key(SelectionPools&,SelectionPoolState&,
    SelectionPoolWindowState&,SelectionEditKey,std::string_view text={});
void selection_pool_cancel_transient(SelectionPoolWindowState&);
} // namespace gma2port

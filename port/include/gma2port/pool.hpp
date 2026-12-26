#pragma once
#include "gma2port/surface.hpp"
#include <algorithm>
#include <array>
// Pool semantics (§B4): a pool cell responds to the CURRENT HARDWARE COMMAND, not to a fixed action.
//
// The spec's example is the Group Pool, and the rule generalises to every pool:
//
//   plain click on an existing group -> select that group's fixtures
//   Store  + cell                   -> store into that cell
//   Delete + cell                   -> delete it
//   Copy   + source then target     -> copy
//   Move   + source then target     -> move
//   Edit   + cell                   -> edit
//
// "Не реализовывай все пулы как одинаковый набор кнопок Go." So the action is derived from the
// pending command AND the pool's object kind -- a preset cell and a group cell do different things
// even though both are cells in a pool.
#include <cstddef>
#include <string>

namespace gma2port {

// What kind of objects a pool holds. The kind changes what a plain click means.
enum class PoolKind { Group, Preset, Sequence, Macro, Effect, Fixture, Timer,
    GroupGrid, PresetDynamic, PresetAll, PresetDimmer, PresetPosition, PresetGobo, PresetColor,
    PresetBeam, PresetFocus, PresetControl, PresetShapers, PresetVideo };
inline bool is_grid_pool(PoolKind k){return k==PoolKind::Effect||(k>=PoolKind::GroupGrid&&k<=PoolKind::PresetVideo);}
inline PoolKind base_pool_kind(PoolKind k){
    if(k==PoolKind::GroupGrid)return PoolKind::Group;
    if(k>=PoolKind::PresetDynamic&&k<=PoolKind::PresetVideo)return PoolKind::Preset;
    return k;
}
inline int pool_preset_type(PoolKind k,int active_tab){
    if(k==PoolKind::PresetDynamic)return std::clamp(active_tab+1,1,8);
    if(k>=PoolKind::PresetAll&&k<=PoolKind::PresetVideo)return static_cast<int>(k)-static_cast<int>(PoolKind::PresetAll);
    return -1;
}


const char* pool_kind_name(PoolKind k);
// The command keyword for the kind, as the parser knows it ("group", "preset", ...).
const char* pool_kind_keyword(PoolKind k);
// Resolves a typed window/command word ("Group", "FixturePool", "macro", ...) to the pool kind
// it names. Shared by the live window and the offscreen replay: before this only main.cpp knew
// the spellings, so `Window 1 Group` and `Window 1 Macro` opened a Pool window whose kind was
// still the default and both frames were identical.
bool pool_kind_from_name(const std::string& word, PoolKind& out);

// The result of clicking a pool cell.
inline constexpr std::array<std::uint32_t,8> pool_frame_palette{
    0xb4b4b4,0xb64c38,0xd18c2d,0xcac443,0x4ea154,0x447ed2,0xa35ac4,0x48a8a8};
struct PoolOptionsLayout {Rect box,close;std::array<Rect,8> colors;};
inline PoolOptionsLayout pool_options_layout(Rect area){
    PoolOptionsLayout l;
    const int w=std::min(400,area.w-16),h=std::min(150,area.h-16);
    if(w<160||h<110)return l;
    l.box={area.x+(area.w-w)/2,area.y+(area.h-h)/2,w,h};
    l.close={l.box.x+w-26,l.box.y,26,24};
    for(int i=0;i<8;++i){
        const int pitch=(w-20)/4;
        l.colors[static_cast<std::size_t>(i)]={l.box.x+10+(i%4)*pitch,l.box.y+48+(i/4)*34,pitch-5,28};
    }
    return l;
}
struct PresetScopeLayout {Rect box,selective,global,close,notice;};
inline PresetScopeLayout preset_scope_layout(Rect area){
    PresetScopeLayout l;const int w=std::min(400,area.w-16),h=std::min(140,area.h-16);
    if(w<170||h<110)return l;
    l.box={area.x+(area.w-w)/2,area.y+(area.h-h)/2,w,h};
    l.close={l.box.x+w-26,l.box.y,26,24};
    l.selective={l.box.x+8,l.box.y+48,(w-24)/2,42};
    l.global={l.box.x+w/2+4,l.box.y+48,(w-24)/2,42};
    l.notice={l.box.x+8,l.box.y+102,w-16,24};
    return l;
}
// A measured original grid is preserved as a whole-cell layout, including
// the header tile. Zero shape means the existing pixel-sized independent grid.
struct PoolGridShape { int columns=0,rows=0; bool operator==(const PoolGridShape&) const=default;
    [[nodiscard]] bool valid()const{return (columns==0&&rows==0)||(columns>0&&rows>0&&columns<=128&&rows<=128&&columns*rows<=4096);}
};
struct PoolGridLayout { Rect body;int columns=0,rows=0;bool header_tile=false;
    [[nodiscard]] int slot_count()const{return std::max(0,columns*rows-(header_tile?1:0));}
};
inline PoolGridLayout pool_grid_layout(Rect body,PoolGridShape shape={}){
    if(body.w<20||body.h<34)return {};
    if(shape.valid()&&shape.columns>0)return {body,shape.columns,shape.rows,true};
    return {body,std::max(1,body.w/86),std::max(0,(body.h-15)/38),false};
}
inline Rect pool_grid_physical_rect(PoolGridLayout l,int physical){
    if(physical<0||physical>=l.columns*l.rows||l.columns<=0||l.rows<=0)return {};
    const int left=l.body.x+(physical%l.columns)*l.body.w/l.columns;
    const int right=l.body.x+(physical%l.columns+1)*l.body.w/l.columns;
    if(l.header_tile){const int top=l.body.y+(physical/l.columns)*l.body.h/l.rows;const int bottom=l.body.y+(physical/l.columns+1)*l.body.h/l.rows;return {left+1,top+1,std::max(0,right-left-3),std::max(0,bottom-top-3)};}
    return {left+1,l.body.y+14+(physical/l.columns)*38,std::max(0,right-left-3),35};
}
inline Rect pool_grid_rect(PoolGridLayout l,int index){
    if(index<0||index>=l.slot_count())return {};
    return pool_grid_physical_rect(l,index+(l.header_tile?1:0));
}
inline Rect pool_grid_header(PoolGridLayout l){return l.header_tile?pool_grid_physical_rect(l,0):Rect{l.body.x,l.body.y,l.body.w,14};}
inline int pool_grid_at(PoolGridLayout l,int x,int y){
    for(int i=0;i<l.slot_count();++i)if(pool_grid_rect(l,i).contains(x,y))return i;
    return -1;
}
enum class PoolAction {
    None,
    Select,  // make the cell's objects current (selection / recall)
    Store,   // write the programmer into the cell
    Delete,
    Copy,    // the click supplies one side of a copy
    Move,
    Edit,
    // The click cannot do anything honest in this state, and the reason must be reported rather
    // than a silent no-op or a guessed action.
    Refused,
};

const char* pool_action_name(PoolAction a);

// A pending command, as the command line holds it. Empty means no pending command.
//
// This is deliberately a small enum rather than the whole Command type: a pool cell only needs to
// know which hardware verb is waiting, and coupling it to the parser would make the pool untestable
// without a full parse.
enum class PendingVerb { None, Store, Delete, Copy, Move, Edit, Update, Off, Select };

PendingVerb pending_verb_from_word(const std::string& word);

// What a click on a cell does. `has_objects` is whether the cell currently holds anything: storing
// into an empty cell and selecting an empty cell are different, and deleting an empty cell is a
// refusal rather than a silent success.
struct PoolClick {
    PoolAction action = PoolAction::None;
    // Set when action == Refused: what the user needs to know.
    const char* reason = nullptr;
    // True when the click supplied the SOURCE of a copy/move; the next click supplies the target.
    bool expects_target = false;
};

PoolClick pool_click(PoolKind kind, PendingVerb verb, bool has_objects);

// Whether the pool kind offers a "Go" at all. A group or a preset has no playhead, so a pool full of
// Go buttons would be exactly the uniform fake the spec forbids.
bool pool_kind_has_go(PoolKind k);

// ---- pool cell geometry ---------------------------------------------------------------------
//
// A pool draws a 15px header and then one row per item at a fixed pitch. The click handler must use
// the SAME numbers, or a click selects the row above the one under the pointer -- on a pool that
// means recalling the wrong preset.
struct PoolLayout {
    int rows_top = 0; // first row's y
    int row_h = 15;
    int max_rows = 0;
};
PoolLayout pool_layout(int pool_y, int pool_h);

// Item index at `py`, or -1 in the header, above the first row, below the last drawn row, or
// outside the pool. `item_count` is how many items the pool actually holds.
int pool_item_at_point(const PoolLayout& layout, int pool_y, std::size_t item_count, int px,
                       int py);

} // namespace gma2port

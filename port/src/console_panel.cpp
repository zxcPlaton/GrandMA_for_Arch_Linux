// The physical console panel, laid out as functional blocks rather than one grid.
//
// The key table below is the desk, typed out. Its order IS the layout: block, then row, then
// column. Nothing is computed from an index modulo a column count, because that is what produced a
// uniform grid of tall keys with gaps -- the layout has to be able to say "this keypad is 4 wide"
// and "Please spans two" and "this column is a single vertical strip", and a modulo cannot.
#include "gma2port/console_panel.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

namespace gma2port {
namespace {

using B = ConsolePanel::Block;
using K = ConsolePanel::KeyKind;

// The desk. Read it as a drawing.
constexpr ConsolePanel::Key kKeys[] = {
    // ---- command block: the 3-wide column immediately right of the workspace --------------
    {"Blind", "", K::Toggle, B::Command, 0, 0, 1},
    {"Freeze", "", K::Toggle, B::Command, 0, 1, 1},
    {"Prvw", "", K::Toggle, B::Command, 0, 2, 1},
    {"Fix", "Fix ", K::Text, B::Command, 1, 0, 1},
    {"Select", "Select ", K::Text, B::Command, 1, 1, 1},
    {"Off", "Off ", K::Text, B::Command, 1, 2, 1},
    {"Temp", "Temp ", K::Text, B::Command, 2, 0, 1},
    {"Top", "Top ", K::Text, B::Command, 2, 1, 1},
    {"On", "On ", K::Text, B::Command, 2, 2, 1},
    {"<<<", "<<< ", K::Text, B::Command, 3, 0, 1},
    {"Learn", "Learn ", K::Text, B::Command, 3, 1, 1},
    {">>>", ">>> ", K::Text, B::Command, 3, 2, 1},
    {"Go -", "Go- ", K::Text, B::Command, 4, 0, 1},
    {"Pause", "Pause ", K::Text, B::Command, 4, 1, 1},
    {"Go +", "Go ", K::Text, B::Command, 4, 2, 1},
    {"Time", "Time ", K::Text, B::Command, 5, 0, 1},
    {"Esc", "Esc ", K::Text, B::Command, 5, 1, 1},
    {"Edit", "Edit ", K::Text, B::Command, 6, 0, 1},
    {"Oops", "Oops ", K::Text, B::Command, 6, 1, 1},
    {"Update", "Update ", K::Text, B::Command, 7, 0, 1},
    {"Clear", "Clear", K::Execute, B::Command, 7, 1, 1},
    {"Store", "Store ", K::Text, B::Command, 8, 0, 1},
    {"Backg", "Backg ", K::Text, B::Command, 9, 0, 1},
    {"User 1", "User 1 ", K::Text, B::Command, 10, 0, 1},
    {"User 2", "User 2 ", K::Text, B::Command, 11, 0, 1},
    {"List", "List ", K::Text, B::Command, 12, 0, 1},

    // ---- programming block: right of the command block, above the keypad -------------------
    {"Tools", "Tools ", K::Text, B::Program, 0, 0, 1},
    {"Setup", "Setup ", K::Execute, B::Program, 0, 1, 1},
    {"Backup", "", K::Screen, B::Program, 0, 2, 1},
    {"Assign", "Assign ", K::Text, B::Program, 1, 0, 1},
    {"Align", "Align ", K::Text, B::Program, 1, 1, 1},
    {"Help", "Help ", K::Text, B::Program, 1, 2, 1},
    {"View", "View ", K::Text, B::Program, 2, 0, 1},
    {"Effect", "Effect ", K::Text, B::Program, 2, 1, 1},
    {"Goto", "Goto ", K::Text, B::Program, 2, 2, 1},
    {"Page", "Page ", K::Text, B::Program, 3, 0, 1},
    {"Macro", "Macro ", K::Text, B::Program, 3, 1, 1},
    {"Preset", "Preset ", K::Text, B::Program, 3, 2, 1},
    {"Sequ", "Sequence ", K::Text, B::Program, 4, 0, 1},
    {"Cue", "Cue ", K::Text, B::Program, 4, 1, 1},
    {"Exec", "Executor ", K::Text, B::Program, 4, 2, 1},
    {"Channel", "Channel ", K::Text, B::Program, 5, 0, 1},
    {"Fixture", "Fixture ", K::Text, B::Program, 5, 1, 1},
    {"Group", "Group ", K::Text, B::Program, 5, 2, 1},

    // ---- numeric keypad -------------------------------------------------------------------
    {"7", "7", K::Text, B::Numpad, 0, 0, 1},
    {"8", "8", K::Text, B::Numpad, 0, 1, 1},
    {"9", "9", K::Text, B::Numpad, 0, 2, 1},
    {"+", "+", K::Text, B::Numpad, 0, 3, 1},
    {"4", "4", K::Text, B::Numpad, 1, 0, 1},
    {"5", "5", K::Text, B::Numpad, 1, 1, 1},
    {"6", "6", K::Text, B::Numpad, 1, 2, 1},
    {"Thru", "Thru ", K::Text, B::Numpad, 1, 3, 1},
    {"1", "1", K::Text, B::Numpad, 2, 0, 1},
    {"2", "2", K::Text, B::Numpad, 2, 1, 1},
    {"3", "3", K::Text, B::Numpad, 2, 2, 1},
    {"-", "-", K::Text, B::Numpad, 2, 3, 1},
    {"0", "0", K::Text, B::Numpad, 3, 0, 1},
    {".", ".", K::Text, B::Numpad, 3, 1, 1},
    {"If", "If ", K::Text, B::Numpad, 3, 2, 1},
    {"At", "At ", K::Text, B::Numpad, 3, 3, 1},
    {"MA", "MA ", K::Text, B::Numpad, 4, 0, 1},
    // Please is the desk's ENTER: it submits whatever is already in the command buffer. It is NOT
    // the word "Please", and sending that word made the key answer "unknown command: Please" --
    // a hard key whose only effect was an error message. Empty text marks it as "submit the
    // buffer", which is also what makes it safe to press with nothing typed.
    // FIX-20: the reference right-aligns Please. It occupied columns 1-2 (i.e. its right
    // edge stopped short of the keypad edge); columns 2-3 make its right edge agree with
    // the keys above it, which is what the audit asked for.
    {"Please", "", K::Execute, B::Numpad, 4, 2, 2},

    // ---- navigation cluster, under the keypad ---------------------------------------------
    {"Full", "Full ", K::Text, B::Nav, 0, 0, 1},
    {"Highlt", "Highlight ", K::Toggle, B::Nav, 0, 1, 1},
    {"Solo", "Solo ", K::Toggle, B::Nav, 0, 2, 1},
    {"Up", "Up ", K::Text, B::Nav, 1, 1, 1},
    {"Prev", "Prev ", K::Text, B::Nav, 2, 0, 1},
    {"Set", "Set ", K::Text, B::Nav, 2, 1, 1},
    {"Next", "Next ", K::Text, B::Nav, 2, 2, 1},
    {"Down", "Down ", K::Text, B::Nav, 3, 1, 1},

    // ---- right-hand service column ---------------------------------------------------------
    // FIX-21: the reference captions name BOTH the key and the keyboard shortcut it maps to, on two
    // lines ("CMD" over "Scr", "Shortcut" over "Ins"). The command text is unchanged -- only the
    // printed label carries the hint, so the key still types exactly what it typed before.
    {"CMD\nScr", "", K::Screen, B::Right, 0, 0, 1},
    {"Shortcut\nIns", "Shortcut ", K::Text, B::Right, 1, 0, 1},
    {"Delete", "Delete ", K::Text, B::Right, 2, 0, 1},
    {"Copy", "Copy ", K::Text, B::Right, 3, 0, 1},
    {"Move", "Move ", K::Text, B::Right, 4, 0, 1},
    {"B.O.", "Black ", K::Execute, B::Right, 5, 0, 1},
    // §E: the four page keys. A page move is not a typed word -- the desk has these as HARD keys, so
    // they are Screen-kind (no text) and the handler changes the session's page directly. Typing
    // "Fd Pg+" would be a different thing, and the parser rightly rejects it.
    {"Fd Pg+", "", K::Screen, B::Right, 6, 0, 1},
    {"Fd Pg-", "", K::Screen, B::Right, 7, 0, 1},
    {"Bt Pg+", "", K::Screen, B::Right, 8, 0, 1},
    {"Bt Pg-", "", K::Screen, B::Right, 9, 0, 1},
    {"Grand Master", "", K::Fader, B::Right, 10, 0, 1},

    // ---- far column: screens and views ---------------------------------------------------
    //
    // These are VIEW SWITCHES, not device commands, so they must never reach the command parser.
    // The `text` field stays empty for them: a button that only types "Masters " is not a Masters
    // screen, and the parser answered "unknown command: Masters". The handler switches the active
    // view instead.
    //
    // `Executor 1-15/16-30` switch the executor BANK (which 15 executors are shown), which is NOT
    // the executor PAGE. The spec is explicit that these are different concepts.
    {"Masters", "", K::Screen, B::Far, 0, 0, 1},
    {"Extern 1", "", K::Screen, B::Far, 1, 0, 1},
    {"Extern 2", "", K::Screen, B::Far, 2, 0, 1},
    // FIX-21: the reference captions show BOTH numbering ranges, because the desk's executor banks
    // are 1..15 while the numbered keys are 101..115. Leaving one out made the key name a range the
    // operator never sees on the grid.
    {"Executor 1-15\n101-115", "", K::Screen, B::Far, 3, 0, 1},
    {"Executor 16-30\n116-130", "", K::Screen, B::Far, 4, 0, 1},
    {"Screen 2", "", K::Screen, B::Far, 5, 0, 1},
    {"Screen 3", "", K::Screen, B::Far, 6, 0, 1},
    {"Screen 4", "", K::Screen, B::Far, 7, 0, 1},
    {"Command Overlay", "", K::Screen, B::Far, 8, 0, 1},
};

constexpr std::size_t kKeyCount = sizeof(kKeys) / sizeof(kKeys[0]);

// Logical measured client-relative Command Overlay on grandMA2 3.9.63.11:
// 616x649 in a 789-high host. Positions are top-left of each actual key,
// independent of the right-hand physical console's geometry. This is a
// subset of the SAME hardware dispatcher, not a second command language.
struct OverlayKey { const char* label; int x,y,w=51,h=51; };
constexpr OverlayKey kOverlayKeys[] = {
    {"Blind",91,91},{"Freeze",145,91},{"Prvw",199,91},
    {"Assign",269,91},{"Align",322,91},{"Help",376,91},
    {"Tools",447,91},{"Setup",500,91},{"Backup",553,91},
    {"Fix",91,152},{"Select",145,152},{"Off",199,152},
    {"View",269,152},{"Effect",322,152},{"Goto",376,152},{"Delete",447,152},
    {"Temp",91,206},{"Top",145,206},{"On",199,206},
    {"Page",269,206},{"Macro",322,206},{"Preset",376,206},{"Copy",447,231},
    {"<<<",91,260},{"Learn",145,260},{">>>",199,260},
    {"Sequ",269,260},{"Cue",322,260},{"Exec",376,260},
    {"Go -",91,313},{"Pause",145,313},{"Go +",199,313},
    {"Channel",269,313},{"Fixture",322,313},{"Group",376,313},{"Move",447,313},
    {"Backg",11,378},{"Time",91,378},{"Esc",145,378},
    {"7",216,378},{"8",269,378},{"9",322,378},{"+",376,378},
    {"Full",447,378},{"Highlt",500,378},{"Solo",553,378},
    {"4",216,431},{"5",269,431},{"6",322,431},{"Thru",376,431},
    {"User 1",11,452},{"Edit",91,444},{"Oops",145,444},
    {"1",216,485},{"2",269,485},{"3",322,485},{"-",376,485},{"Up",500,485},
    {"User 2",11,506},{"Update",91,507},{"Clear",145,507},
    {"0",216,538},{".",269,538},{"If",322,538},{"At",376,538},
    {"Prev",447,538},{"Set",500,538},{"Next",553,538},
    {"List",11,591},{"Store",91,591},{"MA",216,591},
    {"Please",322,591,105,51},{"Down",500,591},
};
constexpr OverlayKey kOverlayUserKeys[] = {
    {"U1",11,152},{"U2",11,206},{"U3",11,260},{"U4",11,313},
};

struct OverlayTravel { int left,default_right,full_right,top,bottom,w,h; };
OverlayTravel overlay_travel(int width,int height,const Theme& t) {
    const int top=t.title_bar,bottom=height-t.status_bar;
    const int left=width>2?1:0,full_right=std::max(left,width-(width>2?1:0));
    const int right=std::min(full_right,t.view_rail_right(t.active_width(width,height)));
    const int available=std::max(0,bottom-top);
    if(right<=left||available<=0)return {0,0,0,0,0,0,0};
    // Actual size follows height across measured hosts, constrained only to
    // keep the entire floating panel in a genuinely smaller client.
    const double scale=std::min(available/789.0,(right-left)/616.0);
    return {left,right,full_right,top,bottom,std::clamp(int(std::lround(616*scale)),1,right-left),
                                            std::clamp(int(std::lround(649*scale)),1,available)};
}
double clamped_fraction(double x) {return std::isfinite(x)?std::clamp(x,0.,1.):1.;}
Rect overlay_relative(Rect panel,int x,int y,int w,int h) {
    if(panel.empty())return {};
    const auto at=[](int v,int base,int ref){return int((static_cast<long long>(v)*base+ref/2)/ref);};
    return {panel.x+at(x,panel.w,616),panel.y+at(y,panel.h,649),
            at(x+w,panel.w,616)-at(x,panel.w,616),at(y+h,panel.h,649)-at(y,panel.h,649)};
}


// Block placement, as fractions of the console content rectangle. Taken from the operator's
// coordinates at 1600x950, normalised so the structure survives any window size.
struct BlockBox {
    B block;
    double x, y, w, h; // fractions of the console content rect
    int rows, cols;
};

//   command   x 938..1125  -> 0.013..0.291 of 662 wide console
//   program   x 1185..1375 -> 0.371..0.660
//   keypad    x 1125..1375, y 405..715
//   nav       x 1185..1375, y 725..950
//   trackball x 1030..1150, y 810..930
//   right     x 1410..1570
// FIX-20: the middle column is anchored to the reference's OWN bounds, not to a share of the
// console that happened to look close.
//
// The audit states two explicit anchors: the keypad's left edge is 978/1368 of the client width, and
// its top is 359-31 over 808 of the client height. I had called that normalisation "incompatible
// units" and left the item open; both are simple fractions and both are computable, so they were
// measured instead. At the reference client of 1368x808 the console content rect is x798 w565,
// y31 h750, which makes the required content-relative values:
//     keypad left  (978 - 798) / 565 = 0.3188   (was 0.372, i.e. 30px too far right)
//     keypad top   (328 -  31) / 750 = 0.3961   (was 0.345, i.e. 38px too high)
// The whole middle column moves with the keypad so the blocks stay one column, and the right/far
// columns keep clear of it.
constexpr BlockBox kBoxes[] = {
    {B::Command, 0.012, 0.030, 0.290, 0.700, 13, 3},
    {B::Program, 0.3188, 0.010, 0.300, 0.330, 6, 3},
    {B::Numpad, 0.3188, 0.3961, 0.300, 0.360, 5, 4},
    {B::Nav, 0.3188, 0.7661, 0.300, 0.230, 4, 3},
    {B::Trackball, 0.105, 0.760, 0.240, 0.220, 1, 1},
    {B::Right, 0.688, 0.010, 0.148, 0.640, 11, 1},
    {B::Far, 0.842, 0.010, 0.148, 0.960, 9, 1},
};

const BlockBox* box_for(B b) {
    for (const auto& box : kBoxes)
        if (box.block == b)
            return &box;
    return nullptr;
}

} // namespace

const ConsolePanel::Key* ConsolePanel::keys() { return kKeys; }
std::size_t ConsolePanel::key_count() { return kKeyCount; }

int ConsolePanel::block_rows(Block b) {
    const auto* box = box_for(b);
    return box != nullptr ? box->rows : 0;
}
int ConsolePanel::block_cols(Block b) {
    const auto* box = box_for(b);
    return box != nullptr ? box->cols : 0;
}

Rect ConsolePanel::workspace_rect(int width, int height, const Theme& t) {
    const int active=t.active_width(width,height);
    const int w=t.reference_chrome ? (t.expanded_workspace?t.view_rail_right(active):active*1114/1877) :
        (t.expanded_workspace ? active-std::min(active/3,std::max(64,active*3/40)) : static_cast<int>(active*Theme::kWorkspaceFraction));
    return {0,t.title_bar,w,std::max(0,height-t.title_bar-t.status_bar)};
}

Rect ConsolePanel::console_rect(int width, int height, const Theme& t) {
    const int active=t.active_width(width,height);
    const int x=workspace_rect(width,height,t).w;
    return {x,t.title_bar,std::max(0,active-x),std::max(0,height-t.title_bar-t.status_bar)};
}

Rect ConsolePanel::console_content_rect(int width, int height, const Theme& t) {
    const Rect c = console_rect(width, height, t);
    // A small inset so no key touches the frame; the gap is what makes the blocks read as islands.
    const int pad = std::max(2, c.w / 100);
    return Rect{c.x + pad, c.y + pad, c.w - 2 * pad, c.h - 2 * pad};
}

Rect ConsolePanel::block_rect(int width, int height, const Theme& t, Block b) {
    const auto* box = box_for(b);
    if (box == nullptr)
        return Rect{};
    if(t.expanded_workspace){
        if(b!=B::Far)return {};
        // Preserve the familiar vertical order/centres of every screen key,
        // while giving the compact strip its own full horizontal width.
        Theme legacy=t;legacy.expanded_workspace=false;
        const auto old=block_rect(width,height,legacy,b),compact=console_content_rect(width,height,t);
        return {compact.x,old.y,compact.w,old.h};
    }
    const Rect c = console_content_rect(width, height, t);
    return Rect{c.x + static_cast<int>(std::lround(c.w * box->x)),
                c.y + static_cast<int>(std::lround(c.h * box->y)),
                static_cast<int>(std::lround(c.w * box->w)),
                static_cast<int>(std::lround(c.h * box->h))};
}

Rect ConsolePanel::overlay_rect(int width,int height,const Theme& t) {
    const auto b=overlay_travel(width,height,t);
    if(b.w<=0||b.h<=0)return {};
    // Open/reopen defaults just left of navigation. A deliberate drag can
    // cover the navigation strip, bounded by the entire physical client.
    if(!t.command_overlay_placement.moved)return {b.default_right-b.w,b.bottom-b.h,b.w,b.h};
    const int dx=std::max(0,b.full_right-b.left-b.w),dy=std::max(0,b.bottom-b.top-b.h);
    return {b.left+int(std::lround(dx*clamped_fraction(t.command_overlay_placement.x))),
            b.top+int(std::lround(dy*clamped_fraction(t.command_overlay_placement.y))),b.w,b.h};
}
CommandOverlayPlacement ConsolePanel::overlay_placement_at(int width,int height,const Theme& t,int desired_x,int desired_y) {
    const auto b=overlay_travel(width,height,t);
    const int dx=b.full_right-b.left-b.w,dy=b.bottom-b.top-b.h;
    return {true,dx>0?clamped_fraction(double(desired_x-b.left)/dx):0.,
                 dy>0?clamped_fraction(double(desired_y-b.top)/dy):0.};
}
Rect ConsolePanel::overlay_title_rect(int w,int h,const Theme& t) {
    return overlay_relative(overlay_rect(w,h,t),0,0,546,35);
}
Rect ConsolePanel::overlay_close_rect(int w,int h,const Theme& t) {
    return overlay_relative(overlay_rect(w,h,t),548,0,68,35);
}
Rect ConsolePanel::overlay_command_rect(int w,int h,const Theme& t) {
    return overlay_relative(overlay_rect(w,h,t),92,52,510,31);
}
Rect ConsolePanel::overlay_plus_rect(int w,int h,const Theme& t) {
    return overlay_relative(overlay_rect(w,h,t),550,53,51,29);
}
Rect ConsolePanel::overlay_key_rect(int w,int h,const Theme& t,std::size_t index) {
    if(index>=kKeyCount)return {};
    const auto panel=overlay_rect(w,h,t);
    for(const auto& key:kOverlayKeys)if(std::string_view(key.label)==kKeys[index].label)
        return overlay_relative(panel,key.x,key.y,key.w,key.h);
    return {};
}
std::size_t ConsolePanel::overlay_key_at(int w,int h,const Theme& t,int px,int py) {
    const auto panel=overlay_rect(w,h,t);
    if(panel.empty()||!panel.contains(px,py))return kNoKey;
    for(const auto& key:kOverlayKeys)
        if(overlay_relative(panel,key.x,key.y,key.w,key.h).contains(px,py))return find(key.label);
    return kNoKey;
}
int ConsolePanel::overlay_user_key_at(int w,int h,const Theme& t,int px,int py) {
    const auto panel=overlay_rect(w,h,t);
    if(panel.empty()||!panel.contains(px,py))return 0;
    for(std::size_t i=0;i<sizeof(kOverlayUserKeys)/sizeof(kOverlayUserKeys[0]);++i){
        const auto& key=kOverlayUserKeys[i];
        if(overlay_relative(panel,key.x,key.y,key.w,key.h).contains(px,py))return int(i+1);
    }
    return 0;
}

Rect ConsolePanel::window_move_rect(int width,int height,const Theme& t) {
    if(!t.reference_chrome)return {};
    const int aw=t.active_width(width,height),left=t.view_rail_right(aw);
    const int total=height-t.title_bar-t.status_bar;
    if(total<=0||aw<=left)return {};
    const int size=std::max(3,std::min((aw-left)*63/100,total/11*69/100));
    const int cy=t.title_bar+total*21/22;
    return {left+(aw-left-size)/2,cy-size/2,size,size};
}

Rect ConsolePanel::key_rect(int width, int height, const Theme& t, std::size_t index) {
    if (index >= kKeyCount)
        return Rect{};
    const auto& k = kKeys[index];
    if((t.external_screen()||t.command_hosted_bank())&&(index==find("CMD")||index==find("Shortcut")))return {};
    if(t.reference_chrome && t.expanded_workspace &&
       (index==find("CMD") || index==find("Shortcut"))){
        // Below the ten View slots, on their rail (not over the Command
        // Overlay key on the neighbouring navigation strip).
        const auto host=workspace_rect(width,height,t);
        const int active=t.active_width(width,height), x=t.user_grid_width(active);
        const int y=host.y+host.h*(index==find("CMD")?90:95)/100;
        return {x+2,y+2,std::max(0,host.w-x-4),std::max(0,host.h/20-4)};
    }
    if(t.expanded_workspace&&index==find("CMD")){
        const Rect strip=console_content_rect(width,height,t),far=block_rect(width,height,t,B::Far);
        const int y=far.y+far.h+1;
        return {strip.x+1,y,strip.w-2,std::max(0,strip.y+strip.h-y)};
    }
    if(t.reference_chrome && k.block==B::Far){
        // The original has a blank ninth tenth before Command Overlay,
        // followed by a move icon which is not an implemented action.
        const int aw=t.active_width(width,height),x=t.view_rail_right(aw);
        const int top=t.title_bar,total=height-top-t.status_bar;
        const int row=k.row==8?9:k.row;
        const int y=top+total*row/11,y2=top+total*(row+1)/11;
        return {x+2,y+2,std::max(0,aw-x-4),std::max(0,y2-y-4)};
    }
    const Rect area = block_rect(width, height, t, k.block);
    if (area.empty())
        return Rect{};
    const int rows = block_rows(k.block);
    const int cols = block_cols(k.block);
    if (rows <= 0 || cols <= 0)
        return Rect{};

    // The gap between keys is a fraction of the cell, clamped so a 1-pixel cell cannot produce a
    // key of negative size -- which is how a layout "succeeds" at small resolutions while drawing
    // nothing.
    const int cell_w = area.w / cols;
    const int cell_h = area.h / rows;
    const int gap_x = std::max(1, std::min(5, cell_w / 12));
    const int gap_y = std::max(1, std::min(5, cell_h / 12));

    const int span = std::max(1, k.span);
    const int x = area.x + k.col * cell_w + gap_x / 2;
    const int y = area.y + k.row * cell_h + gap_y / 2;
    const int w = span * cell_w - gap_x;
    int h = cell_h - gap_y;
    // The Master on the captured onPC has its own vertical fader travel, not the height
    // of an ordinary hardware key. Extend into the unused lower service-column area;
    // this same rectangle is returned for hit-testing (and never crosses another column).
    if (key_is_grand_master(index)) {
        const Rect content = console_content_rect(width, height, t);
        const int room = std::max(0, content.y + content.h - y - gap_y);
        h = std::min(room, std::max(h, static_cast<int>(std::lround(content.h * 0.19))));
    }
    return Rect{x, y, w > 0 ? w : 0, h > 0 ? h : 0};
}

std::size_t ConsolePanel::key_at(int width, int height, const Theme& t, int px, int py) {
    // Reverse order: the trackball is drawn last and therefore owns its area even if a block's
    // rectangle happens to reach under it.
    for (std::size_t i = kKeyCount; i-- > 0;) {
        const Rect r = key_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return i;
    }
    return kNoKey;
}

bool ConsolePanel::key_is_trackball(std::size_t index) {
    return index < kKeyCount && kKeys[index].block == B::Trackball;
}
bool ConsolePanel::key_is_grand_master(std::size_t index) {
    return index < kKeyCount && std::string_view(kKeys[index].label) == "Grand Master";
}

int ConsolePanel::grand_master_text_height(const Rect& face) {
    // Two short caption rows and one readout; don't scale up captions to fill a tall fader.
    return std::max(5, std::min({Theme::kKeyTextH, face.w / 5, (face.h - 6) / 5}));
}

Rect ConsolePanel::grand_master_track_rect(const Rect& face) {
    if (face.empty()) return {};
    const int th = grand_master_text_height(face);
    const int top = face.y + 2 * th + 5;
    const int bottom = face.y + face.h - th - 4;
    const int width = std::max(3, face.w * 2 / 5);
    if (bottom <= top || face.w < width + 2) return {};
    return {face.x + (face.w - width) / 2, top, width, bottom - top};
}

int ConsolePanel::grand_master_level_at(const Rect& face, int py) {
    const Rect track = grand_master_track_rect(face);
    if (track.h < 2) return 50;
    return std::clamp((track.y + track.h - 1 - py) * 100 / (track.h - 1), 0, 100);
}

std::size_t ConsolePanel::find(const char* label) {
    if (label == nullptr)
        return kNoKey;
    const std::string_view want(label);
    for (std::size_t i = 0; i < kKeyCount; ++i) {
        const std::string_view have(kKeys[i].label);
        if (have == want)
            return i;
        // A key may carry an AUTHORED two-line caption ("CMD\nScr", "Executor\n1-15/101-115").
        // The key is identified by its FIRST line -- that is its name; the second line is the hint
        // printed under it. Without this, adding a hint breaks every caller that addresses the key
        // by name, which is exactly what happened to screen-switch-tests.
        const std::size_t nl = have.find('\n');
        if (nl != std::string_view::npos && have.substr(0, nl) == want)
            return i;
    }
    return kNoKey;
}

// One fitting rule, used by both the renderer and the geometry audit.
//
// A caption that does not fit on one line is WRAPPED at its last space, not shrunk to illegibility
// and not truncated: the operator asked for every caption in full, and "Command Overlay" in a
// narrow column is the case that proves the rule. Only a single word too wide for the face falls in
// height, and it is never allowed below 8 pixels.
ConsolePanel::LabelLayout ConsolePanel::fit_label(const std::string& text, int face_w,
                                                  int face_h) {
    LabelLayout out;
    if (face_w <= 4 || face_h <= 4)
        return out;
    const int max_w = face_w - 6;
    // Reference service-key labels are closer to a quarter of the key width in cap height;
    // they are not fixed 15px on every sized window. Keypad numerals are deliberately larger
    // (visible in host-onpc-reference-load.png). Wide two-cell Please reaches the same cap.
    const bool numeral = text.size() == 1 && text[0] >= '0' && text[0] <= '9';
    const int nominal = std::max(8, std::min(Theme::kKeyTextH,
                                             (face_w + 2) / (numeral ? 3 : 4)));
    std::string line1 = text;
    std::string line2;

    // FIX-21: an explicit newline is an AUTHORED two-line caption, used where the desk prints the
    // key name over the shortcut it maps to ("CMD" over "Scr") or both executor ranges. That is a
    // different thing from wrapping, which happens when a single long word will not fit, so it is
    // honoured first and unconditionally (subject only to the face being tall enough).
    const std::size_t newline = text.find('\n');
    if (newline != std::string::npos) {
        line1 = text.substr(0, newline);
        line2 = text.substr(newline + 1);
        if (face_h < 18)
            return out; // no room for two lines: draw nothing rather than a half-legend
    } else {
        // Two lines only fit if the face is tall enough for both plus a pixel of leading.
        const bool can_wrap = face_h >= 24 && text.find(' ') != std::string::npos &&
                              stroke_text_width(text, nominal) > max_w;
        if (can_wrap) {
            const std::size_t split = text.rfind(' ');
            line1 = text.substr(0, split);
            line2 = text.substr(split + 1);
        }
    }

    // Include both lines and their leading in the vertical fit; otherwise a small key
    // containing two lines paints its legend in the adjacent key.
    int th = std::min(nominal, line2.empty() ? face_h - 4 : (face_h - 5) / 2);
    auto widest = [&](int h) {
        return std::max(stroke_text_width(line1, h), stroke_text_width(line2, h));
    };
    while (th > 6 && widest(th) > max_w)
        --th;

    if (th <= 0 || widest(th) > max_w)
        return out; // too small to hold the authored caption without overlap
    out.lines.push_back(line1);
    if (!line2.empty())
        out.lines.push_back(line2);
    out.height = th;
    return out;
}

namespace {

// One hardware key: a nearly black slab, a gold hairline, a 5-pixel round and centred text.
// Deliberately NOT a gradient per key -- the operator's note was exact about this, and a gradient
// on every key is what made the whole panel look like a web form.
void draw_key(Surface& s, const Rect& r, const Theme& t, const char* label, bool pressed,
              bool lit, bool special) {
    if (r.empty())
        return;
    const int radius = std::min(Theme::kKeyRadius, std::min(r.w, r.h) / 2);
    const std::uint32_t face = pressed ? t.accent_dim : (lit ? t.key_face_lit : t.key_face);
    s.rounded_rect(r.x, r.y, r.w, r.h, radius, face);
    if (special) {
        // A fader track or the grand master's column: a lit gold outline, because these are the
        // controls an operator touches without looking.
        s.rounded_frame(r.x, r.y, r.w, r.h, radius, t.accent_dark, 2);
    } else {
        // FIX-26 residual: bevelled rim, matching the reference's light sides / mid top /
        // dark bottom split.
        if(t.reference_chrome)s.bevel_frame(r.x,r.y,r.w,r.h,radius,0xA38831,0x5E4200,0x977927,1);
        else s.bevel_frame(r.x,r.y,r.w,r.h,radius,t.key_outline,Theme::kRefMetalDark,Theme::kRefMetalMid,1);
    }

    const std::string text = label != nullptr ? label : "";
    if (text.empty())
        return;

    const ConsolePanel::LabelLayout layout = ConsolePanel::fit_label(text, r.w, r.h);
    if (layout.lines.empty())
        return;
    const int th = layout.height;
    const std::uint32_t colour = (pressed || lit) ? t.key_text_lit : t.key_text;
    // The reference uses visibly heavier keypad numerals and Please than its service keys.
    const bool emphasis = text == "Please" || (text.size() == 1 && text[0] >= '0' && text[0] <= '9');
    const float weight = emphasis ? 0.18f : 0.11f;
    if (layout.lines.size() == 1) {
        const int tw = stroke_text_width(layout.lines[0], th);
        stroke_text(s, r.x + (r.w - tw) / 2, r.y + (r.h - th) / 2, layout.lines[0], colour, th, weight);
    } else {
        const int lh = th + 1;
        const int y0 = r.y + (r.h - 2 * lh) / 2;
        for (std::size_t i = 0; i < layout.lines.size(); ++i) {
            const int tw = stroke_text_width(layout.lines[i], th);
            stroke_text(s, r.x + (r.w - tw) / 2, y0 + static_cast<int>(i) * lh, layout.lines[i],
                        colour, th, weight);
        }
    }
}

// Reference navigation and compact rail captions are short, low-height
// labels; open-window yellow never recolours the black tile itself.
void draw_reference_nav(Surface& s,Rect r,const Theme& t,std::string label,bool lit) {
    if(r.empty())return;
    const int radius=std::min(5,std::min(r.w,r.h)/2);
    s.rounded_rect(r.x,r.y,r.w,r.h,radius,t.key_face);
    s.bevel_frame(r.x,r.y,r.w,r.h,radius,0xBB8905,0x684700,0x9E7410,1);
    std::vector<std::string> lines;
    if(label=="Executor 1-15\n101-115")lines={"Executor","1 - 15","101 - 115"};
    else if(label=="Executor 16-30\n116-130")lines={"Executor","16 - 30","116 - 130"};
    else if(label=="Command Overlay")lines={"Command","Overlay"};
    else if(label=="CMD")lines={"CMD","(Scr)"};
    else if(label=="Shortcut")lines={"Shortcut","(Ins)"};
    else lines={label};
    int fs=std::max(5,std::min({14,r.w/7,r.h/(int(lines.size())+1)}));
    for(auto& line:lines)while(fs>5&&stroke_text_width(line,fs)>r.w-4)--fs;
    int y=r.y+(r.h-int(lines.size())*fs)/2;
    for(std::size_t i=0;i<lines.size();++i){
        const auto color=(i&& (label=="CMD"||label=="Shortcut"))?0x8270BFu:(lit?0xEEEE00u:0x999999u);
        stroke_text_centered(s,r.x,y,r.w,lines[i],color,fs);y+=fs;
    }
}
void draw_window_move(Surface& s,Rect r){
    if(r.empty())return;
    const float cx=r.x+r.w*.5f,cy=r.y+r.h*.5f,d=r.w*.5f;
    s.disc(cx,cy,d,0xA88123);s.disc(cx,cy,d-2,0x4C411C);
    const float a=d*.48f,t=std::max(1.0f,d*.11f);
    const auto c=0xC19A30u;
    s.thick_line(cx-a,cy,cx+a,cy,t,c);
    s.thick_line(cx,cy-a,cx,cy+a,t,c);
    for(int sign:{-1,1}){
        s.thick_line(cx+sign*a,cy,cx+sign*a*.65f,cy-a*.34f,t,c);
        s.thick_line(cx+sign*a,cy,cx+sign*a*.65f,cy+a*.34f,t,c);
        s.thick_line(cx,cy+sign*a,cx-a*.34f,cy+sign*a*.65f,t,c);
        s.thick_line(cx,cy+sign*a,cx+a*.34f,cy+sign*a*.65f,t,c);
    }
}

// The trackball: a black housing with a gold rim, four triangular pointers, and a yellow ball with
// a radial gradient and an off-centre highlight. This is one of the two controls that most said
// "not grandMA2" before, because it used to be one flat yellow circle.
void draw_trackball(Surface& s, const Rect& r, const Theme& t) {
    if (r.empty())
        return;
    const int side = std::min(r.w, r.h);
    const float cx = static_cast<float>(r.x + r.w / 2);
    const float cy = static_cast<float>(r.y + r.h / 2);
    const float outer = static_cast<float>(side) * 0.46f;

    s.disc(cx, cy, outer, 0x0A0A0A);
    s.ring(cx, cy, outer, 2.0f, t.accent_dark);

    // Four triangular pointers at the cardinal points, pointing inwards at the ball.
    const float tip = outer * 0.80f;
    const float base = outer * 0.94f;
    const float half = outer * 0.16f;
    for (int i = 0; i < 4; ++i) {
        float dx = 0.0f, dy = 0.0f;
        switch (i) {
        case 0: dx = 0.0f; dy = -1.0f; break;
        case 1: dx = 1.0f; dy = 0.0f; break;
        case 2: dx = 0.0f; dy = 1.0f; break;
        default: dx = -1.0f; dy = 0.0f; break;
        }
        const float px = -dy, py = dx; // perpendicular
        s.thick_line(cx + dx * base, cy + dy * base, cx + px * half + dx * tip,
                     cy + py * half + dy * tip, 1.0f, t.accent);
        s.thick_line(cx + dx * base, cy + dy * base, cx - px * half + dx * tip,
                     cy - py * half + dy * tip, 1.0f, t.accent);
        s.thick_line(cx + px * half + dx * tip, cy + py * half + dy * tip,
                     cx - px * half + dx * tip, cy - py * half + dy * tip, 1.0f, t.accent);
    }

    // The ball, with a radial gradient so it reads as a sphere rather than a badge.
    const float ball = outer * 0.52f;
    const int steps = std::max(6, side / 8);
    for (int i = steps; i >= 1; --i) {
        const float f = static_cast<float>(i) / static_cast<float>(steps);
        const std::uint32_t c = blend(0x3A2C05, t.trackball, static_cast<int>(40.0f + 215.0f * (1.0f - f)));
        s.disc(cx, cy, ball * f, c);
    }
    s.ring(cx, cy, ball, 1.0f, 0x6A5208);
    // An off-centre specular highlight: light comes from above-left on a real desk.
    s.disc(cx - ball * 0.30f, cy - ball * 0.34f, ball * 0.20f, blend(t.trackball, 0xFFFFFF, 190));
    s.disc(cx - ball * 0.30f, cy - ball * 0.34f, ball * 0.10f, 0xFFFFF0);
}

// The grand master: a vertical track with a handle whose position is the level. The value is drawn
// because a fader position is not precise enough to read a percentage from.
void draw_grand_master(Surface& s, const Rect& r, const Theme& t, int percent) {
    if (r.empty())
        return;
    const int radius = std::min(Theme::kKeyRadius, r.w / 2);
    s.rounded_rect(r.x, r.y, r.w, r.h, radius, t.key_face);
    s.rounded_frame(r.x, r.y, r.w, r.h, radius, t.accent_dark, 2);

    const int th = ConsolePanel::grand_master_text_height(r);
    const Rect track = ConsolePanel::grand_master_track_rect(r);
    if (!track.empty()) {
        // The reference has a narrow gray vertical well and a gold horizontal position marker.
        for (int dy = 0; dy < track.h; ++dy) {
            const int half = std::max(1, track.h / 2);
            const int dist = std::min(dy, track.h - 1 - dy);
            const int gray = 16 + 76 * std::max(0, dist) / half;
            const auto v = static_cast<std::uint32_t>(gray);
            s.fill_rect(track.x, track.y + dy, track.w, 1, (v << 16) | (v << 8) | v);
        }
        s.frame_rect(track.x, track.y, track.w, track.h, t.frame);
        const int hy = track.y + (track.h - 1) * (100 - std::clamp(percent, 0, 100)) / 100;
        const int marker_h = std::min(5, track.h);
        const int marker_y = std::clamp(hy - marker_h / 2, track.y, track.y + track.h - marker_h);
        s.fill_rect(r.x + 3, marker_y, std::max(0, r.w - 6), marker_h, t.accent_dark);
        s.fill_rect(r.x + 3, marker_y, std::max(0, r.w - 6), 1, t.accent);
    }
    stroke_text_centered(s, r.x, r.y + 2, r.w, "Grand", t.text_dim, th);
    stroke_text_centered(s, r.x, r.y + th + 3, r.w, "Master", t.text_dim, th);
    stroke_text_centered(s, r.x, r.y + r.h - th - 2, r.w,
                         std::to_string(percent) + "%", t.accent, th);
}

} // namespace

void ConsolePanel::render(Surface& s, int width, int height, const Theme& t, std::size_t pressed,
                          bool shift_layer, bool blind, bool freeze, bool highlight,
                          int grand_master, bool preview, bool solo, bool fixture_keyword) {
    const Rect console = console_rect(width, height, t);
    s.fill_rect(console.x, console.y, console.w, console.h, t.background);
    // A frame line, so the desk reads as a separate surface from the screen.
    s.fill_rect(console.x, console.y, 2, console.h, t.frame);

    // The trackball and the grand master are painted in their own block rectangles.
    const Rect trackball = block_rect(width, height, t, B::Trackball);
    draw_trackball(s, trackball, t);

    const std::size_t gm = find("Grand Master");
    if (gm != kNoKey)
        draw_grand_master(s, key_rect(width, height, t, gm), t,
                          std::max(0, std::min(100, grand_master)));

    for (std::size_t i = 0; i < kKeyCount; ++i) {
        if (key_is_trackball(i) || key_is_grand_master(i))
            continue;
        const auto& k = kKeys[i];
        const Rect r = key_rect(width, height, t, i);
        bool lit = false;
        const std::string_view label = k.label;
        if (label == "Blind")
            lit = blind;
        else if (label == "Freeze")
            lit = freeze;
        else if (label == "Prvw")
            lit = preview;
        else if (label == "Highlt")
            lit = highlight;
        else if (label == "Solo")
            lit = solo;
        else if (label == "Command Overlay")
            lit = false; // original stays grey while its floating panel is open
        if(t.reference_chrome){
            if(label=="Channel")lit=!fixture_keyword;
            if(label=="Fixture")lit=fixture_keyword;
            const auto open=[&](unsigned n){return (t.open_numbered_mask&(1u<<n))!=0||
                                                    (!t.open_numbered_mask&&t.workspace_screen==int(n));};
            if(label=="Extern 1")lit=open(5);
            if(label=="Extern 2")lit=open(6);
            for(unsigned n=2;n<=4;++n)if(label==std::string("Screen ")+std::to_string(n))lit=open(n);
        }
        if(label=="Executor 1-15\n101-115")lit=t.external_playback()&&t.extern_playback_bank==1;
        if(label=="Executor 16-30\n116-130")lit=t.external_playback()&&t.extern_playback_bank==2;
        // A bank lamp represents the currently presented mode, not the last
        // physical press (pressed_console_key can outlive ButtonRelease).
        // Likewise the actual hosted Command Wing has independent state.
        const bool state_lamp=label=="Executor 1-15\n101-115"||label=="Executor 16-30\n116-130"||
            (label=="Command Overlay"&&t.workspace_screen>=1&&t.workspace_screen<=6);
        const bool is_pressed = (i == pressed) && !state_lamp;
        const char* caption=(t.expanded_workspace&&i==find("CMD"))?"CMD Scr":k.label;
        if(t.reference_chrome&&(k.block==B::Far||(t.expanded_workspace&&
             (i==find("CMD")||i==find("Shortcut")))))
            draw_reference_nav(s,r,t,i==find("CMD")?"CMD":k.label,lit||is_pressed);
        else draw_key(s,r,t,caption,is_pressed,lit,false);
    }
    if(t.reference_chrome)draw_window_move(s,window_move_rect(width,height,t));

    if(t.reference_chrome||(t.expanded_workspace))return;
    // A small ops strip at the bottom of the console: these are the states an operator glances at,
    // and drawing them here means the panel is not only decoration.
    const int sy = console.y + console.h - 16;
    s.fill_rect(console.x + 2, sy, console.w - 2, 16, t.panel_dark);
    std::string state = "SHIFT ";
    state += shift_layer ? "ON" : "OFF";
    state += "   BLIND ";
    state += blind ? "ON" : "OFF";
    state += "   HL ";
    state += highlight ? "ON" : "OFF";
    state += "   SOLO ";
    state += solo ? "ON" : "OFF";
    state += "   PRVW ";
    state += preview ? "ON" : "OFF";
    stroke_text(s, console.x + 8, sy + 3, state, t.text_dim, 10);
}

void ConsolePanel::render_overlay(Surface& s,int width,int height,const Theme& t,std::size_t pressed,
                                  bool blind,bool freeze,bool highlight,bool preview,bool solo,
                                  bool fixture_keyword,const std::string& command_text,std::size_t caret,
                                  const std::string& response,bool response_ok,bool offline_status) {
    const auto panel=overlay_rect(width,height,t);
    if(panel.empty())return;
    // Render a separate panel and composite every pixel over the existing
    // desk. Both the grey backdrop AND the black key faces/translucent blue
    // title preserve the actual underlying UI; neither changes its geometry.
    Surface over(panel.w,panel.h);over.clear(0x444444);
    const auto local=[&](Rect r){return Rect{r.x-panel.x,r.y-panel.y,r.w,r.h};};
    const auto rel=[&](int x,int y,int w,int h){return overlay_relative(Rect{0,0,panel.w,panel.h},x,y,w,h);};
    over.frame_rect(0,0,panel.w,panel.h,0xAE8000);
    const auto title=local(overlay_title_rect(width,height,t));
    const auto close=local(overlay_close_rect(width,height,t));
    const int radius=std::min(5,std::max(1,title.h/6));
    over.rounded_rect(title.x,title.y,title.w,title.h,radius,0x000080);
    over.rounded_frame(title.x,title.y,title.w,title.h,radius,0x3246D0,1);
    const int title_font=std::max(4,std::min(18,title.h*39/100));
    stroke_text_centered(over,title.x,title.y+(title.h-title_font)/2,title.w,"Command Overlay",0xFFFFFF,title_font);
    over.rounded_rect(close.x,close.y,close.w,close.h,radius,0x000000);
    over.rounded_frame(close.x,close.y,close.w,close.h,radius,0x3046F0,1);
    const float cx=close.x+close.w*.5f,cy=close.y+close.h*.5f;
    const float d=std::min(close.w,close.h)*.23f;
    if(d>1) {
        over.thick_line(cx-d,cy-d,cx+d,cy+d,std::max(1.f,d*.37f),0xE7AA00);
        over.thick_line(cx+d,cy-d,cx-d,cy+d,std::max(1.f,d*.37f),0xE7AA00);
    }

    Theme overlay_theme=t;overlay_theme.key_face_lit=overlay_theme.key_face;
    for(const auto& key:kOverlayKeys) {
        const auto i=find(key.label);
        if(i==kNoKey)continue; // a catalogue spelling is not an extra command
        const auto q=local(overlay_key_rect(width,height,t,i));
        const std::string_view label=key.label;
        const bool lit=(label=="Blind"&&blind)||(label=="Freeze"&&freeze)||
                       (label=="Prvw"&&preview)||(label=="Highlt"&&highlight)||
                       (label=="Solo"&&solo)||(label=="Channel"&&!fixture_keyword)||
                       (label=="Fixture"&&fixture_keyword);
        const char* caption=label=="Go -"?"Go-":label=="Go +"?"Go+":
                            label=="If"?"IF":label=="At"?"AT":key.label;
        draw_key(over,q,overlay_theme,caption,i==pressed,lit,false);
    }
    for(const auto& key:kOverlayUserKeys) {
        const auto q=rel(key.x,key.y,key.w,key.h);
        // These observed U keys retain their actual distinct captions.
        // Their unsupported action is refused by the application's hit path.
        draw_key(over,q,overlay_theme,key.label,false,false,false);
    }

    // One command buffer and cursor, shared with the underlying desk. Fit
    // text around the actual cursor rather than producing a second input.
    const Rect cmd=local(overlay_command_rect(width,height,t));
    const Rect plus=local(overlay_plus_rect(width,height,t));
    if(!cmd.empty()) {
        over.gradient_rect(cmd.x,cmd.y,cmd.w,cmd.h,0x015049,0x006159);
        over.frame_rect(cmd.x,cmd.y,cmd.w,cmd.h,0xB68C00);
        int fs=std::max(5,std::min(15,cmd.h*48/100));
        const std::string prompt=fixture_keyword?"[Fixture]> ":"[Channel]> ";
        const int pad=std::max(2,cmd.h/8);
        const int text_x=cmd.x+pad+stroke_text_width(prompt,fs);
        const int status_w=offline_status?cmd.h*2:0;
        const int text_right=std::max(text_x+1,plus.x-status_w-pad);
        const int room=std::max(0,text_right-text_x-2);
        stroke_text(over,cmd.x+pad,cmd.y+(cmd.h-fs)/2,prompt,0x9A9A9A,fs);
        caret=std::min(caret,command_text.size());
        std::size_t start=0,end=caret;
        while(start<caret&&stroke_text_width(command_text.substr(start,caret-start),fs)>room)++start;
        while(end<command_text.size()&&stroke_text_width(command_text.substr(start,end-start+1),fs)<=room)++end;
        const auto shown=command_text.substr(start,end-start);
        stroke_text(over,text_x,cmd.y+(cmd.h-fs)/2,shown,0xEDEDED,fs);
        const int cursor_x=text_x+stroke_text_width(command_text.substr(start,caret-start),fs);
        if(cursor_x<text_right)over.fill_rect(cursor_x,cmd.y+3,std::max(1,cmd.h/21),
                                              std::max(1,cmd.h-6),0xFFFF00);
        if(!response.empty()) {
            const int font=std::max(5,std::min(12,fs));
            const int rw=stroke_text_width(response,font);
            const int rx=text_right-rw;
            const int shown_end=text_x+stroke_text_width(shown,fs);
            const auto ink=response_ok?0x8EC78A:0xF5A645;
            if(rx>std::max(cursor_x,shown_end)+pad)stroke_text(over,rx,cmd.y+(cmd.h-font)/2,response,ink,font);
            else {
                // Do not conceal a longer command error behind another key.
                // The blank strip immediately below the title is reserved
                // only while feedback needs more room than the input line.
                const auto q=rel(5,37,606,13);
                std::string text=response;
                while(text.size()>1&&stroke_text_width(text+"...",font)>q.w-4)text.pop_back();
                if(text.size()<response.size())text+="...";
                stroke_text(over,q.x+2,q.y+(q.h-font)/2,text,ink,font);
            }
        }
        if(offline_status){
            const int u=std::max(1,cmd.h/11),x=plus.x-6*u,y=cmd.y+cmd.h/2;
            if(x-10*u>cmd.x){
                // Small disconnected/network and broken-heart indicators
                // only for an actually unconfigured local session.
                over.frame_rect(x-10*u,y-4*u,3*u,2*u,0xDF221D);
                over.fill_rect(x-9*u,y-2*u,u,3*u,0xDF221D);
                over.fill_rect(x-12*u,y,7*u,u,0xDF221D);
                over.frame_rect(x-13*u,y+u,3*u,2*u,0xDF221D);
                over.frame_rect(x-7*u,y+u,3*u,2*u,0xDF221D);
                over.thick_line(x-2*u,y-2*u,x+u,y+2*u,u*1.6f,0xDF221D);
                over.thick_line(x+3*u,y-2*u,x+u,y+2*u,u*1.6f,0xDF221D);
            }
        }
    }
    if(!plus.empty()){
        over.rounded_rect(plus.x,plus.y,plus.w,plus.h,radius,0x000000);
        over.rounded_frame(plus.x,plus.y,plus.w,plus.h,radius,0xE8A901,1);
        const int d=std::max(1,std::min(plus.w,plus.h)*31/100);
        const int b=std::max(1,d/2),x=plus.x+plus.w/2,y=plus.y+plus.h/2;
        over.fill_rect(x-d,y-b/2,2*d,b,0xFFCE29);
        over.fill_rect(x-b/2,y-d,b,2*d,0xFFCE29);
    }
    constexpr int alpha=194; // Approximate measured original transparency
    const auto* pixels=over.data();
    for(int y=0;y<panel.h;++y)for(int x=0;x<panel.w;++x)
        s.put_blended(panel.x+x,panel.y+y,pixels[static_cast<std::size_t>(y)*panel.w+x],alpha);
}

} // namespace gma2port

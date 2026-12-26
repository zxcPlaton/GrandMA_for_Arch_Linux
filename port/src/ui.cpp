#include "gma2port/workspace.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/console_view.hpp"
#include <charconv>
#include "gma2port/sheet_scroll.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/console.hpp"
#include "gma2port/assign_executor.hpp"
#include "gma2port/fixture_profile.hpp"
#include "gma2port/dmx_sheet.hpp"
#include "gma2port/font.hpp"
#include "gma2port/setup_tree.hpp"
#include "gma2port/setup_bar.hpp"
#include "gma2port/command_dialog.hpp"
#include "gma2port/fixture_catalog.hpp"
#include "gma2port/attribute_columns.hpp"
#include "gma2port/cell_edit.hpp"
#include "gma2port/playback_window.hpp"
// One pool geometry source for the renderer AND the click handler. Including it here is the point:
// the earlier handler used Ui::render's private rectangle, which the live layout never painted.
#include "gma2port/pool.hpp"
#include "gma2port/sheet_bars.hpp"
#include "gma2port/stage_view.hpp"
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <algorithm>
#include <vector>

namespace gma2port {

namespace {

// The Stage View's own top bar, drawn for BOTH render paths from gma2port::stage_bar_rect(), which is
// the same function the click handler hit-tests. One layout, two callers -- that is what keeps a
// painted button and a clickable button the same rectangle.
void stage_bar(Surface& s, int x, int y, int w, const SessionState& session, const Theme& t,std::size_t cell=SessionState::kNoWindow) {
  for (int i = 0; i < static_cast<int>(StageBarButton::Count); ++i) {
    const auto which = static_cast<StageBarButton>(i);
    const auto r = stage_bar_rect(x, y, w, which);
    if (r.empty)
      return; // too narrow for five honest buttons: draw none rather than squashed ones
    const bool camera_control=which==StageBarButton::LinkSelected&&session.camera_store&&cell<SessionState::kWindowCells;
    const bool supported = which == StageBarButton::ZoomToFit||camera_control;
    const bool on = which==StageBarButton::ZoomToFit&&!session.stage_preview.enabled&&session.stage_zoom_to_fit;
    auto label=std::string(stage_bar_label(which));
    if(camera_control&&session.stage5_windows[cell].camera_link.fixed_slot>0)
      label="Camera "+std::to_string(session.stage5_windows[cell].camera_link.fixed_slot);
    while(!label.empty()&&Surface::text_width(label,1)>r.w-6)label.pop_back();
    s.fill_rect(r.x, r.y, r.w, r.h, on ? t.tab_selected : t.well);
    s.text(r.x + 3, r.y + 3, label,on ? t.text : supported ? t.text_dim : t.text_muted, 1);
  }
}
// The native 3D preview is visibly separate from the original five-button
// Stage bar. Keep all projection and camera layout shared with main's hit test.
bool stage_preview(Surface& s, Rect body, const ShowSummary& show,
                   const SessionState& session, const Theme& t,std::size_t cell=SessionState::kNoWindow) {
  const auto layout = stage_preview_layout(body);
  const auto& state = session.stage_preview;
  for (std::size_t n = 0; n < layout.buttons.size(); ++n) {
    const auto button = static_cast<StagePreviewButton>(n);
    const auto r = layout.buttons[n];
    if (r.empty()) continue;
    const bool active = state.enabled &&
        (button == StagePreviewButton::Mode ||
         (button == StagePreviewButton::Orbit && !state.pan) ||
         (button == StagePreviewButton::Pan && state.pan) ||
         (button == StagePreviewButton::Scenery && state.scenery_visible));
    s.fill_rect(r.x,r.y,r.w,r.h,active ? t.tab_selected : t.well);
    auto label = std::string(stage_preview_label(button,state.enabled));
    while (!label.empty() && Surface::text_width(label,1) > r.w-4) label.pop_back();
    s.text(r.x+2,r.y+3,label,
           button == StagePreviewButton::Mode || state.enabled ? t.text : t.text_muted,1);
  }
  if (!stage_preview_output_safe(session.protocol)) return false;
  if (!state.enabled) return false;
  const auto rev = session.console ? session.console->load_revision() : 0;
  const auto world=session.console?session.console->programming_world_policy():std::optional<WorldAccessPolicy>{};
  const bool world_scoped=session.console&&(!world||!world->unrestricted());
  const StageGeometry hidden_geometry{};
  // Native scenery has no verified fixture-ID binding. A scoped fixture
  // preview uses only resolved proxies from the separately constrained scene.
  const auto& geo=world_scoped?hidden_geometry:state.visible_geometry(state.cached_geometry(show.file,rev));
  Stage3DScene scene;
  if (session.console) {
    const auto selection = session.programmer && session.programmer->selection_kind()==ObjectKind::Fixture
        ? session.programmer->selection() : std::vector<int>{};
    scene = stage_3d_scene(*session.console,selection);
  }
  const auto placed = static_cast<std::size_t>(std::count_if(scene.fixtures.begin(),scene.fixtures.end(),
      [](const Stage3DFixture& f){return f.placed;}));
  auto caption = [&](int row,std::string label) {
    if (layout.caption.h < row*10+9) return;
    while (!label.empty() && Surface::text_width(label,1)>layout.caption.w-4) label.pop_back();
    s.text(layout.caption.x+2,layout.caption.y+row*10,label,t.text_dim,1);
  };
  const auto pose=stage_window_camera(session,cell);
  if(!pose){caption(0,"Linked camera pose unavailable");caption(1,"Choose a known camera or Link Selected");return true;}
  Stage3DRenderStats stats;
  if (!layout.viewport.empty()) stats=render_stage_3d(s,layout.viewport,geo,scene,*pose);
  std::string mode=world_scoped?(!world||!world->definition.attributes.all?"World access unavailable":"World fixtures only (scenery unbound)"):"3D preview (approximate)";
  if (geo.limited || stats.geometry_limited || stats.budget_limited) mode+=" - limits";
  if (stats.reduced_resolution) mode+=" - reduced quality";
  caption(0,mode);
  const auto manual=placed>=scene.native_count ? placed-scene.native_count : 0;
  caption(1,"Native "+std::to_string(scene.native_count)+" Manual "+std::to_string(manual)+
      " Auto "+std::to_string(scene.automatic_count)+" Unk "+std::to_string(scene.unresolved_count)+
      " Omit "+std::to_string(scene.omitted_count+stats.fixtures_omitted)+" Beam "+std::to_string(stats.beams_omitted));
  return true;
}

// The hard keys of a grandMA, in the order they sit under the command line. Each sends a
// command the console already understands, so a button can never do anything the command
// line cannot -- it only removes the typing.
//
// Ordered by how often a programmer presses them: Clear and Store first. Typing "Clear"
// for the most frequent action on a desk is what made this feel like a tool rather than a
// console.
struct FunctionKey {
  const char* label;   // drawn
  const char* command; // sent, or inserted when needs_object is true
  // A hard key on a desk is a PREFIX, not a complete action: you press Delete and then
  // name what to delete. Sending "Delete" on its own can only ever be an error ("Delete
  // needs an object"), so those keys put the word at the cursor in the command line and
  // wait for the user to finish. Full sends `At Full` to the current selection, which is
  // what the key means once something is selected.
  bool needs_object;
};
constexpr FunctionKey kFunctionKeys[] = {
    {"CLEAR", "Clear", false},     {"STORE", "Store", true},
    {"GO", "Go", false},           {"OFF", "Off", false},
    {"DELETE", "Delete", true},    {"COPY", "Copy", true},
    {"MOVE", "Move", true},        {"UPDATE", "Update", true},
    {"FULL", "At Full", false},    {"HIGH", "Highlight", false},
    {"SHIFT", "", false},
};
// Second layer, reached by pressing SHIFT. A desk has three layers per key; one is enough
// to make the verbs this port already implements reachable, which is the point -- every
// name below was measured to parse, so a shift key cannot promise something the console
// cannot do.
//
// Goto, Help and Nodes act on their own; Assign, Speed, Macro, Label and Patch are
// prefixes for the same reason Delete is.
constexpr FunctionKey kShiftFunctionKeys[] = {
    {"GOTO", "Goto", false},     {"HELP", "Help", false},
    {"LIST", "List", false},     {"BLACK", "Black", false},
    {"LABEL", "Label", true},    {"ASSIGN", "Assign", true},
    {"SPEED", "Speed", true},    {"MACRO", "Macro", true},
    {"SAVE", "Save", true},      {"LOAD", "Load", true},
    {"SHIFT", "", false},
};
// The two layers must have the same length, or a shift key would be drawn over a different
// cell than the one it fires. Pinned here so a future edit to one layer cannot silently
// break the other; the desktop-shape test also checks the rectangle is shared.
static_assert(sizeof(kShiftFunctionKeys) / sizeof(kShiftFunctionKeys[0]) ==
                  sizeof(kFunctionKeys) / sizeof(kFunctionKeys[0]),
              "both function-key layers must have the same number of cells");
constexpr std::size_t kFunctionKeyCount =
    sizeof(kFunctionKeys) / sizeof(kFunctionKeys[0]);
// Taller than the command row: these are pressed with a finger on a touch screen as often
// as with a mouse, and a 12px key is a miss waiting to happen.
// Encoders: the one control a moving-light operator touches constantly. On a desk they are
// physical wheels, one per attribute; here each is a "-"/"+" pair that sends a relative At,
// which the console already understands. That keeps the same rule as every other key -- an
// encoder can only do what the command line can.
//
// The attributes are the ones a profile actually programs first: position, then the
// intensity of the whole fixture. A wheel whose attribute does not exist on the selected
// fixture is refused by the console rather than silently ignored.
constexpr const char* kEncoderAttributes[] = {"PAN", "TILT", "DIM", "ZOOM"};
constexpr std::size_t kEncoderCount =
    sizeof(kEncoderAttributes) / sizeof(kEncoderAttributes[0]);
constexpr int kEncoderH = 40;
constexpr int kEncoderMinW = 70;
// How much one press moves an attribute, in percent. 5 is a visible nudge without jumping:
// at 8-bit resolution the whole range is 256 steps, so 5% is about 13 steps.
constexpr double kEncoderStep = 5.0;

constexpr int kFunctionKeyStripH = 26;

// Numeric keypad: the keys a desk operator presses most. On grandMA the keypad is not an
// accessory, it is the primary input -- "Fixture 3 At 75" is four keypresses and zero
// typing. 0-9 plus the three separators are what a command line actually needs.
//
// Laid out 3 columns x 4 rows like the desk keypad, anchored at the right edge. A wide
// two-row grid was the first attempt and it was unreadable: the "At" key ended up where a
// digit belongs, so a click meant for At typed 0. A keypad is read by position, so it has
// to keep the familiar 789/456/123/0 shape.
constexpr const char* kNumpadKeys[] = {
    "7", "8", "9", "4", "5", "6", "1", "2", "3", "At", "0", ".",
};
constexpr std::size_t kNumpadCount = sizeof(kNumpadKeys) / sizeof(kNumpadKeys[0]);
constexpr int kNumpadCols = 3;
constexpr int kNumpadRows = 4;
constexpr int kNumpadKeyH = 24;
constexpr int kNumpadKeyW = 76;
constexpr int kNumpadW = kNumpadCols * kNumpadKeyW;
constexpr int kNumpadStripH = kNumpadRows * kNumpadKeyH;
// Everything stacked under the command line, in one place: the status bar, the function
// keys and the keypad. The command row and its response line derive their tops from this,
// so adding a strip here moves them and there is no second number to forget.
constexpr int kBottomStackH = kFunctionKeyStripH + kNumpadStripH;

// Panel geometry as fractions of the window, taken from the real onPC layout:
// a narrow title bar, a left pool column, the viewport, a right column, the
// command line across the bottom and a thin status bar.
constexpr double kLeftPoolFraction = 0.22;
constexpr double kRightPoolFraction = 0.20;

// Row pitch of the cue browser. browser_rows() derives the page size from this
// same value, so Page Up / Page Down always move by one visible screen.
constexpr int kBrowserRowHeight = 13;
// Height of the preset/fixture pool blocks under the show panel.
constexpr int kPoolBlockH = 110;
// Row pitch inside a pool window, shared by the renderer and pool_window_item_at() so a click lands
// on the row that was drawn. 15px matches the existing pool() block pitch.
constexpr int kPoolRowH = 15;
// Detail strip: three text lines plus padding.
constexpr int kCueDetailHeight = 56;
// Title strip of a window cell. The console's window titles are a bar you click to focus the
// window, so this is a control, not decoration -- it is the handle the operator grabs.
constexpr int kWindowTitleH = 15;
// Row pitch of the screen-config type menu.

// Formats a timing value, or "--" when the field is not set.
std::string fmt_time(const std::optional<double>& v) {
  if (!v)
    return "--";
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.2fs", *v);
  return buf;
}

// Rows for the patch panel. The number column shows the fixture, the name column
// the real destination, so a user can see at a glance where a fixture actually
// lives instead of trusting that fixture N is channel N.
std::vector<PoolItem> patch_pool_items(const SessionState& session) {
  std::vector<PoolItem> items;
  if (session.console == nullptr)
    return items;
  for (const auto& e : session.console->patch().entries()) {
    std::string dest = "U" + std::to_string(e.universe) + " @ " + std::to_string(e.address);
    if (e.footprint > 1)
      dest += " +" + std::to_string(e.footprint);
    items.push_back(PoolItem{std::to_string(e.fixture), dest, true});
  }
  return items;
}

// Is one of the Fixture Sheet's Title Buttons switched on in the window's own options?
//
// This exists because the sheet had TWO stores for the same switch -- `fixture_display` (written by the
// click handler) and `sheet_options` (written by the per-type defaults) -- and the renderer read only the
// first. A fresh sheet therefore drew "[Fixture Sort]" from the defaults while its rows were unsorted:
// the header said on and the picture said off. Asking the options state here means the header and the
// rows answer from one place.
// §A2 Display Fixture ID / Channel ID: the ID text a fixture row prints, looked up from the console's
// patch table by fixture number. With both switches off this is the dense row number (unchanged);
// otherwise the show's own ids through fixture_sheet_id_text(), shared with the unit test.
std::string fixture_id_cell(const SessionState& session, const std::string& number) {
  int fno = 0;
  for (char c : number) {
    if (c < '0' || c > '9')
      break;
    fno = fno * 10 + (c - '0');
  }
  const auto& disp = session.fixture_display;
  if (!disp.fixture_id && !disp.channel_id)
    return number;
  std::uint32_t fid = 0;
  std::uint32_t cid = 0;
  if (session.console != nullptr)
    if (const auto* pe = session.console->patch().find(fno)) {
      fid = pe->fixture_id;
      cid = pe->channel_id;
    }
  return gma2port::fixture_sheet_id_text(fno, fid, cid, disp.fixture_id, disp.channel_id);
}

// §A2/A3 Title Buttons on the sheet `kind`: is the button labelled `want` on? Aliases per the
// official key_of_sheet_options_title_buttons.html: "Prog Only - This is the Set1 button with a
// default assigned mask", "Active Only - This is the Set2 button with a default assigned mask".
// The alias is an OR of the two rows: the click handler keeps them in sync, and reading only one of
// them would let a Set1 toggle on the options row paint nothing on the sheet.
bool title_button_on_impl(const SessionState& session, gma2port::SheetKind kind, const char* want) {
  // Which window cell holds this sheet kind: the currently open options dialog when it belongs to
  // this sheet, otherwise the first cell whose window is this sheet kind (cell 0 is the Fixture
  // Sheet by default, cell 1 the Channel Sheet).
  // A cell's options belong to the KIND they were reset for. Reading a Channel label at its
  // positional index in a Fixture options array would hit a DIFFERENT control (Channel "Set2" is
  // index 6, and Fixture index 6 is "Active Only"), so a cell is only a candidate when its stored
  // options kind matches -- which is exactly what the dialog draws with, too.
  const auto cell_ok = [&](std::size_t i) {
    return session.sheet_options[i].kind() == kind;
  };
  std::size_t cell = SessionState::kWindowCells;
  if (session.sheet_options_window != SessionState::kNoWindow &&
      session.sheet_options_window < SessionState::kWindowCells) {
    gma2port::SheetKind sk_open;
    if (gma2port::sheet_kind_of_window(
            static_cast<int>(session.windows[session.sheet_options_window]), sk_open) &&
        sk_open == kind && cell_ok(session.sheet_options_window))
      cell = session.sheet_options_window;
  }
  if (cell == SessionState::kWindowCells) {
    for (std::size_t i = 0; i < SessionState::kWindowCells; ++i) {
      gma2port::SheetKind sk_i;
      if (gma2port::sheet_kind_of_window(static_cast<int>(session.windows[i]), sk_i) &&
          sk_i == kind && cell_ok(i)) {
        cell = i;
        break;
      }
    }
  }
  if (cell == SessionState::kWindowCells)
    cell = 0;
  std::size_t n = 0;
  const auto* tabs = gma2port::sheet_tabs(kind, n);
  std::size_t tbi = n;
  for (std::size_t t = 0; t < n; ++t)
    if (std::string(tabs[t].name) == "Title Buttons")
      tbi = t;
  if (tbi >= n)
    return false;
  const auto read = [&](const char* label) {
    for (std::size_t c = 0; c < tabs[tbi].control_count; ++c)
      if (std::string(tabs[tbi].controls[c].label) == label)
        return session.sheet_options[cell].value(tbi, c) != 0;
    return false;
  };
  bool on = read(want);
  if (kind == gma2port::SheetKind::Fixture) {
    if (std::strcmp(want, "Prog Only") == 0) on = on || read("Set1");
    else if (std::strcmp(want, "Active Only") == 0) on = on || read("Set2");
    else if (std::strcmp(want, "Set1") == 0) on = on || read("Prog Only");
    else if (std::strcmp(want, "Set2") == 0) on = on || read("Active Only");
  }
  return on;
}
} // namespace

bool sheet_title_button_on(const SessionState& session, SheetKind kind, const char* want) {
  return title_button_on_impl(session, kind, want);
}

SheetTitleLayout sheet_title_layout(const SessionState& session, std::size_t cell,
                                    SheetKind sheet_kind, int x, int y, int w, int th,
                                    int heading_right) {
  SheetTitleLayout lay;
  lay.heading_edge = heading_right;
  // The cell whose options own the header: the cell passed in, clamped; options of another kind
  // would read a different sheet's tab, so fall back to the first window of this kind.
  const std::size_t use_cell =
      cell < SessionState::kWindowCells && session.sheet_options[cell].kind() == sheet_kind
          ? cell
          : [&]() {
              for (std::size_t i = 0; i < SessionState::kWindowCells; ++i) {
                SheetKind sk;
                if (session.sheet_options[i].kind() == sheet_kind &&
                    sheet_kind_of_window(static_cast<int>(session.windows[i]), sk) && sk == sheet_kind)
                  return i;
              }
              return std::size_t{0};
            }();
  std::size_t n = 0;
  const auto* tabs = sheet_tabs(sheet_kind, n);
  std::size_t tbi = n;
  for (std::size_t i = 0; i < n; ++i)
    if (std::string(tabs[i].name) == "Title Buttons")
      tbi = i;
  if (tbi >= n)
    return lay;
  const int bh = th + 2;
  const int by = y + 1;
  // The button strip starts at the right edge of the heading area and runs RIGHTWARDS, in the
  // Title Buttons order the dialog lists (Fixture Sort, Feature Sort, ...). A button that would
  // cross the sheet's right edge is not drawn, and neither is anything after it: the strip is a
  // prefix, so the order never reorders itself when the window narrows. The audit measured a 238 px
  // sheet where buttons were painted OVER "Dimmer" (readable text destroyed); here the headings own
  // [x, heading_right) and the buttons own [heading_right+4, x+w-4) -- disjoint by construction.
  int bx = heading_right + 4;
  const int right_limit = x + w - 4;
  for (std::size_t c = 0; c < tabs[tbi].control_count; ++c) {
    if (session.sheet_options[use_cell].value(tbi, c) == 0)
      continue;
    const std::string label = tabs[tbi].controls[c].label;
    const int tw = stroke_text_width(label, th);
    const int bw = tw + 6;
    if (bx + bw > right_limit)
      break; // no room without covering a heading or leaving the sheet
    lay.buttons.push_back(TitleButtonRect{label, bx, by, bw, bh});
    bx += bw + 3;
  }
  return lay;
}

SheetTitleLayout fixture_title_layout(const SessionState& session, std::size_t cell, int x, int y,
                                      int w, int th, int heading_right) {
  return sheet_title_layout(session, cell, SheetKind::Fixture, x, y, w, th, heading_right);
}

int fixture_header_heading_right(int x, int th, int level_offset) {
  const int name_x = x + 6 + stroke_text_width(std::string(10, ' '), th);
  const int dimmer_x = x + 6 + level_offset;
  int right = dimmer_x + stroke_text_width("Dimmer", th) + 2;
  const int id_right = x + 6 + stroke_text_width("ID", th);
  const int name_right = name_x + stroke_text_width("Name", th);
  if (id_right > right) right = id_right;
  if (name_right > right) right = name_right;
  return right;
}

int channel_header_heading_right(const SessionState& session, int x, int th) {
  return x + 6 + stroke_text_width("U" + std::to_string(session.universe) + "  " +
                                 channel_sheet_heading(session.channel_display), th);
}

namespace {
bool fixture_is_selected(const SessionState& session, int fixture) {
  if (!session.programmer || session.programmer->selection_kind() != ObjectKind::Fixture || fixture <= 0)
    return false;
  const auto& selection = session.programmer->selection();
  return std::find(selection.begin(), selection.end(), fixture) != selection.end();
}

bool channel_is_selected(const SessionState& session, const ChannelRow& row) {
  if (!session.programmer)
    return false;
  const bool raw = session.programmer->selection_kind() == ObjectKind::Channel;
  if (raw && session.universe != 1)
    return false;
  const int key = raw ? row.address : row.fixture;
  const auto& selection = session.programmer->selection();
  return key > 0 && std::find(selection.begin(), selection.end(), key) != selection.end();
}
} // namespace

namespace {
using MaskAttrKey=std::pair<int,std::string>;
std::string mask_attr_key(std::string name){
  if(is_dimmer_attribute(name))return "dim";
  for(auto& c:name)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return name;
}
bool actual_follow_mask(const SessionState& s,bool fixture){
  // A legacy class68 attribute-bitset/name mask is a different object.
  // Keep old authored workflows independent; a true MaskPool selection uses
  // its numeric profile-local slot and never matches an old label.
  return s.mask_filter_name.empty()&&s.selection_pools&&s.selection_pool_state&&
      (fixture?s.fixture_display.enable_mask&&s.fixture_display.follow_mask:
               s.channel_display.enable_mask&&s.channel_display.follow_mask);
}
const MaskDefinition* active_mask_definition(const SessionState& s){
  if(!s.selection_pools||!s.selection_pool_state)return nullptr;
  const auto p=s.selection_pools->profiles.find(s.selection_pool_state->profile);
  if(p==s.selection_pools->profiles.end())return nullptr;
  const auto m=p->second.masks.find(s.selection_pool_state->selected_mask);
  return m==p->second.masks.end()||!m->second.definition?nullptr:&*m->second.definition;
}
bool mask_has_rule(const MaskDefinition& d,bool fixture_side,MaskPredicate predicate){
  const auto& rules=fixture_side?d.fixtures:d.attributes;
  return std::any_of(rules.begin(),rules.end(),[&](const auto& r){return r.predicate==predicate;});
}
std::vector<std::string> fixture_mask_attributes(const PatchTable& patch,const PatchEntry& e){
  std::map<std::string,std::string> found;
  for(std::uint16_t off=0;off<e.footprint;++off){
    auto attr=patched_channel_attribute(patch,e,off);
    if(!attr.empty())found.try_emplace(mask_attr_key(attr),std::move(attr));
  }
  if(resolve_dimmer(patch,e.fixture).kind!=DimmerKind::Unavailable)found.try_emplace("dim","dim");
  std::vector<std::string> out;
  for(auto& [key,value]:found){(void)key;out.push_back(std::move(value));}
  return out;
}
struct SheetMaskFacts {
  const SessionState& session;
  const MaskDefinition& definition;
  bool cue_metadata_complete=false,need_sequence=false;
  std::set<int> sequence_fixtures,sequence_raw;
  std::set<MaskAttrKey> sequence_attributes;
  explicit SheetMaskFacts(const SessionState& s,const MaskDefinition& d):session(s),definition(d){
    need_sequence=mask_has_rule(d,true,MaskPredicate::UsedSelectedSequence)||mask_has_rule(d,false,MaskPredicate::UsedSelectedSequence);
    if(!s.console||!need_sequence)return;
    const auto selected=s.console->selected_sequence();
    // Local authored cue pictures have known scope. For a native source,
    // a positive decoded membership is evidence but missing records are
    // unknown rather than proof of non-use.
    cue_metadata_complete=s.console->source_show().empty();
    if(selected<=0)return;
    for(const auto& cue:s.console->cues())if(cue.sequence==selected){
      for(const auto& [id,v]:cue.values){(void)v;sequence_fixtures.insert(id);sequence_attributes.emplace(id,"dim");}
      for(const auto& [key,v]:cue.attributes){(void)v;sequence_fixtures.insert(key.first);sequence_attributes.emplace(key.first,mask_attr_key(key.second));}
      for(const auto& [address,v]:cue.channels){(void)v;if(address>=1&&address<=512)sequence_raw.insert(address);}
    }
  }
  std::optional<std::uint32_t> index(std::string_view attr)const{
    const auto want=mask_attr_key(std::string(attr));std::optional<std::uint32_t> result;
    bool seen=false;
    for(const auto& a:session.selection_pool_context.attributes)if(mask_attr_key(a.name)==want){
      if(seen||!a.native_index)return {};
      seen=true;result=a.native_index;
    }
    return result;
  }
  std::optional<bool> preset(std::string_view attr)const{
    const auto want=mask_attr_key(std::string(attr));std::optional<std::string> found;
    auto fold=[](std::string value){for(auto& c:value)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return value;};
    for(const auto& a:session.selection_pool_context.attributes)if(mask_attr_key(a.name)==want){
      if(a.preset_type.empty())return {};
      auto type=fold(a.preset_type);if(found&&*found!=type)return {};found=std::move(type);
    }
    if(!found||session.active_attribute_tab>=8)return {};
    return *found==fold(Workspace::tab_label(session.active_attribute_tab));
  }
  bool raw_owns(const PatchEntry& e,const std::set<int>& addresses)const{
    if(e.universe!=1)return false;
    const auto it=addresses.lower_bound(e.address);
    return it!=addresses.end()&&*it<static_cast<int>(e.address)+e.footprint;
  }
  std::optional<bool> raw_attribute_owns(const PatchEntry& e,const std::string& attr,const std::set<int>& addresses)const{
    if(e.universe!=1)return false;
    if(addresses.empty())return false;
    if(!session.console)return {};
    const auto& patch=session.console->patch();const auto key=mask_attr_key(attr);
    bool mapping=false;
    for(std::uint16_t off=0;off<e.footprint;++off){
      const auto name=patched_channel_attribute(patch,e,off);
      if(!name.empty()&&mask_attr_key(name)==key){
        mapping=true;if(addresses.count(static_cast<int>(e.address)+off))return true;
      }
    }
    if(mapping)return false;
    if(key=="dim"&&resolve_dimmer(patch,e.fixture).kind==DimmerKind::Virtual)return false;
    return {};
  }
  std::optional<bool> tester_fixture(const PatchEntry& e)const{
    if(!session.console)return {};
    if(e.universe!=1)return false;
    const auto& levels=session.console->tester_levels();
    const auto it=levels.lower_bound(e.address);
    return it!=levels.end()&&it->first<static_cast<int>(e.address)+e.footprint;
  }
  MaskFacts fixture(const PatchEntry& e)const{
    MaskFacts f;f.fixture=e.fixture;
    if(session.programmer)f=fixture_programmer_mask_facts(*session.programmer,e.fixture);
    if(need_sequence){
      if(sequence_fixtures.count(e.fixture)||raw_owns(e,sequence_raw))f.used_selected_sequence=true;
      else if(cue_metadata_complete)f.used_selected_sequence=false;
    }
    f.dmx_tested=tester_fixture(e);
    return f;
  }
  MaskFacts attribute(const PatchEntry& e,const std::string& attr)const{
    const auto key=mask_attr_key(attr);MaskFacts f;f.fixture=e.fixture;f.attribute_name=attr;f.attribute=index(attr);
    if(session.programmer)f=attribute_programmer_mask_facts(*session.programmer,e.fixture,attr,index(attr));
    if(need_sequence){
      if(sequence_attributes.count({e.fixture,key}))f.used_selected_sequence=true;
      else{
        const auto raw=raw_attribute_owns(e,attr,sequence_raw);
        if(raw&&*raw)f.used_selected_sequence=true;
        else if(raw&&cue_metadata_complete)f.used_selected_sequence=false;
      }
    }
    if(session.console){
      std::set<int> raw;
      for(const auto& [address,v]:session.console->tester_levels()){(void)v;raw.insert(address);}
      f.dmx_tested=raw_attribute_owns(e,attr,raw);
    }
    f.current_preset=preset(attr);
    return f;
  }
  MaskFacts channel(const ChannelRow& row,bool fixture_side)const{
    const auto* entry=session.console?session.console->patch().find(row.fixture):nullptr;
    MaskFacts f;
    if(entry)f=fixture_side?fixture(*entry):attribute(*entry,row.attribute);
    else {f.fixture=row.fixture;f.attribute_name=row.attribute;f.attribute=index(row.attribute);}
    // The Channel Sheet is genuinely address-indexed. Raw U1 edits and
    // raw-channel selections are exact facts here, not a fixture-ID guess.
    if(session.programmer){
      const auto& p=*session.programmer;
      if(p.selection_kind()==ObjectKind::Channel)f.selected=session.universe==1&&
          std::find(p.selection().begin(),p.selection().end(),row.address)!=p.selection().end();
      if(session.universe==1){
        const bool active=p.raw_channels().count(row.address)!=0;
        const bool present=active||p.released_channels().count(row.address)!=0;
        if(!entry||active)f.active=active;
        if(!entry||present)f.in_programmer=present;
      }else if(!entry){f.active=false;f.in_programmer=false;}
    }
    if(need_sequence&&session.universe==1&&sequence_raw.count(row.address))f.used_selected_sequence=true;
    else if(need_sequence&&!entry&&cue_metadata_complete)f.used_selected_sequence=false;
    if(session.console)f.dmx_tested=session.universe==1&&session.console->tester_levels().count(row.address)!=0;
    return f;
  }
};
bool sheet_world_fixture(const SessionState& session,const std::optional<WorldAccessPolicy>& world,int internal_fixture){
  if(!session.console)return true; // standalone summary-only sheet harness
  if(!world)return false;
  if(world->unrestricted())return true;
  return world->definition.attributes.all&&internal_fixture>0&&session.console->patch().find(internal_fixture)&&world->fixture_visible(internal_fixture).value_or(false);
}
bool sheet_world_channel(const SessionState& session,const std::optional<WorldAccessPolicy>& world,const ChannelRow& row){
  if(!session.console||(world&&world->unrestricted()))return true;
  if(!sheet_world_fixture(session,world,row.fixture))return false;
  const auto* entry=session.console->patch().find(row.fixture);
  return entry&&entry->universe==session.universe&&row.address>=entry->address&&row.address<static_cast<int>(entry->address)+entry->footprint;
}
struct FixtureFollowMask {
  bool attempted=false,ok=true,restrict_attrs=false;
  std::set<int> fixtures;
  std::set<MaskAttrKey> attributes;
  std::vector<std::string> inventory;
  std::string diagnostic;
};
FixtureFollowMask fixture_follow_mask(const SessionState& session){
  FixtureFollowMask view;
  if(!session.console||!actual_follow_mask(session,true))return view;
  view.attempted=true;
  const auto* d=active_mask_definition(session);
  if(!d){view.ok=false;view.diagnostic="Selected Mask rules unavailable";return view;}
  const auto& patch=session.console->patch();const auto& entries=patch.entries();
  const auto world=session.console->programming_world_policy();
  SheetMaskFacts facts(session,*d);
  std::vector<MaskFacts> rows;rows.reserve(entries.size());
  for(const auto& e:entries)if(sheet_world_fixture(session,world,e.fixture))rows.push_back(facts.fixture(e));
  const auto visible=apply_selected_mask(*session.selection_pools,*session.selection_pool_state,true,rows);
  if(!visible.ok){view.ok=false;view.diagnostic=visible.diagnostic;return view;}
  for(auto i:visible.visible)view.fixtures.insert(rows[i].fixture);
  view.restrict_attrs=std::any_of(d->attributes.begin(),d->attributes.end(),[](const auto& r){return r.predicate!=MaskPredicate::None;});
  if(!view.restrict_attrs)return view;
  std::vector<MaskFacts> attributes;
  for(const auto& e:entries)if(view.fixtures.count(e.fixture)){
    const auto inventory=fixture_mask_attributes(patch,e);
    if(inventory.empty()||attributes.size()+inventory.size()>200000){
      view.ok=false;view.diagnostic="Mask attribute inventory incomplete or too large";return view;
    }
    for(const auto& attr:inventory)attributes.push_back(facts.attribute(e,attr));
  }
  const auto kept=apply_selected_mask(*session.selection_pools,*session.selection_pool_state,false,attributes);
  if(!kept.ok){view.ok=false;view.diagnostic=kept.diagnostic;return view;}
  for(auto i:kept.visible){
    const auto& a=attributes[i];view.attributes.emplace(a.fixture,mask_attr_key(a.attribute_name));
    view.inventory.push_back(a.attribute_name);
  }
  return view;
}
bool mask_attribute_visible(const FixtureFollowMask& view,int fixture,const std::string& attr){
  return !view.attempted||!view.ok||!view.restrict_attrs||view.attributes.count({fixture,mask_attr_key(attr)})!=0;
}
struct ChannelFollowMask {bool attempted=false,ok=true;std::vector<std::size_t> rows;std::string diagnostic;};
ChannelFollowMask channel_follow_mask(const SessionState& session,const std::vector<std::size_t>& base){
  ChannelFollowMask view;view.rows=base;
  if(!actual_follow_mask(session,false))return view;
  view.attempted=true;
  const auto* d=active_mask_definition(session);
  if(!d){view.ok=false;view.diagnostic="Selected Mask rules unavailable";return view;}
  SheetMaskFacts facts(session,*d);
  std::vector<MaskFacts> fixture_facts;
  for(auto i:base)fixture_facts.push_back(facts.channel(session.channel_rows[i],true));
  const auto visible=apply_selected_mask(*session.selection_pools,*session.selection_pool_state,true,fixture_facts);
  if(!visible.ok){view.ok=false;view.diagnostic=visible.diagnostic;return view;}
  std::vector<std::size_t> candidate;std::vector<MaskFacts> attr_facts;
  for(auto i:visible.visible){
    candidate.push_back(base[i]);attr_facts.push_back(facts.channel(session.channel_rows[base[i]],false));
  }
  const auto kept=apply_selected_mask(*session.selection_pools,*session.selection_pool_state,false,attr_facts);
  if(!kept.ok){view.ok=false;view.diagnostic=kept.diagnostic;return view;}
  view.rows.clear();for(auto i:kept.visible)view.rows.push_back(candidate[i]);
  return view;
}
} // namespace
std::string sheet_follow_mask_notice(const SessionState& session,bool fixture){
  const auto world=session.console?session.console->programming_world_policy():std::optional<WorldAccessPolicy>{};
  if(session.console&&(!world||!world->definition.attributes.all))return "World fixture/attribute access unavailable";
  if(fixture){
    const auto view=fixture_follow_mask(session);
    return view.attempted&&!view.ok?view.diagnostic:std::string{};
  }
  std::vector<std::size_t> rows;
  for(std::size_t i=0;i<session.channel_rows.size();++i)if(sheet_world_channel(session,world,session.channel_rows[i]))rows.push_back(i);
  const auto view=channel_follow_mask(session,rows);
  return view.attempted&&!view.ok?view.diagnostic:std::string{};
}

std::vector<std::size_t> fixture_visible_rows(const SessionState& session,
                                              const ShowSummary& show) {
  std::vector<std::size_t> order;
  if (session.console == nullptr)
    return order;
  const auto& entries = session.console->patch().entries();
  const std::size_t count = entries.size();
  order.resize(count);
  for (std::size_t k = 0; k < count; ++k)
    order[k] = k;
  std::vector<int> nums;
  nums.reserve(count);
  for (const auto& e : entries)
    nums.push_back(e.fixture);
  // Fixture Sort: the Display option is the ONE state that orders the rows. The Title Button named
  // "Fixture Sort" is a quick-access BUTTON in the header (manual key_of_sheet_options_title_buttons:
  // "Many of the options described in Tools, Layer Mask, and Display can be assigned as a quick
  // access button in the title bars"); its Sheet Options checkbox decides whether the button EXISTS,
  // not whether the option is On. ORing the two stores made the first Display click change nothing
  // when the button was shown, and had the header button pretend the filter was active on a fresh
  // sheet.
  const bool sort_on = session.fixture_display.fixture_sort;
  if (sort_on && session.programmer != nullptr &&
      session.programmer->selection_kind() == ObjectKind::Fixture)
    order = fixture_sort_order(count, session.programmer->selection(), nums);
  // The actual World scope is always the outer membership, independent of
  // local/follow Mask success/failure, sort and title-button switches.
  const auto world=session.console->programming_world_policy();
  std::erase_if(order,[&](std::size_t i){return !sheet_world_fixture(session,world,entries[i].fixture);});
  // Feature Sort does NOT reorder rows: the manual says it moves the attributes of the CURRENT
  // feature next to the name. That is a column permutation applied where the columns are drawn
  // (see the Fixture Sheet renderer). Fixture Sort above remains the row ordering.
  // Active Only / Prog Only: real Title Button actions, so their state is the header button's
  // toggle, NOT the Sheet Options checkbox that only chooses whether the button is drawn. Keeping
  // them separate is what lets the sheet start unfiltered (the desk's fresh fixture sheet shows
  // every patched fixture; Active Only is a button the user presses, not a default filter).
  if (session.programmer != nullptr) {
    const bool active_only = session.fixture_display.active_only;
    const bool prog_only = session.fixture_display.prog_only;
    if (active_only || prog_only) {
      const auto& live = session.programmer->raw_values();
      const auto& released = session.programmer->released_values();
      std::vector<std::size_t> kept;
      kept.reserve(order.size());
      for (const std::size_t idx : order) {
        const int fno = nums[idx];
        const bool is_active = live.find(fno) != live.end();
        const bool is_prog = is_active || released.find(fno) != released.end();
        if (active_only ? is_active : is_prog)
          kept.push_back(idx);
      }
      std::fprintf(stderr, "fixture: %s kept %zu of %zu rows\n",
                   active_only ? "active-only" : "prog-only", kept.size(), order.size());
      order.swap(kept);
    }
  }
  const auto fixture_attributes = [&](std::size_t idx) {
    std::vector<std::string> attrs;
    const auto* entry = session.console->patch().find(nums[idx]);
    if (entry == nullptr)
      return attrs;
    for (int off = 0; off < static_cast<int>(entry->footprint); ++off) {
      auto name = session.console->patch().channel_attribute_of(nums[idx], off);
      if (!name.empty())
        attrs.push_back(std::move(name));
    }
    return attrs;
  };
  // Mask (Local).
  // Manual key_of_sheet_options_mask_local: "The mask is applied when 'Enable Mask' is On.
  // If 'Follow Selected Mask' is also on, then the local mask is not applied". Before this the
  // local rules ran whenever a filter name existed, ignoring both switches.
  {
    const std::string local_name = !session.local_mask_filter_name.empty()
                                       ? session.local_mask_filter_name
                                       : session.mask_filter_name;
    if (session.fixture_display.enable_mask && !session.fixture_display.follow_mask &&
        !local_name.empty() &&
        (session.local_mask.fixture_mask || session.local_mask.attribute_mask)) {
      const ShowFilter* chosen = nullptr;
      for (const auto& f : show.filters)
        if (f.name == local_name) {
          chosen = &f;
          break;
        }
      if (chosen != nullptr && chosen->applicable()) {
        std::vector<std::vector<std::string>> row_attrs(count);
        for (const std::size_t idx : order)
          row_attrs[idx] = fixture_attributes(idx);
        order = local_mask_kept_rows(session.local_mask, *chosen, show.attribute_names,
                                     show.attribute_indices, row_attrs, order);
        std::fprintf(stderr, "fixture: local mask kept %zu rows\n", order.size());
      }
    }
  }
  // Layer Mask.
  if (session.fixture_display.mask_active() && !session.mask_filter_name.empty()) {
    const ShowFilter* chosen = nullptr;
    for (const auto& f : show.filters)
      if (f.name == session.mask_filter_name) {
        chosen = &f;
        break;
      }
    if (chosen != nullptr && chosen->applicable()) {
      std::vector<std::vector<std::string>> row_attrs(count);
      for (const std::size_t idx : order)
        row_attrs[idx] = fixture_attributes(idx);
      const auto kept =
          filter_kept_rows(*chosen, show.attribute_names, show.attribute_indices, row_attrs, order);
      std::fprintf(stderr, "fixture: mask '%s' kept %zu of %zu rows\n", chosen->name.c_str(),
                   kept.size(), order.size());
      order = kept;
    }
  }
  const auto follow=fixture_follow_mask(session);
  if(follow.attempted&&follow.ok)order.erase(std::remove_if(order.begin(),order.end(),[&](auto i){return !follow.fixtures.count(entries[i].fixture);}),order.end());
  return order;
}

void refresh_channel_rows(SessionState& session, const ShowSummary& show, bool refresh_sources) {
  if (!session.console) {
    session.channel_rows.clear();
    session.channel_source_ids.clear();
    return;
  }
  if (refresh_sources) {
    std::map<std::uint16_t, std::uint32_t> ids;
    // Native cue-level IDs are evidence only when trusted. If two IDs disagree at an address,
    // keep the address but mark its identity unknown rather than choosing an arbitrary winner.
    for (const auto& [sequence, cues] : show.levels) {
      static_cast<void>(sequence);
      for (const auto& cue : cues) {
        if (!cue.trusted) continue;
        for (const auto& level : cue.levels) {
          if (level.address < 1 || level.address > 512) continue;
          const auto [it, inserted] = ids.emplace(level.address, level.id);
          if (!inserted && it->second != level.id) it->second = 0;
        }
      }
    }
    // The port's authored cue channels are explicit absolute U1 addresses, even if they have no
    // patch owner and no native ID. Show them when a new show is reopened, including dark channels.
    for (const auto& cue : session.console->cues())
      for (const auto& [address, level] : cue.channels) {
        static_cast<void>(level);
        if (address >= 1 && address <= 512)
          ids.try_emplace(static_cast<std::uint16_t>(address), 0);
      }
    session.channel_source_ids.assign(ids.begin(), ids.end());
  }
  std::map<std::uint16_t, ChannelRow> rows;
  if (session.universe == 1) {
    for (const auto& [address, id] : session.channel_source_ids)
      rows.emplace(address, ChannelRow{id, address, 0, {}});
    if (session.programmer) {
      for (const auto& [address, level] : session.programmer->output_channels()) {
        static_cast<void>(level);
        if (address >= 1 && address <= 512)
          rows.try_emplace(static_cast<std::uint16_t>(address),
                           ChannelRow{0, static_cast<std::uint16_t>(address), 0, {}});
      }
      if (session.programmer->selection_kind() == ObjectKind::Channel)
        for (const int address : session.programmer->selection())
          if (address >= 1 && address <= 512)
            rows.try_emplace(static_cast<std::uint16_t>(address),
                             ChannelRow{0, static_cast<std::uint16_t>(address), 0, {}});
    }
  }
  const auto& patch = session.console->patch();
  for (const auto& fixture : patch.entries()) {
    if (fixture.universe != session.universe) continue;
    for (std::uint16_t offset = 0; offset < fixture.footprint; ++offset) {
      const auto address = static_cast<std::uint16_t>(fixture.address + offset);
      if (address < 1 || address > 512) continue;
      auto& row = rows[address];
      row.address = address;
      row.fixture = fixture.fixture;
      // A decoded native ID and the patch's Fixture/Channel IDs are distinct. For an own show the
      // author may have provided an explicit Channel ID; associate it only with its first row.
      if (session.console->source_show().empty() && row.channel_id == 0 && offset == 0)
        row.channel_id = fixture.channel_id;
      row.attribute = patched_channel_attribute(patch, fixture, offset);
    }
  }
  session.channel_rows.clear();
  session.channel_rows.reserve(rows.size());
  for (auto& [address, row] : rows) {
    static_cast<void>(address);
    session.channel_rows.push_back(std::move(row));
  }
  if (session.channel_rows_universe != session.universe) {
    session.channel_scroll = 0;
    session.channel_rows_universe = session.universe;
  }
  if (session.channel_scroll < 0 || static_cast<std::size_t>(session.channel_scroll) >= session.channel_rows.size())
    session.channel_scroll = 0;
  if (refresh_sources)
    std::fprintf(stderr, "channel-sheet: U%u %zu actual address(es)\n",
                 static_cast<unsigned>(session.universe), session.channel_rows.size());
}

std::vector<std::size_t> channel_visible_rows(const SessionState& session,
                                              const ShowSummary& show) {
  const bool raw = session.programmer != nullptr &&
                   session.programmer->selection_kind() == ObjectKind::Channel;
  auto display=session.channel_display;
  // The legacy channel selection-only rule is not a real Follow Selected
  // Mask. For the new numeric MaskPool route start with the actual base rows.
  if(actual_follow_mask(session,false))display.enable_mask=false;
  const auto world=session.console?session.console->programming_world_policy():std::optional<WorldAccessPolicy>{};
  const auto selection=session.programmer!=nullptr&&(!raw||session.universe==1)?session.programmer->selection():std::vector<int>{};
  std::vector<std::size_t> visible_rows;
  if(session.console&&(!world||!world->unrestricted())){
    std::vector<ChannelRow> scoped;std::vector<std::size_t> indices;
    for(std::size_t i=0;i<session.channel_rows.size();++i)if(sheet_world_channel(session,world,session.channel_rows[i])){
      scoped.push_back(session.channel_rows[i]);indices.push_back(i);
    }
    for(auto at:channel_visible_indices(display,scoped,selection,raw))visible_rows.push_back(indices[at]);
  }else visible_rows=channel_visible_indices(display,session.channel_rows,selection,raw);
  const std::string local_name = !session.local_mask_filter_name.empty()
                                     ? session.local_mask_filter_name
                                     : session.mask_filter_name;
  if (session.channel_display.enable_mask && !session.channel_display.follow_mask &&
      !local_name.empty() &&
      (session.local_mask.fixture_mask || session.local_mask.attribute_mask)) {
    const ShowFilter* chosen = nullptr;
    for (const auto& f : show.filters)
      if (f.name == local_name) {
        chosen = &f;
        break;
      }
    if (chosen != nullptr && chosen->applicable()) {
      std::vector<std::vector<std::string>> row_attrs(session.channel_rows.size());
      for (std::size_t ri = 0; ri < session.channel_rows.size(); ++ri)
        if (!session.channel_rows[ri].attribute.empty())
          row_attrs[ri].push_back(session.channel_rows[ri].attribute);
      visible_rows = local_mask_kept_rows(session.local_mask, *chosen, show.attribute_names,
                                          show.attribute_indices, row_attrs, visible_rows);
    }
  }
  if (session.channel_display.mask_active() && !session.mask_filter_name.empty()) {
    const ShowFilter* chosen = nullptr;
    for (const auto& f : show.filters)
      if (f.name == session.mask_filter_name) {
        chosen = &f;
        break;
      }
    if (chosen != nullptr && chosen->applicable()) {
      std::vector<std::size_t> kept;
      kept.reserve(visible_rows.size());
      for (const std::size_t idx : visible_rows) {
        if (filter_passes_attribute_name(*chosen, show.attribute_names, show.attribute_indices,
                                         session.channel_rows[idx].attribute))
          kept.push_back(idx);
      }
      std::fprintf(stderr, "channel: mask '%s' kept %zu of %zu rows\n", chosen->name.c_str(),
                   kept.size(), visible_rows.size());
      visible_rows.swap(kept);
    }
  }
  if (session.programmer != nullptr) {
    // Same rule as the Fixture Sheet: Set2/Set1 are the default masks the PROG ONLY / ACTIVE ONLY
    // title buttons apply, and the header button's own toggle is the state that filters rows.
    const bool active_only = session.channel_display.active_only;
    const bool prog_only = session.channel_display.prog_only;
    if (active_only || prog_only) {
      const auto& live_map = session.programmer->raw_values();
      const auto& rel_map = session.programmer->released_values();
      std::vector<int> live;
      live.reserve(live_map.size());
      for (const auto& kv : live_map)
        live.push_back(kv.first);
      std::vector<int> released;
      released.reserve(rel_map.size());
      for (const auto& kv : rel_map)
        released.push_back(kv.first);
      visible_rows = channel_row_filter(std::move(visible_rows), session.channel_rows, live,
                                        released, active_only, prog_only);
      std::fprintf(stderr, "channel: %s kept %zu rows\n",
                   active_only ? "active-only" : "prog-only", visible_rows.size());
    }
  }
  if (session.channel_display.hide_empty) {
    std::vector<std::size_t> kept;
    kept.reserve(visible_rows.size());
    const std::vector<std::uint8_t> frame =
        session.console != nullptr ? session.console->dmx_frame(session.universe)
                                   : std::vector<std::uint8_t>{};
    for (const std::size_t idx : visible_rows) {
      const auto& r = session.channel_rows[idx];
      int v = 0;
      if (r.address >= 1 && r.address <= frame.size())
        v = static_cast<int>(frame[r.address - 1]);
      if (channel_row_visible(session.channel_display, v))
        kept.push_back(idx);
    }
    visible_rows.swap(kept);
  }
  const auto follow=channel_follow_mask(session,visible_rows);
  if(follow.attempted&&follow.ok)return follow.rows;
  return visible_rows;
}

// Use the same mapped-or-declared inventory for both the scrollbar geometry and sheet rows.
static std::vector<std::string> fixture_attribute_inventory(const SessionState& session) {
  std::vector<std::string> inventory;
  if(!session.console)return inventory;
  const auto& patch=session.console->patch();const auto world=session.console->programming_world_policy();
  for (const auto& e : patch.entries()) {
    if(!sheet_world_fixture(session,world,e.fixture))continue;
    bool mapped=false;
    for (int off=0; off<static_cast<int>(e.footprint); ++off) {
      auto name=patch.channel_attribute_of(e.fixture,off);
      if (!name.empty()) { inventory.push_back(std::move(name)); mapped=true; }
    }
    if (!mapped)
      if (const auto* profile=find_profile(patch.type_of(e.fixture)))
        for (const auto& slot : profile->slots) inventory.push_back(slot.name);
  }
  return inventory;
}

FixtureHScrollLayout fixture_hscroll_layout(const SessionState& session, int body_w) {
  FixtureHScrollLayout l;
  std::size_t n = 0;
  const auto* tabs = sheet_tabs(SheetKind::Fixture, n);
  (void)tabs;
  if (session.console != nullptr) {
    const auto follow=fixture_follow_mask(session);
    l.total = build_attribute_columns(follow.attempted&&follow.ok&&follow.restrict_attrs?
        follow.inventory:fixture_attribute_inventory(session)).size();
  }
  // Same layout rule the renderer applies: the Dimmer column narrows to 96 px when the preferred
  // offset would leave less than one 34 px cell. With the horizontal bar on, attribute cells keep
  // the readable 56 px width when two of them fit; otherwise the 34 px legible minimum; otherwise
  // no attribute column fits at all and nothing is drawn (zero visible, zero cell width).
  // Offsets start one cell right of the Dimmer column (attribute_column_offsets: first attribute at
  // level_offset + cell_w), so the extent of `n` attribute cells is level_offset + cell_w*(n+1);
  // the visible count is room / cell_w.
  constexpr int kPreferred = 56;
  constexpr int kMin = 34;
  if (body_w - 200 - 6 < kMin && body_w - 96 - 6 >= kMin)
    l.level_offset = 96;
  const int room = body_w - l.level_offset - 6;
  if (room < 2 * kMin || l.total == 0) {
    l.cell_w = 0;
    l.visible = 0;
    return l;
  }
  l.cell_w = room >= 2 * kPreferred ? kPreferred : kMin;
  l.visible = static_cast<std::size_t>(room / l.cell_w);
  if (l.visible > l.total)
    l.visible = l.total;
  return l;
}


Ui::Rect Ui::patch_panel_rect(int width, int height, const ShowSummary& show,
                              std::size_t row_count) const {
  static_cast<void>(height);
  const int top = t_.title_bar + t_.gap;
  const int left_w = static_cast<int>(width * kLeftPoolFraction);
  const int show_pool_h = 90;
  int y = top + show_pool_h + t_.gap;
  if (!show.presets.empty() || !show.fixtures.empty())
    y += kPoolBlockH + t_.gap;
  if (row_count == 0)
    return {};
  const int h = std::min(kPoolBlockH, 18 + static_cast<int>(row_count) * 15 + 2);
  return {t_.gap, y, left_w - t_.gap, h};
}

Ui::Rect Ui::presets_pool_rect(int width, int height, const ShowSummary& show) const {
  static_cast<void>(height);
  if (show.presets.empty())
    return {}; // the pool is not drawn when the show has no presets, so there is nothing to click
  const int top = t_.title_bar + t_.gap;
  const int left_w = static_cast<int>(width * kLeftPoolFraction);
  const int show_pool_h = 90;
  const int px = t_.gap;
  const int pw = (left_w - 2 * t_.gap) / 2;
  // Same numbers as render(): first block under the SHOW pool, half the left column wide.
  return {px, top + show_pool_h + t_.gap, pw, kPoolBlockH};
}

Ui::Rect Ui::fixtures_pool_rect(int width, int height, const ShowSummary& show) const {
  static_cast<void>(height);
  if (show.fixtures.empty())
    return {}; // not drawn at all when the show has no fixtures
  const int top = t_.title_bar + t_.gap;
  const int left_w = static_cast<int>(width * kLeftPoolFraction);
  const int show_pool_h = 90;
  const int pw = (left_w - 2 * t_.gap) / 2;
  // The FIXTURES block sits to the RIGHT of PRESETS in the same band. Its x depends on whether the
  // presets block is present, which is EXACTLY what render() does -- so this branch mirrors it
  // rather than assuming both exist.
  const int px = show.presets.empty() ? t_.gap : t_.gap + pw + t_.gap;
  return {px, top + show_pool_h + t_.gap, pw, kPoolBlockH};
}

Ui::Rect Ui::command_line(int width, int height) const {
  // Everything under the command row is subtracted here once -- status bar, function keys
  // and keypad. The command line, the response line and every panel above derive their
  // tops from this rect, so adding a strip in only one place would have them overlap.
  const int h = t_.command_bar;
  return {0, height - t_.status_bar - h - kBottomStackH, width, h};
}

// ---- The screen of windows ---------------------------------------------------------
//
// The grid is defined here ONCE. The renderer, the title hit test and the body hit test all
// call these functions, because a grid computed twice is exactly how a click lands on a window
// that is not there -- the defect that already bit the type table and the executor column.

Ui::Rect Ui::screen_rect(int width, int height) const {
  // The screen is what is left between the window title bar and the bottom strips. The left
  // pool and the right executor column are NOT part of it: on the console they are part of the
  // desk frame, not of the screen, and putting them inside would make every cell narrower for
  // a reason an operator would not recognise.
  const int top = t_.title_bar + t_.gap;
  const int bottom = content_bottom(height);
  const int left_w = static_cast<int>(width * kLeftPoolFraction);
  const int right_w = static_cast<int>(width * kRightPoolFraction);
  const int x = left_w + t_.gap;
  const int w = width - left_w - right_w - 2 * t_.gap;
  // A window can be made smaller than the strips need, and that is not a hypothetical: at 1280x300
  // the bottom strips need more than the window has, so `bottom - top` came out NEGATIVE (-4) and
  // every cell derived from it had zero or negative area while still reporting a position. The
  // grid then drew and hit-tested rectangles that do not exist. Clamp to zero: a screen with no
  // room is empty, and an empty rect is a truthful answer where a negative one is not.
  return {x, top, w > 0 ? w : 0, bottom > top ? bottom - top : 0};
}

Ui::Rect Ui::window_cell_rect(int width, int height, std::size_t index) const {
  if (index >= SessionState::kLegacyWindowCells)
    return {};
  const auto screen = screen_rect(width, height);
  // No room means no cell. Returning a zeroed rect here is what stops a click from landing on a
  // window that cannot be drawn.
  if (screen.w <= 0 || screen.h <= 0)
    return {};
  // Columns and rows follow from how much screen there is, not from a fixed 2x3. A small window
  // (measured: 400x300 leaves 96 pixels of screen) cannot hold three rows with a title bar each,
  // and forcing it produced cells 30 pixels tall -- a title and nothing else, or an empty rect
  // with a position. One row of one column is a truthful layout for that much room.
  int cols = 2;
  int rows = static_cast<int>((SessionState::kLegacyWindowCells + cols - 1) / cols);
  // Each cell needs a title plus one row of content to be a window rather than a line.
  // Title plus room for at least two text rows. One row is a label, not a window: a cell that can
  // only show its own title is worse than not drawing it, because it looks like a broken window.
  constexpr int kMinCellH = kWindowTitleH + 12 + 14;
  constexpr int kMinCellW = 120;
  if (screen.h / rows < kMinCellH) {
    rows = screen.h / kMinCellH;
    if (rows < 1)
      return {};
    cols = static_cast<int>((SessionState::kLegacyWindowCells + rows - 1) / rows);
  }
  if (screen.w / cols < kMinCellW) {
    cols = screen.w / kMinCellW;
    if (cols < 1)
      return {};
    rows = static_cast<int>((SessionState::kLegacyWindowCells + cols - 1) / cols);
    if (rows < 1)
      return {};
  }
  // The cell index must still map inside the layout that was chosen; a cell that does not fit is
  // not drawn rather than drawn overlapping another.
  if (static_cast<int>(index) >= cols * rows)
    return {};
  const int col = static_cast<int>(index) % cols;
  const int row = static_cast<int>(index) / cols;
  const int cell_w = screen.w / cols;
  const int cell_h = screen.h / rows;
  if (cell_w <= 0 || cell_h <= 0)
    return {};
  return {screen.x + col * cell_w, screen.y + row * cell_h, cell_w - t_.gap, cell_h - t_.gap};
}

Ui::Rect Ui::window_title_rect(int width, int height, std::size_t index) const {
  const auto cell = window_cell_rect(width, height, index);
  if (cell.w <= 0)
    return {};
  return {cell.x, cell.y, cell.w, kWindowTitleH};
}

std::size_t Ui::window_at(int width, int height, int px, int py) const {
  // Reverse order so a later cell drawn over an earlier one wins the hit, matching paint order.
  for (std::size_t i = SessionState::kLegacyWindowCells; i-- > 0;) {
    if (window_cell_rect(width, height, i).contains(px, py))
      return i;
  }
  return SessionState::kNoWindow;
}

std::size_t Ui::window_type_count() { return 58; }

const char* Ui::window_type_name(std::size_t index) {
  switch (index) {
  case 0: return "Empty";
  case 1: return "Fixture Sheet";
  case 2: return "Channel Sheet";
  case 3: return "Cue Sheet";
  case 4: return "Playback";
  case 5: return "Setup";
  case 6: return "Patch";
  case 7: return "DMX";
  case 8: return "Network";
  // A8: the three separate playback windows. Listed here as well because this function maps a
  // window type INDEX to a name, and a missing entry returns nullptr -- which then lands in
  // `std::string + const char*` and crashes. That is exactly what happened when these types were
  // added: the window-title code appended a null pointer and the process died on open.
  case 9: return "Playback Big";
  case 10: return "Playback Small";
  case 11: return "Action Buttons";
  // A pool window. Without this entry the name function returns nullptr and the window-title code
  // appends it to a std::string -- the same crash that happened when the playback types were added.
  case 12: return "Pool";
  case 13: return "Stage View";
  case 14: return "Command Line Feedback";
  case 15: return "Unsupported imported window";
  case 16: return "View Pool";
  case 17: return "Sequence Content";
  case 18: return "Sequence Tracking";
  case 19: return "Info";
  case 20: return "Clock";
  case 21: return "Running Playbacks";
  case 22: return "Running Effects";
  case 23: return "Sequence Info";
  case 24: return "Layout Pool";
  case 25: return "Layout View";
  case 26: return "Color Picker";
  case 27: return "Command Section";
  case 28: return "Command Wing Bar";
  case 29: return "Encoder Bar";
  case 30: return "Desk Status";
  case 31: return "System Monitor";
  case 32: return "Message Center";
  case 33: return "Performance";
  case 34: return "Pages Exec";
  case 35: return "Universes";
  case 36: return "Smart";
  case 37: return "Help";
  case 38: return "Camera Pool";
  case 39: return "Forms";
  case 40: return "Filters";
  case 41: return "Masks";
  case 42: return "Worlds";
  case 43: return "MAtricks";
  case 44: return "Command Filter";
  case 45: return "Timecode Pool";
  case 46: return "Timecode Slots Pool";
  case 47: return "Timecode View";
  case 48: return "RDM";
  case 49: return "Network Dimmer";
  case 50: return "Sound Input";
  case 51: return "Plugins";
  case 52: return "Agenda";
  case 53: return "CITP Video Viewer";
  case 54: return "VPU Pixel Mapper View";
  case 55: return "Masters";
  case 56: return "Images";
  case 57: return "Pages Channel";
  default: return nullptr;
  }
}

bool Ui::window_type_from_name(const std::string& name, SessionState::WindowType& out) {
  // Case-insensitive and space-insensitive: a user typing `windows 1 dmx` and one clicking the
  // menu must reach the same type. Returns false for an unknown name rather than defaulting to
  // Empty, because silently blanking a window is the kind of "success" this project refuses.
  std::string key;
  for (char c : name) {
    if (c == ' ' || c == '_' || c == '-')
      continue;
    key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if (key == "empty" || key == "none" || key == "off") { out = SessionState::WindowType::Empty; return true; }
  if (key == "fixturesheet" || key == "fixture" || key == "fixtures") { out = SessionState::WindowType::FixtureSheet; return true; }
  if (key == "channelsheet" || key == "channel" || key == "channels") { out = SessionState::WindowType::ChannelSheet; return true; }
  if (key == "cuesheet" || key == "cue" || key == "cues") { out = SessionState::WindowType::CueSheet; return true; }
  if(key=="sequenceexecutor"||key=="sequenceexecutorsheet"){out=SessionState::WindowType::CueSheet;return true;}
  if(key=="sequencecontent"||key=="sequencecontentsheet"){out=SessionState::WindowType::SequenceContent;return true;}
  if(key=="sequencetracking"||key=="sequencetrackingsheet"){out=SessionState::WindowType::SequenceTracking;return true;}
  if(key=="clock"){out=SessionState::WindowType::Clock;return true;}
  if(key=="runningplaybacks"){out=SessionState::WindowType::RunningPlaybacks;return true;}
  if(key=="runningeffects"){out=SessionState::WindowType::RunningEffects;return true;}
  if(key=="layoutpool"){out=SessionState::WindowType::LayoutPool;return true;}
  if(key=="layoutview"){out=SessionState::WindowType::LayoutView;return true;}
  if(key=="commandsection"||key=="cmdsection"){out=SessionState::WindowType::CommandSection;return true;}
  if(key=="commandwingbar"||key=="cmdwingbar"){out=SessionState::WindowType::CommandWingBar;return true;}
  if(key=="encoderbar"){out=SessionState::WindowType::EncoderBar;return true;}
  if(key=="deskstatus"){out=SessionState::WindowType::DeskStatus;return true;}
  if(key=="systemmonitor"){out=SessionState::WindowType::SystemMonitor;return true;}
  if(key=="messagecenter"){out=SessionState::WindowType::MessageCenter;return true;}
  if(key=="performance"){out=SessionState::WindowType::Performance;return true;}
  if(key=="pagesexec"||key=="execpages"||key=="executorpages"||key=="pagepool"){out=SessionState::WindowType::PagesExec;return true;}
  if(key=="universes"||key=="universepool"){out=SessionState::WindowType::Universes;return true;}
  if(key=="smart"||key=="smartview"){out=SessionState::WindowType::Smart;return true;}
  if(key=="help"||key=="helpwindow"){out=SessionState::WindowType::Help;return true;}
  if(key=="camerapool"||key=="cameras"){out=SessionState::WindowType::CameraPool;return true;}
  if(key=="forms"||key=="formpool"){out=SessionState::WindowType::FormPool;return true;}
  if(key=="filters"||key=="filterpool"){out=SessionState::WindowType::FilterPool;return true;}
  if(key=="masks"||key=="maskpool"){out=SessionState::WindowType::MaskPool;return true;}
  if(key=="worlds"||key=="worldpool"){out=SessionState::WindowType::WorldPool;return true;}
  if(key=="matricks"||key=="matrickspool"){out=SessionState::WindowType::MatricksPool;return true;}
  if(key=="commandfilter"){out=SessionState::WindowType::CommandFilter;return true;}
  if(key=="timecodepool"||key=="timecodes"){out=SessionState::WindowType::TimecodePool;return true;}
  if(key=="timecodeslots"||key=="timecodeslotspool"){out=SessionState::WindowType::TimecodeSlots;return true;}
  if(key=="timecodeview"||key=="timecodetimeline"){out=SessionState::WindowType::TimecodeView;return true;}
  if(key=="rdm"){out=SessionState::WindowType::Rdm;return true;}
  if(key=="networkdimmer"){out=SessionState::WindowType::NetworkDimmer;return true;}
  if(key=="soundinput"){out=SessionState::WindowType::SoundInput;return true;}
  if(key=="plugins"){out=SessionState::WindowType::PluginPool;return true;}
  if(key=="agenda"){out=SessionState::WindowType::Agenda;return true;}
  if(key=="citpvideoviewer"){out=SessionState::WindowType::CitpViewer;return true;}
  if(key=="vpupixelmapperview"){out=SessionState::WindowType::PixelMapper;return true;}
  if(key=="masters"){out=SessionState::WindowType::Masters;return true;}
  if(key=="images"){out=SessionState::WindowType::ImagePool;return true;}
  if(key=="pageschannel"){out=SessionState::WindowType::ChannelPages;return true;}
  if(key=="rdmsheet"){out=SessionState::WindowType::Rdm;return true;}
  if(key=="madimmernetwork"){out=SessionState::WindowType::NetworkDimmer;return true;}
  if(key=="pluginpool"){out=SessionState::WindowType::PluginPool;return true;}
  if(key=="citpviewer"){out=SessionState::WindowType::CitpViewer;return true;}
  if(key=="pixelmapper"||key=="pixelmapperview"){out=SessionState::WindowType::PixelMapper;return true;}
  if(key=="imagepool"){out=SessionState::WindowType::ImagePool;return true;}
  if(key=="channelpages"||key=="channelpagepool"){out=SessionState::WindowType::ChannelPages;return true;}

  if(key=="colorpicker"){out=SessionState::WindowType::ColorPicker;return true;}
  if(key=="sequenceinfo"){out=SessionState::WindowType::SequenceInfo;return true;}
  if(key=="info"||key=="infowindow"){out=SessionState::WindowType::Info;return true;}
  if (key == "playback" || key == "executor" || key == "executors") { out = SessionState::WindowType::Playback; return true; }
  if (key == "setup") { out = SessionState::WindowType::Setup; return true; }
  if (key == "patch") { out = SessionState::WindowType::Patch; return true; }
  if (key == "dmx" || key == "dmxmonitor") { out = SessionState::WindowType::Dmx; return true; }
  if (key == "viewpool" || key == "views") { out=SessionState::WindowType::ViewPool; return true; }
  if (key == "network") { out = SessionState::WindowType::Network; return true; }
  PoolKind variant;
  if(pool_kind_from_name(key,variant)&&is_grid_pool(variant)){out=SessionState::WindowType::Pool;return true;}
  // §B4: each OBJECT KIND has its own pool window, and the spec forbids implementing them as one
  // common set of Go buttons. `Window 1 Group` must therefore resolve to a Pool window; WHICH pool is
  // the kind, which main.cpp sets from the same word. Keeping these as type names rather than a
  // separate verb means the existing screen-config path carries them.
  if (key == "pool" || key == "pools" || key == "group" || key == "groups" || key == "macro" ||
      key == "macros" || key == "effect" || key == "effects" || key == "timer" ||
      key == "timers" || key == "preset" || key == "presets" || key == "sequence" ||
      key == "sequences" ||
      // `fixture` alone resolves to FixtureSheet further up, which is the desk's own meaning for that
      // word. That left the FIXTURE POOL unreachable by name -- there was no spelling of it at all.
      // A distinct compound word gives the pool a name without stealing `fixture` from the sheet.
      key == "fixturepool" || key == "fixturepools") {
    out = SessionState::WindowType::Pool;
    return true;
  }
  // A8: the three separate playback windows, reachable by name. No generic "playbackbig/small"
  // collapse into Playback -- they are distinct types and each keeps its own settings.
  if (key == "playbackbig") { out = SessionState::WindowType::PlaybackBig; return true; }
  if (key == "playbacksmall") { out = SessionState::WindowType::PlaybackSmall; return true; }
  if (key == "actionbuttons" || key == "actionbutton") { out = SessionState::WindowType::ActionButtons; return true; }
  if (key == "pool" || key == "pools") { out = SessionState::WindowType::Pool; return true; }
  // FIX-15: Stage View is now a REAL window type backed by real geometry.
  //
  // The previous refusal here said class 57 "carries no coordinates" -- that was measured wrongly.
  // Dumping class-57 payloads shows a float triple at +96/+100/+104 holding ordinary scene metres,
  // e.g. "Relaxing M 1" at (1.210, 4.127, 0.000). load_stage_geometry() reads them; the renderer
  // draws them. No wireframe is invented: an item with no readable triple is skipped rather than
  // placed at the origin.
  if (key=="commandfeedback"||key=="commandlinefeedback"||key=="commandline") { out=SessionState::WindowType::CommandFeedback; return true; }
  if (key == "stage" || key == "stageview") { out = SessionState::WindowType::StageView; return true; }
  return false;
}

const char* Ui::window_type_refusal(const std::string& name) {
  // A window type that EXISTS on the desk but that this port cannot draw must say WHY, rather than
  // answering "unknown type" -- which tells the operator they typed something that is not there.
  // Each entry below is a measured absence, not a guess.
  std::string key;
  for (char c : name) {
    if (c == ' ' || c == '_' || c == '-')
      continue;
    key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if(key=="pageschannel"||key=="channelpages")return "Channel page collection semantics not verified";
  // FIX-15 no longer refuses Stage View: the coordinates exist and the window draws them.
  return nullptr;
}

int Ui::content_bottom(int height) const {
  // The lowest y a panel may use. The order bottom-up is status bar, hard keys, command
  // row, keypad -- so the keypad, not the command row, is what panels must stop above.
  // Five places repeated `height - status - command_bar - gap`, which predates every strip,
  // so the left pool, the programmer panel and the viewport were drawn UNDER the keypad and
  // the keys. Deriving from the first keypad row means a strip added later moves the panels
  // with it instead of silently covering them.
  const int y = kNumpadCount == 0 ? command_line(0, height).y - t_.gap
                                 : numpad_key_rect(0, height, 0).y - t_.gap;
  // A window can be dragged shorter than its own strips. Measured at 40x5 this returned -271, and
  // every panel that derives its top from it then computed coordinates off the top of the surface
  // -- several hundred pixels of arithmetic on values that cannot exist. Zero is the honest
  // answer: there is no content area. Negative is a number a caller will use.
  return y > 0 ? y : 0;
}

std::size_t Ui::encoder_count() { return kEncoderCount; }

const char* Ui::encoder_attribute(std::size_t index) {
  return index < kEncoderCount ? kEncoderAttributes[index] : nullptr;
}

Ui::Rect Ui::encoder_rect(int width, int height, std::size_t index, int side) const {
  if (index >= kEncoderCount)
    return {};
  // A strip of attribute blocks, each a "-" and a "+" pair. side -1 is the down button,
  // +1 the up button, and 0 returns the whole block (used by drawing the label).
  const int total = width - kNumpadW;
  if (total < static_cast<int>(kEncoderCount) * kEncoderMinW)
    return {};
  const int bw = total / static_cast<int>(kEncoderCount);
  const int i = static_cast<int>(index);
  const int bx = i * bw;
  const int y = content_bottom(height) - kEncoderH;
  if (side == 0)
    return {bx, y, bw, kEncoderH};
  // Two halves: the left decrements, the right increments. Same width, so a finger cannot
  // drift from one into the other across a boundary that was only painted.
  const int half = bw / 2;
  return side < 0 ? Rect{bx, y + 12, half, kEncoderH - 12}
                  : Rect{bx + half, y + 12, bw - half, kEncoderH - 12};
}

void Ui::encoders(Surface& s, int width, int height) const {
  for (std::size_t i = 0; i < kEncoderCount; ++i) {
    const auto block = encoder_rect(width, height, i, 0);
    if (block.w <= 0 || block.h <= 0)
      continue;
    s.fill_rect(block.x, block.y, block.w, block.h, t_.panel_dark);
    s.frame_rect(block.x, block.y, block.w, block.h, t_.panel);
    // The attribute name above its two buttons: an encoder whose meaning is not written on
    // it is a knob with no label, which is how a port becomes a puzzle.
    s.text_centered(block.x, block.y + 2, block.w, kEncoderAttributes[i], t_.accent, 1);
    for (const int side : {-1, 1}) {
      const auto r = encoder_rect(width, height, i, side);
      if (r.w <= 0 || r.h <= 0)
        continue;
      s.fill_rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2, t_.panel);
      s.text_centered(r.x, r.y + (r.h - 7) / 2, r.w, side < 0 ? "-" : "+", t_.text, 1);
    }
  }
}

std::size_t Ui::function_key_count() { return kFunctionKeyCount; }

// Which table the key comes from. Both layers have the same length and the same SHIFT key
// in the last cell, so the strip geometry does not move when the layer changes -- a key
// that jumped to a different rectangle on shift would be a mis-click waiting to happen.
const FunctionKey* function_key_entry(std::size_t index, bool shift) {
  if (index >= kFunctionKeyCount)
    return nullptr;
  return shift ? &kShiftFunctionKeys[index] : &kFunctionKeys[index];
}

const char* Ui::function_key_label(std::size_t index, bool shift) {
  const FunctionKey* k = function_key_entry(index, shift);
  return k != nullptr ? k->label : nullptr;
}

const char* Ui::function_key_command(std::size_t index, bool shift) {
  // Null rather than a default, so an out-of-range click is refused instead of sending
  // whatever happens to be first.
  const FunctionKey* k = function_key_entry(index, shift);
  return k != nullptr ? k->command : nullptr;
}

bool Ui::function_key_needs_object(std::size_t index, bool shift) {
  const FunctionKey* k = function_key_entry(index, shift);
  return k != nullptr && k->needs_object;
}

bool Ui::function_key_is_shift(std::size_t index) { return index + 1 == kFunctionKeyCount; }
Ui::Rect Ui::function_key_rect(int width, int height, std::size_t index) const {
  if (index >= kFunctionKeyCount)
    return {};
  // Equal shares across the full width, with the remainder spread so the last key is not
  // visibly narrower than the rest.
  const int total = static_cast<int>(kFunctionKeyCount);
  const int base = width / total;
  const int extra = width - base * total;
  const int i = static_cast<int>(index);
  const int x = i * base + std::min(i, extra);
  const int w = base + (i < extra ? 1 : 0);
  const int y = height - t_.status_bar - t_.command_bar - kFunctionKeyStripH;
  return {x, y, w, kFunctionKeyStripH};
}

std::size_t Ui::numpad_key_count() { return kNumpadCount; }

const char* Ui::numpad_key_label(std::size_t index) {
  return index < kNumpadCount ? kNumpadKeys[index] : nullptr;
}

Ui::Rect Ui::numpad_key_rect(int width, int height, std::size_t index) const {
  if (index >= kNumpadCount)
    return {};
  // Fixed-width keys anchored at the right edge, at the desk's 3x4 shape. Full-width
  // sharing was tried first and the keys were 213 px wide -- a keypad that wide is a
  // ruler, not a keypad, and "At" landed where a digit belongs.
  const int col = static_cast<int>(index) % kNumpadCols;
  const int row = static_cast<int>(index) / kNumpadCols;
  const int x = width - kNumpadW + col * kNumpadKeyW;
  const int w = kNumpadKeyW;
  // Directly ABOVE the command row, which it types into. Deriving the top from
  // command_line() instead of repeating the same subtraction is the point: the first
  // version subtracted kBottomStackH here too, so the keypad was drawn on top of the text
  // field and a click there hit whichever region the handler tested first.
  const int y = command_line(width, height).y - kNumpadStripH + row * kNumpadKeyH;
  return {x, y, w, kNumpadKeyH};
}

void Ui::numpad(Surface& s, int width, int height, const SessionState& session) const {
  for (std::size_t i = 0; i < kNumpadCount; ++i) {
    const auto r = numpad_key_rect(width, height, i);
    if (r.w <= 0 || r.h <= 0)
      continue;
    const bool pressed = session.pressed_numpad_key == i;
    // Measured: on a real desk the keypad is DARK with a thin orange-grey outline, not a grid of
    // filled grey tiles. rgb(48,48,48) is 0.71% of the original frame and was 9.7% of this port
    // because every key was filled with it. A key is a hole you press, so the body is black.
    s.fill_rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2, pressed ? t_.accent : t_.well);
    s.frame_rect(r.x, r.y, r.w, r.h, pressed ? t_.accent : t_.accent_dim);
    // Centred, because a keypad is read by position and a left-aligned digit in a wide
    // cell makes the columns look ragged.
    const char* label = kNumpadKeys[i];
    const int tw = s.text_width(label, 1);
    s.text(r.x + (r.w - tw) / 2, r.y + (r.h - 7) / 2, label,
           pressed ? t_.well : t_.text, 1);
  }
}

void Ui::function_keys(Surface& s, int width, int height,
                       const SessionState& session) const {
  // Buttons are drawn from the same rects the mouse handler tests, so the two cannot
  // drift and a key can never be pressed where nothing was painted.
  for (std::size_t i = 0; i < kFunctionKeyCount; ++i) {
    const auto r = function_key_rect(width, height, i);
    if (r.w <= 0 || r.h <= 0)
      continue;
    const bool pressed = session.pressed_function_key == i;
    const bool is_shift = function_key_is_shift(i);
    // SHIFT lights while the second layer is active, and that is the only way an operator
    // can tell which layer they are about to press into. A silent layer change means
    // pressing "GOTO" and getting "CLEAR".
    const bool lit = pressed || (is_shift && session.shift_layer);
    s.fill_rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2, lit ? t_.accent : t_.well);
    s.frame_rect(r.x, r.y, r.w, r.h, lit ? t_.accent : t_.accent_dim);
    s.text_centered(r.x, r.y + (r.h - 7) / 2, r.w,
                    function_key_label(i, session.shift_layer),
                    lit ? t_.well : t_.text, 1);
  }
}

void Ui::title_bar(Surface& s, const ShowSummary& show) const {
  s.fill_rect(0, 0, s.width(), t_.title_bar, t_.panel_dark);
  s.fill_rect(0, t_.title_bar - 1, s.width(), 1, t_.accent_dark);

  // grandMA2 puts the application name left, show name centred.
  s.text(8, (t_.title_bar - 7) / 2, "GRANDMA2 ONPC", t_.accent, 1);
  const std::string label = show.show_name.empty() ? "NO SHOW" : show.show_name;
  s.text_centered(0, (t_.title_bar - 7) / 2, s.width(), label, t_.text, 1);
  s.text(s.width() - 90, (t_.title_bar - 7) / 2, show.version, t_.text_dim, 1);
}

void Ui::status_bar(Surface& s, int width, int height, const ShowSummary& show,
                    const Browser& browser, const SessionState& session) const {
  const int y = height - t_.status_bar;
  s.fill_rect(0, y, width, t_.status_bar, t_.panel_dark);
  s.fill_rect(0, y, width, 1, t_.panel);
  // The status line must not claim there is no output once there is one: an
  // earlier version said "NO DMX OUTPUT" unconditionally, which was false as soon
  // as output was wired up. It then said "ART-NET" even under sACN, which was the
  // same kind of lie in a smaller font.
  const bool has_console = session.console != nullptr;
  const bool live = has_console && session.console->frames_sent() > 0;
  const std::string proto = session.protocol == nullptr ? "DMX" : session.protocol;
  const std::string scope = !has_console
                                ? "SHOW DATA ONLY  --  READ ONLY"
                                : (live ? proto + " OUTPUT LIVE"
                                        : proto + " ARMED  --  WAITING FOR GO");
  s.text(8, y + (t_.status_bar - 7) / 2, scope.c_str(), live ? t_.accent : t_.text_dim, 1);

  std::string stats = std::to_string(browser.cue_count()) + " CUES  " +
                      std::to_string(browser.sequence_count()) + " SEQS  " +
                      std::to_string(show.objects) + " ROOTS";
  // The patch is a setup fact a user checks constantly, so at least its size is
  // visible instead of being hidden behind a command the user has to remember.
  if (has_console)
    stats += "  " + std::to_string(session.console->patch().size()) + " PATCHED";
  if (session.programmer != nullptr && !session.programmer->selection().empty()) {
    stats += "  SEL ";
    const auto& sel = session.programmer->selection();
    stats += std::to_string(sel.size()) + "F";
  }
  if (!browser.filter().empty())
    stats += "  [" + browser.filter() + "]";
  // Highlight is a mode that silently changes what the rig shows, so it must be
  // visible. Otherwise an operator can leave the desk in highlight and spend a long
  // time wondering why the plot is dark.
  if (has_console && session.console->highlight_on())
    stats += "  HIGHLIGHT";
  if (has_console && session.console->solo_on())
    stats += "  SOLO";
  // Received frames are a fact a user checks when a rig looks dead: "IN 0" means no
  // source is talking, "IN 812" means something is talking and the problem is
  // elsewhere. Counting only accepted frames keeps garbage from looking like input.
  if (session.input != nullptr) {
    stats += "  IN " + std::to_string(session.input->frames_received());
    if (session.input->frames_rejected() > 0)
      stats += " (" + std::to_string(session.input->frames_rejected()) + " BAD)";
  }
  s.text(width - Surface::text_width(stats, 1) - 8, y + (t_.status_bar - 7) / 2, stats,
         t_.text_dim, 1);
}
// Rows the viewport can hold. Derived from the browser pane height exactly as
// render() passes it to cue_browser(), so the count and the drawing cannot
// disagree about the last row (that mismatch made the selection band vanish
// when the selection was the final row).
int Ui::browser_rows(int width, int height) const {
  (void)width;
  const int top = t_.title_bar + t_.gap;
  const int bottom = content_bottom(height);
  const int detail_h = kCueDetailHeight + t_.gap; // reserved for cue_detail()
  const int pane_h = bottom - top - 12 - detail_h;
  const int available = pane_h - 16;    // title line
  return available > 0 ? available / kBrowserRowHeight : 0;
}

void Ui::cue_browser(Surface& s, int x, int y, int w, const Browser& browser) const {
  const auto& rows = browser.rows();
  s.text(x, y, "SEQUENCES / CUES", t_.accent, 1);
  int row_y = y + 16;

  if (rows.empty()) {
    // An empty show and an over-restrictive filter need different actions from
    // the user, so they must not look the same.
    s.text(x, row_y,
           browser.filter().empty() ? "NO CUES IN THIS SHOW" : "NO MATCH FOR FILTER",
           t_.text_muted, 1);
    return;
  }

  const auto rows_fit = static_cast<std::size_t>(browser_rows(s.width(), s.height()));
  const std::size_t first = browser.scroll();
  for (std::size_t i = first; i < rows.size() && i < first + rows_fit; ++i) {
    const auto& r = rows[i];
    const bool sel = i == browser.selection();
    if (sel)
      s.fill_rect(x - 4, row_y - 2, w + 8, kBrowserRowHeight, t_.accent_dark);

    const std::uint32_t colour =
        sel ? t_.well : (r.is_sequence ? t_.accent : t_.text_dim);
    const int indent = r.indent * 14;
    s.text(x + indent, row_y + 3, r.key, colour, 1);
    s.text(x + indent + 4 + Surface::text_width(r.key, 1), row_y + 3, r.label, colour, 1);
    row_y += kBrowserRowHeight;
  }
}

void Ui::cue_detail(Surface& s, int x, int y, int w, const Browser& browser) const {
  const gma2::CueEntry* cue = browser.selected_cue();
  if (cue == nullptr)
    return; // a sequence header is selected: no cue facts to state

  s.fill_rect(x, y, w, kCueDetailHeight, t_.well);
  s.frame_rect(x, y, w, kCueDetailHeight, t_.frame);

  int ty = y + 6;
  s.text(x + 6, ty, "CUE", t_.accent, 1);
  const std::string name = cue->name ? *cue->name : "<no stored name>";
  s.text(x + 6 + Surface::text_width("CUE ", 1) + 6, ty, name, t_.text, 1);
  ty += 14;

  // Structural facts come from record boundaries and proven child decoding.
  char facts[160];
  std::snprintf(facts, sizeof facts, "body %zu B   parts %zu   children %zu",
                cue->body_size, cue->part_count, cue->child_count);
  s.text(x + 6, ty, facts, t_.text_dim, 1);
  ty += 14;

  // Timings, read from the cue part at offsets proven against a show whose cue
  // carries fade 2.5 / delay 1.0. "--" means not set (the -1.0 sentinel),
  // which is different from a stored zero.
  if (cue->timing.recovered) {
    const std::string line = "fade " + fmt_time(cue->timing.in_fade) + "   delay " +
                             fmt_time(cue->timing.in_delay);
    s.text(x + 6, ty, line, t_.text, 1);
  } else {
    // A part of a different shape cannot be read at these offsets, so say so
    // rather than printing numbers taken from the wrong bytes.
    s.text(x + 6, ty, "timings: part layout not recognised for this cue",
           t_.text_muted, 1);
  }
}


void Ui::pool(Surface& s, int x, int y, int w, int h, const std::string& title,
              const std::vector<PoolItem>& items) const {
  // Measured on a real onPC: a pool's body is black and its header is a solid orange bar. The port
  // filled the whole block with (40,40,40), which made the left column read as a grey sidebar --
  // that single colour was 34% of the frame against 0.14% on the real desk.
  s.fill_rect(x, y, w, h, t_.well);
  s.frame_rect(x, y, w, h, t_.frame);
  // Header of a pool is the orange accent bar.
  s.fill_rect(x + 1, y + 1, w - 2, 15, t_.accent_dark);
  s.text(x + 5, y + 5, title, t_.well, 1);

  int row_y = y + 18;
  const int row_h = 15;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (row_y + row_h > y + h)
      break;
    const auto& it = items[i];
    const bool even = (i % 2) == 0;
    // Alternating rows are (26,26,26) and black, not two greys: a list on a dark desk is read by
    // the text, and a block of grey behind it competes with the values.
    s.fill_rect(x + 1, row_y, w - 2, row_h, even ? t_.background : t_.well);
    const std::string line = it.number + " " + it.name;
    s.text(x + 5, row_y + 4, line, it.active ? t_.accent : t_.text_dim, 1);
    row_y += row_h;
  }
}
// The monitor draws DMX bytes, not percentages. The grid is fixed: every channel
// keeps a permanent cell, including dark ones. Skipping dark rows made the layout
// move as levels changed, so a channel could not be found or clicked reliably;
// grandMA's own DMX view also keeps a stable grid.
static Ui::Rect dmx_cell_rect_at(int mx, int my, int mw, int mh, int channel, int columns,
                                 int font_h, int row_offset);

// §A2/A3 Display Symbol Feature (official key_of_sheet_options_display): "Each feature of the
// fixtures can have a small symbol displaying a graphic representations of the features value ...
// dimmer value is represented by a dimmer bar. The position values are represented by vertical and
// horizontal line intersecting. Gobos are displaying a small image of the gobo. Colors are displayed
// as small squares displaying the colors next to each color feature." Drawn only from the real
// staged percentage (a fixture with nothing staged draws nothing rather than inventing a level).
static void draw_feature_glyph(Surface& s, const Theme& t, const std::string& feature, int x, int y,
                               int size, double percent, bool staged) {
  if (!staged || size < 5)
    return;
  const int pct = static_cast<int>((percent < 0.0 ? 0.0 : percent > 100.0 ? 100.0 : percent));
  if (feature == "Position") {
    // vertical and horizontal line intersecting: a cross centred in the cell
    const int cx = x + size / 2;
    const int cy = y + size / 2;
    s.fill_rect(cx, y, 1, size, t.accent);
    s.fill_rect(x, cy, size, 1, t.accent);
  } else if (feature == "Gob01" || feature == "Gob02" || feature == "Gob03") {
    // small image of the gobo: a framed square
    s.frame_rect(x, y, size, size, t.accent);
  } else if (feature == "Color1" || feature == "MixColor") {
    // small squares displaying the colours: a filled swatch whose fill follows the staged value
    s.frame_rect(x, y, size, size, t.text_dim);
    const int fill = (size - 2) * pct / 100;
    if (fill > 0)
      s.fill_rect(x + 1, y + 1, fill, size - 2, t.accent);
  } else {
    // dimmer bar and every other feature: a vertical bar proportional to the staged value
    s.frame_rect(x, y, size, size, t.text_dim);
    const int fill = (size - 2) * pct / 100;
    if (fill > 0)
      s.fill_rect(x + 1, y + 1 + (size - 2 - fill), size - 2, fill, t.accent);
  }
}

void Ui::dmx_monitor(Surface& s, int x, int y, int w, int h,
                     const SessionState& session, int row_offset) const {
  if (session.console == nullptr)
    return;
  const auto frame = session.console->dmx_frame(session.universe);

  s.fill_rect(x, y, w, h, t_.well);
  s.frame_rect(x, y, w, h, t_.frame);
  s.fill_rect(x + 1, y + 1, w - 2, 15, t_.accent_dark);
  // The header names the universe actually shown, so the view cannot be mistaken
  // for universe 1 while it is drawing another one.
  s.text(x + 5, y + 5,
         "DMX OUTPUT  UNIVERSE " + std::to_string(session.universe), t_.well, 1);
  // Universe buttons live in the header, next to the number they change. Drawn through the SAME
  // window-relative geometry the click handler uses, so the button that is painted is the button
  // that answers.
  const Rect body{x, y, w, h};
  for (const int delta : {-1, 1}) {
    const auto br = universe_button_rect_in(body, delta);
    s.fill_rect(br.x, br.y, br.w, br.h, t_.panel);
    s.text_centered(br.x, br.y + 1, br.w, delta < 0 ? "-" : "+", t_.well, 1);
  }

  // Keep universe navigation available even when the current grid is filtered.
  const bool has_selection = session.programmer && !session.programmer->selection().empty();
  const bool universe_has_selection = session.programmer &&
      dmx_universe_has_selection(session.console->patch(), *session.programmer, session.universe);
  if (!dmx_universe_visible(session.dmx_only_selected, has_selection, universe_has_selection)) {
    s.text(x + 6, y + 24, "no selected address in this universe", t_.text_dim, 1);
    return;
  }

  int lit = 0;
  const auto grid = gma2port::dmx_grid_metrics(w, h, session.dmx_columns, session.sheet_font_size);
  const int first_ch = std::max(0, row_offset) * std::max(1, grid.cols) + 1;
  for (int ch = first_ch; ch <= 512; ++ch) {
    const auto cell =
        dmx_cell_rect_at(x, y, w, h, ch, session.dmx_columns, session.sheet_font_size, row_offset);
    if (cell.w == 0)
      break;
    const auto idx = static_cast<std::size_t>(ch - 1);
    const int value = idx < frame.size() ? static_cast<int>(frame[idx]) : 0;
    const auto metadata = dmx_cell_metadata(session.console->patch(), session.programmer,
                                            session.universe, ch);
    std::string text = dmx_cell_text(session.dmx_additional, session.universe, ch, value,
                                    metadata, session.dmx_readout_absolute, session.readout);
    const bool prog_colour = dmx_cell_uses_programmer_colour(session.dmx_programmer_colors,
                                                              metadata.programmer_owns);
    const int glyph_scale = (value != 0 || prog_colour) && session.sheet_font_size >= 18 ? 2 : 1;
    // Metadata can be wider than the existing one-line cell. Keep it within
    // that cell; a future two-line fixture heading layout is a separate task.
    if (session.dmx_additional == DmxAdditional::Ids ||
        session.dmx_additional == DmxAdditional::Attributes)
      while (!text.empty() && Surface::text_width(text, glyph_scale) > cell.w)
        text.pop_back();
    s.text(cell.x, cell.y, text,
           prog_colour ? t_.tab_green_lit : (value != 0 ? t_.accent : t_.text_dim), glyph_scale);
    if (value != 0)
      ++lit;
  }
  if (lit == 0 && row_offset == 0)
    s.text(x + 5, y + 18, "all channels at zero", t_.text_dim, 1);
}

// Patch table: one row per patched fixture, as a desk shows it.
//
// A wall of DMX channel numbers answers "what is on channel 217". A patcher asks the other
// question: "which fixture is 217, what type is it, and what else is in this universe". That
// needs columns, and it is the reason Setup on a real console is a table.
namespace {
constexpr int kPatchHeaderH = 16;
constexpr int kPatchRowH = 13;
} // namespace

void Ui::patch_table(Surface& s, int x, int y, int w, int h,
                     const SessionState& session) const {
  // Black body with the orange header, matching the real desk. This table is the one thing an
  // operator checks before anything else, and on the original it is white text on black, not grey
  // on grey.
  s.fill_rect(x, y, w, h, t_.well);
  s.frame_rect(x, y, w, h, t_.frame);
  s.fill_rect(x + 1, y + 1, w - 2, kPatchHeaderH - 1, t_.accent_dark);
  s.text(x + 5, y + 5, "PATCH", t_.well, 1);
  if (session.console == nullptr) {
    s.text(x + 5, y + kPatchHeaderH + 4, "no console", t_.text_dim, 1);
    return;
  }
  const auto& entries = session.console->patch().entries();
  // §A6: the Patch interface is not a plain sheet. It puts LAYERS on the left, the active layer's
  // fixtures on the right, and a context bar along the bottom. The bar is drawn from the same
  // patch_bar_rect() the click handler hit-tests, so a press cannot land on a box nobody drew.
  const int bar_h = gma2port::kPatchBarHeight;
  const int bar_y = y + h - bar_h - 2;
  const int lay_w = gma2port::patch_layer_layout(x, y + kPatchHeaderH, w, h - kPatchHeaderH - bar_h - 2).w;
  const gma2port::PatchLayerLayout lay =
      gma2port::patch_layer_layout(x, y + kPatchHeaderH, w, h - kPatchHeaderH - bar_h - 2);

  // ---- Layers column ---------------------------------------------------------------------
  s.fill_rect(x + 1, y + kPatchHeaderH, lay_w - 1, bar_y - y - kPatchHeaderH - 1, t_.background);
  s.text(x + 4, y + kPatchHeaderH + 5, "LAYERS", t_.text_dim, 1);
  const int max_layers = std::max(0, (bar_y - y - kPatchHeaderH - 22) / lay.row_h);
  const std::size_t layer_total = session.patch_layers.layers.size();
  for (int i = 0; i < max_layers && static_cast<std::size_t>(i) < layer_total; ++i) {
    const int ry = y + kPatchHeaderH + 20 + i * lay.row_h;
    const bool is_active = static_cast<std::size_t>(i) == session.patch_layers.active;
    if (is_active)
      s.fill_rect(x + 2, ry - 1, lay_w - 4, lay.row_h, t_.accent_dark);
    const auto& layer = session.patch_layers.layers[static_cast<std::size_t>(i)];
    s.text(x + 5, ry, layer.name,
           is_active ? t_.well : t_.text, 1);
    s.text(x + lay_w - 22, ry, std::to_string(layer.fixtures.size()),
           is_active ? t_.well : t_.text_dim, 1);
  }
  s.frame_rect(x + 1, y + kPatchHeaderH, lay_w, bar_y - y - kPatchHeaderH - 1, t_.frame);

  // Right of the layers: the fixtures of the ACTIVE layer only. Showing every patched fixture here
  // would make the Layers column decorative -- its whole job is to filter this table.
  const int tx = x + lay_w + 1;
  const int tw = w - lay_w - 2;

  if (entries.empty()) {
    // An honest empty state: a table that draws nothing reads as a drawing fault.
    s.text(tx + 5, y + kPatchHeaderH + 4, "no fixtures patched", t_.text_dim, 1);
  } else {
  // Column widths are fractions of the panel so the table follows the window instead of
  // assuming 1280 pixels.
  const int c_fixture = tx + 4;
  const int c_channel = tx + tw * 11 / 100;
  const int c_type = tx + tw * 22 / 100;
  const int c_univ = tx + tw * 62 / 100;
  const int c_addr = tx + tw * 78 / 100;
  s.text(c_fixture, y + 5, "FixID", t_.well, 1);
  s.text(c_channel, y + 5, "ChID", t_.well, 1);
  s.text(c_type, y + 5, "TYPE", t_.well, 1);
  s.text(c_univ, y + 5, "UNIV", t_.well, 1);
  s.text(c_addr, y + 5, "ADDR", t_.well, 1);

  // The active layer's members, looked up in the patch table. A fixture id in a layer that the patch
  // does not carry is skipped rather than drawn as a row of zeroes.
  std::vector<const gma2port::PatchEntry*> visible;
  const auto& members = session.patch_layers.layers.empty()
                            ? std::vector<int>{}
                            : session.patch_layers.layers[session.patch_layers.active].fixtures;
  for (const int fnum : members) {
    for (const auto& e : entries) {
      if (e.fixture == fnum) {
        visible.push_back(&e);
        break;
      }
    }
  }

  const int rows = (bar_y - y - kPatchHeaderH - 4) / kPatchRowH;
  for (int i = 0; i < rows && static_cast<std::size_t>(i) < visible.size(); ++i) {
    const auto& e = *visible[static_cast<std::size_t>(i)];
    const int ry = y + kPatchHeaderH + 3 + i * kPatchRowH;
    // Alternating rows: at 13 pixels a fixed grid is hard to follow across four columns,
    // and a mis-read address is a fixture on the wrong channel.
    if ((i % 2) == 1)
      s.fill_rect(tx + 1, ry - 1, tw - 2, kPatchRowH, t_.background);
    const auto fid=e.fixture_id?e.fixture_id:(!e.channel_id?static_cast<std::uint32_t>(e.fixture):0u);
    auto id_text=[&](std::uint32_t id,int width){
      std::string out=id?std::to_string(id):"-";
      if(Surface::text_width(out,1)>width)out="...";
      return out;
    };
    s.text(c_fixture,ry,id_text(fid,c_channel-c_fixture-2),t_.text,1);
    s.text(c_channel,ry,id_text(e.channel_id,c_type-c_channel-2),t_.text,1);
    // A show-loaded fixture now carries its REAL type, resolved from the show's class-35 type
    // table through the fixture's channel layout (load_patch_from). An unresolved fixture prints
    // nothing: the old "DIMMER" fallback labelled every one of mean girls' 170 fixtures as a
    // dimmer, which is a fabricated type, not a default.
    const std::string type = session.console->patch().type_of(e.fixture);
    s.text(c_type, ry, type, t_.text_dim, 1);
    s.text(c_univ, ry, std::to_string(e.universe), t_.text_dim, 1);
    // The address plus its footprint: a 4-channel fixture at 10 occupies 10..13, and showing
    // "10" alone makes the next free channel look like 11.
    std::string addr = std::to_string(e.address);
    if (e.footprint > 1)
      addr += "-" + std::to_string(e.address + e.footprint - 1);
    s.text(c_addr, ry, addr, t_.accent, 1);
  }
  if (static_cast<std::size_t>(rows) < visible.size()) {
    const std::string more =
        "+" + std::to_string(visible.size() - static_cast<std::size_t>(rows)) + " more";
    s.text(tx + 6, bar_y - kPatchRowH, more, t_.text_dim, 1);
  }
  }

  // ---- §A6 bottom bar ---------------------------------------------------------------------
  // The buttons belong to whichever table is active. The Layers set is the one the spec spells out;
  // for Fixtures §A6 only says the operations must apply to the SELECTED fixtures, so the bar says so
  // instead of painting the layer commands over a fixtures table.
  s.fill_rect(x + 1, bar_y, w - 2, bar_h, t_.panel);
  s.fill_rect(x + 1, bar_y, w - 2, 1, t_.frame);
  if (session.patch_layers_active) {
    static bool bar_logged = false;
    if (!bar_logged) {
      const auto r0 = gma2port::patch_bar_rect(x + 4, bar_y + 2, w - 8, 0);
      std::fprintf(stderr, "patch-bar-geom: panel=%d,%d %dx%d bar_y=%d bar0=%d,%d %dx%d\n", x, y,
                   w, h, bar_y, r0.x, r0.y, r0.w, r0.h);
      bar_logged = true;
    }
    for (std::size_t i = 0; i < gma2port::kPatchBarCount; ++i) {
      const auto r = gma2port::patch_bar_rect(x + 4, bar_y + 2, w - 8, i);
      if (r.w <= 0)
        continue;
      // §B3: the mode decides what the bar may offer. Drawing a structural button in Live would
      // promise an operation the click handler refuses, so a disallowed button is drawn muted with no
      // frame -- visibly not a button -- rather than as a normal one.
      const bool allowed =
          gma2port::patch_bar_allowed(session.patch_mode, gma2port::patch_bar_button(i));
      if (allowed) {
        s.fill_rect(r.x, r.y, r.w, r.h, t_.well);
        s.frame_rect(r.x, r.y, r.w, r.h, t_.frame);
        s.text(r.x + 4, r.y + 3, gma2port::patch_bar_label(gma2port::patch_bar_button(i)),
               t_.text, 1);
      } else {
        s.fill_rect(r.x, r.y, r.w, r.h, t_.background);
        s.text(r.x + 4, r.y + 3, gma2port::patch_bar_label(gma2port::patch_bar_button(i)),
               t_.text_muted, 1);
      }
    }
  } else {
    // §A6: "Для Fixtures соответствующие операции должны относиться к выбранным приборам." This used
    // to be a caption -- the spec's sentence painted as text rather than implemented, with the
    // operations reachable nowhere. Now it is the real bar, drawn from the same rects the click
    // handler hit-tests, and every button acts on the selection.
    for (std::size_t i = 0; i < gma2port::kPatchFixtureBarCount; ++i) {
      const auto r = gma2port::patch_fixture_rect(x + 4, bar_y + 2, w - 8, i);
      if (r.w <= 0)
        continue;
      s.fill_rect(r.x, r.y, r.w, r.h, t_.well);
      s.frame_rect(r.x, r.y, r.w, r.h, t_.frame);
      s.text(r.x + 4, r.y + 3, gma2port::patch_fixture_button_label(gma2port::patch_fixture_button(i)),
             t_.text, 1);
    }
    // Say how many fixtures the operations would act on: "selected" with no count is how a button
    // ends up acting on nothing without telling anybody. Read from the SAME function the click handler
    // uses, so the count on screen and the set acted on cannot differ.
    const auto sel_fixtures = gma2port::patch_selected_from(session);
    const std::string sel_note =
        sel_fixtures.empty()
            ? std::string("no fixtures selected")
            : std::to_string(sel_fixtures.size()) + " selected";
    s.text(x + w - 4 - static_cast<int>(sel_note.size()) * 7, bar_y + 6, sel_note, t_.text_dim, 1);
  }

  // ---- §B3 Add Fixtures wizard ----------------------------------------------------------------
  // "Äîáàâëåíèå ïðèáîðà îòêðûâàåò Fixture Wizard", with the seven documented fields. Those seven names
  // existed only as strings in cell_edit.cpp and in one test: nothing opened a wizard, so the whole
  // master was unreachable. Drawn from wizard_field_name() so the text on screen IS the model's text.
  if (session.fixture_wizard >= 0) {
    const int ww = std::min(w - 16, 260);
    const int wh = 6 + static_cast<int>(gma2port::kWizardFieldCount) * 16 + 8;
    const int wx = x + (w - ww) / 2;
    const int wy = y + (h - wh) / 2;
    s.fill_rect(wx, wy, ww, wh, t_.panel);
    s.frame_rect(wx, wy, ww, wh, t_.accent);
    s.text(wx + 5, wy + 4, "ADD FIXTURES", t_.accent, 1);
    for (std::size_t f = 0; f < gma2port::kWizardFieldCount; ++f) {
      const int fy = wy + 4 + 16 + static_cast<int>(f) * 16;
      s.text(wx + 6, fy, gma2port::wizard_field_name(f), t_.text_dim, 1);
      // The value box: an editable field is drawn differently from a label, as §B2 requires of the
      // Edit Fixture pop-up, and for the same reason -- a field that looks read-only is not editable.
      const int vx = wx + ww / 2;
      s.fill_rect(vx, fy - 1, ww - (vx - wx) - 6, 13, t_.well);
      s.frame_rect(vx, fy - 1, ww - (vx - wx) - 6, 13, t_.frame);
      s.text(vx + 3, fy,
             session.wizard_values[f].empty() ? std::string("-") : session.wizard_values[f],
             session.wizard_values[f].empty() ? t_.text_muted : t_.text, 1);
    }
  }
}

Ui::Rect Ui::patch_table_rect(int width, int height) const {
  // The patch table replaces the DMX grid on the Setup page: a patcher reads rows, and the grid
  // stays available as the level monitor in the cue view. Sharing one panel between them would
  // put two tables of numbers on the same pixels again.
  return dmx_panel_rect(width, height);
}

int Ui::patch_table_rows(int width, int height) const {
  const auto p = patch_table_rect(width, height);
  const int rows = (p.h - kPatchHeaderH - 4) / kPatchRowH;
  return rows < 0 ? 0 : rows;
}

int Ui::patch_table_row_at(int width, int height, int px, int py) const {
  const auto p = patch_table_rect(width, height);
  if (px < p.x || px >= p.x + p.w)
    return -1;
  const int rows = patch_table_rows(width, height);
  for (int i = 0; i < rows; ++i) {
    const int ry = p.y + kPatchHeaderH + 3 + i * kPatchRowH;
    if (py >= ry - 1 && py < ry - 1 + kPatchRowH)
      return i;
  }
  return -1;
}

// Fixed grid: 16 columns x 32 rows of channel cells, 16 px tall, one row of 8
// channels each. Position depends only on `channel`, never on level.
// One grid geometry for the renderer, the hit test and the scrollbar: dmx_grid_metrics() decides the
// column count, cell height and visible row count; this places `channel` at `row_offset` rows down
// the viewport. A cell outside the panel is refused rather than drawn or matched outside it.
static Ui::Rect dmx_cell_rect_at(int mx, int my, int mw, int mh, int channel, int columns,
                                 int font_h, int row_offset) {
  if (channel < 1 || channel > 512)
    return {};
  const auto g = dmx_grid_metrics(mw, mh, columns, font_h);
  if (g.cols < 1 || g.cell_w <= 0)
    return {};
  const int i = channel - 1;
  const int col = i % g.cols;
  const int row = i / g.cols;
  const int vr = row - row_offset;
  if (vr < 0 || vr >= g.visible_rows)
    return {};
  const int cx = mx + 5 + col * g.cell_w;
  const int cy = my + 20 + vr * g.cell_h;
  if (cx + g.cell_w > mx + mw || cy + g.cell_h > my + 20 + mh)
    return {};
  return {cx, cy, g.cell_w, g.cell_h};
}

Ui::Rect Ui::dmx_cell_rect(int mx, int my, int mw, int mh, int channel,
                          int columns, int font_h) const {
  return dmx_cell_rect_at(mx, my, mw, mh, channel, columns, font_h, 0);
}

// The setup strip geometry: DMX grid on the left, fixture type list on the right.
// Drawing and both hit tests call this, because deriving it three times is how the
// grid ends up a different width from the cells the mouse tests against.
Ui::Rect Ui::dmx_panel_rect(int width, int height) const {
  const int left_w = static_cast<int>(width * kLeftPoolFraction);
  const int right_w = static_cast<int>(width * kRightPoolFraction);
  const int bottom = content_bottom(height);
  const int viewport_x = left_w + t_.gap;
  const int viewport_w = width - left_w - right_w - 2 * t_.gap;
  // In the Setup view the grid IS the page, so it takes the whole viewport instead of an
  // 84-pixel strip sharing the space with the cue browser. That strip is why Setup could not be
  // used: 512 channels in 84 pixels is a 512-cell grid drawn at about one pixel a cell.
  if (view_ == SessionState::View::Setup) {
    const int top = t_.title_bar + t_.gap;
    const int full_w = viewport_w - 16;
    // The type library stays beside the grid: a patcher picks a type and then clicks cells, so
    // the two have to be visible at once. The grid gets the larger share because channels are
    // the thing being clicked one by one.
    return {viewport_x + 8, top + 8, full_w * 3 / 4 - 4, bottom - top - 16};
  }
  const int dmx_w = viewport_w * 2 / 3 - 12;
  return {viewport_x + 8, bottom - kCueDetailHeight - 92, dmx_w, 84};
}

// "-" and "+" sit at the right of the monitor header, each 14px wide. Geometry is
// derived from the panel so the buttons follow it if the layout changes.
Ui::Rect Ui::universe_button_rect(int width, int height, int delta) const {
  const auto p = dmx_panel_rect(width, height);
  const int bw = 14;
  const int bx = delta < 0 ? p.x + p.w - 2 * bw - 6 : p.x + p.w - bw - 4;
  return {bx, p.y + 1, bw, 14};
}

Ui::Rect Ui::executor_page_button_rect(int width, int height, int delta,
                                       const SessionState& session) const {
  // The arrows live in the 15 px header strip of the executor column, right-aligned,
  // mirroring the universe selector in the DMX header so the two read as one design.
  const int right_w = static_cast<int>(width * kRightPoolFraction);
  const int top = t_.title_bar + t_.gap;
  const int x = width - right_w;
  const int bw = 14;
  const std::size_t pages = executor_page_count(width, height, session);
  const bool available = delta < 0 ? session.executor_page > 0
                                   : session.executor_page + 1 < pages;
  if (!available)
    return {};
  const int bx = delta < 0 ? x + right_w - 2 * bw - 4 : x + right_w - bw - 2;
  return {bx, top + 1, bw, 14};
}

int Ui::universe_button_at(int width, int height, int px, int py) const {
  if (universe_button_rect(width, height, -1).contains(px, py))
    return -1;
  if (universe_button_rect(width, height, 1).contains(px, py))
    return 1;
  return 0;
}

std::size_t Ui::setup_tab_count() { return 4; }

// The DMX monitor's universe buttons, positioned inside the window body they are DRAWN in.
//
// dmx_monitor() receives (x, y, w, h) -- the window body -- and draws the header strip at y+1 with
// the "-/+" at its right edge. The surface-wide geometry above cannot express that: it answers a
// point on the whole screen, which is where the click handler used to look and never where the
// buttons were. Both the renderer and the handler now ask this function.
Ui::Rect Ui::universe_button_rect_in(Rect body, int delta) const {
  const int bw = 14;
  // Right edge of the header strip, mirrored so "-" sits left of "+".
  const int bx = delta < 0 ? body.x + body.w - 2 * bw - 6 : body.x + body.w - bw - 4;
  return {bx, body.y + 1, bw, 14};
}

int Ui::universe_button_at_in(Rect body, int px, int py) const {
  if (universe_button_rect_in(body, -1).contains(px, py))
    return -1;
  if (universe_button_rect_in(body, 1).contains(px, py))
    return 1;
  return 0;
}
const char* Ui::setup_tab_label(std::size_t index) {
  switch (index) {
  case 0: return "PATCH";
  case 1: return "TYPES";
  case 2: return "NETWORK";
  case 3: return "LIVE";
  default: return nullptr;
  }
}

Ui::Rect Ui::setup_tab_rect(int width, int height, std::size_t index) const {
  if (index >= setup_tab_count())
    return {};
  // The tab strip belongs to the Setup WINDOW, so it lives inside that cell's body. Before the
  // screen became a grid of windows the tabs hung off the viewport's top edge; keeping that
  // arithmetic would draw them on top of whichever cell happens to be there, and the tabs would
  // be unreachable because the cell body is what receives clicks.
  //
  // Hangs from the top of the cell's body, one row across, each tab wide enough for its label.
  // Find the cell that shows Setup. If no cell does -- which is the state before the first
  // frame, or a layout where the user replaced Setup with something else -- fall back to the FIRST
  // cell that is not Empty, so the tabs still have a home and a caller that renders without a
  // prior frame does not get an empty rect. Reading windows_ alone made the geometry depend on the
  // previous frame, which is a bug in its own right: hit tests would be correct only after a draw.
  std::size_t cell = SessionState::kNoWindow;
  for (std::size_t i = 0; i < SessionState::kWindowCells; ++i) {
    if (windows_[i] == SessionState::WindowType::Setup) {
      cell = i;
      break;
    }
  }
  if (cell == SessionState::kNoWindow) {
    for (std::size_t i = 0; i < SessionState::kWindowCells; ++i) {
      if (windows_[i] != SessionState::WindowType::Empty) {
        cell = i;
        break;
      }
    }
  }
  if (cell == SessionState::kNoWindow)
    return {};
  const auto rect = window_cell_rect(width, height, cell);
  if (rect.w <= 0)
    return {};
  const int tab_w = 80;
  const int body_x = rect.x + 1;
  const int body_y = rect.y + kWindowTitleH + 1;
  const int body_w = rect.w - 2;
  const int x = body_x + static_cast<int>(index) * (tab_w + 2);
  if (x + tab_w > body_x + body_w)
    return {};
  return {x, body_y, tab_w, 16};
}

int Ui::setup_tab_at(int width, int height, int px, int py) const {
  for (std::size_t i = 0; i < setup_tab_count(); ++i) {
    const auto r = setup_tab_rect(width, height, i);
    if (r.w == 0)
      break;
    if (r.contains(px, py))
      return static_cast<int>(i);
  }
  return -1;
}

Ui::Rect Ui::type_panel_rect(int width, int height) const {
  const auto d = dmx_panel_rect(width, height);
  const int left_w = static_cast<int>(width * kLeftPoolFraction);
  const int right_w = static_cast<int>(width * kRightPoolFraction);
  const int viewport_w = width - left_w - right_w - 2 * t_.gap;
  const int x = d.x + d.w + 4;
  return {x, d.y, viewport_w - (d.w + 4) - 12, d.h};
}

int Ui::channel_row_at(int h, int px, int py) const {
  // The renderer draws inside a window body, so `px`/`py` are LOCAL to that body (the caller passes
  // ev.x - body.x). The first row starts at 3+(line+1)*lh, exactly as the drawing loop does -- one
  // formula, so a painted row is a clickable row.
  static_cast<void>(px);
  const int max_lines = window_rows(h, SessionState::WindowType::ChannelSheet);
  const int lh = std::max(1, h / std::max(1, max_lines));
  for (int line = 0; line < max_lines; ++line) {
    const int ry = 3 + (line + 1) * lh;
    if (ry + lh > h)
      break;
    if (py >= ry && py < ry + lh)
      return line;
  }
  return -1;
}

int Ui::dmx_channel_at(int width, int height, int px, int py, int columns, int font_h) const {
  const auto m = dmx_panel_rect(width, height);
  return dmx_channel_at_in(Rect{m.x, m.y, m.w, m.h}, px, py, columns, font_h, 0);
}

int Ui::dmx_channel_at_in(Rect body, int px, int py, int columns, int font_h,
                          int row_offset) const {
  if (!body.contains(px, py))
    return 0;
  const auto g = dmx_grid_metrics(body.w, body.h, columns, font_h);
  if (g.cols < 1 || g.cell_w <= 0 || g.cell_h <= 0)
    return 0;
  const int gx = px - (body.x + 5);
  const int gy = py - (body.y + 20);
  if (gx < 0 || gy < 0)
    return 0;
  const int col = gx / g.cell_w;
  const int vr = gy / g.cell_h;
  if (col >= g.cols || vr >= g.visible_rows)
    return 0;
  const int row = vr + std::max(0, row_offset);
  const int ch = row * g.cols + col + 1;
  return ch <= 512 ? ch : 0;
}

void Ui::type_library(Surface& s, int x, int y, int w, int h,
                      const ShowSummary& show) const {
  s.fill_rect(x, y, w, h, t_.well);
  s.frame_rect(x, y, w, h, t_.frame);
  s.fill_rect(x + 1, y + 1, w - 2, 15, t_.accent_dark);
  s.text(x + 5, y + 5, "FIXTURE TYPES", t_.well, 1);

  // The show's own type table first. A rig is described by its file, not by our five profiles:
  // mean girls defines 15 types including Phantom 130 Spot and Cyan 8000XE, and listing DIMMER
  // instead would be a lie the patcher cannot see past.
  if (!show.fixture_types.empty()) {
    const int rows = type_row_count(h);
    for (int i = 0; i < rows && static_cast<std::size_t>(i) < show.fixture_types.size(); ++i) {
      const auto r = type_row_rect(x, y, w, h, static_cast<std::size_t>(i));
      if (r.h == 0)
        break;
      s.fill_rect(r.x, r.y, r.w, r.h, (i % 2) == 0 ? t_.background : t_.well);
      // The DISPLAY label carries the short name for duplicate type names (mean girls defines
      // two "Cyan 6000XE" with short names C6000XE1/C6000XE5), so both rows are distinguishable.
      const std::string& label =
          i < static_cast<int>(show.fixture_type_infos.size())
              ? show.fixture_type_infos[static_cast<std::size_t>(i)].display
              : show.fixture_types[static_cast<std::size_t>(i)];
      s.text(r.x + 5, r.y + 3, label, t_.text_dim, 1);
    }
    if (static_cast<std::size_t>(rows) < show.fixture_types.size()) {
      const std::string more =
          "+" + std::to_string(show.fixture_types.size() - static_cast<std::size_t>(rows));
      s.text(x + 5, y + h - 12, more, t_.accent, 1);
    }
    return;
  }
  const auto& profiles = all_profiles();
  for (std::size_t i = 0; i < profiles.size(); ++i) {
    const auto r = type_row_rect(x, y, w, h, i);
    if (r.h == 0)
      break;
    s.fill_rect(r.x, r.y, r.w, r.h, (i % 2) == 0 ? t_.background : t_.well);
    // Name and channel count: the count is what tells a user which type fits the
    // fixture in their hand, and it comes from the profile, not from a comment.
    s.text(r.x + 5, r.y + 3,
           profiles[i].name + "  " + std::to_string(profiles[i].footprint()) + "ch",
           t_.text_dim, 1);
  }
}

Ui::Rect Ui::type_row_rect(int x, int y, int w, int h, std::size_t index) const {
  // Pitch chosen so all five implemented types fit inside the 84px strip. At 14px
  // the fifth row started at 74 and ended at 88 -- past the panel -- so SPOT was
  // drawn by type_library and unreachable by type_row_at.
  const int row_h = 12;
  const int top = y + 16 + static_cast<int>(index) * row_h;
  if (top + row_h > y + h)
    return {};
  return {x + 1, top, w - 2, row_h};
}

int Ui::type_row_at(int width, int height, int px, int py) const {
  // The hit test must describe what was DRAWN. type_library() draws the show's own type table
  // when the show has one, and only falls back to all_profiles() otherwise -- so this used to
  // report a row of a list that was not on screen. Measured in the live window: clicking the 4th
  // row of theatre_demo_show's table assigned "WASH", the 4th built-in profile, because the two
  // lists were being indexed with the same number.
  const auto p = type_panel_rect(width, height);
  const auto rows = type_row_count(p.h);
  for (int i = 0; i < rows; ++i) {
    const auto r = type_row_rect(p.x, p.y, p.w, p.h, static_cast<std::size_t>(i));
    if (r.h == 0)
      return -1;
    if (r.contains(px, py))
      return i;
  }
  return -1;
}

// How many type rows the panel actually paints. One formula, used by the renderer and by the hit
// test, because two copies of this arithmetic is how a click lands on a row that is not there.
int Ui::type_row_count(int panel_h) const {
  return (panel_h - 16) / 12;
}

int Ui::browser_row_at(int width, int height, int px, int py) const {
  // `height` is unused on purpose: the browser's vertical origin is measured from the
  // top of the window, so the window height does not enter the row arithmetic. The
  // parameter stays because every other hit test takes (width, height, px, py) and a
  // caller switching between them must not have to remember which one differs.
  static_cast<void>(height);
  // Same geometry as cue_browser(): the viewport, inset by 8, with the title taking 16
  // and each row kBrowserRowHeight tall. Deriving it from the same constants is the only
  // way a click cannot land on a row that was never drawn.
  const int left_w = static_cast<int>(width * kLeftPoolFraction);
  const int right_w = static_cast<int>(width * kRightPoolFraction);
  const int viewport_x = left_w + t_.gap;
  const int viewport_w = width - left_w - right_w - 2 * t_.gap;
  const int top = t_.title_bar + t_.gap;
  const int x = viewport_x + 8;
  const int row_start = top + 8 + 16;
  if (px < x || px >= x + viewport_w - 16)
    return -1;
  if (py < row_start)
    return -1;
  const int row = (py - row_start) / kBrowserRowHeight;
  // No scroll offset here: this returns the index of the row ON SCREEN. The caller adds
  // the scroll, so the two numbers (visible row vs absolute row) can never be confused.
  return row >= 0 ? row : -1;
}

void Ui::effect_panel(Surface& s, int x, int y, int w, int h, const SessionState& session) const {
  // An effect is the one thing a moving-light operator writes that they cannot see anywhere else.
  // The engine has been able to run them for a while -- `Effect 1 Period 2 Fixture 1 Thru 3` works
  // and reaches the wire -- but nothing in the window showed that an effect existed, so from the
  // desk it was indistinguishable from a command that did nothing. This panel is that missing
  // view: the real numbers, not a decoration.
  if (session.console == nullptr || h < 30)
    return;
  s.fill_rect(x, y, w, h, t_.well);
  s.frame_rect(x, y, w, h, t_.frame);
  const auto& effects = session.console->effects().effects();
  s.text(x + 5, y + 3, "EFFECTS " + std::to_string(effects.size()), t_.accent, 1);
  if (effects.empty()) {
    s.text(x + 5, y + 18, "none", t_.text_dim, 1);
    return;
  }
  int row = 0;
  for (const auto& e : effects) {
    const int ry = y + 16 + row * 12;
    if (ry + 12 > y + h)
      break;
    // Name when the effect has one, otherwise its number: the engine stores both and a bare
    // number with no name is what a command-created effect has.
    const std::string label =
        e.name.empty() ? "E" + std::to_string(e.number) : e.name;
    // The parameters a user set, in the units they typed them in.
    std::string detail;
    {
      char buf[96];
      std::snprintf(buf, sizeof(buf), " P%.2f W%.0f B%.0f F%zu", e.period, e.width, e.base,
                    e.fixtures.size());
      detail = buf;
    }
    s.text(x + 5, ry, label + detail, t_.text_dim, 1);
    ++row;
  }
}

void Ui::command_bar(Surface& s, int width, int height, const SessionState& session) const {
  const auto cmd = command_line(width, height);
  s.fill_rect(cmd.x, cmd.y, cmd.w, cmd.h, t_.panel);
  s.fill_rect(cmd.x, cmd.y, cmd.w, 1, t_.accent);

  // Response line: the console prints the last command's result just above the
  // input, and turns it red on failure. Keeping that colour rule means a
  // rejected command cannot be mistaken for a successful one.
  if (session.response != nullptr && session.response[0] != '\0') {
    const int y = cmd.y - 13;
    s.fill_rect(0, y - 1, width, 12, t_.panel_dark);
    s.text(52, y, session.response, session.response_ok ? t_.text_dim : t_.warn, 1);
  } else if (session.programmer != nullptr) {
    const auto& msg = session.programmer->last_message();
    if (!msg.empty()) {
      const int y = cmd.y - 13;
      s.fill_rect(0, y - 1, width, 12, t_.panel_dark);
      s.text(52, y, msg, session.programmer->last_ok() ? t_.text_dim : t_.warn, 1);
    }
  }

  s.text(8, cmd.y + (cmd.h - 7) / 2, "CMD", t_.accent, 1);
  s.fill_rect(46, cmd.y + 6, cmd.w - 54, cmd.h - 12, t_.well);
  s.text(52, cmd.y + (cmd.h - 7) / 2, ">", t_.text_dim, 1);

  if (session.command == nullptr)
    return;
  const std::string& text = session.command->text();
  const int text_x = 60;
  s.text(text_x, cmd.y + (cmd.h - 7) / 2, text, t_.text, 1);

  // Cursor: a caret block at the insertion point. Drawn from the measured text
  // width so it lands exactly where the next character will appear.
  const std::string before = text.substr(0, session.command->cursor());
  const int caret_x = text_x + Surface::text_width(before, 1);
  const int caret_y = cmd.y + 8;
  s.fill_rect(caret_x, caret_y, 2, cmd.h - 16, t_.accent);
}

void Ui::programmer_panel(Surface& s, int x, int y, int w, int h,
                          const SessionState& session) const {
  s.fill_rect(x, y, w, h, t_.panel_dark);
  s.frame_rect(x, y, w, h, t_.panel);
  s.fill_rect(x + 1, y + 1, w - 2, 15, t_.accent_dark);
  s.text(x + 5, y + 5, "PROGRAMMER", t_.well, 1);

  int row_y = y + 19;
  if (session.programmer == nullptr || session.programmer->empty()) {
    s.text(x + 5, row_y, "EMPTY", t_.text_muted, 1);
    return;
  }
  char buf[32];
  for (const auto& v : session.programmer->values()) {
    if (row_y + 12 > y + h)
      break;
    // A dimmer reads as a bare level; an attribute is named, so `Red 100.0%` is
    // distinguishable from the intensity of the same fixture.
    if (v.attribute.empty())
      std::snprintf(buf, sizeof buf, "%d  %.1f%%", v.number, v.percent);
    else
      std::snprintf(buf, sizeof buf, "%d %s %.0f%%", v.number, v.attribute.c_str(), v.percent);
    s.text(x + 5, row_y, buf, t_.accent, 1);
    row_y += 12;
  }
}

void Ui::render(Surface& s, const ShowSummary& show, const Browser& browser,
                const SessionState& session) const {
  // The session is the one source of truth for which page is shown; the geometry functions
  // read view_ so that a click and the pixels it lands on cannot disagree.
  view_ = session.view;
  // Record which cell holds which type BEFORE drawing. setup_tab_rect has to know which cell shows
  // Setup, and the same record is what the hit test reads; taking it here is what keeps a click
  // and the painted tab together.
  windows_ = session.windows;
  s.clear(t_.background);
  title_bar(s, show);

  const int w = s.width();
  const int h = s.height();
  const int top = t_.title_bar + t_.gap;
  const int bottom = content_bottom(h);

  const int left_w = static_cast<int>(w * kLeftPoolFraction);
  const int right_w = static_cast<int>(w * kRightPoolFraction);
  static_cast<void>(right_w); // the executor column derives its own width from the same fraction

  // Left column: show information on top, the live programmer beneath it. The
  // console keeps the programmer permanently visible, so the port does too.
  const int show_pool_h = 90;
  const std::vector<PoolItem> show_items = {
      PoolItem{show.version, show.show_name.empty() ? "NO SHOW" : show.show_name, true},
      PoolItem{std::to_string(show.objects), "OBJECTS", false},
      PoolItem{std::to_string(show.text_fields), "TEXT FIELDS", false}};
  pool(s, t_.gap, top, left_w - t_.gap, show_pool_h, "SHOW", show_items);

  // Real pool contents read from the show: presets and fixtures. They are drawn
  // only when the show actually has them, so an empty show does not get a
  // decorative list that implies objects that are not there.
  const std::vector<PoolItem> patch_items = patch_pool_items(session);
  const bool have_pools = !show.presets.empty() || !show.fixtures.empty();
  int programmer_top = top + show_pool_h + t_.gap;
  if (have_pools) {
    int px = t_.gap;
    const int pw = (left_w - 2 * t_.gap) / 2;
    if (!show.presets.empty()) {
      pool(s, px, top + show_pool_h + t_.gap, pw, kPoolBlockH,
           "PRESETS " + std::to_string(show.presets.size()), show.presets);
      px += pw + t_.gap;
    }
    if (!show.fixtures.empty())
      pool(s, px, top + show_pool_h + t_.gap, pw, kPoolBlockH,
           "FIXTURES " + std::to_string(show.fixtures.size()), show.fixtures);
    programmer_top += kPoolBlockH + t_.gap;
  }
  // The patch is a setup fact, not a decoration: it is drawn only once something
  // is patched, and it shows the real universe/address the user typed. Before
  // this the patch existed only inside a command response and vanished from view
  // the moment the next command scrolled it away.
  if (!patch_items.empty()) {
    // Same geometry the hit test uses; drawing and clicking cannot drift apart.
    const auto pr = patch_panel_rect(w, h, show, patch_items.size());
    pool(s, pr.x, pr.y, pr.w, pr.h,
         "PATCH " + std::to_string(patch_items.size()), patch_items);
    programmer_top = pr.y + pr.h + t_.gap;
  }
  // Reserve the bottom of the left column for the effect list, so an effect is visible instead of
  // existing only in the command history.
  const int effect_h = 74;
  const int programmer_h = bottom - programmer_top - effect_h - t_.gap;
  programmer_panel(s, t_.gap, programmer_top, left_w - t_.gap,
                   programmer_h > 0 ? programmer_h : 0, session);
  effect_panel(s, t_.gap, programmer_top + (programmer_h > 0 ? programmer_h : 0) + t_.gap,
               left_w - t_.gap, effect_h, session);

  // ---- The screen: a grid of windows --------------------------------------------------
  //
  // This replaced a single fixed page. A console user reads the screen as a set of windows with
  // titles, and the title bar is how a window is focused and reconfigured. Drawing one page meant
  // the port could not look like the desk however many panels were added to it.
  const auto screen = screen_rect(w, h);
  s.fill_rect(screen.x, screen.y, screen.w, screen.h, t_.background);

  for (std::size_t i = 0; i < SessionState::kWindowCells; ++i) {
    const auto cell = window_cell_rect(w, h, i);
    if (cell.w <= 0 || cell.h <= 0)
      break;
    const auto title = window_title_rect(w, h, i);
    const bool focused = i == session.focus_window;
    const auto type = session.windows[i];

    // Cell frame. Measured on the real onPC (Screenshot_284, 1919x1145): the body of a window is
    // BLACK -- rgb(0,0,0) is 42% of the whole screen -- the frame line is rgb(80,80,80), and the
    // title bar is the rgb(26,26,26) background, not a lighter grey. The port filled every window
    // with (40,40,40) panel grey, which is why it read as a settings dialog instead of a lighting
    // console: on a real desk the windows are dark holes full of channel values, and only the
    // chrome is grey.
    s.fill_rect(cell.x, cell.y, cell.w, cell.h, t_.well);
    s.frame_rect(cell.x, cell.y, cell.w, cell.h, focused ? t_.accent : t_.frame);

    // Title bar: number, type and the show name for the windows that read the file. The number is
    // what `Window 3 Cue` and the click handler both address, so it has to be on screen. The focused
    // window's title stays (26,26,26) with an accent underline rather than a solid orange block,
    // which is what the measurement showed: rgb(130,98,13) on the top edge, not a filled bar.
    s.fill_rect(title.x, title.y, title.w, title.h, t_.background);
    std::string label = std::to_string(i + 1) + "  " + window_type_name(static_cast<std::size_t>(type));
    s.text(title.x + 4, title.y + 4, label, focused ? t_.accent : t_.text_dim, 1);
    if (focused)
      s.fill_rect(title.x, title.y + title.h - 1, title.w, 1, t_.accent);

    // Body. Every type draws real session or show data; a body that printed "not implemented"
    // would be honest but useless, and one that printed sample numbers would be a lie.
    const int bx = cell.x + 1;
    const int by = cell.y + kWindowTitleH + 1;
    const int bw = cell.w - 2;
    const int bh = cell.h - kWindowTitleH - 2;
    if (bw <= 4 || bh <= 4)
      continue;

    switch (type) {
    case SessionState::WindowType::Empty:
      break;
    case SessionState::WindowType::FixtureSheet: {
      if(session.console){const auto world=session.console->programming_world_policy();if(!world||!world->unrestricted()){
        render_window(s,bx,by,bw,bh,type,show,browser,session,0,i);break;
      }}
      // Fixture number, patch address and live level: the answer to "what is this fixture doing",
      // which is the question the Fixture Sheet exists for.
      int line = 0;
      const int max_lines = bh / 12;
      if (patch_items.empty()) {
        s.text(bx + 4, by + 4, "no fixtures patched", t_.text_dim, 1);
        break;
      }
      s.text(bx + 4, by + 2, "FIXTURE  ADDR    LEVEL", t_.text_dim, 1);
      line = 1;
      // The header promised LEVEL, but the row only ever drew number+name -- the level was never
      // read, so the sheet could not answer "what is this fixture doing". The level now comes from the
      // console's own last DMX frame at the fixture's patched address, formatted by the
      // SessionState::readout model so the Display tab changes what is printed here.
      for (const auto& e : patch_items) {
        if (line >= max_lines)
          break;
        std::string row = e.number;
        while (row.size() < 8) row += ' ';
        row += e.name;
        while (row.size() < 24) row += ' ';

        int level = -1; // -1 = unknown: drawn as nothing rather than as a confident 0
        if (session.console != nullptr) {
          int fixture_no = 0;
          for (char c : e.number) {
            if (c < '0' || c > '9')
              break;
            fixture_no = fixture_no * 10 + (c - '0');
          }
          const auto* pe = fixture_no > 0 ? session.console->patch().find(fixture_no) : nullptr;
          if (pe != nullptr && pe->address >= 1) {
            const auto frame = session.console->dmx_frame(pe->universe);
            const auto idx = static_cast<std::size_t>(pe->address - 1);
            if (idx < frame.size())
              level = frame[idx];
          }
        }
        row += level >= 0 ? gma2port::readout_text(session.readout, level) : std::string("-");
        s.text(bx + 4, by + 2 + line * 12, row, t_.text, 1);
        ++line;
      }
      break;
    }
    case SessionState::WindowType::ChannelSheet: {
      if(session.console){const auto world=session.console->programming_world_policy();if(!world||!world->unrestricted()){
        render_window(s,bx,by,bw,bh,type,show,browser,session,0,i);break;
      }}
      // DMX channel -> level, read from the console's own last frame. This is the sheet a
      // programmer watches while focusing.
      int line = 0;
      const int max_lines = bh / 12;
      s.text(bx + 4, by + 2, "CHANNEL  LEVEL", t_.text_dim, 1);
      line = 1;
      if (session.console != nullptr) {
        const auto frame = session.console->dmx_frame(session.universe);
        for (std::size_t ch = 0; ch < frame.size() && line < max_lines; ++ch) {
          // Only channels that carry something, so the sheet shows the rig rather than 512 zeros.
          if (frame[ch] == 0)
            continue;
          std::string num = std::to_string(ch + 1);
          while (num.size() < 9) num += ' ';
          s.text(bx + 4, by + 2 + line * 12, num + std::to_string(frame[ch]), t_.text, 1);
          ++line;
        }
      }
      if (line == 1)
        s.text(bx + 4, by + 14, "all channels at zero", t_.text_dim, 1);
      break;
    }
    case SessionState::WindowType::CueSheet: {
      // The show's cue list with its real names and numbers.
      int line = 0;
      const int max_lines = bh / 12;
      s.text(bx + 4, by + 2, "CUE   NAME", t_.text_dim, 1);
      line = 1;
      for (const auto& c : show.cues) {
        if (line >= max_lines)
          break;
        std::string num = c.number;
        while (num.size() < 6) num += ' ';
        s.text(bx + 4, by + 2 + line * 12, num + c.name, t_.text, 1);
        ++line;
      }
      if (line == 1)
        s.text(bx + 4, by + 14, "no cues in the show", t_.text_dim, 1);
      break;
    }
    case SessionState::WindowType::Playback:
    case SessionState::WindowType::PlaybackBig:
    case SessionState::WindowType::PlaybackSmall:
    case SessionState::WindowType::ActionButtons:
      // A8: the three dedicated windows are drawn by render_window(), which knows their cell
      // sizes and their per-kind behaviour. Delegating here keeps ONE implementation rather than
      // a second, drifting copy in this layout pass.
      render_window(s, bx, by, bw, bh, type, show, browser, session, 0);
      break;
    case SessionState::WindowType::Setup: {
      render_window(s,bx,by,bw,bh,type,show,browser,session,0);
      break;
    }
    case SessionState::WindowType::Patch:
      patch_table(s, bx + 2, by + 2, bw - 4, bh - 4, session);
      break;
    case SessionState::WindowType::Dmx:
      dmx_monitor(s, bx + 2, by + 2, bw - 4, bh - 4, session);
      break;
    case SessionState::WindowType::Network: {
      int line = 0;
      auto row = [&](const std::string& text) {
        s.text(bx + 4, by + 4 + line * 14, text, t_.text_dim, 1);
        ++line;
      };
      row("PROTOCOL   " + std::string(session.protocol != nullptr ? session.protocol : "none"));
      row("UNIVERSE   " + std::to_string(session.universe));
      if (session.input != nullptr)
        row("DMX IN     " + std::to_string(session.input->frames_received()) + " frame(s)");
      else
        row("DMX IN     not listening");
      row("PATCHED    " + std::to_string(patch_items.size()) + " fixture(s)");
      row("SEQUENCES  " + std::to_string(show.sequences.size()));
      break;
    }
    case SessionState::WindowType::ViewPool:
    case SessionState::WindowType::UnsupportedImported:
    case SessionState::WindowType::SequenceContent:
    case SessionState::WindowType::SequenceTracking:
    case SessionState::WindowType::Info:
    case SessionState::WindowType::Clock:
    case SessionState::WindowType::RunningPlaybacks:
    case SessionState::WindowType::RunningEffects:
    case SessionState::WindowType::SequenceInfo:
    case SessionState::WindowType::LayoutPool:
    case SessionState::WindowType::LayoutView:
    case SessionState::WindowType::ColorPicker:
    case SessionState::WindowType::CommandSection:
    case SessionState::WindowType::CommandWingBar:
    case SessionState::WindowType::EncoderBar:
    case SessionState::WindowType::DeskStatus:
    case SessionState::WindowType::SystemMonitor:
    case SessionState::WindowType::MessageCenter:
    case SessionState::WindowType::Performance:
    case SessionState::WindowType::PagesExec:
    case SessionState::WindowType::Universes:
    case SessionState::WindowType::Smart:
    case SessionState::WindowType::Help:
    case SessionState::WindowType::CameraPool:
    case SessionState::WindowType::FormPool:
    case SessionState::WindowType::FilterPool:
    case SessionState::WindowType::MaskPool:
    case SessionState::WindowType::WorldPool:
    case SessionState::WindowType::MatricksPool:
    case SessionState::WindowType::CommandFilter:
    case SessionState::WindowType::TimecodePool:
    case SessionState::WindowType::TimecodeSlots:
    case SessionState::WindowType::TimecodeView:
    case SessionState::WindowType::Rdm:
    case SessionState::WindowType::NetworkDimmer:
    case SessionState::WindowType::SoundInput:
    case SessionState::WindowType::PluginPool:
    case SessionState::WindowType::Agenda:
    case SessionState::WindowType::CitpViewer:
    case SessionState::WindowType::PixelMapper:
    case SessionState::WindowType::Masters:
    case SessionState::WindowType::ImagePool:
    case SessionState::WindowType::ChannelPages:
      render_window(s,bx,by,bw,bh,type,show,browser,session,0,i);
      break;
    case SessionState::WindowType::CommandFeedback:
      render_window(s,bx,by,bw,bh,SessionState::WindowType::CommandFeedback,show,browser,session);
      break;
    case SessionState::WindowType::StageView: {
      // §A1/A2 Stage View top bar: the desk's own five controls, drawn from the SAME layout the click
      // handler hit-tests, so a button cannot be painted where a click misses it. A/B #24 counted
      // ZERO of these in the port while the desk shows five.
      stage_bar(s, bx, by, bw, session, t_,i);
      if (stage_preview(s, {bx, by, bw, bh}, show, session, t_,i)) break;
      const int bar_h = stage_preview_layout({bx,by,bw,bh}).content.y - by;
      if(session.console){const auto world=session.console->programming_world_policy();if(!world||!world->unrestricted()){
        s.text(bx+4,by+bar_h+4,"World: unbound native plan unavailable",t_.text_dim,1);break;
      }}
      // FIX-15: draw the show's REAL 3D items as a stage plan.
      //
      // The geometry is decoded from class-57 records (payload +96/+100/+104 = x/y/z in metres), not
      // invented. Drawing a plan rather than a perspective means no view matrix has to be guessed:
      // x runs across, y runs up the screen. z is reported in the caption but not projected, because
      // the file does not say which axis the desk treats as "up" and a wrong guess would silently
      // lay the rig on its side.
      if (show.file.empty()) {
        s.text(bx + 4, by + bar_h + 4, "no show loaded", t_.text_dim, 1);
        break;
      }
      const auto& geo = session.stage_preview.cached_geometry(show.file,
          session.console ? session.console->load_revision() : 0);
      if (!geo.walked) {
        const bool independent=show.version.rfind("gma2port-show",0)==0;
        s.text(bx + 4, by + bar_h + 4, independent?"No imported stage geometry":"show file could not be read", independent?t_.text_dim:t_.warn, 1);
        break;
      }
      if (geo.items.empty()) {
        // An empty stage is information: this show carries no positioned 3D items. Saying so is the
        // honest result, distinct from the old claim that the class has no coordinates at all.
        s.text(bx + 4, by + bar_h + 4, geo.limited ? "scenery limited" :
               "this show carries no positioned 3D items", t_.text_dim, 1);
        break;
      }
      const auto b = gma2port::stage_bounds(geo);
      // Fit the plan into the body with a margin, preserving aspect so the rig is not stretched. The
      // plot starts BELOW the top bar, so a button is never covered by the plan.
      const int pad = 10;
      const int plot_top = by + bar_h + 1;
      const int plot_w = std::max(1, bw - 2 * pad);
      const int plot_h = std::max(1, bh - bar_h - 2 * pad - 14);
      const float span_x = std::max(1e-3f, b.max_x - b.min_x);
      const float span_y = std::max(1e-3f, b.max_y - b.min_y);
      // Zoom to Fit is the desk's own default and the port's: the plan fills the window. With it OFF
      // the plan is drawn at 1:1 metres around the ORIGIN, which is a real difference an operator can
      // see -- without that, "Zoom to Fit" would be a button that only changes its own highlight.
      const float fit_scale = std::min(static_cast<float>(plot_w) / span_x,
                                       static_cast<float>(plot_h) / span_y);
      const float scale = session.stage_zoom_to_fit ? fit_scale : 1.0f;
      const float cx = session.stage_zoom_to_fit ? (b.min_x + b.max_x) * 0.5f : 0.0f;
      const float cy = session.stage_zoom_to_fit ? (b.min_y + b.max_y) * 0.5f : 0.0f;
      const float px0 = static_cast<float>(bx + pad) + static_cast<float>(plot_w) * 0.5f;
      const float py0 = static_cast<float>(plot_top + pad + 14) +
                        static_cast<float>(plot_h) * 0.5f;
      auto to_screen = [&](float x, float y, int& sx, int& sy) {
        sx = static_cast<int>(px0 + (x - cx) * scale);
        sy = static_cast<int>(py0 - (y - cy) * scale);
      };
      // A grid so the plan reads as a plan and the extent is visible.
      for (int gx = 0; gx <= 4; ++gx) {
        const int gxp = bx + pad + plot_w * gx / 4;
        for (int yy = plot_top + pad + 14; yy < plot_top + pad + 14 + plot_h; yy += 2)
          s.fill_rect(gxp, yy, 1, 1, t_.text_dim);
      }
      for (int gy = 0; gy <= 4; ++gy) {
        const int gyp = plot_top + pad + 14 + plot_h * gy / 4;
        for (int xx = bx + pad; xx < bx + pad + plot_w; xx += 2)
          s.fill_rect(xx, gyp, 1, 1, t_.text_dim);
      }
      // Items: a decoded DB_3D_MODEL triangle mesh drawn as a wireframe at the item's position and
      // scale, with the marker+label kept for items that carry no model. Edge dedup keeps the plan
      // legible: a 3000-index stairs mesh draws 2600+ unique edges, not 9000 overdraws.
      int drawn = 0;
      int wire_items = 0;
      // Pass 1: every wireframe edge FIRST. Captions painted inside the same loop could be crossed
      // by a later item's edges (audit: labels overpainted by wireframe), so labels/markers go in
      // pass 2.
      for (const auto& it : geo.items) {
        if (!it.mesh.empty()) {
          std::vector<std::pair<int, int>> edges;
          edges.reserve(it.mesh.indices.size() / 3);
          const std::size_t nv = it.mesh.vertices.size() / 3;
          for (std::size_t t = 0; t + 2 < it.mesh.indices.size(); t += 3) {
            for (int e = 0; e < 3; ++e) {
              int a = static_cast<int>(it.mesh.indices[t + e]);
              int b2 = static_cast<int>(it.mesh.indices[t + (e + 1) % 3]);
              if (a >= static_cast<int>(nv) || b2 >= static_cast<int>(nv) || a == b2)
                continue;
              if (a > b2)
                std::swap(a, b2);
              edges.emplace_back(a, b2);
            }
          }
          std::sort(edges.begin(), edges.end());
          edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
          std::vector<int> sxv(nv), syv(nv);
          for (std::size_t v = 0; v < nv; ++v) {
            const float wx = it.x + it.mesh.vertices[v * 3] * it.scale;
            const float wy = it.y + it.mesh.vertices[v * 3 + 1] * it.scale;
            const float wz = it.z + it.mesh.vertices[v * 3 + 2] * it.scale;
            const auto p = gma2port::stage_project(wx, wy, wz, scale, cx, cy, px0, py0);
            sxv[v] = static_cast<int>(p.sx);
            syv[v] = static_cast<int>(p.sy);
          }
          for (const auto& [a, b2] : edges)
            s.thick_line(static_cast<float>(sxv[a]), static_cast<float>(syv[a]),
                         static_cast<float>(sxv[b2]), static_cast<float>(syv[b2]), 1.0f,
                         t_.accent_dark);
          ++wire_items;
          ++drawn;
          continue;
        }
      }
      // Pass 2: markers and captions for items without a mesh (the wireframes are all painted).
      for (const auto& it : geo.items) {
        if (!it.mesh.empty())
          continue;
        int sx = 0, sy = 0;
        to_screen(it.x, it.y, sx, sy);
        if (sx < bx || sx >= bx + bw || sy < by || sy >= by + bh)
          continue;
        // Follow: the selected fixtures' positions are marked in the accent colour instead of the
        // background tone, so "Follow" changes the PICTURE rather than only its own highlight.
        s.fill_rect(sx - 2, sy - 2, 5, 5, t_.accent_dark);
        if (!it.name.empty()) {
          std::string nm = it.name;
          if (nm.size() > 18)
            nm.resize(18);
          s.text(sx + 5, sy - 4, nm, t_.text, 1);
        }
        ++drawn;
      }
      // The header states the measurement, so a screenshot is self-describing: how many items and the
      // real extent, which is exactly what a stage plan is for.
      char hdr[128];
      std::snprintf(hdr, sizeof hdr, "STAGE  %d items  x %.2f..%.2f  y %.2f..%.2f",
                    static_cast<int>(geo.items.size()), static_cast<double>(b.min_x),
                    static_cast<double>(b.max_x), static_cast<double>(b.min_y),
                    static_cast<double>(b.max_y));
      s.text(bx + 4, by + bar_h + 2, geo.limited ? std::string("Scenery limited: ")+hdr : hdr,
             t_.text_dim, 1);
      // Scenery wireframe provenance is stated IN the window: how many items resolved to a
      // DB_3D_MODEL mesh and which link is still refused (fixture symbols, class 59/186/277).
      if (geo.has_wireframe) {
        char wmsg[128];
        std::snprintf(wmsg, sizeof wmsg, "wireframe: %d items drawn from DB_3D_MODEL (%d meshed)",
                      wire_items, static_cast<int>(geo.items.size()));
        s.text(bx + 4, by + bar_h + 12, wmsg, t_.text_dim, 1);
      } else {
        s.text(bx + 4, by + bar_h + 12, stage_wireframe_unavailable_reason(), t_.text_dim, 1);
      }
      if (drawn == 0)
        s.text(bx + 4, by + bar_h + 22, "items lie outside the plotted extent", t_.warn, 1);
      break;
    }
    case SessionState::WindowType::Pool: {
      // A pool drawn as a WINDOW. The live layout had no pool surface, and wiring clicks to Ui::render's
      // rectangles put the handler on an invisible box over encoder 0. Here the pool body comes from
      // the window frame, so the drawn cells and the clickable cells are the same rectangle by
      // construction, and pool_window_item_at() uses this same function to resolve a click.
      const std::size_t count = show.presets.size() + show.fixtures.size();
      if (count == 0) {
        s.text(bx + 4, by + 4, "no presets or fixtures in this show", t_.text_dim, 1);
        break;
      }
      // Presets first, then fixtures: both are real show data, and an empty one is simply absent
      // rather than a placeholder grid that implies objects the show does not have.
      int line = 0;
      const int max_lines = std::max(1, (bh - 4) / kPoolRowH);
      auto row_at = [&](const std::string& number, const std::string& label, bool has) {
        const int y = by + 2 + line * kPoolRowH;
        if (line >= max_lines)
          return;
        s.fill_rect(bx + 1, y, bw - 2, kPoolRowH - 1,
                    line + session.pool_scroll_for(0) == session.pool_selected_for(0)
                        ? t_.tab_selected
                        : t_.well);
        s.text(bx + 4, y + (kPoolRowH - 9) / 2, number + "  " + label,
               has ? t_.text : t_.text_muted, 1);
        ++line;
      };
      for (const auto& p : show.presets)
        row_at(p.number, p.name, p.active);
      for (const auto& f : show.fixtures)
        row_at(f.number, f.name, f.active);
      break;
    }
    }
  }

  // Right column: executors when the window has a bank, otherwise the sequence
  // pool. Drawing both would overlap, and the executor bank already lists the
  // sequences, so the pool is only a fallback for the read-only view.
  if (session.executors != nullptr) {
    // Stored cues get the lower part of the column. They are the session's own work,
    // and the browser on the left shows the show file rather than them, so this is
    // the only place a stored cue is visible.
    const int list_h = 120;
    executor_column(s, w - right_w, top, right_w - t_.gap,
                    bottom - top - list_h - t_.gap, session);
    stored_cue_list(s, w - right_w, bottom - list_h, right_w - t_.gap, list_h, session);
  } else if (session.console != nullptr) {
    // No executor bank, but there is a console: the session can still store cues, so
    // the list must still appear. Tying it to the bank meant an offscreen frame with
    // an empty show drew no cue list at all, which is how this was noticed.
    const int list_h = 120;
    pool(s, w - right_w, top, right_w - t_.gap, bottom - top - list_h - t_.gap,
         "SEQUENCES", show.sequences);
    stored_cue_list(s, w - right_w, bottom - list_h, right_w - t_.gap, list_h, session);
  } else {
    pool(s, w - right_w, top, right_w - t_.gap, bottom - top, "SEQUENCES",
         show.sequences);
  }

  function_keys(s, w, h, session);
  encoders(s, w, h);
  numpad(s, w, h, session);
  command_bar(s, w, h, session);
  status_bar(s, w, h, show, browser, session);
}

// executor_rect / executor_at / point_in_fader are declared in the header so the
// renderer and the mouse handler share one geometry definition.
Ui::Rect Ui::executor_rect(int width, int height, std::size_t index) const {
  const int right_w = static_cast<int>(width * kRightPoolFraction);
  const int top = t_.title_bar + t_.gap;
  const int bottom = content_bottom(height);
  const int x = width - right_w;
  // The executor column is shortened to leave room for the stored-cue list, and the
  // same reservation is made here. Without it the hit test still covered the whole
  // column, so a click on the cue list landed on an executor that was not drawn
  // there -- the click and the picture disagreed.
  const int list_h = 120;
  const int col_h = bottom - top - list_h - t_.gap;
  // Two executors side by side, as on a 2-wide executor page.
  constexpr int kCols = 2;
  const int cell_w = (right_w - t_.gap) / kCols;
  const int row = static_cast<int>(index) / kCols;
  const int col = static_cast<int>(index) % kCols;
  constexpr int kCellH = 96;
  const int y = top + row * kCellH;
  if (y + kCellH > top + col_h)
    return {};
  return {x + col * cell_w, y, cell_w, kCellH};
}

// Cells that fit: whole rows of kExecutorColumns inside the shortened column. Derived
// from executor_rect's own numbers rather than recomputed, so a page size can never
// disagree with what is drawn -- the failure that made a click on a cue row hit an
// executor earlier in this project.
std::size_t Ui::executor_cells_per_page(int width, int height) const {
  // Width does not enter the row count -- cells stack vertically and the column width
  // is fixed by kRightPoolFraction. The parameter stays because every caller has the
  // window size in hand and the geometry may grow columns later; marking it used is
  // honest, silently deleting it would just move the surprise elsewhere.
  static_cast<void>(width);
  const int top = t_.title_bar + t_.gap;
  const int bottom = content_bottom(height);
  const int list_h = 120;
  const int col_h = bottom - top - list_h - t_.gap;
  constexpr int kCellH = 96;
  const int rows = col_h <= 0 ? 0 : col_h / kCellH;
  return static_cast<std::size_t>(rows) * SessionState::kExecutorColumns;
}

std::size_t Ui::executor_page_count(int width, int height,
                                    const SessionState& session) const {
  const std::size_t per = executor_cells_per_page(width, height);
  const std::size_t total =
      session.executors == nullptr ? 0 : session.executors->size();
  if (per == 0 || total == 0)
    return 1; // an empty page still says 1/1 rather than 0/0
  return (total + per - 1) / per;
}

std::size_t Ui::executor_absolute(std::size_t local, int width, int height,
                                  const SessionState& session) const {
  return local + session.executor_page * executor_cells_per_page(width, height);
}

int Ui::executor_at(int width, int height, int px, int py) const {
  for (std::size_t i = 0; i < 64; ++i) {
    const auto r = executor_rect(width, height, i);
    if (r.w == 0)
      return -1; // ran past the bottom: no more cells
    if (r.contains(px, py))
      return static_cast<int>(i);
  }
  return -1;
}

// Row within the patch panel: header is 15px, then 15px per row. Mirrors
// pool()s layout so a click maps to the row under the cursor.
int Ui::patch_row_at(int width, int height, int px, int py,
                     const ShowSummary& show, std::size_t row_count) const {
  // The real row count, because it decides the panel height: passing 1 would cap
  // the box at 35px and rows below that could never be clicked.
  const auto r = patch_panel_rect(width, height, show, row_count);
  if (r.w == 0 || !r.contains(px, py))
    return -1;
  const int rel = py - (r.y + 18);
  if (rel < 0)
    return -1; // the title strip
  return rel / 15;
}

bool Ui::point_in_fader(int width, int height, int px, int py) const {
  const int idx = executor_at(width, height, px, py);
  if (idx < 0)
    return false;
  const auto r = executor_rect(width, height, static_cast<std::size_t>(idx));
  // The button occupies the top third; the fader track the rest.
  return py >= r.y + r.h / 3;
}

void Ui::executor_column(Surface& s, int x, int y, int w, int h,
                         const SessionState& session) const {
  // Black body, orange header: the same measurement as the pools. The executor bank on a real desk
  // is a column of dark cells, and the only light on it is the orange of a running button and the
  // filled part of a fader.
  s.fill_rect(x, y, w, h, t_.well);
  s.frame_rect(x, y, w, h, t_.frame);
  s.fill_rect(x + 1, y + 1, w - 2, 15, t_.accent_dark);
  // Page label: with a 243-sequence show and 12 cells, "EXECUTORS" alone says nothing
  // about which twelve are on screen. The number is the only way to know that the
  // executor you want exists somewhere.
  {
    char hdr[48];
    const std::size_t pages = executor_page_count(s.width(), s.height(), session);
    const std::size_t page = session.executor_page + 1;
    std::snprintf(hdr, sizeof hdr, "EXECUTORS  %zu/%zu", page, pages);
    s.text(x + 5, y + 5, hdr, t_.well, 1);
    // Arrows are drawn only where they are hit-testable: a dimmed arrow over a page
    // that does not exist is how a user learns to distrust the UI.
    for (const int d : {-1, 1}) {
      const auto r = executor_page_button_rect(s.width(), s.height(), d, session);
      if (r.w == 0)
        continue;
      s.fill_rect(r.x, r.y, r.w, r.h, t_.panel);
      s.frame_rect(r.x, r.y, r.w, r.h, t_.accent_dim);
      s.text(r.x + 4, r.y + 3, d < 0 ? "<" : ">", t_.well, 1);
    }
  }

  // The bank is a complete type here; the cast is gone because the header now
  // includes its definition instead of hiding an incomplete type behind it.
  const ExecutorBank* bank = session.executors;
  const std::size_t per = executor_cells_per_page(s.width(), s.height());
  const std::size_t first = session.executor_page * per;
  for (std::size_t local = 0; local < per; ++local) {
    const std::size_t i = first + local;
    const auto r = executor_rect(s.width(), s.height(), local);
    if (r.w == 0)
      break;
    if (i >= bank->size())
      continue; // an empty cell on the last page, not a wrapped-around executor
    const auto& e = bank->executors()[i];

    // §F2: the cell's title carries FIVE different states and each one must be its own colour. A
    // single colour for all of them would make "selected" and "Assign Menu open" indistinguishable,
    // and the colour is the only thing that tells an operator which editor is open on which executor.
    // Precedence is the spec's own list order reversed: the most specific editor wins over selection,
    // because an open editor is what a click would go to next.
    const int exec_idx = static_cast<int>(i);
    std::uint32_t title_fill = t_.panel;
    const char* title_state = "normal";
    if (session.executor_editor == exec_idx) {
      title_fill = t_.exec_editor;
      title_state = "editor";
    } else if (session.assign_executor == exec_idx) {
      title_fill = t_.exec_assign;
      title_state = "assign";
    } else if (session.fixed_executor == exec_idx) {
      title_fill = t_.warn;
      title_state = "fixed";
    } else if (session.selected_executor == exec_idx) {
      title_fill = t_.ok;
      title_state = "selected";
    }
    static bool color_logged = false;
    if (!color_logged && std::strcmp(title_state, "normal") != 0) {
      std::fprintf(stderr, "executor-title: idx=%d state=%s\n", exec_idx, title_state);
      color_logged = true;
    }
    s.fill_rect(r.x + 2, r.y + 16, r.w - 4, 12, title_fill);

    // Button: the top third, lit when the executor is running.
    const int btn_h = r.h / 3;
    s.fill_rect(r.x + 2, r.y + 18, r.w - 4, btn_h - 20,
                e.button_on ? t_.accent : t_.panel);
    s.frame_rect(r.x + 2, r.y + 18, r.w - 4, btn_h - 20, t_.accent_dark);
    s.text(r.x + 6, r.y + 22, std::to_string(e.number) + " " + e.label, t_.text, 1);
    s.text(r.x + 6, r.y + 34, e.button_on ? "ON" : "OFF",
           e.button_on ? t_.well : t_.text_dim, 1);

    // §F2: "Активный cue выделяется синим фоном внутри Mini Executor." Until now the cell showed no
    // cue at all -- only number, label and ON/OFF -- so there was nothing for a blue background to
    // mark. The cue is read from the CONSOLE for this executor's SEQUENCE (an executor number is not
    // a sequence number), and the blue is applied to the strip the number sits on.
    if (session.console != nullptr && e.sequence > 0) {
      const int cue = session.console->current_sequence() == e.sequence
                          ? session.console->current_cue()
                          : 0;
      const int cue_y = r.y + 18 + btn_h - 20;
      const int cue_h = 12;
      if (cue_y + cue_h < r.y + r.h) {
        const bool active_cue = cue > 0;
        s.fill_rect(r.x + 2, cue_y, r.w - 4, cue_h,
                    active_cue ? t_.title_blue : t_.background);
        const std::string ct = cue > 0 ? ("Cue " + std::to_string(cue)) : std::string("Cue -");
        s.text(r.x + 6, cue_y + 2, ct,
               active_cue ? t_.title_blue_text : t_.text_muted, 1);
      }
    }

    // Fader: a vertical track whose filled part is proportional to the level.
    const int track_x = r.x + 8;
    const int track_y = r.y + btn_h + 4;
    const int track_w = 14;
    const int track_h = r.h - btn_h - 10;
    s.fill_rect(track_x, track_y, track_w, track_h, t_.background);
    s.frame_rect(track_x, track_y, track_w, track_h, t_.panel);
    const int filled = static_cast<int>(static_cast<double>(track_h) * e.fader);
    s.fill_rect(track_x + 1, track_y + track_h - filled, track_w - 2, filled,
                t_.accent);

    char pct[16];
    std::snprintf(pct, sizeof pct, "%d%%", static_cast<int>(e.fader * 100.0 + 0.5));
    s.text(track_x + track_w + 6, track_y + track_h / 2, pct, t_.text_dim, 1);
  }
}

// The cues this session stored. Ordered by sequence then number, because that is
// how a cue list is read. The current cue is marked with the playhead's arrow rather
// than by colour alone: colour-only state is invisible to anyone who cannot tell the
// two shades apart.
void Ui::stored_cue_list(Surface& s, int x, int y, int w, int h,
                         const SessionState& session) const {
  s.fill_rect(x, y, w, h, t_.panel_dark);
  s.frame_rect(x, y, w, h, t_.panel);
  s.fill_rect(x + 1, y + 1, w - 2, 15, t_.accent_dark);
  s.text(x + 5, y + 5, "CUES IN THIS SESSION", t_.well, 1);

  const Console* console = session.console;
  if (console == nullptr) {
    s.text(x + 5, y + 22, "NO CONSOLE", t_.text_muted, 1);
    return;
  }
  const auto& cues = console->cues();
  if (cues.empty()) {
    // Saying nothing would look like a drawing bug. An empty list is a fact: nothing
    // has been stored yet.
    s.text(x + 5, y + 22, "NOTHING STORED YET", t_.text_muted, 1);
    return;
  }

  const int row_h = 11;
  const int top = y + 18;
  const int fit = (y + h - top - 2) / row_h;
  int row = 0;
  for (const auto& c : cues) {
    if (row >= fit)
      break;
    const bool current =
        c.number == console->current_cue() && c.sequence == console->current_sequence();
    const int ry = top + row * row_h;
    std::string line = (current ? ">" : " ") + std::to_string(c.sequence) + "." +
                       std::to_string(c.number);
    // Block cues are marked because they behave differently: they hold everything,
    // not a delta, and an operator reading a list needs to see which is which.
    if (c.block)
      line += " [BLOCK]";
    if (!c.label.empty())
      line += "  " + c.label;
    s.text(x + 4, ry + 2, line, current ? t_.well : t_.text_dim, 1);
    ++row;
  }
  if (static_cast<std::size_t>(row) < cues.size()) {
    s.text(x + 4, top + fit * row_h - 1,
           "+" + std::to_string(cues.size() - static_cast<std::size_t>(row)) + " more",
           t_.text_muted, 1);
  }
}

Ui::Rect Ui::stored_cue_row_rect(int width, int height, std::size_t row,
                                 const SessionState& session) const {
  static_cast<void>(session);
  // Same numbers the drawing uses. Any change here must change stored_cue_list too,
  // which is exactly why both live next to each other.
  const int right_w = static_cast<int>(width * kRightPoolFraction);
  const int bottom = content_bottom(height);
  const int list_h = 120;
  const int x = width - right_w;
  const int y = bottom - list_h;
  const int w = right_w - t_.gap;
  const int row_h = 11;
  const int top = y + 18;
  const int fit = (y + list_h - top - 2) / row_h;
  if (static_cast<int>(row) >= fit)
    return {};
  return {x + 1, top + static_cast<int>(row) * row_h, w - 2, row_h};
}

int Ui::stored_cue_at(int width, int height, int px, int py,
                      const SessionState& session) const {
  if (session.console == nullptr)
    return -1;
  const auto& cues = session.console->cues();
  for (std::size_t i = 0; i < cues.size(); ++i) {
    const auto r = stored_cue_row_rect(width, height, i, session);
    if (r.w == 0)
      return -1;
    if (r.contains(px, py))
      return static_cast<int>(i);
  }
  return -1;
}


// --- keeping the existing windows, in a new place ------------------------------------
//
// This is the hinge of the whole layout change. The old windows were written to own the whole
// surface; the new screen puts them in cells of a workspace. Copying their bodies into the new
// renderer would have meant two implementations that drift, so instead each window is drawn here
// into the rectangle the layout chose. The bodies below are the SAME code paths the full-screen
// view used -- a cue sheet in a cell is the cue sheet.
int Ui::window_rows(int h, SessionState::WindowType type) const {
  switch (type) {
  case SessionState::WindowType::Patch:
  case SessionState::WindowType::Setup:
    return std::max(1, (h - kPatchHeaderH - 4) / kPatchRowH);
  case SessionState::WindowType::CueSheet:
  case SessionState::WindowType::FixtureSheet:
  case SessionState::WindowType::ChannelSheet:
  case SessionState::WindowType::Network:
    return std::max(1, (h - 4) / 13);
  case SessionState::WindowType::Playback:
    return std::max(1, h / 40);
  case SessionState::WindowType::PlaybackBig:
    return std::max(1, h / 52);
  case SessionState::WindowType::PlaybackSmall:
    return std::max(1, h / 30);
  case SessionState::WindowType::ActionButtons:
    return std::max(1, h / 34);
  case SessionState::WindowType::Dmx:
    return std::max(1, h / 12);
  case SessionState::WindowType::Empty:
  default:
    return 1;
  }
}

void Ui::render_window(Surface& s, int x, int y, int w, int h, SessionState::WindowType type,
                       const ShowSummary& show, const Browser& browser,
                       const SessionState& session, std::size_t scroll,
                       std::size_t window_cell) const {
  if (w <= 4 || h <= 4)
    return;
  if(render_stage5_window(s,t_,{x,y,w,h},{x,y,w,h},type,session,window_cell))return;
  if(render_stage6_window(s,t_,{x,y,w,h},{x,y,w,h},type,session,window_cell))return;

  // §A2/A3 Tools: the Fixture/Channel sheet bottom bars (Preset Control, Mask Control, Multi
  // Control) take the last rows of the body. Shrinking `h` handed to the contents keeps the table
  // from painting under them; the bars are painted after the switch below.
  const int window_type_int = static_cast<int>(type);
  const int full_h = h;
  const int bar_h = sheet_bars_height(session, window_type_int);
  if (bar_h > 0 && h > bar_h)
    h -= bar_h;

  const std::vector<PoolItem> patch_items = patch_pool_items(session);

  // §A2/A3 Tools ScrollBar vertical: geometry computed once, painted after the switch below, and
  // hit-tested in main.cpp through the same scrollbar_vertical_rect(). The manual: "only visible if
  // it is needed" — scrollbar_needed() enforces total > visible. The bar narrows the sheet's text
  // area so a label cannot run underneath the thumb.
  const bool is_fixture_sheet = type == SessionState::WindowType::FixtureSheet;
  const bool is_channel_sheet = type == SessionState::WindowType::ChannelSheet;
  const bool is_cue_sheet = type == SessionState::WindowType::CueSheet;
  const bool is_dmx_sheet = type == SessionState::WindowType::Dmx;
  gma2port::ScrollBarRect vbar;
  bool vbar_visible = false;
  gma2port::ScrollBarRect hbar;
  bool hbar_visible = false;
  // §A2 Tools ScrollBar horizontal: only Fixture Sheet horizontal style has horizontal overflow
  // (attribute columns at readable width). The manual: "The scroll bar is only visible if it is
  // needed" -- scrollbar_needed(total, visible).
  if (session.sheet_scrollbar_horizontal && is_fixture_sheet &&
      session.fixture_display.style == gma2port::FixtureDisplay::Style::Horizontal) {
    const auto hl = gma2port::fixture_hscroll_layout(session, w);
    if (hl.total > hl.visible && hl.visible > 0) {
      hbar = gma2port::scrollbar_horizontal_rect(
          x, y, w, h, static_cast<int>(hl.total), static_cast<int>(hl.visible),
          static_cast<int>(session.fixture_hscroll));
      hbar_visible = !hbar.thumb.empty();
    }
  }
  // §A4 Tools ScrollBar horizontal (Sequence Executor Sheet): with the option on, the cue table
  // keeps natural column widths (cue_hscroll_content_width) and scrolls in PIXELS; the bar is
  // visible only when the content is wider than the sheet (manual: "only visible if it is needed").
  if (session.sheet_scrollbar_horizontal && is_cue_sheet) {
    const int content = gma2port::cue_hscroll_content_width(session.sheet_font_size);
    if (content > w) {
      hbar = gma2port::scrollbar_horizontal_rect(x, y, w, h, content, w, session.cue_hscroll);
      hbar_visible = !hbar.thumb.empty();
    }
  }
  // The Fixture Sheet's vertical scrollbar applies to the HORIZONTAL style: its rows are the fixture
  // list, so overflow is vertical. Vertical style lays fixtures side by side as columns, where this
  // port's scroll model (a row offset) does not apply.
  const bool fixture_has_vertical_overflow =
      is_fixture_sheet &&
      session.fixture_display.style == gma2port::FixtureDisplay::Style::Horizontal;
  if (session.sheet_scrollbar_vertical && is_cue_sheet) {
    const auto clay = gma2port::cue_column_layout(x, y, w, h, session.sheet_font_size);
    const int seq = gma2port::cue_sheet_sequence(session);
    int total_rows = 0;
    for (std::size_t i = 0; i < show.cues.size(); ++i) {
      if (i < show.cue_sequences.size() &&
          show.cue_sequences[i] != static_cast<std::size_t>(seq))
        continue;
      ++total_rows;
    }
    const int visible_rows = std::max(1, (h - clay.header_h) / clay.row_h);
    vbar = gma2port::scrollbar_vertical_rect(x, y, w, h, total_rows, visible_rows,
                                             static_cast<int>(scroll));
    vbar_visible = !vbar.thumb.empty();
  }
  if (session.sheet_scrollbar_vertical && is_dmx_sheet) {
    // §A5 Tools ScrollBar vertical: the DMX grid is 512 channels; at the default 20 columns that is
    // 27 rows, so a normal window body always overflows. Geometry comes from dmx_grid_metrics(),
    // the same function the cell renderer and hit test use.
    const auto dg = gma2port::dmx_grid_metrics(w, h, session.dmx_columns, session.sheet_font_size);
    vbar = gma2port::scrollbar_vertical_rect(x, y, w, h, dg.total_rows, dg.visible_rows,
                                             static_cast<int>(scroll));
    vbar_visible = !vbar.thumb.empty();
  }
  if (session.sheet_scrollbar_vertical &&
      (fixture_has_vertical_overflow || is_channel_sheet)) {
    if (is_fixture_sheet) {
      const auto pflay = gma2port::fixture_sheet_layout(y, h, session.sheet_font_size);
      // Total rows are the rows the sheet can actually SHOW (sorted/filtered), the same list the
      // renderer and the click handler walk. Using patch count made the bar's length lie whenever
      // Active Only / Prog Only / a mask hid rows.
      const auto total_visible = gma2port::fixture_visible_rows(session, show).size();
      vbar = gma2port::scrollbar_vertical_rect(
          x, y, w, h, static_cast<int>(total_visible), pflay.max_rows,
          static_cast<int>(scroll));
    } else {
      const auto grid = gma2port::channel_sheet_grid(w, h, session.channel_display.columns,
                                                     session.sheet_font_size);
      const auto total_visible = gma2port::channel_visible_rows(session, show).size();
      vbar = gma2port::scrollbar_vertical_rect(
          x, y, w, h, static_cast<int>(total_visible), grid.total_cells(),
          static_cast<int>(scroll));
    }
    vbar_visible = !vbar.thumb.empty();
  }

  switch (type) {
  case SessionState::WindowType::Empty:
  case SessionState::WindowType::PagesExec:
  case SessionState::WindowType::Universes:
  case SessionState::WindowType::Smart:
  case SessionState::WindowType::Help:
  case SessionState::WindowType::CameraPool:
  case SessionState::WindowType::FormPool:
  case SessionState::WindowType::FilterPool:
  case SessionState::WindowType::MaskPool:
  case SessionState::WindowType::WorldPool:
  case SessionState::WindowType::MatricksPool:
  case SessionState::WindowType::CommandFilter:
  case SessionState::WindowType::TimecodePool:
  case SessionState::WindowType::TimecodeSlots:
  case SessionState::WindowType::TimecodeView:
  case SessionState::WindowType::Rdm:
  case SessionState::WindowType::NetworkDimmer:
  case SessionState::WindowType::SoundInput:
  case SessionState::WindowType::PluginPool:
  case SessionState::WindowType::Agenda:
  case SessionState::WindowType::CitpViewer:
  case SessionState::WindowType::PixelMapper:
  case SessionState::WindowType::Masters:
  case SessionState::WindowType::ImagePool:
  case SessionState::WindowType::ChannelPages:
    break;
  case SessionState::WindowType::ViewPool: {
    const auto grid=pool_grid_layout({x,y,w,h},session.pool_grid_for(window_cell));
    const auto header=pool_grid_header(grid);s.stroke_text_line(header.x+3,header.y+2,"VIEW POOL",t_.text_dim,9);
    for(int cell=0;cell<grid.slot_count();++cell){
      const int slot=1+session.pool_scroll_for(window_cell)+cell;
      if(slot>SessionState::UserViews::kMaxViews)break;
      const auto* v=session.user_views.find(slot);const auto q=pool_grid_rect(grid,cell);
      s.fill_rect(q.x,q.y,q.w,q.h,v?t_.panel:t_.well);s.frame_rect(q.x,q.y,q.w,q.h,v?t_.accent_dim:t_.frame);
      s.stroke_text_line(q.x+3,q.y+2,std::to_string(slot),v?t_.text:t_.text_muted,9);
      if(v){std::string name=v->name;while(!name.empty()&&stroke_text_width(name,10)>q.w-6)name.pop_back();s.stroke_text_line(q.x+3,q.y+16,name,t_.text,10);}
    }break;
  }
  case SessionState::WindowType::UnsupportedImported:
    if(w>12&&h>12){std::string msg="Unsupported imported window";
      if(window_cell<SessionState::kWindowCells&&session.window_native_types[window_cell]){
        const auto raw=session.window_native_types[window_cell];char type_code[16];std::snprintf(type_code,sizeof type_code,"0x%08X",raw);
        if(h>=27)s.stroke_text_line(x+4,y+16,type_code,t_.warn,9);
      }
      while(!msg.empty()&&stroke_text_width(msg,9)>w-8)msg.pop_back();
      s.stroke_text_line(x+4,y+4,msg,t_.warn,9);}
    break;
  case SessionState::WindowType::SequenceContent:
  case SessionState::WindowType::SequenceTracking:
    if(session.console&&window_cell<SessionState::kWindowCells)render_sequence_window(s,t_,{x,y,w,h},*session.console,session.programmer,session.sequence_windows[window_cell],type==SessionState::WindowType::SequenceContent?SequenceWindowKind::Content:SequenceWindowKind::Tracking);
    else s.stroke_text_line(x+4,y+4,"No linked sequence",t_.text_dim,10);
    break;
  case SessionState::WindowType::CommandSection:
  case SessionState::WindowType::CommandWingBar:
  case SessionState::WindowType::EncoderBar:
    if(session.console)render_control_window(s,t_,{x,y,w,h},*control_kind_of(type),*session.console,session.programmer,make_control_context(session,session.command?session.command->text():"",session.active_attribute_tab,session.active_value_layer));
    break;
  case SessionState::WindowType::DeskStatus:
  case SessionState::WindowType::SystemMonitor:
  case SessionState::WindowType::MessageCenter:
  case SessionState::WindowType::Performance:{
    static const SystemDiagnostics empty;
    if(window_cell<SessionState::kWindowCells)render_system_window(s,t_,{x,y,w,h},*system_kind_of(type),session.diagnostics?*session.diagnostics:empty,session.system_windows[window_cell]);
    break;}
  case SessionState::WindowType::LayoutPool:
    if(session.console&&window_cell<SessionState::kWindowCells)render_layout_pool(s,t_,{x,y,w,h},session.console->layouts(),session.layout_pools[window_cell],session.pool_grid_for(window_cell));
    break;
  case SessionState::WindowType::LayoutView:
    if(session.console&&window_cell<SessionState::kWindowCells)render_layout_view(s,t_,{x,y,w,h},session.console->layouts(),*session.console,session.programmer,session.layout_windows[window_cell],session.image_store);
    break;
  case SessionState::WindowType::ColorPicker:
    if(session.console&&session.programmer&&window_cell<SessionState::kWindowCells)render_color_picker_window(s,t_,{x,y,w,h},*session.console,*session.programmer,session.color_windows[window_cell]);
    break;
  case SessionState::WindowType::Clock:
  case SessionState::WindowType::RunningPlaybacks:
  case SessionState::WindowType::RunningEffects:
  case SessionState::WindowType::SequenceInfo:
    if(session.console&&window_cell<SessionState::kWindowCells)render_monitor_window(s,t_,{x,y,w,h},*session.console,session.programmer,session.monitor_windows[window_cell],*monitor_kind_of(type),monitor_metadata(session,show));
    break;
  case SessionState::WindowType::Info:
    if(session.console&&window_cell<SessionState::kWindowCells)render_info_window(s,t_,info_window_layout({x,y,w,h}),session.info_windows[window_cell],info_presentation(session,show,window_cell),session.console->info_notes());
    break;

  case SessionState::WindowType::Patch:
    patch_table(s, x, y, w, h, session);
    break;

  case SessionState::WindowType::Setup: {
    // A real shared title row with blue title + controls at the right;
    // measured on Setup Home, using the same button rectangles for hits.
    s.fill_rect(x,y,w,h,t_.background);
    s.rounded_frame(x,y,w,h,4,t_.accent_dark);
    for(std::size_t i=0;i<kSetupBarCount;++i) {
      const auto q=setup_bar_rect(x+1,y+1,w-2,i);
      const gma2port::Rect r{q.x,q.y,q.w,q.h};
      if(r.empty()) continue;
      const auto item=setup_bar_item(i);
      if(item==SetupBarItem::Close){dialog_close_tile(s,r,t_);continue;}
      if(item==SetupBarItem::Setup) {
        std::string title="Setup";
        // When Home covers the command line, its own header must still
        // convey the explicit rejection from unsupported menu entries.
        if(!session.response_ok&&session.response&&*session.response)
          title+="\n"+std::string(session.response);
        dialog_tile(s,r,title,t_,true,true,false,true);
      } else {
        const bool available=item==SetupBarItem::SetupHome||item==SetupBarItem::Backup;
        const std::string_view label=item==SetupBarItem::SetupHome?
            "Setup\nHome":setup_bar_label(item);
        dialog_tile(s,r,label,t_,available,false,false);
        s.rounded_frame(r.x,r.y,r.w,r.h,std::max(1,std::min(5,r.h/5)),
                        available?0x3046f0u:t_.frame);
      }
    }
    const auto content = setup_content_rect(x, y, w, h);
    const int body_y = content.y;
    const int body_h = content.h;
    if (body_h <= 4)
      break;
    // §A7 says the dialog's main content is section D's tree, and until now the LIVE renderer drew
    // only the patch table -- the tree existed solely in Ui::render, which the application never
    // calls. So the window an operator saw was not the dialog the spec describes.
    switch (session.setup_tab) {
    case SessionState::SetupTab::Schedule: {
      for (std::size_t i = 0; i < 2; ++i) {
        const auto button = setup_schedule_button_rect(content, i);
        const bool allowed = i != 0 || session.patch_mode == PatchMode::Full;
        s.fill_rect(button.x, button.y, button.w, button.h, allowed ? t_.panel : t_.background);
        s.frame_rect(button.x, button.y, button.w, button.h, t_.frame);
        s.text(button.x + 4, button.y + 5, i == 0 ? "Add Fixture" : "Fixture Types",
               allowed ? t_.text : t_.text_muted, 1);
      }
      s.text(content.x + 302, body_y + 7, patch_mode_name(session.patch_mode), t_.text_dim, 1);
      const auto table = setup_schedule_table_rect(content);
      if (table.h > 44)
        patch_table(s, table.x, table.y, table.w, table.h, session);
      break;
    }
    case SessionState::SetupTab::Types: {
      const auto layout = fixture_catalog_layout(content);
      const auto draw_button = [&](const SetupBarRect& rect, std::string label, bool active = false) {
        if (rect.w <= 0 || rect.h <= 0)
          return;
        s.fill_rect(rect.x, rect.y, rect.w, rect.h, active ? t_.accent_dark : t_.panel);
        s.frame_rect(rect.x, rect.y, rect.w, rect.h, t_.frame);
        while (!label.empty() && Surface::text_width(label, 1) > rect.w - 6)
          label.pop_back();
        s.text(rect.x + 3, rect.y + 5, label, active ? t_.well : t_.text, 1);
      };
      if (!session.setup_type_detail_id.empty()) {
        draw_button(layout.back, "Fixture Types");
        draw_button(layout.previous, "<");
        draw_button(layout.next, ">");
        const auto details = fixture_catalog_detail_rows(session.setup_type_detail_id);
        const int first = fixture_catalog_scroll(session.setup_type_detail_scroll, 0,
                                                  details.size(), layout.visible);
        s.stroke_text_line(layout.rows_x, body_y + 26,
            "PROFILE DETAIL (read only) " + std::to_string(first + 1) + "-" +
            std::to_string(std::min(details.size(), static_cast<std::size_t>(first + layout.visible))) +
            " / " + std::to_string(details.size()), t_.accent_dark, 10);
        for (int i = 0; i < layout.visible && static_cast<std::size_t>(first + i) < details.size(); ++i) {
          const int ry = layout.rows_y + i * layout.row_h;
          s.fill_rect(layout.rows_x, ry, layout.rows_w, layout.row_h,
                      i % 2 ? t_.background : t_.well);
          auto label = details[static_cast<std::size_t>(first + i)];
          if (Surface::text_width(label, 1) > layout.rows_w - 8) {
            while (!label.empty() && Surface::text_width(label + "...", 1) > layout.rows_w - 8)
              label.pop_back();
            if (layout.rows_w >= 26)
              label += "...";
          }
          s.text(layout.rows_x + 4, ry + 4, label, t_.text, 1);
        }
        break;
      }
      draw_button(layout.back, "Patch Schedule");
      draw_button(layout.filter, session.setup_type_query.empty()
                      ? "Search manufacturer / type / mode" : session.setup_type_query,
                  session.setup_type_filter_edit);
      draw_button(layout.diagnostics, "Diagnostics " +
                        std::to_string(session.fixture_library_diagnostics.size()),
                  session.setup_type_diagnostics);
      draw_button(layout.previous, "<");
      draw_button(layout.next, ">");
      const auto rows = fixture_catalog_entries(session.setup_type_query, show.fixture_types);
      const auto total = session.setup_type_diagnostics
                             ? session.fixture_library_diagnostics.size() : rows.size();
      const int first = fixture_catalog_scroll(session.setup_type_scroll, 0, total, layout.visible);
      const std::string intent = session.setup_type_diagnostics ? "LIBRARY SOURCES / WARNINGS"
          : session.setup_type_target_fixture == 0 ? "ADD FIXTURE - choose type / From Library"
          : session.setup_type_target_fixture > 0 ? "CHANGE FIXTURE TYPE - choose type"
          : "FIXTURE TYPES - click to inspect channel metadata";
      std::string heading = intent + "  (" + std::to_string(total) + ")";
      if (total)
        heading += "  " + std::to_string(first + 1) + "-" +
                   std::to_string(std::min(total, static_cast<std::size_t>(first + layout.visible)));
      s.stroke_text_line(layout.rows_x, body_y + 26, heading, t_.accent_dark, 10);
      for (int i = 0; i < layout.visible && static_cast<std::size_t>(first + i) < total; ++i) {
        const auto index = static_cast<std::size_t>(first + i);
        const int ry = layout.rows_y + i * layout.row_h;
        s.fill_rect(layout.rows_x, ry, layout.rows_w, layout.row_h,
                    i % 2 ? t_.background : t_.well);
        std::string label = session.setup_type_diagnostics ? session.fixture_library_diagnostics[index]
                                                           : rows[index].label;
        if (Surface::text_width(label, 1) > layout.rows_w - 8) {
          while (!label.empty() && Surface::text_width(label + "...", 1) > layout.rows_w - 8)
            label.pop_back();
          if (layout.rows_w >= 26)
            label += "...";
        }
        s.text(layout.rows_x + 4, ry + 4, label,
               session.setup_type_diagnostics
                   ? (session.fixture_library_diagnostics[index].starts_with("Library: ") ? t_.text_dim : t_.warn) :
               rows[index].profile ? t_.text : t_.text_dim, 1);
      }
      if (!total)
        s.text(layout.rows_x, layout.rows_y,
               session.setup_type_diagnostics ? "No diagnostics" : "No matching profile",
               t_.text_dim, 1);
      break;
    }
    case SessionState::SetupTab::Network:
    case SessionState::SetupTab::Patch:
    default: {
      const auto l=setup_layout(x+2,body_y+2,w-4,body_h-4);
      const std::array<std::string,kSetupColumnCount> subtitles{
        show.show_name.empty()?"Untitled":show.show_name,
        "gma2-port", "Local profile",
        session.protocol?std::string("Output: ")+session.protocol:(session.input?"Input enabled":"No DMX I/O")
      };
      draw_setup_tree(s,t_,l,subtitles);
      break;
    }
    }
    break;
  }

  case SessionState::WindowType::Dmx:
    dmx_monitor(s, x, y, w, h, session, static_cast<int>(scroll));
    break;

  // A8: three separate playback windows. Each draws its OWN kind, so the header names what the
  // window is and a cell can behave differently -- an Action Buttons cell is not a fader cell.
  case SessionState::WindowType::Playback:
  case SessionState::WindowType::PlaybackBig:
  case SessionState::WindowType::PlaybackSmall:
  case SessionState::WindowType::ActionButtons: {
    if(session.executors&&session.executors->addressing()==ExecutorAddressing::NativeButtons){s.stroke_text_line(x+4,y+4,"Native fader/button namespace not imported",t_.warn,10);break;}
    const auto kind = type == SessionState::WindowType::PlaybackBig
                          ? gma2port::PlaybackWindowKind::PlaybackBig
                      : (type == SessionState::WindowType::PlaybackSmall || type == SessionState::WindowType::Playback)
                          ? gma2port::PlaybackWindowKind::PlaybackSmall
                          : gma2port::PlaybackWindowKind::ActionButtons;
    const int th = std::max(8, std::min(Theme::kLabelH, h / 8));
    s.stroke_text_line(x + 6, y + 4, std::string(gma2port::playback_window_name(kind)) +
                       " P" + std::to_string(session.playback_page(kind)) +
                       (session.executor_bank_two ? " B2" : " B1"), t_.accent, th);
    // ONE cell geometry shared with the click handler (playback_cell_rect): the block gap belongs to
    // the block, so every cell of block k sits on one baseline and a press resolves the painted cell.
    const auto& pset = session.playback_settings.at(static_cast<std::size_t>(kind));
    // The page the window acts on: Floating follows the live current page, Select Page is fixed.
    // The SAME effective page the click handler uses decides which bank slice the cells show.
    const std::size_t bank_size = session.executors != nullptr ? session.executors->size() : 0;
    std::size_t drawn = 0;
    for (std::size_t i = 0; i < gma2port::kPlaybackPageCells; ++i) {
      const auto cr = gma2port::playback_cell_rect(x, y, w, h, kind, i);
      if (cr.w <= 0)
        break;
      const int cx = cr.x;
      const int cy = cr.y;
      const std::size_t bank_i = session.playback_slot_at(kind,i);
      s.frame_rect(cr.x, cr.y, cr.w, cr.h, t_.frame);
      // §A8: the settings must be OBSERVABLE, not just stored. An Action Buttons window with
      // Direct Action ON is armed -- a press would run the assigned action -- so it is marked; with
      // Direct Action OFF the same cell is a status readout. Colouring it from the same
      // playback_press_runs() the click handler uses is what keeps the picture and the behaviour
      // from drifting apart.
      const bool armed =
          gma2port::playback_press_runs(kind, session.playback_settings.at(
                                                  static_cast<std::size_t>(kind)));
      if (armed && kind == gma2port::PlaybackWindowKind::ActionButtons)
        s.frame_rect(cr.x, cr.y, cr.w, cr.h, t_.warn);
      // A fader window draws a level bar from the REAL executor bank value (same index the page
      // maps to); Action Buttons has NO fader -- it draws a button body.
      bool button_on = false;
      double level = 0.0;
      if (bank_i < bank_size) {
        const auto& ex = session.executors->executors()[bank_i];
        button_on = session.console ? session.console->sequence_active(ex.sequence) : ex.button_on;
        level = ex.sequence>0||ex.group_master>0?session.executors->fader(bank_i):0.0;
      }
      if (kind != gma2port::PlaybackWindowKind::ActionButtons) {
        // Top strip = the Go button; below it the fader track fills to the real level. The old
        // `bar_h / 2` painted 50% for every cell regardless of the bank, so a fader move changed
        // nothing inside the cell.
        const auto cbtn = gma2port::playback_cell_button(cr);
        s.fill_rect(cbtn.x, cbtn.y, cbtn.w, cbtn.h,
                    button_on ? t_.accent : t_.panel);
        s.frame_rect(cbtn.x, cbtn.y, cbtn.w, cbtn.h, t_.accent_dark);
        const int bar_h = std::max(1, cr.h - cbtn.h - 8);
        const int bar_x = cx + 3;
        const int bar_y = cy + cbtn.h + 5;
        s.fill_rect(bar_x, bar_y, 8, bar_h, t_.well);
        const int fill = gma2port::playback_fader_fill(bar_h, level);
        if (fill > 0)
          s.fill_rect(bar_x, bar_y + bar_h - fill, 8, fill, t_.accent);
      }
      const int display_number=(kind==PlaybackWindowKind::ActionButtons?101:1)+(session.executor_bank_two?15:0)+static_cast<int>(i);
      s.stroke_text_line(cx + 4, cy + 3, std::to_string(display_number), t_.text, th);
      if(bank_i<bank_size){
        const auto& e=session.executors->executors()[bank_i];
        const auto caption=[&](int dy,std::string name,std::uint32_t color){
          if(dy+th>=cr.h)return;
          while(!name.empty()&&stroke_text_width(name,th)>cr.w-8)name.pop_back();
          if(!name.empty())s.stroke_text_line(cx+4,cy+dy,name,color,th);
        };
        if(e.sequence>0){caption(16,e.label.empty()?"Sequence "+std::to_string(e.sequence):e.label,button_on?t_.well:t_.text);
          if(session.console)if(const int cue=session.console->current_cue_of(e.sequence);cue>0){
            std::string label="Cue "+std::to_string(cue);if(const auto* found=session.console->find_cue(e.sequence,cue);found&&!found->label.empty())label+=" "+found->label;
            caption(16+th,label,t_.text_dim);
          }
          if(kind==PlaybackWindowKind::ActionButtons)caption(std::max(16+th*2,cr.h-th-3),(e.native_record_present&&!e.native_controls_verified)?"Local Go":button_function_name(e.button_function),t_.text_dim);
        }else if(e.group_master>0){caption(16,e.label.empty()?"Group "+std::to_string(e.group_master):e.label,t_.text);caption(16+th,"Group Master",t_.text_dim);}
        else if(e.native_occupied){caption(16,"Native unavailable",t_.warn);caption(16+th,"Class "+std::to_string(e.native_target_class),t_.text_dim);}
        else if(kind==PlaybackWindowKind::ActionButtons||e.native_record_present)caption(16,"Empty",t_.text_dim);
      }else if(kind==PlaybackWindowKind::ActionButtons)s.stroke_text_line(cx+4,cy+16,"Unavailable",t_.text_dim,th);
      ++drawn;
    }
    // Action Buttons: the Direct Action switch is drawn in the header and hit-tested by the click
    // handler, so the setting that decides whether a press runs is reachable from the GUI.
    if (kind == gma2port::PlaybackWindowKind::ActionButtons) {
      const auto rr = gma2port::playback_direct_action_rect(x, y, w);
      const bool da = pset.direct_action;
      s.fill_rect(rr.x, rr.y, rr.w, rr.h, da ? t_.warn : t_.panel);
      s.frame_rect(rr.x, rr.y, rr.w, rr.h, t_.accent_dim);
      s.stroke_text_line(rr.x + 3, rr.y + 1, da ? "Direct Action: On" : "Direct Action: Off",
                         da ? t_.well : t_.text, th);
    }
    if (drawn == 0)
      s.stroke_text_line(x + 6, y + 20, "no executors", t_.text_dim, th);
    // §B1: the executor editor. A TEMPORARY editor, not a row context menu, and it names the six
    // actions the spec lists. Drawn here so it cannot be a model that no pixel reaches -- the same
    // "drawn but dead" failure these six names had until now: they existed as strings and nothing in
    // the program opened them.
    if (session.executor_editor != SessionState::kNoExecutor) {
      const int ew = std::min(w - 12, 210);
      const int eh = 6 + static_cast<int>(gma2port::kExecutorEditorActionCount) * 15 + 8;
      const int ex = x + (w - ew) / 2;
      const int ey = y + (h - eh) / 2;
      s.fill_rect(ex, ey, ew, eh, t_.panel);
      s.frame_rect(ex, ey, ew, eh, t_.warn);
      s.stroke_text_line(ex + 5, ey + 4,
                         "EXECUTOR " + std::to_string(session.executor_editor + 1), t_.warn, th);
      for (std::size_t a = 0; a < gma2port::kExecutorEditorActionCount; ++a) {
        const int ay = ey + 4 + 15 + static_cast<int>(a) * 15;
        s.fill_rect(ex + 4, ay, ew - 8, 13, t_.well);
        s.stroke_text_line(ex + 8, ay + 2, gma2port::executor_editor_action_name(a), t_.text, th);
      }
    }
    break;
  }

  case SessionState::WindowType::FixtureSheet: {
    // Fixture number, patch address and level. `scroll` skips rows so a window shorter than the
    // rig is navigable instead of cutting the list off at whatever fits.
    if (patch_items.empty()) {
      s.text(x + 6, y + 6, "no fixtures patched", t_.text_dim, 1);
      break;
    }
    // §B2: selection is visible, and the geometry comes from fixture_sheet_layout() so the row the
    // user clicks is the row that highlights.
    // §A2 Attribute columns (A/B #12): one column per attribute after Dimmer, built before either
    // style branch so the Vertical transpose shows the same attribute rows as the Horizontal columns.
    const auto follow=fixture_follow_mask(session);
    std::vector<gma2port::AttributeColumn> attr_cols;
    if (session.console != nullptr) {
      attr_cols = gma2port::build_attribute_columns(follow.attempted&&follow.ok&&follow.restrict_attrs?
          follow.inventory:fixture_attribute_inventory(session));
    }
    // Feature Sort (manual key_of_sheet_options_display): move the current feature's attribute
    // columns next to the name (right after Dimmer) instead of reordering fixture rows.
    if (session.fixture_display.feature_sort && !attr_cols.empty())
      attr_cols = gma2port::feature_sort_columns(
          attr_cols, gma2port::Workspace::tab_label(session.active_attribute_tab));
    // §A2 Sheet Style: Vertical is "fixtures as columns and Attributes as rows". Drawn as its own
    // transpose layout so a click resolves a column, not a row; the horizontal path below is untouched.
    if (session.fixture_display.style == gma2port::FixtureDisplay::Style::Vertical) {
      const auto v = gma2port::fixture_vertical_layout(x, y, w, h,
                                                       session.fixture_display.columns,
                                                       session.sheet_font_size);
      const int vth = std::max(7, std::min(Theme::kLabelH, v.row_h - 2));
      if (v.max_cols <= 0 || v.max_rows <= 0) {
        s.stroke_text_line(x + 6, y + 3, "no room for fixture columns", t_.text_dim, vth);
        break;
      }
      // ONE ordered fixture list for both styles and the click handler: Fixture Sort -> Feature
      // Sort -> Active/Prog Only -> Mask (Local) -> Layer Mask. Vertical used to skip Feature Sort
      // and every filter, so it drew rows the horizontal sheet hid and a click hit the wrong column.
      const std::vector<std::size_t> vorder = gma2port::fixture_visible_rows(session, show);
      const std::size_t vscroll = scroll;
      // Fixture id strip: one heading per visible fixture column.
      for (int c = 0; c < v.max_cols; ++c) {
        const std::size_t slot = vscroll + static_cast<std::size_t>(c);
        if (slot >= vorder.size())
          break;
        const int cx = gma2port::fixture_vertical_column_x(v, x, c);
        const auto& number = patch_items[vorder[slot]].number;
        if (fixture_is_selected(session, std::atoi(number.c_str())))
          s.fill_rect(cx, y, std::min(v.col_w, x + w - cx), v.header_h, t_.tab_selected);
        s.stroke_text_line(cx + 2, y + 3, fixture_id_cell(session, number), t_.text, vth);
      }
      // Value rows: Dimmer, then each attribute column of the horizontal sheet as a row.
      std::vector<std::string> row_labels;
      row_labels.push_back("Dimmer");
      for (const auto& col : attr_cols)
        row_labels.push_back(col.heading);
      for (int r = 0; r < v.max_rows && static_cast<std::size_t>(r) < row_labels.size(); ++r) {
        const int ry = v.rows_top + r * v.row_h;
        s.stroke_text_line(x + 4, ry + 1, row_labels[static_cast<std::size_t>(r)], t_.text_dim,
                           vth);
        for (int c = 0; c < v.max_cols; ++c) {
          const std::size_t slot = vscroll + static_cast<std::size_t>(c);
          if (slot >= vorder.size())
            break;
          const std::size_t idx = vorder[slot];
          if (idx >= patch_items.size())
            break;
          const int cx = gma2port::fixture_vertical_column_x(v, x, c);
          if (cx + 8 > x + w)
            break;
          const int fx = std::atoi(patch_items[idx].number.c_str());
          std::string cell = "-";
          if (session.programmer != nullptr && fx > 0) {
            for (const auto& val : session.programmer->values()) {
              if (val.number != fx || !val.is_fixture)
                continue;
              if (r == 0 && val.attribute.empty()&&mask_attribute_visible(follow,fx,"dim")) {
                const int lvl = static_cast<int>(val.percent * 255.0 / 100.0 + 0.5);
                cell = gma2port::readout_text(session.readout, lvl);
                break;
              }
              if (r > 0 && mask_attribute_visible(follow,fx,val.attribute)&&
                  (val.attribute==attr_cols[static_cast<std::size_t>(r-1)].attributes[0]||
                   (follow.attempted&&follow.ok&&follow.restrict_attrs&&
                    std::any_of(attr_cols[static_cast<std::size_t>(r-1)].attributes.begin(),attr_cols[static_cast<std::size_t>(r-1)].attributes.end(),
                        [&](const auto& a){return mask_attr_key(a)==mask_attr_key(val.attribute);})))) {
                cell = gma2port::readout_text(gma2port::Readout::Percent,
                                              static_cast<int>(val.percent * 255.0 / 100.0 + 0.5));
                break;
              }
            }
          }
          s.stroke_text_line(cx + 2, ry + 1, cell, t_.text, vth);
        }
      }
      static bool logged_vertical = false;
      if (!logged_vertical) {
        std::fprintf(stderr, "fixture: vertical style (%d columns, %d rows)\n", v.max_cols,
                     v.max_rows);
        logged_vertical = true;
      }
      break;
    }
    auto flay = gma2port::fixture_sheet_layout(y, h, session.sheet_font_size);
    const int lh = flay.row_h;
    // §A2 Display Font: the text height IS the font size (bounded by the row), not a fixed 15.
    const int th = std::max(7, std::min(session.sheet_font_size > 0 ? session.sheet_font_size
                                                                     : Theme::kLabelH,
                                         lh - 2));
    // The cell width comes from what the WINDOW can hold, not from a fixed 56 px. Measured on the real
    // sheet: eleven features at 56 px want 872 px and this window is 563, so the fixed width drew one
    // column and let ten fall off the break -- the frame logged eleven columns and painted one. Columns
    // that do not fit are dropped from the LIST, so the log and the picture agree.
    // Count first, width second. Asking for a width and then comparing it with a minimum answers the
    // wrong question: eleven columns at 32 px is not "too narrow to draw", it is "three columns too
    // many". The list is cut to what fits at a legible minimum, then the cells take the room that is
    // left (capped at the readable width so a wide window does not stretch them).
    constexpr int kMinCellW = 34;
    // The LEVEL column's own offset is 200 px, which in a narrow window (the default six-window grid
    // gives the sheet 238 px) leaves 32 px -- so the old fixed offset meant NO attribute column could
    // ever be drawn in the default layout, and the frame logged eleven while painting none. The offset
    // is a preference, not a fact: when the window cannot hold it, the level column moves left to just
    // past the address text and the attribute columns take the room that frees up. Below a floor the
    // sheet keeps the wide level column and drops the attributes, because two unreadable columns are
    // worse than one readable one.
    constexpr int kNarrowLevelOffset = 96;
    if (w - flay.level_offset - 6 < kMinCellW && w - kNarrowLevelOffset - 6 >= kMinCellW)
      flay.level_offset = kNarrowLevelOffset;
    const int room = w - flay.level_offset - 6;
    // §A2 Tools ScrollBar horizontal: when the option is on, the attribute columns keep their
    // readable width and the ones that do not fit are scrolled into view by the bar instead of
    // being dropped. The table then really overflows, which is exactly what the manual describes
    // ("The scroll bar is only visible if it is needed"). Off keeps the previous fitted layout.
    const bool hscroll_on = session.sheet_scrollbar_horizontal;
    std::size_t hfirst = 0;
    std::size_t hshown = attr_cols.size();
    if (room < kMinCellW) {
      attr_cols.clear(); // not even one legible column: draw the sheet without them
    } else if (hscroll_on) {
      // Same layout the hit test uses (fixture_hscroll_layout), so the bar the sheet draws, the
      // header it prints and the bar a click hits are one geometry.
      const int saved_level = flay.level_offset;
      (void)saved_level;
      const auto hl = gma2port::fixture_hscroll_layout(session, w);
      if (hl.cell_w <= 0 || hl.visible == 0) {
        attr_cols.clear();
      } else {
        flay.attribute_width = hl.cell_w;
        hshown = hl.visible;
        hfirst = static_cast<std::size_t>(std::max(
            0, std::min(session.fixture_hscroll,
                        std::max(0, static_cast<int>(attr_cols.size()) -
                                        static_cast<int>(hshown)))));
        const std::size_t end =
            std::min(attr_cols.size(), hfirst + hshown);
        if (hfirst >= attr_cols.size())
          attr_cols.clear();
        else
          attr_cols = std::vector<gma2port::AttributeColumn>(
              attr_cols.begin() + static_cast<std::ptrdiff_t>(hfirst),
              attr_cols.begin() + static_cast<std::ptrdiff_t>(end));
      }
    } else {
      const auto max_cols = static_cast<std::size_t>(room / kMinCellW);
      if (attr_cols.size() > max_cols)
        attr_cols.resize(max_cols);
      const int fit_w = gma2port::attribute_fit_cell_width(
          flay.level_offset, w, static_cast<int>(attr_cols.size()), flay.attribute_width,
          kMinCellW);
      if (fit_w <= 0) {
        attr_cols.clear();
      } else {
        flay.attribute_width = fit_w;
      }
    }
    flay.attribute_offsets = gma2port::attribute_column_offsets(
        flay.level_offset, static_cast<int>(attr_cols.size()), flay.attribute_width);
    // Render-site evidence for the horizontal bar: which slice of attribute columns this frame
    // actually draws, so a scroll of one column has an observable effect.
    if (hscroll_on) {
      static std::string last_hs;
      const auto hl_log = gma2port::fixture_hscroll_layout(session, w);
      const std::string hs = "first=" + std::to_string(hfirst) + " shown=" + std::to_string(hshown) +
                             " cell=" + std::to_string(flay.attribute_width) +
                             " total=" + std::to_string(hl_log.total) + "/" +
                             std::to_string(hl_log.visible);
      if (hs != last_hs) {
        std::fprintf(stderr, "fixture-hscroll: %s\n", hs.c_str());
        last_hs = hs;
      }
    }
    // The heading names the columns that are actually drawn, at the SAME coordinates as their data.
    // The desk's own header is ID F/C | Name | Dimmer | <attributes> (OCR of the A/B frame), and every
    // part of it that this sheet draws now has its own heading.
    //
    // The Title Buttons share this header band. Compute the heading area ONCE from the headings
    // themselves (not a guessed constant), so the buttons start where the headings end and can never
    // be painted over "Dimmer"/"Name" -- the audit saw both on top of each other at the 238 px
    // default width. The same `heading_right` is computed in the click handler, so a button's rect
    // and the rect a press tests are one geometry.
    const int name_x = x + 6 + gma2port::stroke_text_width(std::string(10, ' '), th);
    const int dimmer_x = x + 6 + flay.level_offset;
    const int heading_right = gma2port::fixture_header_heading_right(x, th, flay.level_offset);
    s.stroke_text_line(x + 6, y + 3, "ID", t_.text_dim, th);
    s.stroke_text_line(name_x, y + 3, "Name", t_.text_dim, th);
    // Dimmer heads the level column; it is the only attribute the sheet gives a fixed column, and its
    // heading must be there or the level column looks like part of the name.
    s.stroke_text_line(dimmer_x, y + 3, "Dimmer", t_.text_dim, th);
    // Evidence for the header itself, not just for the columns: the defect this replaces was a heading
    // that named columns the sheet did not draw ("ADDRESS" with no address column, no "Dimmer" over the
    // level column), and only the drawn text can show that is gone.
    {
      std::string hdr = "ID|Name|Dimmer";
      for (const auto& c : attr_cols)
        hdr += "|" + c.heading;
      static std::string last_hdr = "\x01";
      if (hdr != last_hdr) {
        std::fprintf(stderr, "fixture-sheet-header: %s\n", hdr.c_str());
        last_hdr = hdr;
      }
    }
    const auto title_layout = gma2port::fixture_title_layout(session, window_cell, x, y, w, th,
                                                               heading_right);
    const int first_button = title_layout.buttons.empty() ? x + w : title_layout.buttons.front().x;
    // Column headings from the same offsets the values use, so a heading cannot drift off its column.
    // A heading is limited to the heading area: when the window is narrow the Title Buttons own the
    // right side, and an attribute heading crossing them would recreate the overlap.
    for (std::size_t c = 0; c < attr_cols.size() && c < flay.attribute_offsets.size(); ++c) {
      const int cx = x + 6 + flay.attribute_offsets[c];
      const int hw = gma2port::stroke_text_width(attr_cols[c].heading, th);
      if (cx + hw > x + w || cx + hw > first_button)
        continue; // out of window / under the button strip: no heading is better than an overlap
      s.stroke_text_line(cx, y + 3, attr_cols[c].heading, t_.text_dim, th);
    }
    // Render-site evidence: which attribute columns this frame drew, in order.
    {
      std::string drawn_cols;
      for (const auto& c : attr_cols)
        drawn_cols += "[" + c.feature + "]";
      static std::string last_cols = "\x01";
      if (drawn_cols != last_cols) {
        std::fprintf(stderr, "fixture-attribute-columns(w=%d,room=%d): %s\n", w, room,
                     drawn_cols.empty() ? "(none)" : drawn_cols.c_str());
        last_cols = drawn_cols;
      }
    }
    // §A2 Title Buttons: drawn INSIDE the header band from the shared geometry (fixture_title_layout)
    // that the click handler uses. The old code drew right-aligned over the headings (the audit saw
    // "Dimmer" and buttons on top of each other at 238 px) and drew them BEFORE the LEVEL heading.
    // Now: headings occupy the left part up to the first button, buttons are clipped to [first..right]
    // with no overlap, and both the painter and the hit test read the same rects.
    {
      const auto& tlay = title_layout;
      for (const auto& b : tlay.buttons) {
        const bool active = b.label == "Fixture Sort" ? session.fixture_display.fixture_sort
                            : b.label == "Feature Sort" ? session.fixture_display.feature_sort : true;
        s.fill_rect(b.x, b.y, b.w, b.h, active ? t_.tab_selected : t_.well);
        s.frame_rect(b.x, b.y, b.w, b.h, t_.accent_dark);
        s.stroke_text_line(b.x + 2, b.y + 1, b.label, t_.text, th);
      }
      // Render-site evidence: which buttons the header drew and where the heading area stopped.
      static std::string last_drawn = "\x01";
      std::string drawn;
      for (const auto& b : tlay.buttons)
        drawn += "[" + b.label + "]";
      const std::string ev =
          drawn + "@" + std::to_string(tlay.heading_edge) + " w=" + std::to_string(w);
      if (ev != last_drawn) {
        std::fprintf(stderr, "fixture-title-buttons: %s (heading_edge=%d w=%d)\n",
                     drawn.empty() ? "(none)" : drawn.c_str(), tlay.heading_edge, w);
        last_drawn = ev;
      }
    }
    // §A2 Fixture Sort: the manual says selected fixtures come first IN SELECTION ORDER. The order is
    // computed once per frame through the same pure function a test uses, so "the row that is drawn"
    // and "the row a click hits" cannot disagree -- sel_row keeps indexing the UNSORTED list, which is
    // why the mapping below is explicit rather than implied.
    // ONE ordered row list, shared with the click handler (fixture_visible_rows): Fixture Sort ->
    // Feature Sort -> Active/Prog Only -> Mask (Local) -> Layer Mask. Computing the order and
    // filters separately at the click site is what made a click select fitems[frow] -- the
    // UNSORTED entry -- when the picture showed only one sorted/filtered fixture.
    const std::vector<std::size_t> order = fixture_visible_rows(session, show);

    std::map<std::uint16_t,std::vector<std::uint8_t>> output_frames;
    for (int i = 0; i < flay.max_rows; ++i) {
      const std::size_t slot = scroll + static_cast<std::size_t>(i);
      if (slot >= order.size())
        break;
      const std::size_t idx = order[slot];
      if (idx >= patch_items.size())
        break;
      const int ry = flay.rows_top + i * lh;
      if (ry + lh > y + h)
        break;
      const auto& e = patch_items[idx];
      const bool selected = fixture_is_selected(session, std::atoi(e.number.c_str()));
      if (selected)
        s.fill_rect(x + 2, ry, w - 4, lh, t_.tab_selected);
      // §A2 Display Fixture ID / Channel ID: the ID column prints the show's stored ids when either
      // switch is on (manual: same number once, differing numbers as "FixtureID:ChannelID"), the dense
      // row number when both are off.
      std::string row = fixture_id_cell(session, e.number);
      while (row.size() < 10) row += ' ';
      // §A2 Namefield: the fixture's NAME is its own display switch. Off leaves the row to the
      // number and columns, which is what an operator reading a rig by number wants.
      //
      // The name comes from the PATCH TABLE, not from the pool item: a pool item's second field is the
      // DMX destination ("U1 @ 1 +11"), which is what the Name column used to print -- an address under
      // a "Name" heading. Falls back to the destination only when the show carried no name, so a row is
      // still identifiable instead of blank.
      if (session.fixture_display.namefield) {
        std::string name_text;
        int fno = 0;
        for (char c : e.number) {
          if (c < '0' || c > '9')
            break;
          fno = fno * 10 + (c - '0');
        }
        if (session.console != nullptr)
          if (const auto* pe = session.console->patch().find(fno))
            name_text = pe->name;
        row += name_text.empty() ? e.name : name_text;
      }
      // §A2: the sheet's own heading promises a LEVEL column, and until now the column was never
      // drawn -- the header said "FIXTURE ADDRESS LEVEL" over two columns of data. The level comes
      // from the programmer's real values, never from a made-up default: a fixture with nothing
      // staged shows a dash, which is a different statement from "0%".
      //
      // Drawn in its OWN column at a fixed x, not appended to the address string. Appending measured
      // the defect exactly: "U1 @ 1 +7100%", where the footprint "+7" and the level "100%" became one
      // number that reads as 7100. A column whose position depends on the width of the column before it
      // is not a column.
      const int level_x = x + 6 + flay.level_offset;
      // (released_level is set below from the programmer's released map)
      const auto preset_fmt = [&]() {
        switch (session.fixture_display.preset_readout) {
        case gma2port::FixtureDisplay::PresetReadout::Names:
          return gma2port::Programmer::PresetReadoutFormat::Names;
        case gma2port::FixtureDisplay::PresetReadout::NumbersAndNames:
          return gma2port::Programmer::PresetReadoutFormat::NumbersAndNames;
        case gma2port::FixtureDisplay::PresetReadout::Numbers:
        default:
          return gma2port::Programmer::PresetReadoutFormat::Numbers;
        }
      }();
      std::string level = "-";
      int level_8bit = -1; // -1 = nothing staged; the Symbol Output square treats this as empty
      int fx = 0;          // fixture number, also used by Cue Colors below
      bool released_level = false;
      // (set when the value comes from the programmer's released map: painted dim, as on the desk)
      {
        try {
          fx = std::stoi(e.number);
        } catch (const std::exception&) {
          fx = 0;
        }
        if (fx > 0 && session.programmer != nullptr&&mask_attribute_visible(follow,fx,"dim")) {
          const auto vals = session.programmer->values();
          const auto& rel = session.programmer->released_values();
          for (const auto& v : vals) {
            // A LEVEL column means the DIMMER level. Taking any value for the fixture made
            // `Fixture 1 At Red Full` print 100% in the level column, which reads as "dimmer at full" --
            // measured on a live run, so the filter is on the attribute being empty, not on the value
            // merely existing. Colour and other attributes live in the programmer panel, not here.
            if (v.number == fx && v.is_fixture && v.attribute.empty()) {
              // Printed through the Readout MODEL, not a fixed "%d%%": the Display tab documents
              // seven readouts and this column was hardcoded to Percent, so choosing Hex or Decimal
              // changed nothing here. The programmer stores a PERCENT, so it is converted to the
              // 8-bit level the readout formats (the same 0..255 scale the DMX wire uses).
              const int lvl = static_cast<int>(v.percent * 255.0 / 100.0 + 0.5);
              level = gma2port::readout_text(session.readout, lvl);
              level_8bit = lvl;
              const int pkey = session.programmer->dimmer_preset_of(fx);
              if (pkey != 0)
                level = session.programmer->preset_readout_text(pkey, preset_fmt);
              // A released value (Clear once, still printed until the second Clear) is DIMMED on
              // the desk. The port kept it in `values()` but painted it like a live value, so the
              // audit saw 138 red pixels where the desk showed 54 on the same state.
              released_level = rel.find(fx) != rel.end();
              break;
            }
          }
        }
      }
      // Render-site evidence for §A2: what matters is what the renderer hands to the text painter.
      // §A2: the attribute cells, drawn at the offsets computed above. A fixture with nothing staged for
      // an attribute prints "-", never a borrowed number: the cell shows what the programmer holds for
      // THAT attribute, and an empty cell is information.
      for (std::size_t c = 0; c < attr_cols.size() && c < flay.attribute_offsets.size(); ++c) {
        const int cx = x + 6 + flay.attribute_offsets[c];
        if (cx + 20 > x + w)
          break;
        auto visible_column=attr_cols[c];
        if(follow.attempted&&follow.ok&&follow.restrict_attrs){
          visible_column.attributes.erase(std::remove_if(visible_column.attributes.begin(),visible_column.attributes.end(),
              [&](const auto& attr){return !mask_attribute_visible(follow,fx,attr);}),visible_column.attributes.end());
          if(visible_column.attributes.empty())continue;
        }
        // A feature absent from a patched fixture's profile is an empty cell. Zero intensity
        // and unprogrammed supported attributes are not empty fixture rows.
        if (session.fixture_display.hide_empty && session.console != nullptr && fx > 0) {
          const auto& patch = session.console->patch();
          if (const auto* entry = patch.find(fx)) {
            bool present = false;
            for (int off = 0; off < static_cast<int>(entry->footprint); ++off)
              if (gma2port::feature_of_attribute(patch.channel_attribute_of(fx, off)) == attr_cols[c].feature) {
                present = true;
                break;
              }
            // Unknown mapping must not conceal possible data; explicit mapped/profile-backed
            // fixtures can safely hide unsupported feature cells.
            if (const auto* profile = find_profile(patch.type_of(fx))) {
              for (const auto& slot : profile->slots)
                if (gma2port::feature_of_attribute(slot.name) == attr_cols[c].feature) {
                  present = true;
                  break;
                }
              if (!present) continue;
            }
          }
        }
        std::string cell = "-";
        if (session.programmer != nullptr) {
          int fx = 0;
          try {
            fx = std::stoi(e.number);
          } catch (const std::exception&) {
            fx = 0;
          }
          if (fx > 0) {
            std::vector<gma2port::StagedValue> staged;
            for (const auto& v : session.programmer->values())
              if (v.number == fx && v.is_fixture && !v.attribute.empty())
                staged.push_back(gma2port::StagedValue{v.number, v.attribute,
                                             static_cast<float>(v.percent)});
            const auto fmt = +[](int lvl) {
              return gma2port::readout_text(gma2port::Readout::Percent, lvl);
            };
            cell = gma2port::attribute_cell(staged, fx, visible_column, fmt,
                                             session.fixture_display.merge_same_values);
            // Preset Readout: when a staged attribute came from a preset, the cell prints that
            // preset's ID in the chosen form; a directly typed attribute still prints its level.
            {
              std::string pres;
              std::string prev;
              for (const auto& attr : visible_column.attributes) {
                const int pkey = session.programmer->attribute_preset_of(fx, attr);
                if (pkey == 0)
                  continue;
                const std::string txt =
                    session.programmer->preset_readout_text(pkey, preset_fmt);
                if (session.fixture_display.merge_same_values && !pres.empty() && txt == prev)
                  continue;
                if (!pres.empty())
                  pres += "/";
                pres += txt;
                prev = txt;
              }
              if (!pres.empty())
                cell = pres;
            }
          }
        }
        s.stroke_text_line(cx, ry, cell, t_.text, th);
        if (session.fixture_display.symbol_feature && fx > 0 && session.programmer != nullptr) {
          double pct = -1.0;
          auto fold = [](std::string a) {
            for (char& ch : a) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            return a;
          };
          for (const auto& v : session.programmer->values()) {
            if (v.number != fx || !v.is_fixture || v.attribute.empty())
              continue;
            const std::string want = fold(v.attribute);
            for (const auto& attr : visible_column.attributes) {
              if (fold(attr) == want) {
                pct = v.percent;
                break;
              }
            }
            if (pct >= 0.0)
              break;
          }
          const int glyph = std::max(5, std::min(th, std::max(5, flay.attribute_width - 4)));
          const int gx = cx + std::max(0, flay.attribute_width - glyph - 2);
          draw_feature_glyph(s, t_, attr_cols[c].feature, gx, ry + 1, glyph, pct, pct >= 0.0);
        }
      }
      if (i == 0) {
        static std::string last_pair;
        const std::string pair = row + " | level=" + level;
        if (pair != last_pair) {
          std::fprintf(stderr, "fixture-render: row='%s' level='%s'\n", row.c_str(),
                       level.c_str());
          last_pair = pair;
        }
      }
      const bool draw_output = session.fixture_display.symbol_output != FixtureDisplay::SymbolOutput::None;
      const int output_size = std::max(4, th);
      const int output_x = std::max(name_x, level_x - output_size - 3);
      const int row_end = draw_output && output_x + output_size < level_x ? output_x - 2 : level_x - 2;
      if (draw_output && output_x + output_size < level_x)
        while (!row.empty() && stroke_text_width(row, th) > row_end - (x + 6)) row.pop_back();
      s.stroke_text_line(x + 6, ry + 1, row, t_.text, th);
      // Auto displays the actual effective output, including playback and master. Reuse the
      // stage decoder's known RGB/dimmer path instead of inferring color from unrelated values.
      if (session.fixture_display.symbol_output != FixtureDisplay::SymbolOutput::None) {
        const int sq = std::max(4, th);
        const int sx = std::max(name_x, level_x - sq - 3);
        if (sx + sq < level_x) {
          s.frame_rect(sx, ry + 1, sq, sq, t_.text_dim);
          if (session.fixture_display.symbol_output == FixtureDisplay::SymbolOutput::Auto &&
              session.console != nullptr) {
            const auto& patch = session.console->patch();
            if (const auto* entry = patch.find(fx)) {
              auto it = output_frames.find(entry->universe);
              if (it == output_frames.end())
                it = output_frames.emplace(entry->universe,
                    session.console->dmx_frame(entry->universe)).first;
              const auto light = fixture_light_sample(patch, *entry, it->second);
              if (light.light_known) {
                auto dim = [&](unsigned shift) {
                  return static_cast<unsigned>(std::lround(((light.color >> shift) & 255u) *
                      static_cast<double>(std::clamp(light.intensity, 0.0f, 1.0f))));
                };
                s.fill_rect(sx + 1, ry + 2, sq - 2, sq - 2,
                            (dim(16) << 16) | (dim(8) << 8) | dim(0));
              }
            }
          } else if (level_8bit >= 0) {
            // Legacy explicit layer readout is still intensity-only.
            const int fill = static_cast<int>((sq - 2) * (level_8bit / 255.0));
            if (fill > 0)
              s.fill_rect(sx + 1, ry + 1 + (sq - 2 - fill), sq - 2, fill, t_.accent);
          }
        }
      }
      // §A2 Marker: red bar = active programmer value, small yellow = tracked by a sequence
      // (manual key_ws_colors_marker). Drawn only when the provenance is known; no invented marks.
      if (session.fixture_display.markers && fx > 0 && session.programmer != nullptr) {
        if (session.programmer->raw_values().count(fx) != 0) {
          s.fill_rect(x + 1, ry + 2, 2, std::max(3, lh - 4), 0xFF0000);
        } else if (session.console != nullptr &&
                   session.console->tracked_values(session.console->current_sequence())
                       .count(fx) != 0) {
          s.fill_rect(x + 1, ry + 2, 2, std::max(3, lh - 4), 0xFFFF00);
        }
      }
      // §A2 Cue Colors (manual key_ws_colors_cue): colour the value cell by its source when the
      // option is On (and not Off/MyExec, which is refused as a choice). The manual's rule:
      // cyan = altered in the active cue, magenta = tracked from a selected executor (carried by
      // tracking, not written in the active cue). The same rule is cue_color_role(), so the test
      // and renderer cannot drift.
      std::uint32_t level_color = t_.text;
      if (fx > 0 && session.fixture_display.cue_colors != gma2port::FixtureDisplay::CueColors::Off &&
          session.console != nullptr) {
        const gma2port::StoredCue* active =
            session.console->find_cue(session.console->current_sequence(),
                                      session.console->current_cue());
        static const std::map<int, double> kEmpty;
        const auto& cue_vals = active != nullptr ? active->values : kEmpty;
        const auto& tracked_vals =
            session.console->tracked_values(session.console->current_sequence());
        const auto role = gma2port::cue_color_role(cue_vals, tracked_vals, fx);
        if (role == gma2port::CueColorRole::Altered)
          level_color = t_.cue_altered;
        else if (role == gma2port::CueColorRole::Tracked)
          level_color = t_.cue_tracked;
      }
      // A released value (Clear once, still printed until the second Clear) is DIMMED on the desk.
      // The flag was computed above but never reached the painter, so the audit saw 138 red pixels
      // where the desk showed 54 on the same state.
      if (released_level)
        level_color = t_.text_dim;
      s.stroke_text_line(level_x, ry + 1, level, level_color, th);
    }
    break;
  }

  case SessionState::WindowType::ChannelSheet: {
    // §A3: the sheet lists the CHANNELS the show has an id for, and Channel ID and Fixture ID are
    // drawn in SEPARATE columns because they are different identifiers. The previous version was a
    // dump of nonzero DMX bytes under the heading CHANNEL -- it had no channel ids at all, so the
    // sheet could not express the distinction the spec centres this window on.
    // §A3 Display Columns: the channel list is laid out in a grid of `channel_display.columns`
    // channels per visual row (capped so a cell stays readable). The SAME channel_sheet_grid() the
    // click handler uses, so a painted cell is a clickable cell.
    const auto grid = gma2port::channel_sheet_grid(w, h, session.channel_display.columns,
                                                   session.sheet_font_size);
    const int max_lines = grid.total_cells();
    const int lh = grid.row_h;
    // §A3 Display Font: text height from the Font cell (bounded by the row).
    const int th = std::max(7, std::min(session.sheet_font_size > 0 ? session.sheet_font_size
                                                                     : Theme::kLabelH,
                                         lh - 2));
    if (session.channel_rows.empty()) {
      s.stroke_text_line(x + 6, y + 6, "No patched or authored channels in U" +
                                        std::to_string(session.universe), t_.text_dim, th);
      break;
    }
    s.stroke_text_line(x + 6, y + 3, "U" + std::to_string(session.universe) + "  " +
                                      gma2port::channel_sheet_heading(session.channel_display),
                       t_.text_dim, th);
  {
    // Channel Sheet Title Buttons: same shared geometry and hit test as the Fixture Sheet.
    const int heading_right = gma2port::channel_header_heading_right(session, x, th);
    const auto tlay = gma2port::sheet_title_layout(session, window_cell, SheetKind::Channel, x, y,
                                                   w, th, heading_right);
    for (const auto& b : tlay.buttons) {
      const bool active = b.label != "Channel Sort" || session.channel_display.channel_sort;
      s.fill_rect(b.x, b.y, b.w, b.h, active ? t_.tab_selected : t_.well);
      s.frame_rect(b.x, b.y, b.w, b.h, t_.accent_dark);
      s.stroke_text_line(b.x + 2, b.y + 1, b.label, t_.text, th);
    }
    static std::string last_drawn_ch = "\x01";
    std::string drawn;
    for (const auto& b : tlay.buttons)
      drawn += "[" + b.label + "]";
    const std::string ev = drawn + "@" + std::to_string(tlay.heading_edge) + " w=" +
                           std::to_string(w);
    if (ev != last_drawn_ch) {
      std::fprintf(stderr, "channel-title-buttons: %s (heading_edge=%d w=%d)\n",
                   drawn.empty() ? "(none)" : drawn.c_str(), tlay.heading_edge, w);
      last_drawn_ch = ev;
    }
  }
    int line = 0;
    // §A3: ONE visible-row list, the same one the click handler indexes. Skipping rows inline here
    // while the handler counted them always was how a masked sheet clicked the wrong channel.
    // ONE visible-row list, shared with the click handler (channel_visible_rows): Layer Mask ->
    // Mask (Local) -> Layer Mask filter -> Title Buttons Set1/Set2 -> Hide Empty Cells.
    auto visible_rows = channel_visible_rows(session, show);
    {
      // Direct evidence that the filter reached the PICTURE, not just the model: the same numbers the
      // loop below will walk. A screenshot cannot show this while the options dialog covers the sheet.
      static std::string last;
      const std::string now = std::to_string(visible_rows.size()) + "/" +
                              std::to_string(session.channel_rows.size()) + " mask=" +
                              (session.channel_display.mask_active() ? "1" : "0");
      if (now != last) {
        std::fprintf(stderr, "channel-render: %s\n", now.c_str());
        last = now;
      }
    }
    for (std::size_t vi = scroll; vi < visible_rows.size(); ++vi) {
      if (line >= max_lines)
        break;
      const auto& row = session.channel_rows[visible_rows[vi]];
      // The level comes from the console's real frame, looked up by the channel's ADDRESS -- the
      // address is a DMX position, the channel id is not.
      int value = 0;
      if (session.console != nullptr) {
        const auto frame = session.console->dmx_frame(session.universe);
        if (row.address >= 1 && row.address <= frame.size())
          value = static_cast<int>(frame[row.address - 1]);
      }
      // The visible list above already applies every mask and filter, with the right namespace.
      // Do not filter for a second time here: that made the painter and click map disagree.
      // Grid cell from the COMPACTED row index, so a hidden row leaves no blank gap and a click on
      // painted cell n resolves to the same visible row n.
      const int col = line % grid.columns;
      const int row_no = line / grid.columns;
      const int cx = x + col * grid.col_w;
      const int ry = y + 16 + row_no * lh;
      if (ry + lh > y + h)
        break;
      // Raw Channel uses its address, Fixture uses the real patch owner; a same-number object in
      // the other namespace must not appear selected. Clear immediately removes this highlight.
      const bool selected = channel_is_selected(session, row);
      if (selected)
        s.fill_rect(cx + 1, ry, grid.col_w - 2, lh, t_.tab_selected);
      // Built from the same flags as the heading, so a hidden column cannot leave a blank gap that
      // shifts every later column under the wrong label.
      std::string prefix;
      if (session.channel_display.channel_id)
        prefix += (row.channel_id ? std::to_string(row.channel_id) : std::string("-")) + "  ";
      if (session.channel_display.fixture_id)
        prefix += (row.fixture > 0 ? std::to_string(row.fixture) : std::string("-")) + "  ";
      if (session.channel_display.namefield) {
        // §A3 Display Namefield: the fixture's name from the patch table; a channel with no fixture
        // (unpatched) shows "-" rather than an invented name.
        std::string nm;
        if (row.fixture > 0 && session.console != nullptr)
          if (const auto* pe = session.console->patch().find(row.fixture))
            nm = pe->name;
        prefix += (nm.empty() ? std::string("-") : nm) + "  ";
      }
      prefix += std::to_string(row.address) + "  ";
      // §A3 Readout: the channel VALUE is a raw DMX byte (0..255), which is exactly what readout_text
      // formats -- so the SAME model that drives the Fixture Sheet's LEVEL column drives this one. It
      // used to print std::to_string(value), i.e. always Decimal, while the Display tab offered seven
      // readouts. A control whose value nothing reads is a switch that lies.
      //
      // §A3 Display Preset Readout: when the channel's attribute came from a preset, print that
      // preset's ID in the chosen form (same preset_readout_text() the Fixture Sheet uses).
      std::string value_text = gma2port::readout_text(session.readout, value);
      if (session.programmer != nullptr && row.fixture > 0 && !row.attribute.empty()) {
        const int pkey = session.programmer->attribute_preset_of(row.fixture, row.attribute);
        if (pkey != 0) {
          const auto fmt =
              session.channel_display.preset_readout ==
                      gma2port::FixtureDisplay::PresetReadout::Names
                  ? gma2port::Programmer::PresetReadoutFormat::Names
                  : session.channel_display.preset_readout ==
                            gma2port::FixtureDisplay::PresetReadout::NumbersAndNames
                        ? gma2port::Programmer::PresetReadoutFormat::NumbersAndNames
                        : gma2port::Programmer::PresetReadoutFormat::Numbers;
          value_text = session.programmer->preset_readout_text(pkey, fmt);
        }
      }
      const std::string tail = value_text + (!row.attribute.empty() ? "  " + row.attribute : "");
      // Fit the cell: shrink the font, then truncate, so a long row never bleeds into the next
      // column. A cell that clipped into its neighbour would put two channels' data in one place.
      // The PREFIX (id/fixture/name/address) shrinks first so the VALUE token -- the datum the
      // operator reads and colours -- is not the first thing clipped in a narrow cell.
      int fh = th;
      const int avail = std::max(1, grid.col_w - 4);
      while (fh > 7 && gma2port::stroke_text_width(prefix + tail, fh) > avail)
        --fh;
      std::string shown_prefix = prefix;
      std::string shown_tail = tail;
      // A dense Channel grid must preserve the identity and level together.
      // Dropping the whole prefix yielded 40 identical "0% dim" cells; the
      // operator could no longer see which channels the group had selected.
      // Compact cells omit optional descriptions before truncating a value.
      if (gma2port::stroke_text_width(shown_prefix + shown_tail,fh) > avail) {
        if (session.channel_display.channel_id && row.channel_id)
          shown_prefix = std::to_string(row.channel_id) + " ";
        else if (session.channel_display.fixture_id && row.fixture>0)
          shown_prefix = std::to_string(row.fixture) + " ";
        else shown_prefix = std::to_string(row.address) + " ";
        shown_tail = value_text;
        while(fh>6 && gma2port::stroke_text_width(shown_prefix+shown_tail,fh)>avail) --fh;
      }
      if (gma2port::stroke_text_width(shown_prefix+shown_tail,fh)>avail) shown_tail.clear();
      while (!shown_prefix.empty() && gma2port::stroke_text_width(shown_prefix,fh)>avail)
        shown_prefix.pop_back();
      const bool value_shown = shown_tail.size() >= value_text.size();
      // §A3 Display Cue Colors: the same cue_color_role() rule as the Fixture Sheet tints the value
      // token (cyan = altered in the active cue, magenta = tracked from the selected executor).
      std::uint32_t value_color = selected ? t_.text : t_.text_dim;
      if (value_shown && row.fixture > 0 &&
          session.channel_display.cue_colors != gma2port::FixtureDisplay::CueColors::Off &&
          session.console != nullptr) {
        const gma2port::StoredCue* active =
            session.console->find_cue(session.console->current_sequence(),
                                      session.console->current_cue());
        static const std::map<int, double> kEmpty;
        const auto& cue_vals = active != nullptr ? active->values : kEmpty;
        const auto& tracked_vals =
            session.console->tracked_values(session.console->current_sequence());
        const auto role = gma2port::cue_color_role(cue_vals, tracked_vals, row.fixture);
        if (role == gma2port::CueColorRole::Altered)
          value_color = t_.cue_altered;
        else if (role == gma2port::CueColorRole::Tracked)
          value_color = t_.cue_tracked;
      }
      if (session.channel_display.symbol_feature && !row.attribute.empty()) {
        const std::string feat = gma2port::feature_of_attribute(row.attribute);
        const int glyph = std::max(5, std::min(th, std::max(5, grid.col_w / 8)));
        const int gx = cx + grid.col_w - glyph - 3;
        draw_feature_glyph(s, t_, feat, gx, ry + 1, glyph, value * 100.0 / 255.0, true);
      }
      // Active and inactive programmer levels have distinct visual roles:
      // active red value background and red text; released red text only.
      // Resolve the actual controlling parameter, not all rows of a fixture.
      bool prog_active=false,prog_released=false;
      if(session.programmer && session.console) {
        const auto& p=*session.programmer;
        const auto& patch=session.console->patch();
        if(session.universe==1) {
          prog_active=p.raw_channels().count(row.address)!=0;
          prog_released=p.released_channels().count(row.address)!=0;
        }
        if(row.fixture>0) {
          const auto* entry=patch.find(row.fixture);
          const auto dim=resolve_dimmer(patch,row.fixture);
          const bool intensity=entry && dim.kind==DimmerKind::Physical &&
              row.address==entry->address+dim.offset;
          if(intensity) {
            prog_active=prog_active||p.raw_values().count(row.fixture)!=0;
            prog_released=prog_released||p.released_values().count(row.fixture)!=0;
          } else if(!row.attribute.empty()) {
            const auto key=std::make_pair(row.fixture,row.attribute);
            prog_active=prog_active||p.attributes().count(key)!=0;
            prog_released=prog_released||p.released_attributes().count(key)!=0;
          }
        }
      }
      if(prog_active||prog_released) value_color=0xFF5050;
      const int tx=cx+2,px_prefix=gma2port::stroke_text_width(shown_prefix,fh);
      const int value_width=gma2port::stroke_text_width(value_text,fh);
      if(value_shown && prog_active)
        s.fill_rect(tx+px_prefix,ry,std::min(value_width+1,grid.col_w-2-px_prefix),lh,0x500000);
      if(!shown_prefix.empty())
        s.stroke_text_line(tx,ry,shown_prefix,selected?t_.accent:t_.text_dim,fh);
      if(!shown_tail.empty()) s.stroke_text_line(tx+px_prefix,ry,shown_tail,value_color,fh);
      // §A3 Display Symbol Output: the small square next to the channel id, showing the combined
      // output. Like the Fixture Sheet, built from intensity ONLY (this port decodes no colour axis):
      // a dark value draws an empty square rather than an invented colour.
      if (session.channel_display.symbol_output != gma2port::FixtureDisplay::SymbolOutput::None) {
        const int sq = std::max(4, th);
        const int sx = cx + grid.col_w - sq - 3;
        s.frame_rect(sx, ry + 1, sq, sq, t_.text_dim);
        if (value > 0) {
          const int fill = static_cast<int>((sq - 2) * (value / 255.0));
          if (fill > 0)
            s.fill_rect(sx + 1, ry + 1 + (sq - 2 - fill), sq - 2, fill, t_.accent);
        }
      }
      // §A3 Marker: same red/yellow source marker the Fixture Sheet draws, keyed by the row's fixture.
      if (session.channel_display.markers && row.fixture > 0 && session.programmer != nullptr) {
        if (session.programmer->raw_values().count(row.fixture) != 0) {
          s.fill_rect(cx + 1, ry + 2, 2, std::max(3, lh - 4), 0xFF0000);
        } else if (session.console != nullptr &&
                   session.console->tracked_values(session.console->current_sequence())
                       .count(row.fixture) != 0) {
          s.fill_rect(cx + 1, ry + 2, 2, std::max(3, lh - 4), 0xFFFF00);
        }
      }
      ++line;
    }
    break;
  }

  case SessionState::WindowType::CueSheet: {
    // §B1: the Sequence Executor Sheet is a TEN-COLUMN table, not "CUE NAME". The geometry comes from
    // cell_edit -- the same function the click handler uses -- so an editor can never open on a
    // different cell than the one drawn. Columns that do not fit are dropped rather than drawn two
    // pixels wide.
    // §A4 Tools ScrollBar horizontal: with the option on, the cue table keeps NATURAL column widths
    // and is shifted left by session.cue_hscroll pixels; the bar at the bottom scrolls it. Off keeps
    // the fitted layout (columns divided across the width, dropped below 420 px).
    const bool cue_hscroll_on = session.sheet_scrollbar_horizontal;
    const auto lay = cue_hscroll_on
                         ? gma2port::cue_column_layout(x, y, w, h, session.sheet_font_size,
                                                       session.cue_hscroll, true)
                         : gma2port::cue_column_layout(x, y, w, h, session.sheet_font_size);
    // §A4 Set1-Set5: the SET decides which columns exist. Filtering here (rather than re-laying the
    // columns narrower) keeps every column's x/w fixed, so a click aimed at Name lands on Name whatever
    // set is active -- a re-laid table would move cells out from under the operator.
    // With horizontal scrolling ON every admitted column is drawn; columns off-screen are simply
    // outside the body and are culled by the clip below, because the bar exists to bring them in.
    const std::size_t shown_cols =
        cue_hscroll_on ? gma2port::kCueColumnCount : gma2port::cue_visible_columns(w);
    // Clip helper: text and cells are cut to the body [x+1, x+w-1] so a shifted cell cannot paint
    // into a neighbouring window. Returns the visible intersection of column c with the body.
    const auto cue_clip = [&](std::size_t c, int& vx0, int& vw) {
      vx0 = std::max(lay.x[c], x + 1);
      const int vx1 = std::min(lay.x[c] + lay.w[c], x + w - 1);
      vw = vx1 - vx0;
      return vw > 0;
    };
    const int th = std::max(7, std::min(Theme::kLabelH, lay.row_h - 2));
    {
      // Direct evidence that the SET reached the picture: the headings actually drawn, in order. A
      // screenshot of a small cell cannot settle which columns a set carries.
      static std::string last_heads;
      std::string heads;
      std::size_t drawn = 0;
      for (std::size_t c = 0; c < shown_cols; ++c) {
        const auto col = gma2port::cue_column_at(c);
        if (!gma2port::cue_column_in_set(session.cue_column_set, col))
          continue;
        if (!gma2port::cue_cell_visible(session.cue_hide_timing, col))
          continue;
        if (!heads.empty())
          heads += "|";
        heads += gma2port::cue_column_heading(col);
        ++drawn;
      }
      if (heads != last_heads) {
        std::fprintf(stderr, "cue-headings: set=%zu cols=%zu %s\n", session.cue_column_set + 1,
                     drawn, heads.c_str());
        last_heads = heads;
      }
    }

    for (std::size_t c = 0; c < shown_cols; ++c) {
      const auto col = gma2port::cue_column_at(c);
      if (!gma2port::cue_column_in_set(session.cue_column_set, col))
        continue;
      // The heading obeys the same rule as the cell, so a hidden countdown cannot keep its label over
      // a blank column.
      if (!gma2port::cue_cell_visible(session.cue_hide_timing, col))
        continue;
      int hvx0 = 0, hvw = 0;
      if (!cue_clip(c, hvx0, hvw))
        continue;
      std::string htext = gma2port::cue_column_heading(col);
      while (!htext.empty() && gma2port::stroke_text_width(htext, th) > hvw - 3)
        htext.pop_back();
      if (!htext.empty())
        s.stroke_text_line(hvx0 + 2, y + 2, htext, t_.text_dim, th);
    }

    int line = 0;
    // §A4: the sheet shows the LINKED executor's sequence, NOT every cue in the show. When nothing is
    // linked the sheet says so instead of listing the whole show -- "all cues at once" is exactly the
    // behaviour the spec names as wrong.
    const int sheet_seq = gma2port::cue_sheet_sequence(session);
    if (sheet_seq == 0) {
      // §A4 Assign Executor: in Not Linked with nothing chosen yet, the sheet offers the CHOOSER
      // instead of a dead end. A mode that can be selected but offers no way to point it at an
      // executor is the "drawn but dead" defect -- the operator could pick Not Linked and be stuck.
      if (session.cue_sheet_link == SessionState::CueSheetLink::NotLinked &&
          session.executors != nullptr) {
        std::vector<std::string> names;
        names.reserve(session.executors->size());
        std::vector<int> seqs;
        seqs.reserve(session.executors->size());
        for (std::size_t i = 0; i < session.executors->size(); ++i) {
          const int seq = session.executors->sequence_of(i);
          seqs.push_back(seq);
          // The label is the sequence NAME the show carries, not a made-up string.
          std::string nm = "Seq " + std::to_string(seq);
          if (seq > 0 && static_cast<std::size_t>(seq - 1) < show.sequences.size())
            nm = show.sequences[static_cast<std::size_t>(seq - 1)].name;
          names.push_back(nm);
        }
        const auto chooser_rows = gma2port::assign_executor_rows(names, seqs);
        const auto alay = gma2port::assign_executor_layout(x, y + lay.header_h, w, h - lay.header_h);
        s.stroke_text_line(alay.x + 4, alay.y + 3, "ASSIGN EXECUTOR (Not Linked)", t_.accent_dark,
                           th);
        if (chooser_rows.empty()) {
          s.stroke_text_line(alay.x + 4, alay.rows_top + 2,
                             "no executor in this show carries a sequence", t_.text_dim, th);
        }
        for (int i = 0; i < alay.max_rows && static_cast<std::size_t>(i) < chooser_rows.size(); ++i) {
          const auto& r = chooser_rows[static_cast<std::size_t>(i)];
          const int ry = alay.rows_top + i * alay.row_h;
          const bool pinned = r.executor == session.cue_sheet_executor;
          if (pinned)
            s.fill_rect(alay.x + 1, ry, alay.w - 2, alay.row_h, t_.tab_selected);
          s.text(alay.x + 4, ry + 2, "Exec " + std::to_string(r.executor), t_.text, 1);
          s.text(alay.x + 70, ry + 2, r.label, pinned ? t_.text : t_.text_dim, 1);
        }
        break;
      }
      s.stroke_text_line(x + 6, y + lay.header_h + 2, "not linked to an executor", t_.text_dim, th);
      break;
    }
    const auto visible_rows=static_cast<std::size_t>(std::max(0,(h-lay.header_h)/lay.row_h));
    const auto rows=visible_cue_rows(show,sheet_seq,scroll,visible_rows,
        session.cue_autoscroll,session.console?session.console->current_cue_of(sheet_seq):0);
    for(const std::size_t i:rows) {
      const int ry = y + lay.header_h + line * lay.row_h;
      if (ry + lay.row_h > y + h)
        break;
      const auto& cue = show.cues[i];
      // §A4: "Активный cue выделяется жёлтой рамкой." The ACTIVE cue is the playhead's: the cue the
      // sequence is sitting on right now. It is a different fact from the SELECTED cell (§B), and the
      // two can point at different rows -- selecting a cue to edit it must not move the playhead, and
      // the playhead moving on Go must not move the selection. Drawing one as if it were the other
      // would make "where am I" and "what am I editing" the same question.
      const bool is_active=session.console && cue_number_from_row(cue.number)==
          session.console->current_cue_of(sheet_seq);
      if (is_active) {
        // A FRAME, not a fill: a filled row would hide the values it is marking. Four thin edges in
        // the theme's warning colour, which is the palette's yellow.
        // §A4 Tools ScrollBar horizontal: the frame spans the table, which may be wider than the
        // body when scrolled; clip it to the body so it cannot cross a window border.
        const int fx0 = cue_hscroll_on ? std::max(lay.x[0], x + 1) : lay.x[0];
        const int fx1 = cue_hscroll_on
                            ? std::min(lay.x[kCueColumnCount - 1] + lay.w[kCueColumnCount - 1],
                                       x + w - 1)
                            : lay.x[kCueColumnCount - 1] + lay.w[kCueColumnCount - 1];
        const int fw = std::max(0, fx1 - fx0);
        s.fill_rect(fx0, ry, fw, 1, t_.warn);
        s.fill_rect(fx0, ry + lay.row_h - 1, fw, 1, t_.warn);
        s.fill_rect(fx0, ry, 1, lay.row_h, t_.warn);
        s.fill_rect(fx1 - 1, ry, 1, lay.row_h, t_.warn);
        static std::size_t last_active = static_cast<std::size_t>(-1);
        if (last_active != i) {
          std::fprintf(stderr, "cue-active: row=%d number='%s'\n", static_cast<int>(i),
                       cue.number.c_str());
          last_active = i;
        }
      }
      // Real values from the show. Times come from the decoded cue timing; an ABSENT time is drawn
      // empty rather than 0.0, because 0.0 is a real instant time.
      gma2port::CueCellValues v;
      v.number=cue_number_from_row(cue.number);
      v.name = cue.name;
      // The trigger is NOT in the show file (no such property on the cue class -- measured, and the part
      // bodies carry no trigger word). It is taken from the console, which does hold one per cue, and is
      // left EMPTY when the console has never heard of this cue. Writing "Go" for every row would be
      // inventing the one field an operator uses to tell a self-running sequence from a hand-fired one.
      {
        int cue_seq = 0;
        if (i < show.cue_sequences.size())
          cue_seq = static_cast<int>(show.cue_sequences[i]);
        const int cue_num=v.number;
        v.trigger = gma2port::cue_trigger_from_console(session.console, cue_seq, cue_num);
        v.trigger_time.clear();
        if (session.console != nullptr) {
          const gma2port::StoredCue* sc = session.console->find_cue(cue_seq, cue_num);
          if (sc != nullptr) {
            v.trigger_time = gma2port::format_time(sc->timing.trigger_time);
            // §A4 Mode: "Block" or "Normal", from the cue this port actually holds. A cue read only
            // from the show file stays blank, because its block flag is not decoded either.
            v.mode = sc->block ? "Block" : "Normal";
            if(sc->command) v.cmd=sc->command->text();
          }
        }
      }
      if (i < show.cue_timings.size()) {
        const auto& tm = show.cue_timings[i];
        v.fade = gma2port::format_time(tm.in_fade);
        v.out_fade = gma2port::format_time(tm.out_fade);
        v.delay = gma2port::format_time(tm.in_delay);
        v.out_delay = gma2port::format_time(tm.out_delay);
      }
      for (std::size_t c = 0; c < shown_cols; ++c) {
        const auto col = gma2port::cue_column_at(c);
        // §A4 Set1-Set5: a column the set does not carry is not drawn. The column's x/w stay as the
        // layout gave them, so the remaining columns do not shift under the operator's aim.
        if (!gma2port::cue_column_in_set(session.cue_column_set, col))
          continue;
        // §A4 Hide Timing Countdown: the timing VALUES are hidden, the columns stay. Both the header
        // and the row read this rule, so a hidden value cannot leave a neighbour's cell under the
        // wrong heading.
        if (!gma2port::cue_cell_visible(session.cue_hide_timing, col))
          continue;
        const auto cell = gma2port::cue_cell(v, col);
        // §B: the selected cell is highlighted, and it is the SAME cell the click handler recorded --
        // i is the index into show.cues, which is what sel_row stores.
        const bool selected = session.sel_row == static_cast<int>(i) &&
                              static_cast<std::size_t>(session.sel_column) == c &&
                              session.sel_window != SessionState::kNoWindow;
        // §A4 Tools ScrollBar horizontal: with the natural-width table shifted left by cue_hscroll,
        // a column can be partly or wholly outside the body. Clip its fill and its text to the body
        // so a scrolled cell cannot paint over the neighbouring window.
        int cvx0 = 0, cvw = 0;
        if (cue_hscroll_on && !cue_clip(c, cvx0, cvw))
          continue;
        if (selected) {
          if (cue_hscroll_on) {
            s.fill_rect(cvx0, ry, cvw, lay.row_h, t_.tab_selected);
          } else {
            s.fill_rect(lay.x[c], ry, lay.w[c], lay.row_h, t_.tab_selected);
          }
        }
        // Logged BEFORE the empty check, because an empty Trig cell is exactly the case that has to be
        // visible in the evidence. Putting this after `continue` would hide the one state it describes --
        // a mistake I made twice now.
        if (col == gma2port::CueColumn::Trig) {
          static std::string last_trig = "\x01";
          if (cell.text != last_trig) {
            std::fprintf(stderr, "cue-trig: cue='%s' trig='%s'%s\n", v.name.c_str(),
                         cell.text.c_str(),
                         cell.text.empty() ? " (blank: no trigger in the show)" : "");
            last_trig = cell.text;
          }
        }
        if (cell.text.empty())
          continue;
        // Clip to the column so a long name cannot run over its neighbour's value. When the sheet is
        // shifted by horizontal scrolling the visible part of the column is the body window.
        std::string text = cell.text;
        const int avail_w = cue_hscroll_on ? cvw : lay.w[c];
        if (avail_w <= 3)
          continue;
        while (!text.empty() && gma2port::stroke_text_width(text, th) > avail_w - 3)
          text.pop_back();
        if (text.empty())
          continue;
        const std::uint32_t colour = (col == gma2port::CueColumn::Number) ? t_.accent : t_.text;
        const int tx = cue_hscroll_on ? cvx0 : lay.x[c];
        s.stroke_text_line(tx + 2, ry + 1, text, colour, th);
      }
      ++line;
    }
    if (show.cues.empty())
      s.stroke_text_line(x + 6, y + lay.header_h + 2, "no cues in the show", t_.text_dim, th);
    break;
  }

  case SessionState::WindowType::Network: {
    const int th = std::max(8, std::min(Theme::kLabelH, h / 6));
    int line = 0;
    auto row = [&](const std::string& text) {
      const int ry = y + 6 + line * (th + 5);
      if (ry + th <= y + h)
        s.stroke_text_line(x + 8, ry, text, t_.text_dim, th);
      ++line;
    };
    row("PROTOCOL   " + std::string(session.protocol != nullptr ? session.protocol : "none"));
    row("UNIVERSE   " + std::to_string(session.universe));
    if (session.input != nullptr)
      row("DMX IN     " + std::to_string(session.input->frames_received()) + " frame(s)");
    else
      row("DMX IN     not listening");
    row("PATCHED    " + std::to_string(patch_items.size()) + " fixture(s)");
    row("SEQUENCES  " + std::to_string(show.sequences.size()));
    break;
  }
  case SessionState::WindowType::Pool: {
    // THE live pool window. This switch is the one main.cpp calls for every window body, so a pool
    // drawn here is a pool that exists on screen. pool_window_item_at() below resolves a click with
    // the same rows_top / row pitch, which is the guarantee the earlier attempt lacked: it wired a
    // click to Ui::render's private rectangle and put the handler on a box nobody painted.
    // One geometry source: the SAME pool_layout() the click handler resolves against, so a row that
    // is drawn is a row that can be clicked and no second copy of the numbers exists.
    const auto layout = gma2port::pool_layout(y, h);
    // §B4: the window shows the pool of the KIND it is set to. One combined presets+fixtures list
    // could not give a group cell, a macro cell and a sequence cell their different meanings, and the
    // spec says outright not to implement every pool as the same set of Go buttons.
    const std::vector<PoolItem>* pool_items = nullptr;
    const char* pool_title = "";
    const char* pool_prefix = "";
    const PoolKind pool_kind = session.pool_kind_for(window_cell);
    // §B4/#23: the KIND comes from THIS window cell (pool_kind_for), not from one session-wide
    // field: two Pool windows showing different kinds used to paint the same list.
    switch (pool_kind) {
    case gma2port::PoolKind::Preset:
      pool_items = &show.presets;
      pool_title = "PRESET POOL";
      pool_prefix = "P ";
      break;
    case gma2port::PoolKind::Fixture:
      pool_items = &show.fixtures;
      pool_title = "FIXTURE POOL";
      pool_prefix = "F ";
      break;
    case gma2port::PoolKind::Sequence:
      pool_items = &show.sequences;
      pool_title = "SEQUENCE POOL";
      pool_prefix = "S ";
      break;
    case gma2port::PoolKind::Group:
      // §B4: real group names, read from class 75 of the show ("All", "RGB row 4").
      pool_items = &show.groups;
      pool_title = "GROUP POOL";
      pool_prefix = "G ";
      break;
    case gma2port::PoolKind::Macro:
      pool_items = &show.macros;
      pool_title = "MACRO POOL";
      pool_prefix = "M ";
      break;
    case gma2port::PoolKind::Effect:
      pool_items = &show.effects;
      pool_title = "EFFECT POOL";
      pool_prefix = "E ";
      break;
    case gma2port::PoolKind::Timer:
      // Actual supported runtime timers and the exact native class297
      // positional inventory. A partial native body is never a stopwatch.
      pool_title = "TIMER POOL";
      pool_prefix = "T ";
      break;
    default:break;
    }
    std::vector<gma2port::PoolItem> timer_merged;
    if(pool_kind==gma2port::PoolKind::Timer){
      timer_merged=timer_pool_items(session);pool_items=&timer_merged;
      if(!timer_pool_inventory_known(session)){
        s.stroke_text_line(x+6,y+2,"TIMER POOL (inventory unavailable)",t_.warn,9);
        if(timer_merged.empty()){s.stroke_text_line(x+6,y+18,"Native Timer inventory unavailable",t_.text_dim,9);break;}
        pool_title="TIMER POOL (partial inventory)";
      }
    }
    if(is_grid_pool(session.pool_variant_for(window_cell))){
      const auto variant=session.pool_variant_for(window_cell);
      const int type=pool_preset_type(variant,static_cast<int>(session.active_attribute_tab));
      const auto grid=pool_grid_layout({x,y,w,h},session.pool_grid_for(window_cell));
      const bool effect_grid=pool_kind==PoolKind::Effect;
      const std::string heading=effect_grid?"EFFECT POOL":type<0?"GROUP POOL":"PRESET "+std::to_string(type)+(variant==PoolKind::PresetDynamic?" (DYNAMIC)":"");
      const auto header=pool_grid_header(grid);std::string caption=heading;while(!caption.empty()&&stroke_text_width(caption,9)>header.w-4)caption.pop_back();s.stroke_text_line(header.x+3,header.y+2,caption,t_.text_dim,9);
      for(int cell=0;cell<grid.slot_count();++cell){
        const int slot=1+session.pool_scroll_for(window_cell)+cell;
        if(slot>(type<0?9999:999))break;
        const std::string number=type<0?std::to_string(slot):std::to_string(type)+"."+std::to_string(slot);
        const auto it=std::find_if(pool_items->begin(),pool_items->end(),[&](const PoolItem& p){return p.number==number;});
        const bool present=it!=pool_items->end()&&(!effect_grid||!it->name.empty());
        const auto q=pool_grid_rect(grid,cell);
        s.fill_rect(q.x,q.y,q.w,q.h,present?t_.panel:t_.well);
        const std::uint32_t configured=type>=0?session.preset_frame_colors[static_cast<std::size_t>(type)]:0;
        s.frame_rect(q.x,q.y,q.w,q.h,configured?configured:(present?t_.accent_dim:t_.frame));
        s.stroke_text_line(q.x+3,q.y+2,number,present?t_.text:t_.text_muted,9);
        if(present){
          std::string name=it->name;
          if(effect_grid){
            const auto* executable=session.console?session.console->effects().find(slot):nullptr;
            if(!executable)s.stroke_text_line(q.x+q.w-15,q.y+2,"?",t_.warn,10);
            else if(session.console->selected_effect()==slot)s.frame_rect(q.x,q.y,q.w,q.h,t_.accent);
          }else if(session.programmer){
            const auto label=type<0?session.programmer->group_label(slot):session.programmer->preset_label(Programmer::preset_key(type,slot));
            if(!label.empty())name=label;
            if(type>=0){
              const auto itp=session.programmer->presets().find(Programmer::preset_key(type,slot));
              if(itp!=session.programmer->presets().end()&&itp->second.scope!=PresetScope::Legacy)
                s.stroke_text_line(q.x+q.w-15,q.y+2,itp->second.scope==PresetScope::Global?"G":"S",itp->second.scope==PresetScope::Global?0xe99d38:0xdd5050,10);
            }
          }
          while(!name.empty()&&stroke_text_width(name,10)>q.w-6)name.pop_back();
          s.stroke_text_line(q.x+3,q.y+16,name,t_.text,10);
        }
      }
      break;
    }
    const std::size_t items = pool_items != nullptr ? pool_items->size() : 0;
    // Render-site evidence. A pool whose data source changed can look unchanged in a screenshot, so
    // the fact that matters is logged where the decision is made: which kind, how many items, whose
    // names, and the first label actually painted.
    {
      const char* first = items > 0 ? (*pool_items)[0].name.c_str() : "-";
      std::fprintf(stderr, "pool-render: kind=%s title=%s items=%zu first='%s'\n",
                   gma2port::pool_kind_keyword(pool_kind), pool_title, items, first);
    }
    if (items == 0) {
      s.stroke_text_line(x + 6, y + 2, std::string(pool_title) + "  (empty)", t_.text_dim, 9);
      // The preset pool was decoded long ago (class 62 -> 64 -> 65); its old excuse "this port has
      // not decoded them" was left behind after `load_presets_into` and is simply false now.
      const char* why_text = "no objects of this kind in the show";
      s.stroke_text_line(x + 6, y + 18, why_text, t_.text_dim, 9);
      break;
    }
    s.stroke_text_line(x + 6, y + 2, pool_title, t_.text_dim, 9);
    for (int i = 0; i < layout.max_rows; ++i) {
      const int ry = layout.rows_top + i * layout.row_h;
      if (ry + layout.row_h > y + h)
        break;
      const std::size_t idx = static_cast<std::size_t>(session.pool_scroll_for(window_cell)) +
                              static_cast<std::size_t>(i);
      if (idx >= items)
        break;
      const auto& entry = (*pool_items)[idx];
      s.fill_rect(x + 1, ry, w - 2, layout.row_h - 1,
                  static_cast<int>(idx) == session.pool_selected_for(window_cell)
                      ? t_.tab_selected
                      : t_.well);
      // §B4: a group the operator has relabelled must show the NEW name here. The label lives in the
      // Programmer and the name in the show, and until now the pool read only the show -- so
      // `Label Group 1 "Front"` succeeded and the pool went on saying the old name, which is the
      // "stored and never read" defect in its most misleading form: the command reported success.
      std::string shown_name = entry.name;
      if (pool_kind == gma2port::PoolKind::Group && session.programmer != nullptr) {
        int num = 0;
        bool digits = !entry.number.empty();
        for (char ch : entry.number) {
          if (ch < '0' || ch > '9') {
            digits = false;
            break;
          }
          num = num * 10 + (ch - '0');
        }
        if (digits) {
          const std::string relabelled = session.programmer->group_label(num);
          if (!relabelled.empty())
            shown_name = relabelled;
        }
      }
      // §A1: a preset the operator labelled must show its NEW name here. Same defect the group case
      // documents: `Label Preset 1.2 "red"` would report success and the pool would keep showing the
      // name from the file, so the label would live nowhere the eye could reach.
      if (pool_kind == gma2port::PoolKind::Preset && session.programmer != nullptr) {
        const auto dot = entry.number.find('.');
        const int ptype = dot == std::string::npos
                              ? 0
                              : std::atoi(entry.number.substr(0, dot).c_str());
        const int pslot = dot == std::string::npos
                              ? std::atoi(entry.number.c_str())
                              : std::atoi(entry.number.substr(dot + 1).c_str());
        const std::string relabelled = session.programmer->preset_label(
            gma2port::Programmer::preset_key(ptype, pslot));
        if (!relabelled.empty())
          shown_name = relabelled;
      }
      if(pool_kind==gma2port::PoolKind::Timer&&session.console){
        const int number=std::atoi(entry.number.c_str());
        if(const auto* timer=session.console->timer(number)){
          std::ostringstream value;value.imbue(std::locale::classic());value<<std::fixed<<std::setprecision(1)<<session.console->timer_value(number)<<"s";
          shown_name+="  "+std::string(timer->countdown?"CD ":"SW ")+value.str();
        }
      }
      const std::string text = pool_prefix + entry.number + "  " + shown_name;
      s.text(x + 4, ry + (layout.row_h - 9) / 2, text, entry.active ? t_.text : t_.text_muted, 1);
    }
    break;
  }
  case SessionState::WindowType::CommandFeedback: {
    const int line_h=13, pairs=std::max(1,h/(line_h*2));
    const auto begin=session.feedback.size()>static_cast<std::size_t>(pairs)?
        session.feedback.size()-static_cast<std::size_t>(pairs):0;
    int yy=y+2;
    auto row=[&](std::string value,std::uint32_t color){
      while(!value.empty()&&stroke_text_width(value,10)>w-6)value.pop_back();
      if(yy+10<=y+h)s.stroke_text_line(x+3,yy,value,color,10);
      yy+=line_h;
    };
    for(std::size_t i=begin;i<session.feedback.size();++i) {
      const auto& f=session.feedback[i];row("> "+f.command,t_.text);
      row(f.result,f.ok?t_.text_dim:t_.warn);
    }
    break;
  }
  case SessionState::WindowType::StageView: {
    // FIX-15: the live window path. Offscreen and live must draw the same thing, so this case is the
    // same projection as the offscreen one: a plan, x across and y up, fitted with preserved aspect.
    // The geometry comes from the show's class-57 records; nothing here is invented.
    stage_bar(s, x, y, w, session, t_,window_cell);
    if (stage_preview(s, {x,y,w,h}, show, session, t_,window_cell)) break;
    const int bar_h = stage_preview_layout({x,y,w,h}).content.y - y;
    if(session.console){const auto world=session.console->programming_world_policy();if(!world||!world->unrestricted()){
      s.stroke_text_line(x+6,y+bar_h+4,"World: unbound native plan unavailable",t_.text_dim,9);break;
    }}
    if (show.file.empty()) {
      s.stroke_text_line(x + 6, y + bar_h + 4, "no show loaded", t_.text_dim, 9);
      break;
    }
    const auto& geo = session.stage_preview.cached_geometry(show.file,
        session.console ? session.console->load_revision() : 0);
    if (!geo.walked) {
      const bool independent=show.version.rfind("gma2port-show",0)==0;
      s.stroke_text_line(x + 6, y + bar_h + 4, independent?"No imported stage geometry":"show file could not be read", independent?t_.text_dim:t_.warn, 9);
      break;
    }
    if (geo.items.empty()) {
      s.stroke_text_line(x + 6, y + bar_h + 4, geo.limited ? "scenery limited" :
                         "this show carries no positioned 3D items", t_.text_dim, 9);
      break;
    }
    const auto b = gma2port::stage_bounds(geo);
    const int pad = 8;
    const int plot_top = y + bar_h + 1;
    const int plot_w = std::max(1, w - 2 * pad);
    const int plot_h = std::max(1, h - bar_h - 2 * pad - 12);
    const float span_x = std::max(1e-3f, b.max_x - b.min_x);
    const float span_y = std::max(1e-3f, b.max_y - b.min_y);
    // The same Zoom to Fit rule as the offscreen path: off means 1:1 metres around the origin.
    const float fit_scale = std::min(static_cast<float>(plot_w) / span_x,
                                     static_cast<float>(plot_h) / span_y);
    const float scale = session.stage_zoom_to_fit ? fit_scale : 1.0f;
    const float cx = session.stage_zoom_to_fit ? (b.min_x + b.max_x) * 0.5f : 0.0f;
    const float cy = session.stage_zoom_to_fit ? (b.min_y + b.max_y) * 0.5f : 0.0f;
    const float px0 = static_cast<float>(x + pad) + static_cast<float>(plot_w) * 0.5f;
    const float py0 = static_cast<float>(plot_top + pad + 12) +
                      static_cast<float>(plot_h) * 0.5f;
    int drawn = 0;
    int wire_items = 0;
    // #24: clip every mesh edge (and point/label) to the window BODY. A thick_line drew its full
    // span in absolute coordinates, so a fixture outside the plotted extent painted across the
    // window title and the neighbour window. The viewport clips every primitive; coordinates are
    // shifted into viewport space here, so the picture is unchanged inside the body and cannot
    // escape it.
    // Clip to the PLOT area, not the whole body: the old viewport let long wireframe edges cross
    // the stage bar and the caption lines (audit R3 §4.4). Coordinates below stay relative to (x,y).
    const int clip_y = plot_top + 22;
    const int clip_h = std::max(1, h - bar_h - 22);
    s.push_viewport(x, clip_y, w, clip_h);
    bool any_label = false;
    std::vector<std::pair<int, int>> placed_labels;
    for (const auto& it : geo.items) {
      if (!it.mesh.empty()) {
        std::vector<std::pair<int, int>> edges;
        edges.reserve(it.mesh.indices.size() / 3);
        const std::size_t nv = it.mesh.vertices.size() / 3;
        for (std::size_t t = 0; t + 2 < it.mesh.indices.size(); t += 3) {
          for (int e = 0; e < 3; ++e) {
            int a = static_cast<int>(it.mesh.indices[t + e]);
            int b2 = static_cast<int>(it.mesh.indices[t + (e + 1) % 3]);
            if (a >= static_cast<int>(nv) || b2 >= static_cast<int>(nv) || a == b2)
              continue;
            if (a > b2)
              std::swap(a, b2);
            edges.emplace_back(a, b2);
          }
        }
        std::sort(edges.begin(), edges.end());
        edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
        std::vector<int> sxv(nv), syv(nv);
        for (std::size_t v = 0; v < nv; ++v) {
          const float wx = it.x + it.mesh.vertices[v * 3] * it.scale;
          const float wy = it.y + it.mesh.vertices[v * 3 + 1] * it.scale;
          const float wz = it.z + it.mesh.vertices[v * 3 + 2] * it.scale;
          const auto p = gma2port::stage_project(wx, wy, wz, scale, cx, cy, px0, py0);
          sxv[v] = static_cast<int>(p.sx) - x;
          syv[v] = static_cast<int>(p.sy) - clip_y;
        }
        for (const auto& [a, b2] : edges)
          s.thick_line(static_cast<float>(sxv[a]), static_cast<float>(syv[a]),
                       static_cast<float>(sxv[b2]), static_cast<float>(syv[b2]), 1.0f,
                       t_.accent_dark);
        ++wire_items;
        ++drawn;
        continue;
      }
      const int sx = static_cast<int>(px0 + (it.x - cx) * scale) - x;
      const int sy = static_cast<int>(py0 - (it.y - cy) * scale) - clip_y;
      if (sx < 0 || sx >= w || sy < 0 || sy >= clip_h)
        continue;
      // The decoded item is scenery, not a proven fixture identity. Do not color every object
      // as selected merely because the programmer has any arbitrary selection.
      s.fill_rect(sx - 1, sy - 1, 3, 3, t_.accent_dark);
      if (!it.name.empty()) {
        std::string nm = it.name;
        if (nm.size() > 16)
          nm.resize(16);
        // Avoid piling every label on the same spot after Zoom to Fit: nudge a colliding label
        // down until its box is free (audit R3 §4.4 "имена наложены в центре").
        int ly = sy - 4;
        const int lw = gma2port::stroke_text_width(nm, 9);
        for (int guard = 0; guard < 10; ++guard) {
          bool hit = false;
          for (const auto& pl : placed_labels)
            if (sx + 4 < pl.first + 90 && pl.first < sx + 4 + lw + 6 &&
                ly < pl.second + 11 && pl.second < ly + 11) {
              hit = true;
              break;
            }
          if (!hit)
            break;
          ly += 11;
        }
        placed_labels.emplace_back(sx + 4, ly);
        s.stroke_text_line(sx + 4, ly, nm, t_.text, 9);
        any_label = true;
      }
      ++drawn;
    }
    s.pop_viewport(x, clip_y, w, clip_h);
    (void)any_label;
    char hdr[112];
    std::snprintf(hdr, sizeof hdr, "STAGE  %d items", static_cast<int>(geo.items.size()));
    s.stroke_text_line(x + 4, y + bar_h + 2, geo.limited ? std::string("Scenery limited: ")+hdr : hdr,
                       t_.text_dim, 9);
    // Same statement as the offscreen path: one function, so the two windows cannot word the gap
    // differently.
    if (geo.has_wireframe) {
      char wmsg[96];
      std::snprintf(wmsg, sizeof wmsg, "wireframe: %d meshed from DB_3D_MODEL", wire_items);
      s.stroke_text_line(x + 4, y + bar_h + 12, wmsg, t_.text_dim, 9);
    } else {
      s.stroke_text_line(x + 4, y + bar_h + 12, stage_wireframe_unavailable_reason(), t_.text_dim,
                         9);
    }
    if (drawn == 0)
      s.stroke_text_line(x + 4, y + bar_h + 22, "items lie outside the plotted extent", t_.warn, 9);
    break;
  }
  }
  static_cast<void>(browser);
  // §A2/A3 Tools ScrollBar vertical: drawn after the sheet content so it sits on top of any row
  // that ran to the edge, and only when scrollbar_needed() is true.
  if (vbar_visible)
    draw_scrollbar(s, t_, vbar, true);
  if (hbar_visible)
    draw_scrollbar(s, t_, hbar, false);
  // Bars last: they sit over the bottom rows of the sheet body.
  if (bar_h > 0)
    draw_sheet_bars(s, t_, session, show, window_type_int, x, y, w, full_h);
}


} // namespace gma2port

int gma2port::cue_sheet_sequence(const SessionState& session) {
  // Which executor the sheet follows. Each branch answers "no executor" honestly rather than
  // falling back to executor 1: a sheet that shows sequence 1 when nothing is linked is showing a
  // sequence the user never asked for.
  int exec = SessionState::kNoExecutor;
  switch (session.cue_sheet_link) {
  case SessionState::CueSheetLink::Selected:
    exec = session.selected_executor;
    break;
  case SessionState::CueSheetLink::NotLinked:
    exec = session.cue_sheet_executor;
    break;
  case SessionState::CueSheetLink::LastGo:
    // §A4: follow the executor the user pressed Go on last. The click path stores it in the session,
    // the command path stores it on the console; asking the console first means BOTH work. Falling
    // back to the session value keeps a purely-UI Go working when no console is attached.
    exec = session.console != nullptr ? session.console->last_go_executor()
                                      : SessionState::kNoExecutor;
    if (exec == SessionState::kNoExecutor)
      exec = session.last_go_executor;
    break;
  }
  if (exec == SessionState::kNoExecutor || exec < 0 || session.executors == nullptr)
    return 0;
  const auto idx = static_cast<std::size_t>(exec);
  if (idx >= session.executors->size())
    return 0;
  // The executor's SEQUENCE, not its number: an executor number is not a sequence number.
  return session.executors->sequence_of(idx);
}

gma2port::InfoPresentation gma2port::info_presentation(const SessionState& session,const ShowSummary& show,std::size_t cell){
  InfoPresentation out;if(!session.console||cell>=SessionState::kWindowCells)return out;
  const auto& c=*session.console;InfoContext context;
  if(auto selected=c.selected_executor_slot();selected&&c.executors())context.selected_sequence=c.executors()->sequence_of(*selected);
  if(context.selected_sequence>0){context.current_cue=c.current_cue_of(context.selected_sequence);context.next_cue=c.adjacent_cue(context.selected_sequence,context.current_cue,true);}
  context.last_go_object=c.last_started_info_object();
  out.key=resolve_info_target(session.info_windows[cell],context);if(!out.key){
    if(session.info_windows[cell].link==InfoLink::NotLinked&&session.window_native_data_verified[cell]&&session.window_native_data[cell])
      out.notice="Native Info target unavailable; click Info to pick";
    return out;
  }
  const auto k=*out.key;std::string name;
  const auto pool_name=[&](const auto& items,const std::string& id){auto it=std::find_if(items.begin(),items.end(),[&](const auto& i){return i.number==id;});if(it==items.end())return false;name=it->name;return true;};
  std::string address=std::to_string(k.primary);
  switch(k.kind){
    case InfoObjectKind::Sequence:out.object_exists=pool_name(show.sequences,address)||std::any_of(c.cues().begin(),c.cues().end(),[&](const auto& cue){return cue.sequence==k.primary;});break;
    case InfoObjectKind::Cue:{address+="."+std::to_string(k.secondary);const auto it=std::find_if(c.cues().begin(),c.cues().end(),[&](const auto& cue){return cue.sequence==k.primary&&cue.number==k.secondary;});if(it!=c.cues().end()){out.object_exists=true;name=it->label;}break;}
    case InfoObjectKind::Fixture:if(const auto* p=c.patch().find(k.primary)){out.object_exists=true;name=p->name;if(p->fixture_id)address=std::to_string(p->fixture_id);}break;
    case InfoObjectKind::Channel:for(const auto& p:c.patch().entries())if(p.channel_id==static_cast<std::uint32_t>(k.primary)){out.object_exists=true;name=p.name;break;}break;
    case InfoObjectKind::Group:if(session.programmer&&session.programmer->groups().count(k.primary)){out.object_exists=true;name=session.programmer->group_label(k.primary);}else out.object_exists=pool_name(show.groups,address);break;
    case InfoObjectKind::Preset:{address+="."+std::to_string(k.secondary);if(Programmer::preset_key_valid(k.primary,k.secondary)&&session.programmer){const int key=Programmer::preset_key(k.primary,k.secondary);if(session.programmer->presets().count(key)){out.object_exists=true;name=session.programmer->preset_label(key);}}if(!out.object_exists)out.object_exists=pool_name(show.presets,address);break;}
    case InfoObjectKind::Macro:out.object_exists=c.macros().count(k.primary)||pool_name(show.macros,address);break;
    case InfoObjectKind::Effect:if(const auto* e=c.effects().find(k.primary)){out.object_exists=true;name=e->name;}else out.object_exists=pool_name(show.effects,address);break;
    case InfoObjectKind::Layout:if(const auto* o=c.layouts().find(k.primary)){out.object_exists=true;name=o->name;}break;
    case InfoObjectKind::Timer:{auto it=c.timers().find(k.primary);if(it!=c.timers().end()){out.object_exists=true;name=it->second.name;}else out.object_exists=pool_name(show.timers,address);break;}
    case InfoObjectKind::View:address=std::to_string(k.secondary);if(auto* v=session.user_views.find(k.secondary)){out.object_exists=true;name=v->name;}break;
    case InfoObjectKind::Executor:if(c.executors()){address=std::to_string(k.primary)+"."+std::to_string(k.secondary);if(auto i=c.executors()->display_slot(static_cast<std::size_t>(k.primary-1),k.secondary)){out.object_exists=true;name=c.executors()->executors()[*i].label;}}break;
    default:break;
  }
  out.title=std::string(info_object_kind_name(k.kind))+" "+address+(name.empty()?"":" "+name);
  out.notes_available=c.info_note_known(k);
  out.editable=out.notes_available;return out;
}

std::vector<int> gma2port::patch_selected_from(const SessionState& session) {
  // Read the programmer's LIVE selection. A stored copy would go stale the moment the operator selects
  // something else, and the Fixtures bar would then act on a set nobody can see on screen.
  if (session.programmer == nullptr ||
      session.programmer->selection_kind() != ObjectKind::Fixture)
    return {};
  return session.programmer->selection();
}

bool gma2port::apply_sheet_number(SessionState& session, SheetKind kind, const char* label,
                                  int value, std::string& message) {
  message.clear();
  if (label == nullptr || std::strcmp(label, "Columns") != 0) {
    message = std::string(label != nullptr ? label : "(no label)") +
              ": this numeric control has no backend in this port";
    return false;
  }
  if (value < 1 || value > 512) {
    message = "Columns must be between 1 and 512 (got " + std::to_string(value) + "); left unchanged";
    return false;
  }
  switch (kind) {
  case SheetKind::Fixture:
    session.fixture_display.columns = value;
    message = "Fixture Sheet Columns: " + std::to_string(value);
    break;
  case SheetKind::Channel:
    session.channel_display.columns = value;
    message = "Channel Sheet Columns: " + std::to_string(value);
    break;
  case SheetKind::Dmx:
    session.dmx_columns = value;
    message = "DMX Sheet Columns: " + std::to_string(value);
    break;
  case SheetKind::SequenceExec:
    // The manual lists Columns for Channel, DMX, Fixture and Content sheets, not the Sequence
    // Executor sheet. Refuse by name instead of applying it to a layout that never reads it.
    message = "Columns: not an option on the Sequence Executor Sheet (manual: Channel, DMX, Fixture, Content)";
    return false;
  }
  return true;
}

void gma2port::apply_sheet_action(SessionState& session, std::size_t cell, SheetAction action,
                                  std::string& message, bool* ok) {
  message.clear();
  if (ok != nullptr)
    *ok = true;
  if (cell >= SessionState::kWindowCells) {
    message = "sheet: no such window cell";
    if (ok != nullptr)
      *ok = false;
    return;
  }
  switch (action) {
  case SheetAction::Close:
    // X closes the DIALOG; the window under it stays where it is.
    session.sheet_options_window = SessionState::kNoWindow;
    message = "closed by X (window kept)";
    break;
  case SheetAction::DeleteWindow:
    session.windows[cell] = SessionState::WindowType::Empty;
    session.sheet_options_window = SessionState::kNoWindow;
    message = "window deleted (cell now empty)";
    break;
  case SheetAction::SaveToDefault: {
    auto& opts = session.sheet_options[cell];
    // The mask names are selected through show-driven Choice rows and the Mask Control bar; the
    // session holds the live choice, so capture it before saving the per-kind default.
    opts.mask_filter_name = session.mask_filter_name;
    opts.local_mask_filter_name = session.local_mask_filter_name;
    if (opts.save_to_default())
      message = std::string("saved ") + sheet_kind_name(opts.kind()) + " defaults";
    else {
      // Two failures share this return: nothing to save and a write that failed. Neither is a
      // success, and the old branch left ok=true (audit R3 §4.3).
      message = std::string("could not save ") + sheet_kind_name(opts.kind()) +
                " defaults (nothing configured or the config file could not be written)";
      if (ok != nullptr)
        *ok = false;
    }
    break;
  }
  case SheetAction::LoadFromDefault: {
    auto& opts = session.sheet_options[cell];
    if (opts.load_from_default()) {
      message = std::string("loaded ") + sheet_kind_name(opts.kind()) + " defaults";
      // #60: a restored dialog must also restore the WORKING options the renderers read. Restoring
      // only the dialog's own array left the sheet unchanged until each control was clicked again.
      apply_sheet_options_to_session(session, opts.kind(), opts);
    } else {
      message = std::string("no ") + sheet_kind_name(opts.kind()) + " default was ever saved";
      if (ok != nullptr)
        *ok = false;
    }
    break;
  }
  }
}

bool gma2port::set_sheet_sort(SessionState& session, SheetKind kind, const std::string& label,
                                bool enabled, std::string& message) {
  if (kind == SheetKind::Fixture && label == "Fixture Sort") {
    session.fixture_display.fixture_sort = enabled;
    session.fixture_scroll = 0;
  } else if (kind == SheetKind::Fixture && label == "Feature Sort") {
    session.fixture_display.feature_sort = enabled;
    session.fixture_hscroll = 0;
  } else if (kind == SheetKind::Channel && label == "Channel Sort") {
    session.channel_display.channel_sort = enabled;
    session.channel_scroll = 0;
  } else {
    message = label + ": not a sort option for this sheet";
    return false;
  }
  // Working Display state is shared by each sheet kind in this implementation. Keep the matching
  // Display rows synchronized, without writing the Title Buttons visibility checkbox.
  std::size_t tab_count = 0;
  const auto* tabs = sheet_tabs(kind, tab_count);
  for (auto& opts : session.sheet_options) {
    if (opts.kind() != kind)
      continue;
    for (std::size_t t = 0; t < tab_count; ++t) {
      if (std::strcmp(tabs[t].name, "Display") != 0)
        continue;
      for (std::size_t c = 0; c < tabs[t].control_count; ++c)
        if (label == tabs[t].controls[c].label)
          static_cast<void>(opts.set_value(t, c, enabled ? 1 : 0));
    }
  }
  message = label + (enabled ? ": On" : ": Off");
  return true;
}

bool gma2port::press_title_button(SessionState& session, SheetKind kind, const std::string& label,
                                  std::string& message) {
  message.clear();
  // The two sheets share most Title Button names but not their Display structs (Fixture has
  // fixture_sort/feature_sort, Channel has sort), so the action is chosen per kind.
  if (kind == SheetKind::Fixture) {
    auto& d = session.fixture_display;
    if (label == "Fixture Sort")
      return set_sheet_sort(session, kind, label, !d.fixture_sort, message);
    if (label == "Feature Sort")
      return set_sheet_sort(session, kind, label, !d.feature_sort, message);
    if (label == "Prog Only" || label == "Set1") {
      d.prog_only = !d.prog_only;
      message = std::string("Prog Only: ") + (d.prog_only ? "On" : "Off");
      return true;
    }
    if (label == "Active Only" || label == "Set2") {
      d.active_only = !d.active_only;
      message = std::string("Active Only: ") + (d.active_only ? "On" : "Off");
      return true;
    }
    if (label == "Enable Mask") {
      d.enable_mask = !d.enable_mask;
      message = std::string("Enable Mask: ") + (d.enable_mask ? "On" : "Off");
      return true;
    }
    if (label == "Follow Mask" || label == "Follow Selected Mask") {
      d.follow_mask = !d.follow_mask;
      message = std::string("Follow Mask: ") + (d.follow_mask ? "On" : "Off");
      return true;
    }
  } else if (kind == SheetKind::Channel) {
    auto& d = session.channel_display;
    if (label == "Channel Sort")
      return set_sheet_sort(session, kind, label, !d.channel_sort, message);
    if (label == "Prog Only" || label == "Set1") {
      d.prog_only = !d.prog_only;
      message = std::string("Prog Only: ") + (d.prog_only ? "On" : "Off");
      return true;
    }
    if (label == "Active Only" || label == "Set2") {
      d.active_only = !d.active_only;
      message = std::string("Active Only: ") + (d.active_only ? "On" : "Off");
      return true;
    }
    if (label == "Enable Mask") {
      d.enable_mask = !d.enable_mask;
      message = std::string("Enable Mask: ") + (d.enable_mask ? "On" : "Off");
      return true;
    }
    if (label == "Follow Mask" || label == "Follow Selected Mask") {
      d.follow_mask = !d.follow_mask;
      message = std::string("Follow Mask: ") + (d.follow_mask ? "On" : "Off");
      return true;
    }
  }
  if (label == "Readout") {
    // Quick-access cycle through the supported readouts. Natural/Physical are refused by
    // readout_supported(), so cycling skips them rather than pretending to apply.
    static constexpr Readout kCycle[] = {Readout::Percent, Readout::Decimal, Readout::Hex,
                                         Readout::Decimal16, Readout::Hex16};
    std::size_t cur = 0;
    for (std::size_t i = 0; i < std::size(kCycle); ++i)
      if (kCycle[i] == session.readout)
        cur = i;
    session.readout = kCycle[(cur + 1) % std::size(kCycle)];
    message = std::string("Readout: ") + readout_name(session.readout);
    return true;
  }
  if (label == "Link Faders") {
    message = "Link Faders: no linked-fader state in this port";
    return false;
  }
  const char* why = control_unsupported_reason(kind, label.c_str());
  message = label + ": " + (why != nullptr ? why : "no backend in this port");
  return false;
}

void gma2port::apply_sheet_options_to_session(SessionState& session, SheetKind kind,
                                              const SheetOptionsState& opts) {
  // Restore the show-driven mask filter names the default was saved with (empty = none/cleared).
  session.mask_filter_name = opts.mask_filter_name;
  session.local_mask_filter_name = opts.local_mask_filter_name;
  session.local_mask_loaded = !opts.local_mask_filter_name.empty();
  std::size_t tn = 0;
  const SheetTab* tabs = sheet_tabs(kind, tn);
  for (std::size_t t = 0; t < tn; ++t) {
    // §A2 Title Buttons: this tab chooses which quick-access buttons are DRAWN in the header;
    // its Toggle rows are not the Display options behind them. Applying them here made a saved
    // "Readout = Hex" (Display Choice) turn into "Readout = Percent" because the Title Buttons tab
    // has an identically-named Toggle with value 0/1, and reset working sort/mask flags.
    if (std::string(tabs[t].name) == "Title Buttons")
      continue;
    for (std::size_t c = 0; c < tabs[t].control_count; ++c) {
      const SheetControl& ctl = tabs[t].controls[c];
      const char* label = ctl.label;
      const int v = opts.value(t, c);
      const std::string lbl = label;
      std::string ignored;
      if (ctl.kind == ControlKind::Button)
        continue; // Button rows are actions, they store no working option value
      if (!control_has_backend(kind, label))
        continue;
      if (lbl == "Columns") {
        (void)apply_sheet_number(session, kind, label, v, ignored);
      } else if (lbl == "Font") {
        const auto idx = static_cast<std::size_t>(v < 0 ? 0 : v) % kFontSizeCount;
        session.sheet_font_size = std::atoi(kFontSizes[idx]);
      } else if (lbl == "Readout") {
        session.readout = readout_at(static_cast<std::size_t>(v < 0 ? 0 : v) % kReadoutCount);
      } else if (lbl == "ScrollBar vertical") {
        session.sheet_scrollbar_vertical = v != 0;
      } else if (lbl == "ScrollBar horizontal") {
        session.sheet_scrollbar_horizontal = v != 0;
        if (v == 0) {
          session.fixture_hscroll = 0;
          session.cue_hscroll = 0;
        }
      } else if (lbl == "Select Layer") {
        session.active_value_layer =
            static_cast<std::size_t>(v < 0 ? 0 : v) % kSheetLayerCount;
      } else if (kind == SheetKind::Fixture) {
        auto& d = session.fixture_display;
        if (lbl == "Sheet Style") {
          d.style = v == 1 ? FixtureDisplay::Style::Vertical : FixtureDisplay::Style::Horizontal;
        } else if (lbl == "Hide Empty Cells") d.hide_empty = v != 0;
        else if (lbl == "Namefield") d.namefield = v != 0;
        else if (lbl == "Fixture Sort") d.fixture_sort = v != 0;
        else if (lbl == "Layer Control") session.layer_control = v != 0;
        else if (lbl == "Preset Control") session.preset_control = v != 0;
        else if (lbl == "Mask Control") session.mask_control = v != 0;
        else if (lbl == "Multi Control") session.multi_control = v != 0;
        else if (lbl == "Feature Sort") d.feature_sort = v != 0;
        else if (lbl == "Cue Colors") {
          const int clamped = (v < 0 || v > 2) ? 0 : v;
          d.cue_colors = clamped == 1 ? FixtureDisplay::CueColors::On
                        : clamped == 2 ? FixtureDisplay::CueColors::MyExec
                                       : FixtureDisplay::CueColors::Off;
        } else if (lbl == "Symbol Feature") d.symbol_feature = v != 0;
        else if (lbl == "Symbol Output")
          d.symbol_output =
              static_cast<FixtureDisplay::SymbolOutput>((v < 0 || v > 4) ? 0 : v);
        else if (lbl == "Preset Readout") {
          const int clamped = (v < 0 || v > 2) ? 1 : v;
          d.preset_readout = clamped == 0 ? FixtureDisplay::PresetReadout::Names
                             : clamped == 2 ? FixtureDisplay::PresetReadout::NumbersAndNames
                                            : FixtureDisplay::PresetReadout::Numbers;
        } else if (lbl == "Follow Selected Mask" || lbl == "Follow Mask") d.follow_mask = v != 0;
        else if (lbl == "Marker") d.markers = v != 0;
        else if (lbl == "Merge Same Values") d.merge_same_values = v != 0;
        else if (lbl == "Enable Mask") d.enable_mask = v != 0;
        else if (lbl == "Channel ID") d.channel_id = v != 0;
        else if (lbl == "Fixture ID") d.fixture_id = v != 0;
        else if (lbl == "Fixture Mask") session.local_mask.fixture_mask = v != 0;
        else if (lbl == "Fixture Invert") session.local_mask.fixture_invert = v != 0;
        else if (lbl == "Fixture Rule Show if") {
          session.local_mask.fixture_show_if = v != 0;
          if (v != 0) session.local_mask.fixture_hide_if = false;
        } else if (lbl == "Fixture Rule Hide if") {
          session.local_mask.fixture_hide_if = v != 0;
          if (v != 0) session.local_mask.fixture_show_if = false;
        } else if (lbl == "Attribute Mask") session.local_mask.attribute_mask = v != 0;
        else if (lbl == "Attribute Invert") session.local_mask.attribute_invert = v != 0;
        else if (lbl == "Attribute Rule Show if") {
          session.local_mask.attribute_show_if = v != 0;
          if (v != 0) session.local_mask.attribute_hide_if = false;
        } else if (lbl == "Attribute Rule Hide if") {
          session.local_mask.attribute_hide_if = v != 0;
          if (v != 0) session.local_mask.attribute_show_if = false;
        } else if (lbl == "Clear Fixture Mask") {
          if (v != 0) {
            session.local_mask.fixture_mask = false;
            session.local_mask.fixture_invert = false;
            session.local_mask.fixture_show_if = false;
            session.local_mask.fixture_hide_if = false;
            session.local_mask_filter_name.clear();
          }
        } else if (lbl == "Clear Attribute Mask") {
          if (v != 0) {
            session.local_mask.attribute_mask = false;
            session.local_mask.attribute_invert = false;
            session.local_mask.attribute_show_if = false;
            session.local_mask.attribute_hide_if = false;
          }
        }
      } else if (kind == SheetKind::Channel) {
        auto& d = session.channel_display;
        if (lbl == "Channel ID") d.channel_id = v != 0;
        else if (lbl == "Fixture ID") d.fixture_id = v != 0;
        else if (lbl == "Hide Empty Cells") d.hide_empty = v != 0;
        else if (lbl == "Enable Mask") d.enable_mask = v != 0;
        else if (lbl == "Follow Selected Mask" || lbl == "Follow Mask") d.follow_mask = v != 0;
        else if (lbl == "Marker") d.markers = v != 0;
        else if (lbl == "Layer Control") session.layer_control = v != 0;
        else if (lbl == "Preset Control") session.preset_control = v != 0;
        else if (lbl == "Mask Control") session.mask_control = v != 0;
        else if (lbl == "Multi Control") session.multi_control = v != 0;
        else if (lbl == "Namefield") d.namefield = v != 0;
        else if (lbl == "Cue Colors") {
          const int clamped = (v < 0 || v > 2) ? 0 : v;
          d.cue_colors = clamped == 1 ? FixtureDisplay::CueColors::On
                        : clamped == 2 ? FixtureDisplay::CueColors::MyExec
                                       : FixtureDisplay::CueColors::Off;
        } else if (lbl == "Symbol Output")
          d.symbol_output =
              static_cast<FixtureDisplay::SymbolOutput>((v < 0 || v > 4) ? 0 : v);
        else if (lbl == "Preset Readout") {
          const int clamped = (v < 0 || v > 2) ? 1 : v;
          d.preset_readout = clamped == 0 ? FixtureDisplay::PresetReadout::Names
                             : clamped == 2 ? FixtureDisplay::PresetReadout::NumbersAndNames
                                            : FixtureDisplay::PresetReadout::Numbers;
        } else if (lbl == "Symbol Feature") d.symbol_feature = v != 0;
        else if (lbl == "Channel Sort") d.channel_sort = v != 0;
        else if (lbl == "Fixture Mask") session.local_mask.fixture_mask = v != 0;
        else if (lbl == "Fixture Invert") session.local_mask.fixture_invert = v != 0;
        else if (lbl == "Fixture Rule Show if") {
          session.local_mask.fixture_show_if = v != 0;
          if (v != 0) session.local_mask.fixture_hide_if = false;
        } else if (lbl == "Fixture Rule Hide if") {
          session.local_mask.fixture_hide_if = v != 0;
          if (v != 0) session.local_mask.fixture_show_if = false;
        } else if (lbl == "Attribute Mask") session.local_mask.attribute_mask = v != 0;
        else if (lbl == "Attribute Invert") session.local_mask.attribute_invert = v != 0;
        else if (lbl == "Attribute Rule Show if") {
          session.local_mask.attribute_show_if = v != 0;
          if (v != 0) session.local_mask.attribute_hide_if = false;
        } else if (lbl == "Attribute Rule Hide if") {
          session.local_mask.attribute_hide_if = v != 0;
          if (v != 0) session.local_mask.attribute_show_if = false;
        } else if (lbl == "Clear Fixture Mask") {
          if (v != 0) {
            session.local_mask.fixture_mask = false;
            session.local_mask.fixture_invert = false;
            session.local_mask.fixture_show_if = false;
            session.local_mask.fixture_hide_if = false;
            session.local_mask_filter_name.clear();
          }
        } else if (lbl == "Clear Attribute Mask") {
          if (v != 0) {
            session.local_mask.attribute_mask = false;
            session.local_mask.attribute_invert = false;
            session.local_mask.attribute_show_if = false;
            session.local_mask.attribute_hide_if = false;
          }
        }
      } else if (kind == SheetKind::Dmx) {
        if (lbl == "Show Additional") {
          const auto count = static_cast<int>(kDmxAdditionalCount);
          session.dmx_additional =
              static_cast<DmxAdditional>((v < 0 || v >= count) ? 0 : v);
        } else if (lbl == "DMX Readout Absolute") session.dmx_readout_absolute = v != 0;
        else if (lbl == "Show Only Selected") session.dmx_only_selected = v != 0;
        else if (lbl == "Programmer Colors") session.dmx_programmer_colors = v != 0;
        else if (lbl == "Link Encoders") session.dmx_link_encoders = v != 0;
      } else if (kind == SheetKind::SequenceExec) {
        if (lbl == "Hide Timing Countdown") session.cue_hide_timing = v != 0;
        else if (lbl == "Autoscroll" || lbl == "Auto Scroll") session.cue_autoscroll = v != 0;
        else if (lbl == "Link Mode")
          session.cue_sheet_link =
              v == 1 ? SessionState::CueSheetLink::Selected
              : v == 2 ? SessionState::CueSheetLink::LastGo
                       : SessionState::CueSheetLink::NotLinked;
        else if (lbl == "Link Encoders") session.cue_link_encoders = v != 0;
        else if (lbl == "Set1") session.cue_column_set = 0;
        else if (lbl == "Set2") session.cue_column_set = 1;
        else if (lbl == "Set3") session.cue_column_set = 2;
        else if (lbl == "Set4") session.cue_column_set = 3;
        else if (lbl == "Set5") session.cue_column_set = 4;
      }
    }
  }
}

std::optional<gma2port::MonitorWindowKind> gma2port::monitor_kind_of(SessionState::WindowType wt){
    using W=SessionState::WindowType;using M=MonitorWindowKind;
    switch(wt){case W::Clock:return M::Clock;case W::RunningPlaybacks:return M::RunningPlaybacks;case W::RunningEffects:return M::RunningEffects;case W::SequenceInfo:return M::SequenceInfo;default:return {};}
}
gma2port::MonitorMetadata gma2port::monitor_metadata(const SessionState& session,const ShowSummary& show){
    MonitorMetadata m;
    for(const auto& item:show.sequences){int id=0;const char* start=item.number.data();const char* end=start+item.number.size();const auto result=std::from_chars(start,end,id);if(result.ec==std::errc{}&&result.ptr==end&&id>0)m.sequence_names[id]=item.name;}
    if(session.console&&!session.console->source_show().empty())for(const auto& item:show.effects){int id=0;const char* start=item.number.data();const char* end=start+item.number.size();const auto result=std::from_chars(start,end,id);if(result.ec==std::errc{}&&result.ptr==end&&id>0&&!session.console->effects().find(id))++m.unexecutable_effect_count;}
    return m;
}

std::optional<gma2port::ControlWindowKind> gma2port::control_kind_of(SessionState::WindowType wt){
    using W=SessionState::WindowType;using K=ControlWindowKind;
    switch(wt){case W::CommandSection:return K::CommandSection;case W::CommandWingBar:return K::CommandWingBar;case W::EncoderBar:return K::EncoderBar;default:return {};}
}
std::optional<gma2port::SystemWindowKind> gma2port::system_kind_of(SessionState::WindowType wt){
    using W=SessionState::WindowType;using K=SystemWindowKind;
    switch(wt){case W::DeskStatus:return K::DeskStatus;case W::SystemMonitor:return K::SystemMonitor;case W::MessageCenter:return K::MessageCenter;case W::Performance:return K::Performance;default:return {};}
}

std::optional<gma2port::SelectionWindowKind> gma2port::selection_kind_of(SessionState::WindowType wt){
    using W=SessionState::WindowType;using K=SelectionWindowKind;
    switch(wt){
    case W::FilterPool:return K::FilterPool;
    case W::MaskPool:return K::MaskPool;
    case W::WorldPool:return K::WorldPool;
    case W::MatricksPool:return K::MatricksPool;
    case W::CommandFilter:return K::CommandFilter;
    default:return {};
    }
}
std::optional<gma2port::TimecodeWindowKind> gma2port::timecode_kind_of(SessionState::WindowType wt){
    using W=SessionState::WindowType;using K=TimecodeWindowKind;
    switch(wt){case W::TimecodePool:return K::Pool;case W::TimecodeSlots:return K::Slots;case W::TimecodeView:return K::Timeline;default:return {};}
}
bool gma2port::is_stage5_grid_pool(SessionState::WindowType wt){
    using W=SessionState::WindowType;
    switch(wt){
    case W::PagesExec:case W::Universes:case W::CameraPool:case W::FormPool:
    case W::FilterPool:case W::MaskPool:case W::WorldPool:case W::MatricksPool:
    case W::TimecodePool:case W::TimecodeSlots:return true;
    default:return false;
    }
}
bool gma2port::stage5_full_frame(SessionState::WindowType wt){
    return wt==SessionState::WindowType::Smart||wt==SessionState::WindowType::Help;
}
gma2port::PageWindowContext gma2port::make_page_window_context(const SessionState& session){
    return {session.executors,session.fader_page,session.button_page};
}
gma2port::UniverseWindowContext gma2port::make_universe_window_context(const SessionState& session){
    return {session.console?&session.console->patch():nullptr,session.universe,session.protocol};
}
std::optional<std::size_t> gma2port::selection_editor_active(const SessionState& session){
    const auto active=[&](std::size_t cell){
        if(cell>=session.windows.size()||!selection_kind_of(session.windows[cell]))return false;
        const auto& state=session.stage5_windows[cell].selection;
        return state.editor!=SelectionEditor::Closed||state.label_edit!=SelectionLabelEdit::None;
    };
    if(active(session.focus_window))return session.focus_window;
    for(std::size_t cell=0;cell<session.windows.size();++cell)if(active(cell))return cell;
    return {};
}
void gma2port::render_stage5_editor(Surface& s,const Theme& t,Rect host,const SessionState& session){
    if(session.selection_pools&&session.selection_pool_state)
        if(auto cell=selection_editor_active(session))
            render_selection_pool_editor(s,t,host,*session.selection_pools,*session.selection_pool_state,
                                         session.stage5_windows[*cell].selection,session.selection_pool_context);
}
gma2port::Rect gma2port::stage_camera_link_anchor(Rect body){
    const auto a=stage_bar_rect(body.x,body.y,body.w,StageBarButton::LinkSelected);
    return a.empty?Rect{}:Rect{a.x,a.y,a.w,a.h};
}
std::optional<gma2port::StageCamera> gma2port::stage_window_camera(const SessionState& session,std::size_t cell){
    const auto& fallback=session.stage_preview.camera;
    if(cell>=session.windows.size()||!session.camera_store)return fallback;
    const auto& settings=session.stage5_windows[cell].camera_link;
    const auto slot=camera_link_slot(*session.camera_store,settings);
    // No chosen camera means the ordinary independent per-screen preview
    // remains authoritative. A chosen but unreadable native object is not
    // a license to silently use this default pose instead.
    if(slot==0&&!settings.fixed_slot)return fallback;
    const auto& state=session.stage5_windows[cell];
    if(state.camera_inspection_pose&&slot==state.camera_inspection_slot&&
       session.camera_store->revision()==state.camera_inspection_revision){
        auto pose=*state.camera_inspection_pose;pose.wireframe=fallback.wireframe;return pose;
    }
    return camera_link_pose(*session.camera_store,settings,fallback.wireframe);
}
bool gma2port::stage_camera_inspection_set(Stage5WindowState& state,const CameraStore& store,const StageCamera& pose){
    const int slot=camera_link_slot(store,state.camera_link);const auto* camera=store.find(slot);
    if(!camera||camera->origin!=CameraOrigin::NativePerspective||!camera->pose||!valid_stage_camera(pose))return false;
    state.camera_inspection_pose=pose;state.camera_inspection_slot=slot;state.camera_inspection_revision=store.revision();
    return true;
}
bool gma2port::render_stage5_window(Surface& s,const Theme& t,Rect frame,Rect body,SessionState::WindowType wt,
                                     const SessionState& session,std::size_t cell){
    using W=SessionState::WindowType;
    if(!is_stage5_grid_pool(wt)&&!stage5_full_frame(wt)&&!selection_kind_of(wt)&&!timecode_kind_of(wt))return false;
    const Rect r=stage5_full_frame(wt)?frame:body;
    if(r.empty())return true;
    auto unavailable=[&](std::string message){
        s.fill_rect(r.x,r.y,r.w,r.h,t.well);s.frame_rect(r.x,r.y,r.w,r.h,t.frame);
        while(!message.empty()&&stroke_text_width(message,10)>r.w-6)message.pop_back();
        if(r.h>=14)s.stroke_text_line(r.x+3,r.y+3,message,t.warn,10);
    };
    if(cell>=session.windows.size()){unavailable("Window state unavailable");return true;}
    const auto& state=session.stage5_windows[cell];const auto shape=session.pool_grid_for(cell);
    switch(wt){
    case W::PagesExec:
        render_page_window(s,t,r,PageWindowKind::Exec,state.page,make_page_window_context(session),shape);return true;
    case W::Universes:
        render_universe_window(s,t,r,state.universe,make_universe_window_context(session),shape);return true;
    case W::Smart:
        if(session.console&&session.programmer)render_smart_window(s,t,r,*session.console,*session.programmer,state.smart,session.active_attribute_tab);
        else unavailable("Selected fixture metadata unavailable");
        return true;
    case W::Help:render_help_window(s,t,r,state.help);return true;
    case W::CameraPool:
        if(session.camera_store)render_camera_pool(s,t,r,*session.camera_store,state.camera_pool,shape);
        else unavailable("Camera collection unavailable");
        return true;
    case W::FormPool:
        if(session.form_store)render_form_pool(s,t,r,*session.form_store,state.form_pool,shape);
        else unavailable("Form collection unavailable");
        return true;
    default:break;
    }
    if(auto kind=selection_kind_of(wt)){
        if(session.selection_pools&&session.selection_pool_state)
            render_selection_pool_window(s,t,r,*kind,*session.selection_pools,*session.selection_pool_state,state.selection,session.selection_pool_context,shape);
        else unavailable("Selection object model unavailable");
        return true;
    }
    if(auto kind=timecode_kind_of(wt)){
        if(session.timecode_store)render_timecode_window(s,t,r,*kind,*session.timecode_store,state.timecode,shape);
        else unavailable("Timecode collection unavailable");
        return true;
    }
    return true;
}

bool gma2port::is_stage6_grid_pool(SessionState::WindowType type){
    using W=SessionState::WindowType;
    return type==W::ImagePool||type==W::PluginPool||type==W::ChannelPages;
}
bool gma2port::stage6_full_frame(SessionState::WindowType type){
    using W=SessionState::WindowType;
    return type==W::Rdm||type==W::NetworkDimmer||type==W::SoundInput||type==W::Agenda||
        type==W::CitpViewer||type==W::PixelMapper||type==W::Masters;
}
bool gma2port::stage6_external_preview_sensitive(SessionState::WindowType type){
    using W=SessionState::WindowType;
    // Never persist a screenshot of a live external provider or responder in
    // a View thumbnail. Pixel Mapper can display real provider frames too.
    return type==W::Rdm||type==W::NetworkDimmer||type==W::SoundInput||type==W::CitpViewer||type==W::PixelMapper;
}
bool gma2port::render_stage6_window(Surface& s,const Theme& t,Rect frame,Rect body,SessionState::WindowType type,
                                    const SessionState& session,std::size_t cell,bool thumbnail){
    using W=SessionState::WindowType;
    const bool timer=type==W::Pool&&cell<session.windows.size()&&session.pool_kind_for(cell)==PoolKind::Timer;
    if(!timer&&!is_stage6_grid_pool(type)&&!stage6_full_frame(type))return false;
    const Rect r=stage6_full_frame(type)?frame:body;
    if(r.empty())return true;
    auto unavailable=[&](std::string message){s.fill_rect(r.x,r.y,r.w,r.h,t.well);s.frame_rect(r.x,r.y,r.w,r.h,t.frame);
        while(!message.empty()&&stroke_text_width(message,10)>r.w-6)message.pop_back();
        if(r.h>=14)s.stroke_text_line(r.x+3,r.y+3,message,t.warn,10);};
    if(cell>=session.windows.size()){unavailable("Window state unavailable");return true;}
    const auto& state=session.stage6_windows[cell];const auto shape=session.pool_grid_for(cell);
    if(timer){
        if(thumbnail){TimerPoolWindowState neutral;neutral.start_stop=state.timer.start_stop;render_timer_pool(s,t,r,session,neutral,shape);}
        else render_timer_pool(s,t,r,session,state.timer,shape);
        return true;
    }
    // Saved thumbnails do not capture live device UID/telemetry, waveform
    // data, provider frames or source identities. Local authored geometry
    // and images are still genuine content of the show being previewed.
    static const DeviceSnapshotStore no_devices;
    static const SoundInputModel no_sound;
    static const MediaFrameHub no_media;
    const auto& devices=!thumbnail&&session.device_store?*session.device_store:no_devices;
    const auto& media=!thumbnail&&session.media_hub?*session.media_hub:no_media;
    switch(type){
    case W::Rdm:render_rdm_window(s,t,r,devices,state.rdm,thumbnail?RdmSelectionContext{}:session.rdm_context);return true;
    case W::NetworkDimmer:render_ndp_window(s,t,r,devices,state.ndp);return true;
    case W::SoundInput:render_sound_input_window(s,t,r,!thumbnail&&session.sound_input?*session.sound_input:no_sound);return true;
    case W::PluginPool:
        if(session.plugin_store)render_plugin_pool(s,t,r,*session.plugin_store,state.plugin,shape);else unavailable("Plugin pool inventory unavailable");
        return true;
    case W::Agenda:
        if(session.agenda_store&&session.agenda_clock)render_agenda_window(s,t,r,*session.agenda_store,state.agenda,*session.agenda_clock);else unavailable("Agenda objects/local clock unavailable");
        return true;
    case W::CitpViewer:
        if(thumbnail){CitpViewerState neutral;neutral.requested_fps=state.citp.requested_fps;render_citp_viewer(s,t,r,media,neutral,0);}
        else render_citp_viewer(s,t,r,media,state.citp,session.media_now_ms);
        return true;
    case W::PixelMapper:
        if(session.pixel_mapper_store){if(thumbnail){PixelMapperWindowState neutral;neutral.area=state.pixel.area;neutral.output=state.pixel.output;
            neutral.grid=state.pixel.grid;neutral.areas_outputs=state.pixel.areas_outputs;neutral.move=state.pixel.move;render_pixel_mapper(s,t,r,*session.pixel_mapper_store,neutral,media,0);}
            else render_pixel_mapper(s,t,r,*session.pixel_mapper_store,state.pixel,media,session.media_now_ms);}
        else unavailable("Pixel Mapper authored geometry unavailable");
        return true;
    case W::Masters:
        if(session.group_master_store&&session.executors&&session.programmer&&session.special_master_inventory)
            render_master_window(s,t,r,*session.group_master_store,*session.executors,*session.programmer,*session.special_master_inventory,state.master,session.native_master_assignments);
        else unavailable("Master inventory unavailable");
        return true;
    case W::ImagePool:
        if(session.image_store)render_image_pool(s,t,r,*session.image_store,state.image,shape);else unavailable("Image pool inventory unavailable");
        return true;
    case W::ChannelPages:
        if(session.channel_page_store)render_channel_pages(s,t,r,*session.channel_page_store,state.channel_page,shape);else unavailable("Channel Page inventory unavailable");
        return true;
    default:return false;
    }
}

bool gma2port::timer_pool_inventory_known(const SessionState& session){
    if(!session.console)return false;
    const auto& stage=session.console->stage6();const auto& native=stage.auxiliary.native_timers;
    if(native.state==NativeTimerInventory::State::Ok)return true;
    // Ordinary local shows have no native inventory and actual Console
    // timers are authoritative. An absent/unreadable native collection or a
    // converted show carrying its diagnostic cannot prove empty positions.
    return stage.local_factory_stopwatch&&native.state==NativeTimerInventory::State::Missing&&native.diagnostic.empty();
}
std::vector<gma2port::PoolItem> gma2port::timer_pool_items(const SessionState& session){
    std::vector<PoolItem> out;if(!session.console)return out;
    const auto& native=session.console->stage6().auxiliary.native_timers;
    std::map<unsigned,PoolItem> items;
    for(const auto& [slot,timer]:native.objects){
        const std::string number=std::to_string(slot);
        const auto name=timer.name.empty()?"Native Timer "+number:timer.name;
        // Missing executable state is explicit even if the native scalar
        // decoder understood configuration; only actual runtime is control.
        items.emplace(slot,PoolItem{number,name+" [unavailable]",false});
    }
    for(const auto& [id,timer]:session.console->timers())if(id>0){
        const auto slot=static_cast<unsigned>(id);const std::string number=std::to_string(id);
        items[slot]={number,timer.name.empty()?"Timer "+number:timer.name,true};
    }
    out.reserve(items.size());for(auto& [slot,item]:items){(void)slot;out.push_back(std::move(item));}
    return out;
}

std::optional<std::size_t> gma2port::timer_editor_active(const SessionState& session){
    for(std::size_t cell=0;cell<session.windows.size();++cell)if(session.windows[cell]==SessionState::WindowType::Pool&&session.pool_kind_for(cell)==PoolKind::Timer){
        const auto& state=session.stage6_windows[cell].timer;if(state.editor||state.options)return cell;
    }
    return {};
}

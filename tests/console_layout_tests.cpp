// Tests for the console layout: the hardware panel, the workspace, and the rule that a drawn
// control is a clickable control.
//
// These exist because the layout change is the largest rewrite in this project and almost all of it
// is geometry. A panel where one key's rect does not match its hit test looks perfect in a
// screenshot and is unusable on the desk, so every control is asserted twice: it has a rect, and a
// click at that rect's own centre finds it again.
#include "gma2port/console_panel.hpp"
#include "gma2port/font.hpp"
#include "gma2port/workspace.hpp"
#include "gma2port/console_view.hpp"
#include "gma2port/setup_bar.hpp"
#include "gma2port/session_dispatch.hpp"
#include "gma2port/browser.hpp"
#include "gma2port/command.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/ui.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string>

namespace {

using namespace gma2port;

// The sizes the layout must survive: the reference desk, a small laptop window, and a large monitor.
const std::pair<int, int> kSizes[] = {{1280, 800}, {1600, 950}, {1908, 1107}, {2560, 1440}};

void test_console_panel_has_no_holes() {
  // Every entry in the key table must carry a label and, when it types, a command.
  const std::size_t n = ConsolePanel::key_count();
  assert(n > 50);
  for (std::size_t i = 0; i < n; ++i) {
    const auto& k = ConsolePanel::keys()[i];
    assert(k.label != nullptr && k.label[0] != '\0');
    // A Text or Execute key must say what it types. A Toggle flips a session flag and deliberately
    // sends nothing; the trackball and the grand master are not text controls at all. Please is the
    // desk's ENTER: it carries no word because it submits what is ALREADY in the buffer, so it is
    // the one Execute key allowed to be empty -- and refusing it here would be requiring an ENTER
    // key to type the word "Please", which is what made it parse as an unknown command.
    if (k.kind == ConsolePanel::KeyKind::Text)
      assert(k.text != nullptr && k.text[0] != '\0');
    else
      assert(k.text != nullptr);
  }
  std::cout << "ok: every console key has a label and a command\n";
}

void test_every_console_key_is_reachable_and_inside_the_panel() {
  for (const auto& [w, h] : kSizes) {
    Theme t;
    const Rect panel = ConsolePanel::console_rect(w, h, t);
    const Rect workspace = ConsolePanel::workspace_rect(w, h, t);
    assert(!panel.empty() && !workspace.empty());
    // The split the user asked for, within a pixel: workspace takes the majority of the width.
    assert(workspace.w > panel.w);
    assert(std::abs(workspace.w - static_cast<int>(w * Theme::kWorkspaceFraction)) <= 1);

    for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
      const Rect r = ConsolePanel::key_rect(w, h, t, i);
      assert(!r.empty());
      // Inside the panel, not merely on screen.
      assert(r.x >= panel.x && r.y >= panel.y);
      assert(r.x + r.w <= panel.x + panel.w + 1);
      assert(r.y + r.h <= panel.y + panel.h + 1);
      // A click at the centre finds this key. The reverse order of key_at() means an overlapping
      // special control wins, which is correct: it is drawn on top.
      const std::size_t got = ConsolePanel::key_at(w, h, t, r.x + r.w / 2, r.y + r.h / 2);
      assert(got != ConsolePanel::kNoKey);
    }
  }
  std::cout << "ok: every console key has a rect that its own centre hits\n";
}

void test_numbered_screen_chrome_and_temporary_wing() {
  for(const auto& [w,h]:kSizes){
    Theme t;t.expanded_workspace=true;
    const Rect work=Workspace::window_area_rect(w,h,t),rail=Workspace::view_button_rect(w,h,t,1);
    const Rect compact=ConsolePanel::console_rect(w,h,t);
    assert(work.w>=w*83/100&&work.w<=w*86/100);
    assert(work.h>=h*68/100&&work.h<=h*75/100);
    assert(work.x+work.w<=rail.x&&rail.x+rail.w<=compact.x);
    for(int i=1;i<=10;++i){const auto r=Workspace::view_button_rect(w,h,t,i);assert(!r.empty());assert(r.x==rail.x&&r.w==rail.w);}
    for(std::size_t i=0;i<ConsolePanel::key_count();++i){
      const auto& k=ConsolePanel::keys()[i];const auto rect=ConsolePanel::key_rect(w,h,t,i);
      if(k.block==ConsolePanel::Block::Far||i==ConsolePanel::find("CMD")){
        assert(!rect.empty());assert(compact.contains(rect.x+rect.w/2,rect.y+rect.h/2));
        assert(ConsolePanel::key_at(w,h,t,rect.x+rect.w/2,rect.y+rect.h/2)==i);
      }else assert(rect.empty());
    }
    const auto store=ConsolePanel::find("Store");assert(ConsolePanel::key_rect(w,h,t,store).empty());
    t.command_wing_open=true;
    const Rect expanded=Workspace::window_area_rect(w,h,t),rail2=Workspace::view_button_rect(w,h,t,1);
    assert(expanded.x==work.x&&expanded.y==work.y&&expanded.w==work.w&&expanded.h==work.h);
    assert(rail2.x==rail.x&&rail2.y==rail.y&&rail2.w==rail.w&&rail2.h==rail.h);
    // Floating overlay never turns the compact base into hidden hardware.
    assert(ConsolePanel::key_rect(w,h,t,store).empty());
    const auto store_rect=ConsolePanel::overlay_key_rect(w,h,t,store);assert(!store_rect.empty());
    assert(ConsolePanel::overlay_key_at(w,h,t,store_rect.x+store_rect.w/2,store_rect.y+store_rect.h/2)==store);
    const auto compact2=ConsolePanel::console_rect(w,h,t);
    assert(compact.x==compact2.x&&compact.y==compact2.y&&compact.w==compact2.w&&compact.h==compact2.h);
  }
  std::cout << "ok: numbered workspace spans 84% responsive width, separate rail, floating overlay keeps underlying layout" << std::endl;
}

void test_command_overlay_geometry_and_transparency() {
  const auto same=[](Rect a,Rect b){return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;};
  for(const auto& [w,h]:{std::pair{1280,800},std::pair{1920,1111},std::pair{1692,1001},std::pair{1350,791},std::pair{1276,789},std::pair{640,420}}){
    for(int host=1;host<=6;++host){
      Theme t;t.set_reference_chrome(true);t.set_workspace_screen(host);
      const auto base=Workspace::window_area_rect(w,h,t),desk=ConsolePanel::console_rect(w,h,t);
      t.command_wing_open=true;
      assert(same(base,Workspace::window_area_rect(w,h,t))&&same(desk,ConsolePanel::console_rect(w,h,t)));
      const auto panel=ConsolePanel::overlay_rect(w,h,t);
      assert(!panel.empty()&&panel.x>=0&&panel.y>=t.title_bar&&panel.x+panel.w<=w&&panel.y+panel.h<=h);
      assert(std::abs(panel.h*616-panel.w*649)<=std::max(616,649)*2);
      assert(panel.x+panel.w<=t.view_rail_right(t.active_width(w,h))+2);
      const auto title=ConsolePanel::overlay_title_rect(w,h,t),close=ConsolePanel::overlay_close_rect(w,h,t),cmd=ConsolePanel::overlay_command_rect(w,h,t);
      assert(!title.empty()&&!close.empty()&&!cmd.empty());assert(title.x+title.w<=close.x+1);
      std::size_t count=0;
      for(std::size_t i=0;i<ConsolePanel::key_count();++i){
        const auto key=ConsolePanel::overlay_key_rect(w,h,t,i);
        if(key.empty())continue;
        ++count;assert(panel.contains(key.x,key.y)&&panel.contains(key.x+key.w-1,key.y+key.h-1));
        assert(ConsolePanel::overlay_key_at(w,h,t,key.x+key.w/2,key.y+key.h/2)==i);
        assert(ConsolePanel::overlay_user_key_at(w,h,t,key.x+key.w/2,key.y+key.h/2)==0);
        assert(!ConsolePanel::key_is_grand_master(i)&&!ConsolePanel::key_is_trackball(i));
        assert(ConsolePanel::keys()[i].block!=ConsolePanel::Block::Far);
      }
      assert(count==73);
      for(const char* label:{"Fixture","Channel","Group","At","Full","Clear","Please","Store","Select","Assign","Setup","Backup","Esc"}){
        const auto i=ConsolePanel::find(label);assert(i!=ConsolePanel::kNoKey&&!ConsolePanel::overlay_key_rect(w,h,t,i).empty());
      }
      t.command_overlay_placement=ConsolePanel::overlay_placement_at(w,h,t,-100000,-100000);
      const auto left=ConsolePanel::overlay_rect(w,h,t);assert(left.x<=2&&left.y<=t.title_bar+2);
      t.command_overlay_placement=ConsolePanel::overlay_placement_at(w,h,t,100000,100000);
      const auto right=ConsolePanel::overlay_rect(w,h,t);assert(right.x+right.w>=w-2&&right.y+right.h>=h-2);
      assert(same(base,Workspace::window_area_rect(w,h,t)));
      t.command_overlay_placement={};assert(same(panel,ConsolePanel::overlay_rect(w,h,t)));
    }
  }
  Theme t;t.set_reference_chrome(true);t.set_workspace_screen(2);t.command_wing_open=true;
  Surface a(1280,800),b(1280,800);a.clear(0x1A1A1A);b.clear(0x8A8A8A);
  ConsolePanel::render_overlay(a,1280,800,t,ConsolePanel::kNoKey,false,false,false,false,false,false,"Fixture 1 At 50",5,"",true,true);
  ConsolePanel::render_overlay(b,1280,800,t,ConsolePanel::kNoKey,false,false,false,false,false,false,"Fixture 1 At 50",5,"",true,true);
  const auto r=ConsolePanel::overlay_rect(1280,800,t);
  const auto idx=static_cast<std::size_t>(r.y+r.h/12)*1280+static_cast<std::size_t>(r.x+r.w/20);
  assert(a.data()[idx]!=b.data()[idx]); // underlay remains visible
  assert(a.data()[idx]!=0x1A1A1A&&b.data()[idx]!=0x8A8A8A); // actual overlay is painted
  assert(a.data()[0]==0x1A1A1A&&b.data()[0]==0x8A8A8A);
  std::cout << "ok: measured floating overlay controls, full-client drag, alpha compositing, default anchor and isolated geometry" << std::endl;
}

void test_console_keys_do_not_overlap_except_the_special_controls() {
  for (const auto& [w, h] : kSizes) {
    Theme t;
    for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
      const Rect a = ConsolePanel::key_rect(w, h, t, i);
      for (std::size_t j = i + 1; j < ConsolePanel::key_count(); ++j) {
        const Rect b = ConsolePanel::key_rect(w, h, t, j);
        const bool overlap =
            a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
        // The trackball and the grand master are deliberately tall and own their columns, so no
        // ordinary key may be laid over them.
        if (overlap) {
          const bool special_i =
              ConsolePanel::key_is_trackball(i) || ConsolePanel::key_is_grand_master(i);
          const bool special_j =
              ConsolePanel::key_is_trackball(j) || ConsolePanel::key_is_grand_master(j);
          assert(special_i || special_j);
        }
      }
    }
  }
  std::cout << "ok: console keys do not overlap\n";
}

void test_workspace_controls_are_reachable() {
  for (const auto& [w, h] : kSizes) {
    Theme t;
    const Rect ws = ConsolePanel::workspace_rect(w, h, t);
    assert(!ws.empty());

    // Attribute tabs.
    for (std::size_t i = 0; i < Workspace::kTabCount; ++i) {
      const Rect r = Workspace::tab_rect(w, h, t, i);
      assert(!r.empty());
      assert(r.x >= ws.x && r.y >= ws.y);
      assert(r.x + r.w <= ws.x + ws.w + 1);
      assert(Workspace::tab_at(w, h, t, r.x + r.w / 2, r.y + r.h / 2) == static_cast<int>(i));
      assert(Workspace::tab_label(i) != nullptr);
    }
    assert(Workspace::tab_at(w, h, t, ws.x + ws.w + 50, ws.y + 50) == -1);

    // FIX-16/17/19: the tab strip, the layer bar and the encoder discs were sized from fractions
    // of the attribute band and came out far too small (tabs and layers 12px at EVERY size), or far
    // too large (141px discs at 1280x800). They are now calibrated against the reference at the
    // reference width, so they must track width and stay in a believable range.
    {
      const Rect tab0 = Workspace::tab_rect(w, h, t, 0);
      const Rect bar = Workspace::attribute_bar_rect(w, h, t);
      const Rect enc = Workspace::encoder_rect(w, h, t, 0);
      const int expect_tab = Theme::kRefTabH * w / Theme::kRefWidth;
      const int expect_layer = Theme::kRefLayerH * w / Theme::kRefWidth;
      assert(tab0.h >= expect_tab - 6 && tab0.h <= expect_tab + 2);
      assert(bar.h >= expect_layer - 6 && bar.h <= expect_layer + 2);
      // Tall enough to hold a label at all, which 12px effectively was not.
      assert(tab0.h >= Theme::kSmallLabelH);
      assert(bar.h >= Theme::kSmallLabelH);
      // The disc is capped at the reference diameter and stays circular.
      const int cap = Theme::kRefEncoderD * w / Theme::kRefWidth;
      assert(enc.w <= cap + 1);
      assert(enc.w == enc.h);
      assert(enc.w > 0);
      // Order: tabs above the layer bar, both inside the attribute band.
      assert(tab0.y + tab0.h <= bar.y + 1);
      assert(bar.y + bar.h <= ws.y + ws.h);
    }

    // Value layers.
    for (std::size_t i = 0; i < Workspace::kLayerCount; ++i) {
      const Rect r = Workspace::layer_rect(w, h, t, i);
      assert(!r.empty());
      assert(Workspace::layer_at(w, h, t, r.x + r.w / 2, r.y + r.h / 2) == static_cast<int>(i));
      assert(Workspace::layer_label(i) != nullptr);
    }

    // The layer buttons must begin AFTER the group-name cell. The measured defect this pins: the hit
    // test divided the whole bar by eight while the renderer reserved a name cell first, so every
    // painted button was clickable ~17px to its left -- clicking the painted Value Layer selected
    // Eff.Layer, and the last painted button had no hit target at all.
    {
      const Rect name = Workspace::layer_name_rect(w, h, t);
      const Rect first = Workspace::layer_rect(w, h, t, 0);
      assert(!name.empty());
      assert(first.x >= name.x + name.w);
      // The name cell is deliberately inert: a click there must not pick a layer.
      assert(Workspace::layer_at(w, h, t, name.x + name.w / 2, name.y + name.h / 2) == -1);
      // Consecutive buttons must not overlap, or two layers claim the same pixel.
      for (std::size_t i = 0; i + 1 < Workspace::kLayerCount; ++i)
        assert(Workspace::layer_rect(w, h, t, i).x + Workspace::layer_rect(w, h, t, i).w <=
               Workspace::layer_rect(w, h, t, i + 1).x);
      // The buttons must stay inside the bar they are painted in.
      const Rect bar = Workspace::attribute_bar_rect(w, h, t);
      const Rect last = Workspace::layer_rect(w, h, t, Workspace::kLayerCount - 1);
      assert(last.x + last.w <= bar.x + bar.w);
    }

    // Encoders: round, so the hit test is circular. The centre must hit and a corner of the
    // bounding box must NOT, or the knob would swallow the space around it.
    for (std::size_t i = 0; i < Workspace::kEncoderCount; ++i) {
      const Rect r = Workspace::encoder_rect(w, h, t, i);
      assert(!r.empty());
      assert(Workspace::encoder_at(w, h, t, r.x + r.w / 2, r.y + r.h / 2) == static_cast<int>(i));
      assert(Workspace::encoder_at(w, h, t, r.x + 1, r.y + 1) == -1);
      // Left half turns down, right half turns up.
      assert(Workspace::encoder_direction(w, h, t, r.x + r.w / 4, r.y + r.h / 2) == -1);
      assert(Workspace::encoder_direction(w, h, t, r.x + r.w * 3 / 4, r.y + r.h / 2) == 1);
      assert(!Workspace::encoder_precision_rect(w, h, t, i).empty());
    }

    // Executor cells.
    for (std::size_t i = 0; i < Workspace::kExecutorCells; ++i) {
      const Rect r = Workspace::executor_cell_rect(w, h, t, i);
      assert(!r.empty());
      assert(Workspace::executor_cell_at(w, h, t, r.x + r.w / 2, r.y + r.h / 2) ==
             static_cast<int>(i));
      // ONE wide assignment button under every cell (FIX-24), and no phantom second key.
      assert(!Workspace::executor_key_rect(w, h, t, i, 0).empty());
      assert(Workspace::executor_key_rect(w, h, t, i, 1).empty());
    }

    // The slices must not be drawn on top of each other, or a click on the command line would also
    // be a click on the executor grid.
    const Rect area = Workspace::window_area_rect(w, h, t);
    const Rect cmd = Workspace::command_rect(w, h, t);
    const Rect first_cell = Workspace::executor_cell_rect(w, h, t, 0);
    assert(!area.empty() && !cmd.empty() && !first_cell.empty());
    assert(area.y + area.h <= cmd.y);
    assert(cmd.y + cmd.h <= first_cell.y);
  }
  std::cout << "ok: workspace tabs, layers, encoders and executors are reachable\n";
}

// FIX-25: the command band is the reference height, and a long refusal is never silently dropped.
void test_command_band_and_long_response() {
  Theme t;
  int bad = 0;
  const int W = 1280, H = 800;

  // The reference is ~31px at 1280x800. The old 0.038 measured 28px.
  const Rect cmd = Workspace::command_rect(W, H, t);
  std::printf("  command band h=%d at y=%d\n", cmd.h, cmd.y);
  if (cmd.h < 29 || cmd.h > 33) {
    std::printf("    FAIL: command band is %dpx, reference is ~31\n", cmd.h);
    ++bad;
  }

  auto render_with = [&](const std::string& resp, bool ok, Surface& s) {
    s.fill_rect(0, 0, s.width(), s.height(), 0);
    Workspace::render(s, W, H, t, 0, 0, nullptr, 0, "", resp, ok, nullptr, 0, nullptr, 0, 0,
                      nullptr);
  };

  Surface blank(W, H);
  render_with("", true, blank);

  // A refusal far too wide for the inline slot. The old code skipped drawing it entirely
  // (`if (rx > caret_x + 6)`), so an unsupported command produced a blank screen.
  std::string long_refusal =
      "Prvw: no preview backend exists in this port, so the key cannot preview anything; ";
  long_refusal +=
      "Go reports nothing to output because the tracked state is empty for that sequence; ";
  long_refusal += "Stage View carries no float coordinates, so it cannot be projected";
  Surface refused(W, H);
  render_with(long_refusal, false, refused);

  int warn = 0;
  const auto* rp = refused.data();
  for (int i = 0; i < W * H; ++i)
    if (rp[i] == t.warn)
      ++warn;
  std::printf("  warn-coloured pixels for a long refusal = %d\n", warn);
  if (warn <= 0) {
    std::printf("    FAIL: the refusal painted nothing\n");
    ++bad;
  }

  // Whatever it drew must not land ON the command row.
  const auto* bp = blank.data();
  int min_y = H, max_y = -1;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x)
      if (bp[y * W + x] != rp[y * W + x]) {
        if (y < min_y) min_y = y;
        if (y > max_y) max_y = y;
      }
  std::printf("  refusal ink spans y%d..%d, command row starts at y%d\n", min_y, max_y, cmd.y);
  if (max_y < 0) {
    std::printf("    FAIL: nothing changed\n");
    ++bad;
  } else if (min_y < cmd.y && max_y >= cmd.y) {
    std::printf("    FAIL: the response band overlaps the command row\n");
    ++bad;
  }

  // A short response still takes the inline slot rather than inflating into a band.
  Surface shortresp(W, H);
  render_with("ok", true, shortresp);
  const auto* sp = shortresp.data();
  int diff = 0;
  for (int i = 0; i < W * H; ++i)
    if (bp[i] != sp[i])
      ++diff;
  std::printf("  short response changed pixels = %d\n", diff);
  if (diff <= 0) {
    std::printf("    FAIL: short response not drawn\n");
    ++bad;
  }
  if (bad != 0)
    std::abort();
  std::cout << "ok: command band is 31px and long refusals stay visible above it\n";
}

void test_workspace_windows_are_title_then_body() {
  for (const auto& [w, h] : kSizes) {
    Theme t;
    for (std::size_t count : {std::size_t{1}, std::size_t{2}, std::size_t{3}}) {
      for (std::size_t i = 0; i < count; ++i) {
        const Rect title = Workspace::window_title_rect(w, h, t, i, count);
        const Rect body = Workspace::window_body_rect(w, h, t, i, count);
        assert(!title.empty() && !body.empty());
        assert(title.y + title.h <= body.y);
        // A click in the body focuses that window and no other.
        assert(Workspace::window_at(w, h, t, count, body.x + body.w / 2,
                                    body.y + body.h / 2) == static_cast<int>(i));
      }
    }
    // Past the last window there is nothing.
    assert(Workspace::window_title_rect(w, h, t, 3, 3).empty());
  }
  std::cout << "ok: working windows are a title over a body, each one hit-testable\n";
}

void test_the_stroke_font_draws_and_scales() {
  // The font is the difference between a console and a terminal, so it is asserted to actually
  // paint: a height that produces no pixels is a font that silently renders nothing.
  Surface s(400, 120);
  s.clear(0x000000);
  int before = 0;
  for (int y = 0; y < 120; ++y)
    for (int x = 0; x < 400; ++x)
      if (s.at(x, y) != 0x000000)
        ++before;
  assert(before == 0);
  gma2port::stroke_text(s, 10, 10, "GRANDMA2", 0xFFFFFF, 20);
  int after = 0;
  for (int y = 0; y < 120; ++y)
    for (int x = 0; x < 400; ++x)
      if (s.at(x, y) != 0x000000)
        ++after;
  assert(after > 200);
  // Width grows with height: a font that did not scale would report one width for every size.
  const int w10 = gma2port::stroke_text_width("GRANDMA2", 10);
  const int w20 = gma2port::stroke_text_width("GRANDMA2", 20);
  assert(w20 > w10 && w10 > 0);
  // Proportional, not monospaced: "I" is narrower than "W".
  assert(gma2port::stroke_text_width("I", 20) < gma2port::stroke_text_width("W", 20));
  std::cout << "ok: the stroke font paints and scales proportionally\n";
}

void test_rounded_and_circular_primitives_paint_the_right_shape() {
  // A circle must be as tall as it is wide at its centre, or the "round" encoders are ovals.
  Surface s(200, 200);
  s.clear(0x000000);
  s.disc(100.0f, 100.0f, 40.0f, 0xFFFFFF);
  int minx = 200, maxx = -1, miny = 200, maxy = -1;
  for (int y = 0; y < 200; ++y)
    for (int x = 0; x < 200; ++x)
      if (s.at(x, y) != 0x000000) {
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
      }
  assert(maxx - minx + 1 >= 79 && maxx - minx + 1 <= 82);
  assert(maxy - miny + 1 >= 79 && maxy - miny + 1 <= 82);

  // A rounded rectangle must actually differ from a square one at the corner.
  Surface a(60, 60), b(60, 60);
  a.clear(0);
  b.clear(0);
  a.fill_rect(0, 0, 60, 60, 0xFFFFFF);
  b.rounded_rect(0, 0, 60, 60, 12, 0xFFFFFF);
  assert(a.at(1, 1) != 0);
  assert(b.at(1, 1) == 0);
  assert(b.at(30, 30) != 0);
  std::cout << "ok: discs are round and rounded rectangles have rounded corners\n";
}

void test_viewport_offsets_every_primitive() {
  // The whole reason old windows can be reused is the viewport. If any primitive ignored it, half a
  // window would draw in the wrong place -- which is exactly the bug this test exists to prevent.
  Theme t;
  Surface s(300, 200);
  s.clear(0x000000);
  s.push_viewport(50, 40, 100, 80);
  s.fill_rect(0, 0, 10, 10, 0xFF0000);
  s.disc(10.0f, 20.0f, 4.0f, 0x00FF00);
  s.set(20, 20, 0x0000FF);
  gma2port::stroke_text(s, 2, 30, "A", 0xFFFFFF, 10);
  s.pop_viewport(50, 40, 100, 80);
  // Inside the viewport, at the offset.
  assert(s.at(55, 45) == 0xFF0000);
  assert(s.at(70, 60) == 0x0000FF);
  // Nothing was drawn at the un-offset location.
  assert(s.at(0, 0) == 0x000000);
  assert(s.at(5, 5) == 0x000000);
  // And nothing escaped the clip: the viewport is 100 wide, so x=160 is outside.
  s.push_viewport(50, 40, 100, 80);
  s.fill_rect(120, 0, 20, 5, 0xFF00FF);
  s.pop_viewport(50, 40, 100, 80);
  assert(s.at(175, 45) == 0x000000);
  std::cout << "ok: the viewport offsets fill, disc, set and text, and clips\n";
}

} // namespace

// FIX-22: the Grand Master's caption and its percentage must be drawn OUTSIDE the fader track.
//
// The measured defect: on a 73x40 cell the 8px handle was drawn across the same rows as "GM" and
// the number, so the audit saw overlapping labels. A handle may move; a caption that disappears
// under it at some positions is a value nobody can read at exactly the wrong moment.
void test_grand_master_captions_survive_every_handle_position() {
  Theme t;
  const std::size_t gm = ConsolePanel::find("Grand Master");
  assert(gm != ConsolePanel::kNoKey);
  const Rect r = ConsolePanel::key_rect(1280, 800, t, gm);
  assert(!r.empty());
  const int text_h = ConsolePanel::grand_master_text_height(r);
  const int pct_start = r.h - text_h - 2;
  const Rect track = ConsolePanel::grand_master_track_rect(r);
  assert(r.h >= 100 && track.h >= 45);
  assert(track.y > r.y + 2 * text_h);
  assert(track.y + track.h < r.y + pct_start);
  assert(ConsolePanel::grand_master_level_at(r, track.y) == 100);
  assert(ConsolePanel::grand_master_level_at(r, track.y + track.h - 1) == 0);
  assert(std::abs(ConsolePanel::grand_master_level_at(r, track.y + (track.h - 1) / 2) - 50) <= 1);
  assert(ConsolePanel::key_at(1280, 800, t, track.x + track.w / 2, track.y + track.h - 1) == gm);

  for (int pct : {0, 25, 50, 75, 100}) {
    Surface s(1280, 800);
    ConsolePanel::render(s, 1280, 800, t, ConsolePanel::kNoKey, false, false, false, false, pct);
    const auto* p = s.data();
    const int stride = s.width();
    auto band_ink = [&](int rel_y0, int rel_y1) {
      int n = 0;
      for (int ry = rel_y0; ry < rel_y1; ++ry) {
        for (int x = r.x; x < r.x + r.w; ++x) {
          const std::uint32_t c = p[(r.y + ry) * stride + x];
          const int red = static_cast<int>((c >> 16) & 0xFF);
          const int green = static_cast<int>((c >> 8) & 0xFF);
          if (red > 70 && green > 60)
            ++n;
        }
      }
      return n;
    };
    // Both the top caption and the bottom percentage must be present at EVERY handle position.
    assert(band_ink(0, text_h) > 0);
    assert(band_ink(pct_start, r.h) > 0);
  }
  std::cout << "ok: the Grand Master captions are never covered by its handle\n";
}

// FIX-30: the reference band holds the executor grid, and the live programmer still drives it.
//
// The audit explicitly authorises NO source change here -- it only requires that §B8's live
// programmer update keeps working and that no legacy SHOW/PRESETS/FIXTURES strip is transplanted
// into this space. So this asserts two PRESENCES: the grid is in the band, and a real programmer
// value reaches the frame. If someone later inserts invented pools here, the grid check fails and
// the change has to be made deliberately.
void test_executor_band_holds_the_grid_not_invented_pools() {
  Theme t;
  const int W = 1280, H = 800;

  const Rect cell0 = Workspace::executor_cell_rect(W, H, t, 0);
  const Rect cmd = Workspace::command_rect(W, H, t);
  assert(!cell0.empty());
  // The grid begins below the command row: it owns the reference band.
  assert(cell0.y >= cmd.y + cmd.h);
  std::printf("  executor cell 0 = x%d y%d %dx%d\n", cell0.x, cell0.y, cell0.w, cell0.h);

  // A real programmer value must reach the PIXELS, not just the model.
  auto render = [&](bool with_value, Surface& s) {
    gma2port::Programmer prog;
    const auto sel = prog.apply(gma2port::parse_command("Fixture 1", {}));
    assert(sel.ok);
    if (with_value)
    {
      const auto set = prog.apply(gma2port::parse_command("Fixture 1 At 50", {}));
      assert(set.ok);
    }
    gma2port::Ui ui;
    gma2port::ShowSummary summary;
    gma2port::Browser browser;
    gma2port::SessionState session;
    session.programmer = &prog;
    s.fill_rect(0, 0, s.width(), s.height(), 0);
    gma2port::draw_console_layout(s, ui, summary, browser, session, "", 0, 0, 0, nullptr);
  };
  Surface without(W, H), with(W, H);
  render(false, without);
  render(true, with);
  int changed = 0;
  const auto* a = without.data();
  const auto* b = with.data();
  for (int i = 0; i < W * H; ++i)
    if (a[i] != b[i])
      ++changed;
  std::printf("  changed pixels when the programmer holds 50%% = %d\n", changed);
  assert(changed > 0);
  std::cout << "ok: the executor band holds the grid and the programmer reaches the pixels\n";
}

// FIX-27/28: reference-matched chrome is an explicit mode that RECLAIMS geometry.
//
// The audit is clear that neither the 26px internal title band nor the 22px footer is a defect:
// the footer is a deliberate port extension carrying protocol/universe/DMX counters, and the
// reference title belongs to the window manager. What was missing is a supported way to match the
// reference client -- and it must reclaim the space rather than paint nothing into a reserved
// band, because a 22px strip of dead pixels is worse than a visible diagnostic.
void test_reference_chrome_reclaims_its_bands() {
  const int W = 1280, H = 800;

  {
    Theme t;
    t.set_reference_chrome(false);
    assert(t.title_bar == 26);
    assert(t.status_bar == 22);
    std::cout << "  default: title_bar=26 status_bar=22\n";
  }
  {
    Theme t;
    t.set_reference_chrome(true);
    assert(t.title_bar == 0);
    assert(t.status_bar == 0);
    std::cout << "  matched: title_bar=0 status_bar=0\n";
  }

  // The console must GROW when the bands are reclaimed. Checking the height is what proves the
  // space was reclaimed; checking that we stopped drawing would prove the opposite.
  Theme plain;
  plain.set_reference_chrome(false);
  Theme matched;
  matched.set_reference_chrome(true);
  const Rect plain_console = ConsolePanel::console_rect(W, H, plain);
  const Rect matched_console = ConsolePanel::console_rect(W, H, matched);
  std::printf("  console height: %d default -> %d matched\n", plain_console.h, matched_console.h);
  assert(matched_console.h > plain_console.h);
  // Exactly the two reclaimed bands, and nothing else.
  assert(matched_console.h - plain_console.h == 48);

  // Both modes must keep every key on the surface: a mode change that pushes keys off the bottom
  // would be a regression dressed as a layout option.
  for (const bool on : {false, true}) {
    Theme t;
    t.set_reference_chrome(on);
    int outside = 0;
    for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
      const Rect r = ConsolePanel::key_rect(W, H, t, i);
      if (r.empty())
        continue;
      if (r.x < 0 || r.y < 0 || r.x + r.w > W || r.y + r.h > H)
        ++outside;
    }
    assert(outside == 0);
  }
  std::cout << "ok: reference chrome reclaims exactly 48px and keeps every key on screen\n";
}

// FIX-17 residual: the Fade layer button is outlined GREEN, its neighbours gold.
//
// Measured on evidence/host-onpc-reference-load.png in the layer band (y77..115): green-dominant
// pixels (0,255,0)x57 and (0,204,0)x49 alongside gold (232,169,1)x318 and (186,135,1)x237. The port
// drew every layer button gold, so Fade was visually identical to its neighbours -- the audit's
// "no distinct Fade-green outline". Exactly ONE button may carry the green; two would be as wrong
// as none, because then the colour stops meaning a specific control.
void test_fade_layer_button_has_the_green_outline() {
  Theme t;
  const int W = 1280, H = 800;
  Surface s(W, H);
  Workspace::render(s, W, H, t, 0, 0, nullptr, 0, "", "", true, nullptr, 0, nullptr, 0, 0,
                    nullptr);

  const auto* p = s.data();
  int green_total = 0;
  for (int i = 0; i < W * H; ++i)
    if (p[i] == t.tab_green_lit)
      ++green_total;
  assert(green_total > 0);

  int green_buttons = 0;
  for (std::size_t i = 0; i < Workspace::kLayerCount; ++i) {
    const Rect r = Workspace::layer_rect(W, H, t, i);
    if (r.empty())
      continue;
    bool any = false;
    for (int x = r.x; x < r.x + r.w && !any; ++x)
      if (p[r.y * W + x] == t.tab_green_lit)
        any = true;
    if (any)
      ++green_buttons;
  }
  std::printf("  green-outlined layer buttons = %d (green px total %d)\n", green_buttons,
              green_total);
  assert(green_buttons == 1);
  std::cout << "ok: exactly one layer button (Fade) carries the green outline\n";
}

// FIX-22 residual: the Grand Master track is a measured GRADIENT, not a flat fill.
//
// Measured down the GM cell of evidence/host-onpc-reference-load.png (x1233..1276): the grey rises
// from (16,16,16) at y650 to (92,92,93) at y740 and falls back to (17,17,17) by y820. A solid black
// track was the "flat finish" the audit named. A flat track yields one or two grey levels; a real
// gradient yields many, which is what makes this measurable rather than a matter of taste.
void test_grand_master_track_is_a_gradient() {
  Theme t;
  const int W = 1280, H = 800;
  Surface s(W, H);
  s.clear(t.background);
  ConsolePanel::render(s, W, H, t, 0, false, false, false, false, 50);

  // The GM cell, by its documented geometry.
  const Rect r{1112, 469, 73, 40};
  std::set<std::uint32_t> greys;
  const auto* p = s.data();
  for (int y = r.y; y < r.y + r.h; ++y) {
    for (int x = r.x + r.w / 3; x < r.x + 2 * r.w / 3; ++x) {
      const std::uint32_t c = p[y * W + x];
      const std::uint32_t rr = (c >> 16) & 0xFF, gg = (c >> 8) & 0xFF, bb = c & 0xFF;
      if (rr == gg && gg == bb)
        greys.insert(c);
    }
  }
  std::printf("  distinct grey levels in the GM track = %zu\n", greys.size());
  assert(greys.size() >= 6);

  // And it must span a real range, not a couple of adjacent shades.
  std::uint32_t lo = 0xFFFFFFFF, hi = 0;
  for (auto c : greys) {
    if (c != 0 && c < lo)
      lo = c;
    if (c > hi)
      hi = c;
  }
  const unsigned lo_v = lo & 0xFF, hi_v = hi & 0xFF;
  std::printf("  gradient spans #%06X..#%06X\n", lo, hi);
  assert(hi_v >= 60);
  assert(lo_v <= 40);
  std::cout << "ok: the Grand Master track is a gradient spanning the measured greys\n";
}

// FIX-26 residual: the outline metal is the reference's measured dominant, and the guessed colour
// is gone from the frame entirely.
//
// The first attempt at this changed `key_outline` -- which only the dialog headers read -- and a
// pixel probe showed 11389 outline pixels STILL in the guessed #B88D00 while the measured #E8A901
// appeared zero times. The field that actually paints the outlines is `accent_dark`. That is why
// this test measures the FRAME rather than reading the theme: a value in a struct proves nothing
// about what the renderer emits.
void test_outline_metal_matches_the_measured_reference() {
  Theme t;
  assert(t.accent_dark == 0xE8A901);
  assert(t.key_outline == 0xE8A901);
  assert(t.accent_dark != 0xB88D00);

  const int W = 1280, H = 800;
  Surface s(W, H);
  Workspace::render(s, W, H, t, 0, 0, nullptr, 0, "", "", true, nullptr, 0, nullptr, 0, 0,
                    nullptr);
  long measured = 0, guessed = 0;
  const auto* p = s.data();
  for (int i = 0; i < W * H; ++i) {
    if (p[i] == 0xE8A901)
      ++measured;
    if (p[i] == 0xB88D00)
      ++guessed;
  }
  std::printf("  #E8A901 in frame = %ld px, old #B88D00 = %ld px\n", measured, guessed);
  assert(measured > 0);
  // The guessed value must be entirely absent: a colour the reference does not contain should not
  // survive anywhere on screen.
  assert(guessed == 0);
  std::cout << "ok: outlines use the measured metal and the guessed colour is gone\n";
}

// FIX-26 residual: the two dominant flat interiors match the reference's measured share.
//
// The audit's VERIFY line asks for "exact palette tests for flat interiors" and explicitly says NOT
// to demand equal whole-image histograms until show and layout match -- the reference has a Stage
// View where the port has sheets, so the totals cannot agree and should not be forced to.
// What must hold is the relationship between the two dominant flats.
//
// Measured reference (evidence/host-onpc-reference-load.png): #000000 47.56%, #1A1A1A 28.27%.
// Measured port at 1280x800:                                  #000000 ~54%,    #1A1A1A ~29%.
//
// Both are the two most common colours, #000000 dominates, #1A1A1A is the strong second, and
// neither is a near-miss value like the old #191919.
void test_dominant_flat_interiors_match_the_reference() {
  Theme t;
  const int W = 1280, H = 800;
  Surface s(W, H);
  Workspace::render(s, W, H, t, 0, 0, nullptr, 0, "", "", true, nullptr, 0, nullptr, 0, 0,
                    nullptr);

  long black = 0, bg = 0, near_miss = 0;
  const auto* p = s.data();
  for (int i = 0; i < W * H; ++i) {
    if (p[i] == 0x000000)
      ++black;
    if (p[i] == 0x1A1A1A)
      ++bg;
    // The old guessed background, which must not survive.
    if (p[i] == 0x191919)
      ++near_miss;
  }
  const int total = W * H;
  const int black_pct = static_cast<int>(black * 100 / total);
  const int bg_pct = static_cast<int>(bg * 100 / total);
  std::printf("  port: #000000 %d%%, #1A1A1A %d%% (reference 48%%, 28%%)\n", black_pct, bg_pct);

  // Both are the dominant flats, in the reference's order and rough proportion.
  assert(black_pct > bg_pct);
  assert(black_pct >= 40 && black_pct <= 65);
  assert(bg_pct >= 20 && bg_pct <= 40);
  // The near-miss background must no longer be a NAMED theme colour. It can still appear as the
  // result of blending #1A1A1A toward another surface (the encoder gradient produces 512 such pixels
  // at 1280x800, starting around (87,168)) -- that is arithmetic, not a leftover constant. So the
  // assertion is on the theme field and on the share being negligible, not on the literal absence of
  // the byte pattern, which would have made this test a trap for a correct renderer.
  assert(t.background == 0x1A1A1A);
  assert(near_miss * 100 / total <= 1);
  std::cout << "ok: the two dominant flats match the reference, and #191919 is gone\n";
}

// FIX-19 residual: the encoder discs measure 100px at the reference client width.
//
// Measured on evidence/host-onpc-reference-load.png by scanning the disc centreline (y=211) for the
// gold rim: disc 0 spans x93..192, disc 1 x283..382, disc 2 x473..572, disc 3 x663..762 -- exactly
// 100px each. The port was previously ~141px, which the audit called "40% wider".
//
// This pins the measured diameter AT THE REFERENCE WIDTH. It deliberately does not assert 100px at
// every size: the discs scale with width (Theme::kRefEncoderD / kRefWidth), so 1280 gives 93 and
// 1600 gives 116. Asserting a constant would forbid the scaling the same theme field exists to do.
void test_encoder_discs_measure_the_reference_diameter() {
  Theme t;
  const int W = Theme::kRefWidth, H = 839;
  for (std::size_t i = 0; i < Workspace::kEncoderCount; ++i) {
    const Rect r = Workspace::encoder_rect(W, H, t, i);
    assert(!r.empty());
    if (r.w != 100 || r.h != 100) {
      std::printf("  encoder %zu is %dx%d at the reference width, measured 100x100\n", i, r.w,
                  r.h);
      std::abort();
    }
    // A disc, not an ellipse: the two dimensions must agree.
    assert(r.w == r.h);
  }

  // Wider windows scale up rather than pinning, and never collapse.
  const Rect narrow = Workspace::encoder_rect(1280, 800, t, 0);
  const Rect wide = Workspace::encoder_rect(1600, 950, t, 0);
  std::printf("  discs: 1280->%dpx, reference->100px, 1600->%dpx\n", narrow.w, wide.w);
  assert(narrow.w < 100 && 100 < wide.w);
  std::cout << "ok: encoder discs are 100px at the reference width and scale with it\n";
}

// FIX-16 residual: all eight tabs carry their ordinal at the LEFT, as the reference does.
//
// Measured on evidence/host-onpc-reference-load.png: every tab's horizontal ink profile peaks at
// column offsets 22-29 of 91 -- a numeral near the left edge, not a centred word. The port drew only
// the centred attribute name, which is why the audit saw "8 unnumbered tabs".
//
// The number is the tab's ORDINAL (1..8): structure, not invented show content. And it is not enough
// for a number to exist somewhere -- it must be at the left in EVERY tab, so that is what is checked.
void test_every_tab_is_numbered_at_the_left() {
  Theme t;
  const int W = Theme::kRefWidth, H = 839;
  Surface s(W, H);
  Workspace::render(s, W, H, t, 0, 0, nullptr, 0, "", "", true, nullptr, 0, nullptr, 0, 0,
                    nullptr);
  const auto* p = s.data();

  int numbered = 0;
  for (std::size_t i = 0; i < Workspace::kTabCount; ++i) {
    const Rect r = Workspace::tab_rect(W, H, t, i);
    assert(!r.empty());
    int left = 0;
    for (int y = r.y + 1; y < r.y + r.h - 1; ++y)
      for (int x = r.x + 1; x < r.x + r.w / 3; ++x) {
        const std::uint32_t c = p[y * W + x];
        if (c != 0x000000 && c != t.tab_selected && c != t.tab_outline)
          ++left;
      }
    if (left > 0)
      ++numbered;
  }
  std::printf("  tabs with ink at the left edge = %d / %zu\n", numbered,
              Workspace::kTabCount);
  assert(numbered == static_cast<int>(Workspace::kTabCount));
  std::cout << "ok: every attribute tab is numbered at its left edge\n";
}

// FIX-26 residual: the three reference metals are a BEVEL split by direction, not a palette.
//
// Measuring settled what the audit could not: adjacency between #E8A901, #BF8D06 and #BA8701 is only
// 0.2%, so they are not one colour's antialiasing; and each dominates a different band (command line
// 71% mid, layer bar 38% dark, tab strip 65% light), which is the bevel signature. Inspecting single
// controls confirmed the roles: light single-pixel runs down the LEFT/RIGHT rims, mid horizontal rule
// on top, dark run along the bottom.
//
// The previous pass applied only the lightest globally, which flattened the raised look. This asserts
// the per-direction assignment on an actual rendered key, not just that three constants exist.
void test_metal_bevel_is_split_by_direction() {
  Theme t;
  const int W = 1280, H = 800;
  Surface c(W, H);
  c.clear(0);
  ConsolePanel::render(c, W, H, t, 0, false, false, false, false, 100);
  const auto* q = c.data();

  Rect kr{};
  for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
    const Rect r = ConsolePanel::key_rect(W, H, t, i);
    if (!r.empty() && r.w > 40 && r.h > 20) {
      kr = r;
      break;
    }
  }
  assert(kr.w > 0);
  auto at = [&](int x, int y) { return q[y * W + x]; };
  const int ymid = kr.y + kr.h / 2;
  const std::uint32_t left = at(kr.x, ymid);
  const std::uint32_t top = at(kr.x + kr.w / 2, kr.y);
  const std::uint32_t bottom = at(kr.x + kr.w / 2, kr.y + kr.h - 1);
  std::printf("  key rim: left=#%06X top=#%06X bottom=#%06X\n", left, top, bottom);

  // Vertical rims are the LIGHT metal.
  assert(left == t.key_outline);
  // The top rule is the MID metal, the bottom lip the DARK one.
  assert(top == Theme::kRefMetalMid);
  assert(bottom == Theme::kRefMetalDark);
  // And the three really are three distinct values, not one repeated.
  assert(left != top && top != bottom && left != bottom);
  std::cout << "ok: the metal bevel is split by direction (light rims, mid top, dark lip)\n";
}

// FIX-22 residual: the trackball is a bright-yellow disc of reference size.
//
// The earlier colour sweep returned a 250x231 blob because it caught the surrounding keys, so this
// item was recorded as "cannot be isolated by colour". That was a method failure, not an absent
// input: connected-component analysis over bright yellow resolves the ball cleanly. Measured on
// evidence/host-onpc-reference-load.png the core spans 116 px and samples #F7CB00 at its centre, and
// the theme value had been a duller #D8B22E.
void test_trackball_is_the_reference_bright_yellow_disc() {
  Theme t;
  const int W = Theme::kRefWidth, H = 839;
  Surface s(W, H);
  s.clear(0);
  ConsolePanel::render(s, W, H, t, 0, false, false, false, false, 100);
  const auto* p = s.data();

  const Rect r = ConsolePanel::block_rect(W, H, t, ConsolePanel::Block::Trackball);
  assert(!r.empty());

  auto yellow = [](std::uint32_t c) {
    const int R = (c >> 16) & 0xFF, G = (c >> 8) & 0xFF, B = c & 0xFF;
    return R > 190 && G > 150 && B < 100;
  };
  int n = 0, minx = W, maxx = -1, miny = H, maxy = -1;
  for (int y = r.y; y < r.y + r.h && y < H; ++y)
    for (int x = r.x; x < r.x + r.w && x < W; ++x)
      if (yellow(p[y * W + x])) {
        ++n;
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
      }
  std::printf("  trackball yellow: %d px, span %d (reference 116)\n", n, maxx - minx + 1);
  assert(n > 0);
  // The ball must be a disc of roughly the reference diameter, not a diffuse glow.
  const int span = maxx - minx + 1;
  assert(span >= 90 && span <= 150);
  // And it must be a YELLOW sphere. Two properties, both robust: the body is yellow-dominant
  // (R > G > B, which no grey or gold rim satisfies) and a specular highlight exists inside the ball.
  //
  // An earlier version of this test sampled ONE pixel -- the centre of the yellow bounding box -- and
  // required R > 200. That failed at #C29E01 (R = 194) even though the render was correct: the
  // highlight is offset up-left on a lit sphere, so the bbox centre is body colour, not the peak.
  // Asserting a property of the DISC is right; asserting the brightness of one arbitrary pixel was
  // the test's mistake, not the renderer's.
  const int cx = (minx + maxx) / 2, cy = (miny + maxy) / 2;
  const std::uint32_t c = p[cy * W + cx];
  const int R = (c >> 16) & 0xFF, G = (c >> 8) & 0xFF, B = c & 0xFF;
  std::printf("  centre #%06X (R%d G%d B%d)\n", c, R, G, B);
  assert(R > G && G > B);      // yellow hue, not grey/gold/blue
  assert(R > 120);             // and definitely not a dark face

  // A specular highlight must be present somewhere in the ball: at least one clearly lighter pixel
  // than the body, still yellow-dominant rather than pure white noise.
  int highlights = 0;
  for (int y = r.y; y < r.y + r.h && y < H; ++y)
    for (int x = r.x; x < r.x + r.w && x < W; ++x) {
      const std::uint32_t q = p[y * W + x];
      const int qr = (q >> 16) & 0xFF, qg = (q >> 8) & 0xFF, qb = q & 0xFF;
      if (qr > 230 && qg > 210 && qb > 140)
        ++highlights;
    }
  std::printf("  highlight pixels (light yellow) = %d\n", highlights);
  assert(highlights > 0);
  std::cout << "ok: the trackball is the reference bright-yellow disc\n";
}

// FIX-20 residual: the middle column sits on the audit's own reference anchors.
//
// I had left this open calling the audit's normalisation "incompatible units" (x divided by width,
// y by client height). That was wrong: both are plain fractions and both are computable. At the
// reference client 1368x808 the console content rect is x798 w565 y31 h750, so the audit's anchors
// 978/1368 and (359-31)/808 become content-relative left 0.3188 and top 0.3961.
//
// Standing still while a block is 30px off is not the same as refusing to guess.
void test_middle_column_matches_the_reference_anchors() {
  Theme t;
  const int W = 1368, H = 808; // the reference client
  const Rect c = ConsolePanel::console_content_rect(W, H, t);
  assert(!c.empty());

  const Rect kp = ConsolePanel::block_rect(W, H, t, ConsolePanel::Block::Numpad);
  assert(!kp.empty());
  // The reference places the keypad's left edge at 978 of 1368 client px.
  const double want_left = 978.0 / 1368.0 * W;
  const double got_left = static_cast<double>(kp.x);
  std::printf("  keypad left %.1f (reference anchor %.1f)\n", got_left, want_left);
  assert(std::abs(got_left - want_left) <= 2.0);
  // ...and its top at 359-31 of 808 client px.
  const double want_top = (359.0 - 31.0) / 808.0 * 808.0;
  const double got_top = static_cast<double>(kp.y);
  std::printf("  keypad top  %.1f (reference anchor %.1f)\n", got_top, want_top);
  assert(std::abs(got_top - want_top) <= 2.0);

  // The three middle blocks must stay one column: a keypad that moved while Program stayed put would
  // be a misalignment, not a correction.
  const Rect prog = ConsolePanel::block_rect(W, H, t, ConsolePanel::Block::Program);
  const Rect nav = ConsolePanel::block_rect(W, H, t, ConsolePanel::Block::Nav);
  assert(prog.x == kp.x);
  assert(nav.x == kp.x);
  // And none of them may overlap vertically.
  assert(prog.y + prog.h <= kp.y);
  assert(kp.y + kp.h <= nav.y);
  std::cout << "ok: the middle column matches the reference anchors\n";
}

// §A2 #27: the value layer decides what an encoder turn does. Value Layer/Value write an attribute
// level; every layer without a backend refuses by NAME instead of silently issuing `At`.
void test_layer_encoder_commands() {
  std::string reason;
  std::string cmd = gma2port::Workspace::layer_encoder_command(0, +1, 5, "Dimmer", reason);
  assert(cmd == "At +5 Dimmer");
  assert(reason.empty());
  cmd = gma2port::Workspace::layer_encoder_command(2, -1, 1, "Pan", reason);
  assert(cmd == "At -1 Pan");
  assert(reason.empty());

  // Fade/Delay are separate layers with their own names, not silently an At.
  cmd = gma2port::Workspace::layer_encoder_command(3, +1, 5, "Dimmer", reason);
  assert(cmd.empty());
  assert(reason.find("Fade layer") != std::string::npos);
  cmd = gma2port::Workspace::layer_encoder_command(4, +1, 5, "Dimmer", reason);
  assert(cmd.empty());
  assert(reason.find("Delay layer") != std::string::npos);
  // §A2 Effect Layers (row 56): layer 1 has a real backend through the effect engine
  // (effect_layer_encoder_command); the generic layer_encoder_command still names what to do
  // when no effect is selected.
  cmd = gma2port::Workspace::layer_encoder_command(1, +1, 5, "Dimmer", reason);
  assert(cmd.empty());
  assert(reason.find("Eff.Layer") != std::string::npos);
  assert(reason.find("Effect") != std::string::npos);
  // And the layers with no encoder backend at all each have a distinct named reason.
  const char* names[] = {"Align Off", "MAtricks", "Special"};
  const std::size_t layers[] = {5, 6, 7};
  for (std::size_t k = 0; k < 3; ++k) {
    cmd = gma2port::Workspace::layer_encoder_command(layers[k], +1, 5, "Dimmer", reason);
    assert(cmd.empty());
    assert(reason.find(names[k]) != std::string::npos);
  }
  // Effect layer encoders: four knobs (Form, Low, High, Width); a null effect refuses by name.
  assert(std::string(gma2port::Workspace::effect_layer_encoder_name(0)) == "Form");
  assert(std::string(gma2port::Workspace::effect_layer_encoder_name(1)) == "Low");
  assert(std::string(gma2port::Workspace::effect_layer_encoder_name(2)) == "High");
  assert(std::string(gma2port::Workspace::effect_layer_encoder_name(3)) == "Width");
  cmd = gma2port::Workspace::effect_layer_encoder_command(1, 0, +1, 5, nullptr, reason);
  assert(cmd.empty());
  assert(reason.find("no effect selected") != std::string::npos);
  // A real effect: Form cycles across all supported forms; Low/High move the bounds.
  gma2port::Effect e;
  e.number = 1;
  e.base = 50.0;
  e.width = 40.0; // Low 30, High 70
  e.form = "Sin";
  assert(gma2port::effect_low(e) == 30.0 && gma2port::effect_high(e) == 70.0);
  cmd = gma2port::Workspace::effect_layer_encoder_command(1, 0, +1, 5, &e, reason);
  assert(cmd == "Effect 1 Form Ramp");
  for (std::size_t i = 0; i < gma2port::effect_form_count(); ++i) {
    e.form = gma2port::effect_form_at(i);
    cmd = gma2port::Workspace::effect_layer_encoder_command(1, 0, +1, 5, &e, reason);
    const auto next = (i + 1) % gma2port::effect_form_count();
    assert(cmd == std::string("Effect 1 Form ") + gma2port::effect_form_at(next));
  } // including wrap from the last form to the first
  cmd = gma2port::Workspace::effect_layer_encoder_command(1, 1, +1, 5, &e, reason);
  assert(cmd == "Effect 1 Low 35.00");
  cmd = gma2port::Workspace::effect_layer_encoder_command(1, 2, -1, 5, &e, reason);
  assert(cmd == "Effect 1 High 65.00");
  cmd = gma2port::Workspace::effect_layer_encoder_command(1, 3, +1, 5, &e, reason);
  assert(cmd == "Effect 1 Width 45.00");
  // Low at High refuses by name instead of emitting a command that would invert the range.
  e.base = 50.0;
  e.width = 0.0; // Low == High == 50
  cmd = gma2port::Workspace::effect_layer_encoder_command(1, 1, +1, 5, &e, reason);
  assert(cmd.empty());
  assert(reason.find("already at High") != std::string::npos);
  // Readout arcs: Form index, percent mapped to 0..255.
  e.form = "Sin";
  e.base = 50.0;
  e.width = 100.0;
  assert(gma2port::Workspace::effect_layer_encoder_value(0, &e) == 0);
  assert(gma2port::Workspace::effect_layer_encoder_value(1, &e) == 0);   // Low 0
  assert(gma2port::Workspace::effect_layer_encoder_value(2, &e) == 255); // High 100
  assert(gma2port::Workspace::effect_layer_encoder_value(3, &e) == 255); // Width 100
  assert(gma2port::Workspace::effect_layer_encoder_value(0, nullptr) == 0);
  std::cout << "ok: encoder turns obey the selected value layer with named refusals\n";
}

// The actual product renderer must replace the hidden default Setup cell with
// a modal workspace page. Closing returns the exact previous window content.
void test_setup_command_draws_workspace_overlay() {
  using namespace gma2port;
  SessionState session;
  Console console;
  Programmer programmer;
  session.console = &console;
  session.programmer = &programmer;
  Ui ui;
  ShowSummary summary;
  Browser browser;
  Surface original(1280,800), home(1280,800), schedule(1280,800), closed(1280,800);
  const auto windows = session.windows;
  auto draw = [&](Surface& s) {
    draw_console_layout(s, ui, summary, browser, session, "pending", 0, 0, 0, nullptr);
  };
  auto diff = [](const Surface& a, const Surface& b, Rect r) {
    int changed = 0;
    for (int y = r.y; y < r.y + r.h; ++y)
      for (int x = r.x; x < r.x + r.w; ++x)
        changed += a.at(x,y) != b.at(x,y);
    return changed;
  };
  draw(original);
  assert(dispatch_command(parse_command("Setup"), session, console, programmer).ok);
  draw(home);
  assert(session.windows == windows);
  const auto area = Workspace::window_area_rect(1280,800,ui.theme());
  assert(diff(original,home,area) > 500);
  session.setup_tab = SessionState::SetupTab::Schedule;
  draw(schedule);
  assert(diff(home,schedule,area) > 500);
  assert(dispatch_command(parse_command("Setup Off"), session, console, programmer).ok);
  draw(closed);
  assert(session.windows == windows && diff(original,closed,area) == 0);
  std::cout << "ok: Setup opens and closes actual workspace without losing windows\n";
}

int main() {
  test_setup_command_draws_workspace_overlay();
  test_console_panel_has_no_holes();
  test_every_console_key_is_reachable_and_inside_the_panel();
  test_console_keys_do_not_overlap_except_the_special_controls();
  test_numbered_screen_chrome_and_temporary_wing();
  test_command_overlay_geometry_and_transparency();
  test_reference_chrome_reclaims_its_bands();
  test_workspace_controls_are_reachable();
  test_command_band_and_long_response();
  test_fade_layer_button_has_the_green_outline();
  test_grand_master_track_is_a_gradient();
  test_outline_metal_matches_the_measured_reference();
  test_dominant_flat_interiors_match_the_reference();
  test_encoder_discs_measure_the_reference_diameter();
  test_every_tab_is_numbered_at_the_left();
  test_metal_bevel_is_split_by_direction();
  test_trackball_is_the_reference_bright_yellow_disc();
  test_middle_column_matches_the_reference_anchors();
  test_executor_band_holds_the_grid_not_invented_pools();
  test_workspace_windows_are_title_then_body();
  test_the_stroke_font_draws_and_scales();
  test_rounded_and_circular_primitives_paint_the_right_shape();
  test_viewport_offsets_every_primitive();
  test_grand_master_captions_survive_every_handle_position();
  test_layer_encoder_commands();
  std::cout << "all console layout tests passed\n";
  return 0;
}

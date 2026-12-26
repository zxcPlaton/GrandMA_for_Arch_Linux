#include "gma2port/console_view.hpp"

#include <cstdlib>
#include <cmath>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

#include "gma2port/cell_edit.hpp"
#include "gma2port/edit_fixture.hpp"
#include "gma2port/font.hpp"
#include "gma2port/masters.hpp"
#include "gma2port/command_dialogs.hpp"
#include "gma2port/command_dialog.hpp"
#include "gma2port/console_panel.hpp"
#include "gma2port/sheet_options.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/window_layout.hpp"
#include "gma2port/workspace.hpp"
#include "gma2port/view_ui.hpp"

namespace gma2port {

// Index of a cell among the VISIBLE slots, or SessionState::kNoWindow when the cell is
// empty or beyond the cap. One function so the renderer, the ball hit test and the dialog
// hit test cannot disagree about which slot a cell occupies.
std::size_t visible_slot_of(const SessionState& session, std::size_t cell) {
  std::size_t slot = 0;
  for (std::size_t i = 0; i < SessionState::kWindowCells && slot < kVisibleWindows; ++i) {
    if (session.windows[i] == SessionState::WindowType::Empty)
      continue;
    if (i == cell)
      return slot;
    ++slot;
  }
  return SessionState::kNoWindow;
}

// Number of visible windows, capped exactly as the renderer caps them.
std::size_t visible_window_count(const SessionState& session) {
  std::size_t n = 0;
  for (std::size_t i = 0; i < SessionState::kWindowCells && n < kVisibleWindows; ++i) {
    if (session.windows[i] != SessionState::WindowType::Empty)
      ++n;
  }
  return n;
}

ControlWindowContext make_control_context(const SessionState& session,std::string_view command_text,std::size_t active_tab,std::size_t active_layer){
  // The workspace: tabs, layers, encoders, windows, command line, executors.
  const int tab = static_cast<int>(active_tab);
  std::array<Workspace::EncoderView,4> enc{};
  const int attr_group = tab >= 0 && tab < 8 ? tab : 0;
  // §A2 Effect Layers (row 56): in the Eff.Layer the knobs show the selected effect's Form /
  // Low / High / Width and their real values -- a label that kept saying "Dimmer" while the knob
  // edited an effect would misname what the turn does. Without an effect the labels stay the
  // attribute ones and a turn refuses by name ("Eff.Layer: no effect selected").
  const gma2port::Effect* eff_layer_effect = nullptr;
  int eff_layer_number = 0;
  if (session.active_value_layer == 1 && session.console != nullptr &&
      session.console->effects().size() > 0) {
    eff_layer_number = session.console->selected_effect() != 0
                           ? session.console->selected_effect()
                           : session.console->effects().effects().front().number;
    eff_layer_effect = session.console->effects().find(eff_layer_number);
  }
  // §A5 Link Encoders: when the DMX Sheet is linked and focused, the Encoder Toolbar turns into
  // the DMX tester -- Universe, DMX address, Test Output (manual key_patch_dmx_testing.html).
  // The values come from the console's tester state so a knob turn and the wire agree; with no
  // address picked the bar shows address 1 / output 0 rather than a blank row.
  const bool dmx_tester_bar =
      session.dmx_link_encoders &&
      session.focus_window < SessionState::kWindowCells &&
      session.windows[session.focus_window] == SessionState::WindowType::Dmx;
  static char dmx_univ_buf[16];
  static char dmx_addr_buf[16];
  static char dmx_out_buf[16];
  if (dmx_tester_bar) {
    std::snprintf(dmx_univ_buf, sizeof dmx_univ_buf, "%u",
                  static_cast<unsigned>(session.universe));
    double tester_pct = session.dmx_tester_output;
    if (session.console != nullptr) {
      const auto& levels = session.console->tester_levels();
      const auto it = levels.find(session.dmx_tester_address);
      if (it != levels.end())
        tester_pct = it->second;
    }
    std::snprintf(dmx_addr_buf, sizeof dmx_addr_buf, "%d", session.dmx_tester_address);
    std::snprintf(dmx_out_buf, sizeof dmx_out_buf, "%.0f", tester_pct);
    static const char* const kDmxEncNames[4] = {"Universe", "DMX Address", "Test Output", ""};
    const char* const vals[4] = {dmx_univ_buf, dmx_addr_buf, dmx_out_buf, ""};
    for (int i = 0; i < 4; ++i) {
      enc[i] = Workspace::EncoderView{};
      enc[i].attribute = kDmxEncNames[i];
      enc[i].value = vals[i][0] != '\0' ? std::atoi(vals[i]) : 0;
      enc[i].precision = session.encoder_precision;
    }
  }
  // §A4 Link Encoders on the Sequence Executor: manual key_exec_what_are.html — the Executor
  // Toolbar's bottom encoder row is Master, Rate, Off Time for the linked sequence. Master is a real
  // control (the executor fader / console sequence master); Rate has a displayed value but no fade
  // engine multiplier in this port and Off Time has no field in FadeTiming, so turning those two
  // refuses by name in the click path instead of painting a knob that changes nothing.
  const bool exec_toolbar =
      session.cue_link_encoders && !dmx_tester_bar &&
      session.focus_window < SessionState::kWindowCells &&
      session.windows[session.focus_window] == SessionState::WindowType::CueSheet;
  static char exec_master_buf[16];
  static char exec_rate_buf[16];
  if (exec_toolbar) {
    double master_pct = 0.0;
    const int seq = cue_sheet_sequence(session);
    if (session.executors != nullptr && seq > 0) {
      for (std::size_t i = 0; i < session.executors->size(); ++i)
        if (session.executors->executors()[i].sequence == seq) {
          master_pct = session.executors->executors()[i].fader * 100.0;
          break;
        }
    }
    std::snprintf(exec_master_buf, sizeof exec_master_buf, "%.0f", master_pct);
    std::snprintf(exec_rate_buf, sizeof exec_rate_buf, "%.0f", session.cue_rate * 100.0);
    static const char* const kExecEncNames[4] = {"Master", "Rate", "Off Time", ""};
    const char* const exec_vals[4] = {exec_master_buf, exec_rate_buf, "0", ""};
    for (int i = 0; i < 4; ++i) {
      enc[i] = Workspace::EncoderView{};
      enc[i].attribute = kExecEncNames[i];
      enc[i].value = std::atoi(exec_vals[i]);
      enc[i].precision = session.encoder_precision;
    }
  }
  for (int i = 0; i < 4; ++i) {
    if (dmx_tester_bar || exec_toolbar)
      break;
    if (eff_layer_effect != nullptr) {
      enc[i] = Workspace::EncoderView{};
      enc[i].attribute = Workspace::effect_layer_encoder_name(static_cast<std::size_t>(i));
      enc[i].value = Workspace::effect_layer_encoder_value(static_cast<std::size_t>(i),
                                                            eff_layer_effect);
      enc[i].precision = session.encoder_precision;
      enc[i].readout = session.readout;
      continue;
    }
    // Read the encoder from the programmer through ONE tested function. The logic used to be inlined
    // here, where no test could reach it, so a knob whose drawn value was unrelated to the fixtures
    // would still have looked fine.
    enc[i] = session.programmer != nullptr
                 ? Workspace::encoder_view(*session.programmer,
                                                     static_cast<std::size_t>(attr_group),
                                                     static_cast<std::size_t>(i),
                                                     session.encoder_precision)
                 : Workspace::EncoderView{};
    if (enc[i].attribute == nullptr || enc[i].attribute[0] == '\0')
      enc[i].attribute = Workspace::encoder_attribute(
          static_cast<std::size_t>(attr_group), static_cast<std::size_t>(i));
    enc[i].precision = session.encoder_precision;
    enc[i].readout = session.readout;
  }
  bool linked_color=false;
  if(!dmx_tester_bar&&!exec_toolbar&&session.console&&session.programmer&&session.focus_window<session.windows.size()&&session.windows[session.focus_window]==SessionState::WindowType::ColorPicker){
    if(const auto color=color_picker_linked_encoders(*session.console,*session.programmer,session.color_windows[session.focus_window])){
      linked_color=true;
      for(std::size_t i=0;i<enc.size();++i){const auto& source=(*color)[i];auto& dest=enc[i];dest=Workspace::EncoderView{};dest.attribute=source.attribute;dest.precision=session.encoder_precision;
        dest.mixed=source.available&&!source.normalized;dest.value=source.normalized?static_cast<int>(std::lround(*source.normalized*255.)):0;
        dest.value_text_override=source.available?source.value_text:" ";}
    }
  }
  ControlWindowContext ctx;
  ctx.active_tab=active_tab;ctx.active_layer=active_layer;ctx.fader_page=session.fader_page;ctx.button_page=session.button_page;ctx.encoder_precision=session.encoder_precision;
  ctx.linked_toolbar=dmx_tester_bar||exec_toolbar||linked_color;ctx.wing_executor_toolbar=exec_toolbar;
  ctx.fixture_keyword=session.default_keyword==ObjectKind::Fixture;ctx.offline_status=session.protocol==nullptr&&session.input==nullptr;ctx.encoders=enc;
  ctx.command_text=command_text;ctx.command_caret=session.command&&session.command->text()==command_text?session.command->cursor():command_text.size();
  ctx.response=session.response?session.response:"";ctx.response_ok=session.response_ok;
  return ctx;
}

void draw_console_layout(Surface& s, Ui& ui,
                         const ShowSummary& summary, const Browser& browser,
                         const SessionState& session, const std::string& command_text,
                         std::size_t focused_window, std::size_t active_tab,
                         std::size_t active_layer,
                         const WindowLayout* window_frames, bool show_layers) {
  ui.set_workspace_screen(session.public_screen_number());
  ui.set_extern_playback_bank(session.external_playback_bank());
  const bool attribute_context=!session.console || session.console->patch().size()!=0 ||
      (session.programmer&&!session.programmer->selection().empty()) || session.console->effects().size()!=0;
  ui.set_attribute_context(attribute_context);
  ui.set_command_wing_open(session.command_wing_open);
  ui.set_command_overlay_placement(session.command_overlay_placement);
  Theme t=ui.theme();t.button_page_number=static_cast<int>(session.button_page)+1;
  const int w = s.width();
  const int h = s.height();
  s.clear(t.reference_chrome?0x000000u:t.background);

  // Title bar with the show name: the one piece of chrome above both halves.
  //
  // FIX-27: in reference-matched chrome the band is ZERO, and the reference title is the window
  // manager's rather than something the client paints. Drawing into a zero-height band would put
  // a hairline at y=-1 and text above the surface, so the whole block is skipped when there is no
  // band. The geometry below is already recomputed from title_bar, so nothing is merely hidden.
  if (t.title_bar > 0) {
    s.fill_rect(0, 0, w, t.title_bar, t.panel_dark);
    s.fill_rect(0, t.title_bar - 1, w, 1, t.accent_dark);
    s.stroke_text_line(8, 6, "grandMA2 onPC", t.accent, 15);
    const std::string shown_show = summary.show_name.empty() ? "NO SHOW" : summary.show_name;
    const int sw = stroke_text_width(shown_show, 13);
    s.stroke_text_line(w - sw - 10, 7, shown_show, t.text_dim, 13);
  }

  const auto control_context=make_control_context(session,command_text,active_tab,active_layer);
  const auto& enc=control_context.encoders;
  // Map the printed physical address and its actual page through the bank.
  // Never reuse the first fader's selected state for Command button 201 or
  // synthesize a cue/name when the selected slot is genuinely empty.
  struct ExecutorPresentation { Workspace::ExecutorView view; std::string number,label,cue; };
  std::array<ExecutorPresentation,Workspace::kExecutorCells> command_cells{};
  std::array<ExecutorPresentation,30> numbered_cells{};
  auto present=[&](ExecutorPresentation& dst,int physical,bool fader){
    dst.number=std::to_string(physical);auto& view=dst.view;view.number=dst.number.c_str();
    view.native_button_only=!fader;
    if(!session.executors)return;
    const auto index=session.executors->display_slot(fader?session.fader_page:session.button_page,physical);
    if(!index || *index>=session.executors->size())return;
    const auto idx=static_cast<int>(*index);
    if(session.selected_executor==idx)view.state=Workspace::ExecutorState::Selected;
    if(session.assign_executor==idx)view.state=Workspace::ExecutorState::AssignOpen;
    if(session.editor_executor==idx)view.state=Workspace::ExecutorState::EditorOpen;
    const auto& e=session.executors->executors()[*index];
    if(e.sequence<=0){
      if(e.group_master>0){dst.label=e.label.empty()?"Group "+std::to_string(e.group_master):e.label;dst.cue="Group Master";view.label=dst.label.c_str();view.cue=dst.cue.c_str();view.level=fader?static_cast<int>(e.fader*100.0+.5):0;view.button_label="Master";}
      else if(e.native_occupied){dst.label="Native target unavailable";dst.cue="Class "+std::to_string(e.native_target_class);view.label=dst.label.c_str();view.cue=dst.cue.c_str();view.button_label="Unavailable";}
      else if(e.native_record_present){dst.label="Unassigned";view.label=dst.label.c_str();view.button_label="Local controls";}
      return;
    }
    dst.label=e.label.empty()?"Sequence "+std::to_string(e.sequence):e.label;view.label=dst.label.c_str();
    view.level=fader?static_cast<int>(e.fader*100.0+.5):0;
    view.button_label=(session.executors->addressing()==ExecutorAddressing::NativeButtons||(e.native_record_present&&!e.native_controls_verified))?"Local Go":button_function_name(e.button_function);
    view.running=session.console?session.console->sequence_active(e.sequence):e.button_on;
    if(session.console)if(const int cue=session.console->current_cue_of(e.sequence);cue>0){
      dst.cue="Cue "+std::to_string(cue);
      if(const auto* found=session.console->find_cue(e.sequence,cue);found&&!found->label.empty())dst.cue+=" "+found->label;
      view.cue=dst.cue.c_str();
    }
  };
  std::array<Workspace::ExecutorView,Workspace::kExecutorCells> execs;
  for(std::size_t i=0;i<execs.size();++i){present(command_cells[i],201+static_cast<int>(i),false);execs[i]=command_cells[i].view;}
  std::array<Workspace::ExecutorView,30> numbered;
  if(t.numbered_playback())for(std::size_t i=0;i<numbered.size();++i){
    present(numbered_cells[i],Workspace::numbered_executor_number(t,i),i<15);
    numbered[i]=numbered_cells[i].view;
  }

  // Which windows to show, and their titles. The types come from the session, so `Window 1 DMX`
  // and a click on a title both change this list rather than a separate drawing decision.
  //
  // There used to be a LOCAL 9-entry title array here, indexed by the WindowType enum. The enum grew
  // to 13 when PlaybackBig/PlaybackSmall/ActionButtons/Pool were added, and `Window 1 Playback Big`
  // indexed past the end of a 9-entry array -- an out-of-bounds read of a static pointer table, which
  // measured as SIGSEGV (-11). The fix is not a longer local table: it is to ask the ONE function that
  // owns the mapping, which is checked against window_type_count() by a test.
  static const char* titles[kVisibleWindows];
  std::array<std::string,kVisibleWindows> title_notices{};
  const std::size_t shown = visible_window_count(session);
  {
    std::size_t slot = 0;
    for (std::size_t i = 0; i < SessionState::kWindowCells && slot < shown; ++i) {
      const auto type = session.windows[i];
      if (type == SessionState::WindowType::Empty)
        continue;
      const std::size_t idx = static_cast<std::size_t>(type);
      const char* name = Ui::window_type_name(idx);
      // Never a null into a std::string, and never a silent empty label: an unknown index is a
      // hard-coded table/count mismatch, so say so on screen instead of crashing.
      titles[slot] = name != nullptr ? name : "UNNAMED WINDOW TYPE";
      if(type==SessionState::WindowType::FixtureSheet||type==SessionState::WindowType::ChannelSheet){
        const auto notice=sheet_follow_mask_notice(session,type==SessionState::WindowType::FixtureSheet);
        if(!notice.empty()){
          title_notices[slot]=std::string(titles[slot])+" [Mask unavailable]";
          titles[slot]=title_notices[slot].c_str();
        }
      }
      ++slot;
    }
  }

  const std::string resp = session.response != nullptr ? session.response : "";
  // Window frames, when the caller has them. `frame(i)` falls back to the grid for a missing one, so
  // an offscreen render without frames is unchanged.
  static Rect frame_buf[SessionState::kWindowCells];
  const Rect* frames_ptr = nullptr;
  if (window_frames != nullptr) {
    for (std::size_t i = 0; i < SessionState::kWindowCells; ++i)
      frame_buf[i] = window_frames->frame(i).rect();
    frames_ptr = frame_buf;
  }
  Workspace::render(s, w, h, t, active_tab, active_layer, enc.data(), 4, command_text, resp,
                              session.response_ok, execs.data(), execs.size(), titles, shown,
                              visible_slot_of(session, focused_window), frames_ptr,
                              show_layers,session.default_keyword==ObjectKind::Fixture?"[Fixture]> ":"[Channel]> ",
                              attribute_context,session.protocol==nullptr&&session.input==nullptr,
                              session.command?session.command->cursor():command_text.size());
  if(t.numbered_playback())Workspace::render_numbered_executors(s,w,h,t,numbered.data(),
                                          static_cast<int>(session.fader_page),static_cast<int>(session.button_page));
  if(t.encoder_screen()){
    double master=0.;
    const auto n=session.selected_executor;
    if(session.executors && n>=0 && static_cast<std::size_t>(n)<session.executors->size() &&
       (session.executors->sequence_of(n)>0||session.executors->executors()[static_cast<std::size_t>(n)].group_master>0))master=session.executors->fader(n);
    const bool own_times=!session.executors||!session.executors->native_addressing();
    Workspace::render_screen2_status(s,w,h,t,master,own_times);
  }

  // The view switcher must CHANGE THE SCREEN, or it is a key that reports a state nobody sees.
  // Masters, Extern and the numbered screens replace the working area with their own content; the
  // overlay is an inset that leaves the desk visible around it.
  using SV = SessionState::ScreenView;
  if (!session.has_workspace()&&!t.external_playback()) {
    const Rect area = Workspace::window_area_rect(w, h, t);
    if (!area.empty()) {
      const int inset = session.screen_view == SV::Overlay ? area.h / 6 : 0;
      const Rect panel{area.x, area.y + inset, area.w, area.h - 2 * inset};
      s.fill_rect(panel.x, panel.y, panel.w, panel.h, t.well);
      s.frame_rect(panel.x, panel.y, panel.w, panel.h, t.accent_dark);

      const char* name = "COMMAND";
      switch (session.screen_view) {
      case SV::Masters: name = "MASTERS"; break;
      case SV::Extern1: name = "EXTERN 1"; break;
      case SV::Extern2: name = "EXTERN 2"; break;
      case SV::Screen2: name = "SCREEN 2"; break;
      case SV::Screen3: name = "SCREEN 3"; break;
      case SV::Screen4: name = "SCREEN 4"; break;
      case SV::Overlay: name = "COMMAND OVERLAY"; break;
      case SV::Command: break;
      }
      const int th = std::min(18, std::max(11, panel.h / 10));
      const int tw = stroke_text_width(name, th);
      s.stroke_text_line(panel.x + (panel.w - tw) / 2, panel.y + 10, name, t.accent, th);

      // The MASTERS view shows real levels from the console, because a masters screen that draws
      // made-up faders would be worse than no screen.
      if (session.screen_view == SV::Masters && session.console != nullptr) {
        // All five DOCUMENTED master types are listed, each drawn from the real backend value where
        // one exists. The three with no backend are drawn dimmed and labelled unavailable: a fader at
        // a made-up 100% would be the fake the spec forbids.
        const auto rows = master_rows(*session.console);
        // The fader geometry comes from masters_layout(): the renderer and the click handler share
        // it so a click cannot grab a different master than the bar under the pointer.
        const auto mlay = masters_layout(panel.x, panel.y, panel.w, panel.h);
        int ry = mlay.rows_top;
        const int bar_x = mlay.label_x;
        const int bar_w = mlay.bar_w;
        for (const auto& r : rows) {
          char line[128];
          if (r.available)
            std::snprintf(line, sizeof line, "%s  %d%%", r.label.c_str(),
                          static_cast<int>(r.value * 100.0 + 0.5));
          else
            std::snprintf(line, sizeof line, "%s  unavailable", r.label.c_str());
          line[sizeof(line) - 1] = '\0';
          s.stroke_text_line(bar_x, ry, line, r.available ? t.text : t.text_dim, 12);
          // A bar only for a real master. Drawing an empty bar for an unavailable one would imply a
          // value of zero, which is a different claim from "there is nothing here".
          if (r.available && bar_w > 10) {
            const int by = ry + 2;
            s.fill_rect(mlay.bar_x, by, bar_w, mlay.bar_h, 0x000000);
            s.fill_rect(mlay.bar_x, by, static_cast<int>(bar_w * r.value), mlay.bar_h,
                        t.accent_dark);
            s.frame_rect(mlay.bar_x, by, bar_w, mlay.bar_h, t.accent_dim);
          }
          ry += mlay.row_h;
          if (ry > panel.y + panel.h - 14)
            break;
        }
      } else if (session.screen_view == SV::Overlay) {
        // The overlay is the virtual command section: the live command line and its response.
        s.stroke_text_line(panel.x + 16, panel.y + 40, command_text, t.command_text, 14);
        if (!resp.empty())
          s.stroke_text_line(panel.x + 16, panel.y + 62, resp,
                             session.response_ok ? t.ok : t.warn, 11);
      } else {
        // The extern and numbered screens carry their own workspace state, which this single-window
        // port keeps in one session. Saying so is honest: the switch works, the extra screens are
        // the SingleScreen behaviour rather than pretend multi-window.
        s.stroke_text_line(panel.x + 16, panel.y + 40,
                           session.executor_bank_two ? "Executor bank 16-30 / 116-130"
                                                     : "Executor bank 1-15 / 101-115",
                           t.text_dim, 12);
      }
    }
  }

  // §A: a switched-away screen REPLACES the working area. Its panel is drawn above, so painting the
  // window bodies afterwards put the old sheet text back on top of it -- measured as Masters bars and
  // headings sharing pixels with stale Fixture/Channel/Cue contents. The bodies are the Command
  // screen's content, so they are drawn only when the Command screen is showing.
  if (session.has_workspace()&&!t.external_playback()) {

  // Fill the window bodies with the real window contents, using the views' own geometry.
  //
  // Each body is CLEARED to the well colour immediately before its own contents are drawn. Without
  // that, `Workspace::render` fills every body first and this loop paints contents on top, so a
  // window drawn EARLIER bleeds through a window drawn later wherever the rectangles overlap --
  // measured as an enlarged Patch showing PATCH and CHANNEL SHEET text in the same pixels. Clearing
  // per window makes each body opaque, which is what a floating window is.
  std::size_t slot = 0;
  for (std::size_t i = 0; i < SessionState::kWindowCells && slot < shown; ++i) {
    const auto type = session.windows[i];
    if (type == SessionState::WindowType::Empty)
      continue;
    const Rect body = (frames_ptr != nullptr && !frame_buf[slot].empty())
                                    ? Rect{frame_buf[slot].x,
                                                     frame_buf[slot].y + 18,
                                                     frame_buf[slot].w,
                                                     frame_buf[slot].h - 18}
                                    : Workspace::window_body_rect(w, h, t, slot, shown);
    const Rect full_stage5{body.x,body.y-18,body.w,body.h+18};
    const bool stage5_rendered=!body.empty()&&render_stage5_window(s,t,full_stage5,body,type,session,i);
    const bool stage6_rendered=!body.empty()&&render_stage6_window(s,t,full_stage5,body,type,session,i);
    if(const auto control=control_kind_of(type);control&&!body.empty()&&session.console){
      const Rect full{body.x,body.y-18,body.w,body.h+18};
      render_control_window(s,t,full,*control,*session.console,session.programmer,control_context);++slot;continue;
    }
    if(const auto system=system_kind_of(type);system&&!body.empty()){
      const Rect full{body.x,body.y-18,body.w,body.h+18};static const SystemDiagnostics empty;
      render_system_window(s,t,full,*system,session.diagnostics?*session.diagnostics:empty,session.system_windows[i]);++slot;continue;
    }
    if(!body.empty()&&session.console&&type==SessionState::WindowType::LayoutView){
      const Rect full{body.x,body.y-18,body.w,body.h+18};
      render_layout_view(s,t,full,session.console->layouts(),*session.console,session.programmer,session.layout_windows[i],session.image_store);++slot;continue;
    }
    if(!body.empty()&&session.console&&session.programmer&&type==SessionState::WindowType::ColorPicker){
      const Rect full{body.x,body.y-18,body.w,body.h+18};
      render_color_picker_window(s,t,full,*session.console,*session.programmer,session.color_windows[i]);++slot;continue;
    }
    if (const auto kind=monitor_kind_of(type);!body.empty()&&kind&&session.console){
      const Rect full{body.x,body.y-18,body.w,body.h+18};
      render_monitor_window(s,t,full,*session.console,session.programmer,session.monitor_windows[i],*kind,monitor_metadata(session,summary));
      ++slot;continue;
    }
    if (!body.empty()&&type==SessionState::WindowType::Info&&session.console){
      const Rect full{body.x,body.y-18,body.w,body.h+18};
      render_info_window(s,t,info_window_layout(full),session.info_windows[i],info_presentation(session,summary,i),session.console->info_notes());
      ++slot;continue;
    }
    if (!body.empty()&&!stage5_rendered&&!stage6_rendered) {
      // Opaque per-window background + frame, redrawn here rather than relying on the earlier pass.
      s.fill_rect(body.x, body.y, body.w, body.h, t.well);
      s.frame_rect(body.x, body.y, body.w, body.h, t.frame);
      // The scroll offset belongs to the WINDOW KIND: a Fixture Sheet scrolls its patch rows, every other
      // kind currently has no scroll of its own and gets 0. Passing a bare literal 0 was why the sheet
      // could not scroll and why a click below the fold named the wrong fixture.
      if(body.w>=kMinWindowW&&body.h>=kMinWindowH-18)
      ui.render_window(s, body.x, body.y, body.w, body.h, type, summary, browser, session,
                       type == SessionState::WindowType::FixtureSheet
                           ? static_cast<std::size_t>(std::max(0, session.fixture_scroll))
                       : type == SessionState::WindowType::ChannelSheet
                           ? static_cast<std::size_t>(std::max(0, session.channel_scroll))
                       : type == SessionState::WindowType::CueSheet
                           ? static_cast<std::size_t>(std::max(0, session.cue_scroll))
                       : type == SessionState::WindowType::Dmx
                           ? static_cast<std::size_t>(std::max(0, session.dmx_scroll))
                           : 0,
                       i);
    }
    if(type==SessionState::WindowType::StageView&&session.camera_store&&session.stage5_windows[i].camera_menu.open){
      render_camera_link_menu(s,t,body,stage_camera_link_anchor(body),*session.camera_store,
                              session.stage5_windows[i].camera_link,session.stage5_windows[i].camera_menu);
    }
    // Actual resize grip corresponding to WindowLayout::corner_at(12).
    if(frames_ptr!=nullptr&&!frame_buf[slot].empty()){
      const auto fr=frame_buf[slot];
      for(int dy=2;dy<=8;dy+=3)for(int dx=2;dx<=dy;dx+=3)
        s.fill_rect(fr.x+fr.w-dx-1,fr.y+fr.h-dy-1,2,2,t.accent_dim);
    }
    ++slot;
  }

  } // end: editable user-defined workspace content

  if(t.expanded_workspace && session.public_screen_number()>=2) {
    const int screen=session.public_screen_number();
    for(int slot=1;slot<=10;++slot) {
      auto q=Workspace::view_button_rect(w,h,t,slot);
      const auto* view=session.user_views.recall_button(screen,slot);
      s.rounded_rect(q.x,q.y,q.w,q.h,3,t.well);
      s.rounded_frame(q.x,q.y,q.w,q.h,3,view?t.accent:0x323232,1);
      if(!view){
        const int by=q.y+q.h*3/4;
        s.fill_rect(q.x+1,by,q.w-2,1,0x282828);
        s.fill_rect(q.x+q.w*3/5,by,1,q.y+q.h-by-1,0x282828);
      }
      const auto position=std::to_string((screen-2)*10+slot);
      std::string label=view?view->name:(std::to_string(session.active_view_page)+"."+position);
      while(!label.empty()&&stroke_text_width(label,10)>q.w-4)label.pop_back();
      s.stroke_text_line(q.x+3,q.y+3,label,view?t.text:0x505050,
                         view?10:std::max(6,std::min(11,q.h/8)));
      if(view) {
        const auto snapshot=view->screens.find(screen);
        Rect thumb{q.x+5,q.y+15,q.w-10,std::max(0,q.h-19)};
        if(view->thumbnail)view->thumbnail->draw(s,thumb);
        else if(snapshot!=view->screens.end()){
          for(const auto& f:snapshot->second.frames){
            auto fr=f.project(thumb);
            if(!fr.empty()){s.fill_rect(fr.x,fr.y,fr.w,fr.h,t.panel);s.frame_rect(fr.x,fr.y,fr.w,fr.h,t.accent_dim);}
          }
        }
      }
    }
  }

  // Setup is a modal workspace view, not a hidden fourth/fifth window.
  // Leave the operator's workspace frames and window types intact underneath.
  if (session.view == SessionState::View::Setup) {
    auto area=session.setup_tab==SessionState::SetupTab::Patch?command_dialog_rect(w,h,t):Rect{};
    if(area.empty())area=Workspace::window_area_rect(w,h,t);
    if (!area.empty())
      ui.render_window(s, area.x, area.y, area.w, area.h,
                       SessionState::WindowType::Setup, summary, browser, session);
  }

  // The physical console.
  ConsolePanel::render(s, w, h, t, session.pressed_console_key, session.shift_layer,
                                 session.blind, session.freeze, session.highlight_on,
                                 session.grand_master, session.preview_on,
                                 session.console != nullptr && session.console->solo_on(),
                                 session.default_keyword==ObjectKind::Fixture);
  // Separate child presentation, above the true workspace and the fixed
  // hardware deck, but below actual modal dialogs. Sheet Options retains
  // exclusive precedence over its late hardware handler while it is open.
  if(session.command_wing_open&&session.sheet_options_window==SessionState::kNoWindow)
    ConsolePanel::render_overlay(s,w,h,t,session.pressed_console_key,session.blind,session.freeze,
        session.highlight_on,session.preview_on,session.console&&session.console->solo_on(),
        session.default_keyword==ObjectKind::Fixture,command_text,
        session.command?session.command->cursor():command_text.size(),resp,session.response_ok,
        session.protocol==nullptr&&session.input==nullptr);

  // Selection editors share the same workspace-host geometry as the
  // dispatcher. Draw above command overlay/physical background, before other
  // modal layers; dispatcher gives this editor exclusive pointer ownership.
  if(!t.external_playback())render_stage5_editor(s,t,ConsolePanel::workspace_rect(w,h,t),session);

  // ---- Sheet Options dialog, drawn ON TOP of everything ----------------------------------
  //
  // The dialog belongs to one window CELL and appears only when that window's yellow ball was
  // clicked. It is not a universal menu: the tabs and controls come from that cell's own sheet
  // kind, and its values live per cell (session.sheet_options[cell]).
  if (session.sheet_options_window != SessionState::kNoWindow) {
    const std::size_t cell = session.sheet_options_window;
    const char* cell_title = nullptr;
    switch (session.windows[cell]) {
    case SessionState::WindowType::FixtureSheet: cell_title = "FIXTURE SHEET"; break;
    case SessionState::WindowType::ChannelSheet: cell_title = "CHANNEL SHEET"; break;
    case SessionState::WindowType::CueSheet: cell_title = "SEQUENCE EXECUTOR SHEET"; break;
    case SessionState::WindowType::Dmx: cell_title = "DMX"; break;
    default: break;
    }
    SheetKind kind;
    if (cell_title != nullptr && sheet_kind_from_title(cell_title, kind)) {
      // The dialog is laid out over the CELL it belongs to, found by walking the visible slots.
      Rect cell_rect{};
      std::size_t slot = 0;
      for (std::size_t i = 0; i < SessionState::kWindowCells && i <= cell; ++i) {
        if (session.windows[i] == SessionState::WindowType::Empty)
          continue;
        if (i == cell) {
          cell_rect = Workspace::window_body_rect(w, h, t, slot, shown);
          break;
        }
        ++slot;
      }      const auto lay = sheet_options_layout(cell_rect.x, cell_rect.y, cell_rect.w,
                                                      cell_rect.h);
      // Dim what is behind, so the dialog reads as modal over that window. blend_rect takes
      // 0..255, not a fraction: passing 0.55f truncated to 0 and would have drawn NO dim at all.
      s.blend_rect(lay.x, lay.y, lay.w, lay.h, 0x000000, 140);
      s.fill_rect(lay.x, lay.y, lay.w, lay.h, t.panel_dark);
      s.frame_rect(lay.x, lay.y, lay.w, lay.h, t.accent);

      // Title: the sheet's own name, so the user can tell which window they are configuring.
      s.stroke_text_line(lay.x + 8, lay.y - 18 > 0 ? lay.y - 18 : lay.y + 2,
                         sheet_kind_name(kind), t.accent, 13);

      // Header: the four documented actions (A1).
      //
      // On a cell-sized dialog each button is ~50px wide, and "Save to Default" is ~15 characters --
      // the audit measured the four labels OVERPRINTING each other. A label is now shortened to a
      // form that fits the button it is drawn in, and the font is reduced until it fits, rather than
      // drawn centred and allowed to spill into its neighbour.
      static const char* const action_labels[] = {"Save", "Load", "Delete", "X"};
      static const char* const action_full[] = {"Save to Default", "Load from Default",
                                                "Delete Window", "Close"};
      for (std::size_t i = 0; i < 4; ++i) {
        // The yellow X is the accent colour; the rest are normal keys.
        const bool is_close = i == 3;
        s.fill_rect(lay.header_x[i], lay.header_y[i], lay.header_w[i], lay.header_h[i],
                    is_close ? t.key_face_lit : t.key_face);
        s.frame_rect(lay.header_x[i], lay.header_y[i], lay.header_w[i], lay.header_h[i],
                     is_close ? t.accent : t.key_outline);
        // Fit to the button: start at 11px and shrink until it fits, then fall back to the short
        // form. The full wording is kept in a tooltip-free comment above rather than being drawn
        // outside its box -- text that leaves its button is not a label, it is an overlap.
        const int avail = lay.header_w[i] - 4;
        int fh = 11;
        while (fh > 6 && stroke_text_width(action_full[i], fh) > avail)
          --fh;
        const char* shown_label = action_full[i];
        if (stroke_text_width(shown_label, fh) > avail) {
          shown_label = action_labels[i];
          while (fh > 6 && stroke_text_width(shown_label, fh) > avail)
            --fh;
        }
        const int tw = stroke_text_width(shown_label, fh);
        s.stroke_text_line(lay.header_x[i] + (lay.header_w[i] - tw) / 2,
                           lay.header_y[i] + (lay.header_h[i] - fh) / 2, shown_label,
                           is_close ? t.accent : t.key_text, fh);
      }

      // Tab strip.
      std::size_t tab_n = 0;
      const auto* tabs = sheet_tabs(kind, tab_n);
      const auto& state = session.sheet_options[cell];
      const int tab_w = tab_n > 0 ? lay.tab_w / static_cast<int>(tab_n) : lay.tab_w;
      for (std::size_t i = 0; i < tab_n; ++i) {
        const int tx = lay.tab_x + static_cast<int>(i) * tab_w;
        const bool active = i == state.active_tab;
        s.fill_rect(tx, lay.tab_y, tab_w - 2, lay.tab_h,
                    active ? t.tab_selected : t.key_face);
        s.frame_rect(tx, lay.tab_y, tab_w - 2, lay.tab_h,
                     active ? t.accent : t.tab_outline);
        const int th = 10;
        // Same rule as the header buttons: shrink the tab caption until it fits its own tab, and never
        // draw it past the tab's edge. With 5 tabs in ~206px each is ~41px wide, and "Title Buttons"
        // at 10px is wider than that -- the audit measured tabs whose labels ran together.
        int fh = th;
        while (fh > 6 && stroke_text_width(tabs[i].name, fh) > tab_w - 4)
          --fh;
        const int tw = stroke_text_width(tabs[i].name, fh);
        // Centre, but clamp the left edge so a still-too-wide caption starts inside its tab instead
        // of bleeding into the neighbour.
        int tx_text = tx + (tab_w - 2 - tw) / 2;
        if (tx_text < tx + 1)
          tx_text = tx + 1;
        s.stroke_text_line(tx_text, lay.tab_y + (lay.tab_h - fh) / 2,
                           tabs[i].name, active ? t.accent : t.tab_outline, fh);
      }

      // The selected tab's controls, one row each, with the CURRENT VALUE drawn from the cell's own
      // state. A control the backend cannot honour is drawn dimmed and labelled so, never as if it
      // were working.
      if (state.active_tab < tab_n) {
        const auto& tab = tabs[state.active_tab];
        // §A3: the dialog is capped by its window, so a tab with 14 controls had six of them drawn
        // NOWHERE and unclickable. Scroll offset is applied here and in the hit test through the same
        // sheet_row_at(scroll), so what is painted is what answers.
        const int visible = sheet_visible_rows(lay, cell_rect.h);
        const int first = sheet_clamp_scroll(tab.control_count,
                                             session.sheet_options[cell].row_scroll, visible);
        int y = lay.row_y;
        for (std::size_t c = static_cast<std::size_t>(first);
             c < tab.control_count && y + lay.row_h < lay.y + lay.h; ++c) {
          const auto& ctl = tab.controls[c];
          // The SAME predicate the click handler refuses with. A control whose value nothing reads is
          // dimmed and labelled "unsupported" instead of showing a confident On/Off -- a checkbox that
          // says "On" when no code reads it is the decorative stub this spec rejects.
          const bool dead = ctl.unsupported ||
                            ((ctl.kind == ControlKind::Toggle ||
                              ctl.kind == ControlKind::Choice ||
                              ctl.kind == ControlKind::Slider ||
                              ctl.kind == ControlKind::Number) &&
                             !control_has_backend(kind, ctl.label));
          const std::uint32_t fg = dead ? t.text_dim : t.text;
          s.stroke_text_line(lay.row_x + 4, y + 5, ctl.label, fg, 11);
          // The value, right-aligned: choice name, On/Off, "(unsupported)", or the numeric field
          // (green input field per the manual). While the numeric editor is open on this row, the
          // typed buffer is shown with a caret so the input has visible feedback.
          std::string val;
          if (dead) {
            val = "unsupported";
          } else if (ctl.kind == ControlKind::Choice) {
            // The two show-driven Choice rows have no fixed choice table (the labels come from the
            // loaded show's DB_FILTER objects), so the dialog prints the selected filter's own name.
            if (std::string(ctl.label) == "Load from") {
              val = session.local_mask_filter_name.empty() ? "-" : session.local_mask_filter_name;
            } else if (std::string(ctl.label) == "Select Mask") {
              val = session.mask_filter_name.empty() ? "-" : session.mask_filter_name;
            } else {
              const int v = state.value(state.active_tab, c);
              if (v >= 0 && static_cast<std::size_t>(v) < ctl.choice_count)
                val = ctl.choices[v];
            }
          } else if (ctl.kind == ControlKind::Toggle || ctl.kind == ControlKind::Slider) {
            val = state.value(state.active_tab, c) != 0 ? "On" : "Off";
          } else if (ctl.kind == ControlKind::Number) {
            const bool editing = session.sheet_option_edit_control == static_cast<int>(c) &&
                                 session.sheet_option_edit_tab ==
                                     static_cast<int>(state.active_tab);
            val = editing ? session.sheet_option_edit_buffer + "_"
                          : std::to_string(state.value(state.active_tab, c));
          }
          if (!val.empty()) {
            const int vw = stroke_text_width(val, 11);
            s.stroke_text_line(lay.row_x + lay.row_w - vw - 6, y + 5, val,
                               dead ? t.text_dim : t.accent, 11);
          }
          y += lay.row_h;
        }
      }
    }
  }

  // ---- the cell editor, drawn over the sheet it belongs to (§B1) ---------------------------
  //
  // A TYPE-APPROPRIATE editor, not a generic text box: a time cell gets a time editor, a Trig cell
  // gets its three choices. Drawn between the sheet and the command dialogs, because it belongs to
  // a cell rather than to the whole workspace.
  if (session.edit_row >= 0 && session.edit_column >= 0 && session.edit_window != SessionState::kNoWindow) {
    const std::size_t cell_i = session.edit_window;
    if (cell_i < SessionState::kWindowCells) {
      // Find the drawn body of that cell through the same frame layout the sheet used.
      Rect body{};
      std::size_t slot = 0;
      for (std::size_t i = 0; i < SessionState::kWindowCells && i <= cell_i; ++i) {
        if (session.windows[i] == SessionState::WindowType::Empty)
          continue;
        if (i == cell_i) {
          body = Workspace::window_body_rect(w, h, t, slot, shown);
          break;
        }
        ++slot;
      }
      if (!body.empty()) {
        const auto col = cue_column_at(static_cast<std::size_t>(session.edit_column));
        const auto kind = cue_column_editor(col);
        const int ew = std::min(body.w - 8, 260);
        const int eh = 26 + kTriggerChoiceCount * 17;
        const int ex = body.x + 4;
        const int ey = std::min(body.y + 30, body.y + body.h - eh - 2);
        s.blend_rect(ex, ey, ew, eh, 0x000000, 170);
        s.fill_rect(ex, ey, ew, eh, t.panel_dark);
        s.frame_rect(ex, ey, ew, eh, t.accent);
        s.stroke_text_line(ex + 5, ey + 4, cue_column_heading(col), t.accent, 11);
        const std::string shown_value = session.edit_buffer;
        if (kind == CellEditor::Choice) {
          // The three documented choices, with the current one marked. Typing a word that is not one of
          // them is refused by trigger_choice_from_name, not silently defaulted to Go.
          const int current = trigger_choice_from_name(shown_value);
          for (std::size_t c = 0; c < kTriggerChoiceCount; ++c) {
            const bool sel = static_cast<int>(c) == current;
            const int ly = ey + 22 + static_cast<int>(c) * 17;
            if (sel)
              s.fill_rect(ex + 3, ly - 2, ew - 6, 15, t.tab_selected);
            s.stroke_text_line(ex + 7, ly, trigger_choice_name(c),
                               sel ? t.accent : t.text, 11);
          }
        } else {
          // Text / Number / Time / Command: show the buffer with a caret, so the user can see what
          // will be written and which kind of value is expected.
          s.stroke_text_line(ex + 5, ey + 20, shown_value + "_", t.text, 11);
          const char* hint = kind == CellEditor::Time      ? "seconds, e.g. 2.5"
                             : kind == CellEditor::Number  ? "number"
                             : kind == CellEditor::Command ? "command text"
                                                                     : "text";
          s.stroke_text_line(ex + 5, ey + 34, hint, t.text_dim, 10);
        }
      }
    }
  }

  // ---- command dialogs, drawn ON TOP of everything ---------------------------------------
  //
  // Section C: Assign / Update / Store Options / Delete Cue are real panels. The rows come from
  // dialog_rows(), which reads the live Console and Programmer, so a fresh show shows headings and
  // nothing else. Drawn last so it is visibly modal over the Sheet Options dialog too.
  if (session.dialog != DialogKind::Closed) {
    // Laid over the workspace area rather than the whole screen: covering the console keys would
    // hide the way out, and the panel belongs to the window the command came from.
    const int host_x = 8;
    const int host_y = 60;
    const int host_w = w * 58 / 100 - 16;
    const int host_h = h - 60 - t.status_bar - 8;
    const auto lay = dialog_layout(host_x, host_y, host_w, host_h);
    s.blend_rect(lay.x, lay.y, lay.w, lay.h, 0x000000, 150);
    s.fill_rect(lay.x, lay.y, lay.w, lay.h, t.panel_dark);
    s.frame_rect(lay.x, lay.y, lay.w, lay.h, t.accent);
    s.stroke_text_line(lay.x + 6, lay.y + 6, dialog_kind_title(session.dialog), t.accent,
                       12);
    // §C2: the documented header buttons. Drawn through the SAME geometry the hit test uses, so a
    // button that is painted is a button that answers. Before this the Assign Menu had no visible way
    // out at all -- only Escape, which the spec does not offer.
    {
      const std::size_t hb = dialog_header_button_count(session.dialog);
      for (std::size_t i = 0; i < hb; ++i) {
        const auto r = dialog_header_button_rect(lay, i);
        if (r.w <= 0)
          continue;
        s.fill_rect(r.x, r.y, r.w, r.h, t.panel);
        s.frame_rect(r.x, r.y, r.w, r.h, t.frame);
        const char* label = dialog_header_button_label(session.dialog, i);
        if (label != nullptr) {
          // Clip rather than overrun the neighbouring button.
          std::string text = label;
          while (!text.empty() && stroke_text_width(text, 8) > r.w - 4)
            text.pop_back();
          s.stroke_text_line(r.x + 2, r.y + 2, text, t.text, 8);
        }
      }
    }

    const auto rows = dialog_rows(session.dialog, session.console, session.programmer,
                                            session.update_options, session.store_options,
                                            session.assign_type, session.assign_executor);
    int y = lay.rows_top;
    int drawn = 0;
    for (std::size_t i = 0; i < rows.size() && drawn < lay.max_rows; ++i) {
      const auto& r = rows[i];
      if (r.heading) {
        s.fill_rect(lay.x + 2, y, lay.w - 4, lay.row_h - 1, t.panel);
        s.stroke_text_line(lay.x + 6, y + 4, r.label, t.text_dim, 10);
        ++drawn;
        y += lay.row_h;
        continue;
      }
      const bool sel = static_cast<int>(i) == session.dialog_selected_row;
      if (sel)
        s.fill_rect(lay.x + 2, y, lay.w - 4, lay.row_h - 1, t.tab_selected);
      s.stroke_text_line(lay.x + 6, y + 4, r.label, sel ? t.accent : t.text, 10);
      if (!r.value.empty()) {
        const int vw = stroke_text_width(r.value, 10);
        s.stroke_text_line(lay.x + lay.w - vw - 6, y + 4, r.value, t.accent, 10);
      }
      ++drawn;
      y += lay.row_h;
    }
    // Say so when the list does not fit, rather than silently showing a prefix.
    if (static_cast<int>(rows.size()) > drawn) {
      const int more = static_cast<int>(rows.size()) - drawn;
      s.stroke_text_line(lay.x + 6, lay.y + lay.h - 14, std::to_string(more) + " more...",
                         t.text_dim, 10);
    }
  }

  // §B2: the Edit Fixture pop-up. Two tables as the spec describes: the fixture's MODULES and their
  // properties on top, the module ATTRIBUTES below. Editable fields look different from read-only
  // ones, and the header carries Previous / Next / close -- all three are drawn and hit-tested below.
  if (session.edit_fixture > 0) {
    const int px = w / 8;
    const int py = h / 6;
    const int pw = w * 3 / 4;
    const int ph = h * 2 / 3;
    s.blend_rect(px, py, pw, ph, 0x000000, 150);
    s.fill_rect(px, py, pw, ph, t.panel_dark);
    s.frame_rect(px, py, pw, ph, t.accent);
    s.stroke_text_line(px + 6, py + 6,
                       "EDIT FIXTURE " + std::to_string(session.edit_fixture), t.accent, 12);
    for (std::size_t i = 0; i < kEditFixtureHeaderCount; ++i) {
      const auto r = edit_fixture_header_rect(px, py, pw, i);
      if (r.w <= 0)
        continue;
      s.fill_rect(r.x, r.y, r.w, r.h, t.panel);
      s.frame_rect(r.x, r.y, r.w, r.h, t.frame);
      s.stroke_text_line(r.x + 4, r.y + 3, edit_fixture_header_label(i), t.text, 9);
    }
    const auto model = edit_fixture_model(session, session.edit_fixture);
    int ty = py + kEditFixtureBodyTop;
    s.stroke_text_line(px + 6, ty, "MODULE / PROPERTY", t.text_dim, 9);
    s.stroke_text_line(px + pw / 2, ty, "VALUE", t.text_dim, 9);
    ty += 14;
    for (const auto& row : model.modules) {
      if (ty + 12 > py + ph - 16)
        break;
      s.stroke_text_line(px + 6, ty, row.first, t.text, 9);
      // An editable property is drawn in the accent and on a filled cell; a read-only one is dim.
      // §B2 requires the two to be visually different, not merely different in code.
      if (row.second.editable) {
        s.fill_rect(px + pw / 2 - 2, ty - 2, pw / 2 - 8, 12, t.well);
        s.stroke_text_line(px + pw / 2, ty, row.second.value, t.accent, 9);
      } else {
        s.stroke_text_line(px + pw / 2, ty, row.second.value, t.text_dim, 9);
      }
      ty += 12;
    }
    ty += 6;
    s.stroke_text_line(px + 6, ty, "ATTRIBUTES", t.text_dim, 9);
    ty += 14;
    for (const auto& row : model.attributes) {
      if (ty + 12 > py + ph - 6)
        break;
      s.stroke_text_line(px + 6, ty, row.first, t.text, 9);
      s.stroke_text_line(px + pw / 2, ty, row.second.value,
                         row.second.editable ? t.accent : t.text_dim, 9);
      ty += 12;
    }
    if (model.modules.empty())
      s.stroke_text_line(px + 6, py + kEditFixtureBodyTop + 14,
                         "this fixture has no decoded modules", t.text_dim, 9);
  }

  // The status strip along the very bottom, kept because the network and frame counters are the
  // only way to tell "no rig connected" from "rig talking and nothing patched to it".
  //
  // FIX-28: it is a deliberate port EXTENSION, so it stays in the default diagnostic mode. In
  // reference-matched chrome the band is zero and the space belongs to the content above -- the
  // band arithmetic already accounts for that, so this is a genuine reclaim rather than a hidden
  // draw.
  // The actual official-category Create Basic Window popup. Unimplemented
  // entries remain read-only/muted, so every highlighted working tile is real.
  if (session.basic_window_menu_open && session.has_workspace()) {
    const auto layout=basic_window_menu_layout(ConsolePanel::workspace_rect(w,h,t));
    if(!layout.box.empty()) {
      s.fill_rect(layout.box.x,layout.box.y,layout.box.w,layout.box.h,0x1b1b1b);
      s.rounded_frame(layout.box.x,layout.box.y,layout.box.w,layout.box.h,3,0xe6a900);
      auto box=[&](Rect q,std::string_view label,std::uint32_t bg,std::uint32_t fg,std::uint32_t border,int height){
        if(q.empty())return;
        s.rounded_rect(q.x,q.y,q.w,q.h,3,bg);
        s.rounded_frame(q.x,q.y,q.w,q.h,3,border);
        const auto split=label.find('\n');
        const auto first=label.substr(0,split),second=split==std::string_view::npos?std::string_view{}:label.substr(split+1);
        auto line=[&](std::string_view txt,int yy) {
          std::string shown(txt);
          while(!shown.empty() && stroke_text_width(shown,height)>q.w-4)shown.pop_back();
          s.stroke_text_line(q.x+std::max(2,(q.w-stroke_text_width(shown,height))/2),yy,shown,fg,height);
        };
        const int n=second.empty()?1:2;
        const int yy=q.y+std::max(1,(q.h-n*height)/2);
        line(first,yy);
        if(n==2)line(second,yy+height);
      };
      constexpr auto amber=0xe7ab00u,blue=0x3046f0u;
      box(layout.title,"Create Basic Window",0x000076,t.text,blue,11);
      box(layout.clear,"Clear\nScreen",t.well,0xf13323,0xee2b15,10);
      box(layout.close,"",t.well,t.accent,blue,12);
      const float cx=static_cast<float>(layout.close.x+layout.close.w/2),cy=static_cast<float>(layout.close.y+layout.close.h/2);
      s.thick_line(cx-6,cy-6,cx+6,cy+6,3.f,amber);s.thick_line(cx+6,cy-6,cx-6,cy+6,3.f,amber);
      for(std::size_t i=0;i<basic_window_tabs.size();++i) {
        const auto active=static_cast<std::size_t>(session.basic_window_tab)==i;
        const auto q=layout.tabs[i];box(q,basic_window_tabs[i],0x1b1b1b,active?t.accent:t.text,amber,11);
        if(active)s.fill_rect(q.x+2,q.y+q.h-1,q.w-4,2,0x1b1b1b);
      }
      const auto items=basic_window_items(session.basic_window_tab);
      for(std::size_t i=0;i<items.size();++i) {
        const auto q=layout.items[i];auto label=items[i].label;
        const bool numbered=(session.basic_window_tab==BasicWindowTab::Presets && i>=2 && label.size()>2 && label[1]==' ');
        const char number=numbered?label[0]:' ';
        if(numbered)label.remove_prefix(2);
        // Original active tiles have an amber rounded border on black.
        // Our documented limitation: genuinely unsupported entries are grey.
        box(q,label,t.well,items[i].type?t.text:t.text_muted,items[i].type?amber:t.frame,11);
        if(numbered)s.stroke_text_line(q.x+5,q.y+3,std::string(1,number),t.text,9);
      }
      std::string notice=session.basic_window_notice.empty()?"Grey items: not yet implemented":session.basic_window_notice;
      while(!notice.empty() && stroke_text_width(notice,10)>layout.notice.w-4)notice.pop_back();
      s.stroke_text_line(layout.notice.x+2,layout.notice.y+3,notice,t.text_dim,10);
    }
  }

  if(session.store_view_dialog) {
    const auto lay=store_view_layout(ConsolePanel::workspace_rect(w,h,t));
    auto tile=[&](Rect q,std::string label,std::uint32_t bg,std::uint32_t fg,bool selected=false){
      if(q.empty())return;
      s.fill_rect(q.x,q.y,q.w,q.h,bg);
      s.frame_rect(q.x,q.y,q.w,q.h,selected?t.accent:t.frame);
      while(!label.empty()&&stroke_text_width(label,12)>q.w-4)label.pop_back();
      s.stroke_text_line(q.x+std::max(2,(q.w-stroke_text_width(label,12))/2),q.y+std::max(1,(q.h-12)/2),label,fg,12);
    };
    s.fill_rect(lay.box.x,lay.box.y,lay.box.w,lay.box.h,t.panel_dark);
    s.frame_rect(lay.box.x,lay.box.y,lay.box.w,lay.box.h,t.frame);
    tile(lay.title,session.rename_view_id?"Label View":"Store View",0x000075,t.text);
    tile(lay.close,"X",t.well,t.accent);
    s.stroke_text_line(lay.box.x+5,lay.name.y+12,"Name",t.text,10);
    tile(lay.name,session.store_view_name+"_",0x174d28,t.text,true);
    if(!session.rename_view_id){
      for(int n=1;n<=6;++n)tile(lay.screen[n-1],"Screen "+std::to_string(n),t.well,session.store_view_screens[n-1]?t.accent:t.text,session.store_view_screens[n-1]);
      tile(lay.all,"All",t.well,t.text);
    }
    tile(lay.please,"Please",t.well,t.accent,true);
    std::string msg=session.store_view_notice;
    while(!msg.empty()&&stroke_text_width(msg,10)>lay.box.w-8)msg.pop_back();
    s.stroke_text_line(lay.box.x+4,lay.all.y-23,msg,t.text_dim,10);
  }

  // Fixture Wizard: independent fields and explicit Apply/Cancel.
  if(session.fixture_wizard_open) {
    const auto lay=fixture_wizard_layout(ConsolePanel::workspace_rect(w,h,t));
    auto tile=[&](Rect q,std::string text,std::uint32_t bg,std::uint32_t color,std::uint32_t border){
      if(q.empty())return;
      s.fill_rect(q.x,q.y,q.w,q.h,bg);s.frame_rect(q.x,q.y,q.w,q.h,border);
      while(!text.empty()&&stroke_text_width(text,12)>q.w-8)text.pop_back();
      s.stroke_text_line(q.x+4,q.y+std::max(1,(q.h-12)/2),text,color,12);
    };
    s.fill_rect(lay.box.x,lay.box.y,lay.box.w,lay.box.h,t.panel_dark);
    tile(lay.title,"Fixture Wizard",0x000075,t.text,t.frame);
    for(std::size_t i=0;i<wizard_labels.size();++i){
      tile(lay.labels[i],std::string(wizard_labels[i]),t.well,t.text,t.accent_dim);
      const bool editing=session.fixture_wizard_focus==static_cast<int>(i);
      tile(lay.fields[i],session.fixture_wizard_fields[i]+(editing?"_":""),i?0x174d28:t.well,t.text,editing?t.accent:t.frame);
    }
    tile(lay.cancel,"Cancel",t.well,t.text,t.accent_dim);
    tile(lay.apply,"Apply",t.well,t.accent,t.accent_dim);
    std::string msg=session.fixture_wizard_notice;
    if((session.fixture_wizard_focus==3||session.fixture_wizard_focus==4) &&
       (msg.empty() || msg=="Review fixture number and address" || msg=="XML known slots only: verify physical Footprint"))
      msg="Start ID or explicit comma list (one positive ID per fixture)";
    while(!msg.empty()&&stroke_text_width(msg,10)>lay.notice.w-4)msg.pop_back();
    s.stroke_text_line(lay.notice.x+3,lay.notice.y+3,msg,t.text_dim,10);
  }
  if(session.pool_edit_row>=0){
    const auto area=ConsolePanel::workspace_rect(w,h,t);
    const auto box=pool_label_rect(area);
    if(!box.empty()){
      s.fill_rect(box.x,box.y,box.w,box.h,t.panel_dark);
      s.fill_rect(box.x,box.y,box.w,24,0x000075);
      s.stroke_text_line(box.x+4,box.y+6,"Label pool object",t.text,12);
      s.fill_rect(box.x+8,box.y+32,box.w-16,26,0x174d28);
      auto name=session.pool_edit_buffer+"_";
      while(!name.empty()&&stroke_text_width(name,12)>box.w-24)name.erase(0,1);
      s.stroke_text_line(box.x+12,box.y+39,name,t.text,12);
      s.stroke_text_line(box.x+8,box.y+72,"Please/Enter to save. Esc to cancel.",t.text_dim,11);
    }
  }
  if(session.preset_scope_open){
    const auto l=preset_scope_layout(ConsolePanel::workspace_rect(w,h,t));
    if(!l.box.empty()){
      s.fill_rect(l.box.x,l.box.y,l.box.w,l.box.h,t.panel_dark);
      s.fill_rect(l.box.x,l.box.y,l.box.w,24,0x000075);
      s.stroke_text_line(l.box.x+4,l.box.y+6,"Store Options - Preset Type",t.text,12);
      s.stroke_text_line(l.close.x+7,l.close.y+6,"X",t.accent,12);
      for(const auto& [q,label]:std::array<std::pair<Rect,const char*>,2>{{{l.selective,"Selective"},{l.global,"Global (1 source)"}}}){
        s.fill_rect(q.x,q.y,q.w,q.h,t.well);s.frame_rect(q.x,q.y,q.w,q.h,t.accent_dim);
        s.stroke_text_line(q.x+5,q.y+15,label,t.text,12);
      }
      s.stroke_text_line(l.box.x+8,l.box.y+29,"Choose scope for next typed preset Store",t.text,11);
      s.stroke_text_line(l.notice.x,l.notice.y,"Universal not implemented; Active for selected",t.text_dim,10);
    }
  }
  if(session.pool_options_type>=0){
    const auto lay=pool_options_layout(ConsolePanel::workspace_rect(w,h,t));
    if(!lay.box.empty()){
      s.fill_rect(lay.box.x,lay.box.y,lay.box.w,lay.box.h,t.panel_dark);
      s.fill_rect(lay.box.x,lay.box.y,lay.box.w,24,0x000075);
      s.stroke_text_line(lay.box.x+4,lay.box.y+6,"Pool Options",t.text,12);
      s.stroke_text_line(lay.close.x+7,lay.close.y+6,"X",t.accent,12);
      s.stroke_text_line(lay.box.x+8,lay.box.y+30,"Frame Color",t.text,12);
      for(std::size_t i=0;i<lay.colors.size();++i){
        const auto q=lay.colors[i];
        s.fill_rect(q.x,q.y,q.w,q.h,pool_frame_palette[i]);s.frame_rect(q.x,q.y,q.w,q.h,t.frame);
      }
    }
  }
  if(session.color_picker_open) {
    const auto lay=color_picker_layout(ConsolePanel::workspace_rect(w,h,t));
    if(!lay.box.empty()){
      s.fill_rect(lay.box.x,lay.box.y,lay.box.w,lay.box.h,t.panel_dark);
      s.fill_rect(lay.title.x,lay.title.y,lay.title.w,lay.title.h,0x000075);
      s.stroke_text_line(lay.title.x+4,lay.title.y+6,"Color Picker",t.text,12);
      s.fill_rect(lay.close.x,lay.close.y,lay.close.w,lay.close.h,t.well);
      s.stroke_text_line(lay.close.x+7,lay.close.y+6,"X",t.accent,12);
      const auto button=[&](Rect q,std::string name,bool active,bool enabled){
        s.fill_rect(q.x,q.y,q.w,q.h,active?0x514400:t.well);
        s.frame_rect(q.x,q.y,q.w,q.h,enabled?t.accent_dim:t.frame);
        while(!name.empty()&&stroke_text_width(name,10)>q.w-4)name.pop_back();
        s.stroke_text_line(q.x+2,q.y+std::max(1,(q.h-10)/2),name,enabled?t.text:t.text_muted,10);
      };
      for(std::size_t i=0;i<lay.modes.size();++i)
        button(lay.modes[i],picker_mode_names[i],i==(session.color_picker_fader?0u:1u),i<2);
      if(session.color_picker_fader){
        const auto space=static_cast<std::size_t>(session.color_picker_space);
        const auto values=picker_fader_values(session.color_picker_hsb,session.color_picker_space);
        for(std::size_t i=0;i<3;++i){
          button(lay.spaces[i],picker_space_names[i],i==space,true);
          const auto q=lay.faders[i];
          const auto label=lay.fader_labels[i];
          s.stroke_text_line(label.x+2,label.y,picker_fader_names[space][i],t.text,10);
          const bool hue=space==0&&i==0;
          const auto number=std::to_string(static_cast<int>(std::lround(values[i]*(hue?360:100))))+(hue?" deg":"%");
          s.stroke_text_line(label.x+2,label.y+12,number,t.text,10);
          if(!session.color_picker_targets.applicable){
            s.fill_rect(q.x,q.y,q.w,q.h,t.well);s.frame_rect(q.x,q.y,q.w,q.h,t.frame);continue;
          }
          for(int yy=q.y;yy<q.y+q.h;++yy){
            const auto v=1-picker_fraction(yy,q.y,q.h);
            // The hue/saturation/brightness gradients retain the edited
            // component semantics; show a full hue spectrum even at gray.
            auto base=session.color_picker_hsb;
            if(space==0&&i==0){base.saturation=1;base.brightness=1;}
            const auto next=picker_fader_edit(base,session.color_picker_space,i,v);
            const auto rgb=next?color_picker_from_hsb(*next):std::nullopt;
            s.fill_rect(q.x,yy,q.w,1,rgb?picker_pixel(*rgb):t.well);
          }
          s.frame_rect(q.x,q.y,q.w,q.h,t.frame);
          const int cy=q.y+static_cast<int>(std::lround((1-values[i])*(q.h-1)));
          s.fill_rect(q.x-4,cy-3,q.w+8,7,t.panel);
          s.frame_rect(q.x-4,cy-3,q.w+8,7,t.accent);
        }
      }else if(session.color_picker_targets.applicable){
        for(int yy=lay.palette.y;yy<lay.palette.y+lay.palette.h;yy+=2){
          for(int xx=lay.palette.x;xx<lay.palette.x+lay.palette.w;xx+=2){
            const auto rgb=color_picker_from_hsb(picker_palette_value(lay.palette,xx,yy,session.color_picker_hsb.brightness));
            s.fill_rect(xx,yy,std::min(2,lay.palette.x+lay.palette.w-xx),std::min(2,lay.palette.y+lay.palette.h-yy),picker_pixel(*rgb));
          }
        }
        for(int yy=lay.brightness.y;yy<lay.brightness.y+lay.brightness.h;++yy){
          auto b=session.color_picker_hsb;b.brightness=1-picker_fraction(yy,lay.brightness.y,lay.brightness.h);
          s.fill_rect(lay.brightness.x,yy,lay.brightness.w,1,picker_pixel(*color_picker_from_hsb(b)));
        }
        int cx=lay.palette.x+static_cast<int>(session.color_picker_hsb.hue/360*(lay.palette.w-1));
        int cy=lay.palette.y+static_cast<int>((1-session.color_picker_hsb.saturation)*(lay.palette.h-1));
        s.frame_rect(cx-3,cy-3,7,7,0xffffff);
      }
      if(session.color_picker_targets.applicable&&!lay.preview.empty()){
        s.fill_rect(lay.preview.x,lay.preview.y,lay.preview.w,lay.preview.h,picker_pixel(*color_picker_from_hsb(session.color_picker_hsb)));
        s.frame_rect(lay.preview.x,lay.preview.y,lay.preview.w,lay.preview.h,t.frame);
      }
      std::string msg=session.color_picker_notice;
      while(!msg.empty()&&stroke_text_width(msg,10)>lay.notice.w-4)msg.pop_back();
      s.stroke_text_line(lay.notice.x,lay.notice.y,msg,t.text,10);
      s.stroke_text_line(lay.notice.x,lay.notice.y+15,"Primary mix only; no swatch or color wheel calibration",t.text_dim,10);
    }
  }
  if(session.attribute_calculator_open) {
    const auto lay=attribute_calculator_layout(ConsolePanel::workspace_rect(w,h,t));
    auto tile=[&](Rect q,std::string text,std::uint32_t bg,std::uint32_t color,std::uint32_t border){
      if(q.empty())return;
      s.fill_rect(q.x,q.y,q.w,q.h,bg);s.frame_rect(q.x,q.y,q.w,q.h,border);
      while(!text.empty()&&stroke_text_width(text,12)>q.w-4)text.pop_back();
      s.stroke_text_line(q.x+std::max(2,(q.w-stroke_text_width(text,12))/2),q.y+std::max(1,(q.h-12)/2),text,color,12);
    };
    s.fill_rect(lay.box.x,lay.box.y,lay.box.w,lay.box.h,t.panel_dark);
    tile(lay.title,session.attribute_calculator.attribute+" Calculator",0x000075,t.text,t.frame);
    tile(lay.close,"X",t.well,t.accent,t.accent_dim);
    tile(lay.value,session.attribute_calculator_input+"_",0x174d28,t.text,t.accent_dim);
    for(std::size_t i=0;i<attribute_calc_keys.size();++i)
      tile(lay.keys[i],std::string(attribute_calc_keys[i]),t.well,t.text,t.accent_dim);
    for(std::size_t i=0;i<lay.choices.size();++i){
      const auto n=static_cast<std::size_t>(session.attribute_calculator_scroll)+i;
      if(n>=session.attribute_calculator.choices.size())break;
      const auto& c=session.attribute_calculator.choices[n];
      tile(lay.choices[i],c.key.set_name,t.well,c.applicable?t.text:t.text_muted,c.applicable?t.accent_dim:t.frame);
    }
    tile(lay.previous,"<",t.well,t.text,t.frame);tile(lay.next,">",t.well,t.text,t.frame);
    tile(lay.please,"Please",t.well,t.accent,t.accent_dim);
    std::string msg=session.attribute_calculator_notice.empty()?session.attribute_calculator.diagnostic:session.attribute_calculator_notice;
    while(!msg.empty()&&stroke_text_width(msg,10)>lay.notice.w-4)msg.pop_back();
    s.stroke_text_line(lay.notice.x+3,lay.notice.y+3,msg,t.text_dim,10);
  }

  if (t.status_bar > 0) {
    const int sy = h - t.status_bar;
    s.fill_rect(0, sy, w, t.status_bar, t.panel_dark);
    s.fill_rect(0, sy, w, 1, t.frame);
    std::string status = std::string("PROTOCOL ") +
                         (session.protocol != nullptr ? session.protocol : "none") +
                         "   UNIVERSE " + std::to_string(session.universe) + "   PATCHED " +
                         std::to_string(session.console?session.console->patch().size():0) + " FIXTURES";
    if (session.input != nullptr)
      status += "   DMX IN " + std::to_string(session.input->frames_received());
    s.stroke_text_line(8, sy + 5, status, t.text_dim, 11);
  }
}

void apply_chrome_mode_from_env(Theme& t) {
  // Factory starts with native client chrome, not an extra duplicate
  // show-title and diagnostics band. The old diagnostic view is opt-in.
  const char* v=std::getenv("GMA2_REFERENCE_CHROME");
  t.set_reference_chrome(!(v && v[0]=='0' && v[1]=='\0'));

}

} // namespace gma2port

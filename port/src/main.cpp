#include "gma2port/native_view_thumbnail.hpp"
#include "gma2port/local_pcm_source.hpp"
#include "gma2port/attribute_columns.hpp"
#include "gma2port/native_view_import.hpp"
#include "gma2port/native_executor_import.hpp"
#include "gma2port/native_view_projection.hpp"
#include "gma2port/native_info_notes.hpp"
#include "gma2port/native_layouts.hpp"
#include <charconv>
#include "gma2port/console_view.hpp"
#include "gma2port/view_store_io.hpp"
#include <fstream>
#include <functional>
#include "gma2port/backup.hpp"
#include "gma2port/session_dispatch.hpp"
#include "gma2port/output.hpp"
#include "gma2port/setup_bar.hpp"
#include "gma2port/command_dialog.hpp"
#include "gma2port/fixture_library_startup.hpp"
#include "gma2port/fixture_catalog.hpp"
#include "gma2port/setup_tree.hpp"
#include "gma2port/edit_fixture.hpp"
#include "gma2port/console.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/executor_navigation.hpp"
#include "gma2port/show_summary.hpp"
#include "gma2port/show_load.hpp"
#include "gma2port/input.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/masters.hpp"
#include "gma2port/assign_executor.hpp"
#include "gma2port/cell_edit.hpp"
#include "gma2port/pool.hpp"
// The Stage View top bar's geometry. Included here because the CLICK handler and the renderer must
// lay out the same five rectangles; two copies of that layout is how a button ends up dead.
#include "gma2port/sheet_bars.hpp"
#include "gma2port/sheet_scroll.hpp"
#include "gma2port/stage_view.hpp"
#include "gma2port/workspace.hpp"
#include "gma2port/console_panel.hpp"
#include "gma2port/font.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <set>
#include <vector>

namespace {

// Loads what the port can honestly show from a real show file: summary data,
// station names from DB_NETWORK_CONFIG and the object class list.
struct AppWindow {
  Display* dpy = nullptr;
  Window win = 0;
  GC gc = nullptr;
  XImage* img = nullptr;
  int width = 0;
  int height = 0;
  // WM_DELETE_WINDOW atom, so the close button is answered rather than ignored.
  Atom wm_delete = 0;
};

bool create(AppWindow& w, int width, int height,Display* shared=nullptr,int public_screen=1) {
  w.dpy = shared?shared:XOpenDisplay(nullptr);
  if (!w.dpy) {
    std::fprintf(stderr, "cannot open X display\n");
    return false;
  }
  const int screen = DefaultScreen(w.dpy);
  w.win = XCreateSimpleWindow(w.dpy, RootWindow(w.dpy, screen), 0, 0,
                              static_cast<unsigned>(width), static_cast<unsigned>(height), 0,
                              BlackPixel(w.dpy, screen), BlackPixel(w.dpy, screen));
  const std::string title="grandMA2 native port - "+(public_screen==1?std::string("Command"):"Screen "+std::to_string(public_screen));
  XStoreName(w.dpy,w.win,title.c_str());
  XClassHint cls{};char resource[]="gma2port";char appclass[]="Gma2Port";cls.res_name=resource;cls.res_class=appclass;XSetClassHint(w.dpy,w.win,&cls);
  // Ask the window manager to send WM_DELETE_WINDOW instead of killing our connection.
  // Without this the close button did nothing at all: the protocol was never advertised
  // and ClientMessage was never selected, so a window could only be closed by killing
  // the process -- and Esc, which a grandMA operator reaches for constantly, quit the
  // program outright (see the key handling below).
  w.wm_delete = XInternAtom(w.dpy, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(w.dpy, w.win, &w.wm_delete, 1);
  XSelectInput(w.dpy, w.win, ExposureMask | KeyPressMask | StructureNotifyMask |
               ButtonPressMask | ButtonReleaseMask | PointerMotionMask | FocusChangeMask);
  w.gc = XCreateGC(w.dpy, w.win, 0, nullptr);

  // A 32-bit image in the server's native byte order lets us blit the same
  // pixel buffer the UI renders into.
  Visual* visual = DefaultVisual(w.dpy, screen);
  const int depth = DefaultDepth(w.dpy, screen);
  w.img = XCreateImage(w.dpy, visual, static_cast<unsigned>(depth), ZPixmap, 0, nullptr,
                       static_cast<unsigned>(width), static_cast<unsigned>(height), 32, 0);
  if (!w.img) {
    std::fprintf(stderr, "cannot create X image\n");
    if(w.gc)XFreeGC(w.dpy,w.gc);
    if(w.win)XDestroyWindow(w.dpy,w.win);
    if(!shared)XCloseDisplay(w.dpy);
    w={};return false;
  }
  w.img->data = static_cast<char*>(std::calloc(static_cast<std::size_t>(w.img->bytes_per_line) *
                                                   static_cast<std::size_t>(height),
                                               1));
  if (!w.img->data) {
    std::fprintf(stderr, "cannot allocate image buffer\n");
    XDestroyImage(w.img);if(w.gc)XFreeGC(w.dpy,w.gc);if(w.win)XDestroyWindow(w.dpy,w.win);if(!shared)XCloseDisplay(w.dpy);w={};return false;
  }
  w.width = width;
  w.height = height;
  XMapWindow(w.dpy, w.win);
  XSync(w.dpy, 0);
  std::fprintf(stderr,"screen-window: shown screen=%d xid=0x%lx\n",public_screen,static_cast<unsigned long>(w.win));
  // Print the window id: some compositors (WSLg's Weston, for one) do not list
  // client windows under the root, so the id is needed to capture the frame.
  std::fprintf(stderr, "window-id: 0x%lx\n", static_cast<unsigned long>(w.win));
  return true;
}

// Blits the surface into the X image. X wants 0x00RRGGBB on little-endian
// TrueColor visuals, which is exactly what Surface stores.
void present(AppWindow& w, const gma2port::Surface& s) {
  if(!w.img||!w.img->data||s.width()!=w.width||s.height()!=w.height)return;
  const auto* src = s.data();
  for (int y = 0; y < w.height; ++y) {
    auto* row = reinterpret_cast<std::uint32_t*>(w.img->data +
                                                 static_cast<std::size_t>(y) * w.img->bytes_per_line);
    for (int x = 0; x < w.width; ++x)
      row[x] = src[static_cast<std::size_t>(y) * static_cast<std::size_t>(w.width) +
                   static_cast<std::size_t>(x)];
  }
  XPutImage(w.dpy, w.win, w.gc, w.img, 0, 0, 0, 0,
            static_cast<unsigned>(w.width), static_cast<unsigned>(w.height));
  XFlush(w.dpy);
}

void usage() {
  std::printf("gma2-port -- native grandMA2 onPC port (no Wine)\n\n"
              "  gma2-port --new                   start an empty independent show\n"
              "  gma2-port <show file>              open a show in the window\n"
              "  gma2-port --user-profile SLOT --view-page N <show>  choose native layout\n"
              "  --extern-grid5 COLSxROWS --extern-grid6 COLSxROWS  known original external grids\n"
              "  gma2-port --check <show>           print what would be shown, no window\n"
              "  gma2-port --fixtures <directory>  load XML fixture profiles from this directory\n"
              "  gma2-port --artnet host[:port[:universe]] <show>\n"
              "                                    emit Art-Net while playing cues\n"
              "  gma2-port --dmx-in [artnet|sacn][:port] <show>\n"
              "                                    receive DMX and show it in the status bar\n\n"
              "The window is drawn with Xlib only: no toolkit, no Wine, no GPU.\n"
              "Without --artnet the console is silent and sends no DMX.\n");
}

} // namespace

// --- the new console layout ------------------------------------------------------------
//
// Draws the desk the way the original is laid out: attribute tabs and encoders across the top of
// a 58% working area, the working windows in the middle, the teal command line and the executor
// grid below them, and the physical console -- keys, keypad, trackball, grand master -- on the
// right 42%.
//
// The old full-screen renderer is still compiled and still correct; this is a second presentation
// of the same session state, which is why nothing behind it had to change.
// How many working windows are VISIBLE. The grid has six cells, but the console layout only has
// room to draw three of them, and the renderer caps the list at this number. The click handler must
// use the SAME count: it previously walked all six non-empty cells, so with a default session of
// six populated cells it counted 6 visible slots where the renderer drew 3. That single number
// fed Workspace::window_body_rect and produced a dialog rectangle that did not match the drawn one
// -- clicks on the dialog's own tabs landed "outside" it and closed it.
// §E: switching a screen view must PRESERVE what was arranged on the other screens.
//
// A single `windows` array meant switching to Extern 1 and arranging it, then switching to Extern 2,
// left Extern 1 holding Extern 2's arrangement -- the reset the spec forbids. Each view now has its
// own cells and focus: leave on the way out, restore on the way in.


int main(int argc, char** argv) {
  bool check_only = false;
  bool new_show = false;
  std::string path;
  std::optional<std::filesystem::path> fixture_directory;
  unsigned requested_native_profile=0,requested_native_page=0;
  gma2port::NativeProjectionOptions requested_native_grids;
  std::string artnet_host = "127.0.0.1";
  std::uint16_t artnet_port = 6454;
  std::uint16_t artnet_universe = 0;
  bool artnet_on = false;
  bool sacn_on = false;
  // Incoming DMX. Separate from the output options: a console can listen, talk, or
  // both, and conflating them would make `--dmx-in` accidentally start output.
  bool dmx_in_on = false;
  bool dmx_in_sacn = false;
  std::uint16_t dmx_in_port = 6454;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--help" || a == "-h") {
      usage();
      return 0;
    } else if (a == "--dmx-in") {
      // --dmx-in [artnet|sacn][:port]. Art-Net on 6454 and sACN on 5568 are the
      // defaults because those are the ports a sender will use.
      dmx_in_on = true;
      std::string spec = (i + 1 < argc && argv[i + 1][0] != '-') ? argv[++i] : "artnet";
      const auto colon = spec.find(':');
      std::string proto = colon == std::string::npos ? spec : spec.substr(0, colon);
      if (proto == "sacn") {
        dmx_in_sacn = true;
        dmx_in_port = 5568;
      } else if (proto == "artnet") {
        dmx_in_port = 6454;
      } else {
        std::fprintf(stderr, "dmx-in: unknown protocol '%s'\n", proto.c_str());
        return 2;
      }
      if (colon != std::string::npos) {
        const std::string p = spec.substr(colon + 1);
        if (!p.empty())
          dmx_in_port = static_cast<std::uint16_t>(std::stoi(p));
      }
    } else if (a == "--fixtures") {
      if (i + 1 >= argc || argv[i + 1][0] == '-' || fixture_directory) {
        std::fprintf(stderr, "--fixtures needs one directory path\n");
        return 2;
      }
      fixture_directory = argv[++i];
    } else if(a=="--extern-grid5"||a=="--extern-grid6"){
      auto& target=requested_native_grids.external_grids[a=="--extern-grid5"?0:1];
      if(target||i+1>=argc){std::fprintf(stderr,"%s needs COLSxROWS\n",a.c_str());return 2;}
      target=gma2port::parse_native_grid_size(argv[++i]);if(!target){std::fprintf(stderr,"%s invalid grid (1..128 cells per axis)\n",a.c_str());return 2;}
    } else if(a=="--user-profile"||a=="--view-page") {
      unsigned& target=a=="--user-profile"?requested_native_profile:requested_native_page;
      if(target||i+1>=argc){std::fprintf(stderr,"%s needs a positive slot number\n",a.c_str());return 2;}
      std::string_view value(argv[++i]);const auto cv=std::from_chars(value.data(),value.data()+value.size(),target);
      if(cv.ec!=std::errc{}||cv.ptr!=value.data()+value.size()||target<1||target>9999){std::fprintf(stderr,"%s invalid slot\n",a.c_str());return 2;}
    } else if (a == "--new") {
      new_show = true;
    } else if (a == "--check") {
      check_only = true;
    } else if (a == "--sacn") {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "--sacn needs a host\n");
        return 2;
      }
      // Same parser, different wire format. Port defaults to the E1.31 port.
      sacn_on = true;
      artnet_port = 5568;
      artnet_host = argv[++i];
      artnet_on = true;
    } else if (a == "--artnet") {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "--artnet needs host[:port[:universe]]\n");
        return 2;
      }
      // --artnet host:port:universe  (port and universe optional)
      std::string spec = argv[++i];
      const auto c1 = spec.find(':');
      if (c1 != std::string::npos) {
        artnet_host = spec.substr(0, c1);
        const auto c2 = spec.find(':', c1 + 1);
        const std::string p = spec.substr(c1 + 1, c2 == std::string::npos ? std::string::npos
                                                                        : c2 - c1 - 1);
        if (!p.empty())
          artnet_port = static_cast<std::uint16_t>(std::stoi(p));
        if (c2 != std::string::npos)
          artnet_universe = static_cast<std::uint16_t>(std::stoi(spec.substr(c2 + 1)));
      } else {
        artnet_host = spec;
      }
      artnet_on = true;
    } else if (a == "--open") {
      // What the desktop entry uses. Separate from a bare argument so that a mistyped
      // option can never be mistaken for a file name.
      if (i + 1 >= argc) {
        std::fprintf(stderr, "--open needs a show path\n");
        return 2;
      }
      if (!path.empty()) {
        std::fprintf(stderr, "two show paths given: '%s' and '%s'\n", path.c_str(), argv[i + 1]);
        return 2;
      }
      path = argv[++i];
    } else if (!a.empty() && a[0] == '-') {
      // An unknown option must say so. Handling it as a plain argument reported
      // "cannot open --atnet" and sent the user hunting for a show that was never asked
      // for. Two concrete consequences found by reading the parse loop:
      //   - `--artnet` as the last argument (no value) fell through to this branch, so
      //     "show file not found" blamed the wrong thing;
      //   - a typo looked like a missing file instead of an unknown option.
      std::fprintf(stderr, "unknown option '%s' (try --help)\n", a.c_str());
      return 2;
    } else {
      // Several bare paths is a mistake; silently taking the last one opens a show the
      // operator did not name.
      if (!path.empty()) {
        std::fprintf(stderr, "two show paths given: '%s' and '%s'\n", path.c_str(), a.c_str());
        return 2;
      }
      path = a;
    }
  }
  if (new_show && !path.empty()) {
    std::fprintf(stderr, "--new cannot be combined with a show file\n");
    return 2;
  }
  if (path.empty() && !new_show) {
    if (check_only) { usage(); return 2; }
    new_show = true; // opening the desk itself is a usable empty independent show
  }

  const auto fixture_library = gma2port::load_fixture_library_at_startup(argv[0], fixture_directory);
  if (!fixture_library.explicit_directory_ok)
    return 2;
  const bool own_show = !new_show && gma2port::is_port_show(path);
  gma2port::ShowSummary summary;
  try {
    if (new_show) {
      gma2port::Console fresh;
      gma2port::Programmer empty;
      gma2port::ExecutorBank initial;
      initial.new_show();
      summary = gma2port::summarize_port("Untitled.show", fresh, empty, initial);
    } else {
      summary = own_show ? gma2port::load_port_summary(path) : gma2port::load_summary(path);
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }

  if (check_only) {
    std::printf("file:    %s\nversion: %s\nshow:    %s\nobjects: %zu\ntext:    %zu\n",
                summary.file.c_str(), summary.version.c_str(), summary.show_name.c_str(),
                summary.objects, summary.text_fields);
    std::printf("stations:  %zu\nsequences: %zu\ncues:      %zu\ntree:      %zu nodes, depth %zu\n",
                summary.stations.size(), summary.sequences.size(), summary.cues.size(),
                summary.tree_nodes, summary.tree_depth);
    // Dump the browser rows so the interactive view's content can be verified
    // without a display: the same Browser class feeds the window.
    gma2port::Browser browser;
    browser.load(summary.hierarchy);
    std::printf("browser rows: %zu\n", browser.rows().size());
    for (const auto& r : browser.rows()) {
      std::printf("  %*s%s  %s\n", r.indent * 2, "", r.key.c_str(), r.label.c_str());
    }
    return 0;
  }

  const int width = 1280;
  const int height = 800;
  AppWindow win;
  if (!create(win, width, height))
    return 1;

  gma2port::Ui ui;
  // FIX-27/28: opt-in reference chrome, applied before any geometry is asked for.
  {
    gma2port::Theme th = ui.theme();
    gma2port::apply_chrome_mode_from_env(th);
    ui = gma2port::Ui(th);
  }
  gma2port::Surface surface(width, height);
  // All physical screen clients belong to this single X11 connection and
  // console instance. Parked clients own their own pixel buffer, dimensions
  // and X resources; they are mapped simultaneously independent of focus.
  std::array<AppWindow,7> parked_windows{};
  std::array<std::optional<gma2port::Surface>,7> parked_surfaces{};
  std::array<bool,7> screen_wings{};
  std::array<gma2port::CommandOverlayPlacement,7> screen_overlay_placements{};
  int active_physical=1;
  unsigned open_mask=1u<<1;
  Display* const display=win.dpy;
  gma2port::Browser browser;
  browser.load(summary.hierarchy);
  // Double-click detection for the cue browser. A real console runs a cue on a tap,
  // and a single click here only selects; without this the browser was a list you
  // could browse and not play. Time is taken from the event, not from a clock call,
  // so a slow frame cannot turn two separate clicks into a run.
  Time last_browser_click = 0;
  std::size_t last_browser_row = static_cast<std::size_t>(-1);
  constexpr unsigned long kDoubleClickMs = 400;
  gma2port::CommandLine line;
  gma2port::Programmer programmer;

  // The output stage: null unless --artnet was given, so running the port cannot
  // silently start broadcasting to a rig the user did not ask for.
  std::shared_ptr<gma2port::OutputSink> output;
  if (artnet_on) {
    output = sacn_on ? gma2port::make_sacn_sink(artnet_host, artnet_port)
                     : gma2port::make_artnet_sink(artnet_host, artnet_port, artnet_universe);
    if (!output->ok()) {
      std::fprintf(stderr, "error: %s: socket unavailable\n", output->protocol());
      return 1;
    }
    std::fprintf(stderr, "%s: %s:%u universe %u\n", output->protocol(),
                 artnet_host.c_str(), static_cast<unsigned>(artnet_port),
                 static_cast<unsigned>(artnet_universe));
  }
  gma2port::Console console(output);
  // Local ordered selection and fixture-only World share the actual scope
  // resolver in selection, programmer and visible rows; the separate
  // attribute-restricted World remains deliberately unavailable.
  console.set_programming_access_readiness({true,true,false});
  gma2port::LocalPcmSource stage6_pcm;
  std::uint64_t stage6_sound_revision=console.load_revision();
  double stage6_last_tick=0.;
  struct Stage6PathModal {enum class Kind{Image,Plugin,Wav};Kind kind;unsigned slot;int host;std::string value;bool select_all=false;};
  std::optional<Stage6PathModal> stage6_path;
  struct Stage6PixelDrag {int host=0;std::size_t cell=0;int x=0,y=0;gma2port::Rect frame;bool resize=false;};
  std::optional<Stage6PixelDrag> stage6_pixel_drag;
  const auto current_agenda_clock=[]()->std::optional<gma2port::AgendaClock>{const std::time_t now=std::time(nullptr);std::tm local{};if(now<0||!localtime_r(&now,&local))return {};return gma2port::AgendaClock{{local.tm_year+1900,local.tm_mon+1,local.tm_mday},local.tm_hour*3600+local.tm_min*60+local.tm_sec};};


  const auto now_seconds = []() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
  };

  auto session_owner=std::make_unique<gma2port::SessionState>();
  auto& session=*session_owner;
  gma2port::SystemDiagnostics diagnostics;session.diagnostics=&diagnostics;
  diagnostics.record_message(gma2port::SystemSeverity::Info,"Application","Startup","Local","Local desk runtime initialized");
  // The actual factory console displays the mode/layer row even with no patch.
  session.layer_control=true;
  session.fixture_library_diagnostics = fixture_library.sources;
  session.fixture_library_diagnostics.insert(session.fixture_library_diagnostics.end(),
      fixture_library.diagnostics.begin(), fixture_library.diagnostics.end());
  session.command = &line;
  session.programmer = &programmer;
  // §A2: the DEFAULT windows get their documented defaults too. `Window n Type` seeds a cell when the
  // command creates it; the six cells that exist from startup took the same path in nobody's code, so
  // the very first Fixture Sheet an operator sees had no title buttons (A/B #12). Same function, same
  // defaults, both paths.
  for (std::size_t wc = 0; wc < gma2port::SessionState::kWindowCells; ++wc) {
    gma2port::SheetKind sk_start;
    if (gma2port::sheet_kind_of_window(static_cast<int>(session.windows[wc]), sk_start))
      gma2port::initialize_sheet_window(session, wc, sk_start);
  }
  // Per-run window geometry: each working window has a real frame, so it can be moved and resized
  // (§A2). Rebuilt whenever the visible window count changes, because the default layout is a grid.
  gma2port::WindowLayout window_frames;
  std::size_t window_frames_for = 0;
  auto frame_screen=session.screen_view;
  auto frame_cells=session.windows;
  std::optional<std::pair<int,int>> new_frame_anchor;
  int basic_menu_x=0,basic_menu_y=0;
  std::array<gma2port::WindowLayout,gma2port::SessionState::kScreenViewCount> screen_frames{};
  std::array<gma2port::Rect,gma2port::SessionState::kScreenViewCount> screen_frame_areas{};
  std::array<bool,gma2port::SessionState::kScreenViewCount> screen_frames_ready{};
  const auto physical_window=[&](int n)->AppWindow& {return n==active_physical?win:parked_windows[static_cast<std::size_t>(n)];};
  const auto default_client_size=[&](int n){
    const int dw=DisplayWidth(display,DefaultScreen(display)),dh=DisplayHeight(display,DefaultScreen(display));
    const int desired_w=n==3?1120:n==4?1000:1280;
    const int desired_h=n==3?670:n==4?590:800;
    return std::pair{std::max(320,std::min(dw,desired_w)),std::max(240,std::min(dh,desired_h))};
  };
  const auto client_size=[&](int n){const auto& w=physical_window(n);return w.win?std::pair{w.width,w.height}:default_client_size(n);};
  const auto area_for=[&](int n){
    auto th=ui.theme();th.set_executor_bank(0);th.set_workspace_screen(n);
    const auto [w,h]=client_size(n);return gma2port::Workspace::window_area_rect(w,h,th);
  };
  // Full physical banks cover an ordinary saved arrangement temporarily. All
  // frame bookkeeping/resize/persistence uses the underlying normal geometry,
  // never the larger full-bank drawing/hit area.
  const auto working_area=[&](){auto th=ui.theme();th.set_executor_bank(0);return gma2port::Workspace::window_area_rect(win.width,win.height,th);};
  const auto set_command_overlay=[&](bool open,const char* reason){
    if(open!=session.command_wing_open){
      session.command_wing_open=open;
      // A freshly opened overlay always starts at the measured default anchor.
      session.command_overlay_placement={};
      std::fprintf(stderr,"command-overlay: open=%d screen=%d reason=%s\n",open?1:0,active_physical,reason);
      std::fprintf(stderr,"command-wing: open=%d\n",open?1:0); // acceptance trace compatibility
    }
  };
  const auto overlay_visible=[&](){return session.command_wing_open&&session.sheet_options_window==gma2port::SessionState::kNoWindow;};
  const auto console_key_at=[&](const gma2port::Theme& th,int x,int y,gma2port::Rect top_modal={})->std::size_t {
    using gma2port::ConsolePanel;
    if(top_modal.contains(x,y))return ConsolePanel::kNoKey;
    if(overlay_visible()&&ConsolePanel::overlay_rect(win.width,win.height,th).contains(x,y))
      return ConsolePanel::overlay_key_at(win.width,win.height,th,x,y);
    return ConsolePanel::key_at(win.width,win.height,th,x,y);
  };
  // The Info manual pick is a genuine cross-screen object selection. Only
  // one editor may arm it; selecting a pool object consumes that selection
  // without running the underlying pool command or changing programmer data.
  const auto cancel_info_picks=[&](){
    for(auto& d:session.info_windows)gma2port::info_cancel_pick(d);
    for(auto& screen:session.screen_info_windows)for(auto& d:screen)gma2port::info_cancel_pick(d);
  };
  const auto accept_info_pick=[&](const gma2port::InfoObjectKey& key){
    if(!key.valid())return false;
    for(std::size_t i=0;i<session.info_windows.size();++i)
      if(session.windows[i]==gma2port::SessionState::WindowType::Info&&session.info_windows[i].pick_armed){
        if(!gma2port::info_accept_pick(session.info_windows[i],key))return false;
        session.set_response("Info linked to selected object",true);std::fprintf(stderr,"info-window: manual pick %s %d %d\n",gma2port::info_object_kind_name(key.kind),key.primary,key.secondary);return true;
      }
    const auto current=static_cast<std::size_t>(session.screen_view);
    for(std::size_t n=0;n<session.screen_info_windows.size();++n)if(n!=current)
      for(std::size_t i=0;i<session.screen_info_windows[n].size();++i)
        if(session.view_windows[n][i]==gma2port::SessionState::WindowType::Info&&session.screen_info_windows[n][i].pick_armed){
          if(!gma2port::info_accept_pick(session.screen_info_windows[n][i],key))return false;
          session.set_response("Info linked to selected object",true);std::fprintf(stderr,"info-window: manual pick %s %d %d\n",gma2port::info_object_kind_name(key.kind),key.primary,key.secondary);return true;
        }
    return false;
  };
  const auto reset_active_frames=[&](){
    frame_screen=session.screen_view;const auto idx=static_cast<std::size_t>(frame_screen);
    ui.set_workspace_screen(session.public_screen_number());ui.set_extern_playback_bank(session.external_playback_bank());ui.set_open_numbered_mask(open_mask);ui.set_command_wing_open(session.command_wing_open);ui.set_command_overlay_placement(session.command_overlay_placement);
    const auto area=working_area();
    const auto count=gma2port::visible_window_count(session);
    if(screen_frames_ready[idx]){window_frames=screen_frames[idx];window_frames.recontain(screen_frame_areas[idx],area);}
    else window_frames.reset(area.x,area.y,area.w,area.h,count);
    window_frames_for=window_frames.size();frame_cells=session.windows;new_frame_anchor.reset();
  };
  const auto activate_physical=[&](int n,bool raise)->bool {
    if(n<1||n>6)return false;
    auto& target=physical_window(n);
    if(!target.win){const auto [w,h]=default_client_size(n);if(!create(target,w,h,display,n))return false;open_mask|=1u<<n;}
    else if(!(open_mask&(1u<<n))){XMapRaised(display,target.win);open_mask|=1u<<n;std::fprintf(stderr,"screen-window: shown screen=%d xid=0x%lx\n",n,static_cast<unsigned long>(target.win));}
    if(n!=active_physical){
      stage6_path.reset();stage6_pixel_drag.reset();
      const auto old=static_cast<std::size_t>(frame_screen);
      window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);
      screen_frames[old]=window_frames;screen_frame_areas[old]=working_area();screen_frames_ready[old]=true;
      screen_wings[static_cast<std::size_t>(active_physical)]=session.command_wing_open;
      screen_overlay_placements[static_cast<std::size_t>(active_physical)]=session.command_overlay_placement;
      auto& oldwindow=parked_windows[static_cast<std::size_t>(active_physical)];oldwindow=win;
      parked_surfaces[static_cast<std::size_t>(active_physical)]=std::move(surface);
      win=target;target={};active_physical=n;
      // A click in one client cannot form a double-click in another client.
      last_browser_click=0;last_browser_row=static_cast<std::size_t>(-1);
      session.sel_row=-1;session.sel_column=-1;session.sel_window=gma2port::SessionState::kNoWindow;
      session.editor_executor=session.executor_editor=gma2port::SessionState::kNoExecutor;
      auto& pixels=parked_surfaces[static_cast<std::size_t>(n)];
      if(pixels){surface=std::move(*pixels);pixels.reset();}else surface=gma2port::Surface(win.width,win.height);
      gma2port::switch_screen_view(session,gma2port::SessionState::view_for_public_screen(n));
      session.command_wing_open=screen_wings[static_cast<std::size_t>(n)];
      session.command_overlay_placement=screen_overlay_placements[static_cast<std::size_t>(n)];reset_active_frames();
      std::fprintf(stderr,"screen-window: activated screen=%d xid=0x%lx\n",n,static_cast<unsigned long>(win.win));
    }else if(session.screen_view!=gma2port::SessionState::view_for_public_screen(n)){
      gma2port::switch_screen_view(session,gma2port::SessionState::view_for_public_screen(n));reset_active_frames();
    }
    session.open_numbered_mask=open_mask;ui.set_open_numbered_mask(open_mask);
    if(raise){XRaiseWindow(display,win.win);XSync(display,False);XWindowAttributes a{};if(XGetWindowAttributes(display,win.win,&a)&&a.map_state==IsViewable)XSetInputFocus(display,win.win,RevertToParent,CurrentTime);}
    return true;
  };
  const auto hide_physical=[&](int n){
    if(n<=1||n>6||!(open_mask&(1u<<n)))return;
    if(n==active_physical&&!activate_physical(1,true))return;
    auto& w=physical_window(n);if(w.win)XUnmapWindow(display,w.win);
    open_mask&=~(1u<<n);session.open_numbered_mask=open_mask;ui.set_open_numbered_mask(open_mask);
    std::fprintf(stderr,"screen-window: hidden screen=%d xid=0x%lx\n",n,static_cast<unsigned long>(w.win));
  };
  const auto toggle_physical=[&](int n){if(open_mask&(1u<<n))hide_physical(n);else (void)activate_physical(n,true);};
  const auto navigate_executor_bank=[&](int bank){
    using namespace gma2port;
    const int source=active_physical;
    const auto host=SessionState::view_for_public_screen(source);
    if(session.screen_view!=host)switch_screen_view(session,host);
    auto& mode=session.external_banks[static_cast<std::size_t>(source)];
    mode=toggle_executor_bank(mode,bank);
    // Keep an already-open Command Wing independent of the bank; the original
    // retains it over bank1, bank2, and the restored host workspace. The host's
    // ordinary working windows remain untouched behind the bank.
    std::fprintf(stderr,"executor-navigation: source=%d bank=%d target=%d mode=%d action=local\n",source,bank,source,mode);
  };


  struct StageDrag {
    bool active=false, moved=false;
    int x=0, y=0, start_x=0, start_y=0;
    gma2port::Rect viewport{};
    std::size_t cell=gma2port::SessionState::kNoWindow;
  } stage_drag;

  // Native MA page records determine assignments; never synthesise a bank by sequence order.
  gma2port::ExecutorBank bank;
  if(!own_show&&!new_show){
    const auto imported=gma2port::install_native_executors(bank,path,summary.hierarchy);
    std::fprintf(stderr,"native-executors: state=%d imported=%zu unresolved=%zu addressing=%s declared_pages=%zu present_pages=%zu unassigned_records=%zu omitted=%zu (native control functions unverified; port local defaults)\n",
       static_cast<int>(imported.state),imported.imported,imported.unresolved,bank.addressing()==gma2port::ExecutorAddressing::NativePhysical?"physical":"button-fallback",imported.declared_pages,imported.page_labels.size(),imported.unassigned_records,imported.omitted_records);
    for(const auto& d:imported.diagnostics)std::fprintf(stderr,"native-executors: %s\n",d.c_str());
  }
  if (new_show)
    bank.new_show();
  console.set_executors(&bank);
  if (own_show) {
    gma2port::Command cmd;
    cmd.kind = gma2port::CommandKind::Load;
    cmd.path = path;
    const auto result = console.apply(cmd, programmer);
    if (!result.ok) {
      std::fprintf(stderr, "%s\n", result.message.c_str());
      return 1;
    }
    summary = gma2port::summarize_port(path, console, programmer, bank);
    browser.load(summary.hierarchy);
  }
  if (!own_show && !new_show) {
  // Cues from the show file go into the console before any executor is pressed.
  // Without this every Go on a loaded show answered "cue 1 does not exist": the
  // executor pointed at a sequence the console had never heard of, so a real show
  // loaded and displayed perfectly and could not be started.
  //
  // Levels: the record encoding is decoded, but the indirection from a cue record to
  // the channel it changes is not established, so the decoder reports its address map
  // unreliable and the loader writes nothing. The warning is deliberate -- a dark
  // stage the operator knows about is workable, a silently wrong picture is not.
  const std::size_t loaded_cues = gma2port::load_cues_into(console, summary);
  // Remember which file the cues came from. Without this a save can only write the port's own
  // format, because the native writer edits the source file rather than building one -- the
  // feature would then sit in the binary and be unreachable from the desk.
  console.set_source_show(path);
  try{
    auto notes=gma2port::decode_native_info_notes(gma2::read_container(path));
    std::fprintf(stderr,"native-info: known=%zu diagnostics=%zu\n",notes.known_objects.size(),notes.diagnostics.size());
    console.install_native_info_notes(std::move(notes.notes),std::move(notes.known_objects));
  }catch(const std::exception&){std::fprintf(stderr,"native-info: source unavailable; object note data unknown\n");}
  if (loaded_cues > 0)
    std::fprintf(stderr, "cues-loaded: %zu\n", loaded_cues);
  if (loaded_cues > 0 && !summary.levels_reliable)
    std::fprintf(stderr,
                 "cues-levels: %zu of the decoded cues were refused (two records landing on "
                 "one address); the trusted cues were loaded\n",
                 summary.untrusted_cues);
  // The show's own patch, so the Setup grid shows the addresses the rig actually
  // uses instead of an empty table. Only fixtures the file really patches are added:
  // a mostly-unpatched show reports a small number, which is information, not an
  // error, and the operator can still patch by hand.
  {
    const std::size_t patched = gma2port::load_patch_from(summary, console.patch());
    if (patched > 0)
      std::fprintf(stderr, "patch-loaded: %zu fixtures\n", patched);
    // Which attribute each channel drives, from the show's own attribute table.
    // Loaded after the patch because the fixture numbers come from it, so the two
    // cannot disagree about which fixture a channel belongs to. Without this the port
    // could read 233 attribute names and still send `At Gobo1` nowhere.
    std::map<std::pair<int, int>, std::string> chan_attrs;
    const std::size_t linked =
        gma2port::load_channel_attributes(summary, console.patch(), chan_attrs);
    for (const auto& [key, name] : chan_attrs)
      console.patch().set_channel_attribute(key.first, key.second, name);
    if (linked > 0)
      std::fprintf(stderr, "channel-attributes: %zu linked\n", linked);
    // Preset values (class 65 tails) recalled into the programmer. Needs the patch for the
    // channel-id -> fixture mapping, so it runs after the patch and attribute table are loaded.
    const std::size_t preset_count =
        gma2port::load_presets_into(programmer, summary, console.patch());
    if (preset_count > 0)
      std::fprintf(stderr, "presets-loaded: %zu\n", preset_count);
    try{
      auto layouts=gma2port::decode_native_layouts(gma2::read_container(path),console.patch());
      std::fprintf(stderr,"native-layouts: objects=%zu complete=%d resolved=%zu unresolved=%zu unavailable=%zu diagnostics=%zu\n",layouts.objects.size(),layouts.pool_complete?1:0,layouts.resolved_elements,layouts.unresolved_elements,layouts.unavailable_layouts,layouts.diagnostics.size());
      const auto result=console.install_native_layouts(std::move(layouts.objects),layouts.pool_complete);
      if(!result.ok)std::fprintf(stderr,"native-layouts: validation refused; native Layout data unavailable\n");
    }catch(const std::exception&){std::fprintf(stderr,"native-layouts: source unavailable\n");}
    try{
      const auto data=gma2::read_container(path);
      console.install_native_selection_pools(gma2port::decode_native_selection_pools(data),summary.attribute_names,summary.attribute_indices,1);
      console.install_native_camera_forms(data,1);
      console.install_native_timecode(data);
      console.install_native_stage6(data);
    }catch(const std::exception&){
      gma2port::NativeSelectionPools unavailable;unavailable.status=gma2port::NativeSelectionPools::State::Corrupt;
      console.install_native_selection_pools(std::move(unavailable),summary.attribute_names,summary.attribute_indices,1);
      console.mark_native_camera_forms_unavailable();console.mark_native_timecode_unavailable();console.mark_native_stage6_unavailable();
      std::fprintf(stderr,"native-stage5: source pool data unavailable\n");
    }
    console.record_native_pool_baseline(programmer);
  }
  } // native startup loading
  // §A6: the Layers column starts as ONE layer holding the real patched fixtures. The show does not
  // carry named layers this port can decode, so building several would be inventing structure; what
  // it does carry is a flat patch table, and that is what the single layer holds. Built here, after
  // load_patch_from, so the layer is filled from the file and not from a guess.
  {
    std::vector<int> patched_numbers;
    patched_numbers.reserve(console.patch().entries().size());
    for (const auto& e : console.patch().entries())
      patched_numbers.push_back(e.fixture);
    session.patch_layers = gma2port::patch_layers_from(patched_numbers);
    std::fprintf(stderr, "patch-layers: %zu layer(s), default holds %zu fixture(s)\n",
                 session.patch_layers.layers.size(), patched_numbers.size());
  }
  session.executors = &bank;
  session.console = &console;
  session.selection_pools=&console.selection_pools();session.selection_pool_state=&console.selection_pool_state();
  session.camera_store=&console.camera_pool();session.form_store=&console.form_pool();session.timecode_store=&console.timecode_store();
  // Hand the same bank to the console so `Assign` and Save/Load act on the executors
  // the window draws, not on a second copy.
  console.set_executors(&bank);
  if(new_show)(void)console.select_executor_slot(0);
  // The protocol name comes from the sink itself, so the status bar cannot claim
  // Art-Net while the sACN sink is the one sending.
  session.protocol = output ? output->protocol() : nullptr;
  // Received DMX. Declared before the window loop so the loop can drain it; owned
  // here rather than globally so its socket closes with the app.
  std::unique_ptr<gma2port::DmxInput> dmx_in;
  if (dmx_in_on) {
    if (dmx_in_sacn) {
      auto rx = std::make_unique<gma2port::SacnReceiver>(dmx_in_port);
      if (!rx->ok())
        std::fprintf(stderr, "dmx-in: %s\n", rx->error().c_str());
      dmx_in = std::move(rx);
    } else {
      auto rx = std::make_unique<gma2port::ArtNetReceiver>(dmx_in_port);
      if (!rx->ok())
        std::fprintf(stderr, "dmx-in: %s\n", rx->error().c_str());
      dmx_in = std::move(rx);
    }
    session.input = dmx_in.get();
  }
  // Universe the Setup view works in. Mutable so the header buttons can move it;
  // it is the same number the DMX grid draws and patch clicks use.
  session.universe = 1;
  gma2port::refresh_channel_rows(session, summary, true);
  // Resolved response of the last command, kept here so the response line shows what
  // actually happened. Printing only the programmer's message displayed a refusal
  // for commands the console had just accepted.
  std::string response_text;
  int dragging_executor = -1;
  struct ClientDrag {bool active=false;int root_x=0,root_y=0,start_x=0,start_y=0;} client_drag;
  struct OverlayDrag {bool active=false;int press_x=0,press_y=0,start_x=0,start_y=0;} overlay_drag;
  // §E: the Masters row whose fader is being dragged, or -1. Clicking a master already set a value
  // at the click point; without this a fader could only be jumped, not pulled, which is exactly the
  // "clickable but not draggable" gap the spec's fader requirement leaves open.
  int dragging_master = -1;
  // Executor currently held with Shift (Flash). -1 when nothing is held, so a
  // stray ButtonRelease cannot restore the wrong executor.
  int flashing_executor = -1; // index of a primary key actually held

  // #23: `Load other.show.gz` goes through the console, which replaces the patch, cues and
  // presets -- but the ShowSummary, browser, executor bank and Channel Sheet were built once at
  // startup and never re-read, so after a Load every pool window still showed the OLD show. The
  // console records the loaded path in source_show(); remember which path the summary was built
  // from and rebuild from it when it changes, on any command path (Enter, Please, keys).
  gma2port::BackupWindow backup;
  backup.set_current_path(path);
  std::uint64_t summary_revision = console.load_revision();
  std::function<void()> switch_show_profile;
  std::function<void(const std::string&)> save_view_to_own_path;
  const auto refresh_show_if_loaded = [&]() {
    if (console.load_revision() == summary_revision)
      return;
    summary_revision = console.load_revision();
    backup.set_current_path(console.loaded_file());
    flashing_executor = -1;
    session.assign_executor=session.editor_executor=session.executor_editor=gma2port::SessionState::kNoExecutor;
    session.last_go_executor=console.last_go_executor();
    session.dialog=gma2port::DialogKind::Closed;
    session.pool_copy_source_number.clear();
    session.window_pool_scroll.fill(0);
    session.window_pool_selected.fill(-1);
    const auto& now_source = console.source_show();
    if (now_source.empty()) {
      summary = gma2port::summarize_port(console.loaded_file().empty() ? "Untitled.show" :
                                        console.loaded_file(), console, programmer, bank);
      browser.load(summary.hierarchy);
      gma2port::refresh_channel_rows(session, summary, true);
      std::vector<int> fixtures;
      for (const auto& entry : console.patch().entries())
        fixtures.push_back(entry.fixture);
      session.patch_layers = gma2port::patch_layers_from(fixtures);
      session.fader_page = session.button_page = session.executor_page = 0;
      if(switch_show_profile)switch_show_profile();
      return;
    }
    try {
      summary = gma2port::load_summary(now_source);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "load-refresh: %s failed: %s\n", now_source.c_str(), e.what());
      return;
    }
    browser.load(summary.hierarchy);
    // The console replaced its patch table on Load (patch_.clear() now also drops the attribute
    // map). Reload the show's channel -> attribute table so the sheets and DMX writer use the NEW
    // show's offsets, not an empty or stale map.
    try {
      std::map<std::pair<int, int>, std::string> chan_attrs;
      const std::size_t linked =
          gma2port::load_channel_attributes(summary, console.patch(), chan_attrs);
      for (const auto& [key, name] : chan_attrs)
        console.patch().set_channel_attribute(key.first, key.second, name);
      if (linked > 0)
        std::fprintf(stderr, "load-refresh: channel-attributes %zu linked\n", linked);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "load-refresh: attributes failed: %s\n", e.what());
    }
    gma2port::refresh_channel_rows(session, summary, true);
    if(switch_show_profile)switch_show_profile();
    std::fprintf(stderr, "load-refresh: summary re-read from %s (%zu fixtures, %zu presets)\n",
                 now_source.c_str(), summary.fixtures.size(), summary.presets.size());
  };

  // A programmatic Clear drops the programmer selection; the visual selection highlight/row in
  // the sheet must go with it or a cleared rig keeps a selected-looking row.
  const auto clear_visual_selection = [&]() {
    session.sel_row = -1;
    session.sel_column = -1;
    session.sel_window = gma2port::SessionState::kNoWindow;
  };
  // The screen-side effects of a command. Shared by the typed-Enter path and the on-screen
  // Please/Enter key path: the screen owns Edit/View/Page/Window/Select Executor, and running
  // them in only one path made `Window 1 DMX` accepted on Return and refused on Please (audit R3
  // §P1). `applied` carries the outcome into the single response line.
  const auto apply_session_command = [&](const gma2port::Command& parsed,
                                         const std::string& submitted,
                                         gma2port::Programmer::Result& applied) {
    if (parsed.kind == gma2port::CommandKind::Clear)
      clear_visual_selection();
    if(applied.ok&&parsed.kind==gma2port::CommandKind::Select&&parsed.target.kind==gma2port::ObjectKind::Mask)session.mask_filter_name.clear();
    if(applied.ok&&parsed.kind==gma2port::CommandKind::Save&&save_view_to_own_path)save_view_to_own_path(parsed.path);
    if(parsed.kind==gma2port::CommandKind::Help){
      using W=gma2port::SessionState::WindowType;
      if(!session.has_workspace()){applied={false,"Open a workspace before requesting Help"};}
      else{
        auto it=std::find(session.windows.begin(),session.windows.end(),W::Help);
        if(it==session.windows.end()){
          it=std::find(session.windows.begin(),session.windows.end(),W::Empty);
          if(it!=session.windows.end()){auto cell=static_cast<std::size_t>(it-session.windows.begin());session.reset_window_aux(cell);*it=W::Help;}
        }
        if(it!=session.windows.end()){auto cell=static_cast<std::size_t>(it-session.windows.begin());session.focus_window=cell;gma2port::help_window_open_query(session.stage5_windows[cell].help,submitted);applied={true,"Opened local Help"};}
        else applied={false,"No free window cell for Help"};
      }
    }
    if (applied.ok && console.source_show().empty()) {
      using CK = gma2port::CommandKind;
      const auto kind = parsed.kind;
      if (kind == CK::Store || kind == CK::Update || kind == CK::Delete ||
          kind == CK::Copy || kind == CK::Move || kind == CK::Label ||
          kind == CK::Patch || kind == CK::Effect || kind == CK::Assign ||
          kind == CK::Macro || kind == CK::Timing || kind == CK::Trigger) {
        const auto key = browser.selected_row() ? browser.selected_row()->key : std::string();
        summary = gma2port::summarize_port(summary.file, console, programmer, bank);
        browser.load(summary.hierarchy);
        for (std::size_t row = 0; row < browser.rows().size(); ++row)
          if (browser.rows()[row].key == key) {
            browser.set_selection(row);
            break;
          }
      }
    }
    if (applied.ok && console.load_revision() == summary_revision) {
      using CK = gma2port::CommandKind;
      const auto k = parsed.kind;
      const bool changed_cues = k == CK::Store || k == CK::Update || k == CK::Delete ||
                                k == CK::Copy || k == CK::Move || k == CK::Macro;
      gma2port::refresh_channel_rows(session, summary, changed_cues);
    }
    session.preview_on = console.preview_edit();
    if (parsed.kind == gma2port::CommandKind::Incomplete) {
      const std::string head = submitted.substr(0, submitted.find(' '));
      using DK = gma2port::DialogKind;
      if (head == "Store")
        session.dialog = DK::StoreOptions;
      else if (head == "Update")
        session.dialog = DK::Update;
      else if (head == "Assign")
        session.dialog = DK::Assign;
      else if (head == "Delete")
        session.dialog = DK::DeleteCue;
      session.dialog_selected_row = 0;
      std::fprintf(stderr, "dialog: opened for waiting '%s'\n", head.c_str());
    }
  };

  const auto default_view_config=[]() -> std::filesystem::path {
    if(const char* x=std::getenv("XDG_CONFIG_HOME");x&&*x&&std::filesystem::path(x).is_absolute())
      return std::filesystem::path(x)/"gma2port"/"views-v1.txt";
    if(const char* h=std::getenv("HOME");h&&*h)
      return std::filesystem::path(h)/".config"/"gma2port"/"views-v1.txt";
    return {};
  }();
  const auto valid_window=[](int n){return n>=0&&static_cast<std::size_t>(n)<gma2port::Ui::window_type_count();};
  const auto valid_pool=[](int n){return n>=static_cast<int>(gma2port::PoolKind::Group)&&n<=static_cast<int>(gma2port::PoolKind::PresetVideo);};
  // Named own-format shows have separate user view profiles. In particular
  // Check All on a new show must not erase the anonymous desk's saved views.
  const auto scoped_profile=[&](const std::string& own_path)->std::filesystem::path {
    if(default_view_config.empty()||own_path.empty())return default_view_config;
    std::error_code e;auto p=std::filesystem::absolute(own_path,e);
    if(e)return {};
    return default_view_config.parent_path()/"show-profiles"/p.lexically_normal().relative_path()/"views-v1.txt";
  };
  auto view_config_path=(new_show||own_show)?scoped_profile(own_show?path:std::string{}):std::filesystem::path{};
  const auto read_profile=[&](const std::filesystem::path& filename){
    if(filename.empty())return false;
    std::ifstream in(filename);
    if(!in)return false;
    const auto r=gma2port::read_view_store(in,session.user_views,valid_window,valid_pool);
    std::fprintf(stderr,"view-profile: load ok=%d %s\n",r.ok?1:0,r.message.c_str());
    return r.ok;
  };
  const auto load_active_profile=[&](){
    session.user_views.clear();
    std::error_code e;
    if(!view_config_path.empty()&&std::filesystem::exists(view_config_path,e)){(void)read_profile(view_config_path);return;}
    // A named show never inherits the anonymous or another show's profile.
  };
  if(new_show||own_show)load_active_profile();
  const auto persist_store=[&](const std::filesystem::path& filename,const gma2port::SessionState::UserViews& store) {
    if(filename.empty())return false;
    std::error_code ec;
    std::filesystem::create_directories(filename.parent_path(),ec);
    if(ec)return false;
    std::string pattern=(filename.parent_path()/".layout-XXXXXX").string();
    const int fd=mkstemp(pattern.data());if(fd<0)return false;::close(fd);
    bool ok=false;
    {
      std::ofstream out(pattern,std::ios::trunc);
      if(out){
        const auto result=gma2port::write_view_store(out,store,valid_window,valid_pool);
        out.flush();ok=result.ok&&out.good();out.close();ok=ok&&!out.fail();
      }
    }
    if(ok){std::filesystem::rename(pattern,filename,ec);ok=!ec;}
    if(!ok){std::error_code ignored;std::filesystem::remove(pattern,ignored);}
    return ok;
  };
  const auto persist_views=[&]() {
    const bool ok=persist_store(view_config_path,session.user_views);
    std::fprintf(stderr,"view-profile: save ok=%d\n",ok?1:0);
    return ok;
  };
  // Reset only workspace/layout state; the successful show load owns the rig.
  const auto world_stage_scoped=[&](){const auto world=console.programming_world_policy();return !world||!world->unrestricted();};
  const auto stage_geometry_for_current=[&]()->const gma2port::StageGeometry& {static const gma2port::StageGeometry none;return world_stage_scoped()?none:session.stage_preview.cached_geometry(summary.file,console.load_revision());};
  const auto reset_working_layout=[&](){
    using namespace gma2port;
    const auto defaults=std::make_unique<SessionState>();
    session.windows=defaults->windows;session.focus_window=defaults->focus_window;
    session.window_pool_kind=defaults->window_pool_kind;session.screen_view=SessionState::view_for_public_screen(active_physical);
    session.external_banks={};screen_wings.fill(false);screen_overlay_placements.fill({});
    session.return_view=defaults->return_view;session.command_wing_open=false;session.command_overlay_placement={};session.active_view_page=1;
    session.layer_control=true;session.multi_control=false;
    ui.set_workspace_screen(session.public_screen_number());ui.set_extern_playback_bank(0);ui.set_command_wing_open(false);ui.set_command_overlay_placement({});
    session.window_pool_grids={};session.screen_pool_grids={};
    session.window_native_types={};session.screen_native_types={};session.window_native_data={};session.screen_native_data={};session.window_native_data_verified={};session.screen_native_data_verified={};session.window_native_geometry={};session.screen_native_geometry={};session.sequence_windows={};session.screen_sequence_windows={};session.info_windows={};session.screen_info_windows={};session.monitor_windows={};session.screen_monitor_windows={};session.layout_pools={};session.screen_layout_pools={};session.layout_windows={};session.screen_layout_windows={};session.color_windows={};session.screen_color_windows={};session.system_windows={};session.screen_system_windows={};session.stage5_windows={};session.screen_stage5_windows={};session.stage6_windows={};session.screen_stage6_windows={};stage6_path.reset();stage6_pixel_drag.reset();
    session.view_windows_ready=false;session.screen_sheet_options={};session.sheet_options={};
    session.screen_stage_settings={};session.set_stage_settings({});
    session.sheet_options_window=SessionState::kNoWindow;session.basic_window_menu_open=false;
    session.edit_window=SessionState::kNoWindow;session.drag_window=-1;
    for(std::size_t cell=0;cell<SessionState::kWindowCells;++cell){
      SheetKind kind;
      if(sheet_kind_of_window(static_cast<int>(session.windows[cell]),kind))initialize_sheet_window(session,cell,kind);
    }
    switch_screen_view(session,session.screen_view);
    screen_frames_ready.fill(false);window_frames={};window_frames_for=0;
    frame_screen=session.screen_view;frame_cells=session.windows;new_frame_anchor.reset();
    session.window_pool_scroll.fill(0);session.window_pool_selected.fill(-1);
  };
  // Seed the numbered screen arrangements before any snapshot can target an inactive screen.
  gma2port::switch_screen_view(session,session.screen_view);
  const auto capture_view_screen = [&](int n) {
    using namespace gma2port;
    SessionState::UserViews::Arrangement a;
    const auto screen=SessionState::view_for_public_screen(n);
    const auto idx=static_cast<std::size_t>(screen);
    const bool current=screen==session.screen_view;
    a.windows=current?session.windows:session.view_windows[idx];
    a.pools=current?session.window_pool_kind:session.screen_pool_kinds[idx];
    a.pool_grids=current?session.window_pool_grids:session.screen_pool_grids[idx];
    for(std::size_t i=0;i<a.windows.size();++i)if(a.windows[i]!=SessionState::WindowType::Empty){
      if(current)a.options[i]=session.window_options(i);
      else a.options[i]={session.screen_native_types[idx][i],session.screen_sequence_windows[idx][i].settings,session.screen_info_windows[idx][i].link,session.screen_info_windows[idx][i].manual_target,session.screen_native_geometry[idx][i],session.screen_monitor_windows[idx][i].settings,session.screen_layout_windows[idx][i].settings,session.screen_color_windows[idx][i].settings,session.screen_system_windows[idx][i].settings,session.screen_native_data[idx][i],session.screen_native_data_verified[idx][i]!=0,session.screen_stage5_windows[idx][i].persistent(),session.screen_stage6_windows[idx][i].persistent()};
    }
    a.focus=current?session.focus_window:session.view_focus[idx];
    const bool stage_present=std::find(a.windows.begin(),a.windows.end(),SessionState::WindowType::StageView)!=a.windows.end();
    const auto stage=current?session.stage_settings():session.screen_stage_settings[idx];
    a.stage_3d=stage_present&&stage.enabled;a.stage_scenery_visible=stage_present&&stage.scenery_visible;
    a.stage_wireframe=stage_present&&stage.camera.wireframe;if(stage_present&&valid_stage_camera(stage.camera))a.stage_camera=stage.camera;
    auto area=area_for(n);
    WindowLayout layout;
    std::size_t count=0;for(auto wt:a.windows)count+=wt!=SessionState::WindowType::Empty;
    if(current&&window_frames.size()==count&&frame_screen==screen)layout=window_frames;
    else if(!current&&screen_frames_ready[idx]&&screen_frames[idx].size()==count){layout=screen_frames[idx];layout.recontain(screen_frame_areas[idx],area);}
    else layout.reset(area.x,area.y,area.w,area.h,count);
    std::size_t slot=0;
    for(std::size_t i=0;i<a.windows.size();++i)
      if(a.windows[i]!=SessionState::WindowType::Empty)
        a.frames[i]=ViewFrame::capture(layout.frame(slot++).rect(),area);
    return a;
  };
  const auto restore_view = [&](const gma2port::SessionState::UserViews::View& view) {
    using namespace gma2port;
    for(const auto& [n,a]:view.screens) {
      const auto screen=SessionState::view_for_public_screen(n);
      const auto idx=static_cast<std::size_t>(screen);
      const auto area=area_for(n);
      std::size_t count=0;for(auto wt:a.windows)count+=wt!=SessionState::WindowType::Empty;
      WindowLayout restored;restored.reset(area.x,area.y,area.w,area.h,count);
      std::size_t slot=0;
      for(std::size_t i=0;i<a.windows.size();++i)
        if(a.windows[i]!=SessionState::WindowType::Empty){
          auto q=a.frames[i].project(area);if(!q.empty())restored.set_frame_exact(slot,q,area);++slot;
        }
      if(n>=1&&n<=6)session.external_banks[static_cast<std::size_t>(n)]=0;
      session.view_windows[idx]=a.windows;session.view_focus[idx]=a.focus;session.screen_pool_kinds[idx]=a.pools;session.screen_pool_grids[idx]=a.pool_grids;
      session.screen_native_types[idx]={};session.screen_native_data[idx]={};session.screen_native_data_verified[idx]={};session.screen_native_geometry[idx]={};session.screen_sequence_windows[idx]={};session.screen_info_windows[idx]={};session.screen_monitor_windows[idx]={};session.screen_layout_pools[idx]={};session.screen_layout_windows[idx]={};session.screen_color_windows[idx]={};session.screen_system_windows[idx]={};session.screen_stage5_windows[idx]={};session.screen_stage6_windows[idx]={};
      for(std::size_t i=0;i<a.windows.size();++i){session.screen_native_types[idx][i]=a.options[i].native_type;session.screen_native_geometry[idx][i]=a.options[i].native_geometry;session.screen_sequence_windows[idx][i].settings=a.options[i].sequence;session.screen_info_windows[idx][i].link=a.options[i].info_link;session.screen_info_windows[idx][i].manual_target=a.options[i].info_target;session.screen_monitor_windows[idx][i].settings=a.options[i].monitor;session.screen_layout_windows[idx][i].settings=a.options[i].layout;session.screen_color_windows[idx][i].settings=a.options[i].color;session.screen_system_windows[idx][i].settings=a.options[i].system;session.screen_native_data[idx][i]=a.options[i].native_data;session.screen_native_data_verified[idx][i]=a.options[i].native_data_semantics_verified?1:0;session.screen_stage5_windows[idx][i].restore(a.options[i].stage5);session.screen_stage6_windows[idx][i].restore(a.options[i].stage6);session.screen_stage6_windows[idx][i].resolve_authored_pixel_references(console.agenda_media().pixel());}
      // Do not carry sheet-specific settings from an unrelated old window.
      session.screen_sheet_options[idx]={};
      // A view remembers the display mode, not the current camera or geometry.
      // Fit a fresh 3D camera against the current show; other screens retain their modes and cameras.
      StageScreenSettings stage;
      stage.enabled=a.stage_3d&&stage_preview_output_safe(session.protocol)&&
          std::find(a.windows.begin(),a.windows.end(),SessionState::WindowType::StageView)!=a.windows.end();
      stage.scenery_visible=a.stage_scenery_visible;stage.camera.wireframe=a.stage_wireframe;
      if(a.stage_camera)stage.camera=*a.stage_camera;
      else if(stage.enabled){
        const auto scene=stage_3d_scene(console,programmer.selection_kind()==ObjectKind::Fixture?programmer.selection():std::vector<int>{});
        const auto& geo=stage_geometry_for_current();
        if(stage.scenery_visible)stage_3d_fit(stage.camera,geo,scene);else stage_3d_fit(stage.camera,StageGeometry{},scene);
      }
      session.screen_stage_settings[idx]=stage;
      if(screen==session.screen_view) {
        session.windows=a.windows;session.focus_window=a.focus;session.window_pool_kind=a.pools;session.window_pool_grids=a.pool_grids;
        for(std::size_t i=0;i<a.windows.size();++i)session.restore_window_options(i,a.options[i]);
        session.set_stage_settings(stage);
        session.sheet_options={};
        for(std::size_t i=0;i<session.windows.size();++i){SheetKind kind;if(sheet_kind_of_window(static_cast<int>(session.windows[i]),kind))initialize_sheet_window(session,i,kind);}
        session.screen_sheet_options[idx]=session.sheet_options;
        session.sheet_options_window=SessionState::kNoWindow;
        window_frames=restored;window_frames_for=count;frame_screen=screen;frame_cells=session.windows;
      } else {
        screen_frames[idx]=restored;screen_frames_ready[idx]=true;screen_frame_areas[idx]=area;
      }
    }
  };
  // The working layout is distinct from user-created Views. Use the same
  // bounded, transactional arrangement codec, in a separate sidecar that
  // is never read into the operator's View Pool. Anonymous and named own
  // shows each have their own scope; a native Load always uses the source.
  using WorkingScreens=gma2port::SessionState::UserViews::ScreenSet;
  const auto working_path=[](const std::filesystem::path& views) {
    return views.empty()?std::filesystem::path{}:views.parent_path()/"working-v1.txt";
  };
  const auto capture_working=[&](){
    WorkingScreens result;
    for(int n=1;n<=6;++n)result.emplace(n,capture_view_screen(n));
    return result;
  };
  std::optional<WorkingScreens> persisted_working;
  const auto persist_working=[&](const std::filesystem::path& views,const WorkingScreens& screens){
    gma2port::SessionState::UserViews working;
    // The single reserved sidecar record's ID is the known View Button page.
    if(!working.store_view(session.active_view_page,"Working arrangement",screens))return false;
    const bool ok=persist_store(working_path(views),working);
    std::fprintf(stderr,"working-layout: save ok=%d\n",ok?1:0);
    return ok;
  };
  const auto load_working=[&](){
    persisted_working.reset();
    const auto file=working_path(view_config_path);
    if(file.empty())return;
    std::ifstream in(file);
    if(!in)return;
    gma2port::SessionState::UserViews working;
    auto r=gma2port::read_view_store(in,working,valid_window,valid_pool);
    const auto* view=working.views().size()==1?&working.views().begin()->second:nullptr;
    const bool valid=r.ok&&view&&view->id>=1&&view->id<=10&&view->screens.size()==6;
    if(valid){
      session.active_view_page=view->id;restore_view(*view);persisted_working=view->screens;
      std::fprintf(stderr,"working-layout: restored six screens\n");
    }else std::fprintf(stderr,"working-layout: unavailable; factory arrangement retained\n");
  };
  const auto autosave_working=[&](){
    // Native source is authority on every Load; Save As captures the local
    // modifications as part of the newly independent own show's profile.
    if(!console.source_show().empty()||view_config_path.empty())return;
    if(session.drag_window>=0)return;
    auto now=capture_working();
    if(!persisted_working){persisted_working=std::move(now);return;}
    if(*persisted_working!=now&&persist_working(view_config_path,now))persisted_working=std::move(now);
  };
  if(new_show||own_show)load_working();
  save_view_to_own_path=[&](const std::string& target){
    if(!gma2port::is_port_show(target))return; // do not rewrite native show
    const auto prior=view_config_path;
    view_config_path=scoped_profile(target);
    const auto working=capture_working();
    const bool views_ok=persist_views();
    const bool working_ok=persist_working(view_config_path,working);
    if(!views_ok||!working_ok)backup.profile_write_failed();
    if(!console.source_show().empty())view_config_path=prior;
    else if(working_ok)persisted_working=working;
  };
  gma2port::NativeViewImport native_profiles;
  bool native_profile_pending=false;
  unsigned native_profile_slot=0,native_page=0;
  int native_profile_scroll=0,native_grid_edit=-1;
  std::array<std::string,2> native_grid_text{};
  std::string native_grid_error;
  const auto apply_native_profile=[&](){
    using namespace gma2port;
    auto chosen=native_profiles.profiles.find(native_profile_slot);
    if(chosen==native_profiles.profiles.end()||(!chosen->second.pages.empty()&&!chosen->second.pages.count(native_page)))return;
    NativeProjectionOptions options;options.native_physical_available=bank.addressing()==ExecutorAddressing::NativePhysical;native_grid_error.clear();
    for(std::size_t i=0;i<2;++i)if(!native_grid_text[i].empty()){
      options.external_grids[i]=parse_native_grid_size(native_grid_text[i]);
      if(!options.external_grids[i]){native_grid_error="External grid: enter COLSxROWS (1..128), or blank for virtual";native_profile_pending=true;return;}
    }
    auto projected=project_native_profile(chosen->second,native_page,options);
    if(!projected.options_valid){native_grid_error=projected.diagnostics.empty()?"Invalid external grid":projected.diagnostics.front();native_profile_pending=true;return;}
    reset_working_layout();
    const auto selection_profile=console.set_selection_profile(native_profile_slot);if(!selection_profile.ok)std::fprintf(stderr,"native-selection-profile: unavailable\n");
    const auto camera_profile=console.set_camera_profile(native_profile_slot);if(!camera_profile.ok)std::fprintf(stderr,"native-camera-profile: unavailable\n");
    session.camera_store=&console.camera_pool();session.selection_pool_state=&console.selection_pool_state();
    session.user_views=std::move(projected.views);
    session.active_view_page=native_page>=1&&native_page<=10?static_cast<int>(native_page):1;
    SessionState::UserViews::View working;working.screens=std::move(projected.working);
    // A missing working display retains the factory arrangement. A display
    // explicitly present with zero widgets is restored as an empty screen,
    // not silently treated as missing and not filled with a convenience sheet.
    std::fprintf(stderr,"native-view: working displays supplied=%zu; missing displays retain factory\n",working.screens.size());
    restore_view(working);
    const auto previews=rebuild_native_view_thumbnails(session,ui,summary,browser);
    std::fprintf(stderr,"native-view: generated %zu independent thumbnails\n",previews);
    const auto scoped=scoped_profile(console.source_show());
    view_config_path=scoped.empty()?std::filesystem::path{}:scoped.parent_path()/"native-profiles"/(std::to_string(native_profile_slot)+"-"+std::to_string(native_page))/"views-v1.txt";
    // The native source remains the authority on every Load. Local modifications
    // use an isolated sidecar and are not written into the MA show.
    native_profile_pending=false;
    for(const auto& d:projected.diagnostics){std::fprintf(stderr,"native-view: %s\n",d.c_str());session.record_feedback("Native layout",d,false);}
    for(const auto& d:projected.geometry_notices){std::fprintf(stderr,"native-view: geometry notice: %s\n",d.c_str());session.record_feedback("Native geometry",d,true);}
    std::fprintf(stderr,"native-view: imported profile=%u page=%u views=%zu buttons=%zu windows=%zu warnings=%zu geometry_fallbacks=%zu\n",native_profile_slot,native_page,session.user_views.views().size(),projected.buttons,projected.windows,projected.diagnostics.size(),projected.geometry_notices.size());
    session.set_response("Imported native layout: "+std::to_string(session.user_views.views().size())+" views, "+std::to_string(projected.diagnostics.size())+" warnings"+(projected.geometry_notices.empty()?"":", "+std::to_string(projected.geometry_notices.size())+" virtual external grid(s)"),projected.diagnostics.empty());
  };
  const auto begin_native_profile=[&](const std::string& source,unsigned preferred,unsigned page,const gma2port::NativeProjectionOptions& initial_grids=gma2port::NativeProjectionOptions{}){
    using namespace gma2port;
    reset_working_layout();session.user_views.clear();view_config_path.clear();persisted_working.reset();native_profile_pending=false;native_profiles={};native_profile_slot=0;native_page=0;native_profile_scroll=0;native_grid_edit=-1;native_grid_error.clear();native_grid_text={};
    for(std::size_t i=0;i<2;++i)if(initial_grids.external_grids[i])native_grid_text[i]=std::to_string(initial_grids.external_grids[i]->columns)+"x"+std::to_string(initial_grids.external_grids[i]->rows);
    try{native_profiles=decode_native_views(gma2::read_container(source));}
    catch(const std::exception&){native_profiles.status=NativeViewImport::DecodeState::Corrupt;native_profiles.diagnostic="cannot read native container";}
    if(native_profiles.status!=NativeViewImport::DecodeState::Ok||native_profiles.profiles.empty()){
      const char* status=native_profiles.status==NativeViewImport::DecodeState::Missing?"missing":"unavailable";
      std::fprintf(stderr,"native-view: profile %s (%s)\n",status,native_profiles.diagnostic.c_str());
      session.set_response(std::string("Native layout ")+status,false);return;
    }
    if(preferred&&native_profiles.profiles.count(preferred))native_profile_slot=preferred;
    else if(native_profiles.profiles.size()==1)native_profile_slot=native_profiles.profiles.begin()->first;
    if(native_profile_slot){
      const auto& pages=native_profiles.profiles.at(native_profile_slot).pages;
      if(page&&pages.count(page)&&page<=10){native_page=page;}
      else if(pages.empty())native_page=0;
      else if(pages.size()==1&&pages.begin()->first<=10)native_page=pages.begin()->first;
      if((!preferred||preferred==native_profile_slot)&&(!page||page==native_page)&&(native_page||pages.empty())){apply_native_profile();return;}
    }
    native_profile_pending=true;
    std::fprintf(stderr,"native-view: select profile and page (%zu available)\n",native_profiles.profiles.size());
  };
  switch_show_profile=[&](){
    const auto policy=backup.take_new_profile_policy();
    if(!console.source_show().empty()){begin_native_profile(console.source_show(),0,0);return;}
    native_profile_pending=false;native_profiles={};
    view_config_path=scoped_profile(console.loaded_file());
    persisted_working.reset();
    if(!policy.has_value()){reset_working_layout();load_active_profile();load_working();return;}
    if(backup.clears_data())(void)console.select_executor_slot(0);
    if(*policy){session.user_views.clear();reset_working_layout();std::fprintf(stderr,"view-profile: reset working layouts for new show\n");}
    const auto working=capture_working();
    const bool views_ok=persist_views();
    const bool working_ok=persist_working(view_config_path,working);
    if(working_ok)persisted_working=working;
    if(!views_ok||!working_ok)backup.profile_write_failed();
  };
  if(!own_show&&!new_show)begin_native_profile(path,requested_native_profile,requested_native_page,requested_native_grids);
  const auto native_picker_rect=[&](){return gma2port::Rect{std::max(0,(win.width-620)/2),std::max(0,(win.height-420)/2),std::min(620,win.width),std::min(420,win.height)};};
  const auto picker_profile_rows=[&](){std::vector<unsigned> slots;int i=0;for(const auto& [id,p]:native_profiles.profiles){(void)p;if(i++>=native_profile_scroll&&slots.size()<8)slots.push_back(id);}return slots;};
  const auto native_picker_draw=[&](){
    if(!native_profile_pending)return;
    using namespace gma2port;
    const auto r=native_picker_rect();const auto& t=ui.theme();surface.fill_rect(r.x,r.y,r.w,r.h,t.panel_dark);surface.frame_rect(r.x,r.y,r.w,r.h,t.accent);
    surface.stroke_text_line(r.x+12,r.y+12,"Choose imported User Profile and View Button page",t.text,13);
    const auto slots=picker_profile_rows();for(std::size_t i=0;i<slots.size();++i){const int y=r.y+40+static_cast<int>(i)*29;surface.fill_rect(r.x+12,y,r.w/2-18,25,slots[i]==native_profile_slot?t.accent_dark:t.well);std::string text=std::to_string(slots[i])+"  "+native_profiles.profiles.at(slots[i]).name;while(!text.empty()&&stroke_text_width(text,11)>r.w/2-28)text.pop_back();surface.stroke_text_line(r.x+17,y+6,text,t.text,11);}
    if(native_profile_slot){const auto& pages=native_profiles.profiles.at(native_profile_slot).pages;surface.stroke_text_line(r.x+r.w/2+10,r.y+40,"View Button page",t.text,11);for(unsigned p=1;p<=10;++p){if(!pages.count(p))continue;int x=r.x+r.w/2+10+static_cast<int>((p-1)%5)*49,y=r.y+66+static_cast<int>((p-1)/5)*33;surface.fill_rect(x,y,44,28,p==native_page?t.accent_dark:t.well);surface.stroke_text_line(x+7,y+8,std::to_string(p),t.text,11);}}
    if(native_profile_slot){const auto mins=native_external_minimums(native_profiles.profiles.at(native_profile_slot));
      for(int i=0;i<2;++i){const int y=r.y+150+i*54,x=r.x+r.w/2+10;surface.stroke_text_line(x,y,"Extern "+std::to_string(i+1)+" original grid (optional)",t.text,10);
        const Rect field{x,y+15,r.w/2-24,28};surface.fill_rect(field.x,field.y,field.w,field.h,t.well);surface.frame_rect(field.x,field.y,field.w,field.h,native_grid_edit==i?t.accent:t.frame);
        const auto text=native_grid_text[i].empty()?"Auto virtual "+std::to_string(mins[i].columns)+"x"+std::to_string(mins[i].rows):native_grid_text[i];surface.stroke_text_line(field.x+5,field.y+8,text,native_grid_text[i].empty()?t.text_dim:t.text,11);
      }
      surface.stroke_text_line(r.x+r.w/2+10,r.y+263,"Cols x rows if known; blank = virtual",t.text_dim,10);
    }
    if(!native_grid_error.empty()){auto err=native_grid_error;while(!err.empty()&&stroke_text_width(err,10)>r.w-30)err.pop_back();surface.stroke_text_line(r.x+15,r.y+r.h-99,err,t.warn,10);}
    surface.stroke_text_line(r.x+15,r.y+r.h-77,"External raw cells retained; virtual canvas if original grid is unknown.",t.text_dim,10);
    surface.fill_rect(r.x+12,r.y+r.h-52,105,34,t.well);surface.stroke_text_line(r.x+22,r.y+r.h-41,"Skip layout",t.text,11);
    surface.fill_rect(r.x+r.w-126,r.y+r.h-52,114,34,t.accent_dark);surface.stroke_text_line(r.x+r.w-107,r.y+r.h-41,"Import",t.text,11);
  };
  const auto native_picker_click=[&](unsigned button,int x,int y){
    using namespace gma2port;const auto r=native_picker_rect();
    if(button==Button4){native_profile_scroll=std::max(0,native_profile_scroll-1);return;}
    if(button==Button5){native_profile_scroll=std::min(std::max(0,static_cast<int>(native_profiles.profiles.size())-8),native_profile_scroll+1);return;}
    if(button!=Button1)return;
    if(native_profile_slot)for(int i=0;i<2;++i)if(Rect{r.x+r.w/2+10,r.y+165+i*54,r.w/2-24,28}.contains(x,y)){native_grid_edit=i;native_grid_error.clear();return;}
    native_grid_edit=-1;
    if(Rect{r.x+12,r.y+r.h-52,105,34}.contains(x,y)){native_profile_pending=false;session.set_response("Native layout skipped; factory workspace",true);std::fprintf(stderr,"native-view: layout skipped\n");return;}
    if(Rect{r.x+r.w-126,r.y+r.h-52,114,34}.contains(x,y)){apply_native_profile();return;}
    const auto slots=picker_profile_rows();for(std::size_t i=0;i<slots.size();++i)if(Rect{r.x+12,r.y+40+static_cast<int>(i)*29,r.w/2-18,25}.contains(x,y)){native_profile_slot=slots[i];native_page=0;const auto& pages=native_profiles.profiles.at(native_profile_slot).pages;if(pages.size()==1&&pages.begin()->first<=10)native_page=pages.begin()->first;return;}
    if(native_profile_slot)for(unsigned p=1;p<=10;++p)if(native_profiles.profiles.at(native_profile_slot).pages.count(p)&&Rect{r.x+r.w/2+10+static_cast<int>((p-1)%5)*49,r.y+66+static_cast<int>((p-1)/5)*33,44,28}.contains(x,y)){native_page=p;return;}
  };
  const auto apply_store_view = [&]() {
    using namespace gma2port;
    if(session.rename_view_id){
      if(!session.user_views.rename_view(session.rename_view_id,session.store_view_name)){
        session.store_view_notice="Enter a valid view name";return;
      }
      session.set_response("View renamed",true);
      std::fprintf(stderr,"view-button: renamed id=%d\n",session.rename_view_id);
    } else {
      SessionState::UserViews::ScreenSet set;
      for(int n=1;n<=6;++n)if(session.store_view_screens[n-1])set.emplace(n,capture_view_screen(n));
      auto id=session.user_views.store_button(session.store_view_screen,session.store_view_slot,session.store_view_name,
          std::move(set),session.store_view_replace);
      if(!id){session.store_view_notice="Select screen(s) and a valid name";return;}
      if(session.pending_view_thumbnail)session.user_views.set_thumbnail(*id,*session.pending_view_thumbnail);
      session.set_response("Stored view "+std::to_string(*id),true);
      session.record_feedback("Store View "+std::to_string(*id),"Screen "+std::to_string(session.store_view_screen)+" V"+std::to_string(session.store_view_slot)+": "+session.store_view_name,true);
      std::fprintf(stderr,"view-button: stored screen=%d slot=%d id=%d\n",session.store_view_screen,session.store_view_slot,*id);
    }
    if(!persist_views())session.set_response("View changed in memory; could not save user profile",false);
    session.store_view_dialog=false;session.rename_view_id=0;session.store_view_notice.clear();line.clear();
  };

  const auto submit_command = [&]() {
    const std::string submitted = line.text();
    if (submitted.empty())
      return;
    line.submit(submitted);
    const auto keyword=gma2port::default_object_keyword(submitted);
    if(keyword==gma2port::ObjectKind::Fixture || keyword==gma2port::ObjectKind::Channel){
      session.default_keyword=keyword;
      const std::string msg=keyword==gma2port::ObjectKind::Fixture?"Default keyword Fixture":"Default keyword Channel";
      session.set_response(msg,true);session.record_feedback(submitted,msg,true);
      std::fprintf(stderr,"cmd: \"%s\" -> ok=1 %s\n",submitted.c_str(),msg.c_str());
      return;
    }
    auto parsed = gma2port::parse_command(submitted, summary.attribute_names,session.default_keyword);
    if(session.pending_preset_scope!=gma2port::PresetScope::Legacy){
      if(parsed.kind==gma2port::CommandKind::Store&&parsed.container.kind==gma2port::ObjectKind::Preset)
        parsed.preset_scope=session.pending_preset_scope;
      session.pending_preset_scope=gma2port::PresetScope::Legacy;
    }
    auto applied = gma2port::dispatch_command(parsed, session, console, programmer);
    if (applied.ok && (parsed.kind == gma2port::CommandKind::Load ||
                       parsed.kind == gma2port::CommandKind::Save))
      backup.set_current_path(parsed.path);
    apply_session_command(parsed, submitted, applied);
    response_text = applied.message;
    session.set_response(response_text, applied.ok);
    session.record_feedback(submitted,applied.message,applied.ok);
    std::fprintf(stderr, "cmd: \"%s\" -> ok=%d %s\n", submitted.c_str(),
                 applied.ok ? 1 : 0, applied.message.c_str());
  };

  // Redraws the whole frame. Every state change funnels through here so the
  // window can never show rows that disagree with the browser's selection.
  std::string numbered_notice,last_numbered_response;
  double numbered_notice_until=0;
  const auto stage6_path_rect=[&](){const auto area=gma2port::ConsolePanel::workspace_rect(win.width,win.height,ui.theme());const int w=std::min(560,std::max(80,area.w-16));const int h=112;return gma2port::Rect{area.x+(area.w-w)/2,area.y+(area.h-h)/2,w,h};};
  const auto submit_stage6_path=[&](){
      using K=Stage6PathModal::Kind;if(!stage6_path||stage6_path->host!=active_physical)return;
      const auto request=*stage6_path;bool ok=false;std::string message;
      if(request.kind==K::Image){auto r=console.stage6().auxiliary.images.import_file(request.slot,std::filesystem::path(request.value));ok=r.ok;message=r.message;std::fprintf(stderr,"image-pool: import slot=%u ok=%d\n",request.slot,ok?1:0);}
      else if(request.kind==K::Plugin){auto r=console.stage6().auxiliary.plugins.import_file(request.slot,std::filesystem::path(request.value));ok=r.ok;message=r.message;std::fprintf(stderr,"plugin-pool: import slot=%u ok=%d\n",request.slot,ok?1:0);}
      else{auto r=stage6_pcm.open(std::filesystem::path(request.value),console.stage6().sound);ok=r.ok;message=r.message;std::fprintf(stderr,"sound-input: import ok=%d\n",ok?1:0);}
      session.set_response(message,ok);if(ok)stage6_path.reset();
  };
  const auto redraw = [&]() {
    {
      auto& model=console.stage6();session.device_store=&model.devices;session.sound_input=&model.sound;session.plugin_store=&model.auxiliary.plugins;
      session.agenda_store=&model.agenda_media.agenda();session.agenda_clock=current_agenda_clock();session.media_hub=&model.agenda_media.frames();session.media_now_ms=static_cast<std::int64_t>(now_seconds()*1000.);
      session.pixel_mapper_store=&model.agenda_media.pixel();session.image_store=&model.auxiliary.images;session.channel_page_store=&model.channel_pages;
      session.group_master_store=&model.group_masters;session.special_master_inventory=&model.special_masters;session.native_master_assignments=&model.native_masters;
      session.rdm_context={};
      if(programmer.selection_kind()==gma2port::ObjectKind::Fixture){
        std::optional<std::string> type;bool same=true;
        for(const int id:programmer.selection())if(const auto* entry=console.patch().find(id)){
          session.rdm_context.selected_fixtures.push_back(id);
          if(entry->channel_id>0&&entry->channel_id<=static_cast<unsigned>(std::numeric_limits<int>::max())&&entry->authored_channel_id)session.rdm_context.selected_channels.push_back(static_cast<int>(entry->channel_id));
          const auto name=console.patch().type_of(id);if(!type)type=name;else if(*type!=name)same=false;
        }
        if(same&&type&&!type->empty())session.rdm_context.current_fixture_type=type;
      }
    }
    if(line.empty()&&!session.preset_scope_open)session.pending_preset_scope=gma2port::PresetScope::Legacy;
    refresh_show_if_loaded();
    // Shared show-owned pools remain authoritative; per-host windows keep only
    // their presentation and transient editor state.
    session.selection_pools=&console.selection_pools();session.selection_pool_state=&console.selection_pool_state();
    session.camera_store=&console.camera_pool();session.form_store=&console.form_pool();session.timecode_store=&console.timecode_store();
    {
      using namespace gma2port;
      SelectionPoolWindowContext ctx;
      const auto& names=console.selection_attribute_names();const auto& indices=console.selection_attribute_indices();
      std::map<std::string,std::optional<std::uint32_t>> vocabulary;
      bool complete=!names.empty()&&names.size()==indices.size();
      for(std::size_t i=0;i<names.size();++i){
        std::optional<std::uint32_t> id;if(i<indices.size()&&indices[i]!=0xffffffffu)id=indices[i];else complete=false;
        if(names[i].empty()||!vocabulary.emplace(names[i],id).second)complete=false;
      }
      if(names.empty()&&console.source_show().empty()){
        complete=true;
        for(const auto& e:console.patch().entries()){
          const auto* profile=find_profile(console.patch().type_of(e.fixture));
          if(!profile){complete=false;continue;}
          for(const auto& slot:profile->slots)if(!slot.name.empty())vocabulary.try_emplace(slot.name,std::nullopt);
          if(profile->virtual_dimmer)vocabulary.try_emplace("dim",std::nullopt);
        }
      }
      // Feature captions are the same bounded presentation grouping used by
      // the port's fixture sheet, not a reconstruction of native feature IDs.
      auto attribute_key=[](std::string value){for(char& c:value)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));return value;};
      std::map<std::string,std::pair<std::string,std::string>> declared;
      std::set<std::string> ambiguous;
      for(const auto& e:console.patch().entries())if(const auto* profile=find_profile(console.patch().type_of(e.fixture)))for(const auto& slot:profile->slots){
        if(slot.semantics.feature.empty()||slot.semantics.preset.empty())continue;
        auto value=std::pair{slot.semantics.preset,slot.semantics.feature};
        const auto key=attribute_key(slot.name);
        auto [it,inserted]=declared.emplace(key,value);if(!inserted&&it->second!=value)ambiguous.insert(key);
      }
      for(const auto&[name,id]:vocabulary){
        const auto key=attribute_key(name);
        auto feature=feature_of_attribute(name);if(feature.empty())feature="Other";std::string preset="Attributes";
        if(key=="DIM"||key=="DIMMER"){feature="Dimmer";preset="Dimmer";}
        else if(feature=="MixColor"||feature=="Color1")preset="Color";
        else if(feature=="Gob01"||feature=="Gob02"||feature=="Gob03")preset="Gobo";
        else if(feature=="Position")preset="Position";
        else if(feature=="Focus"||feature=="Zoom")preset="Focus";
        else if(feature=="Beam"||feature=="Shutter")preset="Beam";
        if(auto it=declared.find(key);it!=declared.end()&&!ambiguous.count(key)){preset=it->second.first;feature=it->second.second;}
        ctx.attributes.push_back({preset,feature,name,id});
      }
      ctx.complete_attribute_catalog=complete;
      if(programmer.selection_kind()==ObjectKind::Fixture)ctx.selected_fixtures=programmer.selection();
      ctx.mask_capabilities=std::set<MaskPredicate>{MaskPredicate{},MaskPredicate::Active,MaskPredicate::InProgrammer,MaskPredicate::Selected,MaskPredicate::SavedSelection,MaskPredicate::SavedAttributes,MaskPredicate::DmxTested,MaskPredicate::CurrentPresetType};
      if(console.source_show().empty())ctx.mask_capabilities->insert(MaskPredicate::UsedSelectedSequence);
      const auto access_ready=console.programming_access_readiness();ctx.world_routes_enforced=access_ready.fixture_world;ctx.world_attribute_routes_enforced=access_ready.attribute_world;ctx.matricks_routes_enforced=access_ready.matricks;
      session.selection_pool_context=std::move(ctx);
    }
    if(auto saved=backup.take_saved_path();saved&&save_view_to_own_path)save_view_to_own_path(*saved);
    if (console.source_show().empty() && !backup.current_path().empty() &&
        summary.file != backup.current_path()) {
      summary.file = backup.current_path();
      summary.show_name = std::filesystem::path(summary.file).stem().string();
    }

    if (std::find(session.windows.begin(), session.windows.end(), gma2port::SessionState::WindowType::ChannelSheet) != session.windows.end())
      gma2port::refresh_channel_rows(session, summary, false);
    // The drawn grand master must be the Console's master, whichever key moved it: a
    // typed `Black` changes `Console::master` without touching `session.grand_master`,
    // so the panel showed 100% over a blackout and the next B.O. click re-zeroed it.
    session.grand_master = static_cast<int>(console.master() * 100.0 + 0.5);
    browser.ensure_visible(ui.browser_rows(win.width, win.height));
    // Keep the frames in step with the visible window count. A new window, a `Window n DMX` or a
    // deleted one changes the count, and the default layout is a grid over that count.
    {
      const auto previous_area=working_area();
      ui.set_workspace_screen(session.public_screen_number());
      ui.set_extern_playback_bank(session.external_playback_bank());ui.set_open_numbered_mask(open_mask);
      ui.set_attribute_context(!console.patch().entries().empty()||!programmer.selection().empty()||console.effects().size()!=0);
      ui.set_command_wing_open(session.command_wing_open);
      ui.set_command_overlay_placement(session.command_overlay_placement);
      const std::size_t shown_now = visible_window_count(session);
      const auto area=working_area();
      if(frame_screen==session.screen_view)for(std::size_t i=0;i<session.windows.size();++i)if(frame_cells[i]!=session.windows[i]){session.window_pool_grids[i]={};if(session.windows[i]==gma2port::SessionState::WindowType::Empty)session.reset_window_aux(i);}
      if(frame_screen!=session.screen_view) {
        const auto old=static_cast<std::size_t>(frame_screen);
        screen_frames[old]=window_frames;
        screen_frame_areas[old]=previous_area;
        screen_frames_ready[old]=true;
        frame_screen=session.screen_view;
        const auto next=static_cast<std::size_t>(frame_screen);
        if(screen_frames_ready[next]) {
          window_frames=screen_frames[next];
          window_frames.recontain(screen_frame_areas[next],area);
        } else {
          window_frames.reset(area.x,area.y,area.w,area.h,shown_now);
        }
        window_frames_for=window_frames.size();
        frame_cells=session.windows;
        new_frame_anchor.reset();
      }
      if(shown_now!=window_frames_for) {
        using namespace gma2port;
        WindowLayout next;next.reset(area.x,area.y,area.w,area.h,shown_now);
        std::size_t old_slot=0,new_slot=0,new_index=SessionState::kNoWindow;
        bool viable=window_frames_for>0;
        for(std::size_t i=0;i<SessionState::kWindowCells;++i){
          const bool had=frame_cells[i]!=SessionState::WindowType::Empty,has=session.windows[i]!=SessionState::WindowType::Empty;
          if(had&&has&&old_slot<window_frames.size()){if(window_frames.frame_exact(old_slot))next.set_frame_exact(new_slot,window_frames.frame(old_slot).rect(),area);else next.set_frame(new_slot,window_frames.frame(old_slot).rect(),area);}
          if(!had&&has){if(new_index!=SessionState::kNoWindow)viable=false;new_index=new_slot;}
          if(had)++old_slot;
          if(has)++new_slot;
        }
        if(new_index!=SessionState::kNoWindow){
          if(!new_frame_anchor)viable=false;
          else if(viable){
            const auto [px,py]=*new_frame_anchor;
            const auto q=empty_window_region(window_frames,area,px,py,120,105);
            if(q.empty())viable=false;else next.set_frame(new_index,q,area);
          }
        }
        // Existing geometry survives removals and creation in a real free
        // rectangle. Tiny gaps retile instead of creating clipped dead panes.
        if(!viable)next.reset(area.x,area.y,area.w,area.h,shown_now);
        window_frames=next;
        window_frames_for=shown_now;
      }
      frame_cells=session.windows;new_frame_anchor.reset();
    }
    const auto selected_slot=console.selected_executor_slot();
    session.selected_executor=selected_slot?static_cast<int>(*selected_slot):gma2port::SessionState::kNoExecutor;
    autosave_working();
    const auto active_paint_start=gma2port::SystemSteadyClock::now();
    draw_console_layout(surface, ui, summary, browser, session, line.text(),
                        session.focus_window, session.active_attribute_tab,
                       // Multi Control replaces the three separate Tools bars, INCLUDING Layer
                       // Control, with its own expanding bar (manual key_of_sheet_options_tools);
                       // passing layer_control alone left the top strip alongside Multi Control.
                       session.active_value_layer, &window_frames,
                       session.layer_control && !session.multi_control);
    // Numbered playback screens have no command strip in the measured
    // layout. Keep a refused operation visible there, without inserting a
    // permanent extra row or painting anything in a clean workspace.
    const std::string current_response=session.response?session.response:"";
    if(current_response!=last_numbered_response){
      last_numbered_response=current_response;
      if(ui.theme().numbered_playback()&&!overlay_visible()&&!session.response_ok&&!current_response.empty()){
        numbered_notice=current_response;numbered_notice_until=now_seconds()+3.;
      }else numbered_notice_until=0;
    }
    if(!ui.theme().numbered_playback()||overlay_visible())numbered_notice_until=0;
    if(numbered_notice_until>now_seconds()&&!numbered_notice.empty()){
      const auto area=gma2port::Workspace::numbered_strip_rect(win.width,win.height,ui.theme());
      const int h=22,w=std::min(area.w-8,600),x=area.x+4,y=area.y+4;
      if(w>12){auto message=numbered_notice;while(!message.empty()&&gma2port::stroke_text_width(message,11)>w-8)message.pop_back();surface.fill_rect(x,y,w,h,0x231A13);surface.frame_rect(x,y,w,h,ui.theme().warn);surface.stroke_text_line(x+4,y+5,message,ui.theme().text,11);}
    }
    if(stage6_path&&stage6_path->host==active_physical){
      using K=Stage6PathModal::Kind;const auto r=stage6_path_rect();const auto& t=ui.theme();
      surface.fill_rect(r.x,r.y,r.w,r.h,t.panel_dark);surface.frame_rect(r.x,r.y,r.w,r.h,t.accent);
      const char* title=stage6_path->kind==K::Image?"Import local PNG":stage6_path->kind==K::Plugin?"Import inert local Lua file":"Choose local PCM WAV";
      surface.fill_rect(r.x+1,r.y+1,r.w-2,24,0x1515A0);surface.stroke_text_line(r.x+7,r.y+6,title,t.text,12);
      surface.stroke_text_line(r.x+7,r.y+32,"Enter local file path; no network or automatic execution",t.text_dim,10);
      surface.fill_rect(r.x+6,r.y+49,r.w-12,24,t.well);surface.frame_rect(r.x+6,r.y+49,r.w-12,24,t.accent);
      auto path=stage6_path->value;while(!path.empty()&&gma2port::stroke_text_width(path,11)>r.w-20)path.erase(path.begin());
      surface.stroke_text_line(r.x+10,r.y+55,path,stage6_path->select_all?t.accent:t.text,11);
      surface.stroke_text_line(r.x+8,r.y+85,"Return: Open   Esc: Cancel",t.text,11);
    }
    backup.draw(surface, ui.theme());
    native_picker_draw();
    present(win, surface);
    diagnostics.record_timing(static_cast<gma2port::SystemTimingLane>(active_physical),
        std::chrono::duration<double,std::milli>(gma2port::SystemSteadyClock::now()-active_paint_start).count());
    // A background screen sees the shared live programmer/cues/DMX, but not
    // the foreground's pending modal. Copy once for the other visible clients;
    // restoring/rendering a snapshot cannot change the active screen or focus.
    if((open_mask&~(1u<<active_physical))!=0){
      // Warm source geometry once in the authoritative cache if an inactive
      // Stage needs it; passive copies must not decode the native show every
      // frame. Layout/selection mutations remain with the active session.
      for(int n=1;n<=6;++n)if(n!=active_physical&&(open_mask&(1u<<n))){const auto idx=static_cast<std::size_t>(gma2port::SessionState::view_for_public_screen(n));const auto& cells=session.view_windows[idx];if(std::find(cells.begin(),cells.end(),gma2port::SessionState::WindowType::StageView)!=cells.end()){(void)session.stage_preview.cached_geometry(summary.file,console.load_revision());break;}}
      auto copy=std::make_unique<gma2port::SessionState>(session);
      copy->view=gma2port::SessionState::View::Cues;copy->dialog=gma2port::DialogKind::Closed;
      copy->sheet_options_window=gma2port::SessionState::kNoWindow;copy->edit_fixture=-1;copy->edit_row=-1;copy->edit_window=gma2port::SessionState::kNoWindow;copy->basic_window_menu_open=false;copy->store_view_dialog=false;copy->fixture_wizard_open=false;copy->attribute_calculator_open=false;copy->color_picker_open=false;copy->pool_edit_row=-1;copy->pool_options_type=-1;copy->preset_scope_open=false;copy->sel_row=-1;copy->sel_column=-1;copy->sel_window=gma2port::SessionState::kNoWindow;copy->assign_executor=copy->editor_executor=copy->executor_editor=gma2port::SessionState::kNoExecutor;
      for(int n=1;n<=6;++n){
        if(n==active_physical||!(open_mask&(1u<<n)))continue;
        auto& dst=parked_windows[static_cast<std::size_t>(n)];if(!dst.win)continue;
        auto& ps=parked_surfaces[static_cast<std::size_t>(n)];if(!ps||ps->width()!=dst.width||ps->height()!=dst.height)ps.emplace(dst.width,dst.height);
        const auto sv=gma2port::SessionState::view_for_public_screen(n);gma2port::switch_screen_view(*copy,sv);copy->command_wing_open=screen_wings[static_cast<std::size_t>(n)];
        copy->command_overlay_placement=screen_overlay_placements[static_cast<std::size_t>(n)];
        copy->pressed_console_key=gma2port::SessionState::kNoConsoleKey; // own host only
        if(std::find(copy->windows.begin(),copy->windows.end(),gma2port::SessionState::WindowType::ChannelSheet)!=copy->windows.end())gma2port::refresh_channel_rows(*copy,summary,false);
        gma2port::Ui render_ui(ui.theme());render_ui.set_workspace_screen(n);render_ui.set_extern_playback_bank(copy->external_playback_bank());render_ui.set_open_numbered_mask(open_mask);
        const auto idx=static_cast<std::size_t>(sv);auto area=area_for(n);gma2port::WindowLayout layout;
        if(screen_frames_ready[idx]){layout=screen_frames[idx];layout.recontain(screen_frame_areas[idx],area);}else layout.reset(area.x,area.y,area.w,area.h,gma2port::visible_window_count(*copy));
        const auto paint_start=gma2port::SystemSteadyClock::now();
        gma2port::draw_console_layout(*ps,render_ui,summary,browser,*copy,line.text(),copy->focus_window,copy->active_attribute_tab,copy->active_value_layer,&layout,copy->layer_control&&!copy->multi_control);present(dst,*ps);
        diagnostics.record_timing(static_cast<gma2port::SystemTimingLane>(n),std::chrono::duration<double,std::milli>(gma2port::SystemSteadyClock::now()-paint_start).count());
      }
    }
    // State trace on stderr: navigation and command effects can be checked from
    // outside the process instead of inferred from pixels.
    //
    // `shown` is what the response line actually paints, which is NOT the programmer's
    // last message: after a mouse-completed Delete the success text goes into
    // session.response while the programmer still holds "needs the console". Tracing only
    // programmer.last_message made a working delete look like a window that lies.
    std::fprintf(stderr,
                 "state: sel=%zu scroll=%zu rows=%zu cmd=\"%s\" prog=%zu msg=%s "
                 "shown=%s shown_ok=%d\n",
                 browser.selection(), browser.scroll(), browser.rows().size(),
                 line.text().c_str(), programmer.value_count(),
                 programmer.last_message().c_str(),
                 session.response != nullptr ? session.response : "",
                 session.response_ok ? 1 : 0);
  };

  // Stage5 panes share the real object models; this is only their pointer
  // dispatch. No synthetic command state or separate playback engine.
  struct SelectionCopyPending {gma2port::SelectionObjectKind kind;unsigned slot,profile;gma2port::PendingVerb verb;int host;};
  std::optional<SelectionCopyPending> selection_copy_pending;
  const auto stage5_selection_action=[&](gma2port::SelectionWindowAction result){
    using namespace gma2port;
    if(!result.central_action||!result.kind){
      if(!result.message.empty())session.set_response(result.message,result.ok);
      if(result.ok&&!line.empty())line.clear();
      return;
    }
    const char* object=*result.kind==SelectionObjectKind::Filter?"Filter":*result.kind==SelectionObjectKind::Mask?"Mask":*result.kind==SelectionObjectKind::World?"World":"MAtricks";
    std::string command;const auto slot=std::to_string(result.slot);const auto profile=console.selection_pool_state().profile;
    switch(result.pending){
    case PendingVerb{}:command=std::string(object)+" "+slot;break;
    case PendingVerb::Select:command=std::string("Select ")+object+" "+slot;break;
    case PendingVerb::Store:command=std::string("Store ")+object+" "+slot;break;
    case PendingVerb::Delete:command=std::string("Delete ")+object+" "+slot;break;
    case PendingVerb::Copy:case PendingVerb::Move:{
      if(!selection_copy_pending||selection_copy_pending->kind!=*result.kind||selection_copy_pending->profile!=profile||selection_copy_pending->verb!=result.pending||selection_copy_pending->host!=active_physical){
        const auto cards=selection_pool_cards(console.selection_pools(),console.selection_pool_state(),*result.kind);
        if(std::none_of(cards.begin(),cards.end(),[&](const auto& c){return c.slot==result.slot;})){session.set_response("Selection pool source is empty",false);selection_copy_pending.reset();return;}
        selection_copy_pending=SelectionCopyPending{*result.kind,result.slot,profile,result.pending,active_physical};
        session.set_response(std::string("Choose destination ")+object,true);return;
      }
      command=std::string(result.pending==PendingVerb::Copy?"Copy ":"Move ")+object+" "+std::to_string(selection_copy_pending->slot)+" At "+object+" "+slot;selection_copy_pending.reset();break;
    }
    default:session.set_response("Requested selection pool operation unavailable",false);line.clear();return;
    }
    const auto parsed=parse_command(command,summary.attribute_names);auto applied=dispatch_command(parsed,session,console,programmer);apply_session_command(parsed,command,applied);line.clear();
    session.record_feedback(command,applied.message,applied.ok);session.set_response(applied.message,applied.ok);
  };
  const auto stage5_pointer=[&](std::size_t cell, gma2port::Rect frame,int mx,int my,int mouse)->bool {
    using namespace gma2port;using W=SessionState::WindowType;
    if(cell>=session.windows.size())return false;
    const auto wt=session.windows[cell];auto& state=session.stage5_windows[cell];
    const Rect body{frame.x,frame.y+18,frame.w,std::max(0,frame.h-18)};
    const auto host=ConsolePanel::workspace_rect(win.width,win.height,ui.theme());
    const auto shape=session.pool_grid_for(cell);const auto verb=pending_verb_from_word(line.text());
    if(selection_copy_pending&&(verb!=selection_copy_pending->verb||selection_copy_pending->host!=active_physical))selection_copy_pending.reset();
    if(auto kind=selection_kind_of(wt);kind&&selection_editor_active(session)==cell){
      auto result=selection_pool_window_click(console.selection_pools(),console.selection_pool_state(),state.selection,*kind,body,host,mx,my,mouse,verb,session.selection_pool_context,shape);
      stage5_selection_action(result);redraw();return true;
    }
    if(wt==W::StageView){
      const auto a=stage_camera_link_anchor(body);
      if(state.camera_menu.open||(!a.empty()&&a.contains(mx,my)&&mouse==Button1)){
        if(!state.camera_menu.open){state.camera_menu.open=true;state.camera_menu.scroll=0;session.focus_window=cell;redraw();return true;}
        const auto previous=state.camera_link.fixed_slot;
        auto action=camera_link_menu_click(console.camera_pool(),state.camera_link,state.camera_menu,body,a,mx,my,mouse);
        if(action.ok&&state.camera_link.fixed_slot!=previous)state.clear_camera_inspection();
        if(action.consumed){session.focus_window=cell;if(!action.message.empty())session.set_response(action.message,action.ok);std::fprintf(stderr,"camera-link: cell=%zu fixed=%d ok=%d\n",cell,state.camera_link.fixed_slot,action.ok?1:0);redraw();return true;}
      }
      return false;
    }
    const bool own_full=stage5_full_frame(wt);
    if(!own_full&&!is_stage5_grid_pool(wt)&&!selection_kind_of(wt)&&!timecode_kind_of(wt))return false;
    const auto area=own_full?frame:body;
    if(!area.contains(mx,my))return false;
    if(mouse==Button1&&window_frames.corner_at(mx,my,12)>=0&&!own_full)return false;
    if(mouse==Button1&&!line.empty()&&verb==PendingVerb{}&&wt!=W::Help&&wt!=W::Smart){session.set_response("Finish or clear pending command before using this window",false);redraw();return true;}
    session.focus_window=cell;bool consumed=false,ok=true,keep=false;std::string message;
    if(wt==W::PagesExec){
      const auto r=page_window_click(body,shape,PageWindowKind::Exec,state.page,make_page_window_context(session),mx,my,mouse,verb);
      if(r.page){
        set_desk_page(session,Command::PageTarget::Both,*r.page);
      }
      consumed=r.consumed;ok=r.ok;message=r.message;
      std::fprintf(stderr,"page-pool: cell=%zu ok=%d page=%zu\n",cell,ok?1:0,session.fader_page+1);
    }else if(wt==W::Universes){
      const auto r=universe_window_click(body,shape,state.universe,make_universe_window_context(session),mx,my,mouse,verb);
      if(r.selected_universe){
        session.universe=*r.selected_universe;
      }
      consumed=r.consumed;ok=r.ok;message=r.message;std::fprintf(stderr,"universe-pool: cell=%zu ok=%d universe=%d\n",cell,ok?1:0,static_cast<int>(session.universe));
    }else if(wt==W::Smart){
      const auto pending=line.empty()?SmartPending{}:verb==PendingVerb::Store?SmartPending::Store:SmartPending::Other;
      const auto r=smart_window_click(console,programmer,state.smart,frame,session.active_attribute_tab,mx,my,mouse,pending);
      consumed=r.consumed;ok=r.ok;message=r.message;keep=!line.empty();
      if(r.delete_window){session.windows[cell]=W::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;}
      if(consumed)std::fprintf(stderr,"smart-window: cell=%zu ok=%d\n",cell,ok?1:0);
    }else if(wt==W::Help){
      const auto r=help_window_click(state.help,frame,mx,my,mouse);consumed=r.consumed;ok=r.ok;message=r.message;keep=true;
      if(consumed)std::fprintf(stderr,"help-window: cell=%zu topic=%s ok=%d\n",cell,state.help.settings.topic.c_str(),ok?1:0);
    }else if(wt==W::CameraPool){
      std::optional<StageCamera> pose;
      if(session.stage_preview.enabled){for(std::size_t i=0;i<session.windows.size();++i)if(session.windows[i]==W::StageView){pose=stage_window_camera(session,i);break;}}
      const auto r=camera_pool_click(console.camera_pool(),state.camera_pool,body,shape,mx,my,mouse,verb,pose);
      consumed=r.consumed;ok=r.ok;keep=r.keep_pending;message=r.message;
      std::fprintf(stderr,"camera-pool: cell=%zu ok=%d selected=%d\n",cell,ok?1:0,console.camera_pool().selected());
    }else if(wt==W::FormPool){
      const auto r=form_pool_click(console.form_pool(),state.form_pool,body,shape,mx,my,mouse,verb);
      consumed=r.consumed;ok=r.ok;keep=r.keep_pending;message=r.message;
      if(r.apply_slot&&r.ok){const int effect=console.selected_effect();if(effect>0){const auto apply=console.apply_form_to_effect(effect,r.apply_slot);ok=apply.ok;message=apply.message;}else message="Form selected; select an actual local Effect to apply its curve";}
      std::fprintf(stderr,"form-pool: cell=%zu ok=%d selected=%d apply=%d effect=%d\n",cell,ok?1:0,console.form_pool().selected(),r.apply_slot,console.selected_effect());
    }else if(auto kind=selection_kind_of(wt)){
      auto result=selection_pool_window_click(console.selection_pools(),console.selection_pool_state(),state.selection,*kind,body,host,mx,my,mouse,verb,session.selection_pool_context,shape);
      if(result.consumed){stage5_selection_action(result);if(result.ok&&*kind==SelectionWindowKind::MaskPool&&(verb==PendingVerb{}||verb==PendingVerb::Select)&&state.selection.editor==SelectionEditor::Closed&&mouse==Button1)session.mask_filter_name.clear();std::fprintf(stderr,"selection-pool: cell=%zu kind=%d ok=%d\n",cell,static_cast<int>(*kind),session.response_ok?1:0);redraw();return true;}
    }else if(auto kind=timecode_kind_of(wt)){
      const auto r=timecode_window_click(console.timecode_store(),state.timecode,body,shape,*kind,mx,my,mouse,verb);
      consumed=r.consumed;ok=r.ok;keep=r.keep_pending;message=r.message;
      std::fprintf(stderr,"timecode-window: cell=%zu kind=%d ok=%d selected=%u\n",cell,static_cast<int>(*kind),ok?1:0,console.timecode_store().selected());
    }
    if(consumed){if(!message.empty())session.set_response(message,ok);if(!keep&&mouse==Button1)line.clear();redraw();return true;}
    // Smart and Help own their full title geometry; title drag uses the same
    // WindowLayout frame, rather than a click falling through a hidden sheet.
    if(own_full&&mouse==Button1){
      const auto title=wt==W::Help?help_window_layout(frame,state.help).title:smart_window_layout(frame,smart_window_model(console,programmer,state.smart.settings,session.active_attribute_tab),state.smart).title;
      const int corner=window_frames.corner_at(mx,my,12);if(corner>=0||title.contains(mx,my)){
        if(corner<0&&verb==PendingVerb::Delete){session.windows[cell]=W::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;line.clear();session.set_response("Deleted window only",true);redraw();return true;}
        const auto slot=visible_slot_of(session,cell);session.drag_window=static_cast<int>(slot);session.drag_mode=corner>=0?gma2port::DragMode::Resize:gma2port::DragMode::Move;session.drag_press_x=mx;session.drag_press_y=my;redraw();return true;
      }
    }
    return false;
  };
  const auto apply_timer_grid_action=[&](std::size_t cell,gma2port::TimerGridAction action){
    if(!action.consumed||cell>=session.windows.size())return;
    auto& timer=session.stage6_windows[cell].timer;bool ok=action.ok;auto message=action.message;
    if(ok&&!action.command.empty()){const auto parsed=gma2port::parse_command(action.command,summary.attribute_names,session.default_keyword);auto r=gma2port::dispatch_command(parsed,session,console,programmer);apply_session_command(parsed,action.command,r);ok=r.ok;message=r.message;session.record_feedback(action.command,message,ok);}
    if(action.commit_editor)gma2port::timer_grid_finish_editor(timer,ok,message);
    if(action.delete_window&&ok){session.windows[cell]=gma2port::SessionState::WindowType::Empty;session.reset_window_aux(cell);session.focus_window=gma2port::SessionState::kNoWindow;}
    if(!message.empty())session.set_response(message,ok);line.clear();std::fprintf(stderr,"timer-grid: cell=%zu slot=%u ok=%d %s\n",cell,action.slot,ok?1:0,message.c_str());
  };
  const auto stage6_pointer=[&](std::size_t cell,gma2port::Rect frame,int mx,int my,int mouse)->bool{
    using namespace gma2port;using W=SessionState::WindowType;using K=Stage6PathModal::Kind;
    if(cell>=session.windows.size())return false;
    const auto wt=session.windows[cell];const bool full=stage6_full_frame(wt);
    const bool timer=wt==W::Pool&&session.pool_kind_for(cell)==PoolKind::Timer;
    if(!timer&&!full&&!is_stage6_grid_pool(wt))return false;
    const Rect body{frame.x,frame.y+18,frame.w,std::max(0,frame.h-18)};const auto area=full?frame:body;
    auto& state=session.stage6_windows[cell];auto& model=console.stage6();const auto verb=pending_verb_from_word(line.text());
    if(timer){if(!state.timer.editor&&!state.timer.options&&(!body.contains(mx,my)||(mouse==Button1&&window_frames.corner_at(mx,my,12)>=0)))return false;
      if(!state.timer.editor&&!state.timer.options&&mouse==Button1&&!line.empty()&&verb==PendingVerb{}){session.set_response("Finish or clear pending command before using Timer Pool",false);redraw();return true;}
      session.focus_window=cell;auto r=timer_grid_click(session,state.timer,body,session.pool_grid_for(cell),mx,my,mouse,verb);if(r.consumed){apply_timer_grid_action(cell,std::move(r));redraw();return true;}return false;}
    if(!area.contains(mx,my))return false;
    const bool editing=(wt==W::Agenda&&state.agenda.editing)||(wt==W::PixelMapper&&state.pixel.editing!=PixelEditKind{});
    if(!editing&&mouse==Button1&&window_frames.corner_at(mx,my,12)>=0){return false;}
    if(!editing&&mouse==Button1&&full&&my<frame.y+18&&verb==PendingVerb::Delete){session.windows[cell]=W::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;line.clear();session.set_response("Deleted window only",true);redraw();return true;}
    if(!editing&&mouse==Button1&&!line.empty()&&verb==PendingVerb{}){session.set_response("Finish or clear pending command before using this window",false);redraw();return true;}
    session.focus_window=cell;bool ok=true,keep=false,consumed=true;std::string message;
    if(wt==W::Rdm||wt==W::NetworkDimmer){const auto r=wt==W::Rdm?rdm_window_click(model.devices,state.rdm,session.rdm_context,area,mx,my,mouse,verb):ndp_window_click(model.devices,state.ndp,area,mx,my,mouse,verb);ok=r.ok;message=r.message;consumed=r.consumed;std::fprintf(stderr,"device-window: kind=%s cell=%zu ok=%d %s\n",wt==W::Rdm?"rdm":"ndp",cell,ok?1:0,message.c_str());}
    else if(wt==W::ImagePool){auto r=image_pool_click(model.auxiliary.images,state.image,area,session.pool_grid_for(cell),mx,my,mouse,verb);ok=r.ok;keep=r.keep_pending;message=r.message;consumed=r.consumed;if(r.request_import){stage6_path=Stage6PathModal{K::Image,*r.request_import,active_physical,{}};line.clear();message="Choose a local PNG file";}std::fprintf(stderr,"image-pool: cell=%zu ok=%d selected=%u\n",cell,ok?1:0,model.auxiliary.images.selected());}
    else if(wt==W::PluginPool){auto r=plugin_pool_click(model.auxiliary.plugins,state.plugin,area,session.pool_grid_for(cell),mx,my,mouse,verb);ok=r.ok;keep=r.keep_pending;message=r.message;consumed=r.consumed;if(r.request_import){stage6_path=Stage6PathModal{K::Plugin,*r.request_import,active_physical,{}};line.clear();message="Choose a local Lua file; code remains inert";}std::fprintf(stderr,"plugin-pool: cell=%zu ok=%d selected=%u\n",cell,ok?1:0,model.auxiliary.plugins.selected());}
    else if(wt==W::ChannelPages){auto r=channel_page_click(model.channel_pages,state.channel_page,area,session.pool_grid_for(cell),mx,my,mouse,verb);ok=r.ok;message=r.message;consumed=r.consumed;std::fprintf(stderr,"channel-page: cell=%zu ok=%d page=%u\n",cell,ok?1:0,model.channel_pages.selected());}
    else if(wt==W::Agenda){if(const auto now=current_agenda_clock()){auto r=agenda_window_click(model.agenda_media.agenda(),state.agenda,area,*now,mx,my,mouse);ok=r.ok;message=r.message;consumed=r.consumed;if(ok&&r.test_event){const auto result=console.agenda_test(state.agenda.selected,programmer);ok=result.ok;message=result.message;}}else{ok=false;message="Local civil clock unavailable";}std::fprintf(stderr,"agenda-window: cell=%zu ok=%d %s\n",cell,ok?1:0,message.c_str());}
    else if(wt==W::CitpViewer||wt==W::PixelMapper){
      auto& hub=model.agenda_media.frames();auto& pixel=model.agenda_media.pixel();
      auto r=wt==W::CitpViewer?citp_viewer_click(state.citp,hub,area,session.media_now_ms,mx,my,mouse):pixel_mapper_click(pixel,state.pixel,hub,area,mx,my,mouse);
      if(r.ok&&r.request_image){const auto* source=model.auxiliary.images.find(model.auxiliary.images.selected());if(!source||!source->asset)r={false,"Select an actual decoded Image Pool object first"};else{r=hub.add_local_image(source->name,source->asset);if(r.ok)r=wt==W::CitpViewer?select_citp_source(state.citp,hub,r.source):select_pixel_source(state.pixel,hub,r.source);}}
      if(r.ok&&wt==W::PixelMapper&&mouse==Button1&&state.pixel.setup&&state.pixel.move&&!state.pixel.grid&&state.pixel.editing==PixelEditKind{}){const auto lay=pixel_mapper_layout(area,state.pixel,pixel);if(const auto* out=pixel.output(state.pixel.area,state.pixel.output);out&&pixel_output_rect(lay,*out).contains(mx,my)){const auto q=pixel_output_rect(lay,*out);stage6_pixel_drag=Stage6PixelDrag{active_physical,cell,mx,my,area,mx>=q.x+q.w-8&&my>=q.y+q.h-8};}}
      ok=r.ok;message=r.message;std::fprintf(stderr,"media-window: kind=%s cell=%zu ok=%d %s\n",wt==W::CitpViewer?"citp":"pixel",cell,ok?1:0,message.c_str());
    }else if(wt==W::SoundInput){const auto lay=sound_input_layout(area);
      if(mouse==Button1&&lay.source_open.contains(mx,my)){stage6_path=Stage6PathModal{K::Wav,0,active_physical,{}};message="Choose a local PCM WAV file; no audio playback";}
      else if(mouse==Button1&&lay.source_run.contains(mx,my)){if(stage6_pcm.running()){stage6_pcm.stop(model.sound);message="Local WAV analysis stopped";}else{const auto r=stage6_pcm.start();ok=r.ok;message=r.message;}}
      else {const auto r=sound_input_click(model.sound,area,mx,my,mouse,now_seconds());ok=r.ok;message=r.message;consumed=r.consumed;}std::fprintf(stderr,"sound-input: cell=%zu ok=%d %s\n",cell,ok?1:0,message.c_str());
    }else if(wt==W::Masters){auto r=master_window_click(model.group_masters,bank,programmer,model.special_masters,state.master,area,mx,my,mouse,&model.native_masters);ok=r.ok;message=r.message;consumed=r.consumed;if(r.ok)console.sync_group_master_bank();if(r.ok&&r.locate){set_desk_page(session,Command::PageTarget::Fader,r.locate->page-1);if(auto slot=bank.display_slot(r.locate->page-1,static_cast<int>(r.locate->executor))){(void)console.select_executor_slot(*slot);message="Located Group Master "+std::to_string(r.locate->page)+"."+std::to_string(r.locate->executor);}else{ok=false;message="Group Master executor unavailable";}}std::fprintf(stderr,"master-window: cell=%zu ok=%d %s\n",cell,ok?1:0,message.c_str());}
    if(consumed){if(!message.empty())session.set_response(message,ok);if(!keep&&mouse==Button1)line.clear();redraw();return true;}return false;
  };
  const auto route_stage5_pointer=[&](int mx,int my,int mouse)->bool{
    using namespace gma2port;
    if(!session.has_workspace()||ui.theme().external_playback())return false;
    auto frame_for=[&](std::size_t cell)->Rect {const auto slot=visible_slot_of(session,cell);if(slot==SessionState::kNoWindow||slot>=window_frames.size())return {};return window_frames.frame(slot).rect();};
    if(auto cell=timer_editor_active(session)){(void)stage6_pointer(*cell,frame_for(*cell),mx,my,mouse);return true;}
    if(auto cell=selection_editor_active(session))return stage5_pointer(*cell,frame_for(*cell),mx,my,mouse);
    for(std::size_t i=0;i<session.windows.size();++i)if(session.windows[i]==SessionState::WindowType::StageView&&session.stage5_windows[i].camera_menu.open)return stage5_pointer(i,frame_for(i),mx,my,mouse);
    std::optional<std::size_t> top;Rect frame;
    for(std::size_t i=0;i<session.windows.size();++i){auto f=frame_for(i);if(f.contains(mx,my)){top=i;frame=f;}}
    if(!top)return false;
    if(stage6_pointer(*top,frame,mx,my,mouse))return true;
    return stage5_pointer(*top,frame,mx,my,mouse);
  };

  const auto prepare_stage_camera=[&](std::size_t cell)->bool{
    const auto pose=gma2port::stage_window_camera(session,cell);
    if(!pose){session.set_response("Linked native camera viewpoint unavailable",false);return false;}
    session.stage_preview.camera=*pose;return true;
  };
  const auto commit_stage_camera=[&](std::size_t cell,const gma2port::StageCamera& previous)->gma2port::CameraResult{
    using namespace gma2port;
    if(cell>=session.windows.size())return {false,"Stage window unavailable"};
    auto& state=session.stage5_windows[cell];
    auto& pool=console.camera_pool();
    if(camera_link_slot(pool,state.camera_link)<=0)return {true,"Local Stage viewpoint"};
    auto result=camera_link_update(pool,state.camera_link,session.stage_preview.camera);
    if(!result.ok&&stage_camera_inspection_set(state,pool,session.stage_preview.camera))
      result={true,"Local camera inspection; native source camera unchanged"};
    if(!result.ok)session.stage_preview.camera=previous;
    if(result.ok){const auto* c=pool.find(camera_link_slot(pool,state.camera_link));if(c&&c->origin==CameraOrigin::Local)state.clear_camera_inspection();}
    std::fprintf(stderr,"camera-pose: cell=%zu ok=%d\n",cell,result.ok?1:0);
    return result;
  };

  const auto handle_executor_semantic_hit=[&](const gma2port::Workspace::ExecutorHit& ehit,unsigned modifiers)->bool {
    using namespace gma2port;
        // Mini Executor: three independent zones, as on the desk. The title opens the Assign
        // Menu, the middle opens the temporary sequence editor, and the keys below run their own
        // function. Previously every click in the cell was a Go, which meant the assign menu and
        // the editor were unreachable and selecting an executor started it.
        if(ehit.zone==Workspace::ExecutorZone::UnsupportedKey){session.set_response("Executor key function not implemented",false);redraw();return true;}
        if (ehit && session.executors != nullptr) {
          const auto page=ehit.fader?session.fader_page:session.button_page;
          (void)bank.make_physical_page_available(page);
          const auto slot=bank.display_slot(page,ehit.number);
          if(!slot){session.set_response("Executor namespace/position not available in this show",false);redraw();return true;}
          const auto idx=*slot;
          if (idx < session.executors->size()) {
            const int absolute = static_cast<int>(idx);
            const int number = bank.command_number(idx);
            auto run_command = [&](const std::string& cmd) {
              const auto parsed = gma2port::parse_command(cmd, summary.attribute_names);
              auto applied = console.apply_programmer(parsed,programmer);
              const auto console_result = console.apply(parsed, programmer);
              if (!console_result.message.empty()) {
                applied.ok = console_result.ok;
                applied.message = console_result.message;
              }
              response_text = applied.message;
              session.set_response(response_text);
              session.response_ok = applied.ok;
              std::fprintf(stderr, "workspace: %s -> ok=%d\n", cmd.c_str(), applied.ok ? 1 : 0);
            };

            if(bank.executors()[idx].group_master>0&&ehit.zone!=Workspace::ExecutorZone::Fader){
              const auto pending=gma2port::pending_verb_from_word(line.text());
              if(pending==gma2port::PendingVerb::Delete){const auto r=console.apply(gma2port::parse_command("Assign Empty At Executor "+std::to_string(number),summary.attribute_names),programmer);line.clear();session.set_response(r.message,r.ok);}
              else if(pending==gma2port::PendingVerb::Select||line.empty()){(void)console.select_executor_slot(idx);line.clear();session.set_response("Local Group Master; use fader or Masters window",true);}
              else session.set_response("Finish or clear pending command; Group Master is not a sequence",false);
              redraw();return true;
            }
            if (ehit.zone == Workspace::ExecutorZone::Title) {
              // §F2: `Select` pending in the command line + a click on the executor SELECTS it. This
              // is the desk's "Select + press executor" gesture. It changes the selected executor and
              // emphatically does NOT start Go -- selecting and playing are different acts, and
              // merging them is how "Select" became a play button in the original attempt.
              if (gma2port::pending_verb_from_word(line.text()) ==
                  gma2port::PendingVerb::Select) {
                session.selected_executor = absolute;
                // §F2: "Менять цель команд, относящихся к выбранному исполнителю." The session field
                // alone colours a rectangle; the console owns the command target, so the selection has
                // to reach it or selecting an executor retargets nothing.
                if (session.executors != nullptr) {
                  const auto sidx = idx;
                  if (sidx < session.executors->size()) {
                    const int sel_seq = session.executors->sequence_of(sidx);
                    // §F2 needs a MUTATION, and `session.console` is a `const Console*` by design --
                    // renderers must not mutate. The mutable object in this function is `console`.
                    (void)console.select_executor_slot(sidx);
                    std::fprintf(stderr, "workspace: console selected sequence %d\n", sel_seq);
                  }
                }
                line.set_text("");
                response_text = "Select Executor " + std::to_string(number);
                session.set_response(response_text);
                session.response_ok = true;
                std::fprintf(stderr, "workspace: select executor %d (no Go)\n", number);
                redraw();
                return true;
              }
              // The title band is the Assign Menu (§C2): it says what the executor IS. It does not
              // start anything, and it does not select.
              if(line.text()=="Assign "||line.text()=="Assign") line.set_text("");
              session.assign_executor = absolute;
              session.editor_executor = gma2port::SessionState::kNoExecutor;
              // Open the ACTUAL Assign dialog. Until now this branch only set the state that colours
              // the title red, and the dialog -- which is fully implemented in command_dialogs -- was
              // never opened. A red title with no menu is the "decorative state" the spec forbids:
              // the operator sees that something is open and gets nothing to use.
              session.dialog = DialogKind::Assign;
              session.dialog_window = SessionState::kNoWindow;
              session.dialog_selected_row = -1;
              response_text = "Assign Executor " + std::to_string(number);
              session.set_response(response_text);
              session.response_ok = true;
              std::fprintf(stderr, "workspace: executor %d assign menu (assign dialog opened)\n",
                           number);
            } else if(ehit.zone==Workspace::ExecutorZone::Fader){
              const auto r=console.set_physical_fader(idx,std::clamp(ehit.level,0.,1.));session.set_response(r.message,r.ok);
            } else if (ehit.zone == Workspace::ExecutorZone::Middle) {
              // The middle band is the temporary Sequence Executor Editor.
              session.editor_executor = absolute;
              // §F2/B1: the editor box, the title colour and the Workspace executor view each read a
              // field. The MIDDLE-zone click used to set only `editor_executor` while the box and the
              // colour read `executor_editor`, so the middle of a Mini Executor opened nothing -- the
              // click that §B1 names as the only way in when Direct Action is off. Both fields are set
              // here so every reader sees the same open editor.
              session.executor_editor = absolute;
              session.assign_executor = gma2port::SessionState::kNoExecutor;
              response_text = "Edit Executor " + std::to_string(number);
              session.set_response(response_text);
              session.response_ok = true;
              std::fprintf(stderr, "workspace: executor %d sequence editor\n", number);
            } else {
              // A hardware key under the cell: Go or Off, sent as the COMMAND the desk sends.
              // Off goes through `Off Executor N`, which releases this sequence only.
              if (ehit.key == 0) {
                // §A4 Link Last Go follows "the executor whose Go this user pressed last", so the
                // Go key has to RECORD it. Without this the link mode had nothing to follow and the
                // sheet could only ever be blank.
                const auto result = console.press_executor(idx, true, (modifiers & ShiftMask) != 0);
                if (result.ok && bank.flashing(idx))
                  flashing_executor = absolute;
                session.last_go_executor = console.last_go_executor();
                response_text = result.message;
                session.set_response(response_text, result.ok);
                std::fprintf(stderr, "workspace: executor %d key ok=%d %s\n",
                             number, result.ok ? 1 : 0, result.message.c_str());
              } else {
                run_command("Off Executor " + std::to_string(number));
              }
            }
            redraw();
            return true;
          }
        }
    return false;
  };
  const auto handle_executor_hit=[&](int mx,int my,const XButtonEvent& button,const gma2port::Theme& th)->bool{
    return handle_executor_semantic_hit(gma2port::Workspace::executor_hit(win.width,win.height,th,mx,my),button.state);
  };
  const auto wizard_number=[](std::string_view input)->std::optional<std::uint32_t>{
    if(input.empty())return {};
    std::uint64_t n=0;
    for(char c:input){if(c<'0'||c>'9')return {};n=n*10+static_cast<unsigned>(c-'0');if(n>UINT32_MAX)return {};}
    return static_cast<std::uint32_t>(n);
  };
  const auto wizard_input=[&](std::string_view text) {
    if(session.fixture_wizard_focus<1 || session.fixture_wizard_focus>=7)return;
    auto& field=session.fixture_wizard_fields[static_cast<std::size_t>(session.fixture_wizard_focus)];
    if(session.fixture_wizard_replace){field.clear();session.fixture_wizard_replace=false;}
    if(field.size()+text.size()<=128)field.append(text);
  };
  // Explicit comma lists reserve discontiguous IDs during the same atomic batch, rather than
  // renumbering existing fixture identities after cues/references may already exist.
  const auto wizard_ids=[&](std::string_view input,std::uint32_t& first,std::vector<std::uint32_t>& list){
    if(input.find(',')==std::string_view::npos){
      const auto n=wizard_number(input);if(!n)return false;first=*n;return true;
    }
    for(;;){
      const auto comma=input.find(',');const auto n=wizard_number(input.substr(0,comma));
      if(!n||!*n)return false;
      list.push_back(*n);
      if(comma==std::string_view::npos)break;
      input.remove_prefix(comma+1);
    }
    return true;
  };
  const auto apply_fixture_wizard=[&]() {
    using namespace gma2port;
    const auto& f=session.fixture_wizard_fields;
    const auto qty=wizard_number(f[2]),footprint=wizard_number(f[6]);
    std::uint32_t fid=0,cid=0;
    std::vector<std::uint32_t> fids,cids;
    const bool ids_ok=wizard_ids(f[3],fid,fids)&&wizard_ids(f[4],cid,cids);
    const auto dot=f[5].find('.');
    const auto u=dot==std::string::npos?std::optional<std::uint32_t>{}:wizard_number(std::string_view(f[5]).substr(0,dot));
    const auto addr=dot==std::string::npos?std::optional<std::uint32_t>{}:wizard_number(std::string_view(f[5]).substr(dot+1));
    if(!qty||!ids_ok||!footprint||!u||!addr||!*u||*u>65535||!*addr||*addr>512||!*footprint||*footprint>512){
      session.fixture_wizard_notice="Enter valid IDs, Quantity, U.Address and Footprint";return;
    }
    PatchBatchRequest request{f[0],f[1],*qty,fid,cid,(*u-1)*512+*addr,static_cast<std::uint16_t>(*footprint),std::move(fids),std::move(cids)};
    const auto result=console.add_patch_batch(request,programmer);
    session.set_response(result.message,result.ok);
    if(!result.ok){
      session.fixture_wizard_notice=result.message;
      std::fprintf(stderr,"fixture-wizard: Apply -> ok=0 %s\n",result.message.c_str());return;
    }
    gma2port::sync_patch_layers(session,console.patch());
    if(console.source_show().empty()){
      summary=gma2port::summarize_port(summary.file,console,programmer,bank);
      browser.load(summary.hierarchy);
    }
    session.fixture_wizard_open=false;
    session.setup_tab=SessionState::SetupTab::Schedule;
    session.fixture_wizard_notice.clear();
    std::fprintf(stderr,"fixture-wizard: Apply -> ok=1 Patched fixture batch count=%zu type=%s\n",result.fixtures.size(),f[0].c_str());
  };
  const auto color_picker_apply=[&](gma2port::ColorPickerHsb next){
    using namespace gma2port;
    auto rgb=color_picker_from_hsb(next);
    if(!rgb)return;
    const auto old=programmer;
    auto result=apply_color_picker_rgb(programmer,console.patch(),session.color_picker_targets,*rgb);
    if(result.ok){programmer.set_command_result(result);const auto f=console.filter_programmer_edit(programmer,old);if(!f.ok||!f.message.empty())result={f.ok,f.message};}
    if(result.ok){
      Command c;c.kind=CommandKind::Select;
      const auto synced=console.apply(c,programmer);
      if(!synced.ok){programmer=old;result={false,synced.message};}
    }
    if(result.ok)session.color_picker_hsb=next;
    session.color_picker_notice=result.message;session.set_response(result.message,result.ok);
    std::fprintf(stderr,"color-picker: ok=%d rgb=%.3f %.3f %.3f\n",result.ok?1:0,rgb->red,rgb->green,rgb->blue);
  };
  const auto calculator_select=[&](std::size_t row){
    using namespace gma2port;
    auto old=programmer;
    auto result=apply_named_attribute_choice(programmer,console.patch(),session.attribute_calculator,row);
    if(result.ok){programmer.set_command_result(result);const auto f=console.filter_programmer_edit(programmer,old);if(!f.ok||!f.message.empty())result={f.ok,f.message};}
    if(result.ok){
      Command c;c.kind=CommandKind::Select;
      const auto synced=console.apply(c,programmer);
      if(!synced.ok){programmer=std::move(old);result={false,synced.message};}
    }
    session.set_response(result.message,result.ok);
    session.attribute_calculator_notice=result.message;
    std::fprintf(stderr,"attribute-calculator: named set row=%zu ok=%d %s\n",row,result.ok?1:0,result.message.c_str());
    if(result.ok)session.attribute_calculator_open=false;
  };
  const auto calculator_apply_numeric=[&]() {
    using namespace gma2port;
    const std::string input=session.attribute_calculator_input;
    double value=0;
    try{std::size_t n=0;value=std::stod(input,&n);if(n!=input.size()||!std::isfinite(value)||value<0||value>100)throw std::runtime_error("invalid");}
    catch(...){session.attribute_calculator_notice="Enter a level from 0 to 100";return;}
    if(programmer.selection()!=session.attribute_calculator.fixtures||programmer.selection_kind()!=ObjectKind::Fixture){
      session.attribute_calculator_notice="Selection changed; reopen calculator";return;
    }
    auto old=programmer;
    Command c;c.kind=CommandKind::SetAt;c.target.kind=ObjectKind::Fixture;c.attribute=session.attribute_calculator.attribute;
    // Current selected MAtricks subset remains authoritative; this internal
    // calculator action must not rebase the ordered selection domain.
    c.at={AtMode::Absolute,value};
    auto result=console.apply_programmer(c,programmer);
    if(result.ok){const auto r=console.apply(c,programmer);if(!r.ok){programmer=std::move(old);result={false,r.message};}}
    session.set_response(result.message,result.ok);
    session.attribute_calculator_notice=result.message;
    std::fprintf(stderr,"attribute-calculator: numeric ok=%d %s\n",result.ok?1:0,result.message.c_str());
    if(result.ok)session.attribute_calculator_open=false;
  };

  // One hit path for the real Setup workspace overlay and a Setup window.
  // The same top bar, content and schedule rectangles are used by Ui.
  const auto setup_click = [&](gma2port::Rect body, int mx, int my, std::size_t cell) {
    using namespace gma2port;
    using Tab = SessionState::SetupTab;
    const auto contains = [&](const SetupBarRect& r) {
      return r.w > 0 && r.h > 0 && mx >= r.x && mx < r.x + r.w &&
             my >= r.y && my < r.y + r.h;
    };
    const auto reply = [&](const std::string& msg, bool ok) {
      response_text = msg;
      session.set_response(msg, ok);
      std::fprintf(stderr, "setup: ok=%d %s\n", ok ? 1 : 0, msg.c_str());
      return true;
    };
    const auto prefill = [&](const std::string& command, const std::string& hint) {
      if (!line.empty())
        return reply("Finish or clear the pending command before editing the patch", false);
      line.set_text(command);
      return reply(hint, true);
    };
    const int bar = setup_bar_at(body.x + 1, body.y + 1, body.w - 2, mx, my);
    if (bar >= 0) {
      session.setup_bar_item = bar;
      switch (setup_bar_item(static_cast<std::size_t>(bar))) {
      case SetupBarItem::Setup:
      case SetupBarItem::SetupHome:
        session.setup_type_filter_edit = false;
        session.setup_tab = Tab::Patch;
        return reply("Setup Home", true);
      case SetupBarItem::Close:
        session.setup_type_filter_edit = false;
        session.setup_bar_item = -1;
        session.setup_tab = Tab::Patch;
        if (cell == SessionState::kNoWindow)
          session.view = SessionState::View::Cues;
        else
          session.windows[cell] = SessionState::WindowType::Empty;
        return reply("Setup closed", true);
      case SetupBarItem::Backup:
        session.setup_type_filter_edit = false;
        session.view = SessionState::View::Cues;
        backup.open();
        return reply("Backup", true);
      case SetupBarItem::Tools:
      case SetupBarItem::ChangeScreen:
        return reply(std::string(setup_bar_label(setup_bar_item(static_cast<std::size_t>(bar)))) +
                     ": no dedicated panel in this port", false);
      }
    }
    const auto content = setup_content_rect(body.x, body.y, body.w, body.h);
    if (!contains(content))
      return false;
    const auto open_catalog = [&](int target) {
      session.setup_tab = Tab::Types;
      session.setup_type_target_fixture = target;
      session.setup_type_query.clear();
      session.setup_type_detail_id.clear();
      session.setup_type_detail_scroll = 0;
      session.setup_type_scroll = 0;
      session.setup_type_diagnostics = false;
      session.setup_type_filter_edit = false;
    };
    if (session.setup_tab == Tab::Types) {
      const auto layout = fixture_catalog_layout(content);
      if (!session.setup_type_detail_id.empty()) {
        if (contains(layout.back)) {
          session.setup_type_detail_id.clear();
          return reply("Fixture Types", true);
        }
        const auto details = fixture_catalog_detail_rows(session.setup_type_detail_id);
        if (contains(layout.previous) || contains(layout.next)) {
          session.setup_type_detail_scroll = fixture_catalog_scroll(session.setup_type_detail_scroll,
              contains(layout.previous) ? -std::max(1,layout.visible) : std::max(1,layout.visible),
              details.size(), layout.visible);
          return true;
        }
        const int row = fixture_catalog_row_at(layout,mx,my);
        const int first = fixture_catalog_scroll(session.setup_type_detail_scroll, 0,
                                                  details.size(), layout.visible);
        if (row >= 0 && static_cast<std::size_t>(first + row) < details.size())
          return reply(details[static_cast<std::size_t>(first + row)], true);
        return true;
      }
      if (contains(layout.back)) {
        session.setup_tab = Tab::Schedule;
        session.setup_type_filter_edit = false;
        return reply("Patch Schedule", true);
      }
      if (contains(layout.filter)) {
        session.setup_type_filter_edit = !session.setup_type_diagnostics;
        return reply("Type to filter by manufacturer, name, mode or ID", true);
      }
      if (contains(layout.diagnostics)) {
        session.setup_type_diagnostics = !session.setup_type_diagnostics;
        session.setup_type_scroll = 0;
        session.setup_type_filter_edit = false;
        return reply(session.setup_type_diagnostics ? "Fixture library diagnostics" : "Fixture Types", true);
      }
      const auto rows = fixture_catalog_entries(session.setup_type_query, summary.fixture_types);
      const auto total = session.setup_type_diagnostics
                             ? session.fixture_library_diagnostics.size() : rows.size();
      if (contains(layout.previous) || contains(layout.next)) {
        session.setup_type_scroll = fixture_catalog_scroll(session.setup_type_scroll,
              contains(layout.previous) ? -std::max(1,layout.visible) : std::max(1,layout.visible),
              total, layout.visible);
        return true;
      }
      const int visible_row = fixture_catalog_row_at(layout,mx,my);
      const int row = visible_row + fixture_catalog_scroll(session.setup_type_scroll, 0,
                                                           total, layout.visible);
      if (visible_row < 0 || row < 0 ||
          static_cast<std::size_t>(row) >= total)
        return true;
      session.setup_type_filter_edit = false;
      if (session.setup_type_diagnostics) {
        const auto& diagnostic = session.fixture_library_diagnostics[static_cast<std::size_t>(row)];
        return reply(diagnostic, diagnostic.starts_with("Library: "));
      }
      const auto& entry = rows[static_cast<std::size_t>(row)];
      if (!entry.profile)
        return reply(entry.label + ": choose a supported library or built-in profile to patch", false);
      const auto& profile = *entry.profile;
      if (session.setup_type_target_fixture < 0) {
        session.setup_type_detail_id = profile.name;
        session.setup_type_detail_scroll = 0;
        return reply("Fixture profile detail (read only): " + profile.name, true);
      }
      if (!line.empty())
        return reply("Finish or clear the pending command before editing the patch", false);
      int fixture = session.setup_type_target_fixture;
      if (fixture == 0) {
        fixture = 1;
        while (console.patch().find(fixture) && fixture < 1000000)
          ++fixture;
        if (console.patch().find(fixture))
          return reply("No available fixture number", false);
      } else if (!console.patch().find(fixture)) {
        return reply("This fixture is no longer patched", false);
      }
      const auto plan = fixture_catalog_patch_plan(console.patch(), fixture, session.universe, profile);
      if (!plan.address)
        return reply("No valid span for the intended footprint in this universe; patch unchanged", false);
      if(session.setup_type_target_fixture==0 && console.source_show().empty()){
        session.fixture_wizard_open=true;
        session.fixture_wizard_focus=-1;
        session.fixture_wizard_replace=false;
        session.fixture_wizard_fields={profile.name,profile.display_name.empty()?profile.name:profile.display_name,
            "1",std::to_string(fixture),"0",std::to_string(plan.universe)+"."+std::to_string(plan.address),std::to_string(plan.footprint)};
        session.fixture_wizard_notice=profile.imported?"XML known slots only: verify physical Footprint":"Review fixture number and address";
        std::fprintf(stderr,"fixture-wizard: profile=%s\n",profile.name.c_str());
        return reply(session.fixture_wizard_notice+"; edit fields, Apply/Please",true);
      }
      const auto command = fixture_catalog_patch_command(fixture, plan.universe, plan.address,
                                                         profile, plan.footprint, plan.same_type);
      if (command.empty())
        return reply("Profile or footprint cannot be represented in a Patch command", false);
      session.setup_tab = Tab::Schedule;
      if (plan.same_type)
        return prefill(command, "Same fixture type: retaining " + std::to_string(plan.footprint) +
                       " reserved DMX channels and current address; Please to apply");
      if (plan.previous_footprint) {
        std::string hint = "Type change: " + std::to_string(plan.previous_footprint) + " -> " +
                           std::to_string(plan.footprint) + " DMX channels";
        if (plan.address != plan.previous_address)
          hint += ", proposed address " + std::to_string(plan.address) + " (was " +
                  std::to_string(plan.previous_address) + ")";
        if (profile.imported)
          hint += "; XML known slots only, verify physical Footprint";
        return prefill(command, hint + "; review before Please");
      }
      return prefill(command, profile.imported
          ? "XML known slots only: verify physical Footprint and address, then Please to apply"
          : "Review fixture number and address, then Please to apply");
    }
    if (session.setup_tab != Tab::Schedule) {
      const auto layout = setup_layout(body.x + 2, content.y + 2, body.w - 4, content.h - 4);
      const int col = setup_column_at(layout, mx, my);
      if (col < 0)
        return true;
      const int row = setup_entry_at(layout, static_cast<std::size_t>(col), mx, my);
      std::size_t count = 0;
      const auto* cols = setup_columns(count);
      if (row < 0 || static_cast<std::size_t>(col) >= count ||
          static_cast<std::size_t>(row) >= cols[col].entry_count)
        return true;
      const std::string label = cols[col].entries[row].label;
      if (label == "Patch & Fixture Schedule" || label == "Patch only (Live)") {
        session.setup_tab = Tab::Schedule;
        session.patch_mode = label == "Patch only (Live)" ? PatchMode::Live : PatchMode::Full;
        sync_patch_layers(session, console.patch());
        return reply(label, true);
      }
      if (label == "Window Settings")
        return reply("Window Settings: use each sheet's options and Save to Default", false);
      if (label == "Store Options")
        return reply("Store Options: use Store command options; this panel is not implemented", false);
      if (label == "Import Export")
        return reply("Import Export: Save <file> and Load <file>; this panel is not implemented", false);
      return reply(label + ": no dedicated panel in this port", false);
    }

    if (contains(setup_schedule_button_rect(content, 0))) {
      if (session.patch_mode == PatchMode::Live)
        return reply("Add Fixture: not available in Patch only (Live)", false);
      if (!line.empty())
        return reply("Finish or clear the pending command before editing the patch", false);
      open_catalog(0);
      return reply("Add Fixture: choose a supported fixture type", true);
    }
    if (contains(setup_schedule_button_rect(content, 1))) {
      open_catalog(-1);
      return reply("Fixture Types: select a profile to inspect its ID and channel metadata; diagnostics list refused XML", true);
    }
    const auto table = setup_schedule_table_rect(content);
    if (!contains(table) || table.h <= 44)
      return true;
    const int bar_y = table.y + table.h - kPatchBarHeight - 2;
    const auto lay = patch_layer_layout(table.x, table.y + 16, table.w,
                                         table.h - 16 - kPatchBarHeight - 2);
    const int lrow = patch_layer_at(lay, session.patch_layers.layers.size(), mx, my);
    if (lrow >= 0) {
      session.patch_layers.active = static_cast<std::size_t>(lrow);
      session.patch_layers_active = true;
      return reply("Layer " + session.patch_layers.layers[session.patch_layers.active].name, true);
    }
    if (my >= bar_y + 2) {
      if (session.patch_layers_active) {
        const int hit = patch_bar_at(table.x + 4, bar_y + 2, table.w - 8, mx, my);
        if (hit < 0)
          return true;
        const auto button = patch_bar_button(static_cast<std::size_t>(hit));
        if (!patch_bar_allowed(session.patch_mode, button))
          return reply(std::string(patch_bar_label(button)) + ": not available in Live", false);
        if (button == PatchBarButton::DeleteLayer &&
            !session.patch_layers.layers[session.patch_layers.active].fixtures.empty())
          return reply("Delete Layer: nonempty layer deletion is not implemented", false);
        if (button == PatchBarButton::CutLayer || button == PatchBarButton::CopyLayer ||
            button == PatchBarButton::PasteLayer)
          return reply("Layer transfer: full fixture-data operation is not implemented", false);
        std::string msg;
        const bool ok = patch_layers_apply(session.patch_layers, button, msg);
        return reply(msg, ok);
      }
      const int hit = patch_fixture_at(table.x + 4, bar_y + 2, table.w - 8, mx, my);
      if (hit < 0)
        return true;
      const auto button = patch_fixture_button(static_cast<std::size_t>(hit));
      if (!patch_fixture_allowed(session.patch_mode, button))
        return reply(std::string(patch_fixture_button_label(button)) + ": not available in Live", false);
      if (programmer.selection_kind() != ObjectKind::Fixture)
        return reply("Select a patched fixture first", false);
      const auto& layer = session.patch_layers.layers[session.patch_layers.active].fixtures;
      if (std::any_of(programmer.selection().begin(), programmer.selection().end(),
                      [&](int id) { return std::find(layer.begin(), layer.end(), id) == layer.end(); }))
        return reply("Selection includes fixtures outside the active layer", false);
      const auto result = patch_fixtures_apply(programmer.selection(), button,
          session.patch_fixture_clipboard, [&](const std::vector<int>&) {
              const auto r = console.unpatch_selected(programmer);
              return std::pair{r.ok, r.message};
          });
      if (result.ok)
        sync_patch_layers(session, console.patch());
      return reply(result.reason, result.ok);
    }
    const int tx = table.x + lay.w + 1;
    const int tw = table.w - lay.w - 2;
    if (mx >= tx && mx < tx + tw && my >= table.y + 16 && my < bar_y) {
      session.patch_layers_active = false;
      if (my < table.y + 19)
        return true;
      const int index = (my - table.y - 19) / 13;
      const int visible_rows = (bar_y - table.y - 16 - 4) / 13;
      if (index >= visible_rows || session.patch_layers.layers.empty())
        return true;
      int row = 0;
      for (const int fixture : session.patch_layers.layers[session.patch_layers.active].fixtures) {
        const auto* entry = console.patch().find(fixture);
        if (!entry)
          continue;
        if (row++ != index)
          continue;
        const std::string base = "Patch Fixture " + std::to_string(fixture) + " At Universe ";
        if (mx >= tx + tw * 78 / 100)
          return prefill(base + std::to_string(entry->universe) + " Address ",
                         "Enter new address, Please to patch");
        if (mx >= tx + tw * 62 / 100)
          return prefill(base, "Enter universe and Address <n>, Please to patch");
        if (mx >= tx + tw * 22 / 100) {
          if (session.patch_mode == PatchMode::Live)
            return reply("Fixture Type: not available in Patch only (Live)", false);
          if (!line.empty())
            return reply("Finish or clear the pending command before editing the patch", false);
          open_catalog(fixture);
          return reply("Choose a supported replacement fixture type", true);
        }
        const auto result = dispatch_command(parse_command("Fixture " + std::to_string(fixture),
                                 summary.attribute_names), session, console, programmer);
        return reply(result.message, result.ok);
      }
    }
    return true;
  };

  // Both keyboard Return and the virtual Please key commit the active editor first.
  const auto enter_action = [&]() {
        if (session.setup_type_filter_edit) {
          session.setup_type_filter_edit = false;
          redraw();
          return;
        }
        // §A2 Display Columns: a numeric Sheet Options field commits on Enter. Checked before the
        // command line so the digits typed into the field never become a command.
        if (session.sheet_option_edit_control >= 0) {
          const std::size_t cell = session.sheet_options_window;
          bool ok = false;
          std::string msg;
          if (cell != gma2port::SessionState::kNoWindow &&
              cell < gma2port::SessionState::kWindowCells) {
            auto& st = session.sheet_options[cell];
            const gma2port::SheetKind sk_edit = st.kind();
            std::size_t tn = 0;
            const auto* tabs = gma2port::sheet_tabs(sk_edit, tn);
            const int tab = session.sheet_option_edit_tab;
            const int ctl_i = session.sheet_option_edit_control;
            if (tab >= 0 && static_cast<std::size_t>(tab) < tn && ctl_i >= 0 &&
                static_cast<std::size_t>(ctl_i) < tabs[tab].control_count) {
              const auto& ctl = tabs[tab].controls[static_cast<std::size_t>(ctl_i)];
              const std::string buf = session.sheet_option_edit_buffer;
              char* endp = nullptr;
              const long parsed = buf.empty() ? 0 : std::strtol(buf.c_str(), &endp, 10);
              if (buf.empty() || endp == nullptr || *endp != '\0') {
                msg = std::string(ctl.label) + ": \"" + buf + "\" is not a number; left unchanged";
              } else {
                const int v = static_cast<int>(parsed);
                const int old_v =
                    st.value(static_cast<std::size_t>(tab), static_cast<std::size_t>(ctl_i));
                if (!st.set_value(static_cast<std::size_t>(tab), static_cast<std::size_t>(ctl_i), v)) {
                  msg = std::string(ctl.label) +
                        ": value must be between 1 and 512; left unchanged";
                } else if (!gma2port::apply_sheet_number(session, sk_edit, ctl.label, v, msg)) {
                  // apply_sheet_number names its own refusal; restore the previous value so the
                  // dialog cannot show a number nothing applies.
                  (void)st.set_value(static_cast<std::size_t>(tab), static_cast<std::size_t>(ctl_i),
                                     old_v);
                } else {
                  ok = true;
                }
              }
            } else {
              msg = "sheet option editor: no such control";
            }
          } else {
            msg = "sheet option editor: no dialog open";
          }
          session.sheet_option_edit_control = -1;
          session.sheet_option_edit_tab = -1;
          session.sheet_option_edit_buffer.clear();
          response_text = msg;
          session.set_response(response_text);
          session.response_ok = ok;
          std::fprintf(stderr, "sheet-edit-commit: ok=%d %s\n", ok ? 1 : 0, msg.c_str());
          redraw();
          return;
        }
        // The POOL element editor commits before anything else. It has its own buffer, so falling
        // through would submit the new label as a command line statement -- exactly the mistake the
        // cell editor's ordering already documents below.
        if (session.pool_edit_row >= 0) {
          const std::string value = session.pool_edit_buffer;
          const int pkey = session.pool_edit_preset_key;
          bool ok = false;
          std::string msg;
          if (session.programmer == nullptr) {
            msg = (pkey >= 0 ? "Edit Preset" : "Edit Group") + std::string(": no programmer in this session");
          } else if (value.empty()) {
            // An empty label is refused rather than stored: the object would show no name at all,
            // which is indistinguishable from a name that was never decoded.
            msg = (pkey >= 0 ? "Edit Preset" : "Edit Group") + std::string(": a label cannot be empty");
          } else {
            // The clicked identity, not its visible list position, goes
            // through the actual shared Label command/access guard. This
            // also refreshes reserved Group Master physical labels.
            gma2port::Command label;label.kind=gma2port::CommandKind::Label;label.label=value;
            std::string object;
            if(pkey>=0){label.target.kind=gma2port::ObjectKind::Preset;int type=0,slot=0;
              if(gma2port::Programmer::preset_address_of(pkey,type,slot)){label.target.ranges={{type,type}};label.target.preset_addresses={{type,slot}};}
              else label.target.ranges={{pkey,pkey}};
              object="Preset "+gma2port::Programmer::preset_address_text(pkey);
            }else{const int group=session.pool_edit_row+1;label.target.kind=gma2port::ObjectKind::Group;label.target.ranges={{group,group}};object="Group "+std::to_string(group);}
            const auto outcome=console.apply(label,programmer);ok=outcome.ok;msg=ok?object+" labelled \""+value+"\"":outcome.message;
          }
          session.pool_edit_row = -1;
          session.pool_edit_preset_key = -1;
          session.pool_edit_buffer.clear();
          std::fprintf(stderr, "pool-edit-commit: ok=%d %s\n", ok ? 1 : 0, msg.c_str());
          response_text = msg;
          session.set_response(response_text);
          session.response_ok = ok;
          redraw();
          return;
        }
        // An OPEN CELL EDITOR takes Enter first: it commits the edited value and closes. Falling
        // through would submit the cell's text as a COMMAND, which is how a renamed cue would have
        // turned into a parser error.
        if (session.edit_row >= 0) {
          const auto col = gma2port::cue_column_at(static_cast<std::size_t>(session.edit_column));
          const char* heading = gma2port::cue_column_heading(col);
          const std::string value = session.edit_buffer;
          // A Trig value must be one of the three documented words: an unknown trigger would fire a
          // cue at the wrong moment, so it is refused instead of stored.
          bool accepted = true;
          std::string msg = std::string("cell ") + heading + " = \"" + value + "\"";
          if (col == gma2port::CueColumn::Trig &&
              gma2port::trigger_choice_from_name(value) < 0) {
            accepted = false;
            msg = std::string("Trig must be Go, Time or Follow (got \"") + value + "\")";
          }
          // WRITE THE VALUE BACK. A cell editor that only reports what it would write is decoration;
          // §B1 says editing a cell edits the object. The sheet's row key is split into its sequence
          // and cue numbers once, here, because "3.7" is the sheet's display format and neither part
          // is a cue number on its own.
          if (static_cast<std::size_t>(session.edit_row) >= summary.cues.size()) {
            session.set_response("Cue editor: the target row no longer exists", false);
            redraw();
            return;
          }
          const auto& cue_row = summary.cues[static_cast<std::size_t>(session.edit_row)];
          const auto dot = cue_row.number.find('.');
          const int seq_no = std::atoi(cue_row.number.substr(0, dot).c_str());
          const int cue_no = dot == std::string::npos ? 0 : std::atoi(cue_row.number.substr(dot + 1).c_str());
          // Which FadeTiming field this column writes, or nullptr when the column is not a timing one.
          const char* timing_field = col == gma2port::CueColumn::Fade         ? "fade"
                                     : col == gma2port::CueColumn::Delay      ? "delay"
                                     : col == gma2port::CueColumn::TrigTime   ? "trigger_time"
                                     : col == gma2port::CueColumn::OutFade ? "out_fade"
                                     : col == gma2port::CueColumn::OutDelay ? "out_delay"
                                                                              : nullptr;
          bool wrote_back = false;
          if(accepted){const auto refusal=console.programming_access_guard(gma2port::ProgrammingAccessRoute::WholeCueEdit);if(!refusal.empty()){accepted=false;msg=refusal;}}
          if (accepted && col == gma2port::CueColumn::Name) {
            wrote_back = console.label_cue(seq_no, cue_no, value);
            if (!wrote_back)
              accepted = false;
            msg += wrote_back ? " (written)" : " (no such cue)";
          } else if (accepted && timing_field != nullptr) {
            // A time must parse as a number. Refusing "abc" is the difference between an editor and a
            // box that silently turns bad input into zero seconds.
            char* endp = nullptr;
            const double secs = std::strtod(value.c_str(), &endp);
            if (endp == nullptr || *endp != '\0' || value.empty()) {
              accepted = false;
              msg += " (not a number of seconds)";
            } else {
              wrote_back = console.set_cue_timing(seq_no, cue_no, timing_field, secs);
              if (!wrote_back)
                accepted = false;
              msg += wrote_back ? " (written)" : " (no such cue)";
            }
          } else if(accepted && col==gma2port::CueColumn::Trig){
            const int choice=gma2port::trigger_choice_from_name(value);
            wrote_back=choice>=0&&console.set_cue_trigger(seq_no,cue_no,static_cast<gma2port::CueTrigger>(choice));
            if(!wrote_back)accepted=false;
            msg+=wrote_back?" (written)":" (trigger not supported)";
          } else if(accepted && col==gma2port::CueColumn::Cmd) {
            const auto response=console.set_cue_command(seq_no,cue_no,value);
            wrote_back=accepted=response.ok;
            msg=response.message;
          } else if (accepted) {
            accepted = false;
            msg += " (not written back yet)";
          }
          response_text = msg;
          // Not msg.c_str(): `msg` is a local that dies at the end of this block, so the response line
          // would point at freed stack and print garbage -- the same class of defect as the channel
          // click above.
          session.set_response(response_text);
          session.response_ok = accepted;
          std::fprintf(stderr, "cell-edit: %s commit=%d %s\n", heading, accepted ? 1 : 0,
                       msg.c_str());
          if (accepted) {
            if(console.source_show().empty()){
              summary=gma2port::summarize_port(summary.file,console,programmer,bank);
              browser.load(summary.hierarchy);
            } else if(wrote_back && static_cast<std::size_t>(session.edit_row)<summary.cue_timings.size()) {
              if(const auto* sc=console.find_cue(seq_no,cue_no)){
                auto& tm=summary.cue_timings[static_cast<std::size_t>(session.edit_row)];
                tm.in_fade=sc->timing.fade;tm.in_delay=sc->timing.delay;
                tm.out_fade=sc->timing.out_fade;tm.out_delay=sc->timing.out_delay;
              }
            }
            session.edit_row = -1;
            session.edit_column = -1;
            session.edit_window = gma2port::SessionState::kNoWindow;
            session.edit_buffer.clear();
          }
          redraw();
          return;
        }
        submit_command();
        redraw();
  };

  redraw();

  bool running = true;
  // For the tick trace: the last picture printed and when it was printed, so the
  // log records changes and a once-a-second heartbeat instead of 40 lines a second.
  std::map<int, double> last_logged;
  const auto handle_encoder_turn=[&](int enc_i,int dir)->bool{
    using namespace gma2port;
    if(enc_i<0||enc_i>=4||dir==0)return false;
    if(session.focus_window<session.windows.size()&&session.windows[session.focus_window]==SessionState::WindowType::ColorPicker&&!session.dmx_link_encoders&&!session.cue_link_encoders){
      const auto delta=static_cast<double>(dir)*(session.encoder_precision==0?.05:session.encoder_precision==1?.01:.001);
      auto result=color_picker_window_encoder_turn(console,programmer,session.color_windows[session.focus_window],static_cast<std::size_t>(enc_i),delta);
      if(result.consumed){if(!result.message.empty())session.set_response(result.message,result.ok);std::fprintf(stderr,"color-window: encoder=%d ok=%d\n",enc_i,result.ok?1:0);redraw();return true;}
    }
    const auto* attr=Workspace::encoder_attribute(session.active_attribute_tab%8,static_cast<std::size_t>(enc_i));
          // Precision multiplies the step: Fine is a quarter turn, Ultra a tenth.
          const int step = session.encoder_precision == 0 ? 5
                           : session.encoder_precision == 1 ? 1
                                                            : 0;
          const int eff_step = step == 0 ? 1 : step;
          std::string layer_reason;
          std::string cmd;
          // §A5 Link Encoders: with the DMX Sheet linked and focused, the encoder bar is the DMX
          // tester. Knob 0 = Universe, knob 1 = DMX address, knob 2 = Test Output percent (manual
          // key_patch_dmx_testing.html). The turn writes the same console tester state a `DMX n At x`
          // command would, so the monitor and the wire agree.
          const bool dmx_tester_dial =
              session.dmx_link_encoders &&
              session.focus_window < SessionState::kWindowCells &&
              session.windows[session.focus_window] == SessionState::WindowType::Dmx;
          // §A4 Link Encoders on the Sequence Executor: the focused Sequence Executor with the flag
          // on shows the Executor Toolbar (Master / Rate / Off Time) on the sheet's linked
          // sequence. Master moves the executor fader and console sequence master; Rate has no
          // fade-engine multiplier in this port (Console has only effect speed) and Off Time has no
          // field in FadeTiming, so both refuse by name.
          const bool exec_toolbar_dial =
              !dmx_tester_dial && session.cue_link_encoders &&
              session.focus_window < SessionState::kWindowCells &&
              session.windows[session.focus_window] == SessionState::WindowType::CueSheet;
          if (exec_toolbar_dial && enc_i >= 0) {
            const int seq = gma2port::cue_sheet_sequence(session);
            if (seq <= 0 || session.executors == nullptr) {
              response_text = "Executor Toolbar: no linked sequence to control";
              session.response_ok = false;
              std::fprintf(stderr, "exec-toolbar: knob %d -> ok=0 (no linked sequence)\n", enc_i);
              redraw();return true;
            }
            if (enc_i == 0) {
              std::size_t found = session.executors->size();
              for (std::size_t ei = 0; ei < session.executors->size(); ++ei)
                if (session.executors->executors()[ei].sequence == seq) {
                  found = ei;
                  break;
                }
              if (found < session.executors->size()) {
                const double cur = session.executors->executors()[found].fader;
                const double next = std::max(0.0, std::min(1.0, cur + dir * eff_step * 0.05));
                (void)console.set_physical_fader(found,next);
                response_text = "Executor Toolbar Master: " +
                                std::to_string(static_cast<int>(next * 100.0 + 0.5));
                session.response_ok = true;
                std::fprintf(stderr, "exec-toolbar: master=%.2f\n", next);
              } else {
                response_text = "Executor Toolbar: no executor drives sequence " +
                                std::to_string(seq);
                session.response_ok = false;
                std::fprintf(stderr, "exec-toolbar: master -> ok=0 (no executor for seq)\n");
              }
              session.set_response(response_text, session.response_ok);
              redraw();return true;
            }
            if (enc_i == 1) {
              response_text =
                  "Executor Toolbar Rate: no fade-engine multiplier is modelled for sequence cues "
                  "in this port (effect speed is separate)";
              session.set_response(response_text, false);
              std::fprintf(stderr, "exec-toolbar: rate -> ok=0 (not modelled)\n");
              redraw();return true;
            }
            if (enc_i == 2) {
              response_text =
                  "Executor Toolbar Off Time: FadeTiming in this port has no out-fade field";
              session.set_response(response_text, false);
              std::fprintf(stderr, "exec-toolbar: off time -> ok=0 (not modelled)\n");
              redraw();return true;
            }
          }
          if (dmx_tester_dial && enc_i >= 0) {
            bool handled_dmx = false;
            if (enc_i == 0) {
              const int next = static_cast<int>(session.universe) + dir * eff_step;
              if (next >= 1 && next <= 65535) {
                session.universe = static_cast<std::uint16_t>(next);
                response_text = "DMX tester Universe: " + std::to_string(next);
                session.response_ok = true;
                handled_dmx = true;
              }
            } else if (enc_i == 1) {
              const int next = std::max(1, std::min(512, session.dmx_tester_address + dir * eff_step));
              session.dmx_tester_address = next;
              response_text = "DMX tester address: " + std::to_string(next);
              session.response_ok = true;
              handled_dmx = true;
            } else if (enc_i == 2) {
              const double cur = [&]() {
                const auto& lv = console.tester_levels();
                const auto it = lv.find(session.dmx_tester_address);
                return it != lv.end() ? it->second : session.dmx_tester_output;
              }();
              const double next = std::max(0.0, std::min(100.0, cur + dir * eff_step));
              if(const auto refusal=console.programming_access_guard(gma2port::ProgrammingAccessRoute::DmxTesterWrite);!refusal.empty()){session.set_response(refusal,false);redraw();return true;}
              session.dmx_tester_output = next;
              console.set_tester_level(session.dmx_tester_address, next);
              response_text = "DMX tester output: " + std::to_string(static_cast<int>(next)) + "%";
              session.response_ok = true;
              handled_dmx = true;
            }
            if (handled_dmx) {
              session.set_response(response_text);
              std::fprintf(stderr, "dmx-tester: knob %d -> %s\n", enc_i, response_text.c_str());
              redraw();return true;
            }
          }
          if (session.active_value_layer == 1 && enc_i >= 0 && console.effects().size() > 0) {
            // §A2 Effect Layers (row 56): in the Eff.Layer the four encoders edit the selected
            // effect's Form / Low / High / Width (official Effect Layers list). The command is
            // the same `Effect n ...` the command line parses, so the knob can only do what the
            // command line can.
            const int eff_no = console.selected_effect() != 0
                                   ? console.selected_effect()
                                   : console.effects().effects().front().number;
            const auto* eff = console.effects().find(eff_no);
            cmd = gma2port::Workspace::effect_layer_encoder_command(
                eff_no, static_cast<std::size_t>(enc_i), dir, eff_step, eff, layer_reason);
            if (cmd.empty()) {
              response_text = layer_reason;
              session.set_response(response_text);
              session.response_ok = false;
              std::fprintf(stderr, "workspace: Eff.Layer enc %d %s -> ok=0 (%s)\n", enc_i,
                           dir < 0 ? "-" : "+", layer_reason.c_str());
              redraw();return true;
            }
          } else {
            cmd = gma2port::Workspace::layer_encoder_command(
                session.active_value_layer, dir, eff_step, attr, layer_reason);
            if(session.encoder_precision==2&&!cmd.empty()&&(session.active_value_layer==0||session.active_value_layer==2))
              cmd=std::string("At ")+(dir<0?"-":"+")+"0.1 "+attr;
          }
          if (cmd.empty()) {
            // §A2 #27: the selected value layer changes what a turn means. A layer without an
            // encoder backend says so by name instead of silently sending `At` on the attribute.
            response_text = layer_reason;
            session.set_response(response_text);
            session.response_ok = false;
            std::fprintf(stderr, "workspace: encoder %s %s layer=%zu -> ok=0 (%s)\n", attr,
                         dir < 0 ? "-" : "+", session.active_value_layer, layer_reason.c_str());
            redraw();return true;
          }
          const auto parsed = gma2port::parse_command(cmd, summary.attribute_names);
          auto applied = console.apply_programmer(parsed,programmer);
          const auto console_result = console.apply(parsed, programmer);
          if (!console_result.message.empty()) {
            applied.ok = console_result.ok;
            applied.message = console_result.message;
          }
          response_text = applied.message;
          session.set_response(response_text);
          session.response_ok = applied.ok;
          std::fprintf(stderr, "workspace: encoder %s %s -> ok=%d\n", attr,
                       dir < 0 ? "-" : "+", applied.ok ? 1 : 0);
    redraw();return true;
  };
  const auto open_special_color_picker=[&]()->bool{
    using namespace gma2port;
          session.color_picker_targets=color_picker_selection(console.patch(),programmer);
          session.color_picker_notice=session.color_picker_targets.diagnostic;
          if(session.color_picker_targets.applicable)session.color_picker_notice="Click hue/saturation or brightness";
          session.color_picker_hsb={0,0,1};
          session.color_picker_drag=-1;
          // Start from uniform staged primary values if every selected fixture
          // has all three components, otherwise disclose the initial model.
          const auto staged=programmer.output_attributes();
          std::optional<ColorPickerRgb> initial;
          bool uniform=session.color_picker_targets.applicable;
          for(const auto& target:session.color_picker_targets.targets){
            std::array<double,3> v{};
            for(std::size_t i=0;i<3;++i){
              const auto it=staged.find({target.fixture,target.attributes[i]});
              if(it==staged.end()){uniform=false;break;}
              v[i]=target.mix==ColorPickerMix::Rgb?it->second/100:1-it->second/100;
            }
            if(!uniform)break;
            const ColorPickerRgb rgb{v[0],v[1],v[2]};
            if(!initial)initial=rgb;
            else if(std::abs(initial->red-rgb.red)>1e-8||std::abs(initial->green-rgb.green)>1e-8||std::abs(initial->blue-rgb.blue)>1e-8){uniform=false;break;}
          }
          if(uniform&&initial){
            if(const auto h=color_picker_to_hsb(*initial))session.color_picker_hsb=*h;
          }else if(session.color_picker_targets.applicable)
            session.color_picker_notice="Mixed or unstaged; editing sets one primary mix";
          session.color_picker_open=true;
          std::fprintf(stderr,"color-picker: opened applicable=%d\n",session.color_picker_targets.applicable?1:0);
          redraw();
            return true;
  };
  const auto handle_encoder_value=[&](int enc_i)->bool{
    using namespace gma2port;
    if(enc_i<0||enc_i>=4||programmer.selection_kind()!=ObjectKind::Fixture||programmer.selection().empty()||session.dmx_link_encoders||session.cue_link_encoders){session.set_response("Select a patched fixture and available value encoder",false);redraw();return true;}
    const char* attr=Workspace::encoder_attribute(session.active_attribute_tab%8,static_cast<std::size_t>(enc_i));
    session.attribute_calculator=named_attribute_calculator(console.patch(),programmer,attr);
    session.attribute_calculator_open=true;session.attribute_calculator_input.clear();session.attribute_calculator_notice.clear();session.attribute_calculator_scroll=0;
    std::fprintf(stderr,"attribute-calculator: opened %s named=%zu\n",attr,session.attribute_calculator.choices.size());redraw();return true;
  };

  double last_log = 0.0;
  std::time_t last_monitor_wall=std::time(nullptr);
  double last_diagnostic_redraw=0;
  std::optional<double> clear_hold_started;
  std::optional<Time> store_press_time;
  bool store_press_overlay=false,pressed_overlay_key=false;
  int pointer_owner=0;
  enum class AuxiliaryDrag {Idle,Layout,Color,SelectedMaster,WingFader};
  AuxiliaryDrag auxiliary_drag=AuxiliaryDrag::Idle;
  std::size_t auxiliary_cell=gma2port::SessionState::kNoWindow;
  int auxiliary_host=0;
  std::size_t auxiliary_executor=gma2port::ExecutorBank::kInvalidSlot;
  int auxiliary_printed=0;
  const auto cancel_auxiliary_drag=[&](){
    if(auxiliary_cell<session.windows.size()){
      if(auxiliary_drag==AuxiliaryDrag::Layout)session.layout_windows[auxiliary_cell].cancel_transient();
      if(auxiliary_drag==AuxiliaryDrag::Color)gma2port::color_picker_window_cancel_transient(session.color_windows[auxiliary_cell]);
    }
    auxiliary_drag=AuxiliaryDrag::Idle;auxiliary_cell=gma2port::SessionState::kNoWindow;auxiliary_host=0;auxiliary_executor=gma2port::ExecutorBank::kInvalidSlot;auxiliary_printed=0;
  };
  const auto cancel_mouse_gesture=[&](){
    // In a desk with several X clients, a momentary Flash/hold/drag is
    // owned by its press window. Focus loss and unmap must release it, not
    // allow a later event in a different window to latch/retarget output.
    if(flashing_executor>=0){(void)console.press_executor(static_cast<std::size_t>(flashing_executor),false);flashing_executor=-1;}
    clear_hold_started.reset();store_press_time.reset();store_press_overlay=false;pressed_overlay_key=false;dragging_executor=-1;dragging_master=-1;
    stage_drag.active=false;client_drag.active=false;overlay_drag.active=false;session.color_picker_drag=-1;
    session.scrollbar_dragging=false;session.scrollbar_drag_window=-1;session.scrollbar_drag_horizontal=false;
    session.drag_window=-1;session.drag_mode=gma2port::DragMode::Idle;
    window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);
    session.pressed_console_key=gma2port::SessionState::kNoConsoleKey;
    session.pressed_function_key=gma2port::SessionState::kNoFunctionKey;session.pressed_numpad_key=gma2port::SessionState::kNoFunctionKey;
    cancel_auxiliary_drag();pointer_owner=0;
  };
  const auto cancel_client_modal=[&](){
    // Close only presentation/dialog state; never commit an unfinished edit
    // to the shared show because its originating OS window is being closed.
    while(backup.visible())backup.cancel();
    stage6_path.reset();stage6_pixel_drag.reset();
    native_profile_pending=false;
    session.view=gma2port::SessionState::View::Cues;session.dialog=gma2port::DialogKind::Closed;
    session.basic_window_menu_open=false;session.sheet_options_window=gma2port::SessionState::kNoWindow;
    session.store_view_dialog=false;session.fixture_wizard_open=false;session.edit_fixture=-1;
    session.attribute_calculator_open=false;session.color_picker_open=false;session.edit_row=-1;
    session.pool_edit_row=-1;session.pool_options_type=-1;session.preset_scope_open=false;
    session.assign_executor=session.editor_executor=session.executor_editor=gma2port::SessionState::kNoExecutor;
  };
  while (running) {
    // Wait for input, but never longer than one frame interval: a fade has to
    // keep emitting while the window is idle, and a blocking XNextEvent would
    // freeze the output exactly when a cue is playing.
    constexpr int kFrameMs = 25; // 40 frames per second
    int fd = ConnectionNumber(win.dpy);
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    timeval tv{};
    tv.tv_sec = 0;
    tv.tv_usec = kFrameMs * 1000;
    const int ready = ::select(fd + 1, &fds, nullptr, nullptr, &tv);

    // The physical Clear key applies one stage immediately. A continuous
    // hold of about one second completes the remaining stages on the desk,
    // even if the pointer has not yet been released. No cue or playback is
    // altered: exactly the same programmer Clear action is repeated.
    if (clear_hold_started && now_seconds() - *clear_hold_started >= 1.0) {
      clear_hold_started.reset();
      Window root=0,child=0;int rx=0,ry=0,x=0,y=0;unsigned mask=0;
      // A slow redraw may leave a release queued in Xlib. Only finish a
      // destructive hold while its actual source button is still down.
      if(pointer_owner==active_physical&&XQueryPointer(display,win.win,&root,&child,&rx,&ry,&x,&y,&mask)&&(mask&Button1Mask)){
      const auto clr=gma2port::parse_command("ClearAll",summary.attribute_names);
      const auto result=gma2port::dispatch_command(clr,session,console,programmer);
      clear_visual_selection();line.clear();
      session.set_response(result.ok?"Programmer cleared (hold)":result.message,result.ok);
      std::fprintf(stderr,"console: Clear hold -> %s\n",result.ok?"programmer cleared":result.message.c_str());
      }
    }

    // Drive the fade and push a frame every pass. Sending only when something is
    // fading was wrong for a light desk: after a snap cue finished, needs_frame()
    // went false and the loop stopped emitting, so the rig held whatever frame it
    // last received with no way for the operator to tell how stale it was. A real
    // console streams continuously. The cost is one 530-byte datagram per frame
    // interval, and the benefit is that the wire always matches the picture.
    //
    // `trigger_pending()` is included because a sequence waiting on a Time or Follow
    // trigger advances only inside tick(); leaving it out froze such a sequence.
    {
      const auto tick_start=gma2port::SystemSteadyClock::now();
      const auto tick_now=now_seconds();console.advance_timecode(tick_now,programmer);
      if(stage6_sound_revision!=console.load_revision()){stage6_pcm=gma2port::LocalPcmSource{};stage6_sound_revision=console.load_revision();stage6_last_tick=0.;stage6_path.reset();stage6_pixel_drag.reset();}
      const bool stage6_pcm_changed=stage6_pcm.running();
      if(stage6_pcm.running()&&stage6_last_tick>0.){auto result=stage6_pcm.advance(tick_now-stage6_last_tick,console.stage6().sound);if(!result.ok)session.set_response(result.message,false);}
      stage6_last_tick=tick_now;
      if(console.agenda_media().needs_tick())if(const auto clock=current_agenda_clock())console.advance_agenda(*clock,programmer);
      const bool animating=console.fade_running()||console.needs_frame()||console.trigger_pending();
      const auto values=console.tick(tick_now,output!=nullptr);
      diagnostics.record_timing(gma2port::SystemTimingLane::Tick,std::chrono::duration<double,std::milli>(gma2port::SystemSteadyClock::now()-tick_start).count());
      (void)diagnostics.sample_status(console,backup.current_path().empty()?std::filesystem::path("."):std::filesystem::path(backup.current_path()),output!=nullptr,"gma2-port local build");
      const auto now_s = now_seconds();
      // Log on change or once a second, not 40 times: a trace nobody can read is not
      // evidence, and writing stderr at frame rate skews the frame rate itself.
      if (animating || values != last_logged || now_s - last_log >= 1.0) {
        last_logged = values;
        last_log = now_s;
        std::fprintf(stderr,
                     "tick: t=%.3f frames=%llu running=%d progress=%.3f values=%zu\n",
                     now_s, static_cast<unsigned long long>(console.frames_sent()),
                     console.fade_running() ? 1 : 0, console.fade_progress(now_s),
                     values.size());
      }
      // Repaint only when the picture moved; an idle window still streams to the
      // wire, but repainting an unchanged frame is pure flicker.
      bool repaint=animating||(stage6_pcm_changed&&!stage6_pcm.running());
      if(numbered_notice_until>0&&now_s>=numbered_notice_until){numbered_notice_until=0;repaint=true;}
      const auto visible_kind=[&](const auto& test){
        if(std::any_of(session.windows.begin(),session.windows.end(),test))return true;
        for(int n=1;n<=6;++n)if(open_mask&(1u<<n)){
          const auto view=gma2port::SessionState::view_for_public_screen(n);
          const auto& cells=session.view_windows[static_cast<std::size_t>(view)];
          if(std::any_of(cells.begin(),cells.end(),test))return true;
        }return false;
      };
      if(const auto wall=std::time(nullptr);wall!=last_monitor_wall){
        last_monitor_wall=wall;
        if(!repaint)repaint=visible_kind([](auto wt){return wt==gma2port::SessionState::WindowType::Clock||wt==gma2port::SessionState::WindowType::Agenda;});
      }
      if(!repaint&&now_s-last_diagnostic_redraw>=.5)
        repaint=visible_kind([](auto wt){return gma2port::system_kind_of(wt).has_value();});
      if(!repaint&&console.timecode_active()&&now_s-last_diagnostic_redraw>=.1)
        repaint=visible_kind([](auto wt){return gma2port::timecode_kind_of(wt).has_value()||wt==gma2port::SessionState::WindowType::Clock;});
      if(!repaint&&now_s-last_diagnostic_redraw>=.1){
        // Static local media and empty/disconnected media windows are time
        // invariant. Their explicit provider/transport/geometry actions
        // already redraw; forcing ten complete multi-host repaints a second
        // makes unrelated keyboard input wait behind unchanged previews.
        // Keep periodic FPS/stale-frame refresh for actual dynamic providers
        // (future authorized in-process input), and keep active PCM analysis.
        const auto& sources=console.agenda_media().frames().sources();
        const bool dynamic_media=std::any_of(sources.begin(),sources.end(),[](const auto& entry){return entry.second.kind!=gma2port::MediaSourceKind::StillImage;});
        repaint=visible_kind([&](auto wt){using W=gma2port::SessionState::WindowType;return (wt==W::SoundInput&&stage6_pcm.running())||(dynamic_media&&(wt==W::CitpViewer||wt==W::PixelMapper));});
      }
      if(!repaint&&now_s-last_diagnostic_redraw>=.1&&std::any_of(console.timers().begin(),console.timers().end(),[](const auto& timer){return timer.second.running;}))repaint=visible_kind([](auto wt){return wt==gma2port::SessionState::WindowType::Pool;});
      if(repaint){redraw();last_diagnostic_redraw=now_s;}
    }
    // Drain received DMX each pass. poll() is non-blocking, so an idle rig costs one
    // failed recv() and nothing else. Only redraw when a frame actually arrived:
    // repainting every 25 ms for an unchanged counter is pure window flicker.
    if (dmx_in != nullptr) {
      const std::size_t got = dmx_in->poll();
      if (got > 0) {
        // Logged so reception is observable from outside the window: a status-bar
        // counter alone cannot be read from a headless run, and "the socket opened"
        // is not evidence that a frame was ever accepted.
        std::fprintf(stderr, "dmx-in: accepted=%zu total=%llu rejected=%llu\n", got,
                     static_cast<unsigned long long>(dmx_in->frames_received()),
                     static_cast<unsigned long long>(dmx_in->frames_rejected()));
        redraw();
      }
    }

    if (ready <= 0 && XPending(display)==0)
      continue; // timeout only when Xlib has no internally queued events
    while (XPending(win.dpy) > 0) {
      XEvent ev;
      XNextEvent(display, &ev);
      int event_screen=0;
      for(int n=1;n<=6;++n)if(physical_window(n).win==ev.xany.window){event_screen=n;break;}
      if(!event_screen)continue;
      if(ev.type==FocusOut&&pointer_owner==event_screen){cancel_mouse_gesture();redraw();continue;}
      if(ev.type==ButtonRelease&&pointer_owner==event_screen&&event_screen!=active_physical){cancel_mouse_gesture();redraw();continue;}
      if(ev.type==ClientMessage&&ev.xclient.message_type==XInternAtom(display,"WM_PROTOCOLS",False)&&static_cast<Atom>(ev.xclient.data.l[0])==win.wm_delete){
        if(pointer_owner==event_screen||event_screen==1)cancel_mouse_gesture();
        if(event_screen==1){running=false;break;}
        if(event_screen==active_physical)cancel_client_modal();
        hide_physical(event_screen);redraw();continue;
      }
      if(ev.type==UnmapNotify&&(open_mask&(1u<<event_screen))){
        if(pointer_owner==event_screen)cancel_mouse_gesture();
        open_mask&=~(1u<<event_screen);session.open_numbered_mask=open_mask;
        if(event_screen==active_physical){cancel_client_modal();for(int n=1;n<=6;++n)if(open_mask&(1u<<n)){(void)activate_physical(n,false);break;}}
        std::fprintf(stderr,"screen-window: hidden screen=%d by WM\n",event_screen);redraw();continue;
      }
      if(ev.type==MapNotify&&!(open_mask&(1u<<event_screen))){open_mask|=1u<<event_screen;session.open_numbered_mask=open_mask;std::fprintf(stderr,"screen-window: shown screen=%d by WM\n",event_screen);redraw();continue;}
      if(ev.type==DestroyNotify){
        if(pointer_owner==event_screen)cancel_mouse_gesture();
        if(event_screen==1){physical_window(1).win=0;running=false;break;}
        if(event_screen==active_physical){cancel_client_modal();(void)activate_physical(1,true);}
        auto& gone=physical_window(event_screen);if(gone.img)XDestroyImage(gone.img);if(gone.gc)XFreeGC(display,gone.gc);gone={};parked_surfaces[static_cast<std::size_t>(event_screen)].reset();
        open_mask&=~(1u<<event_screen);session.open_numbered_mask=open_mask;
        std::fprintf(stderr,"screen-window: destroyed screen=%d\n",event_screen);redraw();continue;
      }
      if(event_screen!=active_physical){
        if(ev.type==Expose){if(!(open_mask&(1u<<event_screen)))continue;auto& p=parked_surfaces[static_cast<std::size_t>(event_screen)];if(p)present(physical_window(event_screen),*p);else redraw();continue;}
        if(ev.type==ConfigureNotify){
          auto& dst=physical_window(event_screen);const auto area=area_for(event_screen);
          if(dst.width!=ev.xconfigure.width||dst.height!=ev.xconfigure.height){
            dst.width=ev.xconfigure.width;dst.height=ev.xconfigure.height;
            if(dst.img){XDestroyImage(dst.img);dst.img=nullptr;}
            dst.img=XCreateImage(display,DefaultVisual(display,DefaultScreen(display)),static_cast<unsigned>(DefaultDepth(display,DefaultScreen(display))),ZPixmap,0,nullptr,static_cast<unsigned>(dst.width),static_cast<unsigned>(dst.height),32,0);
            if(dst.img)dst.img->data=static_cast<char*>(std::calloc(static_cast<std::size_t>(dst.img->bytes_per_line)*static_cast<std::size_t>(dst.height),1));
            parked_surfaces[static_cast<std::size_t>(event_screen)].emplace(dst.width,dst.height);
            const auto idx=static_cast<std::size_t>(gma2port::SessionState::view_for_public_screen(event_screen));
            if(screen_frames_ready[idx]){screen_frames[idx].recontain(area,area_for(event_screen));screen_frame_areas[idx]=area_for(event_screen);}
            redraw();
          }continue;
        }
        if(!(open_mask&(1u<<event_screen)))continue;
        if(ev.type!=ButtonPress&&ev.type!=KeyPress&&ev.type!=FocusIn)continue;
        if(pointer_owner!=0&&pointer_owner!=event_screen)continue;
        // A pending entry/confirmation belongs to its originating screen and
        // must never be submitted by a click in another client.
        const bool modal=backup.visible()||native_profile_pending||session.view==gma2port::SessionState::View::Setup||session.dialog!=gma2port::DialogKind::Closed||session.basic_window_menu_open||session.sheet_options_window!=gma2port::SessionState::kNoWindow||session.store_view_dialog||session.fixture_wizard_open||session.edit_fixture>0||session.attribute_calculator_open||session.color_picker_open||session.edit_row>=0||session.pool_edit_row>=0||session.pool_options_type>=0||session.preset_scope_open;
        if(modal){if(ev.type==ButtonPress||ev.type==KeyPress){XWindowAttributes a{};if(XGetWindowAttributes(display,win.win,&a)&&a.map_state==IsViewable){XRaiseWindow(display,win.win);XSetInputFocus(display,win.win,RevertToParent,CurrentTime);}}continue;}
        if(!activate_physical(event_screen,false))continue;
        redraw();
      }
      if(ev.type==ButtonPress){
        // Publish actual native client focus before a complex shared redraw.
        XSetInputFocus(display,win.win,RevertToParent,CurrentTime);XSync(display,False);
        if(ev.xbutton.button<=Button3)pointer_owner=event_screen;
      }
      if(ev.type==ButtonRelease&&pointer_owner==event_screen)pointer_owner=0;
      switch (ev.type) {
    case ClientMessage:
      // The close button. Checked against the atom we advertised rather than assuming
      // any ClientMessage is a close: a window manager or toolkit may send others.
      if (ev.xclient.message_type == XInternAtom(win.dpy, "WM_PROTOCOLS", False) &&
          static_cast<Atom>(ev.xclient.data.l[0]) == win.wm_delete) {
        running = false;
      }
      break;
    case Expose:
      present(win, surface);
      break;
    case ConfigureNotify:
      if (ev.xconfigure.width != win.width || ev.xconfigure.height != win.height) {
        // The workspace area BEFORE the size changes, so the frames can be scaled from it. Computed
        // here because after the assignment below the old geometry is gone -- and a resize that only
        // recreated the image left every frame at its OLD absolute coordinates, which is why bodies
        // ran through the command line at 640x480 and stopped short of the encoders at 1600x1000.
        const auto old_area = working_area();
        win.width = ev.xconfigure.width;
        win.height = ev.xconfigure.height;
        // Recreate the image for the new size, then redraw.
        if (win.img && win.img->data) {
          XDestroyImage(win.img);
          win.img = nullptr;
        }
        win.img = XCreateImage(win.dpy, DefaultVisual(win.dpy, DefaultScreen(win.dpy)),
                               static_cast<unsigned>(DefaultDepth(win.dpy, DefaultScreen(win.dpy))),
                               ZPixmap, 0, nullptr, static_cast<unsigned>(win.width),
                               static_cast<unsigned>(win.height), 32, 0);
        if (!win.img)
          break;
        win.img->data = static_cast<char*>(std::calloc(
            static_cast<std::size_t>(win.img->bytes_per_line) * static_cast<std::size_t>(win.height), 1));
        surface = gma2port::Surface(win.width, win.height);
        // Scale the window frames into the NEW workspace area. Without this line every frame kept
        // its old absolute coordinates, which is the measured defect: at 640x480 the bodies started
        // at y=246 and ran through the command line; at 1600x1000 they stopped short of the encoders.
        {
          const auto new_area = working_area();
          if (window_frames.size() > 0)
            window_frames.recontain(old_area, new_area);
        }
        redraw();
      }
      break;
    case KeyPress: {
      const KeySym ks = XLookupKeysym(&ev.xkey, 0);
      const int page = ui.browser_rows(win.width, win.height);

      // Typing goes to the command line. This is the console's primary input, so
      // printable characters are inserted verbatim rather than triggering
      // navigation shortcuts.
      char buf[8] = {};
      KeySym sym_ignored = 0;
      const int n = XLookupString(&ev.xkey, buf, sizeof buf - 1, &sym_ignored, nullptr);
      std::fprintf(stderr, "key: code=%u state=0x%x ks=0x%lx n=%d b0=%d\n",
                   static_cast<unsigned>(ev.xkey.keycode),
                   static_cast<unsigned>(ev.xkey.state), static_cast<unsigned long>(ks), n,
                   n > 0 ? static_cast<int>(static_cast<unsigned char>(buf[0])) : -1);

      if(native_profile_pending){
        if(native_grid_edit>=0){auto& text=native_grid_text[static_cast<std::size_t>(native_grid_edit)];
          if(ks==XK_Escape||ks==XK_Return||ks==XK_KP_Enter)native_grid_edit=-1;
          else if(ks==XK_BackSpace){if(!text.empty())text.pop_back();}
          else if((ev.xkey.state&ControlMask)&&(ks==XK_a||ks==XK_A))text.clear();
          else if(n>0&&text.size()<11){for(int i=0;i<n&&text.size()<11;++i)if((buf[i]>='0'&&buf[i]<='9')||buf[i]=='x'||buf[i]=='X')text.push_back(buf[i]);}
        }else if(ks==XK_Escape){native_profile_pending=false;session.set_response("Native layout skipped; factory workspace",true);std::fprintf(stderr,"native-view: layout skipped\n");}
        else if(ks==XK_Return||ks==XK_KP_Enter)apply_native_profile();
        redraw();break;
      }
      if(stage6_path&&stage6_path->host==active_physical){
        if(ks==XK_Escape)stage6_path.reset();else if(ks==XK_Return||ks==XK_KP_Enter)submit_stage6_path();
        else if((ev.xkey.state&ControlMask)&&(ks==XK_a||ks==XK_A))stage6_path->select_all=true;
        else if(ks==XK_BackSpace||ks==XK_Delete){if(stage6_path->select_all){stage6_path->value.clear();stage6_path->select_all=false;}else if(!stage6_path->value.empty())stage6_path->value.pop_back();}
        else if(n>0&&!(ev.xkey.state&ControlMask)){if(stage6_path->select_all){stage6_path->value.clear();stage6_path->select_all=false;}for(int i=0;i<n&&stage6_path->value.size()<4096;++i)if(static_cast<unsigned char>(buf[i])>=32&&buf[i]!=127)stage6_path->value.push_back(buf[i]);}
        redraw();break;
      }
      if(!backup.visible()&&session.focus_window<session.windows.size()){
        using W=gma2port::SessionState::WindowType;const auto cell=session.focus_window;auto& state=session.stage6_windows[cell];
        const bool escape=ks==XK_Escape,accept=ks==XK_Return||ks==XK_KP_Enter,back=ks==XK_BackSpace;
        const auto text=n>0&&!(ev.xkey.state&ControlMask)?std::string_view(buf,static_cast<std::size_t>(n)):std::string_view{};
        if(session.windows[cell]==W::Agenda&&state.agenda.editing){if(state.agenda.input_field){auto r=gma2port::agenda_window_input(state.agenda,(escape||accept||back)?std::string_view{}:text,back,accept,escape);if(!r.message.empty())session.set_response(r.message,r.ok);}else if(escape)state.agenda.cancel_transient();redraw();break;}
        if(session.windows[cell]==W::PixelMapper&&state.pixel.editing!=gma2port::PixelEditKind{}){if(state.pixel.input_field){auto r=gma2port::pixel_mapper_input(state.pixel,(escape||accept||back)?std::string_view{}:text,back,accept,escape);if(!r.message.empty())session.set_response(r.message,r.ok);}else if(escape)state.pixel.cancel_editor();redraw();break;}
      }
      if(auto cell=gma2port::timer_editor_active(session);cell&&!backup.visible()){
        using K=gma2port::InfoEditKey;std::optional<K> key;
        if(ks==XK_Escape)key=K::Escape;else if(ks==XK_Return||ks==XK_KP_Enter)key=K::Enter;else if(ks==XK_BackSpace)key=K::Backspace;else if(ks==XK_Delete)key=K::Delete;else if(ks==XK_Left)key=K::Left;else if(ks==XK_Right)key=K::Right;else if(ks==XK_Home)key=K::Home;else if(ks==XK_End)key=K::End;else if((ks==XK_a||ks==XK_A)&&(ev.xkey.state&ControlMask))key=K::SelectAll;else if(n>0&&!(ev.xkey.state&ControlMask))key=K::Insert;
        if(key){auto r=gma2port::timer_grid_key(session,session.stage6_windows[*cell].timer,*key,*key==K::Insert?std::string_view(buf,static_cast<std::size_t>(n)):std::string_view{});apply_timer_grid_action(*cell,std::move(r));}
        redraw();break;
      }
      if(auto cell=gma2port::selection_editor_active(session);cell&&!backup.visible()){
        using K=gma2port::SelectionEditKey;std::optional<K> key;
        if(ks==XK_Escape)key=K::Escape;else if(ks==XK_Return||ks==XK_KP_Enter)key=K::Accept;else if(ks==XK_BackSpace)key=K::Backspace;else if(ks==XK_Delete)key=K::Delete;else if(ks==XK_Left)key=K::Left;else if(ks==XK_Right)key=K::Right;else if(ks==XK_Home)key=K::Home;else if(ks==XK_End)key=K::End;else if(n>0&&!(ev.xkey.state&ControlMask))key=K::Text;
        if(key){auto result=gma2port::selection_pool_window_edit_key(console.selection_pools(),console.selection_pool_state(),session.stage5_windows[*cell].selection,*key,*key==K::Text?std::string_view(buf,static_cast<std::size_t>(n)):std::string_view{});if(!result.message.empty())session.set_response(result.message,result.ok);}
        redraw();break;
      }
      if(!backup.visible()&&session.focus_window<session.windows.size()&&session.windows[session.focus_window]==gma2port::SessionState::WindowType::Help&&session.stage5_windows[session.focus_window].help.search_focus){
        using K=gma2port::InfoEditKey;std::optional<K> key;
        if(ks==XK_Escape)key=K::Escape;else if(ks==XK_Return||ks==XK_KP_Enter)key=K::Enter;else if(ks==XK_BackSpace)key=K::Backspace;else if(ks==XK_Delete)key=K::Delete;else if(ks==XK_Left)key=K::Left;else if(ks==XK_Right)key=K::Right;else if(ks==XK_Home)key=K::Home;else if(ks==XK_End)key=K::End;else if((ks==XK_a||ks==XK_A)&&(ev.xkey.state&ControlMask))key=K::SelectAll;else if(n>0&&!(ev.xkey.state&ControlMask))key=K::Insert;
        if(key){auto result=gma2port::help_window_edit_key(session.stage5_windows[session.focus_window].help,*key,*key==K::Insert?std::string_view(buf,static_cast<std::size_t>(n)):std::string_view{});if(!result.message.empty())session.set_response(result.message,result.ok);}
        redraw();break;
      }
      if (backup.visible()) {
        // Modal path input belongs only to Backup. The command prompt underneath
        // is preserved, and Enter never confirms a destructive operation.
        if (ks == XK_Escape) backup.cancel();
        else if (ks == XK_Return || ks == XK_KP_Enter) backup.submit(console, programmer);
        else if (backup.editing()) {
          if (ks == XK_a && (ev.xkey.state & ControlMask)) backup.select_path();
          else if (ks == XK_BackSpace) backup.backspace();
          else if (ks == XK_Delete) backup.delete_forward();
          else if (ks == XK_Left) backup.move_left();
          else if (ks == XK_Right) backup.move_right();
          else if (ks == XK_Home) backup.move_home();
          else if (ks == XK_End) backup.move_end();
          else if (ks == XK_Up) backup.scroll(-1);
          else if (ks == XK_Down) backup.scroll(1);
          else if (n > 0 && static_cast<unsigned char>(buf[0]) >= 32 &&
                   !(ev.xkey.state & ControlMask))
            backup.insert(std::string(buf, static_cast<std::size_t>(n)));
        }
        session.set_response(backup.status(), backup.status_ok());
        redraw();
        break;
      }

      if(session.fixture_wizard_open) {
        if(ks==XK_Escape){session.fixture_wizard_open=false;session.fixture_wizard_focus=-1;session.setup_tab=gma2port::SessionState::SetupTab::Schedule;}
        else if(ks==XK_Return||ks==XK_KP_Enter)apply_fixture_wizard();
        else if(ks==XK_Tab){session.fixture_wizard_focus=std::max(1,(session.fixture_wizard_focus+1)%7);session.fixture_wizard_replace=true;}
        else if(ks==XK_BackSpace&&session.fixture_wizard_focus>0){
          auto& f=session.fixture_wizard_fields[static_cast<std::size_t>(session.fixture_wizard_focus)];
          if(session.fixture_wizard_replace){f.clear();session.fixture_wizard_replace=false;}else if(!f.empty())f.pop_back();
        }else if(n>0&&buf[0]>=32&&buf[0]<127)wizard_input(std::string_view(buf,static_cast<std::size_t>(n)));
        redraw();break;
      }
      if(session.preset_scope_open){
        if(ks==XK_Escape){session.preset_scope_open=false;session.pending_preset_scope=gma2port::PresetScope::Legacy;line.clear();}
        redraw();break;
      }
      if(session.pool_options_type>=0){
        if(ks==XK_Escape||ks==XK_Return)session.pool_options_type=-1;
        redraw();break;
      }
      if(session.pool_edit_row>=0){
        if(ks==XK_Escape){session.pool_edit_row=-1;session.pool_edit_buffer.clear();}
        else if(ks==XK_Return||ks==XK_KP_Enter)enter_action();
        else if(ks==XK_BackSpace&&!session.pool_edit_buffer.empty())session.pool_edit_buffer.pop_back();
        else if(n>0&&buf[0]>=32&&buf[0]<127&&session.pool_edit_buffer.size()<128)
          session.pool_edit_buffer.append(buf,static_cast<std::size_t>(n));
        redraw();break;
      }
      if(session.color_picker_open){
        if(ks==XK_Escape||ks==XK_Return){session.color_picker_open=false;session.color_picker_drag=-1;}
        redraw();break;
      }
      if(session.attribute_calculator_open) {
        if(ks==XK_Escape)session.attribute_calculator_open=false;
        else if(ks==XK_Return||ks==XK_KP_Enter)calculator_apply_numeric();
        else if(ks==XK_BackSpace&&!session.attribute_calculator_input.empty())session.attribute_calculator_input.pop_back();
        else if(n>0&&((buf[0]>='0'&&buf[0]<='9')||buf[0]=='.')&&session.attribute_calculator_input.size()<12)
          session.attribute_calculator_input.append(buf,static_cast<std::size_t>(n));
        redraw();break;
      }
      if(session.store_view_dialog) {
        if(ks==XK_Escape){session.store_view_dialog=false;session.rename_view_id=0;}
        else if(ks==XK_Return||ks==XK_KP_Enter)apply_store_view();
        else if(ks==XK_BackSpace){
          if(session.store_name_selected)session.store_view_name.clear();
          else if(!session.store_view_name.empty())session.store_view_name.pop_back();
          session.store_name_selected=false;
        }else if(n>0&&buf[0]>=32&&buf[0]<127){
          if(session.store_name_selected)session.store_view_name.clear();
          session.store_name_selected=false;
          if(session.store_view_name.size()+static_cast<std::size_t>(n)<=128)
            session.store_view_name.append(buf,static_cast<std::size_t>(n));
        }
        redraw();break;
      }
      if (session.basic_window_menu_open) {
        if (ks==XK_Escape) {
          session.basic_window_menu_open=false;
          session.basic_window_notice.clear();
          std::fprintf(stderr,"basic-window: cancelled (escape)\n");
          redraw();
        }
        break; // modal consumes all keys; never alters pending programmer input
      }
      // Text belongs to a focused object-note or stored-cue cell editor,
      // not the desk's command line. The editor never writes the live programmer.
      if(session.focus_window<session.windows.size()){
        const auto cell=session.focus_window;using namespace gma2port;
        const auto wt=session.windows[cell];
        if((wt==SessionState::WindowType::SequenceContent||wt==SessionState::WindowType::SequenceTracking)&&session.sequence_windows[cell].editing){
          std::optional<SequenceEditKey> action;
          if(ks==XK_Escape)action=SequenceEditKey::Escape;
          else if(ks==XK_Return||ks==XK_KP_Enter)action=SequenceEditKey::Enter;
          else if(ks==XK_BackSpace)action=SequenceEditKey::Backspace;
          else if(ks==XK_Delete)action=SequenceEditKey::Delete;
          else if(n>0&&buf[0]>=32)action=SequenceEditKey::Insert;
          if(action){auto result=sequence_window_edit_key(console,session.sequence_windows[cell],*action,n>0?std::string_view(buf,static_cast<std::size_t>(n)):std::string_view{});if(!result.message.empty())session.set_response(result.message,result.ok);std::fprintf(stderr,"sequence-sheet: edit ok=%d\n",result.ok?1:0);redraw();}break;
        }
        if(ks==XK_Escape&&system_kind_of(wt)&&session.system_windows[cell].open_filter>=0){session.system_windows[cell].open_filter=-1;redraw();break;}
        if(ks==XK_Escape&&wt==SessionState::WindowType::LayoutView&&(session.layout_windows[cell].link_menu||session.layout_windows[cell].drag!=LayoutDragMode{})){
          session.layout_windows[cell].cancel_transient();cancel_auxiliary_drag();redraw();break;
        }
        if(ks==XK_Escape&&wt==SessionState::WindowType::LayoutPool&&session.layout_pools[cell].pending_store){
          session.layout_pools[cell].cancel_transient();line.clear();redraw();break;
        }
        if(ks==XK_Escape&&wt==SessionState::WindowType::ColorPicker&&(session.color_windows[cell].menu!=ColorWindowMenu::Closed||session.color_windows[cell].drag.kind!=ColorWindowDragKind::Idle)){
          color_picker_window_cancel_transient(session.color_windows[cell]);cancel_auxiliary_drag();redraw();break;
        }
        if(const auto monitor=monitor_kind_of(wt);monitor&&session.monitor_windows[cell].editor!=MonitorEditor::Closed){
          auto& st=session.monitor_windows[cell];const auto slot=visible_slot_of(session,cell);
          auto frame=window_frames.frame(slot).rect();
          std::optional<InfoEditKey> action;
          if(ks==XK_Escape)action=InfoEditKey::Escape;
          else if(ks==XK_Return||ks==XK_KP_Enter)action=InfoEditKey::Enter;
          else if(ks==XK_BackSpace)action=InfoEditKey::Backspace;else if(ks==XK_Delete)action=InfoEditKey::Delete;
          else if(ks==XK_Left)action=InfoEditKey::Left;else if(ks==XK_Right)action=InfoEditKey::Right;
          else if(ks==XK_Up)action=InfoEditKey::Up;else if(ks==XK_Down)action=InfoEditKey::Down;
          else if(ks==XK_Home)action=InfoEditKey::Home;else if(ks==XK_End)action=InfoEditKey::End;
          else if(ks==XK_Page_Up)action=InfoEditKey::PageUp;else if(ks==XK_Page_Down)action=InfoEditKey::PageDown;
          else if((ev.xkey.state&ControlMask)&&(ks==XK_a||ks==XK_A))action=InfoEditKey::SelectAll;
          else if(n>0&&static_cast<unsigned char>(buf[0])>=32)action=InfoEditKey::Insert;
          if(action){auto result=monitor_window_edit_key(console,st,*monitor,frame,*action,n>0?std::string_view(buf,static_cast<std::size_t>(n)):std::string_view{},(ev.xkey.state&ShiftMask)!=0);if(!result.message.empty())session.set_response(result.message,result.ok);std::fprintf(stderr,"monitor-edit: kind=%d editor=%d ok=%d\n",static_cast<int>(*monitor),static_cast<int>(st.editor),result.ok?1:0);redraw();}break;
        }
        if(wt==SessionState::WindowType::Info&&session.info_windows[cell].editor_focused){
          auto& st=session.info_windows[cell];const auto slot=visible_slot_of(session,cell);
          auto layout=info_window_layout(window_frames.frame(slot).rect());
          const auto target=info_presentation(session,summary,cell);
          std::optional<InfoEditKey> action;
          if(ks==XK_Escape)action=InfoEditKey::Escape;
          else if(ks==XK_Return||ks==XK_KP_Enter)action=InfoEditKey::Enter;
          else if(ks==XK_BackSpace)action=InfoEditKey::Backspace;
          else if(ks==XK_Delete)action=InfoEditKey::Delete;
          else if(ks==XK_Left)action=InfoEditKey::Left;else if(ks==XK_Right)action=InfoEditKey::Right;
          else if(ks==XK_Up)action=InfoEditKey::Up;else if(ks==XK_Down)action=InfoEditKey::Down;
          else if(ks==XK_Home)action=InfoEditKey::Home;else if(ks==XK_End)action=InfoEditKey::End;
          else if(ks==XK_Page_Up)action=InfoEditKey::PageUp;else if(ks==XK_Page_Down)action=InfoEditKey::PageDown;
          else if((ev.xkey.state&ControlMask)&&(ks==XK_a||ks==XK_A))action=InfoEditKey::SelectAll;
          else if(n>0&&static_cast<unsigned char>(buf[0])>=32)action=InfoEditKey::Insert;
          if(action){auto result=info_edit_key(st,console.info_notes(),target,layout,*action,n>0?std::string_view(buf,static_cast<std::size_t>(n)):std::string_view{},(ev.xkey.state&ShiftMask)!=0);if(!result.message.empty())session.set_response(result.message,result.ok);if(result.changed)std::fprintf(stderr,"info-window: object note edited\n");redraw();}break;
        }
      }
      if (session.setup_tab == gma2port::SessionState::SetupTab::Types &&
          session.setup_type_filter_edit &&
          (session.view == gma2port::SessionState::View::Setup ||
           (session.focus_window < session.windows.size() &&
            session.windows[session.focus_window] == gma2port::SessionState::WindowType::Setup))) {
        if (ks == XK_Escape || ks == XK_Return || ks == XK_KP_Enter)
          session.setup_type_filter_edit = false;
        else if (ks == XK_BackSpace) {
          if (!session.setup_type_query.empty())
            session.setup_type_query.pop_back();
          session.setup_type_scroll = 0;
        } else if (n > 0 && buf[0] >= 32 && buf[0] < 127 &&
                   session.setup_type_query.size() < 120) {
          session.setup_type_query.append(buf, static_cast<std::size_t>(n));
          session.setup_type_scroll = 0;
        }
        redraw();
        break;
      }
      if(ks==XK_Escape&&(session.editor_executor!=gma2port::SessionState::kNoExecutor||session.executor_editor!=gma2port::SessionState::kNoExecutor)){session.editor_executor=session.executor_editor=gma2port::SessionState::kNoExecutor;redraw();break;}
      if (ks == XK_Escape) {
        // A COMMAND DIALOG takes Escape FIRST: a modal panel on the desk is dismissed with Escape.
        // Until this branch existed, Escape closed a cell editor and cleared the programmer but left
        // Assign/Update/Store Options open -- and an open dialog hit-tests every click, so the whole
        // window stopped responding. Measured: with Assign open, typing `Setup` and `Window 1 Pool`
        // both did nothing because the click and keystroke never left the modal panel.
        if (session.dialog != gma2port::DialogKind::Closed) {
          std::fprintf(stderr, "dialog: closed with escape (%s)\n",
                       gma2port::dialog_kind_title(session.dialog));
          session.dialog = gma2port::DialogKind::Closed;
          session.dialog_selected_row = 0;
          session.assign_executor = gma2port::SessionState::kNoExecutor;
          response_text = "dialog closed";
          session.set_response(response_text);
          session.response_ok = true;
          redraw();
          break;
        }
        // Sheet Options is a modal panel too. Without this branch Escape fell through to Clear, so an
        // operator with the options dialog open cleared the programmer instead of dismissing it -- and
        // the dialog kept swallowing every click.
        // §B2: the Edit Fixture pop-up is modal as well and must be dismissible FIRST, or it becomes
        // the same trap Assign was: every click and key swallowed with no visible way out.
        if (session.edit_fixture > 0) {
          std::fprintf(stderr, "edit-fixture: closed with escape\n");
          session.edit_fixture = -1;
          response_text = "Edit Fixture closed";
          session.set_response(response_text);
          session.response_ok = true;
          redraw();
          break;
        }
        if (session.sheet_option_edit_control >= 0) {
          // Escape inside the numeric field cancels ONLY the edit: the dialog stays open with the
          // previous value, which is what Escape means in an input field.
          session.sheet_option_edit_control = -1;
          session.sheet_option_edit_tab = -1;
          session.sheet_option_edit_buffer.clear();
          response_text = "Columns edit cancelled";
          session.set_response(response_text);
          session.response_ok = true;
          std::fprintf(stderr, "sheet-edit: cancelled (escape)\n");
          redraw();
          break;
        }
        if (session.sheet_options_window != gma2port::SessionState::kNoWindow) {
          std::fprintf(stderr, "sheet: closed with escape (window kept)\n");
          session.sheet_options_window = gma2port::SessionState::kNoWindow;
          response_text = "sheet options closed";
          session.set_response(response_text);
          session.response_ok = true;
          redraw();
          break;
        }
        if (session.view == gma2port::SessionState::View::Setup) {
          session.view = gma2port::SessionState::View::Cues;
          session.setup_tab = gma2port::SessionState::SetupTab::Patch;
          session.set_response("Setup closed", true);
          redraw();
          break;
        }
        // An active Preview editor is closed before Escape falls through to Clear: on the desk
        // `Esc` closes the preview, and clearing the programmer instead would destroy staged
        // values while the preview stayed up.
        if (console.preview_loaded()) {
          const auto pv_off = gma2port::parse_command("Off Prvw", summary.attribute_names);
          const auto pv_res = console.apply(pv_off, programmer);
          session.preview_on = console.preview_edit();
          response_text = pv_res.message.empty() ? "Preview closed" : pv_res.message;
          session.set_response(response_text, pv_res.ok);
          std::fprintf(stderr, "preview: closed with escape\n");
          redraw();
          break;
        }
        // An OPEN CELL EDITOR takes Escape next: closing the editor is what Escape means there, and
        // pressing it should not also clear the programmer. That is the difference between dismissing
        // a dialog and destroying the operator's staged values.
        if (session.edit_row >= 0) {
          std::fprintf(stderr, "cell-edit: cancelled (escape)\n");
          session.edit_row = -1;
          session.edit_column = -1;
          session.edit_window = gma2port::SessionState::kNoWindow;
          session.edit_buffer.clear();
          redraw();
          break;
        }
        // A visible floating command field owns Esc before the old desk-wide
        // Clear fallback. Cancel its shared pending input, not the programmer
        // or the overlay itself (the latter closes only by X or navigation).
        if(overlay_visible()){
          if(!line.empty()){line.clear();session.set_response("Command cancelled",true);}
          std::fprintf(stderr,"command-overlay: Esc screen=%d (kept open)\n",active_physical);
          redraw();break;
        }
        // Esc is the Clear key on a grandMA, not an exit. Until this change it quit the
        // program outright -- an operator clearing the programmer lost the whole show,
        // which is the single most expensive way this port could differ from the real
        // console. Quitting moved to Ctrl+Q and to the window close button.
        const auto parsed = gma2port::parse_command("Clear", summary.attribute_names);
        auto applied = console.apply_programmer(parsed,programmer);
        const auto console_result = console.apply(parsed, programmer);
        if (!console_result.message.empty()) {
          applied.ok = console_result.ok;
          applied.message = console_result.message;
        }
        clear_visual_selection();
        response_text = applied.message;
        session.set_response(response_text);
        session.response_ok = applied.ok;
        redraw();
      } else if (ks == XK_q && (ev.xkey.state & ControlMask) != 0) {
        // The conventional quit. Checked before the printable-character path so a
        // Ctrl+Q never lands in the command line as a stray character.
        running = false;
      } else if (ks == XK_h && (ev.xkey.state & ControlMask) != 0 && line.text().empty()) {
        // Ctrl+H explicitly requests Highlight. Plain H must remain editable
        // command input even at the start of Help or Highlight.
        const auto parsed = gma2port::parse_command("Highlight", summary.attribute_names);
        auto applied = console.apply_programmer(parsed,programmer);
        const auto console_result = console.apply(parsed, programmer);
        if (!console_result.message.empty()) {
          applied.ok = console_result.ok;
          applied.message = console_result.message;
        }
        response_text = applied.message;
        session.set_response(response_text);
        session.response_ok = applied.ok;
        redraw();
      } else if (ks == XK_Return || ks == XK_KP_Enter) {
        enter_action();
      } else if (ks == XK_BackSpace) {
        // An open editor owns the text keys: Backspace edits the CELL, not the command line, or the
        // two would diverge into a state where the visible buffer and the editable one differ.
        if (session.sheet_option_edit_control >= 0) {
          if (!session.sheet_option_edit_buffer.empty())
            session.sheet_option_edit_buffer.pop_back();
          session.sheet_option_edit_fresh = false;
          redraw();
          break;
        }
        if (session.pool_edit_row >= 0) {
          if (!session.pool_edit_buffer.empty())
            session.pool_edit_buffer.pop_back();
          redraw();
          continue;
        }
        if (session.edit_row >= 0) {
          if (!session.edit_buffer.empty())
            session.edit_buffer.pop_back();
          redraw();
          break;
        }
        line.backspace();
        redraw();
      } else if ((session.sheet_option_edit_control >= 0 || session.pool_edit_row >= 0 ||
                  session.edit_row >= 0 ||
                  (session.fixture_wizard >= 0 && session.wizard_field >= 0)) &&
                 n > 0 && buf[0] >= 32 && buf[0] < 127) {
        if (session.sheet_option_edit_control >= 0) {
          // A numeric field accepts digits only. Letters are refused visibly rather than stored
          // where "12a" would parse as 12 and hide the typo.
          if (buf[0] >= '0' && buf[0] <= '9') {
            if (session.sheet_option_edit_fresh) {
              session.sheet_option_edit_buffer.clear();
              session.sheet_option_edit_fresh = false;
            }
            if (session.sheet_option_edit_buffer.size() < 4)
              session.sheet_option_edit_buffer.push_back(buf[0]);
          }
          std::fprintf(stderr, "sheet-edit: buffer=\"%s\"\n",
                       session.sheet_option_edit_buffer.c_str());
          redraw();
          continue;
        }
        // §A1: printable input goes into whichever element editor is OPEN. The pool element editor has
        // its own buffer, and routing a typed letter to the command line would leave the editor
        // showing something the operator never wrote.
        if (session.fixture_wizard >= 0 && session.wizard_field >= 0 &&
            static_cast<std::size_t>(session.wizard_field) < gma2port::kWizardFieldCount) {
          // §B3: a wizard field takes typed text. Without this the seven fields could be selected and
          // never filled -- a form that cannot be filled is not a form.
          session.wizard_values[static_cast<std::size_t>(session.wizard_field)].push_back(buf[0]);
          std::fprintf(stderr, "wizard: field %d buffer=\"%s\"\n", session.wizard_field,
                       session.wizard_values[static_cast<std::size_t>(session.wizard_field)].c_str());
          redraw();
          continue;
        }
        if (session.pool_edit_row >= 0) {
          session.pool_edit_buffer.push_back(buf[0]);
          std::fprintf(stderr, "pool-edit: buffer=\"%s\"\n", session.pool_edit_buffer.c_str());
          redraw();
          continue;
        }
        // Printable input goes into the OPEN EDITOR when one is open. Placed before the command-line
        // path so a typed "7" edits the cell rather than starting a new command.
        if (session.edit_fresh) {
          // First keystroke after opening REPLACES the shown value: the editor opens with the current
          // value selected. Appending is what made a rename come out as "H/L + PresetNEW".
          session.edit_buffer.clear();
          session.edit_fresh = false;
        }
        session.edit_buffer.push_back(buf[0]);
        std::fprintf(stderr, "cell-edit: buffer=\"%s\"\n", session.edit_buffer.c_str());
        redraw();
        break;
      } else if (ks == XK_Delete) {
        line.delete_forward();
        redraw();
      } else if (ks == XK_Left) {
        line.move_left();
        redraw();
      } else if (ks == XK_Right) {
        line.move_right();
        redraw();
      } else if (ks == XK_Up) {
        // Up/Down walk command history when a command is being typed, and move
        // the cue browser when the command line is empty. Without this split the
        // console's own history keys would fight the show browser.
        if (line.empty()) {
          browser.move(-1);
        } else {
          line.history_prev();
        }
        redraw();
      } else if (ks == XK_Down) {
        if (line.empty()) {
          browser.move(1);
        } else {
          line.history_next();
        }
        redraw();
      } else if (ks == XK_Page_Up) {
        browser.move_page(-page);
        redraw();
      } else if (ks == XK_Page_Down) {
        browser.move_page(page);
        redraw();
      } else if (ks == XK_Home) {
        line.move_home();
        redraw();
      } else if (ks == XK_End) {
        line.move_end();
        redraw();
      } else if (ks == XK_Tab) {
        // Tab filters the cue browser by the typed text: a small, honest
        // convenience that does not pretend to be the console's full syntax
        // completion.
        browser.set_filter(line.text());
        redraw();
      } else if (n > 0 && buf[0] >= 0x20 && buf[0] != 0x7F) {
        line.insert(std::string(buf, static_cast<std::size_t>(n)));
        redraw();
      }
      break;
    }
    case ButtonPress: {
      if(native_profile_pending){native_picker_click(ev.xbutton.button,ev.xbutton.x,ev.xbutton.y);redraw();break;}
      if(stage6_path&&stage6_path->host==active_physical){const auto r=stage6_path_rect();if(ev.xbutton.button==Button1&&r.contains(ev.xbutton.x,ev.xbutton.y)&&ev.xbutton.y>=r.y+80){if(ev.xbutton.x<r.x+r.w/2)submit_stage6_path();else stage6_path.reset();}redraw();break;}

      if(ui.theme().external_playback()&&(ev.xbutton.button==Button4||ev.xbutton.button==Button5))break;
      if (backup.visible()) {
        const auto revision = console.load_revision();
        if (ev.xbutton.button == Button4) backup.scroll(-1);
        else if (ev.xbutton.button == Button5) backup.scroll(1);
        else if (ev.xbutton.button == Button1)
          backup.click(win.width, win.height, ev.xbutton.x, ev.xbutton.y, console, programmer,ui.theme());
        if(backup.take_navigation()==gma2port::BackupNavigation::Setup){session.view=gma2port::SessionState::View::Setup;session.setup_tab=gma2port::SessionState::SetupTab::Patch;}
        if (console.load_revision() != revision) {
          clear_visual_selection();
          session.dialog = gma2port::DialogKind::Closed;
          session.edit_fixture = 0;
          session.preview_on = false;
          session.highlight_on = false;
          session.edit_row = -1;
          session.pool_edit_row = -1;
        }
        session.set_response(backup.status(), backup.status_ok());
        redraw();
        break; // a click on or outside the modal must never hit underlying controls
      }

      if(session.fixture_wizard_open) {
        using namespace gma2port;
        if(ev.xbutton.button==Button1){
          const int mx=ev.xbutton.x,my=ev.xbutton.y;
          const auto lay=fixture_wizard_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
          const auto key=console_key_at(ui.theme(),mx,my,lay.box);
          std::string_view hardware=key==ConsolePanel::kNoKey?"":ConsolePanel::keys()[key].label;
          if(lay.cancel.contains(mx,my)||hardware=="Esc"){session.fixture_wizard_open=false;session.fixture_wizard_focus=-1;session.setup_tab=SessionState::SetupTab::Schedule;}
          else if(lay.apply.contains(mx,my)||hardware=="Please")apply_fixture_wizard();
          else if(lay.fields[0].contains(mx,my)){session.fixture_wizard_open=false;session.fixture_wizard_focus=-1;}
          else {
            for(std::size_t i=1;i<lay.fields.size();++i)if(lay.fields[i].contains(mx,my)){
              session.fixture_wizard_focus=static_cast<int>(i);session.fixture_wizard_replace=true;
            }
            if(hardware.size()==1&&((hardware[0]>='0'&&hardware[0]<='9')||hardware[0]=='.'))wizard_input(hardware);
          }
        }
        redraw();break;
      }
      if(session.preset_scope_open){
        using namespace gma2port;
        const auto lay=preset_scope_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
        const int x=ev.xbutton.x,y=ev.xbutton.y;
        if(ev.xbutton.button==Button1){
          if(lay.close.contains(x,y)){
            session.preset_scope_open=false;session.pending_preset_scope=PresetScope::Legacy;line.clear();
          }else if(lay.selective.contains(x,y)||lay.global.contains(x,y)){
            session.pending_preset_scope=lay.selective.contains(x,y)?PresetScope::Selective:PresetScope::Global;
            session.preset_scope_open=false;
            session.set_response("Click empty typed preset cell to store selected scope",true);
            std::fprintf(stderr,"preset-scope: selected %s\n",session.pending_preset_scope==PresetScope::Selective?"selective":"global");
          }
        }
        redraw();break;
      }
      if(session.pool_edit_row>=0){
        const auto box=gma2port::pool_label_rect(gma2port::ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
        const auto key=console_key_at(ui.theme(),ev.xbutton.x,ev.xbutton.y,box);
        if(key!=gma2port::ConsolePanel::kNoKey && ev.xbutton.button==Button1){
          const std::string_view hardware=gma2port::ConsolePanel::keys()[key].label;
          if(hardware=="Please")enter_action();
          else if(hardware=="Command Overlay")set_command_overlay(!session.command_wing_open,"nav");
          else if(hardware=="Esc"){session.pool_edit_row=-1;session.pool_edit_buffer.clear();}
        }
        redraw();break;
      }
      if(session.pool_options_type>=0){
        using namespace gma2port;
        const auto lay=pool_options_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
        if(ev.xbutton.button==Button1){
          if(lay.close.contains(ev.xbutton.x,ev.xbutton.y))session.pool_options_type=-1;
          else for(std::size_t i=0;i<lay.colors.size();++i) if(lay.colors[i].contains(ev.xbutton.x,ev.xbutton.y)){
            session.preset_frame_colors[static_cast<std::size_t>(session.pool_options_type)]=pool_frame_palette[i];
            std::fprintf(stderr,"pool-options: type=%d frame=%06x\n",session.pool_options_type,pool_frame_palette[i]);
          }
        }
        redraw();break;
      }
      if(session.color_picker_open){
        using namespace gma2port;
        const int mx=ev.xbutton.x,my=ev.xbutton.y;
        const auto lay=color_picker_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
        if(ev.xbutton.button==Button1){
          if(lay.close.contains(mx,my)){session.color_picker_open=false;session.color_picker_drag=-1;}
          else {
            bool handled=false;
            for(std::size_t i=0;i<lay.modes.size();++i)if(lay.modes[i].contains(mx,my)){
              handled=true;session.color_picker_drag=-1;
              if(i<2){session.color_picker_fader=i==0;
                std::fprintf(stderr,"color-picker: mode=%s\n",picker_mode_names[i]);}
              else session.color_picker_notice=std::string(picker_mode_names[i])+": not implemented";
            }
            if(!handled&&session.color_picker_fader){
              for(std::size_t i=0;i<lay.spaces.size();++i)if(lay.spaces[i].contains(mx,my)){
                session.color_picker_space=static_cast<PickerFaderSpace>(i);
                std::fprintf(stderr,"color-picker: fader-space=%s\n",picker_space_names[i]);handled=true;break;
              }
              if(!handled&&session.color_picker_targets.applicable){
                for(std::size_t i=0;i<lay.faders.size();++i)if(lay.faders[i].contains(mx,my)){
                  session.color_picker_drag=static_cast<int>(i);
                  if(const auto next=picker_fader_edit(session.color_picker_hsb,session.color_picker_space,i,
                        1-picker_fraction(my,lay.faders[i].y,lay.faders[i].h)))color_picker_apply(*next);
                }
              }
            }else if(!handled&&session.color_picker_targets.applicable){
              if(lay.palette.contains(mx,my))color_picker_apply(picker_palette_value(lay.palette,mx,my,session.color_picker_hsb.brightness));
              else if(lay.brightness.contains(mx,my)){
                auto hsb=session.color_picker_hsb;hsb.brightness=1-picker_fraction(my,lay.brightness.y,lay.brightness.h);
                color_picker_apply(hsb);
              }
            }
          }
        }
        redraw();break;
      }
      if(session.focus_window<session.windows.size()){
        using W=gma2port::SessionState::WindowType;const auto cell=session.focus_window;const auto& editor=session.stage6_windows[cell];
        if((session.windows[cell]==W::Agenda&&editor.agenda.editing)||(session.windows[cell]==W::PixelMapper&&editor.pixel.editing!=gma2port::PixelEditKind{})){
          (void)route_stage5_pointer(ev.xbutton.x,ev.xbutton.y,ev.xbutton.button);redraw();break;
        }
      }
      if(gma2port::timer_editor_active(session)&&route_stage5_pointer(ev.xbutton.x,ev.xbutton.y,ev.xbutton.button))break;
      if(gma2port::selection_editor_active(session)&&route_stage5_pointer(ev.xbutton.x,ev.xbutton.y,ev.xbutton.button))break;
      if(session.attribute_calculator_open) {
        using namespace gma2port;
        const int mx=ev.xbutton.x,my=ev.xbutton.y;
        const auto lay=attribute_calculator_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
        const int max_scroll=std::max(0,static_cast<int>(session.attribute_calculator.choices.size())-12);
        if(ev.xbutton.button==Button4||ev.xbutton.button==Button5)
          session.attribute_calculator_scroll=std::clamp(session.attribute_calculator_scroll+(ev.xbutton.button==Button4?-1:1),0,max_scroll);
        else if(ev.xbutton.button==Button1){
          const auto key=console_key_at(ui.theme(),mx,my,lay.box);
          std::string_view hardware=key==ConsolePanel::kNoKey?"":ConsolePanel::keys()[key].label;
          if(lay.close.contains(mx,my)||hardware=="Esc")session.attribute_calculator_open=false;
          else if(lay.please.contains(mx,my)||hardware=="Please")calculator_apply_numeric();
          else if(lay.previous.contains(mx,my)||lay.next.contains(mx,my))session.attribute_calculator_scroll=std::clamp(session.attribute_calculator_scroll+(lay.previous.contains(mx,my)?-12:12),0,max_scroll);
          else {
            for(std::size_t i=0;i<lay.keys.size();++i)if(lay.keys[i].contains(mx,my))hardware=attribute_calc_keys[i];
            if(hardware=="<"){if(!session.attribute_calculator_input.empty())session.attribute_calculator_input.pop_back();}
            else if(hardware.size()==1&&((hardware[0]>='0'&&hardware[0]<='9')||hardware[0]=='.')&&session.attribute_calculator_input.size()<12)
              session.attribute_calculator_input.append(hardware);
            else for(std::size_t i=0;i<lay.choices.size();++i)if(lay.choices[i].contains(mx,my))
              calculator_select(static_cast<std::size_t>(session.attribute_calculator_scroll)+i);
          }
        }
        redraw();break;
      }
      if(session.store_view_dialog) {
        using namespace gma2port;
        if(ev.xbutton.button==Button1){
          const int mx=ev.xbutton.x,my=ev.xbutton.y;
          const auto lay=store_view_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
          const auto key=console_key_at(ui.theme(),mx,my,lay.box);
          const std::string_view hardware=key==ConsolePanel::kNoKey?"":ConsolePanel::keys()[key].label;
          if(lay.close.contains(mx,my)||hardware=="Esc"){session.store_view_dialog=false;session.rename_view_id=0;}
          else if(lay.please.contains(mx,my)||hardware=="Please")apply_store_view();
          else if(lay.name.contains(mx,my))session.store_name_selected=true;
          else if(!session.rename_view_id&&lay.all.contains(mx,my))session.store_view_screens.fill(true);
          else if(!session.rename_view_id)for(std::size_t i=0;i<lay.screen.size();++i)
            if(lay.screen[i].contains(mx,my))session.store_view_screens[i]=!session.store_view_screens[i];
        }
        redraw();break;
      }

      if (session.basic_window_menu_open) {
        using namespace gma2port;
        if(ev.xbutton.button==Button1) {
          const int mx=ev.xbutton.x,my=ev.xbutton.y;
          const auto lay=basic_window_menu_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
          if(lay.close.contains(mx,my)) {
            session.basic_window_menu_open=false;
            session.basic_window_notice.clear();
            std::fprintf(stderr,"basic-window: cancelled (X)\n");
          } else if(lay.clear.contains(mx,my)) {
            session.windows.fill(SessionState::WindowType::Empty);
            session.set_stage_settings({});
            session.focus_window=SessionState::kNoWindow;
            session.sheet_options_window=SessionState::kNoWindow;
            session.basic_window_menu_open=false;
            session.basic_window_notice.clear();
            session.set_response("Cleared current screen windows only",true);
            std::fprintf(stderr,"basic-window: cleared active screen=%d\n",static_cast<int>(session.screen_view));
          } else if(const int tab=basic_window_tab_at(lay,mx,my);tab>=0) {
            session.basic_window_tab=static_cast<BasicWindowTab>(tab);
            session.basic_window_notice.clear();
            std::fprintf(stderr,"basic-window: tab=%d\n",tab);
          } else if(const int item=basic_window_item_at(lay,session.basic_window_tab,mx,my);item>=0) {
            const auto entry=basic_window_items(session.basic_window_tab)[static_cast<std::size_t>(item)];
            if(!entry.type) {
              session.basic_window_notice=std::string(entry.label)+": not implemented";
              std::replace(session.basic_window_notice.begin(),session.basic_window_notice.end(),'\n',' ');
              std::fprintf(stderr,"basic-window: unavailable %d\n",item);
            } else {
              const auto it=std::find(session.windows.begin(),session.windows.end(),SessionState::WindowType::Empty);
              if(it==session.windows.end()) {
                session.basic_window_notice="All six cells in use; delete a window or Clear Screen";
              } else {
                const auto cell=static_cast<std::size_t>(it-session.windows.begin());
                const auto result=dispatch_command(parse_command("Window "+std::to_string(cell+1)+" "+entry.type,summary.attribute_names),session,console,programmer);
                if(result.ok) {
                  session.basic_window_menu_open=false;
                  session.basic_window_notice.clear();
                  new_frame_anchor=std::pair<int,int>{basic_menu_x,basic_menu_y};
                  if(session.windows[cell]==SessionState::WindowType::StageView &&
                     stage_preview_output_safe(session.protocol)) {
                    const auto& geo=stage_geometry_for_current();
                    const auto scene=stage_3d_scene(console,programmer.selection_kind()==ObjectKind::Fixture?programmer.selection():std::vector<int>{});
                    stage_preview_action(session.stage_preview,session.stage_preview.enabled?StagePreviewButton::Fit:StagePreviewButton::Mode,geo,scene);
                    std::fprintf(stderr,"basic-window: opened Stage with native 3D\n");
                  }
                  std::fprintf(stderr,"basic-window: created cell=%zu type=%s\n",cell+1,entry.type);
                } else session.basic_window_notice=result.message;
              }
            }
          }
        }
        redraw();
        break; // even clicks outside or scrolls cannot hit any underlying desk controls
      }

      if(session.edit_row>=0 && session.edit_column>=0 && session.edit_window<gma2port::SessionState::kWindowCells
         && gma2port::cue_column_editor(gma2port::cue_column_at(static_cast<std::size_t>(session.edit_column)))==gma2port::CellEditor::Choice){
        using namespace gma2port;
        if(ev.xbutton.button==Button1){
          const auto slot=visible_slot_of(session,session.edit_window);
          const auto body=Workspace::window_body_rect(win.width,win.height,ui.theme(),slot,visible_window_count(session));
          const int ew=std::min(body.w-8,260),eh=26+static_cast<int>(kTriggerChoiceCount)*17;
          const int ex=body.x+4,ey=std::min(body.y+30,body.y+body.h-eh-2),mx=ev.xbutton.x,my=ev.xbutton.y;
          if(mx>=ex&&mx<ex+ew&&my>=ey+20&&my<ey+20+static_cast<int>(kTriggerChoiceCount)*17){
            const auto idx=static_cast<std::size_t>((my-ey-20)/17);
            session.edit_buffer=trigger_choice_name(idx);session.edit_fresh=false;enter_action();
          }
        }
        break;
      }
      const bool wing_hit=overlay_visible()&&
        gma2port::ConsolePanel::overlay_rect(win.width,win.height,ui.theme()).contains(ev.xbutton.x,ev.xbutton.y);
      // Clicking an exposed hardware/command field or a floating Overlay
      // ends an object-note / stored-cue cell typing session. An armed manual
      // Info object pick is independent and survives changing hosts.
      if(session.focus_window<session.windows.size()){
        const auto cell=session.focus_window;const auto slot=gma2port::visible_slot_of(session,cell);
        const auto frame=window_frames.frame(slot).rect();
        if(wing_hit||!frame.contains(ev.xbutton.x,ev.xbutton.y)){
          gma2port::info_blur_editor(session.info_windows[cell]);session.info_windows[cell].link_menu_open=false;
          session.sequence_windows[cell].editing.reset();session.sequence_windows[cell].edit_buffer.clear();gma2port::monitor_cancel_transient(session.monitor_windows[cell]);
        }
      }
      if(wing_hit&&ev.xbutton.button!=Button1)break;
      if (!wing_hit&&session.view == gma2port::SessionState::View::Setup) {
        auto area = gma2port::Workspace::window_area_rect(win.width, win.height, ui.theme());
        if(session.setup_tab==gma2port::SessionState::SetupTab::Patch){const auto panel=gma2port::command_dialog_rect(win.width,win.height,ui.theme());if(!panel.empty())area=panel;}
        if (ev.xbutton.x >= area.x && ev.xbutton.x < area.x + area.w &&
            ev.xbutton.y >= area.y && ev.xbutton.y < area.y + area.h) {
          if (ev.xbutton.button == Button1) {
            (void)setup_click(area, ev.xbutton.x, ev.xbutton.y, gma2port::SessionState::kNoWindow);
            redraw();
          } else if ((ev.xbutton.button == Button4 || ev.xbutton.button == Button5) &&
                     session.setup_tab == gma2port::SessionState::SetupTab::Types) {
            const auto layout = gma2port::fixture_catalog_layout(
                gma2port::setup_content_rect(area.x,area.y,area.w,area.h));
            const int delta = ev.xbutton.button == Button4 ? -1 : 1;
            if (!session.setup_type_detail_id.empty()) {
              session.setup_type_detail_scroll = gma2port::fixture_catalog_scroll(
                  session.setup_type_detail_scroll, delta,
                  gma2port::fixture_catalog_detail_rows(session.setup_type_detail_id).size(), layout.visible);
            } else {
              const auto total = session.setup_type_diagnostics ? session.fixture_library_diagnostics.size()
                  : gma2port::fixture_catalog_entries(session.setup_type_query, summary.fixture_types).size();
              session.setup_type_scroll = gma2port::fixture_catalog_scroll(session.setup_type_scroll,
                  delta, total, layout.visible);
            }
            redraw();
          }
          break;
        }
      }
      // ---- pool wheel scrolling (§B4) ----------------------------------------------
      //
      // Checked FIRST so the wheel cannot be eaten by a band hit test underneath. Without it a pool
      // taller than its window is unreadable past the fold: this show has 31 presets and the window
      // shows 15 rows, so the fixture rows could not be reached at all.
      if (ev.xbutton.button == Button4 || ev.xbutton.button == Button5) {
        // §A3: the Sheet Options list can be longer than its dialog. Scrolling it with the wheel is
        // the only way its tail can be reached, so this is checked before the pool wheel below -- a
        // wheel event over an open options dialog must scroll the LIST, not a pool behind it.
        if (session.sheet_options_window != gma2port::SessionState::kNoWindow) {
          const std::size_t scell = session.sheet_options_window;
          // Wheel does not scroll the list while the numeric field owns input.
          if (session.sheet_option_edit_control >= 0)
            break;
          const auto& sst = session.sheet_options[scell];
          std::size_t tn = 0;
          const auto* stabs = gma2port::sheet_tabs(sst.kind(), tn);
          const std::size_t cnt =
              sst.active_tab < tn ? stabs[sst.active_tab].control_count : 0;
          const int step = (ev.xbutton.button == Button4) ? -1 : 1;
          // Clamp the wheel to the LAST FULL PAGE the renderer can show, using the same geometry:
          // the old bound was cnt-1, so the list could scroll past its last page and paint rows
          // that did not match the row a click would resolve.
          const std::size_t shown_w = visible_window_count(session);
          const gma2port::Theme th_w = ui.theme();
          auto cr_w = gma2port::Workspace::window_body_rect(win.width, win.height, th_w, 0,
                                                            shown_w);
          {
            std::size_t sl_w = 0;
            for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells && i <= scell; ++i) {
              if (session.windows[i] == gma2port::SessionState::WindowType::Empty)
                continue;
              if (i == scell) {
                cr_w = gma2port::Workspace::window_body_rect(win.width, win.height, th_w, sl_w,
                                                             shown_w);
                break;
              }
              ++sl_w;
            }
          }
          const auto lay_w = gma2port::sheet_options_layout(cr_w.x, cr_w.y, cr_w.w, cr_w.h);
          const int vis_w = gma2port::sheet_visible_rows(lay_w, cr_w.h);
          const int max_scroll =
              cnt > 0 && vis_w > 0
                  ? std::max(0, static_cast<int>(cnt) - vis_w)
                  : 0;
          const int next = std::max(0, std::min(static_cast<int>(sst.row_scroll) + step, max_scroll));
          if (cnt > 0 && next != static_cast<int>(sst.row_scroll)) {
            session.sheet_options[scell].row_scroll = static_cast<std::size_t>(next);
            std::fprintf(stderr, "sheet-wheel: scroll=%d\n", next);
            redraw();
          }
          break; // an open Sheet Options dialog owns the wheel even on its last/first page
        }
        if(route_stage5_pointer(ev.xbutton.x,ev.xbutton.y,ev.xbutton.button))break;
        bool stage_wheel_consumed = false;
        if (session.stage_preview.enabled &&
            session.view != gma2port::SessionState::View::Setup &&
            session.has_workspace() &&
            session.dialog == gma2port::DialogKind::Closed && session.edit_fixture <= 0) {
          const int px = ev.xbutton.x, py = ev.xbutton.y;
          const auto shown = visible_window_count(session);
          const int hit = window_frames.size() ? window_frames.body_at(px,py)
              : gma2port::Workspace::window_at(win.width,win.height,ui.theme(),shown,px,py);
          if (hit >= 0) {
            std::size_t slot = 0;
            for (std::size_t cell=0; cell<session.windows.size(); ++cell) {
              if (session.windows[cell]==gma2port::SessionState::WindowType::Empty) continue;
              if (slot++ != static_cast<std::size_t>(hit)) continue;
              if (session.windows[cell]==gma2port::SessionState::WindowType::StageView) {
                const auto f=window_frames.frame(static_cast<std::size_t>(hit));
                const auto body=f.empty()
                    ? gma2port::Workspace::window_body_rect(win.width,win.height,ui.theme(),
                                                          static_cast<std::size_t>(hit),shown)
                    : gma2port::Rect{f.x,f.y+18,f.w,f.h-18};
                if (gma2port::stage_preview_layout(body).viewport.contains(px,py)) {
                  if(prepare_stage_camera(cell)){
                    const auto previous=session.stage_preview.camera;
                    gma2port::stage_3d_zoom(session.stage_preview.camera,ev.xbutton.button==Button4?1.f:-1.f);
                    const auto result=commit_stage_camera(cell,previous);session.set_response(result.message,result.ok);
                    std::fprintf(stderr,"stage-3d: wheel zoom distance=%.2f\n",session.stage_preview.camera.distance);
                  }
                  redraw();
                  // Consume before other windows' wheel branches.
                  stage_wheel_consumed = true;
                }
              }
              break;
            }
          }
        }
        if (stage_wheel_consumed) break;
        // §A2: the Fixture Sheet is longer than its window on every real rig (theatre_demo_show has 33
        // patched fixtures against ~11 visible rows), so a sheet without a wheel cannot reach most of
        // its own data. Checked BEFORE the pool wheel on purpose: the pool branch accepts every Button5
        // unconditionally (`pool_scroll > 0 || button == Button5`), so anything below it can never see a
        // wheel-down at all -- measured, the sheet stayed on row 1 through three wheel clicks.
        // §A3 Tools ScrollBar vertical: the Sequence Executor Sheet's wheel scrolls its cue rows
        // when the scrollbar option is on.
        if (session.sheet_scrollbar_vertical &&
            session.focus_window != gma2port::SessionState::kNoWindow &&
            static_cast<std::size_t>(session.focus_window) < session.windows.size() &&
            session.windows[static_cast<std::size_t>(session.focus_window)] ==
                gma2port::SessionState::WindowType::CueSheet) {
          const int step = (ev.xbutton.button == Button4) ? -1 : 1;
          const int max_rows = static_cast<int>(summary.cues.size());
          const int next = std::max(0, std::min(session.cue_scroll + step, max_rows));
          if (next != session.cue_scroll) {
            session.cue_scroll = next;
            std::fprintf(stderr, "cue-wheel: scroll=%d\n", next);
            redraw();
            break;
          }
        }
        // §A5 Tools ScrollBar vertical: the DMX grid's wheel scrolls its channel rows when the
        // scrollbar option is on. Same row-offset model as the sheets; clamped to the grid's own
        // overflow computed by dmx_grid_metrics().
        if (session.sheet_scrollbar_vertical &&
            session.focus_window != gma2port::SessionState::kNoWindow &&
            static_cast<std::size_t>(session.focus_window) < session.windows.size() &&
            session.windows[static_cast<std::size_t>(session.focus_window)] ==
                gma2port::SessionState::WindowType::Dmx) {
          std::size_t slotw = 0;
          for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
            if (session.windows[i] == gma2port::SessionState::WindowType::Empty)
              continue;
            if (i == session.focus_window)
              break;
            ++slotw;
          }
          const auto shownw = visible_window_count(session);
          gma2port::Rect bodyw;
          const auto fw = window_frames.frame(slotw);
          if (!fw.empty())
            bodyw = gma2port::Rect{fw.x, fw.y + 18, fw.w, fw.h - 18};
          if (bodyw.empty())
            bodyw = gma2port::Workspace::window_body_rect(win.width, win.height, ui.theme(), slotw, shownw);
          const auto dg = gma2port::dmx_grid_metrics(bodyw.w, bodyw.h, session.dmx_columns,
                                                     session.sheet_font_size);
          const int max_scroll = std::max(0, dg.total_rows - dg.visible_rows);
          const int step = (ev.xbutton.button == Button4) ? -1 : 1;
          const int next = std::max(0, std::min(session.dmx_scroll + step, max_scroll));
          if (next != session.dmx_scroll) {
            session.dmx_scroll = next;
            std::fprintf(stderr, "dmx-wheel: scroll=%d\n", next);
            redraw();
            break;
          }
        }
        // §A3 Tools ScrollBar vertical: the Channel Sheet's wheel scrolls its rows when the
        // scrollbar option is on (the sheet has no scroll otherwise, so this is the only way its
        // rows past the fold are reachable).
        if (session.sheet_scrollbar_vertical &&
            session.focus_window != gma2port::SessionState::kNoWindow &&
            static_cast<std::size_t>(session.focus_window) < session.windows.size() &&
            session.windows[static_cast<std::size_t>(session.focus_window)] ==
                gma2port::SessionState::WindowType::ChannelSheet) {
          const int step = (ev.xbutton.button == Button4) ? -1 : 1;
          const int rows = static_cast<int>(gma2port::channel_visible_rows(session, summary).size());
          std::size_t slotc = 0;
          for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
            if (session.windows[i] == gma2port::SessionState::WindowType::Empty)
              continue;
            if (i == static_cast<std::size_t>(session.focus_window))
              break;
            ++slotc;
          }
          const auto cf = window_frames.frame(slotc);
          gma2port::Rect cbody;
          if (!cf.empty())
            cbody = gma2port::Rect{cf.x, cf.y + 18, cf.w, cf.h - 18};
          if (cbody.empty())
            cbody = gma2port::Workspace::window_body_rect(win.width, win.height, ui.theme(),
                                                          slotc, visible_window_count(session));
          const int cbar = gma2port::sheet_bars_height(
              session, static_cast<int>(gma2port::SessionState::WindowType::ChannelSheet));
          const int ceff = (cbar > 0 && cbody.h > cbar) ? cbody.h - cbar : cbody.h;
          const auto cgrid_w = gma2port::channel_sheet_grid(
              cbody.w, ceff, session.channel_display.columns, session.sheet_font_size);
          const int max_scroll = std::max(0, rows - cgrid_w.total_cells());
          const int next = std::max(0, std::min(session.channel_scroll + step, max_scroll));
          if (next != session.channel_scroll) {
            session.channel_scroll = next;
            std::fprintf(stderr, "channel-wheel: scroll=%d\n", next);
            redraw();
            break;
          }
        }
        if (session.focus_window != gma2port::SessionState::kNoWindow &&
            static_cast<std::size_t>(session.focus_window) < session.windows.size() &&
            session.windows[static_cast<std::size_t>(session.focus_window)] ==
                gma2port::SessionState::WindowType::FixtureSheet) {
          const int step = (ev.xbutton.button == Button4) ? -1 : 1;
          // Clamp to the VISIBLE rows the sheet shows (sorted/filtered) and the rows its body can
          // fit; the old bound was patched_count-1, so the wheel scrolled past the last page.
          const int patched = static_cast<int>(gma2port::fixture_visible_rows(session, summary).size());
          std::size_t slotf = 0;
          for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
            if (session.windows[i] == gma2port::SessionState::WindowType::Empty)
              continue;
            if (i == static_cast<std::size_t>(session.focus_window))
              break;
            ++slotf;
          }
          const auto ff = window_frames.frame(slotf);
          gma2port::Rect fbody;
          if (!ff.empty())
            fbody = gma2port::Rect{ff.x, ff.y + 18, ff.w, ff.h - 18};
          if (fbody.empty())
            fbody = gma2port::Workspace::window_body_rect(win.width, win.height, ui.theme(),
                                                          slotf, visible_window_count(session));
          const int fbar = gma2port::sheet_bars_height(
              session, static_cast<int>(gma2port::SessionState::WindowType::FixtureSheet));
          const int feff = (fbar > 0 && fbody.h > fbar) ? fbody.h - fbar : fbody.h;
          const auto flay_w = gma2port::fixture_sheet_layout(fbody.y, feff, session.sheet_font_size);
          const int max_scroll = std::max(0, patched - flay_w.max_rows);
          const int next = std::max(0, std::min(session.fixture_scroll + step, max_scroll));
          if (next != session.fixture_scroll) {
            session.fixture_scroll = next;
            std::fprintf(stderr, "fixture-wheel: scroll=%d\n", next);
            redraw();
            break;
          }
        }
        if(session.focus_window<session.windows.size()&&session.windows[session.focus_window]==gma2port::SessionState::WindowType::ViewPool){
          const int last=session.user_views.views().empty()?1:session.user_views.views().rbegin()->first;
          const auto f=window_frames.frame(visible_slot_of(session,session.focus_window));
          const auto grid=gma2port::pool_grid_layout({f.x,f.y+18,f.w,f.h-18},session.pool_grid_for(session.focus_window));const int step=ev.xbutton.button==Button4?-std::max(1,grid.columns):std::max(1,grid.columns);
          auto& scroll=session.window_pool_scroll[session.focus_window];scroll=std::clamp(scroll+step,0,std::max(0,last-std::max(1,grid.slot_count())));redraw();break;
        }
        if (session.focus_window != gma2port::SessionState::kNoWindow &&
            static_cast<std::size_t>(session.focus_window) < session.windows.size() &&
            session.windows[static_cast<std::size_t>(session.focus_window)] ==
                gma2port::SessionState::WindowType::Pool) {
          const std::size_t wcell = static_cast<std::size_t>(session.focus_window);
          const int step = (ev.xbutton.button == Button4) ? -1 : 1;
          // The wheel must not scroll a pool past its last item: the click list only has
          // `items`, and a scroll past the end left an empty window whose offset no click can
          // undo except by scrolling back (audit R3 §4.4: wheel leak). Clamp with the visible
          // pool kind's size and row layout. Per-window scroll: each Pool window keeps its own.
          int pool_total = 0;
          {
            const auto pkind = session.pool_kind_for(wcell);
            std::vector<gma2port::PoolItem> src;
            switch (pkind) {
            case gma2port::PoolKind::Preset:
              src = summary.presets;
              break;
            case gma2port::PoolKind::Group:
              src = summary.groups;
              break;
            case gma2port::PoolKind::Macro:
              src = summary.macros;
              break;
            case gma2port::PoolKind::Sequence:
              src = summary.sequences;
              break;
            case gma2port::PoolKind::Fixture:
              src = summary.fixtures;
              break;
            case gma2port::PoolKind::Effect:
              src = summary.effects;
              break;
            case gma2port::PoolKind::Timer:
              src = timer_pool_items(session);
              break;
            default:
              break;
            }
            pool_total = static_cast<int>(src.size());
          }
          // Only scroll when the window actually holds more rows than it shows. The row capacity
          // comes from the SAME pool_layout() the renderer draws with.
          std::size_t slotw = 0;
          for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
            if (session.windows[i] == gma2port::SessionState::WindowType::Empty)
              continue;
            if (i == wcell)
              break;
            ++slotw;
          }
          gma2port::Rect bodyw;
          const auto fw = window_frames.frame(slotw);
          if (!fw.empty())
            bodyw = gma2port::Rect{fw.x, fw.y + 18, fw.w, fw.h - 18};
          if (bodyw.empty())
            bodyw = gma2port::Workspace::window_body_rect(
                win.width, win.height, ui.theme(), slotw, visible_window_count(session));
          const auto playout = gma2port::pool_layout(bodyw.y, bodyw.h);
          const int pool_max_rows = std::max(1, playout.max_rows);
          const auto grid=gma2port::pool_grid_layout(bodyw,session.pool_grid_for(wcell));
          if(gma2port::is_grid_pool(session.pool_variant_for(wcell))&&session.pool_kind_for(wcell)!=gma2port::PoolKind::Effect) pool_total=session.pool_kind_for(wcell)==gma2port::PoolKind::Group?9999:999;
          const int max_scroll = std::max(0, pool_total -
             (gma2port::is_grid_pool(session.pool_variant_for(wcell))?std::max(1,grid.slot_count()):pool_max_rows));
          const int next =
              std::max(0, std::min(session.pool_scroll_for(wcell) + step, max_scroll));
          if (next != session.pool_scroll_for(wcell)) {
            session.window_pool_scroll[wcell] = next;
            std::fprintf(stderr, "pool-wheel: cell=%zu scroll=%d (total=%d)\n", wcell, next,
                         pool_total);
            redraw();
            break;
          }
        }
      }
      // ---- the new console layout ---------------------------------------------------
      //
      // Handled before the old strips, because the new layout does not draw those strips at all:
      // a click in the console half must never fall through to a keypad that is not on screen.
      //
      // Every branch below either changes session state or inserts text into the command line.
      // Nothing pretends: a key whose command the parser does not know is submitted anyway and the
      // response says so, which is the same honesty the command line has.
      {
        using namespace gma2port;
        const Theme th = ui.theme();
        const int mx = ev.xbutton.x, my = ev.xbutton.y;
        bool handled = false;
        // The command dialog, when open, is the MOST modal thing on screen: it is drawn last, so a
        // click on it must be consumed here before anything underneath can see it. Checked before
        // the Sheet Options dialog for the same reason it is drawn after it.
        // §B2: the Edit Fixture pop-up is drawn LAST and is therefore the most modal thing on
        // screen, so it consumes a click first -- otherwise a press aimed at its own X would edit the
        // sheet cell behind it.
        if (session.edit_fixture > 0) {
          const int ex = win.width / 8;
          const int ey = win.height / 6;
          const int ew = win.width * 3 / 4;
          const int eh = win.height * 2 / 3;
          if (mx >= ex && mx < ex + ew && my >= ey && my < ey + eh) {
            const int hb =
                gma2port::edit_fixture_header_at(ex, ey, ew, mx, my);
            if (hb >= 0) {
              const std::string label = gma2port::edit_fixture_header_label(
                  static_cast<std::size_t>(hb));
              if (label == "X") {
                session.edit_fixture = -1;
                response_text = "Edit Fixture closed";
                session.response_ok = true;
              } else if (label == "Previous") {
                // Walk the fixture list downward, stopping at 1. Moving to a fixture the show does not
                // have would open a pop-up about nothing.
                session.edit_fixture = std::max(1, session.edit_fixture - 1);
                response_text = "Edit Fixture " + std::to_string(session.edit_fixture);
                session.response_ok = true;
              } else {
                session.edit_fixture += 1;
                response_text = "Edit Fixture " + std::to_string(session.edit_fixture);
                session.response_ok = true;
              }
              session.set_response(response_text);
              std::fprintf(stderr, "edit-fixture: header %d '%s' -> %d\n", hb, label.c_str(),
                           session.edit_fixture);
              redraw();
              break;
            }
            // Any other press on the pop-up is consumed: it is modal, and letting it reach the cells
            // underneath is how a modal panel ceases to be modal.
            break;
          }
        }
        if (session.dialog != DialogKind::Closed) {
          const int dx0 = 8;
          const int dy0 = 60;
          const int dw = win.width * 58 / 100 - 16;
          const int dh = win.height - 60 - th.status_bar - 8;
          const auto lay = dialog_layout(dx0, dy0, dw, dh);
          if (mx >= lay.x && mx < lay.x + lay.w && my >= lay.y && my < lay.y + lay.h) {
            // §C2: the header buttons come FIRST. They live in their own band above the rows, so a
            // click there must not fall through to row 0 -- which would activate a command while the
            // user was aiming at Close.
            const int hbi = gma2port::dialog_header_button_at(lay, session.dialog, mx, my);
            if (hbi >= 0) {
              const char* hbl = gma2port::dialog_header_button_label(
                  session.dialog, static_cast<std::size_t>(hbi));
              const std::string label = hbl != nullptr ? hbl : "";
              std::fprintf(stderr, "dialog: header button %d (%s)\n", hbi, label.c_str());
              if (label == "Close") {
                session.dialog = gma2port::DialogKind::Closed;
                session.dialog_selected_row = 0;
                session.assign_executor = gma2port::SessionState::kNoExecutor;
                response_text = "Assign Menu closed";
                session.set_response(response_text);
                session.response_ok = true;
              } else {
                // The other three have no backend yet. Say so by NAME instead of pretending the press
                // did something: a header button that silently ignores a click is the decorative
                // control the spec rejects.
                response_text = label + ": not implemented in this port";
                session.set_response(response_text);
                session.response_ok = false;
              }
              redraw();
              break;
            }
            // Row selection, using the same geometry the renderer uses.
            const int row = (my - lay.rows_top) / lay.row_h;
            if (my >= lay.rows_top && row >= 0 && row < lay.max_rows) {
              // FIRST click on a row selects it, a second click on the SAME row activates it. A
              // single click that both selects and activates would run a command before the user
              // could see which row was under the pointer -- and on Update that means writing to a
              // cue.
              const bool same = session.dialog_selected_row == row;
              session.dialog_selected_row = row;
              if (same) {
                // §C2: choosing a TYPE row switches the object list. The first kAssignTypeCount rows
                // ARE the seven documented types, so the row index is the type index -- no label
                // matching, which would break the moment a label is renamed.
                if (session.dialog == DialogKind::Assign && row >= 0 &&
                    static_cast<std::size_t>(row) < gma2port::kAssignTypeCount) {
                  session.assign_type = static_cast<gma2port::AssignType>(row);
                  if (session.assign_type == AssignType::Empty && session.assign_executor >= 0) {
                    const auto cmd = parse_command("Assign Empty Executor " +
                                                  std::to_string(bank.command_number(static_cast<std::size_t>(session.assign_executor))));
                    const auto result = console.apply(cmd, programmer);
                    session.set_response(result.message, result.ok);
                    redraw();
                    break;
                  }
                  response_text = std::string("Assign type ") +
                                  gma2port::assign_type_name(session.assign_type);
                  session.set_response(response_text);
                  session.response_ok = true;
                  std::fprintf(stderr, "dialog: assign type -> %s\n",
                               gma2port::assign_type_name(session.assign_type));
                  redraw();
                  break;
                }
                const auto drs =
                    dialog_rows(session.dialog, &console, &programmer, session.update_options,
                                session.store_options, session.assign_type, session.assign_executor);
                if (session.dialog == DialogKind::Assign && session.assign_executor >= 0 &&
                    static_cast<std::size_t>(row) < drs.size()) {
                  const auto& picked = drs[static_cast<std::size_t>(row)];
                  std::string text;
                  if(picked.priority_choice)
                    text="Assign Executor "+std::to_string(bank.command_number(static_cast<std::size_t>(session.assign_executor)))+
                         " /Priority = "+executor_priority_name(*picked.priority_choice);
                  else if (picked.button_function)
                    text = std::string("Assign ") + button_function_name(*picked.button_function) +
                           " Executor " + std::to_string(bank.command_number(static_cast<std::size_t>(session.assign_executor)));
                  else if (picked.assign_object_number > 0 && session.assign_type == AssignType::Sequence)
                    text = "Assign Executor " + std::to_string(bank.command_number(static_cast<std::size_t>(session.assign_executor))) +
                           " Sequence " + std::to_string(picked.assign_object_number);
                  if (!text.empty()) {
                    const auto result = console.apply(parse_command(text), programmer);
                    std::fprintf(stderr,"assign-dialog: %s ok=%d %s\n",text.c_str(),result.ok,result.message.c_str());
                    response_text = result.message;
                    session.set_response(response_text, result.ok);
                    redraw();
                    break;
                  }
                }
                if (session.dialog == DialogKind::Update && static_cast<std::size_t>(row)<drs.size() &&
                    drs[static_cast<std::size_t>(row)].update_cue>0) {
                  const auto cmd=update_dialog_command(drs[static_cast<std::size_t>(row)],session.update_options);
                  auto result=dispatch_command(cmd,session,console,programmer);
                  apply_session_command(cmd,"Update",result);
                  session.set_response(result.message,result.ok);
                  session.record_feedback("Update",result.message,result.ok);
                  std::fprintf(stderr,"update-dialog: sequence=%d cue=%d only=%d ok=%d %s\n",
                               drs[static_cast<std::size_t>(row)].update_sequence,
                               drs[static_cast<std::size_t>(row)].update_cue,
                               cmd.cue_only,result.ok,result.message.c_str());
                  if(result.ok) session.dialog=DialogKind::Closed;
                  redraw();
                  break;
                }
                const auto act = activate_dialog_row(
                    session.dialog, drs, static_cast<std::size_t>(row), session.update_options,
                    session.store_options);
                if (act.effect == DialogEffect::Close)
                  session.dialog = DialogKind::Closed;
                if (!act.message.empty()) {
                  response_text = act.message;
                  session.set_response(response_text);
                  session.response_ok = act.effect != DialogEffect::NoOp;
                }
                std::fprintf(stderr, "dialog: activated row %d -> %s\n", row,
                             act.message.empty() ? "(no effect)" : act.message.c_str());
              }
            }
            std::fprintf(stderr, "dialog: click row=%d (%s)\n", row,
                         dialog_kind_title(session.dialog));
            redraw();
            break;
          }
          // Any click outside the panel closes it: the panel is modal, and a modal that cannot be
          // dismissed without a command is a trap.
          session.dialog = DialogKind::Closed;
          redraw();
          break;
        }

        // Top modal dialogs above have precedence. Within the floating panel,
        // only its actual tiles may act; the translucent body is not click-through.
        if(wing_hit){
          if(ConsolePanel::overlay_close_rect(win.width,win.height,th).contains(mx,my)){
            set_command_overlay(false,"X");overlay_drag.active=false;redraw();break;
          }
          if(ConsolePanel::overlay_title_rect(win.width,win.height,th).contains(mx,my)){
            const auto r=ConsolePanel::overlay_rect(win.width,win.height,th);
            overlay_drag={true,mx,my,r.x,r.y};
            std::fprintf(stderr,"command-overlay: drag begin screen=%d\n",active_physical);break;
          }
          if(ConsolePanel::overlay_plus_rect(win.width,win.height,th).contains(mx,my)){
            session.set_response("Command status menu is not implemented",false);redraw();break;
          }
          if(ConsolePanel::overlay_command_rect(win.width,win.height,th).contains(mx,my)){
            std::fprintf(stderr,"command-overlay: command focus screen=%d\n",active_physical);redraw();break;
          }
          const int user=ConsolePanel::overlay_user_key_at(win.width,win.height,th,mx,my);
          if(user){session.set_response("U"+std::to_string(user)+": not implemented",false);
            std::fprintf(stderr,"command-overlay: U%d unsupported screen=%d\n",user,active_physical);redraw();break;}
        }
        // The real overlay's hardware indices enter the SAME dispatcher as
        // ordinary physical keys, preserving shared selection/command/programmer.
        const std::size_t key = console_key_at(th,mx,my);
        if(wing_hit&&key==ConsolePanel::kNoKey)break;
        if (key != ConsolePanel::kNoKey) {
          const auto& k = ConsolePanel::keys()[key];
          session.pressed_console_key = key;
          pressed_overlay_key=wing_hit;
          const std::string label = k.label != nullptr ? k.label : "";
          const std::string text = k.text != nullptr ? k.text : "";
          if(wing_hit)std::fprintf(stderr,"command-overlay: key screen=%d label=%s\n",active_physical,label.c_str());
          if(label=="Store"&&ev.xbutton.button==Button1&&line.empty()){store_press_time=ev.xbutton.time;store_press_overlay=wing_hit;}
          if(label=="Esc"&&wing_hit){
            if(!line.empty()){line.clear();session.set_response("Command cancelled",true);}
            std::fprintf(stderr,"command-overlay: Esc screen=%d (kept open)\n",active_physical);
          } else if (label == "TRACKBALL") {
            std::fprintf(stderr, "console: TRACKBALL (no pointer control in this port)\n");
          } else if (label == "Setup") {
            // Setup is immediate, not text appended to a pending command.
            const auto result = gma2port::dispatch_command(
                gma2port::parse_command("Setup", summary.attribute_names), session, console, programmer);
            response_text = result.message;
            session.set_response(response_text, result.ok);
            std::fprintf(stderr, "console: Setup -> %s ok=%d\n", response_text.c_str(),
                         result.ok ? 1 : 0);
          } else if (label == "Grand Master") {
            // The fader is drawn as a position; a click near the top is full, near the bottom is
            // zero. That is the one gesture a single-click UI can express on a fader.
            //
            // The label compared here used to be "GRAND MASTER". The key table spells it
            // "Grand Master", so this branch NEVER ran: an audit measured clicks on the fader
            // changing 0 pixels and logging "Grand Master -> empty buffer, nothing to submit".
            // The comparison must match the table, and a test pins the table's spelling.
            const Rect r = ConsolePanel::key_rect(win.width, win.height, th, key);
            session.grand_master = ConsolePanel::grand_master_level_at(r, my);
            // The number on screen is not the master. `Console::set_master()` is what SCALES cue
            // output before it reaches the sink; without this call the fader was a label that
            // moved while the DMX frame did not. Both are set: the drawn position and the output.
            console.set_master(static_cast<double>(session.grand_master) / 100.0);
            std::fprintf(stderr, "console: Grand Master %d%% (output master %.2f)\n",
                         session.grand_master, console.master());
          } else if (k.kind == ConsolePanel::KeyKind::Toggle) {
            // These labels come from the key table and are NOT the command words. `Prvw` is the
            // printed key, `Preview` is the command -- comparing the command word meant the toggle
            // logged "Prvw toggled" while changing no state at all (measured: second click diff 0).
            if (label == "Blind")
              session.blind = !session.blind;
            else if (label == "Freeze")
              session.freeze = !session.freeze;
            else if (label == "Prvw") {
              // Prvw is NOT Freeze. On the desk a first press loads the preview (current cue of the
              // selected executor) and `Prvw` again toggles the Preview editor on/off; `Esc` or
              // `Off Prvw` closes it. Both go through the same parser/Console path as the typed
              // command, so the key and the command line cannot disagree.
              const std::string cmd_text =
                  console.preview_loaded() ? "PreviewEdit" : "Preview";
              const auto pv = gma2port::parse_command(cmd_text, summary.attribute_names);
              const auto pv_prog = console.apply_programmer(pv,programmer);
              const auto pv_res = console.apply(pv, programmer);
              session.preview_on = console.preview_edit();
              if (!pv_res.message.empty()) {
                session.set_response(pv_res.message, pv_res.ok);
                std::fprintf(stderr, "console: Prvw (%s) -> %s (preview_edit=%d)\n",
                             cmd_text.c_str(), pv_res.message.c_str(),
                             session.preview_on ? 1 : 0);
              } else {
                session.set_response(pv_prog.message, pv_prog.ok);
                std::fprintf(stderr, "console: Prvw (%s) -> preview_edit=%d\n",
                             cmd_text.c_str(), session.preview_on ? 1 : 0);
              }
            }
            else if (label == "Highlt" || label == "Solo") {
              // These are view-mode keys, not text appended to a pending command. Use the same
              // dispatch path as typed Highlight/Solo, preserving an unrelated command buffer.
              const auto parsed = gma2port::parse_command(label == "Solo" ? "Solo" : "Highlight",
                                                         summary.attribute_names);
              const auto result = gma2port::dispatch_command(parsed, session, console, programmer);
              session.set_response(result.message, result.ok);
              std::fprintf(stderr, "console: %s -> %s (ok=%d)\n", label.c_str(), result.message.c_str(),
                           result.ok ? 1 : 0);
            }
            if (label != "Prvw" && label != "Highlt" && label != "Solo")
              std::fprintf(stderr, "console: %s toggled\n", label.c_str());
          } else if (k.kind == ConsolePanel::KeyKind::Screen) {
            // A view switch. These are NOT commands and never reach the parser: `Masters` used to
            // type itself into the command line and come back "unknown command: Masters".
            using SV = gma2port::SessionState::ScreenView;
            const bool changing_client=label=="CMD\nScr"||label=="Extern 1"||label=="Extern 2"||label=="Screen 2"||label=="Screen 3"||label=="Screen 4"||
                label=="Executor 1-15\n101-115"||label=="Executor 16-30\n116-130";
            if(changing_client&&session.view==SessionState::View::Setup){
              session.set_response("Close the current panel before changing screens",false);redraw();break;
            }
            if (label == "Backup") {
              session.view = gma2port::SessionState::View::Cues;
              set_command_overlay(false,"backup"); // existing modal supersedes the Wing
              backup.open();
              redraw();
              break;
            } else if (label == "CMD\nScr")
              (void)activate_physical(1,true);
            else if (label == "Masters")
              switch_screen_view(session, SV::Masters);
            else if (label == "Extern 1")
              toggle_physical(5);
            else if (label == "Extern 2")
              toggle_physical(6);
            else if (label == "Screen 2")
              toggle_physical(2);
            else if (label == "Screen 3")
              toggle_physical(3);
            else if (label == "Screen 4")
              toggle_physical(4);
            else if (label == "Fd Pg+" || label == "Fd Pg-" || label == "Bt Pg+" ||
                     label == "Bt Pg-") {
              // §E: the four page keys move the FADER or BUTTON page by one, and when Link Fader &
              // Button Page is on they move together -- the same rule `Page n` follows, because the
              // key and the keyword must not mean two different things.
              const bool is_fader = label.rfind("Fd", 0) == 0;
              const bool up = label.size() > 0 && label.back() == '+';
              gma2port::step_desk_page(session,
                  is_fader ? gma2port::Command::PageTarget::Fader
                           : gma2port::Command::PageTarget::Button, up ? 1 : -1);
              response_text = std::string(label) + " -> Page " +
                              std::to_string(session.fader_page + 1) + " (fader), " +
                              std::to_string(session.button_page + 1) + " (button)";
              session.set_response(response_text);
              session.response_ok = true;
              std::fprintf(stderr, "console: %s fader=%zu button=%zu link=%d\n", label.c_str(),
                           session.fader_page, session.button_page,
                           session.link_fader_button_page ? 1 : 0);
              redraw();
              break;
            }
            else if (label == "Command Overlay") {
              set_command_overlay(!session.command_wing_open,"nav");
              overlay_drag.active=false;
              redraw();break;
            } else if (label == "Executor 1-15\n101-115") {
              navigate_executor_bank(1);
            } else if (label == "Executor 16-30\n116-130") {
              navigate_executor_bank(2);
            }
            std::fprintf(stderr, "console: %s -> view %d\n", label.c_str(),
                         static_cast<int>(session.screen_view));
          } else if (k.kind == ConsolePanel::KeyKind::Text) {
            if(label=="Prev"||label=="Next"||label=="Set"){
              if(!line.empty()){session.set_response("Finish or clear pending command before selection navigation",false);redraw();break;}
              const auto cmd=label=="Set"?std::string("MAtricks Toggle"):label;
              const auto parsed=gma2port::parse_command(cmd,summary.attribute_names,session.default_keyword);
              auto r=gma2port::dispatch_command(parsed,session,console,programmer);apply_session_command(parsed,cmd,r);session.record_feedback(cmd,r.message,r.ok);session.set_response(r.message,r.ok);std::fprintf(stderr,"matricks-key: %s ok=%d\n",label.c_str(),r.ok?1:0);redraw();break;
            }
            if (label=="Update" && line.empty() && !console.updatable_cues(programmer).empty()) {
              session.dialog=DialogKind::Update;
              session.dialog_selected_row=-1;
              std::fprintf(stderr,"update-dialog: opened\n");
              redraw();
              break;
            }
            // The keypad's +/- are selector/relative operators, not part of
            // a numeric token. The desk key has to supply the separators a
            // keyboard typist would insert: 5+7 was otherwise one unknown word.
            const bool infix_sign=label=="+" || label=="-";
            if(!text.empty()&&(std::isalpha(static_cast<unsigned char>(text.front()))||infix_sign)&&!line.empty()&&
               !std::isspace(static_cast<unsigned char>(line.text().back())))line.insert(' ');
            line.insert(text);
            if(infix_sign)line.insert(' ');
            if(label=="At"||label=="."){
              std::string shortcut=line.text();
              std::transform(shortcut.begin(),shortcut.end(),shortcut.begin(),[](unsigned char c){return std::tolower(c);});
              while(!shortcut.empty()&&std::isspace(static_cast<unsigned char>(shortcut.back())))shortcut.pop_back();
              const auto parsed=parse_command(line.text(),summary.attribute_names,session.default_keyword);
              const bool double_at=shortcut.ends_with("at at"),double_dot=shortcut.ends_with("..")||shortcut.ends_with(". .");
              if(parsed.kind==CommandKind::SetAt&&(double_at||double_dot))submit_command();
            }
            std::fprintf(stderr, "console: %s -> line='%s'\n", label.c_str(),
                         line.text().c_str());
          } else {
            // Execute: the whole command goes in and is submitted, exactly as if typed. A key with
            // EMPTY text is the desk's ENTER (Please): it submits what is ALREADY in the buffer and
            // inserts nothing. Please used to carry the literal word "Please", so pressing it
            // parsed the verb "please" and answered "unknown command: Please" -- an error message
            // was the key's entire effect. Pressing it on an empty line is now inert, not an error.
            //
            // Clear and B.O. are EXECUTE keys with their own action. They used to fall into the
            // `insert(text)` branch below, so pressing Clear with `Fixture 1 At 50` already typed
            // submitted "Fixture 1 At 50Clear" and answered "unknown command: nonsenseClear". An
            // execute key must run ITS action, and must not concatenate itself onto the buffer.
            if (label == "Clear") {
              // Clear on the desk drops the programmer and the command line. Both, because leaving
              // half the state behind is what made the key look inert.
              //
              // It goes through the PARSER rather than inventing a `programmer.clear()`: there is no
              // such method, and the port's one definition of "what Clear means" is the command it
              // already parses. A second, hand-rolled clear would be a second meaning.
              //
              // NOTE the `else if` chain rather than an early `break`. This block is NOT inside a
              // switch, so `break` left the enclosing loop and skipped the shared redraw() at the end
              // of the handler. Measured on B.O.: the log printed the new level, the captured frame
              // was byte-identical, and NO `state:` line followed -- redraw() had not run.
              if (ev.xbutton.button == Button1) clear_hold_started = now_seconds();
              const auto clr = gma2port::parse_command("Clear", summary.attribute_names);
              const auto r1 = console.apply_programmer(clr,programmer);
              const auto r2 = console.apply(clr, programmer);
              clear_visual_selection();
              line.clear();
              response_text = !r2.message.empty() ? r2.message
                              : r1.message.empty() ? std::string("Clear") : r1.message;
              session.set_response(response_text);
              session.response_ok = true;
              std::fprintf(stderr, "console: Clear -> '%s'\n", response_text.c_str());
            } else if (label == "B.O.") {
              // Blackout is a MASTER, not a command: it takes the output to zero without touching
              // what is programmed. `grand_master` is the field this port actually has for that
              // (the desk's panic control), so B.O. drives it instead of typing "Black" into the
              // command line. There is NO `session.blackout` field -- inventing one would be a
              // second master that nothing else reads.
              session.grand_master = session.grand_master == 0 ? 100 : 0;
              // Same rule as the Grand Master fader: the number on screen is not the master.
              // Without this the panic key reported 0% while the sink kept sending the old frame.
              console.set_master(static_cast<double>(session.grand_master) / 100.0);
              response_text =
                  std::string("Grand Master ") + std::to_string(session.grand_master) + "%";
              session.set_response(response_text);
              session.response_ok = true;
            // B.O. is a master key: it acts on the desk without touching the typed command buffer.
            // `line.clear()` here erased an unfinished command (audit R3 §4.2: `Fixture 1 At 37`,
            // `Store Cue 999` disappeared after B.O.). Only Clear and an executed command clear the
            // line.
            } else if (label == "Please") {
              enter_action();
            } else if (!text.empty()) {
              for (char ch : text)
                line.insert(std::string(1, ch));
            } else if (line.text().empty()) {
              std::fprintf(stderr, "console: %s -> empty buffer, nothing to submit\n",
                           label.c_str());
              break;
            }
            // Clear and B.O. already ran their action above. Falling through submitted the
            // STALE command buffer: after `Fixture 1 At 50` then B.O., B.O. ran the buffer's
            // command again (the audit saw B.O. execute the buffer). An action key must not
            // submit anything.
            if (label != "Clear" && label != "B.O." && label != "Please") {
              submit_command();
            }
          }
          redraw();
          handled = true;
        }
        if (handled)
          break;

        if(ev.xbutton.button==Button1&&ConsolePanel::window_move_rect(win.width,win.height,th).contains(mx,my)){
          Window child=0;int x=0,y=0;
          XTranslateCoordinates(display,win.win,RootWindow(display,DefaultScreen(display)),0,0,&x,&y,&child);
          client_drag={true,ev.xbutton.x_root,ev.xbutton.y_root,x,y};
          std::fprintf(stderr,"screen-window: move begin screen=%d\n",active_physical);break;
        }
        if(ev.xbutton.button==Button1&&Workspace::command_status_plus_rect(win.width,win.height,th).contains(mx,my)){
          session.set_response("Command status menu is not implemented",false);redraw();break;
        }
        // Attribute tabs.
        if(wing_hit)break; // inactive Wing chrome must not change covered windows
        const int tab = Workspace::tab_at(win.width, win.height, th, mx, my);
        if (tab >= 0) {
          session.active_attribute_tab = static_cast<std::size_t>(tab);
          std::fprintf(stderr, "workspace: attribute tab %d (%s)\n", tab,
                       Workspace::tab_label(static_cast<std::size_t>(tab)));
          redraw();
          break;
        }
        // Value layers.
        const int lyr = (session.layer_control && !session.multi_control)
                            ? Workspace::layer_at(win.width, win.height, th, mx, my)
                            : (session.active_attribute_tab==3&&Workspace::layer_rect(win.width,win.height,th,7).contains(mx,my)?7:-1);
        if (lyr == 7 && session.active_attribute_tab==3) {(void)open_special_color_picker();break;}
        if (lyr >= 0) {
          session.active_value_layer = static_cast<std::size_t>(lyr);
          std::fprintf(stderr, "workspace: layer %d (%s)\n", lyr,
                       Workspace::layer_label(static_cast<std::size_t>(lyr)));
          redraw();
          break;
        }
        // Encoder precision switch. Each of the three zones selects its own mode directly, because
        // a switch you can only cycle through is a switch you have to count.
        const int prec = Workspace::encoder_precision_at(win.width, win.height, th, mx, my);
        if (prec >= 0) {
          const std::size_t which = static_cast<std::size_t>(prec / 10);
          const int mode = prec % 10;
          session.encoder_precision = mode;
          std::fprintf(stderr, "workspace: encoder %zu precision=%d\n", which, mode);
          redraw();
          break;
        }
        // Screen 2 has value tiles, not physical rotary dials. Its separate
        // status controls use the real selected executor, and refuse timing
        // operations which have no verified backend yet.
        const auto footer=Workspace::screen2_hit(win.width,win.height,th,mx,my);
        if(footer.control!=Workspace::Screen2Control::NoControl){
          using FC=Workspace::Screen2Control;
          const auto slot=console.selected_executor_slot();
          const int seq=slot?bank.sequence_of(*slot):0;
          if(footer.control==FC::Select){line.set_text("Select ");session.set_response("Select an executor",true);}
          else if(footer.control==FC::SelectedMaster){
            if(slot){const auto r=console.set_physical_fader(*slot,std::clamp(footer.level,0.,1.));session.set_response(r.message,r.ok);}
            else session.set_response("Selected executor unavailable",false);
          }else if(footer.control==FC::Go||footer.control==FC::GoBack){
            if(!slot||seq<=0)session.set_response("Selected executor has no assigned sequence",false);
            else{const std::string cmd=std::string(footer.control==FC::Go?"Go Executor ":"GoBack Executor ")+std::to_string(bank.command_number(*slot));const auto result=console.apply(parse_command(cmd,summary.attribute_names),programmer);session.set_response(result.message,result.ok);}
          }else if(footer.control==FC::EncoderLabel){
            static const char* const names[8][4]={{"Dimmer","Dimmer 2","Curve","NonDim"},{"Pan","Tilt","P/T Speed","Spin"},{"Gobo 1","Gobo 2","Rotate","Index"},{"Red","Green","Blue","White"},{"Zoom","Focus","Iris","Frost"},{"Focus","Zoom","Auto","Track"},{"Speed","Rate","Shape","Random"},{"Blade","Rotate","Frost","Prism"}};
            if(footer.encoder>=0&&footer.encoder<4&&programmer.selection_kind()==ObjectKind::Fixture&&!programmer.selection().empty()){
              const char* attr=names[session.active_attribute_tab%8][footer.encoder];
              session.attribute_calculator=named_attribute_calculator(console.patch(),programmer,attr);
              session.attribute_calculator_open=true;session.attribute_calculator_input.clear();session.attribute_calculator_notice.clear();session.attribute_calculator_scroll=0;
              std::fprintf(stderr,"attribute-calculator: opened %s named=%zu\n",attr,session.attribute_calculator.choices.size());
            }else session.set_response("Select a patched fixture before editing an attribute",false);
          }else session.set_response("Manual XFade / Program Time / Exec Time are not implemented",false);
          redraw();break;
        }
        // Turns on the physical bar and on an embedded Encoder Bar share
        // exactly the same semantic dispatcher. The click geometry is local.
        const int dir=Workspace::encoder_direction(win.width,win.height,th,mx,my);
        if(dir!=0){
          const int enc_i=Workspace::encoder_at(win.width,win.height,th,mx,my);
          const bool linked_color=session.focus_window<session.windows.size()&&session.windows[session.focus_window]==SessionState::WindowType::ColorPicker&&session.color_windows[session.focus_window].settings.linked!=ColorWindowLink{};
          if(!linked_color&&enc_i>=0&&programmer.selection_kind()==ObjectKind::Fixture&&!programmer.selection().empty()&&!session.dmx_link_encoders&&!session.cue_link_encoders&&ev.xbutton.button==Button1){
            const auto knob=Workspace::encoder_rect(win.width,win.height,th,static_cast<std::size_t>(enc_i));
            if(std::abs(mx-knob.x-knob.w/2)<=knob.w/5&&std::abs(my-knob.y-knob.h/2)<=knob.h/5){(void)handle_encoder_value(enc_i);break;}
          }
          if(handle_encoder_turn(enc_i,dir))break;
        }
        if(session.public_screen_number()>=2&&th.expanded_workspace&&ev.xbutton.button==Button1){
          int view_slot=0;
          for(int i=1;i<=10;++i)if(Workspace::view_button_rect(win.width,win.height,th,i).contains(mx,my))view_slot=i;
          if(view_slot){
            const int screen=session.public_screen_number();
            const auto pending=pending_verb_from_word(line.text());
            const int id=session.user_views.button_id(screen,view_slot);
            std::string word=line.text();
            word.erase(std::remove_if(word.begin(),word.end(),[](unsigned char c){return std::isspace(c);}),word.end());
            std::transform(word.begin(),word.end(),word.begin(),[](unsigned char c){return std::tolower(c);});
            if(pending==PendingVerb::Store){
              session.store_view_dialog=true;session.store_view_screen=screen;session.store_view_slot=view_slot;
              session.store_view_replace=id!=0;session.rename_view_id=0;
              session.store_view_name="View "+std::to_string(session.user_views.next_free_id());session.store_name_selected=true;
              // A View stores the ordinary workspace, not a transient bank or
              // floating hardware panel. Capture that same workspace even
              // when Store was pressed on the overlay and this slot is exposed.
              const auto preview_area=working_area();
              if(std::any_of(session.windows.begin(),session.windows.end(),stage6_external_preview_sensitive)){session.pending_view_thumbnail.reset();}
              else if(session.command_wing_open||session.external_playback_bank()!=0){
                auto preview_session=std::make_unique<SessionState>(session);
                preview_session->command_wing_open=false;
                preview_session->store_view_dialog=false;
                preview_session->external_banks[static_cast<std::size_t>(screen)]=0;
                Ui preview_ui(ui.theme());
                Surface preview_surface(win.width,win.height);
                draw_console_layout(preview_surface,preview_ui,summary,browser,*preview_session,line.text(),
                                    preview_session->focus_window,preview_session->active_attribute_tab,
                                    preview_session->active_value_layer,&window_frames,
                                    preview_session->layer_control&&!preview_session->multi_control);
                session.pending_view_thumbnail=ViewThumbnail::capture(preview_surface,preview_area);
              }else session.pending_view_thumbnail=ViewThumbnail::capture(surface,preview_area);
              std::fprintf(stderr,"view-button: thumbnail area=%d,%d,%d,%d\n",preview_area.x,preview_area.y,preview_area.w,preview_area.h);
              session.store_view_screens.fill(false);if(screen>0)session.store_view_screens[screen-1]=true;
              session.store_view_notice=id?"Replace button assignment? Please confirms":"Select screens and name";
              std::fprintf(stderr,"view-button: store dialog screen=%d slot=%d\n",screen,view_slot);
            } else if((word=="assignassign"||word=="label")&&id){
              session.store_view_dialog=true;session.rename_view_id=id;session.store_view_name=session.user_views.find(id)->name;session.store_name_selected=true;
              session.store_view_notice="Edit name and press Please";
              std::fprintf(stderr,"view-button: rename dialog id=%d\n",id);
            } else if(pending==PendingVerb::Delete){
              const bool ok=session.user_views.unassign_button(screen,view_slot);
              session.set_response(ok?"View button unassigned":"View button already empty",ok);if(ok&&!persist_views())session.set_response("View unassigned in memory; profile save failed",false);line.clear();
            } else if(line.empty()){
              if(const auto* view=session.user_views.recall_button(screen,view_slot)){
                restore_view(*view);session.set_response("Recalled "+view->name,true);
                std::fprintf(stderr,"view-button: recalled screen=%d slot=%d\n",screen,view_slot);
              } else session.set_response("Empty view button: Store then click",false);
            } else session.set_response("Finish or clear pending command",false);
            redraw();break;
          }
        }
        // A bank presentation covers the external workspace, but never
        // edits or deletes the underlying layout. No click-through to hidden
        // sheets, windows, or the Create Basic Window menu.
        if(th.external_playback()&&Workspace::window_area_rect(win.width,win.height,th).contains(mx,my)){
          (void)handle_executor_hit(mx,my,ev.xbutton,th);break;
        }
        if(route_stage5_pointer(mx,my,ev.xbutton.button))break;
        // Working-window titles focus a window.
        // The SAME capped count the renderer used. Counting all non-empty cells here made `shown`
        // 6 while the renderer drew 3, so every window_body_rect derived below was a different
        // rectangle from the one on screen -- the dialog's own tabs reported as "outside".
        const std::size_t shown = visible_window_count(session);
        // New content sheets and the Info editor own their actual controls.
        // Test the topmost full frame before generic title-ball/move handlers:
        // Info's Pick/Link are real title controls rather than window drags.
        if(session.has_workspace()&&!th.external_playback()&&window_frames.size()>0){
          std::size_t cell=SessionState::kNoWindow,slot_hit=SessionState::kNoWindow;
          for(std::size_t i=0;i<session.windows.size();++i){const auto slot=visible_slot_of(session,i);if(slot==SessionState::kNoWindow||slot>=shown)continue;const auto frame=window_frames.frame(slot).rect();if(frame.contains(mx,my)){cell=i;slot_hit=slot;}}
          for(std::size_t i=0;i<session.windows.size();++i)if(i!=cell){info_blur_editor(session.info_windows[i]);session.info_windows[i].link_menu_open=false;session.sequence_windows[i].editing.reset();if(session.monitor_windows[i].editor!=MonitorEditor::Closed||session.monitor_windows[i].options_open||session.monitor_windows[i].chooser_open)monitor_cancel_transient(session.monitor_windows[i]);
            if(session.layout_pools[i].pending_store)session.layout_pools[i].cancel_transient();
            if(session.layout_windows[i].link_menu)session.layout_windows[i].link_menu=false;
            if(session.color_windows[i].menu!=ColorWindowMenu::Closed)color_picker_window_cancel_transient(session.color_windows[i]);
          }
          if(cell!=SessionState::kNoWindow){const auto frame=window_frames.frame(slot_hit).rect();const auto wt=session.windows[cell];
            if(const auto system=system_kind_of(wt);system){
              auto& state=session.system_windows[cell];const auto layout=system_window_layout(frame,*system,state);
              const bool resize=window_frames.corner_at(mx,my,12)>=0;
              if(!resize||state.open_filter>=0){
                auto result=system_window_click(diagnostics,state,*system,frame,mx,my,ev.xbutton.button);
                if(result.consumed){session.focus_window=cell;if(!result.message.empty())session.set_response(result.message,result.ok);std::fprintf(stderr,"system-window: kind=%d cell=%zu ok=%d\n",static_cast<int>(*system),cell,result.ok?1:0);redraw();break;}
                if(ev.xbutton.button==Button1&&layout.options.contains(mx,my)){session.set_response("System window options not implemented",false);redraw();break;}
              }
              if(ev.xbutton.button==Button1&&(resize||layout.title.contains(mx,my))){
                if(!resize&&pending_verb_from_word(line.text())==PendingVerb::Delete){session.windows[cell]=SessionState::WindowType::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;line.clear();session.set_response("Deleted window only",true);redraw();break;}
                session.focus_window=cell;session.drag_window=static_cast<int>(slot_hit);window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);session.drag_mode=resize?gma2port::DragMode::Resize:gma2port::DragMode::Move;session.drag_press_x=mx;session.drag_press_y=my;redraw();break;
              }
            }else if(const auto control=control_kind_of(wt);control){
              using A=ControlAction;
              const auto ctx=make_control_context(session,line.text(),session.active_attribute_tab,session.active_value_layer);
              const auto layout=control_window_layout(frame,*control,control_encoder_tabs(console),ctx.wing_executor_toolbar);
              const bool resize=window_frames.corner_at(mx,my,12)>=0;
              ControlHit hit;if(!resize)hit=control_window_hit(layout,*control,console,&programmer,ctx,mx,my,ev.xbutton.button);
              if(hit.action==A::Title||resize){
                if(ev.xbutton.button==Button1){
                  if(!resize&&pending_verb_from_word(line.text())==PendingVerb::Delete){session.windows[cell]=SessionState::WindowType::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;line.clear();session.set_response("Deleted window only",true);redraw();break;}
                  session.focus_window=cell;session.drag_window=static_cast<int>(slot_hit);window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);session.drag_mode=resize?gma2port::DragMode::Resize:gma2port::DragMode::Move;session.drag_press_x=mx;session.drag_press_y=my;redraw();break;
                }
              }else if(hit){
                // If the bar is linked to a different focused sheet or Color
                // Picker, preserve that actual target while operating its encoders.
                const bool linked_color=session.focus_window<session.windows.size()&&session.windows[session.focus_window]==SessionState::WindowType::ColorPicker&&session.color_windows[session.focus_window].settings.linked!=ColorWindowLink{};
                const bool encoder_action=hit.action==A::EncoderTurn||hit.action==A::EncoderValue||hit.action==A::EncoderPrecision;
                if(!(encoder_action&&(ctx.linked_toolbar||linked_color)))session.focus_window=cell;
                if(hit.action==A::PhysicalExecutor){
                  const auto& ph=hit.executor;const auto physical_page=ph.fader?session.fader_page:session.button_page;
                  if(ph.zone==Workspace::ExecutorZone::Fader&&ev.xbutton.button==Button1)if(auto slot=bank.display_slot(physical_page,ph.number);slot&&bank.sequence_of(*slot)>0){
                    auxiliary_drag=AuxiliaryDrag::WingFader;auxiliary_cell=cell;auxiliary_host=active_physical;auxiliary_executor=*slot;auxiliary_printed=ph.number;
                  }
                  (void)handle_executor_semantic_hit(ph,ev.xbutton.state);
                  std::fprintf(stderr,"control-window: kind=%d action=%d physical=%d\n",static_cast<int>(*control),static_cast<int>(hit.action),ph.number);break;
                }
                if(hit.action==A::EncoderTurn){(void)handle_encoder_turn(hit.index,hit.direction);std::fprintf(stderr,"control-window: kind=%d encoder-turn=%d\n",static_cast<int>(*control),hit.index);break;}
                if(hit.action==A::EncoderValue){if(linked_color){session.set_response("Turn the linked color encoder or use the Color Picker faders",false);redraw();}else (void)handle_encoder_value(hit.index);std::fprintf(stderr,"control-window: kind=%d encoder-value=%d\n",static_cast<int>(*control),hit.index);break;}
                bool ok=true;std::string message;
                if(hit.action==A::AttributeTab){session.active_attribute_tab=static_cast<std::size_t>(hit.index);message="Attribute tab changed";}
                else if(hit.action==A::Layer){
                  if(hit.index==7){if(session.active_attribute_tab==3){(void)open_special_color_picker();break;}message="Color Special Dialog requires Color feature";ok=false;}
                  else{session.active_value_layer=static_cast<std::size_t>(hit.index);message="Value layer changed";}
                }else if(hit.action==A::EncoderPrecision){session.encoder_precision=hit.mode;message="Encoder precision changed";}
                else if(hit.action==A::SelectedEditor){const auto slot=console.selected_executor_slot();if(slot&&bank.sequence_of(*slot)>0){session.editor_executor=session.executor_editor=static_cast<int>(*slot);session.assign_executor=SessionState::kNoExecutor;message="Selected executor editor";}else{ok=false;message="Selected executor has no assigned sequence";}}
                else if(hit.action==A::Options){ok=false;message="Control window options not implemented";}
                else{
                  auto result=apply_control_window_action(console,programmer,line,hit);ok=result.ok;message=result.message;
                  if(!result.consumed){ok=false;message="Control action not implemented";}
                  if(ok&&hit.action==A::SelectedMaster&&ev.xbutton.button==Button1&&hit.direction==0)if(auto slot=console.selected_executor_slot();slot&&bank.sequence_of(*slot)>0){auxiliary_drag=AuxiliaryDrag::SelectedMaster;auxiliary_cell=cell;auxiliary_host=active_physical;auxiliary_executor=*slot;}
                }
                if(!message.empty())session.set_response(message,ok);
                std::fprintf(stderr,"control-window: kind=%d action=%d ok=%d\n",static_cast<int>(*control),static_cast<int>(hit.action),ok?1:0);redraw();break;
              }
            }else if(wt==SessionState::WindowType::ColorPicker||wt==SessionState::WindowType::LayoutView||wt==SessionState::WindowType::LayoutPool){
              const bool resize=window_frames.corner_at(mx,my,12)>=0;
              bool handled=false;
              if(wt==SessionState::WindowType::ColorPicker){
                auto& state=session.color_windows[cell];
                if(!resize||state.menu!=ColorWindowMenu::Closed){
                  auto result=color_picker_window_click(console,programmer,state,frame,mx,my,ev.xbutton.button);
                  if(result.consumed){handled=true;session.focus_window=cell;if(!result.message.empty())session.set_response(result.message,result.ok);std::fprintf(stderr,"color-window: cell=%zu ok=%d\n",cell,result.ok?1:0);
                    if(state.drag.kind!=ColorWindowDragKind::Idle){auxiliary_drag=AuxiliaryDrag::Color;auxiliary_cell=cell;auxiliary_host=active_physical;}}
                }
              }else if(wt==SessionState::WindowType::LayoutView){
                auto& state=session.layout_windows[cell];const auto geometry=layout_window_geometry(frame,state);
                if(!resize||state.link_menu){
                  if(ev.xbutton.button==Button1&&geometry.canvas.contains(mx,my)&&!line.empty()&&state.settings.tool!=LayoutTool::Move&&!state.setup){session.set_response("Finish or clear the pending command before selecting Layout fixtures",false);handled=true;}
                  else{
                    const auto phase=ev.xbutton.button==Button4?LayoutPointerPhase::WheelUp:ev.xbutton.button==Button5?LayoutPointerPhase::WheelDown:LayoutPointerPhase::Press;
                    auto result=layout_view_pointer(console.layouts(),console,programmer,state,frame,phase,mx,my,ev.xbutton.button,(ev.xbutton.state&ControlMask)!=0,&console.stage6().auxiliary.images);
                    if(result.consumed){handled=true;session.focus_window=cell;if(!result.message.empty())session.set_response(result.message,result.ok);std::fprintf(stderr,"layout-view: cell=%zu ok=%d\n",cell,result.ok?1:0);
                      if(state.drag!=LayoutDragMode{}){auxiliary_drag=AuxiliaryDrag::Layout;auxiliary_cell=cell;auxiliary_host=active_physical;}}
                  }
                }
              }else{
                auto& state=session.layout_pools[cell];const Rect body{frame.x,frame.y+18,frame.w,std::max(0,frame.h-18)};
                if(body.contains(mx,my)&&(!resize||state.pending_store)){
                  const auto verb=pending_verb_from_word(line.text());
                  const int layout_slot=layout_pool_slot_at(body,session.pool_grid_for(cell),state,mx,my);
                  if(ev.xbutton.button==Button1&&line.empty()&&console.layouts().find(layout_slot)&&accept_info_pick({InfoObjectKind::Layout,layout_slot,0})){redraw();break;}
                  if(!line.empty()&&verb==PendingVerb{}&&line.text()!="Layout "&&line.text()!="Layout"){session.set_response("Finish or clear pending command before choosing a Layout",false);handled=true;}
                  else{
                    auto result=layout_pool_click(console.layouts(),programmer,console.patch(),state,body,session.pool_grid_for(cell),mx,my,ev.xbutton.button,verb,&console);
                    if(result.consumed){handled=true;session.focus_window=cell;if(!result.message.empty())session.set_response(result.message,result.ok);if(!result.keep_pending&&ev.xbutton.button==Button1)line.clear();std::fprintf(stderr,"layout-pool: cell=%zu ok=%d selected=%d\n",cell,result.ok?1:0,console.layouts().selected());
                      if(result.request_setup){bool found=false;for(std::size_t i=0;i<session.windows.size();++i)if(session.windows[i]==SessionState::WindowType::LayoutView){auto& layout=session.layout_windows[i];layout.cancel_transient();layout.settings.linked_layout=0;layout.bound_layout=console.layouts().selected();layout.bound_revision=console.layouts().revision();layout.setup=true;session.focus_window=i;found=true;break;}
                        if(!found)session.set_response("Layout selected; open a Layout View to edit its geometry",true);}
                    }
                  }
                }
              }
              if(handled){redraw();break;}
              const auto title=wt==SessionState::WindowType::ColorPicker?color_window_layout(frame,session.color_windows[cell]).title:wt==SessionState::WindowType::LayoutView?layout_window_geometry(frame,session.layout_windows[cell]).title:Rect{frame.x,frame.y,frame.w,18};
              if(ev.xbutton.button==Button1&&(resize||title.contains(mx,my))){
                if(!resize&&pending_verb_from_word(line.text())==PendingVerb::Delete){session.windows[cell]=SessionState::WindowType::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;line.clear();session.set_response("Deleted window only",true);redraw();break;}
                session.focus_window=cell;session.drag_window=static_cast<int>(slot_hit);window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);session.drag_mode=resize?gma2port::DragMode::Resize:gma2port::DragMode::Move;session.drag_press_x=mx;session.drag_press_y=my;redraw();break;
              }
            }else if(const auto monitor=monitor_kind_of(wt);monitor){
              auto& state=session.monitor_windows[cell];const auto layout=monitor_window_layout(frame,*monitor,state);
              const bool modal=state.editor!=MonitorEditor::Closed||state.options_open||state.chooser_open;
              const bool resize=window_frames.corner_at(mx,my,12)>=0;
              if(!resize||modal){
                auto result=monitor_window_click(console,programmer,state,*monitor,frame,mx,my,ev.xbutton.button,monitor_metadata(session,summary));
                if(result.consumed){session.focus_window=cell;if(!result.message.empty())session.set_response(result.message,result.ok);std::fprintf(stderr,"monitor-window: kind=%d cell=%zu editor=%d ok=%d\n",static_cast<int>(*monitor),cell,static_cast<int>(state.editor),result.ok?1:0);redraw();break;}
              }
              if(ev.xbutton.button==Button1&&(resize||layout.title.contains(mx,my))){
                if(!resize&&pending_verb_from_word(line.text())==PendingVerb::Delete){session.windows[cell]=SessionState::WindowType::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;line.clear();session.set_response("Deleted window only",true);redraw();break;}
                session.focus_window=cell;session.drag_window=static_cast<int>(slot_hit);window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);session.drag_mode=resize?gma2port::DragMode::Resize:gma2port::DragMode::Move;session.drag_press_x=mx;session.drag_press_y=my;redraw();break;
              }
            }else if(wt==SessionState::WindowType::Info){
              auto& state=session.info_windows[cell];const auto lay=info_window_layout(frame);const auto target=info_presentation(session,summary,cell);
              info_sync_target(state,target.key);const auto note=target.key?console.info_notes().text(*target.key):std::string_view{};
              const auto hit=info_window_hit(lay,state,note,mx,my);
              if(ev.xbutton.button==Button4||ev.xbutton.button==Button5){const int dir=ev.xbutton.button==Button4?-1:1;info_scroll(state,lay,note,(ev.xbutton.state&ShiftMask)?0:dir*3,(ev.xbutton.state&ShiftMask)?dir*3:0);redraw();break;}
              if(hit.kind==InfoHitKind::Resize||hit.kind==InfoHitKind::Title){
                // The Info title is taller than the generic 18px band, so its
                // measured full-frame title and resize grip use the same actual drag.
                if(ev.xbutton.button==Button1){
                  if(hit.kind==InfoHitKind::Title&&pending_verb_from_word(line.text())==PendingVerb::Delete){session.windows[cell]=SessionState::WindowType::Empty;session.reset_window_aux(cell);session.focus_window=SessionState::kNoWindow;line.clear();session.set_response("Deleted window only",true);redraw();break;}
                  info_blur_editor(state);session.focus_window=cell;session.drag_window=static_cast<int>(slot_hit);window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);session.drag_mode=hit.kind==InfoHitKind::Resize?gma2port::DragMode::Resize:gma2port::DragMode::Move;session.drag_press_x=mx;session.drag_press_y=my;redraw();break;
                }
              }else if(ev.xbutton.button==Button1){
                session.focus_window=cell;
                if(hit.kind==InfoHitKind::Options||hit.kind==InfoHitKind::Link){info_blur_editor(state);state.link_menu_open=!state.link_menu_open;}
                else if(hit.kind==InfoHitKind::LinkChoice&&hit.link_choice>=0&&hit.link_choice<5){info_set_link(state,static_cast<InfoLink>(hit.link_choice));std::fprintf(stderr,"info-window: link=%d\n",hit.link_choice);}
                else if(hit.kind==InfoHitKind::Pick){if(!line.empty())session.set_response("Clear the pending command before Info pick",false);else{cancel_info_picks();info_arm_pick(state);session.set_response("Select something for Info",true);std::fprintf(stderr,"info-window: pick armed\n");}}
                else if(hit.kind==InfoHitKind::Text){if(!info_focus_editor(state,console.info_notes(),target,lay,hit.caret))session.set_response("Info: select an editable object with known notes",false);}
                else if(hit.kind==InfoHitKind::VerticalScroll||hit.kind==InfoHitKind::HorizontalScroll)info_scroll_to(state,lay,note,hit.kind,hit.fraction);
                redraw();break;
              }else break;
            }else if(wt==SessionState::WindowType::SequenceContent||wt==SessionState::WindowType::SequenceTracking){
              const Rect body{frame.x,frame.y+18,frame.w,std::max(0,frame.h-18)};
              if(body.contains(mx,my)&&window_frames.corner_at(mx,my,12)<0){session.focus_window=cell;auto result=sequence_window_click(console,&programmer,session.sequence_windows[cell],wt==SessionState::WindowType::SequenceContent?SequenceWindowKind::Content:SequenceWindowKind::Tracking,body,mx,my,ev.xbutton.button,(ev.xbutton.state&ShiftMask)!=0,ev.xbutton.time);if(!result.message.empty())session.set_response(result.message,result.ok);if(result.consumed){std::fprintf(stderr,"sequence-sheet: %s cell=%zu ok=%d\n",wt==SessionState::WindowType::SequenceContent?"content":"tracking",cell,result.ok?1:0);redraw();break;}}
            }
          }
        }
        // The YELLOW BALL on a window title opens that window's Sheet Options (§A1). Checked BEFORE
        // the move/resize gestures: the ball lives INSIDE the title band, so a press on it started a
        // window MOVE and broke out of the handler -- the ball existed, was drawn, and could never be
        // clicked. The live log proved it: clicks on the ball produced "window-drag: mode=move start"
        // and no "workspace: sheet options" line at all.
        {
          int ball=-1;
          for(std::size_t slot=0;slot<window_frames.size();++slot) {
            const auto tr=window_frames.title_rect(slot,18);
            const int dot=std::max(6,std::min(10,tr.h-4));
            if(!tr.empty() && Rect{tr.x+3,tr.y+(tr.h-dot)/2,dot,dot}.contains(mx,my))
              ball=static_cast<int>(slot);
          }
          if(window_frames.size()==0)ball=Workspace::window_options_ball_at(win.width,win.height,th,shown,mx,my);
          if (ball >= 0) {
            std::size_t slot = 0;
            for (std::size_t i = 0; i < SessionState::kWindowCells && slot < shown; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (slot == static_cast<std::size_t>(ball)) {
                const int ptype=pool_preset_type(session.pool_variant_for(i),static_cast<int>(session.active_attribute_tab));
                if(session.windows[i]==SessionState::WindowType::Pool&&ptype>=0){
                  session.pool_options_type=ptype;
                  std::fprintf(stderr,"pool-options: opened type=%d\n",ptype);
                  redraw();break;
                }
                const char* t2 = nullptr;
                switch (session.windows[i]) {
                case SessionState::WindowType::FixtureSheet: t2 = "FIXTURE SHEET"; break;
                case SessionState::WindowType::ChannelSheet: t2 = "CHANNEL SHEET"; break;
                case SessionState::WindowType::CueSheet: t2 = "SEQUENCE EXECUTOR SHEET"; break;
                case SessionState::WindowType::Dmx: t2 = "DMX"; break;
                default: break;
                }
                gma2port::SheetKind sk2{};
                if (t2 != nullptr && gma2port::sheet_kind_from_title(t2, sk2)) {
                  if (session.sheet_options[i].kind() != sk2 ||
                      session.sheet_options[i].tab_count() == 0)
                    session.sheet_options[i].reset(sk2);
                  session.sheet_options_window = i;
                  std::fprintf(stderr, "workspace: sheet options cell %zu (%s)\n", i,
                               gma2port::sheet_kind_name(sk2));
                  redraw();
                  break;
                }
                std::fprintf(stderr, "workspace: cell %zu is not a sheet, no sheet options\n", i);
                break;
              }
              ++slot;
            }
            break;
          }
        }
        // Move/resize gestures are checked FIRST, before anything that could focus or break. They
        // were placed below the window-focus test, and that test broke out of the handler, so a
        // press on a title only ever focused the window and the drag never started -- the gesture
        // existed in code and was unreachable from the mouse.
        {
          const int grip = 12;
          const int grip_hit = window_frames.corner_at(mx, my, grip);
          if (grip_hit >= 0) {
            session.drag_window = grip_hit;
            window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);
            session.drag_mode = gma2port::DragMode::Resize;
            session.drag_press_x = mx;
            session.drag_press_y = my;
            std::fprintf(stderr, "window-drag: cell=%d mode=resize start\n", grip_hit + 1);
            redraw();
            break;
          }
          // A press on the title starts a MOVE. A click without movement still reaches the type
          // menu, which is handled on release.
          const int title_win = window_frames.title_at(mx, my, 18);
          if (title_win >= 0) {
            std::size_t title_cell=SessionState::kNoWindow;
            for(std::size_t i=0;i<SessionState::kWindowCells;++i)
              if(visible_slot_of(session,i)==static_cast<std::size_t>(title_win)){title_cell=i;break;}
            if(title_cell!=SessionState::kNoWindow && ev.xbutton.button==Button1 &&
                pending_verb_from_word(line.text())==PendingVerb::Delete) {
              session.windows[title_cell]=SessionState::WindowType::Empty;
              session.focus_window=SessionState::kNoWindow;
              line.clear();
              session.set_response("Deleted window only",true);
              std::fprintf(stderr,"basic-window: deleted cell=%zu\n",title_cell+1);
              redraw();
              break;
            }
            session.focus_window = title_cell;
            session.drag_window = title_win;
            window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);
            session.drag_mode = gma2port::DragMode::Move;
            session.drag_press_x = mx;
            session.drag_press_y = my;
            std::fprintf(stderr, "window-drag: cell=%d mode=move start\n", title_win + 1);
            redraw();
            break;
          }
        }
        // The frame layout is the authority on where a window IS, so the hit test must use it too.
        // Deriving the hit from the even grid while drawing from the frame meant a click below a
        // dragged window still landed on it -- the same draw/hit disagreement this project has hit
        // before. Falls back to the grid hit only when no frame was supplied.
        // §E: the Masters faders are draggable. Checked before the window hit test, because in the
        // Masters view the masters panel IS the working area -- a click on a fader must move the
        // master, not focus a window underneath it.
        if (session.screen_view == gma2port::SessionState::ScreenView::Masters && session.console != nullptr) {
          const auto area = Workspace::window_area_rect(win.width, win.height, th);
          if (!area.empty()) {
            const auto ml = gma2port::masters_layout(area.x, area.y, area.w, area.h);
            const int mrow = gma2port::master_row_at_point(ml, area.y, mx, my);
            const auto mrows = gma2port::master_rows(console);
            if (mrow >= 0 && static_cast<std::size_t>(mrow) < mrows.size()) {
              auto row = mrows[static_cast<std::size_t>(mrow)];
              const double v = gma2port::master_value_at_point(ml, mx);
              const bool ok = gma2port::set_master_row(console, row, v);
              // §E: start a DRAG here, so a fader can be pulled rather than only jumped to the
              // click point. Only a writable row starts a drag; dragging an unavailable master would
              // log motion that can never change anything.
              if (ok)
                dragging_master = mrow;
              std::fprintf(stderr, "master-click: row %d %s -> %.3f ok=%d\n", mrow,
                           row.label.c_str(), v, ok ? 1 : 0);
              response_text = ok ? row.label + " = " + std::to_string(static_cast<int>(v * 100.0 + 0.5)) + "%"
                                  : row.label + " is not writable in this port";
              session.set_response(response_text);
              session.response_ok = ok;
              redraw();
              break;
            }
          }
        }
        const int win_hit = [&]() -> int {
          // The frame layout is authoritative whenever it holds windows. A per-point fallback to the
          // grid would undo it: below a 4/5-height frame the grid still reported a window, so a click
          // on empty space focused window 1 instead of creating a new one.
          if (window_frames.size() > 0)
            return window_frames.body_at(mx, my);
          return Workspace::window_at(win.width, win.height, th, shown, mx, my);
        }();
        // The yellow BALL on a window title opens that window's Sheet Options. Checked BEFORE the
        // general window hit test, because the ball sits inside the title rectangle: testing the
        // window first would focus the window and swallow the click, which is exactly how the ball
        // became decorative.
        const int ball_hit =
            Workspace::window_options_ball_at(win.width, win.height, th, shown, mx, my);

        // The Sheet Options dialog, when open, takes the click FIRST: it is drawn on top, so it
        // must also be hit-tested on top. Without this, a click that visually lands on the dialog
        // would act on the window underneath -- the classic modal-dialog bug.
        if (session.sheet_options_window != SessionState::kNoWindow) {
          const std::size_t cell = session.sheet_options_window;
          const char* ct = nullptr;
          switch (session.windows[cell]) {
          case SessionState::WindowType::FixtureSheet: ct = "FIXTURE SHEET"; break;
          case SessionState::WindowType::ChannelSheet: ct = "CHANNEL SHEET"; break;
          case SessionState::WindowType::CueSheet: ct = "SEQUENCE EXECUTOR SHEET"; break;
          case SessionState::WindowType::Dmx: ct = "DMX"; break;
          default: break;
          }
          gma2port::SheetKind sk;
          if (ct != nullptr && gma2port::sheet_kind_from_title(ct, sk)) {
            // Find the cell's own rectangle the same way the renderer does.
            gma2port::Rect cr{};
            std::size_t sl = 0;
            for (std::size_t i = 0; i < SessionState::kWindowCells && i <= cell; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (i == cell) {
                cr = Workspace::window_body_rect(win.width, win.height, th, sl, shown);
                break;
              }
              ++sl;
            }
            const auto lay = gma2port::sheet_options_layout(cr.x, cr.y, cr.w, cr.h);
            // A click OUTSIDE the dialog closes it without deleting the window, like the yellow X.
            // A modal that traps the user with no way out is worse than no dialog.
            const bool inside = mx >= lay.x && mx < lay.x + lay.w && my >= lay.y &&
                                my < lay.y + lay.h;
            if (!inside) {
              session.sheet_options_window = SessionState::kNoWindow;
              std::fprintf(stderr, "sheet: closed (click outside)\n");
              redraw();
              break;
            }
            const int act = gma2port::sheet_action_at(lay, mx, my);
            if (act >= 0) {
              // §A1: the same helper the tests drive. Close keeps the window, DeleteWindow empties
              // the cell, Save/Load go through the per-kind default with named refusals.
              std::string action_msg;
              gma2port::apply_sheet_action(session, cell,
                                           static_cast<gma2port::SheetAction>(act), action_msg);
              // The outcome is VISIBLE, not only on stderr: Load from Default with nothing saved
              // used to look like a successful load.
              const bool action_ok =
                  !(static_cast<gma2port::SheetAction>(act) == gma2port::SheetAction::LoadFromDefault &&
                    action_msg.rfind("no ", 0) == 0);
              session.set_response(action_msg, action_ok);
              std::fprintf(stderr, "sheet: %s (ok=%d)\n", action_msg.c_str(), action_ok ? 1 : 0);
              redraw();
              break;
            }
            const int tab_i = gma2port::sheet_tab_at(lay, sk, mx, my);
            if (tab_i >= 0) {
              if (session.sheet_options[cell].active_tab != static_cast<std::size_t>(tab_i))
                session.sheet_options[cell].row_scroll = 0; // a list starts at its top per tab
              session.sheet_options[cell].active_tab = static_cast<std::size_t>(tab_i);
              std::fprintf(stderr, "sheet: tab %d\n", tab_i);
              redraw();
              break;
            }
            // §A3: the same scroll offset the renderer applied, so a row that is painted under the
            // pointer is the row that answers. Without it, a scrolled list would activate the row at
            // the same SCREEN position but a different LIST index -- a silent wrong control.
            // The renderer clamps the first row to the last full page; the click MUST use the
            // same clamped offset. Using the raw row_scroll let an over-scrolled list paint row
            // (cnt-visible) while the click activated row cnt-1 or -1 depending on the tab.
            std::size_t tn_vis = 0;
            const auto* tabs_vis = gma2port::sheet_tabs(sk, tn_vis);
            const std::size_t tab_i_now = session.sheet_options[cell].active_tab;
            const int visible_rows = gma2port::sheet_visible_rows(lay, cr.h);
            const int clamped_scroll = tab_i_now < tn_vis
                ? gma2port::sheet_clamp_scroll(
                      tabs_vis[tab_i_now].control_count, session.sheet_options[cell].row_scroll,
                      visible_rows)
                : 0;
            const int row = gma2port::sheet_row_at(
                lay, sk, tab_i_now, mx, my, clamped_scroll);
            if (row >= 0) {
              auto& st = session.sheet_options[cell];
              std::size_t tn = 0;
              const auto* tabs = gma2port::sheet_tabs(sk, tn);
              if (st.active_tab < tn) {
                const auto& ctl = tabs[st.active_tab].controls[row];
                // Title Buttons tab stores only button VISIBILITY (whether the header button is
                // drawn); the working option it aliases lives on the Display/Layer Mask/Tools tab.
                // Without this gate, toggling a title button's visibility wrote zeros into the
                // model: hiding Follow Mask switched follow off, hiding Active Only restored rows,
                // and hiding Feature Sort reset the feature sort flag (audit R3 §4.3).
                const bool title_tab = tabs[st.active_tab].name != nullptr &&
                                       std::strcmp(tabs[st.active_tab].name, "Title Buttons") == 0;
                if (ctl.unsupported) {
                  // FIX-29: this branch used to print to stderr and nothing else, so a click on a
                  // visibly enabled control produced NO response on screen -- the exact complaint
                  // the audit raised about "Font only logs refusal, no fresh visible response".
                  // A refusal the user cannot see is indistinguishable from a dead control.
                  const char* why = gma2port::control_unsupported_reason(sk, ctl.label);
                  response_text = std::string(ctl.label) + ": " +
                                  (why != nullptr ? why : "not supported in this port") +
                                  "; value left unchanged";
                  session.set_response(response_text);
                  session.response_ok = false;
                  std::fprintf(stderr, "sheet: '%s' is unsupported, refused\n", ctl.label);
                } else if (ctl.kind == gma2port::ControlKind::Number) {
                  // §A2 Display Columns: the manual — "Tapping the green input field allows you to
                  // set a number of columns in the sheets." A numeric field, not a toggle: a click
                  // opens the inline editor seeded with the current value; digits/Backspace edit it
                  // and Enter commits through apply_sheet_number.
                  if (!gma2port::control_has_backend(sk, ctl.label)) {
                    const char* why = gma2port::control_unsupported_reason(sk, ctl.label);
                    response_text = std::string(ctl.label) + ": " +
                                    (why != nullptr ? why : "no backend in this port") +
                                    "; value left unchanged";
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "sheet: '%s' has no backend, refused (number kept)\n",
                                 ctl.label);
                  } else {
                    session.sheet_option_edit_tab = static_cast<int>(st.active_tab);
                    session.sheet_option_edit_control = static_cast<int>(row);
                    session.sheet_option_edit_buffer =
                        std::to_string(st.value(st.active_tab, static_cast<std::size_t>(row)));
                    // Selecting the current value on open: first digit replaces it.
                    session.sheet_option_edit_fresh = true;
                    response_text = std::string(ctl.label) + ": type a value, Enter to confirm";
                    session.set_response(response_text);
                    session.response_ok = true;
                    std::fprintf(stderr, "sheet: '%s' number editor opened, current=%s\n",
                                 ctl.label, session.sheet_option_edit_buffer.c_str());
                  }
                } else if (ctl.kind == gma2port::ControlKind::Toggle) {
                  // One rule for every toggle, not a hard-coded pair. "Not marked unsupported" is NOT
                  // the same as "somebody reads this value", and conflating the two is how 40 switches
                  // came to flip their own checkbox while changing nothing on screen.
                  const bool no_backend = !gma2port::control_has_backend(sk, ctl.label);
                  if (no_backend) {
                    // Say WHAT is missing, not just "no". A refusal without a reason is
                    // indistinguishable from a bug, and the reason separates this port's gap from the
                    // show file's -- two things that must never be reported the same way.
                    const char* why = gma2port::control_unsupported_reason(sk, ctl.label);
                    response_text = std::string(ctl.label) + ": " +
                                    (why != nullptr ? why : "no backend in this port") +
                                    "; value left unchanged";
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "sheet: '%s' has no backend, refused (value kept)\n",
                                 ctl.label);
                  } else {
                    const int cur = st.value(st.active_tab, static_cast<std::size_t>(row));
                    const int next = cur ? 0 : 1;
                    (void)st.set_value(st.active_tab, static_cast<std::size_t>(row), next);
                    // §A2/A3 Title Buttons: on Fixture and Channel sheets Set1/Prog Only and
                    // Set2/Active Only are the same default mask (official
                    // key_of_sheet_options_title_buttons.html: "Prog Only - This is the Set1
                    // button with a default assigned mask"). Toggling either row must move the
                    // other too, or the dialog would show one state and the sheet the other.
                    if (sk == gma2port::SheetKind::Fixture ||
                        sk == gma2port::SheetKind::Channel) {
                      const char* alias = nullptr;
                      if (std::strcmp(ctl.label, "Prog Only") == 0 ||
                          std::strcmp(ctl.label, "Set1") == 0)
                        alias = std::strcmp(ctl.label, "Set1") == 0 ? "Prog Only" : "Set1";
                      else if (std::strcmp(ctl.label, "Active Only") == 0 ||
                               std::strcmp(ctl.label, "Set2") == 0)
                        alias = std::strcmp(ctl.label, "Set2") == 0 ? "Active Only" : "Set2";
                      if (alias != nullptr) {
                        std::size_t tn_a = 0;
                        const auto* tabs_a = gma2port::sheet_tabs(sk, tn_a);
                        for (std::size_t t = 0; t < tn_a; ++t) {
                          for (std::size_t c = 0; c < tabs_a[t].control_count; ++c)
                            if (std::strcmp(tabs_a[t].controls[c].label, alias) == 0)
                              (void)st.set_value(t, c, next);
                        }
                      }
                    }
                    std::fprintf(stderr, "sheet: '%s' -> %d\n", ctl.label, next);
                  }
                } else if (ctl.kind == gma2port::ControlKind::Choice) {
                  // §A2/A3 Select Mask: the show's DB_FILTER labels ARE the dropdown. Cycling
                  // `mask_filter_name` through the show's filters makes Select Mask + Enable Mask a
                  // real filter over the Fixture and Channel sheets (see `filter_kept_rows` and
                  // `channel_row_in_mask`). No hardcoded presets: the list comes from the file.
                  // §A2 Mask (Local) "Load from": manual key_wfm_create_mask.html ("Load From: ...
                  // allows you to load a set of mask criterions from the mask pool. Tapping this also
                  // opens a Select Mask pop-up"). The list is the show's own DB_FILTER labels; cycling
                  // sets local_mask_filter_name, the filter the LOCAL rule matrix applies (distinct
                  // from mask_filter_name, which is the pool mask Enable/Follow Selected Mask use).
                  if (std::string(ctl.label) == "Load from" &&
                      (sk == gma2port::SheetKind::Fixture ||
                       sk == gma2port::SheetKind::Channel)) {
                    const std::size_t n = summary.filters.size();
                    if (n == 0) {
                      response_text = "Load from: this show carries no mask objects";
                      session.set_response(response_text);
                      session.response_ok = false;
                      redraw();
                      break;
                    } else {
                      std::size_t cur = n;
                      for (std::size_t fi = 0; fi < n; ++fi)
                        if (summary.filters[fi].name == session.local_mask_filter_name)
                          cur = fi;
                      const std::size_t next = (cur + 1) % n;
                      const auto& f = summary.filters[next];
                      const auto gap = gma2port::filter_application_gap(f);
                      if (!gap.empty()) {
                        response_text = "Load from: " + f.name +
                                        " refused (" + gap + "); keeping " +
                                        (session.local_mask_filter_name.empty()
                                             ? std::string("none")
                                             : session.local_mask_filter_name);
                        session.set_response(response_text);
                        session.response_ok = false;
                        std::fprintf(stderr, "mask-local: Load from '%s' refused: %s\n",
                                     f.name.c_str(), gap.c_str());
                        redraw();
                        break;
                      }
                      session.local_mask_filter_name = f.name;
                      session.local_mask_loaded = true;
                      (void)st;
                      response_text = "Load from: " + f.name;
                      session.set_response(response_text);
                      session.response_ok = true;
                      std::fprintf(stderr, "mask-local: Load from -> '%s' applicable=%d\n",
                                   f.name.c_str(), gap.empty() ? 1 : 0);
                    }
                    redraw();
                    break;
                  }
                  if (std::string(ctl.label) == "Select Mask" &&
                      (sk == gma2port::SheetKind::Fixture ||
                       sk == gma2port::SheetKind::Channel)) {
                    const std::size_t n = summary.filters.size();
                    if (n == 0) {
                      response_text = "Select Mask: this show carries no filter objects";
                      session.set_response(response_text);
                      session.response_ok = false;
                    } else {
                      std::size_t cur = n;
                      for (std::size_t fi = 0; fi < n; ++fi)
                        if (summary.filters[fi].name == session.mask_filter_name)
                          cur = fi;
                      const std::size_t next = (cur + 1) % n;
                      const auto& f = summary.filters[next];
                      const auto gap = gma2port::filter_application_gap(f);
                      if (!gap.empty()) {
                        response_text = "Select Mask: " + f.name +
                                        " refused (" + gap + "); keeping " +
                                        (session.mask_filter_name.empty()
                                             ? std::string("none")
                                             : session.mask_filter_name);
                        session.set_response(response_text);
                        session.response_ok = false;
                        std::fprintf(stderr, "sheet: Select Mask '%s' refused: %s\n",
                                     f.name.c_str(), gap.c_str());
                        redraw();
                        break;
                      }
                      session.mask_filter_name = f.name;
                      (void)st.set_value(st.active_tab, static_cast<std::size_t>(row),
                                         static_cast<int>(next));
                      response_text = "Select Mask: " + f.name;
                      session.set_response(response_text);
                      session.response_ok = true;
                      std::fprintf(stderr, "sheet: Select Mask -> '%s' applicable=%d\n",
                                   f.name.c_str(), gap.empty() ? 1 : 0);
                    }
                    redraw();
                    break;
                  }
                  // A Choice is held to the SAME rule as a Toggle. Cycling Readout through
                  // Natural/Percent/Decimal while no renderer reads it is the same lie as a checkbox
                  // that says On: the value looks applied and nothing on screen changes.
                  if (!gma2port::control_has_backend(sk, ctl.label)) {
                    const char* why = gma2port::control_unsupported_reason(sk, ctl.label);
                    response_text =
                        std::string(ctl.label) + ": " +
                        (why != nullptr ? why : "no backend in this port") +
                        "; value left unchanged";
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "sheet: '%s' has no backend, refused (choice kept)\n",
                                 ctl.label);
                  } else {
                    // Cycle to the next documented value. A choice list is not a checkbox, and
                    // cycling is what the desk's own cell does when clicked.
                    const int cur = st.value(st.active_tab, static_cast<std::size_t>(row));
                    const int next = ctl.choice_count == 0
                                         ? 0
                                         : (cur + 1) % static_cast<int>(ctl.choice_count);
                    (void)st.set_value(st.active_tab, static_cast<std::size_t>(row), next);
                    std::fprintf(stderr, "sheet: '%s' -> %s\n", ctl.label, ctl.choices[next]);
                  }
                } else if (ctl.kind == gma2port::ControlKind::Slider) {
                  // §A2/A3 Tools ScrollBar horizontal/vertical. Both are drawn as toggles in the
                  // dialog ("On"/"Off"), and the manual calls them options that turn the bar on/off.
                  // The vertical one has a real widget (sheet_scroll.cpp) on the Fixture and Channel
                  // sheets; horizontal is refused by name (the fixture columns fit the width, so
                  // there is no horizontal overflow to scroll).
                  if (!gma2port::control_has_backend(sk, ctl.label)) {
                    const char* why = gma2port::control_unsupported_reason(sk, ctl.label);
                    response_text = std::string(ctl.label) + ": " +
                                    (why != nullptr ? why : "no backend in this port") +
                                    "; value left unchanged";
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "sheet: '%s' has no backend, refused (slider kept)\n",
                                 ctl.label);
                  } else {
                    const int cur = st.value(st.active_tab, static_cast<std::size_t>(row));
                    const int next = cur ? 0 : 1;
                    (void)st.set_value(st.active_tab, static_cast<std::size_t>(row), next);
                    if (std::strcmp(ctl.label, "ScrollBar horizontal") == 0) {
                      session.sheet_scrollbar_horizontal = next != 0;
                      // One option switch drives both sheets' horizontal bars; each bar keeps its
                      // own offset (fixture_hscroll in columns, cue_hscroll in pixels).
                      if (next == 0) {
                        session.fixture_hscroll = 0;
                        session.cue_hscroll = 0;
                      }
                      response_text = std::string(ctl.label) + ": " + (next ? "On" : "Off");
                      session.set_response(response_text);
                      session.response_ok = true;
                      std::fprintf(stderr, "sheet: '%s' -> %d (scrollbar horizontal=%d)\n",
                                   ctl.label, next, session.sheet_scrollbar_horizontal ? 1 : 0);
                    } else {
                      session.sheet_scrollbar_vertical = next != 0;
                      response_text = std::string(ctl.label) + ": " + (next ? "On" : "Off");
                      session.set_response(response_text);
                      session.response_ok = true;
                      std::fprintf(stderr, "sheet: '%s' -> %d (scrollbar vertical=%d)\n",
                                   ctl.label, next, session.sheet_scrollbar_vertical ? 1 : 0);
                    }
                  }
                } else {
                  // §A5: a Button control is an ACTION. `Release All` was drawn and then only
                  // logged "is an action, not a value" -- a key that exists, is clickable, and does
                  // nothing. On the DMX sheet it releases the programmer, which is what the desk's
                  // own Release All does.
                  if ((sk == gma2port::SheetKind::Fixture ||
                              sk == gma2port::SheetKind::Channel) &&
                      (std::string(ctl.label) == "Clear Fixture Mask" ||
                       std::string(ctl.label) == "Clear Attribute Mask")) {
                    const bool fixture = std::string(ctl.label) == "Clear Fixture Mask";
                    if (fixture) {
                      session.local_mask.fixture_mask = false;
                      session.local_mask.fixture_invert = false;
                      session.local_mask.fixture_show_if = false;
                      session.local_mask.fixture_hide_if = false;
                    } else {
                      session.local_mask.attribute_mask = false;
                      session.local_mask.attribute_invert = false;
                      session.local_mask.attribute_show_if = false;
                      session.local_mask.attribute_hide_if = false;
                    }
                    response_text = std::string(ctl.label) + ": cleared";
                    session.set_response(response_text);
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: %s cleared\n", ctl.label);
                  } else if (sk == gma2port::SheetKind::Dmx && std::string(ctl.label) == "Release All") {
                    // §A5: "Release All снимает воздействие DMX Tester, а не выключает всё шоу."
                    //
                    // This used to send `Clear`, which pushes the PROGRAMMER to the wire -- the exact
                    // opposite of releasing: it switched the programmer on and called that releasing,
                    // and left the show untouched rather than the tester. Now it drops the tester and
                    // nothing else: cues, executors, masters and the programmer keep running, which is
                    // what makes the key mean what the spec says.
                    const bool had = console.tester_active();
                    console.clear_tester();
                    response_text = had ? "Release All: DMX Tester cleared"
                                        : "Release All: no DMX Tester levels to clear";
                    session.set_response(response_text);
                    session.response_ok = true;
                    std::fprintf(stderr, "sheet: Release All -> tester had=%d, show untouched\n",
                                 had ? 1 : 0);
                  } else {
                    // §A2/A3/A5: a Button with no handler still names WHAT is missing. Before this
                    // it always printed the generic "no backend", throwing away the recorded reason
                    // for Seq+/Seq- (and any other action the table marks unsupported on one sheet).
                    const char* why = gma2port::control_unsupported_reason(sk, ctl.label);
                    response_text = std::string(ctl.label) + ": " +
                                    (why != nullptr ? why : "no backend in this port");
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "sheet: '%s' is an action with no backend, refused\n",
                                 ctl.label);
                  }
                }
                // §A2/A3/A5 Display tab: `Readout` picks how a level is PRINTED. The manual lists
                // seven values and states the same setting also changes the Encoder Bar, so it is a
                // session value the renderer reads -- not a per-dialog tick.
                //
                // Handled BEFORE the per-sheet branches and for every sheet kind that documents it,
                // because otherwise it would be one more row that flips its own checkbox: measured
                // before this, `Readout` had no handler on Fixture, Channel or SequenceExec.
                // §A2/A3/A4/A5 Display Font: the manual's six sizes (10 12 14 16 18 22; the popup
                // screenshot is the source). The selected size reaches SessionState::sheet_font_size,
                // which Fixture, Channel, DMX and Sequence Executor layouts all read.
                // §A2/A3 Layer Mask Select Layer: the manual's dropdown selects one of the data
                // layers and is "also be selected using the Layer Control bar" -- the same
                // SessionState::active_value_layer the bar highlights and the encoder turn reads.
                if (!title_tab && std::string(ctl.label) == "Select Layer" &&
                    (sk == gma2port::SheetKind::Fixture ||
                     sk == gma2port::SheetKind::Channel)) {
                  const int lv = st.value(st.active_tab, static_cast<std::size_t>(row));
                  const std::size_t idx =
                      static_cast<std::size_t>(lv < 0 ? 0 : lv) % gma2port::kSheetLayerCount;
                  session.active_value_layer = idx;
                  response_text = std::string("Select Layer: ") + gma2port::kSheetLayers[idx];
                  session.response_ok = true;
                  session.set_response(response_text);
                  std::fprintf(stderr, "sheet: Select Layer -> %s\n", gma2port::kSheetLayers[idx]);
                }
                if (!title_tab && std::string(ctl.label) == "Font" &&
                    (sk == gma2port::SheetKind::Fixture || sk == gma2port::SheetKind::Channel ||
                     sk == gma2port::SheetKind::Dmx ||
                     sk == gma2port::SheetKind::SequenceExec)) {
                  const int fv = st.value(st.active_tab, static_cast<std::size_t>(row));
                  const auto idx = static_cast<std::size_t>(fv < 0 ? 0 : fv) % gma2port::kFontSizeCount;
                  session.sheet_font_size = std::atoi(gma2port::kFontSizes[idx]);
                  response_text = std::string("Font: size ") + gma2port::kFontSizes[idx];
                  session.response_ok = true;
                  session.set_response(response_text);
                  std::fprintf(stderr, "sheet: Font -> %s\n", gma2port::kFontSizes[idx]);
                }
                if (!title_tab && std::string(ctl.label) == "Readout" &&
                    (sk == gma2port::SheetKind::Fixture || sk == gma2port::SheetKind::Channel ||
                     sk == gma2port::SheetKind::SequenceExec ||
                     sk == gma2port::SheetKind::Dmx)) {
                  const int rv = st.value(st.active_tab, static_cast<std::size_t>(row));
                  const auto want = gma2port::readout_at(
                      rv < 0 ? 0 : static_cast<std::size_t>(rv) % gma2port::kReadoutCount);
                  session.readout = want;
                  if (gma2port::readout_supported(want)) {
                    response_text = std::string("Readout: ") + gma2port::readout_name(want);
                    session.response_ok = true;
                  } else {
                    // Natural and Physical need fixture-profile ranges this port does not decode.
                    // Naming the substitution is honest; printing an invented range is not.
                    response_text = std::string("Readout: ") + gma2port::readout_name(want) +
                                    " needs fixture-profile ranges; showing Percent instead";
                    session.response_ok = false;
                  }
                  session.set_response(response_text, session.response_ok);
                  std::fprintf(stderr, "sheet: Readout -> %s (supported=%d)\n",
                               gma2port::readout_name(want),
                               gma2port::readout_supported(want) ? 1 : 0);
                }
                // §A5: the DMX sheet's display switches must reach the MODEL, not only the dialog's
                // own stored value. Until this existed the four Show Additional variants, Absolute
                // readout and Show Only Selected were rows you could click that changed nothing on
                // screen. The mapping is by LABEL, taken from the same table the dialog draws, so a
                // renamed control cannot quietly stop applying.
                if (!title_tab && sk == gma2port::SheetKind::Dmx) {
                  const std::string& lbl = ctl.label;
                  const int v = st.value(st.active_tab, static_cast<std::size_t>(row));
                  if (lbl == "Show Additional") {
                    const auto count = static_cast<int>(gma2port::kDmxAdditionalCount);
                    const int clamped = (v < 0 || v >= count) ? 0 : v;
                    session.dmx_additional = static_cast<gma2port::DmxAdditional>(clamped);
                    std::fprintf(stderr, "dmx: additional -> %s\n",
                                 gma2port::dmx_additional_name(session.dmx_additional));
                  } else if (lbl == "DMX Readout Absolute") {
                    session.dmx_readout_absolute = v != 0;
                    std::fprintf(stderr, "dmx: absolute readout -> %d\n", v != 0 ? 1 : 0);
                  } else if (lbl == "Show Only Selected") {
                    session.dmx_only_selected = v != 0;
                    std::fprintf(stderr, "dmx: only selected -> %d\n", v != 0 ? 1 : 0);
                  } else if (lbl == "Link Encoders") {
                    session.dmx_link_encoders = v != 0;
                    response_text = std::string("Link Encoders: ") + (v != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "dmx: link encoders -> %d\n", v != 0 ? 1 : 0);
                  } else if (lbl == "Programmer Colors") {
                    // §A5: this toggle is offered TWICE (Display and Title Buttons), so both rows must
                    // reach the same state or one of them would be a dead control reading a value
                    // nobody paints with.
                    session.dmx_programmer_colors = v != 0;
                    std::fprintf(stderr, "dmx: programmer colors -> %d\n", v != 0 ? 1 : 0);
                  }
                }
                // §A3: the Channel Sheet's display switches must reach the model for the same reason
                // the DMX ones must (§A5 above). `Channel ID` and `Fixture ID` are separate
                // identifiers and separate columns, so they get separate flags -- one switch cannot
                // stand for both.
                if (!title_tab && sk == gma2port::SheetKind::Channel) {
                  const std::string clbl = ctl.label;
                  const int cv = st.value(st.active_tab, static_cast<std::size_t>(row));
                  if (clbl == "Channel Sort") {
                    session.response_ok = gma2port::set_sheet_sort(
                        session, sk, clbl, cv != 0, response_text);
                  } else if (clbl == "Channel ID") {
                    session.channel_display.channel_id = cv != 0;
                    std::fprintf(stderr, "channel: id column -> %d\n", cv != 0 ? 1 : 0);
                  } else if (clbl == "Fixture ID") {
                    session.channel_display.fixture_id = cv != 0;
                    std::fprintf(stderr, "channel: fixture column -> %d\n", cv != 0 ? 1 : 0);
                  } else if (clbl == "Hide Empty Cells") {
                    session.channel_display.hide_empty = cv != 0;
                    std::fprintf(stderr, "channel: hide empty -> %d\n", cv != 0 ? 1 : 0);
                  } else if (clbl == "Enable Mask") {
                    // §A3 Layer Mask. This toggle was drawn and read by nobody; now it filters the
                    // sheet to the selected fixtures. The other three controls in that tab
                    // (Select Mask, Follow Selected Mask, Save Mask Always) need mask STORAGE the
                    // spec does not describe, so they refuse by name instead of pretending.
                    session.channel_display.enable_mask = cv != 0;
                    std::fprintf(stderr, "channel: enable mask -> %d\n", cv != 0 ? 1 : 0);
                  } else if (clbl == "Follow Selected Mask" || clbl == "Follow Mask") {
                    // §A3 Layer Mask: manual "When this option is On, then the sheet will activate
                    // masks and the sheet will use the mask selected in the Mask Pool". The selected
                    // mask is mask_filter_name (Select Mask / Mask Control bar), so this activates
                    // channel_display.mask_active() and follows whatever name is picked.
                    session.channel_display.follow_mask = cv != 0;
                    response_text = std::string(clbl) + ": " + (cv != 0 ? "On" : "Off") +
                                    ([&](){
                                      if(!session.mask_filter_name.empty())return " ("+session.mask_filter_name+")";
                                      const auto& selection=console.selection_pool_state();
                                      const auto& profiles=console.selection_pools().profiles;
                                      if(const auto profile=profiles.find(selection.profile);profile!=profiles.end())
                                        if(const auto mask=profile->second.masks.find(selection.selected_mask);mask!=profile->second.masks.end())
                                          return " (Mask "+std::to_string(selection.selected_mask)+")";
                                      return std::string(" (no mask selected)");
                                    }());
                    session.response_ok = true;
                    std::fprintf(stderr, "channel: follow mask -> %d filter='%s'\n", cv != 0 ? 1 : 0,
                                 session.mask_filter_name.c_str());
                  } else if (clbl == "Marker") {
                    session.channel_display.markers = cv != 0;
                    response_text = std::string("Marker: ") + (cv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "channel: markers -> %d\n", cv != 0 ? 1 : 0);
                  } else if (clbl == "Layer Control") {
                    session.layer_control = cv != 0;
                    response_text = std::string("Layer Control: ") + (cv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "sheet: Layer Control -> %s\n", cv != 0 ? "On" : "Off");
                  } else if (clbl == "Preset Control" || clbl == "Mask Control" ||
                             clbl == "Multi Control") {
                    // §A2/A3 Tools: Preset/Mask/Multi Control draw the three bottom bars of the
                    // Fixture/Channel sheets (sheet_bars.cpp). Multi Control replaces the separate
                    // Preset and Mask bars with one expanding bar (manual: key_of_sheet_options_tools).
                    const bool on = cv != 0;
                    if (clbl == "Preset Control") session.preset_control = on;
                    else if (clbl == "Mask Control") session.mask_control = on;
                    else session.multi_control = on;
                    if (on && clbl != "Multi Control") session.multi_control = false;
                    response_text = std::string(clbl) + ": " + (on ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "sheet: %s -> %s\n", clbl.c_str(), on ? "On" : "Off");
                  } else if (clbl == "Symbol Feature") {
                    session.channel_display.symbol_feature = cv != 0;
                    response_text = std::string("Symbol Feature: ") + (cv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "channel: symbol feature -> %d\n", cv != 0 ? 1 : 0);
                  } else if (clbl == "Namefield") {
                    session.channel_display.namefield = cv != 0;
                    response_text = std::string("Channel Sheet: name field ") +
                                    (cv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "channel: namefield -> %d\n", cv != 0 ? 1 : 0);
                  } else if (clbl == "Cue Colors") {
                    const int clamped = (cv < 0 || cv > 2) ? 0 : cv;
                    session.channel_display.cue_colors =
                        clamped == 1 ? gma2port::FixtureDisplay::CueColors::On
                        : clamped == 2 ? gma2port::FixtureDisplay::CueColors::MyExec
                                       : gma2port::FixtureDisplay::CueColors::Off;
                    if (clamped == 2) {
                      response_text = "Cue Colors: My Exec is not modelled in this port; "
                                      "showing Off";
                      session.response_ok = false;
                      session.channel_display.cue_colors =
                          gma2port::FixtureDisplay::CueColors::Off;
                    } else {
                      response_text = std::string("Cue Colors: ") + (clamped == 1 ? "On" : "Off");
                      session.response_ok = true;
                    }
                    std::fprintf(stderr, "channel: cue colors -> %d\n", clamped);
                  } else if (clbl == "Symbol Output") {
                    const int clamped = (cv < 0 || cv > 4) ? 0 : cv;
                    session.channel_display.symbol_output =
                        static_cast<gma2port::FixtureDisplay::SymbolOutput>(clamped);
                    response_text = std::string("Symbol Output: ") +
                                    gma2port::symbol_output_name(
                                        session.channel_display.symbol_output);
                    session.response_ok = true;
                    std::fprintf(stderr, "channel: symbol output -> %d\n", clamped);
                  } else if (clbl == "Preset Readout") {
                    const int clamped = (cv < 0 || cv > 2) ? 1 : cv;
                    session.channel_display.preset_readout =
                        clamped == 0 ? gma2port::FixtureDisplay::PresetReadout::Names
                        : clamped == 2
                            ? gma2port::FixtureDisplay::PresetReadout::NumbersAndNames
                            : gma2port::FixtureDisplay::PresetReadout::Numbers;
                    response_text = std::string("Preset Readout: ") +
                                    gma2port::preset_readout_name(
                                        session.channel_display.preset_readout);
                    session.response_ok = true;
                    std::fprintf(stderr, "channel: preset readout -> %d\n", clamped);
                  }
                }
                // §A4: Link Mode decides WHICH executor the Sequence Executor Sheet follows. The model
                // (SessionState::cue_sheet_link + gma2port::cue_sheet_sequence) already existed and the
                // choice row was already drawn; nothing wrote the choice into it, so the sheet always
                // behaved as Link Selected whatever the operator picked.
                // §A2: the Fixture Sheet's Display/Layer-Mask switches. Measured before this: ALL 48
                // controls of that sheet had no handler anywhere in the click path, so every one of
                // them flipped only its own stored value while the sheet looked identical.
                //
                // Only the switches this sheet can actually honour are wired. The rest keep refusing
                // by name, which is honest; wiring one to a value nothing paints would be worse.
                // §A3 Mask (Local) on the Channel Sheet: the same rule matrix the Fixture Sheet
                // handles below writes LocalMaskRules, which channel renderer's
                // local_mask_kept_rows() pass reads. Kept separate from the Fixture branch because
                // the Fixture branch also owns Fixture-only Display labels.
                if (!title_tab && sk == gma2port::SheetKind::Channel) {
                  const std::string mlbl = ctl.label;
                  const int mv = st.value(st.active_tab, static_cast<std::size_t>(row));
                  if (mlbl == "Fixture Mask") {
                    session.local_mask.fixture_mask = mv != 0;
                    std::fprintf(stderr, "mask-local(channel): fixture mask -> %d\n", mv != 0 ? 1 : 0);
                  } else if (mlbl == "Fixture Invert") {
                    session.local_mask.fixture_invert = mv != 0;
                    std::fprintf(stderr, "mask-local(channel): fixture invert -> %d\n", mv != 0 ? 1 : 0);
                  } else if (mlbl == "Fixture Rule Show if") {
                    session.local_mask.fixture_show_if = mv != 0;
                    if (mv != 0)
                      session.local_mask.fixture_hide_if = false;
                    std::fprintf(stderr, "mask-local(channel): fixture show-if -> %d\n", mv != 0 ? 1 : 0);
                  } else if (mlbl == "Fixture Rule Hide if") {
                    session.local_mask.fixture_hide_if = mv != 0;
                    if (mv != 0)
                      session.local_mask.fixture_show_if = false;
                    std::fprintf(stderr, "mask-local(channel): fixture hide-if -> %d\n", mv != 0 ? 1 : 0);
                  } else if (mlbl == "Attribute Mask") {
                    session.local_mask.attribute_mask = mv != 0;
                    std::fprintf(stderr, "mask-local(channel): attribute mask -> %d\n", mv != 0 ? 1 : 0);
                  } else if (mlbl == "Attribute Invert") {
                    session.local_mask.attribute_invert = mv != 0;
                    std::fprintf(stderr, "mask-local(channel): attribute invert -> %d\n", mv != 0 ? 1 : 0);
                  } else if (mlbl == "Attribute Rule Show if") {
                    session.local_mask.attribute_show_if = mv != 0;
                    if (mv != 0)
                      session.local_mask.attribute_hide_if = false;
                    std::fprintf(stderr, "mask-local(channel): attribute show-if -> %d\n", mv != 0 ? 1 : 0);
                  } else if (mlbl == "Attribute Rule Hide if") {
                    session.local_mask.attribute_hide_if = mv != 0;
                    if (mv != 0)
                      session.local_mask.attribute_show_if = false;
                    std::fprintf(stderr, "mask-local(channel): attribute hide-if -> %d\n", mv != 0 ? 1 : 0);
                  }
                }
                if (!title_tab && sk == gma2port::SheetKind::Fixture) {
                  const std::string flbl = ctl.label;
                  const int fv = st.value(st.active_tab, static_cast<std::size_t>(row));
                  if (flbl == "Fixture Sort" || flbl == "Feature Sort") {
                    session.response_ok = gma2port::set_sheet_sort(
                        session, sk, flbl, fv != 0, response_text);
                  } else if (flbl == "Sheet Style") {
                    // Documented as exactly Horizontal/Vertical. Vertical is honoured for the fixture
                    // LIST (fixtures become columns); the attribute columns this port has no data for
                    // are not invented to fill the other axis.
                    session.fixture_display.style =
                        fv == 1 ? gma2port::FixtureDisplay::Style::Vertical
                                : gma2port::FixtureDisplay::Style::Horizontal;
                    response_text = std::string("Fixture Sheet style: ") +
                                    (fv == 1 ? "Vertical" : "Horizontal");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: style -> %s\n", fv == 1 ? "vertical" : "horizontal");
                  } else if (flbl == "Hide Empty Cells") {
                    session.fixture_display.hide_empty = fv != 0;
                    response_text = std::string("Fixture Sheet: hide empty ") +
                                    (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: hide empty -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Namefield") {
                    session.fixture_display.namefield = fv != 0;
                    response_text = std::string("Fixture Sheet: name field ") +
                                    (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: namefield -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Layer Control") {
                    session.layer_control = fv != 0;
                    response_text = std::string("Layer Control: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "sheet: Layer Control -> %s\n", fv != 0 ? "On" : "Off");
                  } else if (flbl == "Preset Control" || flbl == "Mask Control" ||
                             flbl == "Multi Control") {
                    const bool on = fv != 0;
                    if (flbl == "Preset Control") session.preset_control = on;
                    else if (flbl == "Mask Control") session.mask_control = on;
                    else session.multi_control = on;
                    if (on && flbl != "Multi Control") session.multi_control = false;
                    response_text = std::string(flbl) + ": " + (on ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "sheet: %s -> %s\n", flbl.c_str(), on ? "On" : "Off");
                  } else if (flbl == "Cue Colors") {
                    // Choice: Off / On / My Exec. "My Exec" is refused below because this port does
                    // not model per-user executor assignment, so it cannot be honoured honestly.
                    const int clamped = (fv < 0 || fv > 2) ? 0 : fv;
                    session.fixture_display.cue_colors =
                        clamped == 1 ? gma2port::FixtureDisplay::CueColors::On
                        : clamped == 2 ? gma2port::FixtureDisplay::CueColors::MyExec
                                       : gma2port::FixtureDisplay::CueColors::Off;
                    if (clamped == 2) {
                      response_text = "Cue Colors: My Exec is not modelled in this port; "
                                      "showing Off";
                      session.response_ok = false;
                      session.fixture_display.cue_colors = gma2port::FixtureDisplay::CueColors::Off;
                    } else {
                      response_text = std::string("Cue Colors: ") + (clamped == 1 ? "On" : "Off");
                      session.response_ok = true;
                    }
                    std::fprintf(stderr, "fixture: cue colors -> %d\n", clamped);
                  } else if (flbl == "Symbol Feature") {
                    session.fixture_display.symbol_feature = fv != 0;
                    response_text = std::string("Symbol Feature: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: symbol feature -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Symbol Output") {
                    // Choice with five documented values. The square shows "combined intensity and
                    // color output"; this port has intensity and decodes no colour values, so the
                    // square is drawn from intensity ONLY rather than inventing a colour axis.
                    const int clamped = (fv < 0 || fv > 4) ? 0 : fv;
                    session.fixture_display.symbol_output =
                        static_cast<gma2port::FixtureDisplay::SymbolOutput>(clamped);
                    response_text = std::string("Symbol Output: ") +
                                    gma2port::symbol_output_name(session.fixture_display.symbol_output);
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: symbol output -> %d\n", clamped);
                  } else if (flbl == "Preset Readout") {
                    const int clamped = (fv < 0 || fv > 2) ? 1 : fv;
                    session.fixture_display.preset_readout =
                        clamped == 0 ? gma2port::FixtureDisplay::PresetReadout::Names
                        : clamped == 2
                            ? gma2port::FixtureDisplay::PresetReadout::NumbersAndNames
                            : gma2port::FixtureDisplay::PresetReadout::Numbers;
                    response_text = std::string("Preset Readout: ") +
                                    gma2port::preset_readout_name(session.fixture_display.preset_readout);
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: preset readout -> %d\n", clamped);
                  } else if (flbl == "Follow Selected Mask" || flbl == "Follow Mask") {
                    session.fixture_display.follow_mask = fv != 0;
                    response_text = std::string(flbl) + ": " + (fv != 0 ? "On" : "Off") +
                                    ([&](){
                                      if(!session.mask_filter_name.empty())return " ("+session.mask_filter_name+")";
                                      const auto& selection=console.selection_pool_state();
                                      const auto& profiles=console.selection_pools().profiles;
                                      if(const auto profile=profiles.find(selection.profile);profile!=profiles.end())
                                        if(const auto mask=profile->second.masks.find(selection.selected_mask);mask!=profile->second.masks.end())
                                          return " (Mask "+std::to_string(selection.selected_mask)+")";
                                      return std::string(" (no mask selected)");
                                    }());
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: follow mask -> %d filter='%s'\n", fv != 0 ? 1 : 0,
                                 session.mask_filter_name.c_str());
                  } else if (flbl == "Marker") {
                    session.fixture_display.markers = fv != 0;
                    response_text = std::string("Marker: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: markers -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Merge Same Values") {
                    session.fixture_display.merge_same_values = fv != 0;
                    response_text = std::string("Merge Same Values: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: merge same values -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Enable Mask") {
                    session.fixture_display.enable_mask = fv != 0;
                    response_text = std::string("Fixture Sheet: enable mask ") +
                                    (fv != 0 ? "On" : "Off") +
                                    ([&](){
                                      if(!session.mask_filter_name.empty())return " ("+session.mask_filter_name+")";
                                      const auto& selection=console.selection_pool_state();
                                      const auto& profiles=console.selection_pools().profiles;
                                      if(const auto profile=profiles.find(selection.profile);profile!=profiles.end())
                                        if(const auto mask=profile->second.masks.find(selection.selected_mask);mask!=profile->second.masks.end())
                                          return " (Mask "+std::to_string(selection.selected_mask)+")";
                                      return std::string(" (no mask selected)");
                                    }());
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: enable mask -> %d filter='%s'\n", fv != 0 ? 1 : 0,
                                 session.mask_filter_name.c_str());
                  } else if (flbl == "Fixture Mask") {
                    session.local_mask.fixture_mask = fv != 0;
                    response_text = std::string("Fixture Mask: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: fixture mask -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Fixture Invert") {
                    session.local_mask.fixture_invert = fv != 0;
                    response_text = std::string("Fixture Invert: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: fixture invert -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Fixture Rule Show if") {
                    session.local_mask.fixture_show_if = fv != 0;
                    if (fv != 0)
                      session.local_mask.fixture_hide_if = false;
                    response_text = std::string("Fixture Rule Show if: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: fixture show-if -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Fixture Rule Hide if") {
                    session.local_mask.fixture_hide_if = fv != 0;
                    if (fv != 0)
                      session.local_mask.fixture_show_if = false;
                    response_text = std::string("Fixture Rule Hide if: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: fixture hide-if -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Attribute Mask") {
                    session.local_mask.attribute_mask = fv != 0;
                    response_text = std::string("Attribute Mask: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: attribute mask -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Attribute Invert") {
                    session.local_mask.attribute_invert = fv != 0;
                    response_text = std::string("Attribute Invert: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: attribute invert -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Attribute Rule Show if") {
                    session.local_mask.attribute_show_if = fv != 0;
                    if (fv != 0)
                      session.local_mask.attribute_hide_if = false;
                    response_text = std::string("Attribute Rule Show if: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: attribute show-if -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Attribute Rule Hide if") {
                    session.local_mask.attribute_hide_if = fv != 0;
                    if (fv != 0)
                      session.local_mask.attribute_show_if = false;
                    response_text = std::string("Attribute Rule Hide if: ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "mask-local: attribute hide-if -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Channel ID") {
                    // §A2 Display Channel ID: the show's own Channel ID from class 45
                    // (PatchEntry::channel_id), painted by the Fixture Sheet through
                    // fixture_sheet_id_text().
                    session.fixture_display.channel_id = fv != 0;
                    response_text = std::string("Fixture Sheet: Channel ID ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: channel id -> %d\n", fv != 0 ? 1 : 0);
                  } else if (flbl == "Fixture ID") {
                    // §A2 Display Fixture ID: the show's own Fixture ID (PatchEntry::fixture_id).
                    session.fixture_display.fixture_id = fv != 0;
                    response_text = std::string("Fixture Sheet: Fixture ID ") + (fv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "fixture: fixture id -> %d\n", fv != 0 ? 1 : 0);
                  }
                }
                if (!title_tab && sk == gma2port::SheetKind::SequenceExec) {
                  const std::string slbl = ctl.label;
                  const int sv = st.value(st.active_tab, static_cast<std::size_t>(row));
                  if (slbl == "Hide Timing Countdown") {
                    session.cue_hide_timing = sv != 0;
                    std::fprintf(stderr, "sheet: Hide Timing Countdown -> %d\n", sv != 0 ? 1 : 0);
                  } else if (slbl == "Autoscroll" || slbl == "Auto Scroll") {
                    // §A4 Title Buttons spells this button "Auto Scroll" while Display calls it
                    // "Autoscroll". Both names drive the one state the renderer reads
                    // (SessionState::cue_autoscroll), so neither row is a switch over nothing.
                    session.cue_autoscroll = sv != 0;
                    std::fprintf(stderr, "sheet: %s -> %d\n", slbl.c_str(), sv != 0 ? 1 : 0);
                  } else if (slbl == "Link Encoders") {
                    // §A4 Tools/Title Buttons Link Encoders: focused Sequence Executor + this flag
                    // turns the encoder bar into the Executor Toolbar (Master / Rate / Off Time).
                    session.cue_link_encoders = sv != 0;
                    response_text = std::string("Link Encoders: ") + (sv != 0 ? "On" : "Off");
                    session.response_ok = true;
                    std::fprintf(stderr, "sheet: Link Encoders -> %d\n", sv != 0 ? 1 : 0);
                  } else if (slbl == "Link Mode") {
                    const int lv = st.value(st.active_tab, static_cast<std::size_t>(row));
                    const int clamped = (lv < 0 || lv > 2) ? 0 : lv;
                    session.cue_sheet_link =
                        clamped == 0 ? gma2port::SessionState::CueSheetLink::Selected
                        : clamped == 1 ? gma2port::SessionState::CueSheetLink::NotLinked
                                       : gma2port::SessionState::CueSheetLink::LastGo;
                    const char* nm = session.cue_sheet_link == gma2port::SessionState::CueSheetLink::Selected
                                         ? "Link Selected"
                                     : session.cue_sheet_link ==
                                               gma2port::SessionState::CueSheetLink::NotLinked
                                         ? "Not Linked"
                                         : "Link Last Go";
                    std::fprintf(stderr, "sheet: Link Mode -> %s\n", nm);
                  } else if (slbl.rfind("Set", 0) == 0 && slbl.size() <= 5) {
                    // §A2/A3/A4/A5: Set1-Set10 switch the sheet's COLUMN SET. The spec lists ten in
                    // every sheet's Title Buttons but never says which columns each holds, so the
                    // mechanism is real and membership beyond Set1 stays marked unverified in
                    // cue_column_set() rather than being presented as confirmed.
                    //
                    // The number is PARSED, not indexed by string length. `slbl[3] - '0'` read "Set9"
                    // correctly and turned "Set10" into 0 -- so the tenth button silently selected
                    // the FIRST set, and "Set10" could never be reached. A value only proven by the
                    // short case is not proven.
                    // §A4 lists "Set1-Set5" for THIS sheet, while §A2/A3 list Set1-Set10 for the Fixture
                    // and Channel sheets. The two limits are different and the spec states both, so the
                    // cue sheet keeps five. An earlier change of mine raised the shared count to ten and
                    // claimed the spec named ten everywhere -- it does not: line 193 says "Set1-Set5".
                    // The parse below still handles two digits, because the fixture and channel sheets
                    // legitimately need Set10.
                    constexpr int kCueSheetSetLimit = 5;
                    int idx = 0;
                    for (std::size_t k = 3; k < slbl.size(); ++k) {
                      if (slbl[k] < '0' || slbl[k] > '9') {
                        idx = 0;
                        break;
                      }
                      idx = idx * 10 + (slbl[k] - '0');
                    }
                    if (idx >= 1 && idx <= kCueSheetSetLimit &&
                        idx <= static_cast<int>(gma2port::kCueColumnSetCount)) {
                      session.cue_column_set = static_cast<std::size_t>(idx - 1);
                      const auto& sset = gma2port::cue_column_set(session.cue_column_set);
                      std::fprintf(stderr, "sheet: %s (%s) verified=%d\n", sset.name, sset.intent,
                                   sset.verified ? 1 : 0);
                    } else {
                      // Out of range refused by name rather than aliased onto Set1.
                      std::fprintf(stderr, "sheet: %s is outside Set1-Set%d for this sheet\n",
                                   slbl.c_str(), kCueSheetSetLimit);
                    }
                  }
                }
              }
              redraw();
              break;
            }
            // Click inside the dialog but on nothing: swallow it rather than acting behind.
            break;
          }
        }
        if (ball_hit >= 0) {
          // Map the visible slot to its CELL, since slots skip Empty cells and the per-window
          // options are keyed by cell.
          std::size_t cell = SessionState::kNoWindow;
          std::size_t slot = 0;
          for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
            if (session.windows[i] == SessionState::WindowType::Empty)
              continue;
            if (slot == static_cast<std::size_t>(ball_hit)) {
              cell = i;
              break;
            }
            ++slot;
          }
          if (cell != SessionState::kNoWindow) {
            // Only SHEETS have Sheet Options. Setup/Patch/Playback/Network get nothing here, because
            // a generic options dialog for them is the universal menu the spec forbids.
            gma2port::SheetKind kind;
            const char* title = nullptr;
            switch (session.windows[cell]) {
            case SessionState::WindowType::FixtureSheet: title = "FIXTURE SHEET"; break;
            case SessionState::WindowType::ChannelSheet: title = "CHANNEL SHEET"; break;
            case SessionState::WindowType::CueSheet: title = "SEQUENCE EXECUTOR SHEET"; break;
            case SessionState::WindowType::Dmx: title = "DMX"; break;
            default: break;
            }
            if (title != nullptr && gma2port::sheet_kind_from_title(title, kind)) {
              // Reset ONLY the first time this cell is opened (or when the cell's window changed
              // kind). Re-opening the dialog used to call reset() unconditionally, which wiped every
              // value the operator had set and re-enabled the five default title buttons — so
              // "Save" saved the default array, not what the sheet was showing.
              if (session.sheet_options[cell].kind() != kind ||
                  session.sheet_options[cell].tab_count() == 0)
                session.sheet_options[cell].reset(kind);
              session.sheet_options_window = cell;
              std::fprintf(stderr, "workspace: sheet options cell %zu (%s)\n", cell,
                           gma2port::sheet_kind_name(kind));
              redraw();
              break;
            }
            std::fprintf(stderr, "workspace: cell %zu is not a sheet, no sheet options\n", cell);
          }
        }
        // A click on a Cue Sheet CELL opens that cell's type-appropriate editor (§B1). Checked before
        // the window focus below, because that branch breaks out and would swallow every sheet click.
        // The geometry comes from cue_column_layout(), the same function the renderer draws with.
        if (win_hit >= 0) {
          std::size_t cell_idx = SessionState::kNoWindow;
          std::size_t sl = 0;
          for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
            if (session.windows[i] == SessionState::WindowType::Empty)
              continue;
            if (sl == static_cast<std::size_t>(win_hit)) {
              cell_idx = i;
              break;
            }
            ++sl;
          }
          if (cell_idx != SessionState::kNoWindow &&
              (session.windows[cell_idx] == SessionState::WindowType::Pool ||
               session.windows[cell_idx] == SessionState::WindowType::ViewPool ||
               session.windows[cell_idx] == SessionState::WindowType::ChannelSheet ||
               session.windows[cell_idx] == SessionState::WindowType::Setup ||
               session.windows[cell_idx] == SessionState::WindowType::Playback ||
               session.windows[cell_idx] == SessionState::WindowType::PlaybackBig ||
               session.windows[cell_idx] == SessionState::WindowType::PlaybackSmall ||
               session.windows[cell_idx] == SessionState::WindowType::ActionButtons)) {
            // Playback Big/Small/Action Buttons (#20-22) were unreachable: this guard admitted only
            // Pool/ChannelSheet/Setup while the branch below waited for the three playback types.
            // A POOL window, or a CHANNEL SHEET. The Channel Sheet was missing from this guard, so
            // its click handler below could never run: every click on a channel row fell through to
            // the focus branch and only focused the window. Measured: four clicks on channel rows
            // produced four "workspace: focus window 1" lines and no "channel-click" at all.
            // Geometry is the SAME layout function the renderer uses, so the row a click resolves to
            // is the row that was painted.
            gma2port::Rect body{};
            std::size_t slotp = 0;
            for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (i == cell_idx) {
                const auto f = window_frames.frame(slotp);
                if (!f.empty())
                  body = gma2port::Rect{f.x, f.y + 18, f.w, f.h - 18};
                break;
              }
              ++slotp;
            }
            if (body.empty())
              body = Workspace::window_body_rect(win.width, win.height, th,
                                                 static_cast<std::size_t>(win_hit), shown);
            if (!body.empty()) {
              if(session.windows[cell_idx]==SessionState::WindowType::ViewPool){
                const int idx=pool_grid_at(pool_grid_layout(body,session.pool_grid_for(cell_idx)),mx,my);
                if(idx>=0){const int id=1+session.pool_scroll_for(cell_idx)+idx;if(line.empty()){if(const auto* chosen=session.user_views.find(id)){if(!accept_info_pick({gma2port::InfoObjectKind::View,static_cast<int>(native_profile_slot?native_profile_slot:1),id})){restore_view(*chosen);session.set_response("Recalled "+chosen->name,true);std::fprintf(stderr,"view-pool: recalled view=%d\n",id);}}else session.set_response("Empty View pool slot",false);}else session.set_response("View pool recall requires empty command line",false);}
                redraw();break;
              }
              if (session.windows[cell_idx] == SessionState::WindowType::Setup) {
                (void)setup_click(body, mx, my, cell_idx);
                redraw();
                break;
              }
              // §A3/§B2: a click on a Channel Sheet row selects that channel's FIXTURE in the
              // programmer, which is the one link the two identifiers genuinely have. Checked before
              // the pool block because a Channel Sheet is not a pool: it has channel rows.
              bool channel_handled = false;
              // §A8: a press on a playback-window cell must respect Direct Action. With it OFF an
              // Action Buttons cell is a status readout and a way into settings, NOT a Go -- the spec
              // forbids giving every cell an unconditional Go. Checked before the pool block because
              // these windows hold executor cells, not pool rows.
              if (session.windows[cell_idx] == SessionState::WindowType::Playback ||
                  session.windows[cell_idx] == SessionState::WindowType::PlaybackBig ||
                  session.windows[cell_idx] == SessionState::WindowType::PlaybackSmall ||
                  session.windows[cell_idx] == SessionState::WindowType::ActionButtons) {
                const auto wtype = session.windows[cell_idx];
                if(bank.addressing()==gma2port::ExecutorAddressing::NativeButtons){session.set_response("Native fader/button namespace not imported",false);redraw();break;}
                const auto kind = wtype == SessionState::WindowType::PlaybackBig
                                      ? gma2port::PlaybackWindowKind::PlaybackBig
                                  : (wtype == SessionState::WindowType::PlaybackSmall || wtype == SessionState::WindowType::Playback)
                                      ? gma2port::PlaybackWindowKind::PlaybackSmall
                                      : gma2port::PlaybackWindowKind::ActionButtons;
                // §B1: the editor's six actions, hit-tested in the SAME rects the renderer drew. The
                // geometry is recomputed from the same numbers (centred box, 15px rows) so a press
                // cannot land on a row nobody painted.
                if (session.executor_editor != SessionState::kNoExecutor) {
                  const int ew = std::min(body.w - 12, 210);
                  const int eh = 6 + static_cast<int>(gma2port::kExecutorEditorActionCount) * 15 + 8;
                  const int ex = body.x + (body.w - ew) / 2;
                  const int ey = body.y + (body.h - eh) / 2;
                  if (mx >= ex && mx < ex + ew && my >= ey && my < ey + eh) {
                    const int rel = my - (ey + 4 + 15);
                    const int action = rel >= 0 ? rel / 15 : -1;
                    if (action >= 0 &&
                        static_cast<std::size_t>(action) < gma2port::kExecutorEditorActionCount) {
                      const auto act =
                          static_cast<gma2port::ExecutorEditorAction>(static_cast<std::size_t>(action));
                      const char* name = gma2port::executor_editor_action_name(
                          static_cast<std::size_t>(action));
                      switch (act) {
                      case gma2port::ExecutorEditorAction::EditPreviousCue:
                      case gma2port::ExecutorEditorAction::EditCurrentCue:
                      case gma2port::ExecutorEditorAction::EditNextCue: {
                        // This window does not implement a cue-editing backend.
                        // Refuse rather than changing a generic sheet row and claiming Edit.
                        response_text = std::string(name) + ": no cue editor in this playback window";
                        session.response_ok = false;
                        break;
                      }
                      case gma2port::ExecutorEditorAction::CmdDisable:
                      case gma2port::ExecutorEditorAction::TestCmd:
                        // Both need the cue's stored CMD text, which this port does not decode -- so
                        // they refuse by NAME instead of pretending to act. §B1 lists them; decoding
                        // them is a file-format job, not a UI one.
                        response_text = std::string(name) +
                                        ": this port does not decode a cue's CMD text";
                        session.response_ok = false;
                        break;
                      case gma2port::ExecutorEditorAction::Label: {
                        // Label opens a text editor seeded with the CURRENT name, which is how every
                        // other editor in this port starts. It does not invent a name.
                        const int lbl_seq =
                            session.executors != nullptr
                                ? session.executors->sequence_of(static_cast<std::size_t>(
                                      std::max(0, session.executor_editor)))
                                : 0;
                        const int lbl_target = session.console != nullptr
                                                   ? session.console->current_cue_of(lbl_seq) : 0;
                        const auto* cue = session.console != nullptr
                                              ? session.console->find_cue(lbl_seq, lbl_target)
                                              : nullptr;
                        const auto row = std::find_if(summary.cues.begin(), summary.cues.end(),
                            [&](const auto& c) {
                              return c.number == std::to_string(lbl_seq) + "." +
                                                  std::to_string(lbl_target);
                            });
                        if (!cue || row == summary.cues.end()) {
                          response_text = "Label: no current cue row for this executor";
                          session.response_ok = false;
                          break;
                        }
                        session.edit_row = static_cast<int>(row - summary.cues.begin());
                        session.edit_column =
                            static_cast<int>(gma2port::CueColumn::Name);
                        session.edit_window = cell_idx;
                        session.edit_buffer = cue != nullptr ? cue->label : std::string();
                        response_text = "Edit label for cue " + std::to_string(lbl_target);
                        session.response_ok = true;
                        break;
                      }
                      }
                      session.set_response(response_text, session.response_ok);
                      std::fprintf(stderr, "executor-editor: %s ok=%d\n", name,
                                   session.response_ok ? 1 : 0);
                      redraw();
                      break;
                    }
                    // A press inside the box but not on a row keeps it open; a press outside closes it.
                    redraw();
                    break;
                  }
                  // Outside the box: close the temporary editor.
                  session.executor_editor = session.editor_executor = SessionState::kNoExecutor;
                  redraw();
                  break;
                }
                // The middle BODY opens the editor; an armed Action Buttons cell or a
                // fader-window button strip is an actual playback button, even at its centre.
                auto& st_mut = session.playback_settings.at(static_cast<std::size_t>(kind));
                // The Direct Action toggle drawn in the Action Buttons header is hit-tested here,
                // before any cell: without this the switch was a painted pixel nobody could press.
                if (kind == gma2port::PlaybackWindowKind::ActionButtons &&
                    gma2port::playback_direct_action_at(body.x, body.y, body.w, mx, my)) {
                  const auto da = gma2port::playback_set_direct_action(kind, st_mut,
                                                                       !st_mut.direct_action);
                  response_text = da.message;
                  session.set_response(response_text, da.ok);
                  std::fprintf(stderr, "playback-window: %s\n", da.message.c_str());
                  redraw();
                  break;
                }
                // The SAME page slice the renderer drew: cell i is bank index page_first + i.
                int idx_hit = -1;
                (void)bank.make_physical_page_available(static_cast<std::size_t>(std::max(1,session.playback_page(kind))-1));
                if (session.executors != nullptr) {
                  // ONE cell geometry for the renderer and the press (playback_cell_at), including
                  // the 3 px gap between blocks of five. The old arithmetic divided by the cell
                  // height and ignored the gap, so row 2 and below hit the wrong executor.
                  idx_hit = gma2port::playback_cell_at(body.x, body.y, body.w, body.h, kind,
                                                       gma2port::kPlaybackPageCells, mx, my);
                  if (idx_hit >= 0 && session.playback_slot_at(kind,static_cast<std::size_t>(idx_hit)) < bank.size() &&
                      (kind == gma2port::PlaybackWindowKind::ActionButtons
                           ? !st_mut.direct_action
                           : !gma2port::playback_cell_in_button(gma2port::playback_cell_rect(
                               body.x, body.y, body.w, body.h, kind,
                               static_cast<std::size_t>(idx_hit)), mx, my)) &&
                      playback_cell_middle(gma2port::playback_cell_rect(
                                               body.x, body.y, body.w, body.h, kind,
                                               static_cast<std::size_t>(idx_hit)),
                                           mx)) {
                    const std::size_t bank_mid = session.playback_slot_at(kind,static_cast<std::size_t>(idx_hit));
                    session.executor_editor = static_cast<int>(bank_mid);
                    response_text = "Edit Executor " + std::to_string(bank.executors()[bank_mid].number);
                    session.set_response(response_text);
                    session.response_ok = true;
                    std::fprintf(stderr, "executor-editor: open on %d\n",
                                 bank.executors()[bank_mid].number);
                    redraw();
                    break;
                  }
                }
                const auto& st = session.playback_settings.at(
                    static_cast<std::size_t>(kind));
                // A fader window runs from its cell's BUTTON strip (playback_cell_in_button); a bare
                // body press stays a status readout. Action Buttons run only when Direct Action is
                // on. The old playback_press_runs() was false for Big/Small ALWAYS, so a fader
                // window could never start its executor from the GUI.
                const bool in_button =
                    idx_hit >= 0 &&
                    gma2port::playback_cell_in_button(
                        gma2port::playback_cell_rect(body.x, body.y, body.w, body.h, kind,
                                                     static_cast<std::size_t>(idx_hit)),
                        mx, my);
                if (kind != gma2port::PlaybackWindowKind::ActionButtons) {
                  if (!in_button) {
                    response_text = std::string(gma2port::playback_window_name(kind)) +
                                    ": press the cell button to run, the body is the fader";
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "playback-window: body press ignored (not the button)\n");
                    redraw();
                    break;
                  }
                } else if (!gma2port::playback_press_runs(kind, st)) {
                  // A real, named refusal instead of a silent click that did nothing.
                  response_text = std::string(gma2port::playback_window_name(kind)) +
                                  ": Direct Action is off, the cell shows state only";
                  session.set_response(response_text);
                  session.response_ok = false;
                  std::fprintf(stderr, "playback-window: press refused, direct_action=0\n");
                  redraw();
                  break;
                }
                // A press that runs starts the executor's assigned sequence -- the branch allowed
                // the press and then returned success without calling Go, so a cell answered
                // "pressed" while the playhead never moved.
                if (idx_hit < 0) {
                  response_text = std::string(gma2port::playback_window_name(kind)) +
                                  ": no executor under the pointer";
                  session.set_response(response_text);
                  session.response_ok = false;
                  redraw();
                  break;
                }
                const std::size_t bank_hit = session.playback_slot_at(kind,static_cast<std::size_t>(idx_hit));
                if(bank_hit>=bank.size()){session.set_response("Executor position is not available in this show",false);redraw();break;}
                if(pending_verb_from_word(line.text())==PendingVerb::Select){
                  const bool ok=console.select_executor_slot(bank_hit);
                  if(ok){session.selected_executor=static_cast<int>(bank_hit);line.clear();}
                  session.set_response("Select Executor "+std::to_string(bank.executors()[bank_hit].number),ok);
                  std::fprintf(stderr,"playback-window: selected slot=%d ok=%d\n",bank.executors()[bank_hit].number,ok?1:0);
                  redraw();break;
                }
                const int run_seq = session.executors != nullptr
                                        ? session.executors->sequence_of(bank_hit)
                                        : 0;
                if (run_seq <= 0 || session.console == nullptr) {
                  response_text = "Executor " + std::to_string(bank.executors()[bank_hit].number) +
                                  ": no assigned sequence to run";
                  session.set_response(response_text);
                  session.response_ok = false;
                  std::fprintf(stderr, "playback-window: executor %d has no sequence\n",
                               bank.executors()[bank_hit].number);
                  redraw();
                  break;
                }
                {
                  const auto gr = console.press_executor(bank_hit, true, (ev.xbutton.state & ShiftMask) != 0);
                  if (gr.ok && bank.flashing(bank_hit))
                    flashing_executor = static_cast<int>(bank_hit);
                  response_text = gr.message.empty()
                                      ? "Executor " + std::to_string(bank.executors()[bank_hit].number) + ": Go"
                                      : gr.message;
                  session.set_response(response_text);
                  session.response_ok = gr.ok;
                  std::fprintf(stderr, "playback-window: executor %d Go seq=%d ok=%d\n",
                               bank.executors()[bank_hit].number, run_seq, gr.ok ? 1 : 0);
                  redraw();
                  break;
                }
              }
             if (session.windows[cell_idx] == SessionState::WindowType::ChannelSheet) {
                // The renderer shrinks its body by the bottom bars (sheet_bars_height) before laying
                // out the channel grid; the click geometry must use the same height.
                const int ch_bar_h = gma2port::sheet_bars_height(
                    session, static_cast<int>(SessionState::WindowType::ChannelSheet));
                const gma2port::Rect ch_body{
                    body.x, body.y, body.w,
                    (ch_bar_h > 0 && body.h > ch_bar_h) ? body.h - ch_bar_h : body.h};
                // §A2/A3 Tools ScrollBar vertical: the bar sits at the right edge of the body and is
                // hit-tested BEFORE the row mapping, through the same scrollbar_vertical_rect() the
                // renderer drew with. Press on the thumb starts a drag (MotionNotify follows); press
                // before/after it jumps one viewport. Only when the bar is needed (rows overflow).
                if (session.sheet_scrollbar_vertical) {
                  const auto grid = gma2port::channel_sheet_grid(
                      ch_body.w, ch_body.h, session.channel_display.columns, session.sheet_font_size);
                  const int visible_total =
                      static_cast<int>(gma2port::channel_visible_rows(session, summary).size());
                  const auto bar = gma2port::scrollbar_vertical_rect(
                      ch_body.x, ch_body.y, ch_body.w, ch_body.h, visible_total, grid.total_cells(),
                      session.channel_scroll);
                  const auto hit = gma2port::scrollbar_hit(bar, true, mx, my);
                  if (hit == gma2port::ScrollBarHit::Thumb) {
                    session.scrollbar_dragging = true;
                    session.scrollbar_drag_window = static_cast<int>(cell_idx);
                    session.scrollbar_drag_press_x = mx;
                    session.scrollbar_drag_press_y = my;
                    session.scrollbar_drag_start = session.channel_scroll;
                    std::fprintf(stderr, "scrollbar: channel thumb press scroll=%d\n",
                                 session.channel_scroll);
                    redraw();
                    break;
                  } else if (hit == gma2port::ScrollBarHit::BeforeThumb ||
                             hit == gma2port::ScrollBarHit::AfterThumb) {
                    const int delta = gma2port::scrollbar_click_scroll(bar, hit, true);
                    const int max_scroll = std::max(0, visible_total - grid.total_cells());
                    session.channel_scroll =
                        std::max(0, std::min(session.channel_scroll + delta, max_scroll));
                    std::fprintf(stderr, "scrollbar: channel track click scroll=%d\n",
                                 session.channel_scroll);
                    redraw();
                    break;
                  }
                }
                // §A2/A3 Tools bottom bars sit over the last rows of the body; test them before
                // the row mapping so a bar cell is never read as a channel row.
                const auto bar_hit = gma2port::sheet_bar_at(
                    session, summary, static_cast<int>(SessionState::WindowType::ChannelSheet),
                    body.x, body.y, body.w, body.h, mx, my);
                if (bar_hit.kind != gma2port::SheetBarKind::NoCell) {
                  std::string bmsg;
                  const bool okb = gma2port::apply_sheet_bar_hit(
                      session, summary, static_cast<int>(SessionState::WindowType::ChannelSheet),
                      bar_hit, bmsg);
                  response_text = bmsg;
                  session.set_response(bmsg, okb);
                  std::fprintf(stderr, "sheet bar: %s (ok=%d)\n", bmsg.c_str(), okb ? 1 : 0);
                  redraw();
                  break;
                }
                // §A3 Title Buttons on the Channel Sheet: drawn by the renderer from the SAME
                // shared geometry; pressing one toggles its option (sort, readout, masks).
                {
                  const int ch_th = std::max(
                      7, std::min(session.sheet_font_size > 0 ? session.sheet_font_size
                                                             : gma2port::Theme::kLabelH,
                                  gma2port::channel_sheet_grid(
                                      ch_body.w, ch_body.h, session.channel_display.columns,
                                      session.sheet_font_size)
                                          .row_h -
                                      2));
                  const int head_r =
                      gma2port::channel_header_heading_right(session, body.x, ch_th);
                  const auto tlay = gma2port::sheet_title_layout(
                      session, static_cast<std::size_t>(cell_idx), gma2port::SheetKind::Channel,
                      body.x, body.y, body.w, ch_th, head_r);
                  bool title_hit = false;
                  for (const auto& b : tlay.buttons) {
                    if (mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h) {
                      std::string tmsg;
                      const bool tok = gma2port::press_title_button(
                          session, gma2port::SheetKind::Channel, b.label, tmsg);
                      session.set_response(tmsg, tok);
                      std::fprintf(stderr, "channel-title-press: %s ok=%d\n", tmsg.c_str(),
                                   tok ? 1 : 0);
                      title_hit = true;
                      break;
                    }
                  }
                  if (title_hit) {
                    channel_handled = true;
                    redraw();
                    break;
                  }
                }
                // §A3 Display Columns: the SAME grid geometry the renderer drew with.
                const auto cgrid = gma2port::channel_sheet_grid(
                    ch_body.w, ch_body.h, session.channel_display.columns, session.sheet_font_size);
                const int visual = gma2port::channel_cell_at(cgrid, mx - ch_body.x, my - ch_body.y);
                if (visual >= 0) {
                  // ONE visible-row list shared with the renderer (channel_visible_rows): Layer
                  // Mask -> Mask (Local) -> Layer Mask filter -> Title Buttons Set1/Set2 -> Hide
                  // Empty Cells. The handler used to drop Mask (Local) and Follow, so a click hit a
                  // row the picture had hidden.
                  auto visible_rows = gma2port::channel_visible_rows(session, summary);
                  // §A3 Tools ScrollBar vertical: the renderer skips `channel_scroll` rows, so the
                  // clicked cell is the visible index plus the scroll offset -- same rule as the
                  // Fixture Sheet.
                  const std::size_t vpos = static_cast<std::size_t>(visual) +
                                           static_cast<std::size_t>(std::max(0, session.channel_scroll));
                  const std::size_t idx =
                      vpos < visible_rows.size() ? visible_rows[vpos] : session.channel_rows.size();
                  if (idx < session.channel_rows.size()) {
                    const auto& row = session.channel_rows[idx];
                    const int fixture = gma2port::channel_row_fixture(row);
                    if (fixture > 0) {
                      // Same path the pool uses for a fixture row: apply the command to the
                      // programmer so the selection and the response agree with a typed command.
                      const auto r = gma2port::dispatch_command(gma2port::parse_command(
                          "Fixture " + std::to_string(fixture), summary.attribute_names), session, console, programmer);
                      if(r.ok&&row.channel_id>0&&row.channel_id<=static_cast<unsigned>(std::numeric_limits<int>::max()))if(const auto* mapped=console.patch().find_authored_channel_id(static_cast<int>(row.channel_id));mapped&&mapped->fixture==fixture)console.note_public_selection_namespace(gma2port::ObjectKind::Channel);
                      response_text =
                          r.ok ? "Fixture " + std::to_string(fixture) + " selected (" +
                                     std::to_string(programmer.selection().size()) +
                                     " in programmer)"
                               : r.message;
                      session.response_ok = r.ok;
                      // Sets the pointer as well as the text. The next line is not decoration: the
                      // successful branch wrote response_text and left session.response aimed at the
                      // PREVIOUS string, so a channel click printed "shown=Z\u04б4$" -- a dangling
                      // read, and a live crash followed in the renderer.
                      session.set_response(response_text);
                      std::fprintf(stderr,
                                   "channel-click: chan_id=%u addr=%u fixture=%d ok=%d\n",
                                   static_cast<unsigned>(row.channel_id),
                                   static_cast<unsigned>(row.address), fixture, r.ok ? 1 : 0);
                    } else if (console.patch().has_authored_channel_ids()) {
                      // This row is an unpatched physical address, not a public logical ID.
                      // Never let an address click accidentally select some unrelated authored Channel.
                      response_text = "Unpatched address: select a declared logical Channel or use the DMX tester";
                      session.set_response(response_text, false);
                    } else if (session.universe == 1 && row.address > 0) {
                      const auto result = gma2port::dispatch_command(
                          gma2port::parse_command("Channel " + std::to_string(row.address), summary.attribute_names),
                          session, console, programmer);
                      response_text = result.message;
                      session.set_response(response_text, result.ok);
                    } else {
                      response_text = "Unpatched address outside U1: raw Channel commands are U1 only";
                      session.set_response(response_text, false);
                    }
                    redraw();
                    channel_handled = true;
                  }
                }
              }
              if (channel_handled)
                break;

              // §B4/#23: the pool KIND of THIS window cell (per-cell), so two Pool windows show
              // and click different pools instead of both using one session-wide kind.
              const auto kind_this = session.pool_kind_for(cell_idx);
              const auto playout = gma2port::pool_layout(body.y, body.h);
              // §B4: the rows belong to the pool KIND this window shows, so the item count, the
              // entry and the semantics all come from that one choice. The old code always used
              // presets+fixtures and inferred the kind from the row's position, which meant a
              // Sequence pool could not exist at all.
              const std::vector<gma2port::PoolItem>* pool_src = nullptr;
              const auto timer_click_items=kind_this==gma2port::PoolKind::Timer?gma2port::timer_pool_items(session):std::vector<gma2port::PoolItem>{};
              switch (kind_this) {
              case gma2port::PoolKind::Preset: pool_src = &summary.presets; break;
              case gma2port::PoolKind::Fixture: pool_src = &summary.fixtures; break;
              case gma2port::PoolKind::Sequence: pool_src = &summary.sequences; break;
              case gma2port::PoolKind::Group: pool_src = &summary.groups; break;
              case gma2port::PoolKind::Macro: pool_src = &summary.macros; break;
              case gma2port::PoolKind::Effect: pool_src = &summary.effects; break;
              case gma2port::PoolKind::Timer: pool_src = &timer_click_items; break;
              default:break;
              }
              const std::size_t pitems = pool_src != nullptr ? pool_src->size() : 0;
              const bool grid_pool=is_grid_pool(session.pool_variant_for(cell_idx));
              const int prow = grid_pool?pool_grid_at(pool_grid_layout(body,session.pool_grid_for(cell_idx)),mx,my):
                  gma2port::pool_item_at_point(playout, body.y, pitems, mx, my);
              if (prow >= 0) {
                // pool_item_at_point() answers the VISIBLE row. The list may be scrolled, so the
                // absolute item is the visible row plus the scroll offset. Skipping this made a
                // scrolled pool select the wrong object -- and, before scrolling existed, the two were
                // the same number so the defect was invisible.
                const std::size_t idx =
                    static_cast<std::size_t>(prow) +
                    static_cast<std::size_t>(session.pool_scroll_for(cell_idx));
                PoolItem entry;
                bool slot_occupied=false;
                if(grid_pool) {
                  if(idx>=static_cast<std::size_t>(kind_this==PoolKind::Preset?999:9999))break;
                  const int type=pool_preset_type(session.pool_variant_for(cell_idx),static_cast<int>(session.active_attribute_tab));
                  const auto number=(type<0?std::string{}:std::to_string(type)+".")+std::to_string(idx+1);
                  const auto it=std::find_if(pool_src->begin(),pool_src->end(),[&](const auto& item){return item.number==number;});
                  slot_occupied=it!=pool_src->end()&&(kind_this!=PoolKind::Effect||!it->name.empty());
                  if(slot_occupied)entry=*it;
                  else entry.number=number;
                }else {
                  if(idx>=pitems)break;
                  entry=(*pool_src)[idx];slot_occupied=true;
                }
                if(slot_occupied&&ev.xbutton.button==Button1&&line.empty()){
                  using IK=gma2port::InfoObjectKind;gma2port::InfoObjectKey object;
                  const int id=std::atoi(entry.number.c_str());
                  switch(kind_this){
                    case PoolKind::Fixture:object={IK::Fixture,id,0};break;
                    case PoolKind::Group:object={IK::Group,id,0};break;
                    case PoolKind::Sequence:object={IK::Sequence,id,0};break;
                    case PoolKind::Effect:object={IK::Effect,id,0};break;
                    case PoolKind::Macro:object={IK::Macro,id,0};break;
                    case PoolKind::Timer:object={IK::Timer,id,0};break;
                    case PoolKind::Preset:{const auto dot=entry.number.find('.');if(dot!=std::string::npos)object={IK::Preset,std::atoi(entry.number.substr(0,dot).c_str()),std::atoi(entry.number.substr(dot+1).c_str())};break;}
                    default:break;
                  }
                  if(accept_info_pick(object)){redraw();break;}
                }
                const bool is_fixture = kind_this == gma2port::PoolKind::Fixture;
                // §A1: a right click edits the ELEMENT instead of acting on it. The pool had no
                // button distinction at all, so a right click applied a preset exactly like a left click.
                // Refused BY NAME for kinds whose label nothing can store: an editor that wrote nowhere
                // would be a switch that lies.
                std::string label_word=line.text();
                label_word.erase(std::remove_if(label_word.begin(),label_word.end(),[](unsigned char c){return std::isspace(c);}),label_word.end());
                std::transform(label_word.begin(),label_word.end(),label_word.begin(),[](unsigned char c){return std::tolower(c);});
                if (ev.xbutton.button == Button3 || label_word=="assignassign" || label_word=="label") {
                  if(!slot_occupied) {session.set_response("Empty pool cell",false);redraw();break;}
                  if (kind_this == gma2port::PoolKind::Group) {
                    const int gnum = std::atoi(entry.number.c_str());
                    session.pool_edit_row = gnum-1;
                    session.pool_edit_preset_key = -1;
                    session.pool_edit_buffer = session.programmer != nullptr
                                                   ? session.programmer->group_label(gnum)
                                                   : std::string();
                    if (session.pool_edit_buffer.empty())
                      session.pool_edit_buffer = entry.name;
                    response_text = "Edit Group " + entry.number;
                    session.set_response(response_text);
                    session.response_ok = true;
                    std::fprintf(stderr, "pool-edit: group %s buffer='%s'\n", entry.number.c_str(),
                                 session.pool_edit_buffer.c_str());
                  } else if (kind_this == gma2port::PoolKind::Preset) {
                    // §A1: a preset can now be named (Programmer::label_preset), so the pool editor must
                    // reach it instead of refusing. The element's `number` is already the typed address
                    // "<type>.<slot>", which is exactly what preset_key() packs -- so a typed preset and a
                    // flat one with the same digits keep separate names.
                    // PoolItem carries only the address text, so the type and slot come from `number`,
                    // which is already "<type>.<slot>" -- the form the operator types.
                    const auto dot = entry.number.find('.');
                    const int ptype = dot == std::string::npos
                                          ? 0
                                          : std::atoi(entry.number.substr(0, dot).c_str());
                    const int pslot = dot == std::string::npos
                                          ? std::atoi(entry.number.c_str())
                                          : std::atoi(entry.number.substr(dot + 1).c_str());
                    const int pkey = gma2port::Programmer::preset_key(ptype, pslot);
                    if (!gma2port::Programmer::preset_key_valid(ptype, pslot)) {
                      // An out-of-range address from a show must not turn into -1, which is the
                      // "this is a group edit" sentinel: the editor would label a group instead
                      // (audit R3 P0-A).
                      response_text = "Edit Preset " + entry.number + ": address out of range";
                      session.set_response(response_text);
                      session.response_ok = false;
                      break;
                    }
                    session.pool_edit_row = static_cast<int>(idx);
                    session.pool_edit_preset_key = pkey;
                    session.pool_edit_buffer = session.programmer != nullptr
                                                   ? session.programmer->preset_label(pkey)
                                                   : std::string();
                    if (session.pool_edit_buffer.empty())
                      session.pool_edit_buffer = entry.name;
                    response_text = "Edit Preset " + entry.number;
                    session.set_response(response_text);
                    session.response_ok = true;
                    std::fprintf(stderr, "pool-edit: preset %s key=%d buffer='%s'\n",
                                 entry.number.c_str(), pkey, session.pool_edit_buffer.c_str());
                  } else {
                    response_text = std::string("this port cannot relabel a ") +
                                    gma2port::pool_kind_keyword(kind_this) + " element";
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "pool-edit: refused for kind=%s\n",
                                 gma2port::pool_kind_keyword(kind_this));
                  }
                  line.set_text("");
                  redraw();
                  break;
                }
                // The command line can hold a half-typed prefix ("Copy " or "Copy Group"), so the
                // hardware verb is the FIRST word, not the whole string. pending_verb_from_word()
                // matches a complete word by contract, which is why this slicing lives here.
                const std::string line_text = line.text();
                const std::string first_word = line_text.substr(0, line_text.find(' '));
                const auto verb = gma2port::pending_verb_from_word(first_word);
                // §B4: the kind comes from the WINDOW, not from a preset/fixture binary. A group cell
                // used to be labelled "Preset N" because only two kinds existed in this branch.
                const auto kind = kind_this;
                // §B4/#35: an empty macro slot (class 0 in the macro pool chain, decoded with an
                // empty name) is NOT a clickable macro. Passing true here presented it as occupied
                // and a click answered success without running anything.
                const bool has_objects = slot_occupied && (kind != gma2port::PoolKind::Macro || !entry.name.empty());
                if(kind==PoolKind::Effect){
                  int n=0;const auto first=entry.number.data(),last=first+entry.number.size();const auto conv=std::from_chars(first,last,n);
                  if(!has_objects)session.set_response("Empty Effect pool slot",false);
                  else if(!line.empty()&&verb!=PendingVerb::Select)session.set_response("Effect pool action unsupported; use a decoded effect",false);
                  else if(conv.ec==std::errc{}&&conv.ptr==last&&n>0&&console.effects().find(n)){console.set_selected_effect(n);session.set_response("Effect "+std::to_string(n)+" selected",true);}
                  else session.set_response("Effect "+entry.number+": native definition not decoded; playback refused",false);
                  redraw();break;
                }
                auto pc = gma2port::pool_click(kind, verb, has_objects);
                if(grid_pool && !session.pool_copy_source_number.empty() && (verb==PendingVerb::Copy||verb==PendingVerb::Move))
                  pc.action=verb==PendingVerb::Copy?PoolAction::Copy:PoolAction::Move;
                std::fprintf(stderr, "pool-click: row %d (%s %s) verb=%d action=%d\n", prow,
                             gma2port::pool_kind_keyword(kind), entry.number.c_str(),
                             static_cast<int>(verb), static_cast<int>(pc.action));
                session.window_pool_selected[cell_idx] = static_cast<int>(idx);
                // §B4: Copy / Move from a pool is TWO clicks -- source, then target -- and the model
                // already says so (pool_click returns expects_target). Until now the handler ignored
                // that flag, so a Copy click reported a copy and copied nothing.
                if (pc.action == gma2port::PoolAction::Copy ||
                    pc.action == gma2port::PoolAction::Move) {
                  const bool is_move = pc.action == gma2port::PoolAction::Move;
                  if (!session.pool_copy_source_number.empty()) {
                    const std::string src = session.pool_copy_source_number;
                    session.pool_copy_source_number.clear();
                    const bool still_exists = pool_src && std::any_of(pool_src->begin(), pool_src->end(),
                        [&](const auto& item) { return item.number == src; });
                    if (session.pool_copy_kind != kind || is_move != session.pool_copy_is_move || !still_exists) {
                      response_text = "copy/move source changed or disappeared; start again";
                      session.response_ok = false;
                    } else {
                      const std::string dst = entry.number;
                      const std::string kw = gma2port::pool_kind_keyword(kind);
                      const std::string action = std::string(is_move ? "Move " : "Copy ") + kw + " " + src + " At " + kw + " " + dst;
                      const auto parsed = gma2port::parse_command(action, summary.attribute_names);
                      auto result = gma2port::dispatch_command(parsed, session, console, programmer);
                      apply_session_command(parsed, action, result);
                      response_text = result.message;
                      session.response_ok = result.ok;
                      if (result.ok) line.set_text("");
                    }
                  } else {
                    session.pool_copy_source_number = entry.number;
                    session.pool_copy_kind = kind;
                    session.pool_copy_is_move = is_move;
                    response_text = std::string(is_move ? "Move " : "Copy ") + entry.number +
                                    " -> now click the target cell";
                    session.response_ok = true;
                  }
                  session.set_response(response_text, session.response_ok);
                  redraw();
                  break;
                }
                if (pc.action == gma2port::PoolAction::Refused) {
                  response_text = pc.reason != nullptr ? pc.reason : "refused";
                  session.response_ok = false;
                } else if (pc.action == gma2port::PoolAction::Delete) {
                  // §B4: Delete + cell removes the object. The model has answered Delete all along;
                  // without this branch the click silently selected the cell instead.
                  const std::string kw = gma2port::pool_kind_keyword(kind);
                  std::string pretty = kw;
                  if (!pretty.empty())
                    pretty[0] = static_cast<char>(
                        std::toupper(static_cast<unsigned char>(pretty[0])));
                  const std::string action = "Delete " + pretty + " " + entry.number;
                  const auto parsed = gma2port::parse_command(action, summary.attribute_names);
                  auto result = gma2port::dispatch_command(parsed, session, console, programmer);
                  apply_session_command(parsed, action, result);
                  response_text = result.message;
                  session.response_ok = result.ok;
                  if (result.ok) line.set_text("");
                } else if (pc.action == gma2port::PoolAction::Store) {
                  const std::string action = "Store " + std::string(gma2port::pool_kind_keyword(kind)) + " " + entry.number;
                  auto parsed = gma2port::parse_command(action, summary.attribute_names);
                  if(grid_pool&&kind==PoolKind::Preset&&!parsed.container.preset_addresses.empty())
                    parsed.preset_scope=session.pending_preset_scope;
                  else if(session.pending_preset_scope!=PresetScope::Legacy){
                    session.pending_preset_scope=PresetScope::Legacy;
                    session.set_response("Explicit preset scope needs a typed preset cell",false);line.clear();redraw();break;
                  }
                  session.pending_preset_scope=PresetScope::Legacy;
                  auto result = gma2port::dispatch_command(parsed, session, console, programmer);
                  apply_session_command(parsed, action, result);
                  response_text = result.message;
                  session.response_ok = result.ok;
                  if (result.ok) line.set_text("");
                } else if (kind == gma2port::PoolKind::Group) {
                  // §B4: a group cell SELECTS the group's fixtures. That is the one thing a group cell
                  // means on the desk, and without it the pool was a list of names. The fixtures come
                  // from the PROGRAMMER's group store, the same source `Group N` reads, so a pool cell
                  // and the typed command cannot disagree.
                  int gnum = 0;
                  for (char ch : entry.number)
                    if (ch >= '0' && ch <= '9')
                      gnum = gnum * 10 + (ch - '0');
                  // Imported and authored groups recall through the same programmer
                  // slot. The summary can display a refused membership but cannot
                  // reinterpret a subfixture ID as a port fixture number.
                  const auto cmd=parse_command("Group "+entry.number,summary.attribute_names);
                  const auto r=dispatch_command(cmd,session,console,programmer);
                  session.set_response(r.message,r.ok);redraw();break;
                } else if (is_fixture) {
                  // A fixture row SELECTS the fixture. The pool item's own number is the show's
                  // position for that fixture, and collect_names() always fills it, so there is no
                  // fallback to the patch table any more.
                  //
                  // There used to be one: `pentries[idx - summary.presets.size()]`. It was written when
                  // the fixture pool and the preset pool were one concatenated list, and it survived
                  // after they were split. Once the fixture pool came from the real fixture class the
                  // subtraction became an off-by-N that pointed at the wrong entry -- measured: the pool
                  // reports 70 fixture rows while only 33 are patched, so any index past 33 either
                  // slipped out of range or named a different fixture. The branch was unreachable
                  // anyway, because `entry.number` is never empty; an unreachable wrong answer is still
                  // a trap, so it is gone.
                  const std::string fxid = entry.number;
                  if (fxid.empty()) {
                    response_text = "this fixture has no number in the show";
                    session.response_ok = false;
                  } else {
                    const auto r = gma2port::dispatch_command(
                        gma2port::parse_command("Fixture " + fxid, summary.attribute_names),
                        session, console, programmer);
                    response_text =
                        r.ok ? "Fixture " + fxid + " selected (" +
                                   std::to_string(programmer.selection().size()) + " in programmer)"
                             : r.message;
                    session.response_ok = r.ok;
                  }
                } else {
                  // The remaining kinds name themselves through pool_kind_keyword(), so a Sequence or a
                  // Macro cell cannot answer "Preset N" -- the mislabelling this branch used to do for
                  // every kind it did not recognise.
                  const std::string kw = gma2port::pool_kind_keyword(kind);
                  std::string pretty = kw;
                  if (!pretty.empty())
                    pretty[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(pretty[0])));
                  if (kind == gma2port::PoolKind::Preset) {
                    // A preset cell carries a real address ("5.1" = Color 1), and the click must go
                    // through BOTH stages a typed command does: the programmer stages the preset,
                    // and the console copies the result into seats_[1]/channels_/attributes_ that
                    // the DMX frame is built from. Calling only programmer.apply left the click
                    // reporting success while the output never moved.
                    const auto cmd = gma2port::parse_command("Preset " + entry.number,
                                                            summary.attribute_names);
                    if(grid_pool&&programmer.selection().empty()&&!cmd.target.preset_addresses.empty()){
                      const auto [type,slot]=cmd.target.preset_addresses.front();
                      const auto ids=programmer.preset_eligible(Programmer::preset_key(type,slot),console.patch());
                      if(ids.empty()){session.set_response("No eligible stored fixtures",false);redraw();break;}
                      Command select;select.kind=CommandKind::Select;select.target.kind=ObjectKind::Fixture;
                      for(int id:ids)select.target.ranges.push_back({id,id});
                      const auto r=dispatch_command(select,session,console,programmer);
                      response_text=r.message;session.response_ok=r.ok;
                    }else{
                      const auto r=dispatch_command(cmd,session,console,programmer);
                      response_text=r.message;session.response_ok=r.ok;
                    }
                  } else if (kind == gma2port::PoolKind::Macro) {
                    // §B4/#35: a macro cell RUNS the macro through the SAME `Macro N` command the
                    // command line uses. The old branch printed "Macro N <name>" and answered
                    // ok=true while executing nothing -- a click that claimed a result it did not
                    // produce. The console refuses by name when the macro does not exist (e.g. a
                    // show-defined class-89 macro whose body this port cannot decode), so a click
                    // never invents a run.
                    const auto r = console.apply(
                        gma2port::parse_command(kw + " " + entry.number, summary.attribute_names),
                        programmer);
                    // A show-defined macro slot whose body this port cannot decode is not the same
                    // as a macro that does not exist: say which it is. (The console only knows the
                    // macros typed in this session.)
                    if (!r.ok && r.message.find("does not exist") != std::string::npos &&
                        !entry.number.empty())
                      response_text = "Macro " + entry.number +
                                      " exists in the show but its commands are not decoded in this "
                                      "port" +
                                      (entry.name.empty() ? std::string() : " (\"" + entry.name + "\")");
                    else
                      response_text = r.message;
                    // set_response() defaults ok=true; pass the real status so a show-defined
                    // macro the port cannot decode is not logged as shown_ok=1 (audit R3 §4.4).
                    session.set_response(response_text, r.ok);
                    session.response_ok = r.ok;
                  } else {
                    response_text = pretty + " " + entry.number + "  " + entry.name;
                    session.response_ok = true;
                  }
                }
                session.set_response(response_text, session.response_ok);
                redraw();
                break;
              }
            }
          }
          if (cell_idx != SessionState::kNoWindow &&
              session.windows[cell_idx] == SessionState::WindowType::CueSheet) {
            gma2port::Rect body{};
            std::size_t slot2 = 0;
            for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (i == cell_idx) {
                const auto f = window_frames.frame(slot2);
                if (!f.empty())
                  body = gma2port::Rect{f.x, f.y + 18, f.w, f.h - 18};
                break;
              }
              ++slot2;
            }
            if (body.empty())
              body = Workspace::window_body_rect(win.width, win.height, th,
                                                 static_cast<std::size_t>(win_hit), shown);
            if (!body.empty()) {
              // §A4 Assign Executor: when the sheet is in Not Linked with nothing pinned, the body IS
              // the chooser, so the press belongs to it and must be resolved BEFORE the cue cells --
              // otherwise a click on an executor row would select whatever cue happens to be under it.
              if (session.cue_sheet_link == gma2port::SessionState::CueSheetLink::NotLinked &&
                  gma2port::cue_sheet_sequence(session) == 0 && session.executors != nullptr) {
                std::vector<std::string> names;
                std::vector<int> seqs;
                for (std::size_t i = 0; i < session.executors->size(); ++i) {
                  const int seq = session.executors->sequence_of(i);
                  seqs.push_back(seq);
                  std::string nm = "Seq " + std::to_string(seq);
                  if (seq > 0 && static_cast<std::size_t>(seq - 1) < summary.sequences.size())
                    nm = summary.sequences[static_cast<std::size_t>(seq - 1)].name;
                  names.push_back(nm);
                }
                const auto chooser_rows = gma2port::assign_executor_rows(names, seqs);
                const auto alay = gma2port::assign_executor_layout(
                    body.x,
                    body.y + gma2port::cue_column_layout(body.x, body.y, body.w, body.h,
                                                         session.sheet_font_size)
                                 .header_h,
                    body.w,
                    body.h - gma2port::cue_column_layout(body.x, body.y, body.w, body.h,
                                                         session.sheet_font_size)
                                 .header_h);
                const int crow =
                    gma2port::assign_executor_row_at(alay, chooser_rows.size(), mx, my);
                if (crow >= 0 && static_cast<std::size_t>(crow) < chooser_rows.size()) {
                  const auto& picked = chooser_rows[static_cast<std::size_t>(crow)];
                  session.cue_sheet_executor = picked.executor - 1; // stored 0-based
                  response_text = "Assign Executor " + std::to_string(picked.executor) + ": " +
                                  picked.label;
                  session.set_response(response_text);
                  session.response_ok = true;
                  std::fprintf(stderr, "assign-executor: exec=%d seq=%d '%s'\n", picked.executor,
                               picked.sequence, picked.label.c_str());
                  redraw();
                  break;
                }
              }
              const auto lay =
                  session.sheet_scrollbar_horizontal
                      ? gma2port::cue_column_layout(body.x, body.y, body.w, body.h,
                                                    session.sheet_font_size, session.cue_hscroll,
                                                    true)
                      : gma2port::cue_column_layout(body.x, body.y, body.w, body.h,
                                                    session.sheet_font_size);
              // §A4 Tools ScrollBar horizontal (Sequence Executor sheet): same hit-test/drag
              // protocol as the vertical bar, over the bar scrollbar_horizontal_rect() drew.
              if (session.sheet_scrollbar_horizontal) {
                const int content =
                    gma2port::cue_hscroll_content_width(session.sheet_font_size);
                const int cue_bar_h = gma2port::sheet_bars_height(
                    session, static_cast<int>(SessionState::WindowType::CueSheet));
                const int cue_eff_h =
                    (cue_bar_h > 0 && body.h > cue_bar_h) ? body.h - cue_bar_h : body.h;
                if (content > body.w) {
                  const auto bar = gma2port::scrollbar_horizontal_rect(
                      body.x, body.y, body.w, cue_eff_h, content, body.w, session.cue_hscroll);
                  const auto hit = gma2port::scrollbar_hit(bar, false, mx, my);
                  if (hit == gma2port::ScrollBarHit::Thumb) {
                    session.scrollbar_dragging = true;
                    session.scrollbar_drag_window = static_cast<int>(cell_idx);
                    session.scrollbar_drag_horizontal = true;
                    session.scrollbar_drag_press_x = mx;
                    session.scrollbar_drag_press_y = my;
                    session.scrollbar_drag_start = session.cue_hscroll;
                    std::fprintf(stderr, "scrollbar: cue horizontal thumb press scroll=%d\n",
                                 session.cue_hscroll);
                    redraw();
                    break;
                  } else if (hit == gma2port::ScrollBarHit::BeforeThumb ||
                             hit == gma2port::ScrollBarHit::AfterThumb) {
                    const int delta = gma2port::scrollbar_click_scroll(bar, hit, false);
                    const int max_scroll = gma2port::cue_hscroll_max(body.w, session.sheet_font_size);
                    session.cue_hscroll =
                        std::max(0, std::min(session.cue_hscroll + delta, max_scroll));
                    std::fprintf(stderr, "scrollbar: cue horizontal track click scroll=%d\n",
                                 session.cue_hscroll);
                    redraw();
                    break;
                  }
                }
              }
              // §A3 Tools ScrollBar vertical (Sequence Executor sheet): hit-test before row
              // mapping through the same scrollbar_vertical_rect() the renderer drew with.
              if (session.sheet_scrollbar_vertical) {
                const int seq = gma2port::cue_sheet_sequence(session);
                int total_rows = 0;
                for (std::size_t i = 0; i < summary.cues.size(); ++i) {
                  if (i < summary.cue_sequences.size() &&
                      summary.cue_sequences[i] != static_cast<std::size_t>(seq))
                    continue;
                  ++total_rows;
                }
                const int visible_rows = std::max(1, (body.h - lay.header_h) / lay.row_h);
                const auto bar = gma2port::scrollbar_vertical_rect(
                    body.x, body.y, body.w, body.h, total_rows, visible_rows, session.cue_scroll);
                const auto hit = gma2port::scrollbar_hit(bar, true, mx, my);
                if (hit == gma2port::ScrollBarHit::Thumb) {
                  session.scrollbar_dragging = true;
                  session.scrollbar_drag_window = static_cast<int>(cell_idx);
                  session.scrollbar_drag_press_x = mx;
                  session.scrollbar_drag_press_y = my;
                  session.scrollbar_drag_start = session.cue_scroll;
                  std::fprintf(stderr, "scrollbar: cue thumb press scroll=%d\n",
                               session.cue_scroll);
                  redraw();
                  break;
                } else if (hit == gma2port::ScrollBarHit::BeforeThumb ||
                           hit == gma2port::ScrollBarHit::AfterThumb) {
                  const int delta = gma2port::scrollbar_click_scroll(bar, hit, true);
                  const int max_scroll = std::max(0, total_rows - visible_rows);
                  session.cue_scroll =
                      std::max(0, std::min(session.cue_scroll + delta, max_scroll));
                  std::fprintf(stderr, "scrollbar: cue track click scroll=%d\n",
                               session.cue_scroll);
                  redraw();
                  break;
                }
              }
              // A point must be inside the sheet body horizontally: with the natural-width table
              // shifted left, lay.x[c] can sit outside [body.x, body.x + body.w) and a click on the
              // neighbouring window must not select that off-screen cell.
              const int col = (mx < body.x + 1 || mx >= body.x + body.w - 1)
                                  ? -1
                                  : gma2port::cue_column_at_point(lay, body.y, mx, my);
              const int local_row=gma2port::cue_row_at_point(lay,body.x,body.y,mx,my);
              const int sequence=gma2port::cue_sheet_sequence(session);
              const int bar_h=sheet_bars_height(session,static_cast<int>(SessionState::WindowType::CueSheet));
              const int effective_h=(bar_h>0&&body.h>bar_h)?body.h-bar_h:body.h;
              const auto visible_rows=static_cast<std::size_t>(std::max(0,(effective_h-lay.header_h)/lay.row_h));
              const auto rows=visible_cue_rows(summary,sequence,
                  static_cast<std::size_t>(std::max(0,session.cue_scroll)),visible_rows,
                  session.cue_autoscroll,console.current_cue_of(sequence));
              const int row=local_row>=0&&static_cast<std::size_t>(local_row)<rows.size()
                  ?static_cast<int>(rows[static_cast<std::size_t>(local_row)]):-1;
              // With horizontal scrolling ON every column is reachable; the clipped point check
              // above takes care of the off-screen ones instead of dropping columns by index.
              const std::size_t shown_cols = session.sheet_scrollbar_horizontal
                                                 ? gma2port::kCueColumnCount
                                                 : gma2port::cue_visible_columns(body.w);
              if (col >= 0 && static_cast<std::size_t>(col) < shown_cols && row >= 0 &&
                  static_cast<std::size_t>(row) < summary.cues.size() &&
                  // §A4 Set1-Set5: a column the active set does not show is not clickable. Without
                  // this, a press in the blank space where a filtered-out column stands would open an
                  // editor on a cell the operator cannot see.
                  gma2port::cue_column_in_set(
                      session.cue_column_set,
                      gma2port::cue_column_at(static_cast<std::size_t>(col)))) {
                // §B splits the two gestures: a PLAIN click selects the cell, a RIGHT-click (or
                // Edit+click) opens its editor. Opening the editor on any click made selection --
                // which the spec uses for cue operations -- impossible to express.
                const bool want_editor = ev.xbutton.button == Button3 || session.shift_layer;
                if (!want_editor) {
                  if (session.sel_row == row && session.sel_column == col &&
                      session.sel_window == cell_idx) {
                    // A second click on the SAME cell opens the editor, the desk's short form of
                    // Edit+click now that selection already happened.
                    std::fprintf(stderr, "cell-select: second click on same cell, opening editor\n");
                  } else {
                    session.sel_row = row;
                    session.sel_column = col;
                    session.sel_window = cell_idx;
                    std::fprintf(stderr, "cell-select: window %zu row %d col %d\n", cell_idx + 1,
                                 row, col);
                    redraw();
                    break;
                  }
                } else {
                  session.sel_row = row;
                  session.sel_column = col;
                  session.sel_window = cell_idx;
                }
                session.edit_row = row;
                session.edit_column = col;
                session.edit_window = cell_idx;
                // Seed the buffer with the CURRENT value from the show, so editing starts from what
                // is there rather than from an empty box.
                const auto& cue = summary.cues[static_cast<std::size_t>(row)];
                gma2port::CueCellValues v;
                v.number=cue_number_from_row(cue.number);
                v.name = cue.name;
                // Same rule as the sheet's renderer: the trigger comes from the console or is blank. Two
                // sites seeding the same editor from two different answers is how the value shown and the
                // value edited drift apart.
                {
                  int cue_seq = 0;
                  if (static_cast<std::size_t>(row) < summary.cue_sequences.size())
                    cue_seq = static_cast<int>(summary.cue_sequences[static_cast<std::size_t>(row)]);
                  v.trigger = gma2port::cue_trigger_from_console(session.console, cue_seq, v.number);
                  if (session.console != nullptr) {
                    const gma2port::StoredCue* sc = session.console->find_cue(cue_seq, v.number);
                    if (sc != nullptr) {
                      v.mode = sc->block ? "Block" : "Normal";
                      if(sc->command) v.cmd=sc->command->text();
                    }
                  }
                }
                if (static_cast<std::size_t>(row) < summary.cue_timings.size()) {
                  const auto& tm = summary.cue_timings[static_cast<std::size_t>(row)];
                  v.fade = gma2port::format_time(tm.in_fade);
                  v.out_fade = gma2port::format_time(tm.out_fade);
                  v.delay = gma2port::format_time(tm.in_delay);
                  v.out_delay = gma2port::format_time(tm.out_delay);
                }
                const auto colk = gma2port::cue_column_at(static_cast<std::size_t>(col));
                session.edit_buffer = gma2port::cue_cell(v, colk).text;
                // The first keystroke REPLACES the shown value, as on the desk.
                session.edit_fresh = true;
                std::fprintf(stderr, "cell-edit: window %zu row %d col %s (editor %d)\n",
                             cell_idx + 1, row, gma2port::cue_column_heading(colk),
                             static_cast<int>(gma2port::cue_column_editor(colk)));
                redraw();
                break;
              }
            }
          }
          // §A6: the Patch window's Layers column and its bottom bar. The press is resolved against
          // the CELL's own rectangle -- the same one the renderer drew into. Resolving it against a
          // full-screen rect was the draw/hit disagreement this project keeps hitting: the bar was
          // painted in the cell and hit-tested somewhere else, so a press on a visible button did
          // nothing at all.
          if (cell_idx != SessionState::kNoWindow &&
              session.windows[cell_idx] == SessionState::WindowType::Patch) {
            gma2port::Rect body{};
            std::size_t slot2 = 0;
            for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (i == cell_idx) {
                const auto f = window_frames.frame(slot2);
                if (!f.empty())
                  body = gma2port::Rect{f.x, f.y + 18, f.w, f.h - 18};
                break;
              }
              ++slot2;
            }
            if (body.empty())
              body = Workspace::window_body_rect(win.width, win.height, th,
                                                 static_cast<std::size_t>(win_hit), shown);
            if (!body.empty()) {
              const int bar_h = gma2port::kPatchBarHeight;
              const int bar_y = body.y + body.h - bar_h - 2;
              const auto lay = gma2port::patch_layer_layout(body.x, body.y + 16, body.w,
                                                           body.h - 16 - bar_h - 2);
              const int lrow = gma2port::patch_layer_at(lay, session.patch_layers.layers.size(), mx,
                                                       my);
              if (lrow >= 0) {
                session.patch_layers.active = static_cast<std::size_t>(lrow);
                session.patch_layers_active = true;
                response_text = "Layer " +
                                session.patch_layers.layers[session.patch_layers.active].name + " (";
                response_text +=
                    std::to_string(
                        session.patch_layers.layers[session.patch_layers.active].fixtures.size()) +
                    " fixtures)";
                session.set_response(response_text);
                session.response_ok = true;
                std::fprintf(stderr, "patch-layer: active=%d sites=%zu\n", lrow,
                             session.patch_layers.layers[session.patch_layers.active]
                                 .fixtures.size());
                redraw();
                break;
              }
              // §A6: the bottom bar belongs to whichever TABLE is active, and nothing ever set this
              // back to false. Once a layer was clicked the Fixtures table became UNREACHABLE: its bar
              // was drawn but no path in the running program could make it the target. A press on a
              // fixture row makes the Fixtures table active, which is the table just acted on.
              {
                const int fx_row = ui.patch_table_row_at(win.width, win.height, mx, my);
                if (fx_row >= 0 && session.patch_layers_active) {
                  session.patch_layers_active = false;
                  std::fprintf(stderr, "patch-table: fixtures table active (row %d)\n", fx_row);
                  redraw();
                  break;
                }
              }
              const int bb =
                  gma2port::patch_bar_at(body.x + 4, bar_y + 2, body.w - 8, mx, my);
              // §B3: the wizard is modal -- a press inside it edits a field and a press outside closes
              // it. Checked BEFORE the bars so an open wizard cannot be clicked through into a Layer
              // command underneath it.
              if (session.fixture_wizard >= 0) {
                const int ww = std::min(body.w - 16, 260);
                const int wh = 6 + static_cast<int>(gma2port::kWizardFieldCount) * 16 + 8;
                const int wx = body.x + (body.w - ww) / 2;
                const int wy = body.y + (body.h - wh) / 2;
                if (mx >= wx && mx < wx + ww && my >= wy && my < wy + wh) {
                  const int rel = my - (wy + 4 + 16);
                  const int field = rel >= 0 ? rel / 16 : -1;
                  if (field >= 0 &&
                      static_cast<std::size_t>(field) < gma2port::kWizardFieldCount) {
                    session.wizard_field = field;
                    response_text = std::string(gma2port::wizard_field_name(
                                        static_cast<std::size_t>(field))) +
                                    ": " +
                                    (session.wizard_values[static_cast<std::size_t>(field)].empty()
                                         ? std::string("(empty)")
                                         : session.wizard_values[static_cast<std::size_t>(field)]);
                    session.set_response(response_text);
                    session.response_ok = true;
                    std::fprintf(stderr, "wizard: field %d '%s'\n", field,
                                 gma2port::wizard_field_name(static_cast<std::size_t>(field)));
                    redraw();
                    break;
                  }
                  redraw();
                  break;
                }
                session.fixture_wizard = -1;
                session.wizard_field = -1;
                redraw();
                break;
              }
              // §A6: the bottom bar's buttons depend on WHICH TABLE is active. Checking the Layers bar
              // unconditionally meant the Fixtures table's own buttons could never be pressed, so the
              // "corresponding operations" existed on screen and nowhere else.
              if (!session.patch_layers_active) {
                const int fb =
                    gma2port::patch_fixture_at(body.x + 4, bar_y + 2, body.w - 8, mx, my);
                if (fb >= 0) {
                  const auto fbutton = gma2port::patch_fixture_button(static_cast<std::size_t>(fb));
                  // §B3: Live refuses the structural fixture operations by NAME, for the same reason the
                  // Layers bar does -- Delete and Cut rebuild the show's structure.
                  if (!gma2port::patch_fixture_allowed(session.patch_mode, fbutton)) {
                    response_text =
                        std::string(gma2port::patch_fixture_button_label(fbutton)) +
                        ": not available in " + gma2port::patch_mode_name(session.patch_mode) +
                        " (it changes the show structure)";
                    session.set_response(response_text);
                    session.response_ok = false;
                    std::fprintf(stderr, "patch-fx-bar: refused in live: %s\n",
                                 gma2port::patch_fixture_button_label(fbutton));
                    redraw();
                    break;
                  }
                  // The operations act on the SELECTION (the spec's sentence), and they unpatch
                  // through the one table that owns the entries.
                  if (programmer.selection_kind() == gma2port::ObjectKind::Channel) {
                    session.set_response("Patch fixtures: raw Channel selection is not a fixture selection", false);
                    redraw();
                    break;
                  }
                  const auto fres = gma2port::patch_fixtures_apply(
                      gma2port::patch_selected_from(session), fbutton,
                      session.patch_fixture_clipboard,
                      [&](const std::vector<int>&) {
                        const auto result = console.unpatch_selected(programmer);
                        return std::pair{result.ok, result.message};
                      });
                  if (fres.ok && !fres.removed.empty()) {
                    for (auto& layer : session.patch_layers.layers)
                      layer.fixtures.erase(std::remove_if(layer.fixtures.begin(), layer.fixtures.end(),
                          [&](int fixture) {
                            return std::find(fres.removed.begin(), fres.removed.end(), fixture) !=
                                   fres.removed.end();
                          }), layer.fixtures.end());
                  }
                  response_text = std::string(gma2port::patch_fixture_button_label(fbutton)) +
                                  ": " + fres.reason;
                  session.set_response(response_text);
                  session.response_ok = fres.ok;
                  std::fprintf(stderr,
                               "patch-fx-bar: %s ok=%d removed=%zu refused=%zu %s\n",
                               gma2port::patch_fixture_button_label(fbutton), fres.ok ? 1 : 0,
                               fres.removed.size(), fres.refused.size(), fres.reason.c_str());
                  redraw();
                  break;
                }
              }
              if (bb >= 0) {
                const auto button = gma2port::patch_bar_button(static_cast<std::size_t>(bb));
                // §B3: in Live a structural operation is refused by NAME. Silently doing nothing would
                // be the decorative button the spec rejects; doing it would rebuild a structure Live
                // promises not to touch.
                if (!gma2port::patch_bar_allowed(session.patch_mode, button)) {
                  response_text = std::string(gma2port::patch_bar_label(button)) +
                                  ": not available in " +
                                  gma2port::patch_mode_name(session.patch_mode) +
                                  " (it changes the show structure)";
                  session.set_response(response_text);
                  session.response_ok = false;
                  std::fprintf(stderr, "patch-bar: refused in live: %s\n",
                               gma2port::patch_bar_label(button));
                  redraw();
                  break;
                }
                std::string why;
                const bool changed = gma2port::patch_layers_apply(session.patch_layers, button, why);
                response_text = std::string(gma2port::patch_bar_label(button)) + ": " + why;
                session.set_response(response_text);
                session.response_ok = changed;
                std::fprintf(stderr, "patch-bar: %s changed=%d %s\n",
                             gma2port::patch_bar_label(button), changed ? 1 : 0, why.c_str());
                redraw();
                break;
              }
            }
          }
          // §A1/A2: a click on a STAGE VIEW top-bar button. The rectangles come from
          // stage_bar_rect(), the SAME function the renderer draws from, so a painted button and a
          // clickable button cannot be different rectangles. Each button reaches real state or refuses
          // with the reason -- five dead labels would repeat the defect A/B #24 records.
          if (cell_idx != SessionState::kNoWindow &&
              session.windows[cell_idx] == SessionState::WindowType::StageView) {
            gma2port::Rect body{};
            std::size_t slot3 = 0;
            for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (i == cell_idx) {
                const auto f = window_frames.frame(slot3);
                if (!f.empty())
                  body = gma2port::Rect{f.x, f.y + 18, f.w, f.h - 18};
                break;
              }
              ++slot3;
            }
            if (body.empty())
              body = Workspace::window_body_rect(win.width, win.height, th,
                                                 static_cast<std::size_t>(win_hit), shown);
            if (!body.empty()) {
              const auto sb = gma2port::stage_bar_at(body.x, body.y, body.w, mx, my);
              if (sb != gma2port::StageBarButton::Count) {
                const char* lbl = gma2port::stage_bar_label(sb);
                bool stage_ok = false;
                if (sb == StageBarButton::ZoomToFit && session.stage_preview.enabled) {
                  const auto& geo = stage_geometry_for_current();
                  const auto scene = stage_3d_scene(console, programmer.selection_kind()==ObjectKind::Fixture
                                                      ? programmer.selection() : std::vector<int>{});
                  if(prepare_stage_camera(cell_idx)){
                    const auto previous=session.stage_preview.camera;
                    stage_ok=stage_preview_action(session.stage_preview,StagePreviewButton::Fit,geo,scene);
                    if(stage_ok){const auto result=commit_stage_camera(cell_idx,previous);stage_ok=result.ok;response_text=result.message;}
                  }else response_text="Linked camera viewpoint unavailable";
                } else {
                  stage_ok = gma2port::stage_bar_action(sb, session.stage_zoom_to_fit,response_text);
                }
                session.set_response(response_text, stage_ok);
                std::fprintf(stderr, "stage-bar: %s ok=%d\n", lbl,
                             session.response_ok ? 1 : 0);
                redraw();
                break;
              }
              const auto layout = stage_preview_layout(body);
              const auto control = stage_preview_button_at(layout,mx,my);
              if (control != StagePreviewButton::Count && ev.xbutton.button == Button1) {
                if (!stage_preview_output_safe(session.protocol)) {
                  session.stage_preview.enabled = false;
                  session.set_response("3D preview is simulation-only while a DMX output sink is active",false);
                  std::fprintf(stderr,"stage-3d: refused active output sink\n");
                  redraw();
                  break;
                }
                const auto& geo = stage_geometry_for_current();
                const auto scene = stage_3d_scene(console, programmer.selection_kind()==ObjectKind::Fixture
                                                    ? programmer.selection() : std::vector<int>{});
                const bool pose_edit=control==StagePreviewButton::Fit||control==StagePreviewButton::ZoomIn||control==StagePreviewButton::ZoomOut;
                if(pose_edit&&session.stage_preview.enabled&&!prepare_stage_camera(cell_idx)){redraw();break;}
                const auto previous=session.stage_preview.camera;
                if(control==StagePreviewButton::Scenery&&world_stage_scoped()){session.set_response("World scope: native scenery has no verified fixture ownership",false);redraw();break;}
                bool ok = stage_preview_action(session.stage_preview, control, geo, scene);
                response_text = ok ? std::string("Native stage preview: ")+stage_preview_label(control,session.stage_preview.enabled)
                                   : "Enable 3D preview first";
                if(ok&&pose_edit){const auto result=commit_stage_camera(cell_idx,previous);ok=result.ok;response_text=result.message;}
                if(ok&&control==StagePreviewButton::Mode&&session.stage_preview.enabled){if(!prepare_stage_camera(cell_idx)){ok=false;response_text="Linked camera viewpoint unavailable";}}
                if (ok && control == StagePreviewButton::Scenery) {
                  response_text = session.stage_preview.scenery_visible ? "3D scenery shown" : "3D scenery hidden";
                  std::fprintf(stderr,"stage-3d: scenery visible=%d\n",session.stage_preview.scenery_visible?1:0);
                }
                session.set_response(response_text,ok);
                std::fprintf(stderr,"stage-3d: control=%d enabled=%d ok=%d\n",
                  static_cast<int>(control),session.stage_preview.enabled?1:0,ok?1:0);
                redraw();
                break;
              }
              if (session.stage_preview.enabled && ev.xbutton.button == Button1 &&
                  layout.viewport.contains(mx,my)) {
                if(!prepare_stage_camera(cell_idx)){redraw();break;}
                stage_drag = {true,false,mx,my,mx,my,layout.viewport,cell_idx};
                break;
              }
            }
          }
          // §B2: a click on a FIXTURE SHEET row selects that fixture and the encoders follow it.
          // Selection reaches the Programmer through the same `Select Fixture N` command the command
          // line uses, so a mouse click and a typed command cannot mean two different things.
          if (cell_idx != SessionState::kNoWindow &&
              session.windows[cell_idx] == SessionState::WindowType::FixtureSheet) {
            gma2port::Rect body{};
            std::size_t slot2 = 0;
            for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (i == cell_idx) {
                const auto f = window_frames.frame(slot2);
                if (!f.empty())
                  body = gma2port::Rect{f.x, f.y + 18, f.w, f.h - 18};
                break;
              }
              ++slot2;
            }
            if (body.empty())
              body = Workspace::window_body_rect(win.width, win.height, th,
                                                 static_cast<std::size_t>(win_hit), shown);
            if (!body.empty()) {
              // The bottom bars (Preset/Mask/Multi Control) cover the last rows of the body; the
              // renderer shrinks its layout by sheet_bars_height() before drawing, so the hit test
              // must use the same effective height.
              const int fx_bar_h = gma2port::sheet_bars_height(
                  session, static_cast<int>(SessionState::WindowType::FixtureSheet));
              const gma2port::Rect fx_body{body.x, body.y, body.w,
                                           (fx_bar_h > 0 && body.h > fx_bar_h) ? body.h - fx_bar_h
                                                                               : body.h};
              // §A2 Title Buttons: a press on a header button toggles the OPTION that button
              // stands for (manual key_of_sheet_options_title_buttons). The rects come from the
              // SAME layout the renderer drew with; before this the buttons were painted and dead.
              if (session.fixture_display.style == gma2port::FixtureDisplay::Style::Horizontal) {
                auto flay_t = gma2port::fixture_sheet_layout(fx_body.y, fx_body.h,
                                                             session.sheet_font_size);
                const int th_t = std::max(
                    7, std::min(session.sheet_font_size > 0 ? session.sheet_font_size
                                                            : gma2port::Theme::kLabelH,
                                flay_t.row_h - 2));
                constexpr int kMinCellW_t = 34;
                constexpr int kNarrowLevelOffset_t = 96;
                if (fx_body.w - flay_t.level_offset - 6 < kMinCellW_t &&
                    fx_body.w - kNarrowLevelOffset_t - 6 >= kMinCellW_t)
                  flay_t.level_offset = kNarrowLevelOffset_t;
                const int heading_right_t = gma2port::fixture_header_heading_right(
                    fx_body.x, th_t, flay_t.level_offset);
                const auto tlay = gma2port::fixture_title_layout(
                    session, static_cast<std::size_t>(cell_idx), fx_body.x, fx_body.y, fx_body.w,
                    th_t, heading_right_t);
                bool title_hit = false;
                for (const auto& b : tlay.buttons) {
                  if (mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h) {
                    std::string tmsg;
                    const bool tok = gma2port::press_title_button(
                        session, gma2port::SheetKind::Fixture, b.label, tmsg);
                    session.set_response(tmsg, tok);
                    std::fprintf(stderr, "fixture-title-press: %s ok=%d\n", tmsg.c_str(),
                                 tok ? 1 : 0);
                    title_hit = true;
                    break;
                  }
                }
                if (title_hit) {
                  redraw();
                  break;
                }
              }
              // §A2 Tools ScrollBar horizontal (Fixture sheet): same protocol as the vertical bar,
              // with the scrollbar_horizontal_rect() the renderer drew. Checked BEFORE the vertical
              // bar and the row mapping because the track lies over the bottom row of the sheet.
              if (session.sheet_scrollbar_horizontal &&
                  session.fixture_display.style == gma2port::FixtureDisplay::Style::Horizontal) {
                const auto hl = gma2port::fixture_hscroll_layout(session, body.w);
                const int bar_h = gma2port::sheet_bars_height(
                    session, static_cast<int>(SessionState::WindowType::FixtureSheet));
                const int eff_h = (bar_h > 0 && body.h > bar_h) ? body.h - bar_h : body.h;
                if (hl.total > hl.visible && hl.visible > 0) {
                  const auto bar = gma2port::scrollbar_horizontal_rect(
                      body.x, body.y, body.w, eff_h, static_cast<int>(hl.total),
                      static_cast<int>(hl.visible), session.fixture_hscroll);
                  const auto hit = gma2port::scrollbar_hit(bar, false, mx, my);
                  if (hit == gma2port::ScrollBarHit::Thumb) {
                    session.scrollbar_dragging = true;
                    session.scrollbar_drag_window = static_cast<int>(cell_idx);
                    session.scrollbar_drag_horizontal = true;
                    session.scrollbar_drag_press_x = mx;
                    session.scrollbar_drag_press_y = my;
                    session.scrollbar_drag_start = session.fixture_hscroll;
                    std::fprintf(stderr, "scrollbar: fixture horizontal thumb press scroll=%d\n",
                                 session.fixture_hscroll);
                    redraw();
                    break;
                  } else if (hit == gma2port::ScrollBarHit::BeforeThumb ||
                             hit == gma2port::ScrollBarHit::AfterThumb) {
                    const int delta = gma2port::scrollbar_click_scroll(bar, hit, false);
                    const int max_scroll = std::max(
                        0, static_cast<int>(hl.total) - static_cast<int>(hl.visible));
                    session.fixture_hscroll =
                        std::max(0, std::min(session.fixture_hscroll + delta, max_scroll));
                    std::fprintf(stderr, "scrollbar: fixture horizontal track click scroll=%d\n",
                                 session.fixture_hscroll);
                    redraw();
                    break;
                  }
                }
              }
              // §A2/A3 Tools ScrollBar vertical (Fixture sheet): same hit-test and drag protocol as
              // the Channel sheet, with the scrollbar_vertical_rect() the renderer drew.
              if (session.sheet_scrollbar_vertical &&
                  session.fixture_display.style == gma2port::FixtureDisplay::Style::Horizontal) {
                const auto flay = gma2port::fixture_sheet_layout(fx_body.y, fx_body.h,
                                                                 session.sheet_font_size);
                const int visible_total =
                    static_cast<int>(gma2port::fixture_visible_rows(session, summary).size());
                const auto bar = gma2port::scrollbar_vertical_rect(
                    fx_body.x, fx_body.y, fx_body.w, fx_body.h, visible_total, flay.max_rows,
                    session.fixture_scroll);
                const auto hit = gma2port::scrollbar_hit(bar, true, mx, my);
                if (hit == gma2port::ScrollBarHit::Thumb) {
                  session.scrollbar_dragging = true;
                  session.scrollbar_drag_window = static_cast<int>(cell_idx);
                  session.scrollbar_drag_press_x = mx;
                  session.scrollbar_drag_press_y = my;
                  session.scrollbar_drag_start = session.fixture_scroll;
                  std::fprintf(stderr, "scrollbar: fixture thumb press scroll=%d\n",
                               session.fixture_scroll);
                  redraw();
                  break;
                } else if (hit == gma2port::ScrollBarHit::BeforeThumb ||
                           hit == gma2port::ScrollBarHit::AfterThumb) {
                  const int delta = gma2port::scrollbar_click_scroll(bar, hit, true);
                  const int max_scroll = std::max(0, visible_total - flay.max_rows);
                  session.fixture_scroll =
                      std::max(0, std::min(session.fixture_scroll + delta, max_scroll));
                  std::fprintf(stderr, "scrollbar: fixture track click scroll=%d\n",
                               session.fixture_scroll);
                  redraw();
                  break;
                }
              }
              // §A2/A3 Tools bottom bars (Fixture sheet): same hit-test the Channel sheet uses.
              {
                const auto bar_hit = gma2port::sheet_bar_at(
                    session, summary, static_cast<int>(SessionState::WindowType::FixtureSheet),
                    body.x, body.y, body.w, body.h, mx, my);
                if (bar_hit.kind != gma2port::SheetBarKind::NoCell) {
                  std::string bmsg;
                  const bool okb = gma2port::apply_sheet_bar_hit(
                      session, summary, static_cast<int>(SessionState::WindowType::FixtureSheet),
                      bar_hit, bmsg);
                  session.set_response(bmsg, okb);
                  std::fprintf(stderr, "sheet bar: %s (ok=%d)\n", bmsg.c_str(), okb ? 1 : 0);
                  redraw();
                  break;
                }
              }
              const auto fitems = console.patch().entries();
              // §A2 Sheet Style / sorting / masks (#42,44,45,51,54,59): the renderer walks
              // fixture_visible_rows() -- sorted and filtered -- and the click resolves the SAME list,
              // and then the entry's OWN index. Indexing fitems[frow] directly selected the unfiltered
              // entry behind a sorted or masked row.
              const std::vector<std::size_t> vrows = gma2port::fixture_visible_rows(session, summary);
              // Visible row/column under the pointer for the style the renderer drew.
              int visible_slot = -1;
              if (session.fixture_display.style == gma2port::FixtureDisplay::Style::Vertical) {
                const auto vlay = gma2port::fixture_vertical_layout(
                    body.x, body.y, body.w, body.h, session.fixture_display.columns,
                    session.sheet_font_size);
                visible_slot = gma2port::fixture_column_at_point(
                    vlay, body.x, body.y, body.w, body.h, mx, my,
                    static_cast<int>(vrows.size()));
              } else {
                // The renderer lays the rows out in the footer-shrunk body (fx_body); a click on
                // the last row painted above the bars must resolve through the same layout.
                const auto flay =
                    gma2port::fixture_sheet_layout(fx_body.y, fx_body.h, session.sheet_font_size);
                visible_slot = gma2port::fixture_row_at_point(flay, fx_body.y, mx, my);
              }
              const std::size_t slot =
                  visible_slot < 0 ? vrows.size()
                                   : static_cast<std::size_t>(visible_slot) +
                                         static_cast<std::size_t>(std::max(0, session.fixture_scroll));
              const int frow =
                  slot < vrows.size() ? static_cast<int>(vrows[slot]) : -1;
              if (frow >= 0 && static_cast<std::size_t>(frow) < fitems.size()) {
                // The renderer lists patch entries in console order, so the row index is the entry
                // index. Using the entry's OWN fixture id (not the row number) is what makes a
                // mis-addressed show still selectable: ID != DMX address.
                const std::string fxnum = std::to_string(fitems[static_cast<std::size_t>(frow)].fixture);
                session.sel_row = frow;
                session.sel_column = 0;
                session.sel_window = cell_idx;
                // §B2: `Edit` pending + a press on a fixture opens the Edit Fixture POP-UP instead of
                // just selecting. That is the second of the three documented ways in, and without it
                // the pop-up was reachable only by typing the whole command.
                // pending_verb_from_word() matches a COMPLETE word by contract and the line holds
                // "Edit " with a trailing space, so the first word is what must be tested -- the same
                // slicing the pool cells needed.
                const std::string edit_line = line.text();
                if (gma2port::pending_verb_from_word(edit_line.substr(0, edit_line.find(' '))) ==
                    gma2port::PendingVerb::Edit) {
                  session.edit_fixture = fitems[static_cast<std::size_t>(frow)].fixture;
                  line.set_text("");
                  response_text = "Edit Fixture " + fxnum + ": modules and attributes";
                  session.set_response(response_text);
                  session.response_ok = true;
                  std::fprintf(stderr, "edit-fixture: opened by Edit+click on row %d fixture %s\n",
                               frow, fxnum.c_str());
                  redraw();
                  break;
                }
                const auto cmd = gma2port::parse_command("Select Fixture " + fxnum,
                                                         summary.attribute_names);
                auto sres = console.apply_programmer(cmd,programmer);
                const auto cres = console.apply(cmd, programmer);
                if (!cres.message.empty()) {
                  sres.ok = cres.ok;
                  sres.message = cres.message;
                }
                response_text = sres.message.empty() ? "Fixture " + fxnum : sres.message;
                session.set_response(response_text);
                session.response_ok = sres.ok;
                std::fprintf(stderr, "fixture-select: row %d fixture %s -> ok=%d selection=%zu\n",
                             frow, fxnum.c_str(), sres.ok ? 1 : 0,
                             programmer.selection().size());
                redraw();
                break;
              }
            }
          }
          // §A5/A2/A3 Tools ScrollBar vertical + DMX cell click inside the DMX WINDOW's own body:
          // the scrollbar shares dmx_grid_metrics() with the renderer, and a channel cell is hit
          // tested through dmx_channel_at_in() with the current row offset.
          if (cell_idx != SessionState::kNoWindow &&
              session.windows[cell_idx] == SessionState::WindowType::Dmx) {
            gma2port::Rect body{};
            std::size_t slot2 = 0;
            for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
              if (session.windows[i] == SessionState::WindowType::Empty)
                continue;
              if (i == cell_idx) {
                const auto f = window_frames.frame(slot2);
                if (!f.empty())
                  body = gma2port::Rect{f.x, f.y + 18, f.w, f.h - 18};
                break;
              }
              ++slot2;
            }
            if (body.empty())
              body = gma2port::Workspace::window_body_rect(win.width, win.height, ui.theme(),
                                                 static_cast<std::size_t>(win_hit), shown);
            if (!body.empty() && body.contains(mx, my)) {
              // The universe -/+ buttons live in the header of THIS body: the same geometry the
              // renderer draws with.
              const int ustep = ui.universe_button_at_in(
                  gma2port::Ui::Rect{body.x, body.y, body.w, body.h}, mx, my);
              if (ustep != 0) {
                const int next = static_cast<int>(session.universe) + ustep;
                if (next >= 1 && next <= 65535) {
                  session.universe = static_cast<std::uint16_t>(next);
                  std::fprintf(stderr, "universe: %u\n", static_cast<unsigned>(session.universe));
                }
                redraw();
                break;
              }
              if (session.sheet_scrollbar_vertical) {
                const auto dg = gma2port::dmx_grid_metrics(body.w, body.h, session.dmx_columns,
                                                           session.sheet_font_size);
                const auto bar = gma2port::scrollbar_vertical_rect(
                    body.x, body.y, body.w, body.h, dg.total_rows, dg.visible_rows,
                    session.dmx_scroll);
                const auto hit = gma2port::scrollbar_hit(bar, true, mx, my);
                if (hit == gma2port::ScrollBarHit::Thumb) {
                  session.scrollbar_dragging = true;
                  session.scrollbar_drag_window = static_cast<int>(cell_idx);
                  session.scrollbar_drag_press_x = mx;
                  session.scrollbar_drag_press_y = my;
                  session.scrollbar_drag_start = session.dmx_scroll;
                  std::fprintf(stderr, "scrollbar: dmx thumb press scroll=%d\n", session.dmx_scroll);
                  redraw();
                  break;
                } else if (hit == gma2port::ScrollBarHit::BeforeThumb ||
                           hit == gma2port::ScrollBarHit::AfterThumb) {
                  const int delta = gma2port::scrollbar_click_scroll(bar, hit, true);
                  const int max_scroll = std::max(0, dg.total_rows - dg.visible_rows);
                  session.dmx_scroll =
                      std::max(0, std::min(session.dmx_scroll + delta, max_scroll));
                  std::fprintf(stderr, "scrollbar: dmx track click scroll=%d\n",
                               session.dmx_scroll);
                  redraw();
                  break;
                }
              }
              const int ch = ui.dmx_channel_at_in(
                  gma2port::Ui::Rect{body.x, body.y, body.w, body.h}, mx, my,
                  session.dmx_columns, session.sheet_font_size, session.dmx_scroll);
              if (ch > 0) {
                const auto& sel = programmer.selection();
                if (sel.size() == 1 && programmer.selection_kind() == gma2port::ObjectKind::Fixture) {
                  const int fixture = sel.front();
                  const auto r = console.apply(
                      gma2port::parse_command(
                          "Patch Fixture " + std::to_string(fixture) + " At Universe " +
                              std::to_string(session.universe) + " Address " + std::to_string(ch),
                          summary.attribute_names),
                      programmer);
                  session.set_response(r.message, r.ok);
                  std::fprintf(stderr, "dmx-click: u=%u channel=%d fixture=%d ok=%d %s\n",
                               static_cast<unsigned>(session.universe), ch, fixture, r.ok ? 1 : 0,
                               r.message.c_str());
                } else {
                  session.set_response("Patch click: select exactly one fixture (not a raw channel)", false);
                  std::fprintf(stderr, "dmx-click: channel=%d no single fixture selected\n", ch);
                }
                redraw();
                break;
              }
            }
          }
        }
        if (win_hit >= 0) {
          session.focus_window = static_cast<std::size_t>(win_hit);
          std::fprintf(stderr, "workspace: focus window %d\n", win_hit);
          redraw();
          break;
        }
        // Original interaction: an empty area opens the real tabbed menu,
        // never inserts an unsolicited Fixture Sheet. All clients share the
        // same visible catalogue and geometry.
        if (session.has_workspace() && ev.xbutton.button==Button1) {
          const auto area=Workspace::window_area_rect(win.width,win.height,th);
          if(is_empty_workspace(window_frames,area,mx,my)) {
            session.basic_window_menu_open=true;
            basic_menu_x=mx;basic_menu_y=my;
            session.basic_window_tab=BasicWindowTab::Sheets;
            session.basic_window_notice.clear();
            std::fprintf(stderr,"basic-window: opened screen=%d\n",static_cast<int>(session.screen_view));
            redraw();
            break;
          }
        }
        if(handle_executor_hit(mx,my,ev.xbutton,th))break;
      }
      // Encoders next: they sit above the keypad and act on the selection, so a click
      // meant for PAN must never fall through to a key that types a digit.
      {
        bool handled = false;
        for (std::size_t i = 0; i < gma2port::Ui::encoder_count(); ++i) {
          for (const int side : {-1, 1}) {
            const auto r = ui.encoder_rect(win.width, win.height, i, side);
            if (r.w == 0 || !r.contains(ev.xbutton.x, ev.xbutton.y))
              continue;
            const char* attr = gma2port::Ui::encoder_attribute(i);
            if (attr == nullptr)
              break;
            // A relative At on the current selection: exactly the command an operator
            // would type, so the wheel cannot do anything the command line cannot.
            const std::string cmd = std::string("At ") +
                                    (side < 0 ? "-" : "+") + "5 " + attr;
            const auto parsed = gma2port::parse_command(cmd, summary.attribute_names);
            auto applied = console.apply_programmer(parsed,programmer);
            const auto console_result = console.apply(parsed, programmer);
            if (!console_result.message.empty()) {
              applied.ok = console_result.ok;
              applied.message = console_result.message;
            }
            response_text = applied.message;
            session.set_response(response_text);
            session.response_ok = applied.ok;
            std::fprintf(stderr, "encoder: %s %s -> ok=%d %s\n", attr,
                         side < 0 ? "-" : "+", applied.ok ? 1 : 0,
                         applied.message.c_str());
            redraw();
            handled = true;
            break;
          }
          if (handled)
            break;
        }
        if (handled)
          break;
      }
      // Keypad before the function keys, because it sits closer to the command line and a
      // keypad press must never be mistaken for a function key on a layout change.
      {
        bool handled = false;
        for (std::size_t i = 0; i < gma2port::Ui::numpad_key_count(); ++i) {
          const auto r = ui.numpad_key_rect(win.width, win.height, i);
          if (r.w == 0 || !r.contains(ev.xbutton.x, ev.xbutton.y))
            continue;
          const char* label = gma2port::Ui::numpad_key_label(i);
          if (label == nullptr)
            break;
          // "At" is a word, digits a single character. Both are just text going into the
          // command line, which keeps a key from being able to do anything typing cannot.
          if (std::string(label) == "At")
            line.insert(std::string(" At "));
          else
            line.insert(std::string(label));
          session.pressed_numpad_key = i;
          std::fprintf(stderr, "numpad: %s -> line='%s'\n", label, line.text().c_str());
          redraw();
          handled = true;
          break;
        }
        if (handled)
          break;
      }
      // Function keys come first: they occupy their own strip, but a future layout change
      // must not let an overlap swallow them, and a hard key is the most common click on
      // the desk.
      {
        bool handled = false;
        for (std::size_t i = 0; i < gma2port::Ui::function_key_count(); ++i) {
          const auto r = ui.function_key_rect(win.width, win.height, i);
          if (r.w == 0 || !r.contains(ev.xbutton.x, ev.xbutton.y))
            continue;
          // SHIFT toggles the layer instead of sending a command. It is checked before
          // the command lookup because that cell has a label and an empty command.
          if (gma2port::Ui::function_key_is_shift(i)) {
            session.shift_layer = !session.shift_layer;
            session.pressed_function_key = i;
            std::fprintf(stderr, "fn-key: SHIFT -> layer=%d\n",
                         session.shift_layer ? 2 : 1);
            redraw();
            handled = true;
            break;
          }
          const char* cmd =
              gma2port::Ui::function_key_command(i, session.shift_layer);
          if (cmd == nullptr)
            break;
          if (gma2port::Ui::function_key_needs_object(i, session.shift_layer)) {
            // A prefix key: put the word at the cursor and let the user name the object.
            // Sending "Delete" alone could only ever produce "Delete needs an object",
            // which is what the first version of this strip did -- a key that looks
            // broken rather than one that starts a command.
            line.insert(std::string(cmd) + " ");
            session.pressed_function_key = i;
            // A prefix consumed the layer, so drop back to the primary one. Leaving the
            // second layer engaged after every use means the next press of what looks like
            // CLEAR is GOTO -- the classic shifted-keyboard trap, on a lighting desk.
            session.shift_layer = false;
            std::fprintf(stderr, "fn-key: %s (prefix, line='%s')\n", cmd,
                         line.text().c_str());
            redraw();
            handled = true;
            break;
          }
          const auto parsed =
              gma2port::parse_command(cmd, summary.attribute_names);
          auto applied = console.apply_programmer(parsed,programmer);
          const auto console_result = console.apply(parsed, programmer);
          if (!console_result.message.empty()) {
            applied.ok = console_result.ok;
            applied.message = console_result.message;
          }
          response_text = applied.message;
          session.set_response(response_text);
          session.response_ok = applied.ok;
          session.pressed_function_key = i;
          // The layer is one-shot, like a shift key: pressed for one action, then back.
          session.shift_layer = false;
          std::fprintf(stderr, "fn-key: %s -> ok=%d %s\n", cmd, applied.ok ? 1 : 0,
                       applied.message.c_str());
          redraw();
          handled = true;
          break;
        }
        if (handled)
          break;
      }
      // Page arrows first: they sit in the executor header, which overlaps the first
      // cell's rect. Checking executors before the arrows meant pressing ">" ran the
      // executor underneath instead of turning the page.
      {
        bool paged = false;
        for (const int d : {-1, 1}) {
          const auto r = ui.executor_page_button_rect(win.width, win.height, d, session);
          if (r.w == 0 || !r.contains(ev.xbutton.x, ev.xbutton.y))
            continue;
          const std::size_t pages =
              ui.executor_page_count(win.width, win.height, session);
          if (d < 0 && session.executor_page > 0)
            --session.executor_page;
          else if (d > 0 && session.executor_page + 1 < pages)
            ++session.executor_page;
          std::fprintf(stderr, "executor-page: %zu/%zu\n", session.executor_page + 1,
                       pages);
          paged = true;
          break;
        }
        if (paged) {
          redraw();
          break;
        }
      }
      // Executor column next: a click there must not also select a browser row.
      // Imported physical banks are routed exclusively by the actual MA-style
      // physical hit geometry above. The old dense legacy-column coordinates
      // have no native namespace meaning and must not drive hidden slots.
      const int ex = bank.addressing()==gma2port::ExecutorAddressing::NativePhysical
          ? -1 : ui.executor_at(win.width, win.height, ev.xbutton.x, ev.xbutton.y);
      if (ex >= 0) {
        // `ex` is page-local: it names a CELL on screen, not an entry in the bank.
        // Everything below must use the absolute index or a click on page 7 drives
        // executive 1 again. This conversion is the whole point of keeping the two
        // spaces explicitly named.
        const std::size_t local = static_cast<std::size_t>(ex);
        const std::size_t idx = ui.executor_absolute(
            local, win.width, win.height, session);
        if (idx >= bank.size()) {
          redraw();
          break;
        }
        if (ui.point_in_fader(win.width, win.height, ev.xbutton.x, ev.xbutton.y)) {
          if(bank.addressing()==gma2port::ExecutorAddressing::NativeButtons){session.set_response("Native fader namespace not imported",false);redraw();break;}
          // In the fader track: the click sets the level from the track geometry.
          const auto r = ui.executor_rect(win.width, win.height, local);
          const int btn_h = r.h / 3;
          const int track_y = r.y + btn_h + 4;
          const int track_h = r.h - btn_h - 10;
          const double rel = static_cast<double>(track_y + track_h - ev.xbutton.y) /
                             static_cast<double>(track_h);
          const auto fader_result=console.set_physical_fader(idx,std::clamp(rel,0.,1.));session.set_response(fader_result.message,fader_result.ok);
          dragging_executor = static_cast<int>(idx);
          std::fprintf(stderr, "fader: exec=%zu level=%.2f\n", idx, bank.fader(idx));
        } else {
          const auto result = console.press_executor(idx, true, (ev.xbutton.state & ShiftMask) != 0);
          if (result.ok && bank.flashing(idx))
            flashing_executor = static_cast<int>(idx);
          response_text = result.message;
          session.set_response(response_text, result.ok);
          std::fprintf(stderr, "executor key: %zu ok=%d %s\n", idx, result.ok ? 1 : 0,
                       result.message.c_str());
        }
        redraw();
        break;
      }

      // Clicking a patch row selects that fixture: the Setup grid is how a console is
      // patched, and a patch table nobody can click is a picture. Selection goes
      // through the command layer so the click and a typed `Fixture n` agree.
      {
        const std::size_t patch_rows = console.patch().entries().size();
        const int prow =
            ui.patch_row_at(win.width, win.height, ev.xbutton.x, ev.xbutton.y, summary,
                            patch_rows);
        if (prow >= 0 && static_cast<std::size_t>(prow) < patch_rows) {
          const auto& entry = console.patch().entries()[static_cast<std::size_t>(prow)];
          const auto parsed=gma2port::parse_command("Fixture "+std::to_string(entry.fixture),summary.attribute_names);
          const auto sel=gma2port::dispatch_command(parsed,session,console,programmer);
          std::fprintf(stderr, "patch-click: fixture=%d ok=%d\n", entry.fixture,
                       sel.ok ? 1 : 0);
          redraw();
          break;
        }
      }

      // Clicking a stored cue runs it. The list is only useful if it is also a
      // control surface: reading cue numbers and then typing them by hand would make
      // the panel decoration.
      {
        const int crow =
            ui.stored_cue_at(win.width, win.height, ev.xbutton.x, ev.xbutton.y, session);
        if (crow >= 0) {
          const auto& cues = console.cues();
          if (static_cast<std::size_t>(crow) < cues.size()) {
            const auto& c = cues[static_cast<std::size_t>(crow)];
            const auto go = console.apply(
                gma2port::parse_command("Go Sequence " + std::to_string(c.sequence) +
                                        " Cue " + std::to_string(c.number), summary.attribute_names),
                programmer);
            response_text = go.message;
            session.set_response(response_text);
            session.response_ok = go.ok;
            std::fprintf(stderr, "cue-click: seq=%d cue=%d ok=%d msg=%s\n", c.sequence,
                         c.number, go.ok ? 1 : 0, go.message.c_str());
            redraw();
            break;
          }
        }
      }

      // Clicking a row of the patch table selects that fixture. Selecting from the table is
      // how a patcher works: you find the fixture by number or type in the list, click it, then
      // act. Without this the table could only be read, not used, and a user would have to type
      // `Fixture 41` for a row already under the cursor.

      // Universe -/+ in the DMX header. Clamped to the protocol's usable range so
      // the label can never show a universe that no packet can address.
      //
      // Resolved inside the DMX WINDOW's body, not the whole surface: the buttons are drawn in that
      // window's header, so a screen-wide hit test answered a place nothing was painted. When no DMX
      // window is under the cursor this is skipped entirely rather than stealing the click.
      {
        int step = 0;
        for (std::size_t ci = 0; ci < gma2port::SessionState::kWindowCells && step == 0; ++ci) {
          if (session.windows[ci] != gma2port::SessionState::WindowType::Dmx)
            continue;
          // Cell geometry only, so the hit test needs no understood ShowSummary: the DMX window's
          // body is the cell body.
          const auto cellr = gma2port::Workspace::window_body_rect(
              win.width, win.height, ui.theme(), ci, gma2port::SessionState::kWindowCells);
          if (cellr.empty())
            continue;
          // Workspace::Rect and Ui::Rect are separate types; the body is passed through the Ui one,
          // which is the type the renderer uses for this window.
          const gma2port::Ui::Rect body_rect{cellr.x, cellr.y, cellr.w, cellr.h};
          step = ui.universe_button_at_in(body_rect, ev.xbutton.x, ev.xbutton.y);
        }
        if (step != 0) {
          const int next = static_cast<int>(session.universe) + step;
          if (next >= 1 && next <= 65535) {
            session.universe = static_cast<std::uint16_t>(next);
            std::fprintf(stderr, "universe: %u\n", static_cast<unsigned>(session.universe));
          }
          redraw();
          break;
        }
      }

      // Clicking a DMX cell patches the selected fixture at that address: this is
      // the actual Setup workflow (pick a fixture, pick an address). It goes through
      // the command layer so a mouse patch and a typed `Patch Fixture ...` produce
      // identical state, including the footprint and type checks.
      {
        // A DMX WINDOW handles its own clicks above (window body geometry + dmx_scroll). This
        // legacy strip hit test remains for the Setup page's DMX grid, so skip points that fall
        // inside a DMX window body to avoid patching a channel twice through two geometries.
        bool inside_dmx_window = false;
        {
          std::size_t sslot = 0;
          const auto shown_dmx = visible_window_count(session);
          for (std::size_t ci = 0; ci < gma2port::SessionState::kWindowCells; ++ci) {
            if (session.windows[ci] == gma2port::SessionState::WindowType::Empty)
              continue;
            if (session.windows[ci] == gma2port::SessionState::WindowType::Dmx) {
              gma2port::Rect b{};
              const auto f = window_frames.frame(sslot);
              if (!f.empty())
                b = gma2port::Rect{f.x, f.y + 18, f.w, f.h - 18};
              if (b.empty())
                b = gma2port::Workspace::window_body_rect(win.width, win.height, ui.theme(), sslot, shown_dmx);
              if (!b.empty() && ev.xbutton.x >= b.x && ev.xbutton.x < b.x + b.w &&
                  ev.xbutton.y >= b.y && ev.xbutton.y < b.y + b.h) {
                inside_dmx_window = true;
                break;
              }
            }
            ++sslot;
          }
        }
        const int ch = inside_dmx_window
                           ? 0
                           : ui.dmx_channel_at(win.width, win.height, ev.xbutton.x,
                                               ev.xbutton.y, session.dmx_columns,
                                               session.sheet_font_size);
        if (ch > 0) {
          const auto& sel = programmer.selection();
          if (sel.size() != 1 || programmer.selection_kind() != gma2port::ObjectKind::Fixture) {
            session.set_response("Patch click: select exactly one fixture (not a raw channel)", false);
            std::fprintf(stderr, "dmx-click: channel=%d no single fixture selected\n", ch);
          } else {
            const int fixture = sel.front();
            const auto r = console.apply(
                gma2port::parse_command(
                    "Patch Fixture " + std::to_string(fixture) + " At Universe " +
                    std::to_string(session.universe) + " Address " + std::to_string(ch), summary.attribute_names),
                programmer);
            session.set_response(r.message, r.ok);
            std::fprintf(stderr, "dmx-click: u=%u channel=%d fixture=%d ok=%d %s\n",
                         static_cast<unsigned>(session.universe), ch, fixture,
                         r.ok ? 1 : 0, r.message.c_str());
          }
          redraw();
          break;
        }
      }

      // Clicking a fixture type assigns it to the selected fixture. Typing `Type
      // RGBW` requires knowing the name exists; a list makes the implemented types
      // discoverable instead of folklore. Assignment goes through the command layer
      // so a click and a typed Patch agree, including the footprint check.
      {
        const int trow = ui.type_row_at(win.width, win.height, ev.xbutton.x, ev.xbutton.y);
        if (trow >= 0) {
          // What was DRAWN at that row, resolved the same way type_library() resolves it: the
          // show's own table first, all_profiles() only when the show has none. Reading the
          // built-in list regardless assigned "WASH" when the operator clicked the show's
          // "Strobe" -- one click, two different types, no warning.
          const auto& profiles = gma2port::all_profiles();
          std::string type;
          bool assignable = true;
          if (!summary.fixture_types.empty()) {
            if (static_cast<std::size_t>(trow) < summary.fixture_types.size()) {
              type = summary.fixture_types[static_cast<std::size_t>(trow)];
              // A type the show defines but whose channel list has not been decoded cannot be
              // assigned: there is no footprint or attribute map behind it. Refusing is the only
              // honest answer -- the alternative is to patch it as some other type and let the
              // operator discover that at the console.
              assignable = false;
              for (const auto& p : profiles)
                if (p.name == type) {
                  assignable = true;
                  break;
                }
            } else {
              type.clear();
            }
          } else if (static_cast<std::size_t>(trow) < profiles.size()) {
            type = profiles[static_cast<std::size_t>(trow)].name;
          }
          if (!type.empty() && !assignable) {
            std::fprintf(stderr,
                         "type-click: type=%s is defined by the show but its channels are not "
                         "decoded, so it cannot be assigned\n",
                         type.c_str());
          } else if (!type.empty()) {
            const auto& sel = programmer.selection();
            if (sel.size() != 1 || programmer.selection_kind() != gma2port::ObjectKind::Fixture) {
              session.set_response("Type click: select exactly one fixture (not a raw channel)", false);
              std::fprintf(stderr, "type-click: %s no single fixture selected\n", type.c_str());
            } else {
              const int fixture = sel.front();
              // Keep the existing address: changing the type must not silently
              // move the fixture, only re-shape what it occupies from there.
              const auto* entry = console.patch().find(fixture);
              const std::string at =
                  entry != nullptr ? " At Universe " + std::to_string(entry->universe) +
                                         " Address " + std::to_string(entry->address)
                                   : std::string();
              const auto r = console.apply(
                  gma2port::parse_command("Patch Fixture " + std::to_string(fixture) +
                                          at + " Type " + type, summary.attribute_names),
                  programmer);
              session.set_response(r.message, r.ok);
              std::fprintf(stderr, "type-click: type=%s fixture=%d ok=%d %s\n", type.c_str(),
                           fixture, r.ok ? 1 : 0, r.message.c_str());
            }
          }
          redraw();
          break;
        }
      }

      // Clicking a row selects it. The row is derived from the same geometry
      // the renderer used, so a click cannot select a row that is not drawn.
      const int vis = ui.browser_rows(win.width, win.height);
      if (vis > 0) {
        // Shared geometry, not a local copy of the numbers. This block previously read
        // `24 + 8 + 16` while the renderer used `title_bar(26) + gap(2) + 8 + 16`, so
        // the click origin was 4px above the drawn rows -- a third of a 13px row. Near
        // the top of the list a click selected the row ABOVE the one drawn under the
        // cursor, which looks like the browser ignoring clicks.
        const int row = ui.browser_row_at(win.width, win.height, ev.xbutton.x, ev.xbutton.y);
        if (row >= 0) {
          {
            const auto idx = browser.scroll() + static_cast<std::size_t>(row);
            if (idx < browser.rows().size()) {
              browser.set_selection(idx);
              // A prefix waiting in the command line is completed by this click. Pressing
              // Delete and then clicking the cue is how a desk works; without this the
              // word sat there and the user still had to type "Cue 1", which made the
              // key look decorative.
              {
                const auto& rr0 = browser.rows()[idx];
                const std::string pending = line.text();
                const bool is_prefix =
                    pending == "Delete " || pending == "Copy " || pending == "Move " ||
                    pending == "Store " || pending == "Update " || pending == "Off " ||
                    pending == "Label ";
                if (is_prefix && !rr0.is_sequence) {
                  const int seq0 = std::stoi(rr0.key.substr(0, rr0.key.find('.')));
                  const int cue0 = std::stoi(rr0.key.substr(rr0.key.find('.') + 1));
                  line.set_text(pending + "Sequence " + std::to_string(seq0) + " Cue " + std::to_string(cue0));
                  // A cue belongs to a sequence, and the console's verbs take it that way.
                  // Run it through the same apply path as typing it, so a mouse-completed
                  // command and a typed one cannot behave differently.
                  const std::string full = line.text();
                  line.clear();
                  const auto parsed = gma2port::parse_command(full, summary.attribute_names);
                  {
                    // Sequence is carried in the command only when it is not 1, because
                    // the console's default sequence is 1 and `Delete Cue 3` already means
                    // sequence 1.
                    auto applied = console.apply_programmer(parsed,programmer);
                    const auto console_result = console.apply(parsed, programmer);
                    if (!console_result.message.empty()) {
                      applied.ok = console_result.ok;
                      applied.message = console_result.message;
                    }
                    response_text = applied.message + " [seq " + std::to_string(seq0) +
                                   "]";
                    session.set_response(response_text);
                    session.response_ok = applied.ok;
                    std::fprintf(stderr, "prefix-click: '%s' -> ok=%d %s\n", full.c_str(),
                                 applied.ok ? 1 : 0, applied.message.c_str());
                  }
                  redraw();
                  break;
                }
              }
              // Two clicks on the same row inside the window = run that cue. A real
              // console plays on a tap; here a single click still only selects, so
              // browsing never starts something by accident. A sequence header is
              // not a cue, so it is skipped rather than starting cue 1 silently.
              const bool same_row = (idx == last_browser_row);
              const bool in_time =
                  (ev.xbutton.time - last_browser_click) <= kDoubleClickMs;
              const auto& rr = browser.rows()[idx];
              if (same_row && in_time && !rr.is_sequence) {
                // The show's own position numbers, converted to the console's
                // 1-based sequence numbering by +1: the same mapping the executor
                // bank and the loader use, so all three agree.
                const int seq = std::stoi(rr.key.substr(0, rr.key.find('.')));
                const int cue = std::stoi(rr.key.substr(rr.key.find('.') + 1));
                const auto res = console.apply(
                    gma2port::parse_command("Go Sequence " + std::to_string(seq) +
                                            " Cue " + std::to_string(cue), summary.attribute_names),
                    programmer);
                response_text = res.message;
                session.set_response(response_text);
                session.response_ok = res.ok;
                std::fprintf(stderr, "cue-run: seq=%d cue=%d ok=%d %s\n", seq, cue,
                             res.ok ? 1 : 0, res.message.c_str());
                last_browser_click = 0; // a third click starts a fresh pair
              } else {
                last_browser_click = ev.xbutton.time;
              }
              last_browser_row = idx;
              redraw();
            }
          }
        }
      }
      break;
    }
    case ButtonRelease: {
      if(stage6_pixel_drag){const auto drag=*stage6_pixel_drag;stage6_pixel_drag.reset();if(drag.host==active_physical&&drag.cell<session.windows.size()&&session.windows[drag.cell]==gma2port::SessionState::WindowType::PixelMapper&&ev.xbutton.button==Button1&&(drag.x!=ev.xbutton.x||drag.y!=ev.xbutton.y)){auto r=gma2port::pixel_mapper_drag(console.agenda_media().pixel(),session.stage6_windows[drag.cell].pixel,drag.frame,drag.x,drag.y,ev.xbutton.x,ev.xbutton.y,drag.resize);session.set_response(r.message,r.ok);std::fprintf(stderr,"media-window: pixel drag ok=%d\n",r.ok?1:0);}redraw();break;}
      if(auxiliary_drag!=AuxiliaryDrag::Idle){
        if(auxiliary_host==active_physical&&auxiliary_cell<session.windows.size()){
          const auto slot=gma2port::visible_slot_of(session,auxiliary_cell);
          if(slot<window_frames.size()){
            const auto frame=window_frames.frame(slot).rect();
            if(auxiliary_drag==AuxiliaryDrag::Layout){
              auto r=gma2port::layout_view_pointer(console.layouts(),console,programmer,session.layout_windows[auxiliary_cell],frame,gma2port::LayoutPointerPhase::Release,ev.xbutton.x,ev.xbutton.y,ev.xbutton.button,(ev.xbutton.state&ControlMask)!=0,&console.stage6().auxiliary.images);
              if(!r.message.empty())session.set_response(r.message,r.ok);
              std::fprintf(stderr,"layout-view: release cell=%zu ok=%d\n",auxiliary_cell,r.ok?1:0);
            }else if(auxiliary_drag==AuxiliaryDrag::Color)gma2port::color_picker_window_release(session.color_windows[auxiliary_cell]);
          }
        }
        auxiliary_drag=AuxiliaryDrag::Idle;auxiliary_cell=gma2port::SessionState::kNoWindow;auxiliary_host=0;auxiliary_executor=gma2port::ExecutorBank::kInvalidSlot;auxiliary_printed=0;redraw();break;
      }
      const bool released_overlay_key=pressed_overlay_key&&ev.xbutton.button==Button1;
      if(released_overlay_key){pressed_overlay_key=false;session.pressed_console_key=gma2port::ConsolePanel::kNoKey;}
      if(overlay_drag.active){overlay_drag.active=false;std::fprintf(stderr,"command-overlay: drag end screen=%d\n",active_physical);redraw();break;}
      if(client_drag.active){client_drag.active=false;std::fprintf(stderr,"screen-window: move end screen=%d\n",active_physical);break;}
      if (ev.xbutton.button == Button1) clear_hold_started.reset();
      if(session.color_picker_open&&ev.xbutton.button==Button1){session.color_picker_drag=-1;break;}
      if(store_press_time&&ev.xbutton.button==Button1){
        const auto held=ev.xbutton.time-*store_press_time;store_press_time.reset();
        const bool released_on_overlay=overlay_visible()&&gma2port::ConsolePanel::overlay_rect(win.width,win.height,ui.theme()).contains(ev.xbutton.x,ev.xbutton.y);
        const auto key=console_key_at(ui.theme(),ev.xbutton.x,ev.xbutton.y);
        if(held>=500&&released_on_overlay==store_press_overlay&&key!=gma2port::ConsolePanel::kNoKey&&std::string_view(gma2port::ConsolePanel::keys()[key].label)=="Store"&&line.text()=="Store "){
          session.preset_scope_open=true;session.pressed_console_key=gma2port::ConsolePanel::kNoKey;
          std::fprintf(stderr,"preset-scope: store options opened\n");redraw();break;
        }
      }
      if (stage_drag.active && ev.xbutton.button == Button1) {
        stage_drag.active = false;
        if (!stage_drag.moved && std::abs(ev.xbutton.x-stage_drag.start_x)<=3 &&
            std::abs(ev.xbutton.y-stage_drag.start_y)<=3 && session.stage_preview.enabled &&
            stage_drag.viewport.contains(ev.xbutton.x,ev.xbutton.y)) {
          if (!line.empty()) {
            session.set_response("Finish or clear pending command before selecting a fixture",false);
          } else {
            const auto scene = gma2port::stage_3d_scene(console,
                programmer.selection_kind()==gma2port::ObjectKind::Fixture
                    ? programmer.selection() : std::vector<int>{});
            const int fixture = gma2port::stage_3d_pick_fixture(session.stage_preview.camera,
                stage_drag.viewport,scene,ev.xbutton.x,ev.xbutton.y);
            // The scene returns an internal patch identity, never an inferred
            // public ID. The port's programmer uses those same patch keys.
            if (fixture>0 && console.patch().find(fixture)) {
              const auto cmd=gma2port::parse_command("Select Fixture "+std::to_string(fixture),summary.attribute_names);
              const auto result=gma2port::dispatch_command(cmd,session,console,programmer);
              std::fprintf(stderr,"stage-3d: pick key=%d ok=%d\n",fixture,result.ok?1:0);
            }
          }
        }
        redraw();
        break;
      }
      dragging_executor = -1;
      // §A2/A3 Tools ScrollBar: end a thumb drag.
      if (session.scrollbar_dragging) {
        session.scrollbar_dragging = false;
        session.scrollbar_drag_window = -1;
        session.scrollbar_drag_horizontal = false;
        std::fprintf(stderr, "scrollbar: drag end\n");
      }
      // §E: the master drag ends with the button. Without this the fader stayed attached to the
      // pointer and kept following it after release -- a stuck fader on a live desk.
      dragging_master = -1;
      // A click focuses its title; dragging moves the frame. Window creation
      // is exclusively the visible Create Basic Window modal.
      if (session.drag_window >= 0) {
        const int cell = session.drag_window;
        const bool moved = std::abs(ev.xbutton.x - session.drag_press_x) > 3 ||
                           std::abs(ev.xbutton.y - session.drag_press_y) > 3;
        const int dx = ev.xbutton.x - session.drag_press_x;
        const int dy = ev.xbutton.y - session.drag_press_y;
        std::fprintf(stderr, "window-drag: cell=%d end dx=%d dy=%d moved=%d\n", cell + 1, dx, dy,
                     moved ? 1 : 0);
        session.drag_window = -1;
        session.drag_mode = gma2port::DragMode::Idle;
        window_frames.apply_drag(0,gma2port::DragMode::Idle,0,0,0,0,{},0,0);
        redraw();
      }
      // Clear the function-key highlight. A key left inverted after the mouse button came
      // up would read as latched, and an operator would press it again to "release" it.
      if (session.pressed_function_key != gma2port::SessionState::kNoFunctionKey) {
        session.pressed_function_key = gma2port::SessionState::kNoFunctionKey;
        redraw();
      }
      if (session.pressed_numpad_key != gma2port::SessionState::kNoFunctionKey) {
        session.pressed_numpad_key = gma2port::SessionState::kNoFunctionKey;
        redraw();
      }
      // Releasing a held Flash restores the fader the user had and re-applies it
      // to that sequence. A button that stayed "on" would leave the executor
      // latched at full, which is the opposite of what Flash means.
      if (flashing_executor >= 0) {
        const auto idx = static_cast<std::size_t>(flashing_executor);
        const auto result = console.press_executor(idx, false);
        if (!result.message.empty())
          session.set_response(result.message, result.ok);
        flashing_executor = -1;
        redraw();
      }
      if(released_overlay_key)redraw();
      break;
    }
    case MotionNotify:
      if(stage6_pixel_drag)break;
      if(auxiliary_drag!=AuxiliaryDrag::Idle){
        if(auxiliary_host!=active_physical||auxiliary_cell>=session.windows.size()||(!(ev.xmotion.state&Button1Mask)&&!(ev.xmotion.state&Button2Mask))){cancel_auxiliary_drag();redraw();break;}
        const auto slot=gma2port::visible_slot_of(session,auxiliary_cell);
        if(slot>=window_frames.size()){cancel_auxiliary_drag();redraw();break;}
        const auto frame=window_frames.frame(slot).rect();
        if(auxiliary_drag==AuxiliaryDrag::Layout){
          auto r=gma2port::layout_view_pointer(console.layouts(),console,programmer,session.layout_windows[auxiliary_cell],frame,gma2port::LayoutPointerPhase::Motion,ev.xmotion.x,ev.xmotion.y,1,false,&console.stage6().auxiliary.images);
          if(!r.message.empty())session.set_response(r.message,r.ok);
        }else if(auxiliary_drag==AuxiliaryDrag::Color){
          auto r=gma2port::color_picker_window_drag(console,programmer,session.color_windows[auxiliary_cell],frame,ev.xmotion.x,ev.xmotion.y);
          if(!r.message.empty())session.set_response(r.message,r.ok);
        }else if(const auto control=gma2port::control_kind_of(session.windows[auxiliary_cell]);control){
          const auto ctx=gma2port::make_control_context(session,line.text(),session.active_attribute_tab,session.active_value_layer);
          const auto layout=gma2port::control_window_layout(frame,*control,gma2port::control_encoder_tabs(console),ctx.wing_executor_toolbar);
          const auto hit=gma2port::control_window_hit(layout,*control,console,&programmer,ctx,ev.xmotion.x,ev.xmotion.y,Button1);
          if(auxiliary_drag==AuxiliaryDrag::SelectedMaster){
            if(console.selected_executor_slot()!=auxiliary_executor){cancel_auxiliary_drag();redraw();break;}
            if(hit.action==gma2port::ControlAction::SelectedMaster)(void)gma2port::apply_control_window_action(console,programmer,line,hit);
          }else if(auxiliary_drag==AuxiliaryDrag::WingFader){
            const auto mapped=bank.display_slot(session.fader_page,auxiliary_printed);
            if(!mapped||*mapped!=auxiliary_executor){cancel_auxiliary_drag();redraw();break;}
            if(hit.action==gma2port::ControlAction::PhysicalExecutor&&hit.executor.zone==gma2port::Workspace::ExecutorZone::Fader&&hit.executor.number==auxiliary_printed){const auto r=console.set_physical_fader(*mapped,std::clamp(hit.executor.level,0.,1.));session.set_response(r.message,r.ok);}
          }
        }else{cancel_auxiliary_drag();}
        redraw();break;
      }
      if(overlay_drag.active){
        if(ev.xmotion.state&Button1Mask){
          session.command_overlay_placement=gma2port::ConsolePanel::overlay_placement_at(win.width,win.height,ui.theme(),
              overlay_drag.start_x+ev.xmotion.x-overlay_drag.press_x,overlay_drag.start_y+ev.xmotion.y-overlay_drag.press_y);
          redraw();
        }else overlay_drag.active=false;
        break;
      }
      if(client_drag.active){XMoveWindow(display,win.win,client_drag.start_x+ev.xmotion.x_root-client_drag.root_x,client_drag.start_y+ev.xmotion.y_root-client_drag.root_y);XFlush(display);break;}
      if(session.color_picker_open){
        using namespace gma2port;
        if(session.color_picker_fader&&session.color_picker_drag>=0&&(ev.xmotion.state&Button1Mask)){
          const auto l=color_picker_layout(ConsolePanel::workspace_rect(win.width,win.height,ui.theme()));
          const auto i=static_cast<std::size_t>(session.color_picker_drag);
          if(i<l.faders.size())
            if(const auto next=picker_fader_edit(session.color_picker_hsb,session.color_picker_space,i,
              1-picker_fraction(ev.xmotion.y,l.faders[i].y,l.faders[i].h)))color_picker_apply(*next);
          redraw();
        }
        break;
      }
      if (stage_drag.active) {
        if (!stage_drag.moved &&
            (std::abs(ev.xmotion.x-stage_drag.start_x)>3 || std::abs(ev.xmotion.y-stage_drag.start_y)>3))
          stage_drag.moved = true;
        if (stage_drag.moved) {
          const float dx=static_cast<float>(ev.xmotion.x-stage_drag.x);
          const float dy=static_cast<float>(ev.xmotion.y-stage_drag.y);
          const auto previous=session.stage_preview.camera;
          if (session.stage_preview.pan) gma2port::stage_3d_pan(session.stage_preview.camera,dx,dy);
          else gma2port::stage_3d_orbit(session.stage_preview.camera,dx,dy);
          const auto result=commit_stage_camera(stage_drag.cell,previous);session.set_response(result.message,result.ok);
          stage_drag.x=ev.xmotion.x;
          stage_drag.y=ev.xmotion.y;
          std::fprintf(stderr,"stage-3d: %s drag\n",session.stage_preview.pan?"pan":"orbit");
          redraw();
        }
        break;
      }
      // §A2/A3 Tools ScrollBar: dragging the vertical thumb. Same geometry as the renderer
      // (scrollbar_vertical_rect), so the thumb follows the pointer at the drawn scale.
      if (session.scrollbar_dragging && session.scrollbar_drag_window >= 0) {
        const std::size_t wcell = static_cast<std::size_t>(session.scrollbar_drag_window);
        if (wcell < session.windows.size()) {
          const auto wtype = session.windows[wcell];
          std::size_t slot = 0;
          for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i) {
            if (session.windows[i] == gma2port::SessionState::WindowType::Empty)
              continue;
            if (i == wcell)
              break;
            ++slot;
          }
          const auto frame = window_frames.frame(slot);
          gma2port::Rect body;
          if (!frame.empty())
            body = gma2port::Rect{frame.x, frame.y + 18, frame.w, frame.h - 18};
          if (!body.empty()) {
            const int bar_h = gma2port::sheet_bars_height(
                session, static_cast<int>(gma2port::SessionState::WindowType::FixtureSheet));
            const int eff_h = (bar_h > 0 && body.h > bar_h) ? body.h - bar_h : body.h;
            // §A2 Tools ScrollBar horizontal drag: the pointer delta is X, on the same bar
            // the renderer drew (fixture_hscroll_layout + scrollbar_horizontal_rect).
            if (session.scrollbar_drag_horizontal &&
                wtype == gma2port::SessionState::WindowType::FixtureSheet) {
              const auto hl = gma2port::fixture_hscroll_layout(session, body.w);
              if (hl.total > hl.visible && hl.visible > 0) {
                const auto bar = gma2port::scrollbar_horizontal_rect(
                    body.x, body.y, body.w, eff_h, static_cast<int>(hl.total),
                    static_cast<int>(hl.visible), session.scrollbar_drag_start);
                const int delta_x = ev.xmotion.x - session.scrollbar_drag_press_x;
                const int next = gma2port::scrollbar_drag_scroll(bar, false,
                                                                 session.scrollbar_drag_start,
                                                                 delta_x);
                if (next != session.fixture_hscroll) {
                  session.fixture_hscroll = next;
                  std::fprintf(stderr, "scrollbar: fixture horizontal drag scroll=%d\n", next);
                  redraw();
                }
              }
              break;
            }
            // §A4 Tools ScrollBar horizontal drag (Sequence Executor Sheet): same protocol with the
            // pixel-wide table; the bar is scrollbar_horizontal_rect over the content width.
            if (session.scrollbar_drag_horizontal &&
                wtype == gma2port::SessionState::WindowType::CueSheet) {
              const int content =
                  gma2port::cue_hscroll_content_width(session.sheet_font_size);
              if (content > body.w) {
                const auto bar = gma2port::scrollbar_horizontal_rect(
                    body.x, body.y, body.w, eff_h, content, body.w,
                    session.scrollbar_drag_start);
                const int delta_x = ev.xmotion.x - session.scrollbar_drag_press_x;
                const int next = gma2port::scrollbar_drag_scroll(bar, false,
                                                                 session.scrollbar_drag_start,
                                                                 delta_x);
                if (next != session.cue_hscroll) {
                  session.cue_hscroll = next;
                  std::fprintf(stderr, "scrollbar: cue horizontal drag scroll=%d\n", next);
                  redraw();
                }
              }
              break;
            }
            const bool vertical = wtype == gma2port::SessionState::WindowType::FixtureSheet ||
                                  wtype == gma2port::SessionState::WindowType::ChannelSheet ||
                                  wtype == gma2port::SessionState::WindowType::CueSheet ||
                                  wtype == gma2port::SessionState::WindowType::Dmx;
            gma2port::ScrollBarRect bar;
            int* offset = nullptr;
            if (wtype == gma2port::SessionState::WindowType::FixtureSheet &&
                session.fixture_display.style == gma2port::FixtureDisplay::Style::Horizontal) {
              const auto fl = gma2port::fixture_sheet_layout(body.y, eff_h, session.sheet_font_size);
              const int total =
                  static_cast<int>(gma2port::fixture_visible_rows(session, summary).size());
              bar = gma2port::scrollbar_vertical_rect(body.x, body.y, body.w, eff_h, total,
                                                      fl.max_rows, session.scrollbar_drag_start);
              offset = &session.fixture_scroll;
            } else if (wtype == gma2port::SessionState::WindowType::ChannelSheet) {
              const auto grid = gma2port::channel_sheet_grid(
                  body.w, eff_h, session.channel_display.columns, session.sheet_font_size);
              const int total =
                  static_cast<int>(gma2port::channel_visible_rows(session, summary).size());
              bar = gma2port::scrollbar_vertical_rect(body.x, body.y, body.w, eff_h, total,
                                                      grid.total_cells(),
                                                      session.scrollbar_drag_start);
              offset = &session.channel_scroll;
            } else if (wtype == gma2port::SessionState::WindowType::CueSheet) {
              const auto cl = gma2port::cue_column_layout(
                  body.x, body.y, body.w, eff_h, session.sheet_font_size);
              const int visible_rows = std::max(1, (eff_h - cl.header_h) / cl.row_h);
              const int total = static_cast<int>(summary.cues.size());
              bar = gma2port::scrollbar_vertical_rect(body.x, body.y, body.w, eff_h, total,
                                                      visible_rows, session.scrollbar_drag_start);
              offset = &session.cue_scroll;
            } else if (wtype == gma2port::SessionState::WindowType::Dmx) {
              const auto dg = gma2port::dmx_grid_metrics(body.w, eff_h, session.dmx_columns,
                                                         session.sheet_font_size);
              bar = gma2port::scrollbar_vertical_rect(body.x, body.y, body.w, eff_h,
                                                      dg.total_rows, dg.visible_rows,
                                                      session.scrollbar_drag_start);
              offset = &session.dmx_scroll;
            }
            if (vertical && offset != nullptr && !bar.thumb.empty()) {
              const int delta = ev.xmotion.y - session.scrollbar_drag_press_y;
              const int next =
                  gma2port::scrollbar_drag_scroll(bar, true, session.scrollbar_drag_start, delta);
              if (next != *offset) {
                *offset = next;
                std::fprintf(stderr, "scrollbar: drag scroll=%d\n", next);
                redraw();
              }
            }
          }
        }
        break;
      }
      // Moving or resizing a working window (§A2). Absolute from the press point, so a fast drag and
      // a slow one land in the same place.
      if (session.drag_window >= 0 && session.drag_mode != gma2port::DragMode::Idle) {
        if(ev.xmotion.x!=session.drag_press_x||ev.xmotion.y!=session.drag_press_y){std::size_t visible=0;for(std::size_t i=0;i<session.windows.size();++i)if(session.windows[i]!=gma2port::SessionState::WindowType::Empty){if(visible++==static_cast<std::size_t>(session.drag_window)){session.window_native_geometry[i]={};if(session.drag_mode==gma2port::DragMode::Resize)session.window_pool_grids[i]={};break;}}}
        const auto area = gma2port::Workspace::window_area_rect(win.width, win.height, ui.theme());
        window_frames.apply_drag(static_cast<std::size_t>(session.drag_window), session.drag_mode,
                                 session.drag_press_x, session.drag_press_y,
                                 ev.xmotion.x - session.drag_press_x,
                                 ev.xmotion.y - session.drag_press_y,
                                 area, 18, 12);
        redraw();
        break;
      }
      // Dragging a MASTERS fader (§E). Same rule as the executor fader below: the value follows the
      // pointer, so a fader is pulled rather than only jumped. Resolved through masters_layout(), the
      // same geometry the renderer draws with, so the bar under the pointer is the bar that moves.
      if (dragging_master >= 0 && session.console != nullptr) {
        const auto area = gma2port::Workspace::window_area_rect(win.width, win.height, ui.theme());
        if (!area.empty()) {
          const auto ml = gma2port::masters_layout(area.x, area.y, area.w, area.h);
          const auto mrows = gma2port::master_rows(console);
          if (static_cast<std::size_t>(dragging_master) < mrows.size()) {
            auto row = mrows[static_cast<std::size_t>(dragging_master)];
            const double v = gma2port::master_value_at_point(ml, ev.xmotion.x);
            if (gma2port::set_master_row(console, row, v)) {
              response_text = row.label + " = " +
                              std::to_string(static_cast<int>(v * 100.0 + 0.5)) + "%";
              session.set_response(response_text);
              session.response_ok = true;
              redraw();
            }
          }
        }
        break;
      }
      // Dragging a fader updates its level continuously, which is how a real
      // fader is used; a single click alone would be unusable.
      if (dragging_executor >= 0) {
        const auto idx = static_cast<std::size_t>(dragging_executor);
        const auto r = ui.executor_rect(win.width, win.height, idx);
        if (r.w != 0) {
          const int btn_h = r.h / 3;
          const int track_y = r.y + btn_h + 4;
          const int track_h = r.h - btn_h - 10;
          const double rel = static_cast<double>(track_y + track_h - ev.xmotion.y) /
                             static_cast<double>(track_h);
          const auto fader_result=console.set_physical_fader(idx,std::clamp(rel,0.,1.));session.set_response(fader_result.message,fader_result.ok);
          redraw();
        }
      }
      break;
    default:
      break;
      }
    }
  }

  const auto destroy_client=[&](AppWindow& w){if(w.img)XDestroyImage(w.img);if(w.gc)XFreeGC(display,w.gc);if(w.win)XDestroyWindow(display,w.win);w={};};
  for(auto& child:parked_windows)destroy_client(child);
  destroy_client(win);XCloseDisplay(display);
  return 0;
}

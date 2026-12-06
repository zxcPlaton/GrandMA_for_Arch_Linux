#include "gma2port/ui.hpp"
#include "gma2/show_file.hpp"
#include "gma2/tree.hpp"
#include "gma2/cue.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

namespace {

// Loads what the port can honestly show from a real show file: summary data,
// station names from DB_NETWORK_CONFIG and the object class list.
gma2port::ShowSummary load_summary(const std::string& path) {
  const auto show = gma2::open_show(path);
  gma2port::ShowSummary out;
  out.file = path;
  out.version = show.version.text();
  out.objects = show.objects.size();

  for (const auto& o : show.objects) {
    out.text_fields += o.strings.size();
    if (o.class_id == 4 && out.show_name.empty()) {
      // DB_GLOBAL_SETTINGS: the show name is the field that is not a path.
      for (const auto& s : o.strings) {
        if (s.text.find('/') == std::string::npos && s.text.size() > 1)
          out.show_name = s.text;
      }
    }
    if (o.class_id == 17) {
      for (const auto& s : o.strings) {
        if (s.text.size() >= 2 && s.text.find('/') == std::string::npos)
          out.stations.push_back(gma2port::PoolItem{"", s.text, false});
      }
    }
  }

  // Object tree: children of collections are real objects (sequences, cues).
  const auto container = gma2::read_container(path);
  const auto roots = gma2::build_tree(container);
  const auto st = gma2::stats_of(roots);
  out.tree_nodes = st.nodes;
  out.tree_depth = st.max_depth;

  // Sequences with their own cues, in show order. The hierarchy is used rather
  // than two flat lists, so a cue is shown under the sequence it belongs to.
  const auto sequences = gma2::read_sequences_from(container, roots);
  for (const auto& seq : sequences) {
    out.sequences.push_back(gma2port::PoolItem{
        std::to_string(seq.position),
        seq.name ? *seq.name : std::string("SEQUENCE " + std::to_string(seq.position)), false});
    for (const auto& cue : seq.cues) {
      out.cues.push_back(gma2port::PoolItem{
          std::to_string(seq.position) + "." + std::to_string(cue.position),
          cue.name ? *cue.name : std::string("CUE " + std::to_string(cue.position)), false});
    }
  }
  out.hierarchy = sequences;

  return out;
}

struct AppWindow {
  Display* dpy = nullptr;
  Window win = 0;
  GC gc = nullptr;
  XImage* img = nullptr;
  int width = 0;
  int height = 0;
};

bool create(AppWindow& w, int width, int height) {
  w.dpy = XOpenDisplay(nullptr);
  if (!w.dpy) {
    std::fprintf(stderr, "cannot open X display\n");
    return false;
  }
  const int screen = DefaultScreen(w.dpy);
  w.win = XCreateSimpleWindow(w.dpy, RootWindow(w.dpy, screen), 0, 0,
                              static_cast<unsigned>(width), static_cast<unsigned>(height), 0,
                              BlackPixel(w.dpy, screen), BlackPixel(w.dpy, screen));
  XStoreName(w.dpy, w.win, "grandMA2 onPC (native port)");
  XSelectInput(w.dpy, w.win, ExposureMask | KeyPressMask | StructureNotifyMask |
                                 ButtonPressMask | PointerMotionMask);
  w.gc = XCreateGC(w.dpy, w.win, 0, nullptr);

  // A 32-bit image in the server's native byte order lets us blit the same
  // pixel buffer the UI renders into.
  Visual* visual = DefaultVisual(w.dpy, screen);
  const int depth = DefaultDepth(w.dpy, screen);
  w.img = XCreateImage(w.dpy, visual, static_cast<unsigned>(depth), ZPixmap, 0, nullptr,
                       static_cast<unsigned>(width), static_cast<unsigned>(height), 32, 0);
  if (!w.img) {
    std::fprintf(stderr, "cannot create X image\n");
    return false;
  }
  w.img->data = static_cast<char*>(std::calloc(static_cast<std::size_t>(w.img->bytes_per_line) *
                                                   static_cast<std::size_t>(height),
                                               1));
  if (!w.img->data) {
    std::fprintf(stderr, "cannot allocate image buffer\n");
    return false;
  }
  w.width = width;
  w.height = height;
  XMapWindow(w.dpy, w.win);
  XSync(w.dpy, 0);
  // Print the window id: some compositors (WSLg's Weston, for one) do not list
  // client windows under the root, so the id is needed to capture the frame.
  std::fprintf(stderr, "window-id: 0x%lx\n", static_cast<unsigned long>(w.win));
  return true;
}

// Blits the surface into the X image. X wants 0x00RRGGBB on little-endian
// TrueColor visuals, which is exactly what Surface stores.
void present(AppWindow& w, const gma2port::Surface& s) {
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
              "  gma2-port <show file>     open a show in the window\n"
              "  gma2-port --check <show>  print what would be shown, no window\n\n"
              "The window is drawn with Xlib only: no toolkit, no Wine, no GPU.\n");
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    usage();
    return 2;
  }
  bool check_only = false;
  std::string path;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--help" || a == "-h") {
      usage();
      return 0;
    } else if (a == "--check") {
      check_only = true;
    } else {
      path = a;
    }
  }
  if (path.empty()) {
    usage();
    return 2;
  }

  gma2port::ShowSummary summary;
  try {
    summary = load_summary(path);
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
  gma2port::Surface surface(width, height);
  gma2port::Browser browser;
  browser.load(summary.hierarchy);

  // Redraws the whole frame. Every state change funnels through here so the
  // window can never show rows that disagree with the browser's selection.
  const auto redraw = [&]() {
    browser.ensure_visible(ui.browser_rows(win.width, win.height));
    ui.render(surface, summary, browser);
    present(win, surface);
    // State trace on stderr: navigation can be checked from outside the process
    // instead of inferring it from pixels.
    std::fprintf(stderr, "state: sel=%zu scroll=%zu rows=%zu\n", browser.selection(),
                 browser.scroll(), browser.rows().size());
  };

  redraw();

  bool running = true;
  while (running) {
    XEvent ev;
    XNextEvent(win.dpy, &ev);
    switch (ev.type) {
    case Expose:
      present(win, surface);
      break;
    case ConfigureNotify:
      if (ev.xconfigure.width != win.width || ev.xconfigure.height != win.height) {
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
        redraw();
      }
      break;
    case KeyPress: {
      const KeySym ks = XLookupKeysym(&ev.xkey, 0);
      const int page = ui.browser_rows(win.width, win.height);
      if (ks == XK_Escape || ks == XK_q) {
        running = false;
      } else if (ks == XK_Up || ks == XK_k) {
        browser.move(-1);
        redraw();
      } else if (ks == XK_Down || ks == XK_j) {
        browser.move(1);
        redraw();
      } else if (ks == XK_Page_Up) {
        browser.move_page(-page);
        redraw();
      } else if (ks == XK_Page_Down) {
        browser.move_page(page);
        redraw();
      } else if (ks == XK_Home) {
        browser.set_selection(0);
        redraw();
      } else if (ks == XK_End) {
        browser.set_selection(browser.rows().empty() ? 0 : browser.rows().size() - 1);
        redraw();
      } else if (ks == XK_BackSpace) {
        // Backspace shortens the filter; when it is already empty it does
        // nothing rather than clearing anything else.
        std::string f = browser.filter();
        if (!f.empty()) {
          f.pop_back();
          browser.set_filter(f);
          redraw();
        }
      }
      break;
    }
    case ButtonPress: {
      // Clicking a row selects it. The row is derived from the same geometry
      // the renderer used, so a click cannot select a row that is not drawn.
      const int vis = ui.browser_rows(win.width, win.height);
      if (vis > 0) {
        const int top = 24 /*title_bar*/ + 8 /*gap*/ + 16 /*browser title*/;
        const int rel = ev.xbutton.y - top;
        if (rel >= 0) {
          const int row = rel / 13;
          if (row < vis) {
            const auto idx = browser.scroll() + static_cast<std::size_t>(row);
            if (idx < browser.rows().size()) {
              browser.set_selection(idx);
              redraw();
            }
          }
        }
      }
      break;
    }
    default:
      break;
    }
  }

  if (win.img && win.img->data)
    XDestroyImage(win.img);
  XFreeGC(win.dpy, win.gc);
  XDestroyWindow(win.dpy, win.win);
  XCloseDisplay(win.dpy);
  return 0;
}

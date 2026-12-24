#include "gma2port/console_view.hpp"
// Offscreen renderer: draws the port's window into a PNG without X11.
//
// This exists so the UI can be verified deterministically. A screenshot depends
// on a display server, a window manager and a compositor; this depends on the
// same Ui/Surface code the window uses and nothing else. It is also how the
// interactive layout is checked in CI-less environments.

#include "gma2port/browser.hpp"
#include "gma2port/console.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/show_load.hpp"
#include "gma2port/show_summary.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/workspace.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>

namespace {

// Minimal PNG writer: 8-bit RGB, stored with zlib. Enough to inspect the frame,
// and it keeps the binary's dependency list at zlib only.
std::uint32_t crc32(const unsigned char* data, std::size_t len, std::uint32_t crc) {
  static std::uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int k = 0; k < 8; ++k) {
        if ((c & 1u) != 0u)
          c = 0xEDB88320u ^ (c >> 1);
        else
          c >>= 1;
      }
      table[i] = c;
    }
    init = true;
  }
  crc = crc ^ 0xFFFFFFFFu;
  for (std::size_t i = 0; i < len; ++i)
    crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}

void put_be32(std::vector<unsigned char>& out, std::uint32_t v) {
  out.push_back(static_cast<unsigned char>(v >> 24));
  out.push_back(static_cast<unsigned char>(v >> 16));
  out.push_back(static_cast<unsigned char>(v >> 8));
  out.push_back(static_cast<unsigned char>(v));
}

void chunk(std::vector<unsigned char>& out, const char* type,
           const std::vector<unsigned char>& body) {
  put_be32(out, static_cast<std::uint32_t>(body.size()));
  std::vector<unsigned char> typed(type, type + 4);
  typed.insert(typed.end(), body.begin(), body.end());
  out.insert(out.end(), typed.begin(), typed.end());
  put_be32(out, crc32(typed.data(), typed.size(), 0));
}

bool write_png(const char* path, const gma2port::Surface& s) {
  const int w = s.width();
  const int h = s.height();

  std::vector<unsigned char> raw;
  raw.reserve(static_cast<std::size_t>(h) * (1 + static_cast<std::size_t>(w) * 3));
  for (int y = 0; y < h; ++y) {
    raw.push_back(0); // filter: none
    for (int x = 0; x < w; ++x) {
      const std::uint32_t px = s.data()[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                       static_cast<std::size_t>(x)];
      raw.push_back(static_cast<unsigned char>((px >> 16) & 0xFF));
      raw.push_back(static_cast<unsigned char>((px >> 8) & 0xFF));
      raw.push_back(static_cast<unsigned char>(px & 0xFF));
    }
  }

  std::vector<unsigned char> comp;
  comp.resize(compressBound(static_cast<uLong>(raw.size())));
  uLongf comp_len = static_cast<uLongf>(comp.size());
  if (compress(comp.data(), &comp_len, raw.data(), static_cast<uLong>(raw.size())) != Z_OK)
    return false;
  comp.resize(comp_len);

  std::vector<unsigned char> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::vector<unsigned char> ihdr;
  put_be32(ihdr, static_cast<std::uint32_t>(w));
  put_be32(ihdr, static_cast<std::uint32_t>(h));
  ihdr.push_back(8); // bit depth
  ihdr.push_back(2); // colour type: truecolour
  ihdr.push_back(0);
  ihdr.push_back(0);
  ihdr.push_back(0);
  chunk(png, "IHDR", ihdr);
  chunk(png, "IDAT", comp);
  chunk(png, "IEND", {});

  std::FILE* f = std::fopen(path, "wb");
  if (!f)
    return false;
  const bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
  std::fclose(f);
  return ok;
}

gma2::SequenceEntry seq(std::size_t position, std::string name, std::size_t cues) {
  gma2::SequenceEntry s;
  s.position = position;
  s.name = std::move(name);
  for (std::size_t i = 1; i <= cues; ++i) {
    gma2::CueEntry c;
    c.position = i;
    c.name = "Cue " + std::to_string(i);
    s.cues.push_back(std::move(c));
  }
  return s;
}

} // namespace

namespace {

// Refuses to overwrite anything that is not already a PNG.
//
// This guard exists because it was missing: `gma2-port-offscreen` takes the OUTPUT
// path as argv[1], and calling it as `gma2-port-offscreen <show.gz> <out.png>` -- the
// order that reads naturally -- silently wrote a 13 KB PNG over a 2.8 MB show file.
// The show was restored from the .backup the console keeps, and every measurement in
// this repository was re-run against the restored file to confirm the results did not
// depend on the damaged copy. A one-line check is cheaper than that recovery.
//
// An output path that does not exist yet is allowed: that is the normal case. An
// existing file is allowed only if it starts with the PNG signature, so re-running a
// render overwrites its own previous output but a show, a backup or a text file is
// never destroyed by a typo in the argument order.
bool output_path_is_safe(const char* path) {
  std::FILE* probe = std::fopen(path, "rb");
  if (probe == nullptr)
    return true; // nothing there yet; nothing to destroy
  unsigned char head[8] = {};
  const std::size_t got = std::fread(head, 1, sizeof head, probe);
  std::fclose(probe);
  static const unsigned char kPng[8] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
  if (got == sizeof head && std::memcmp(head, kPng, sizeof kPng) == 0)
    return true;
  return false;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: gma2-port-offscreen <out.png> [show.gz|port.show] [filter] [text] [submit]\n");
    return 2;
  }

  // Checked before any loading, so a bad argument order costs nothing and destroys
  // nothing. The message names the order explicitly, because swapping the first two
  // arguments is the mistake this guards against.
  if (!output_path_is_safe(argv[1])) {
    std::fprintf(stderr,
                 "refusing to overwrite %s: it exists and is not a PNG.\n"
                 "the first argument is the OUTPUT image; the show goes second:\n"
                 "    gma2-port-offscreen out.png show.gz\n",
                 argv[1]);
    return 3;
  }

  gma2port::ShowSummary summary;
  // Draw the same data the window draws. A second copy of this logic here once
  // produced screenshots that did not correspond to what the live port showed.
  //
  // argv[2] may be a show path or a filter; everything after it shifts by one
  // when a show is given, so the indices are computed once instead of guessed.
  int argi = 2;
  const bool new_show = argc >= 3 && std::strcmp(argv[2], "--new") == 0;
  const bool own_show = argc >= 3 && gma2port::is_port_show(argv[2]);
  if (new_show) {
    gma2port::Console fresh;
    gma2port::Programmer empty;
    gma2port::ExecutorBank initial;
    initial.new_show();
    summary = gma2port::summarize_port("Untitled.show", fresh, empty, initial);
    argi = 3;
  } else if (argc >= 3 && (own_show || std::strstr(argv[2], ".gz") != nullptr ||
                          std::string(argv[2]).ends_with(".show"))) {
    // A missing/corrupt show threw out of main() (SIGABRT, "Cannot read container prefix"); the live
    // window reports the failure and stays on its current state, so the harness refuses cleanly.
    try {
      summary = own_show ? gma2port::load_port_summary(argv[2]) : gma2port::load_summary(argv[2]);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "cannot load %s: %s\n", argv[2], e.what());
      return 1;
    }
    argi = 3;
  } else {
    summary.file = "demo show";
    summary.version = "3.9.63.11";
    summary.show_name = "OFFSCREEN";
    summary.objects = 45;
    summary.text_fields = 16370;
    summary.tree_nodes = 13395;
    summary.tree_depth = 7;
    summary.stations = {gma2port::PoolItem{"", "2_Light", false},
                        gma2port::PoolItem{"", "2_Ultra", false}};
    summary.hierarchy = {seq(1, "OPENERS", 4), seq(2, "BALLADS", 3), seq(3, "FINALE", 2)};
  }

  gma2port::Browser browser;
  browser.load(summary.hierarchy);
  if (argc > argi)
    browser.set_filter(argv[argi]);
  // FIX-12: do NOT pre-select a row. The live window starts with nothing selected, and the
  // offscreen renderer used to select the first cue for its own convenience -- that alone made
  // the two frames disagree about every window, so a pixel comparison measured the harness
  // rather than the renderer. Selection can still be requested explicitly with `select=<n>`.
  if (const char* sel_arg = std::getenv("GMA2_OFFSCREEN_SELECT")) {
    const long n = std::strtol(sel_arg, nullptr, 10);
    if (n >= 0)
      browser.set_selection(static_cast<std::size_t>(n));
  }

  gma2port::Ui ui;
  // Same env switch as the live window, so an offscreen frame is still a statement about it.
  {
    gma2port::Theme th = ui.theme();
    gma2port::apply_chrome_mode_from_env(th);
    ui = gma2port::Ui(th);
  }
  gma2port::Surface surface(1280, 800);
  browser.ensure_visible(ui.browser_rows(surface.width(), surface.height()));

  // Optional command line state for verifying typing without a display: each
  // remaining argument is one command, submitted in order. Accepting several is
  // what makes a multi-step state (patch, then colour, then dimmer) renderable; a
  // single command could never show the combined programmer panel.
  gma2port::CommandLine line;
  gma2port::Programmer programmer;
  std::vector<std::string> commands;
  for (int a = argi + 1; a < argc; ++a) {
    if (std::strcmp(argv[a], "submit") == 0)
      continue;
    commands.emplace_back(argv[a]);
  }
  // The console exists so the frame can show setup state (the patch panel) that
  // only lives in the console. Without it, offscreen frames could never prove the
  // panel draws, which would leave the panel unverified.
  gma2port::Console console;
  gma2port::ExecutorBank bank;
  {
    std::vector<std::string> labels;
    for (const auto& it : summary.sequences)
      labels.push_back(it.name);
    bank.assign_sequences(labels);
  }
  if (new_show)
    bank.new_show();
  console.set_executors(&bank);
  if (own_show) {
    gma2port::Command cmd;
    cmd.kind = gma2port::CommandKind::Load;
    cmd.path = summary.file;
    const auto result = console.apply(cmd, programmer);
    if (!result.ok) {
      std::fprintf(stderr, "%s\n", result.message.c_str());
      return 1;
    }
  }
  std::uint64_t summary_revision = console.load_revision();
  // Load the show's patch into the console before drawing. Without this the patch
  // panel rendered from `console.patch()` was always empty, so every offscreen frame
  // showed a blank patch panel even for a show with 66 patched fixtures. The live
  // window loaded the patch and the offscreen renderer did not, which is exactly the
  // kind of divergence the shared-summary design was meant to prevent.
  if (!new_show && !own_show && summary.file != "demo show") {
    gma2port::load_patch_from(summary, console.patch());
    // The same channel -> attribute link the live window builds, so a rendered frame
    // and the window cannot disagree about which channel an attribute drives.
    std::map<std::pair<int, int>, std::string> chan_attrs;
    const std::size_t linked =
        gma2port::load_channel_attributes(summary, console.patch(), chan_attrs);
    for (const auto& [key, name] : chan_attrs)
      console.patch().set_channel_attribute(key.first, key.second, name);
    std::printf("channel-attributes: %zu linked\n", linked);
    const std::size_t preset_count =
        gma2port::load_presets_into(programmer, summary, console.patch());
    std::printf("presets-loaded: %zu\n", preset_count);
    console.record_native_pool_baseline(programmer);
    // Cues go in before commands replay, exactly as the live window loads them before any
    // command runs: without them `Preview Cue 1` (and `Go`) answered "cue 1 does not exist" in
    // the offscreen harness while the window had the show.
    const std::size_t cue_count = gma2port::load_cues_into(console, summary);
    std::printf("cues-loaded: %zu\n", cue_count);
    // The live window records the source file so `Save x.show.gz` edits the native container
    // instead of overwriting it with the text format. The harness never set it, so a Save in
    // offscreen destroyed the target .show.gz ("gma2port-show 1").
    console.set_source_show(summary.file);
  }
  // Commands replay AFTER the patch and preset pools are loaded, so an offscreen command like
  // `Preset 4.1` recalls real show values rather than failing on an unloaded pool. There is ONE
  // Programmer: the console and the frame must act on the same state (audit: the harness kept a
  // second `replay` Programmer, so `Window` printed ok=0 AND ok=1 and console/UI diverged on Go).
  for (const auto& c : commands) {
    for (char ch : c)
      line.insert(ch);
    line.submit(c);
  }
  // Declared before the replay so `Window` can set it: the screen is session state and the
  // command must reach the same object the renderer reads.
  gma2port::SessionState session;
  // §A2: the same per-window defaults main.cpp seeds, from the same function. Without this an offscreen
  // frame showed a Fixture Sheet with no title buttons while the app drew them -- a difference created
  // by the harness, not the renderer, and exactly what FIX-12 is about.
  for (std::size_t wc = 0; wc < gma2port::SessionState::kWindowCells; ++wc) {
    gma2port::SheetKind sk_off;
    if (gma2port::sheet_kind_of_window(static_cast<int>(session.windows[wc]), sk_off))
      session.sheet_options[wc].reset(sk_off);
  }
  // Feature Sort: same working flag a Display-row click sets; TAB selects the active attribute tab
  // (0 Dimmer, 1 Position, 2 Gobo, 3 Color, ...), so the column permutation can be pixel-diffed.
  if (const char* fs_arg = std::getenv("GMA2_OFFSCREEN_FEATURE_SORT")) {
    if (std::strcmp(fs_arg, "1") == 0 || std::strcmp(fs_arg, "on") == 0)
      session.fixture_display.feature_sort = true;
  }
  if (const char* tab_arg = std::getenv("GMA2_OFFSCREEN_TAB")) {
    const int t = static_cast<int>(std::strtol(tab_arg, nullptr, 10));
    if (t >= 0 && static_cast<std::size_t>(t) < gma2port::Workspace::kTabCount)
      session.active_attribute_tab = static_cast<std::size_t>(t);
  }
  // Sheet Style for the offscreen harness: same value a Display-tab click sets, so a Vertical frame
  // can be rendered and compared without a display.
  if (const char* style_arg = std::getenv("GMA2_OFFSCREEN_STYLE")) {
    if (std::strcmp(style_arg, "vertical") == 0)
      session.fixture_display.style = gma2port::FixtureDisplay::Style::Vertical;
  }
  // Sheet Options → Tools bars (Preset Control / Mask Control / Multi Control): the same state a
  // Tools click sets, so the bottom bar can be pixel-diffed without a display.
  // §A2/A3/A5 Display Columns: same session values a committed Sheet Options numeric field sets,
  // so Fixture (Vertical) / Channel / DMX grids can be pixel-diffed without a display.
  if (const char* cols_arg = std::getenv("GMA2_OFFSCREEN_COLUMNS")) {
    const int cols = static_cast<int>(std::strtol(cols_arg, nullptr, 10));
    if (cols >= 1 && cols <= 512) {
      session.fixture_display.columns = cols;
      session.channel_display.columns = cols;
      session.dmx_columns = cols;
    }
  }
  // §A2/A3 Display Font: same session value a Font click sets (six sizes 10..22), so the sheet
  // geometry can be pixel-diffed.
  if (const char* fnt_arg = std::getenv("GMA2_OFFSCREEN_FONT")) {
    const int fnt = static_cast<int>(std::strtol(fnt_arg, nullptr, 10));
    if (fnt >= 8 && fnt <= 32)
      session.sheet_font_size = fnt;
  }
  // §A2/A3/A5 Display Readout: same value the Readout click sets (Natural/Percent/Decimal/Hex ...).
  // `GMA2_OFFSCREEN_READOUT=hex` picks Hex so the Fixture/Channel/DMX value columns can be diffed.
  if (const char* rdo = std::getenv("GMA2_OFFSCREEN_READOUT")) {
    if (std::strcmp(rdo, "hex") == 0) session.readout = gma2port::Readout::Hex;
    else if (std::strcmp(rdo, "percent") == 0) session.readout = gma2port::Readout::Percent;
    else if (std::strcmp(rdo, "decimal") == 0) session.readout = gma2port::Readout::Decimal;
    else if (std::strcmp(rdo, "decimal16") == 0) session.readout = gma2port::Readout::Decimal16;
    else if (std::strcmp(rdo, "hex16") == 0) session.readout = gma2port::Readout::Hex16;
  }
  // §A2 Cue Colors: same value the Fixture Sheet Display click sets, so the value-cell tint can be
  // pixel-diffed against the plain sheet.
  if (const char* cc = std::getenv("GMA2_OFFSCREEN_CUECOLORS")) {
    if (std::strcmp(cc, "on") == 0 || std::strcmp(cc, "1") == 0) {
      session.fixture_display.cue_colors = gma2port::FixtureDisplay::CueColors::On;
      session.channel_display.cue_colors = gma2port::FixtureDisplay::CueColors::On;
    }
  }
  // §A3 Display Namefield / Symbol Output on the Channel Sheet: same values the clicks set.
  if (const char* nf = std::getenv("GMA2_OFFSCREEN_CHANNEL_NAMEFIELD")) {
    if (std::strcmp(nf, "0") == 0 || std::strcmp(nf, "off") == 0)
      session.channel_display.namefield = false;
  }
  if (const char* sf = std::getenv("GMA2_OFFSCREEN_SYMBOL_FEATURE")) {
    if (std::strcmp(sf, "1") == 0 || std::strcmp(sf, "on") == 0) {
      session.fixture_display.symbol_feature = true;
      session.channel_display.symbol_feature = true;
    }
  }
  if (const char* cs = std::getenv("GMA2_OFFSCREEN_CHANNEL_SYMBOL")) {
    const int sv = static_cast<int>(std::strtol(cs, nullptr, 10));
    if (sv >= 0 && sv <= 4)
      session.channel_display.symbol_output =
          static_cast<gma2port::FixtureDisplay::SymbolOutput>(sv);
  }
  // §A2 Display Fixture ID / Channel ID: same state the Fixture Sheet Display toggles set, so the
  // ID column can be pixel-diffed against the dense-number default.
  if (const char* fid = std::getenv("GMA2_OFFSCREEN_FIXTURE_ID")) {
    if (std::strcmp(fid, "both") == 0 || std::strcmp(fid, "1") == 0) {
      session.fixture_display.fixture_id = true;
      session.fixture_display.channel_id = true;
    } else if (std::strcmp(fid, "fixture") == 0) {
      session.fixture_display.fixture_id = true;
    } else if (std::strcmp(fid, "channel") == 0) {
      session.fixture_display.channel_id = true;
    }
  }
  // §A2/A3 Marker: same state the Display toggle sets (default on), so the red/yellow source bar
  // can be pixel-diffed on a row with a programmer value.
  if (const char* mk = std::getenv("GMA2_OFFSCREEN_MARKER")) {
    if (std::strcmp(mk, "off") == 0 || std::strcmp(mk, "0") == 0) {
      session.fixture_display.markers = false;
      session.channel_display.markers = false;
    }
  }
  // §A5 Link Encoders: same state the DMX Sheet toggle sets, and focuses the first DMX window so
  // the encoder bar shows the DMX tester (Universe / DMX Address / Test Output).
  if (const char* link = std::getenv("GMA2_OFFSCREEN_DMX_LINK")) {
    if (std::strcmp(link, "1") == 0 || std::strcmp(link, "on") == 0) {
      session.dmx_link_encoders = true;
      for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i)
        if (session.windows[i] == gma2port::SessionState::WindowType::Dmx) {
          session.focus_window = i;
          break;
        }
    }
  }
  // §A4 Link Encoders (Sequence Executor): same state the toggle sets, and focuses the first
  // Sequence Executor window so the encoder bar shows the Executor Toolbar (Master / Rate / Off
  // Time) for the sheet's linked sequence.
  if (const char* slink = std::getenv("GMA2_OFFSCREEN_SEQ_LINK")) {
    if (std::strcmp(slink, "1") == 0 || std::strcmp(slink, "on") == 0) {
      session.cue_link_encoders = true;
      for (std::size_t i = 0; i < gma2port::SessionState::kWindowCells; ++i)
        if (session.windows[i] == gma2port::SessionState::WindowType::CueSheet) {
          session.focus_window = i;
          break;
        }
    }
  }
  // §A2/A3 Layer Mask Follow Selected Mask: same state the toggle sets. `GMA2_OFFSCREEN_MASK`
  // selects a show filter (name or prefix match), `GMA2_OFFSCREEN_FOLLOW=1` turns Follow Mask on,
  // `ENABLE=1` turns Enable Mask on -- so the row-filtering path can be pixel-diffed.
  {
    const char* mask_name = std::getenv("GMA2_OFFSCREEN_MASK");
    if (mask_name != nullptr) {
      for (const auto& f : summary.filters)
        if (f.name == mask_name || f.name.rfind(mask_name, 0) == 0) {
          session.mask_filter_name = f.name;
          break;
        }
    }
    const char* local_mask = std::getenv("GMA2_OFFSCREEN_LOCAL_MASK");
    if (local_mask != nullptr) {
      for (const auto& f : summary.filters)
        if (f.name == local_mask || f.name.rfind(local_mask, 0) == 0) {
          session.local_mask_filter_name = f.name;
          session.local_mask_loaded = true;
          session.local_mask.fixture_mask = true;
          session.local_mask.fixture_show_if = true;
          break;
        }
    }
    const char* follow = std::getenv("GMA2_OFFSCREEN_FOLLOW");
    if (follow != nullptr && (std::strcmp(follow, "1") == 0 || std::strcmp(follow, "on") == 0)) {
      session.fixture_display.follow_mask = true;
      session.channel_display.follow_mask = true;
    }
    const char* enable = std::getenv("GMA2_OFFSCREEN_ENABLEMASK");
    if (enable != nullptr && (std::strcmp(enable, "1") == 0 || std::strcmp(enable, "on") == 0)) {
      session.fixture_display.enable_mask = true;
      session.channel_display.enable_mask = true;
    }
  }
  // §A2/A3 Layer Mask Select Layer: same state the dropdown writes (active_value_layer), so the
  // Layer Control bar's highlight and the Eff.Layer encoder labels can be pixel-diffed.
  if (const char* lyr = std::getenv("GMA2_OFFSCREEN_LAYER")) {
    const int idx = static_cast<int>(std::strtol(lyr, nullptr, 10));
    if (idx >= 0 && static_cast<std::size_t>(idx) < gma2port::kSheetLayerCount)
      session.active_value_layer = static_cast<std::size_t>(idx);
  }
  // §A2/A3 Tools ScrollBar vertical: same state the Tools toggle sets, so the widget can be
  // pixel-diffed against the sheet without it.
  if (const char* sb = std::getenv("GMA2_OFFSCREEN_SCROLLBAR")) {
    if (std::strcmp(sb, "vertical") == 0 || std::strcmp(sb, "on") == 0 || std::strcmp(sb, "1") == 0)
      session.sheet_scrollbar_vertical = true;
    if (std::strcmp(sb, "horizontal") == 0) {
      session.sheet_scrollbar_horizontal = true;
    }
    if (std::strcmp(sb, "both") == 0) {
      session.sheet_scrollbar_vertical = true;
      session.sheet_scrollbar_horizontal = true;
    }
  }
  // §A2 Tools ScrollBar horizontal: the column offset a thumb drag/click sets on the Fixture Sheet.
  if (const char* fh = std::getenv("GMA2_OFFSCREEN_FIXHS")) {
    const int col = static_cast<int>(std::strtol(fh, nullptr, 10));
    if (col >= 0)
      session.fixture_hscroll = col;
  }
  // §A4 Tools ScrollBar horizontal (Sequence Executor Sheet): pixel offset of the natural-width
  // cue table, the value a thumb drag sets on session.cue_hscroll.
  if (const char* chs = std::getenv("GMA2_OFFSCREEN_CUEHS")) {
    const int px = static_cast<int>(std::strtol(chs, nullptr, 10));
    if (px >= 0) {
      session.cue_hscroll = px;
      session.sheet_scrollbar_horizontal = true;
    }
  }
  // §A5 Tools ScrollBar vertical (DMX): the starting row offset, same value a thumb drag sets.
  if (const char* ds = std::getenv("GMA2_OFFSCREEN_DMX_SCROLL")) {
    const int row = static_cast<int>(std::strtol(ds, nullptr, 10));
    if (row >= 0)
      session.dmx_scroll = row;
  }
  if (const char* bars = std::getenv("GMA2_OFFSCREEN_BARS")) {
    if (std::strstr(bars, "preset")) session.preset_control = true;
    if (std::strstr(bars, "mask")) session.mask_control = true;
    if (std::strstr(bars, "multi")) {
      session.multi_control = true;
      session.preset_control = false;
      session.mask_control = false;
    }
  }
  {
    // Replay through the console so the rendered frame and the console agree; `programmer` is the
    // SAME object the renderer shows and the console edits.
    for (const auto& c : commands) {
      const auto cmd = gma2port::parse_command(c, summary.attribute_names);
      // Window is screen state, so it is applied here exactly as the window applies it and
      // Console::apply is NOT called (it answers "Window needs the screen"), so a single run no
      // longer printed `ok=0` and `ok=1` for one command.
      if (cmd.kind == gma2port::CommandKind::Window) {
        auto pr = gma2port::Programmer::Result{};
        const auto cell = static_cast<std::size_t>(cmd.window_cell - 1);
        if (cmd.window_cell < 1 || cell >= gma2port::SessionState::kWindowCells) {
          pr.ok = false;
          pr.message = "Window: cell out of range";
        } else if (cmd.window_type.empty()) {
          session.focus_window = cell;
          pr.ok = true;
          pr.message = "focused";
        } else {
          gma2port::SessionState::WindowType type;
          if (gma2port::Ui::window_type_from_name(cmd.window_type, type)) {
            session.windows[cell] = type;
            session.focus_window = cell;
            // Same reset the live window does when `Window n Type` creates a sheet, so the cell's
            // options belong to the NEW kind (otherwise a stale Fixture options array would answer
            // Channel title-button indices).
            {
              gma2port::SheetKind sk_new;
              if (gma2port::sheet_kind_of_window(static_cast<int>(type), sk_new))
                session.sheet_options[cell].reset(sk_new);
            }
            if (type == gma2port::SessionState::WindowType::Pool) {
              gma2port::PoolKind kind;
              if (gma2port::pool_kind_from_name(cmd.window_type, kind)) {
                session.window_pool_kind[cell] = kind;
                session.pool_kind = kind;
                session.window_pool_scroll[cell] = 0;
                session.window_pool_selected[cell] = -1;
              }
            }
            pr.ok = true;
            pr.message = gma2port::Ui::window_type_name(static_cast<std::size_t>(type));
          } else {
            pr.ok = false;
            pr.message = "unknown type";
          }
        }
        std::printf("command=%s ok=%d msg=%s\n", c.c_str(), pr.ok ? 1 : 0,
                    pr.message.c_str());
        continue;
      }
      if (cmd.kind == gma2port::CommandKind::Page) {
        // Screen/desk state: the same rule main.cpp applies, so offscreen and the live window
        // resolve `Page n` into the same parse and the same current_page.
        auto pr = gma2port::Programmer::Result{};
        const bool link = session.link_fader_button_page;
        const std::size_t want =
            cmd.page_number < 1 ? 0 : static_cast<std::size_t>(cmd.page_number - 1);
        if (cmd.page_number < 1) {
          pr.ok = true;
          pr.message = "Page " + std::to_string(session.fader_page + 1);
        } else {
          using PT = gma2port::Command::PageTarget;
          if (cmd.page_target == PT::Both || (cmd.page_target == PT::Fader && link) ||
              (cmd.page_target == PT::Button && link)) {
            session.fader_page = want;
            session.button_page = want;
          } else if (cmd.page_target == PT::Fader) {
            session.fader_page = want;
          } else {
            session.button_page = want;
          }
          session.executor_page = session.fader_page;
          session.current_page = static_cast<int>(session.fader_page) + 1;
          pr.ok = true;
          pr.message = "Page " + std::to_string(cmd.page_number);
        }
        std::printf("command=%s ok=%d msg=%s\n", c.c_str(), pr.ok ? 1 : 0,
                    pr.message.c_str());
        continue;
      }
      const auto pr = programmer.apply(cmd);
      const auto cr = console.apply(cmd, programmer);
      if (console.load_revision() != summary_revision) {
        summary_revision = console.load_revision();
        summary = console.source_show().empty()
                    ? gma2port::summarize_port(console.loaded_file(), console, programmer, bank)
                    : gma2port::load_summary(console.source_show());
        browser.load(summary.hierarchy);
      }
      // ONE result per command, the same rule the live window uses: a non-empty console answer
      // replaces the programmer's, so `Save` no longer prints `ok=0 needs the console` next to
      // `ok=1 Saved` (audit R3 §4.2).
      const bool final_ok = cr.message.empty() ? pr.ok : cr.ok;
      const std::string final_msg = cr.message.empty() ? pr.message : cr.message;
      std::printf("command=%s ok=%d msg=%s\n", c.c_str(), final_ok ? 1 : 0,
                  final_msg.c_str());
      session.preview_on = console.preview_edit();
      session.highlight_on = console.highlight_on();
      session.grand_master = static_cast<int>(console.master() * 100.0 + 0.5);
    }
  }
  if ((new_show || own_show || console.load_revision() != 0) && console.source_show().empty()) {
    summary = gma2port::summarize_port(summary.file, console, programmer, bank);
    browser.load(summary.hierarchy);
  }
  // One tick so the DMX monitor has a frame to show. A monitor that renders only
  // after a redraw triggered by something else would stay blank in this harness,
  // which would make the panel impossible to verify.
  static_cast<void>(console.tick(0.0, false));

  // §A2/A3 Title Buttons Set1/Set2 (default Prog Only / Active Only masks): applied AFTER the
  // command replay, because `Window 1 Channel` resets that cell's Sheet Options to the new kind's
  // defaults -- applying it earlier got wiped by the reset. `set1` = Prog Only, `set2` = Active
  // Only; `fixture` / `channel` restrict to that sheet.
  if (const char* sset = std::getenv("GMA2_OFFSCREEN_SETMASK")) {
    const bool want1 = std::strstr(sset, "set1") != nullptr || std::strstr(sset, "prog") != nullptr;
    const bool want2 = std::strstr(sset, "set2") != nullptr || std::strstr(sset, "active") != nullptr;
    const bool only_fixture = std::strstr(sset, "fixture") != nullptr;
    const bool only_channel = std::strstr(sset, "channel") != nullptr;
    for (std::size_t wc = 0; wc < gma2port::SessionState::kWindowCells; ++wc) {
      gma2port::SheetKind sk_w;
      if (!gma2port::sheet_kind_of_window(static_cast<int>(session.windows[wc]), sk_w))
        continue;
      if (sk_w != gma2port::SheetKind::Fixture && sk_w != gma2port::SheetKind::Channel)
        continue;
      const bool fixture = sk_w == gma2port::SheetKind::Fixture;
      if (only_fixture && !fixture)
        continue;
      if (only_channel && fixture)
        continue;
      std::size_t tn = 0;
      const auto* tabs = gma2port::sheet_tabs(sk_w, tn);
      for (std::size_t t = 0; t < tn; ++t) {
        if (std::string(tabs[t].name) != "Title Buttons")
          continue;
        for (std::size_t c = 0; c < tabs[t].control_count; ++c) {
          const std::string lbl = tabs[t].controls[c].label;
          if (want1 && (lbl == "Set1" || lbl == "Prog Only"))
            (void)session.sheet_options[wc].set_value(t, c, 1);
          if (want2 && (lbl == "Set2" || lbl == "Active Only"))
            (void)session.sheet_options[wc].set_value(t, c, 1);
        }
      }
    }
  }
  // Text proof that colour is listed in the programmer panel, not only drawn.
  for (const auto& v : programmer.values())
    std::printf("prog: fixture=%d attr=%s pct=%.0f\n", v.number,
                v.attribute.empty() ? "(dim)" : v.attribute.c_str(), v.percent);
  session.command = &line;
  session.programmer = &programmer;
  session.console = &console;
  // FIX-12: report the protocol the sink actually speaks, exactly as the window does
  // (`output ? output->protocol() : nullptr`). Offscreen hard-coded "art-net" while the live run had
  // no sink, so the status strip said ART-NET on one screen and none on the other -- a difference
  // created by the harness, not by the renderer.
  session.protocol = "none";
  // Draw the executor column too, so the offscreen frame matches the window and
  // the faders can be verified without a display. Same bank the window builds.
  // FIX-12: do NOT pre-set a fader. Offscreen used to force fader 0 to 0.4 so "the image proves
  // the fill is proportional" -- but the live window starts every fader at its real value, so that
  // convenience made the two frames disagree about the executor grid. A rendering check must be
  // run from the SAME state; if a partial fader is wanted, drive it with a command.
  if (const char* fader_arg = std::getenv("GMA2_OFFSCREEN_FADER")) {
    const double v = std::strtod(fader_arg, nullptr);
    if (bank.size() > 0 && v >= 0.0 && v <= 1.0)
      bank.set_fader(0, v);
  }
  session.executors = &bank;
  // FIX-12: draw the SAME console the live window draws, not a sibling dashboard.
  //
  // This used to call `ui.render(...)`, an older and different layout. The audit measured
  // 78.17% of pixels differing from the live window at the same size and state, so every
  // offscreen "pixel proof" was evidence about a screen the user never sees. The live
  // window calls gma2port::draw_console_layout(); so does this now, with the same state,
  // size and theme, and there is no second copy of the renderer left to drift away again.
  // FIX-12: build the same WindowLayout the live window builds. Passing nullptr here made
  // offscreen fall back to the even grid while the window drew its layout object, so even with
  // identical state the two frames disagreed across the whole window area. Same construction,
  // same area rectangle, same count as main.cpp uses.
  // FIX-12: the Channel Sheet reads `session.channel_rows`, which only the live window used to
  // fill. Offscreen left it empty, so its Channel Sheet honestly drew "no channel ids in this show"
  // while the window listed 33 channels -- identical state, different DATA, and the pixel diff
  // blamed the renderer. Same construction as main.cpp.
  {
    // address -> channel id. Ids are consistent across cues for one address; the first id seen wins,
    // and a disagreement is not invented over: an address with two ids in one show would mean the
    // decoder is confused, and picking one silently would hide that.
    std::map<std::uint16_t, std::uint32_t> id_of_address;
    for (const auto& [seq, cues] : summary.levels) {
      static_cast<void>(seq);
      for (const auto& cue : cues) {
        if (!cue.trusted)
          continue;
        for (const auto& level : cue.levels) {
          if (level.address == 0)
            continue;
          id_of_address.emplace(level.address, level.id);
        }
      }
    }
    std::vector<std::pair<std::uint16_t, std::uint32_t>> pairs(id_of_address.begin(),
                                                             id_of_address.end());
    gma2port::ChannelPatchLookup lookup;
    lookup.ctx = &console.patch();
    lookup.fixture_at = [](void* ctx, std::uint16_t universe, std::uint16_t address) -> int {
      auto* table = static_cast<gma2port::PatchTable*>(ctx);
      for (const auto& e : table->entries())
        if (e.universe == universe && address >= e.address &&
            address < static_cast<std::uint16_t>(e.address + e.footprint))
          return e.fixture;
      return 0;
    };
    lookup.attribute_at = [](void* ctx, std::uint16_t, std::uint16_t address) -> std::string {
      auto* table = static_cast<gma2port::PatchTable*>(ctx);
      for (const auto& e : table->entries())
        if (address >= e.address &&
            address < static_cast<std::uint16_t>(e.address + e.footprint))
          return table->channel_attribute_of(e.fixture,
                                             static_cast<int>(address - e.address));
      return std::string();
    };
    session.channel_rows = gma2port::build_channel_rows(pairs, lookup);
    if (!session.channel_rows.empty())
      std::fprintf(stderr, "channel-sheet: %zu channel(s) with a show id\n",
                   session.channel_rows.size());
  }
  // §A6: the Layers column starts as ONE layer holding the real patched fixtures. The show does not
  gma2port::WindowLayout window_frames;
  {
    const auto area = gma2port::Workspace::window_area_rect(surface.width(), surface.height(),
                                                            ui.theme());
    const std::size_t shown_now = gma2port::visible_window_count(session);
    window_frames.reset(area.x, area.y, area.w, area.h, shown_now);
  }
  session.preview_on = console.preview_edit();
  session.highlight_on = console.highlight_on();
  session.grand_master = static_cast<int>(console.master() * 100.0 + 0.5);
  gma2port::draw_console_layout(surface, ui, summary, browser, session, line.text(),
                                session.focus_window, session.active_attribute_tab,
                                session.active_value_layer, &window_frames,
                                session.layer_control && !session.multi_control);
  std::printf("executors=%zu fader0=%.2f\n", bank.size(),
              bank.size() > 0 ? bank.fader(0) : 0.0);
  // The patch panel is drawn from the console's table, so printing that table is
  // the text-level proof that the panel's rows are the real patch and not a
  // decorative list.
  for (const auto& e : console.patch().entries())
    std::printf("patchpanel: fixture=%d universe=%u address=%u footprint=%u\n", e.fixture,
                static_cast<unsigned>(e.universe), static_cast<unsigned>(e.address),
                static_cast<unsigned>(e.footprint));

  if (!write_png(argv[1], surface)) {
    std::fprintf(stderr, "cannot write %s\n", argv[1]);
    return 1;
  }

  // Report what was drawn so the frame can be checked without opening the image.
  std::printf("rows=%zu selection=%zu scroll=%zu visible_rows=%d\n", browser.rows().size(),
              browser.selection(), browser.scroll(),
              ui.browser_rows(surface.width(), surface.height()));
  // Print what the list actually contains, so the frame can be checked by text
  // and not only by looking at pixels.
  const auto& drawn = browser.rows();
  for (std::size_t i = 0; i < drawn.size() && i < 12; ++i)
    std::printf("row %zu: %s%s\n", i, std::string(drawn[i].indent * 2, ' ').c_str(),
                drawn[i].label.c_str());

  // How many rows carry a recovered name rather than a placeholder such as
  // "CUE 3". This is the measurable outcome of the name scanner, and it does
  // not depend on how many rows are printed above.
  std::size_t named_cues = 0;
  std::size_t cue_rows = 0;
  for (const auto& r : drawn) {
    if (r.is_sequence)
      continue;
    ++cue_rows;
    const bool placeholder = r.label.rfind("CUE ", 0) == 0;
    if (!placeholder)
      ++named_cues;
  }
  std::printf("cue_rows=%zu named_cues=%zu\n", cue_rows, named_cues);

  // Detail strip readout: proves the selected cue's facts come from its record
  // and not from the label text.
  if (const auto* sel = browser.selected_cue()) {
    std::printf("detail: name=%s body=%zu parts=%zu children=%zu decoded=%d\n",
                sel->name ? sel->name->c_str() : "<none>", sel->body_size,
                sel->part_count, sel->child_count, sel->children_decoded ? 1 : 0);
    // Timings must be checkable as text, not only in the image.
    if (sel->timing.recovered) {
      auto f = [](const std::optional<double>& v) {
        if (!v)
          return std::string("--");
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.2fs", *v);
        return std::string(buf);
      };
      std::printf("timing: fade=%s delay=%s out_fade=%s out_delay=%s\n",
                  f(sel->timing.in_fade).c_str(), f(sel->timing.in_delay).c_str(),
                  f(sel->timing.out_fade).c_str(), f(sel->timing.out_delay).c_str());
    } else {
      std::printf("timing: part layout not recognised for this cue\n");
    }
  } else {
    std::printf("detail: no cue selected (sequence header)\n");
  }
  return 0;
}

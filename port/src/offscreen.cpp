// Offscreen renderer: draws the port's window into a PNG without X11.
//
// This exists so the UI can be verified deterministically. A screenshot depends
// on a display server, a window manager and a compositor; this depends on the
// same Ui/Surface code the window uses and nothing else. It is also how the
// interactive layout is checked in CI-less environments.

#include "gma2port/browser.hpp"
#include "gma2port/console.hpp"
#include "gma2port/executor.hpp"
#include "gma2port/show_summary.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/ui.hpp"

#include <cstdio>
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

#include <cstdio>
#include <cstring>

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
    std::printf("usage: gma2-port-offscreen <out.png> [show.gz] [filter] [text] [submit]\n");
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
  if (argc >= 3 && std::strstr(argv[2], ".gz") != nullptr) {
    summary = gma2port::load_summary(argv[2]);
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
  // Select the first cue row rather than a fixed index: with a filter active a
  // fixed index can land on a sequence header, which would make the detail
  // readout say "no cue selected" and hide whether the strip works at all.
  {
    const auto& rows_now = browser.rows();
    std::size_t first_cue = 0;
    for (std::size_t i = 0; i < rows_now.size(); ++i) {
      if (!rows_now[i].is_sequence) {
        first_cue = i;
        break;
      }
    }
    browser.set_selection(first_cue);
  }

  gma2port::Ui ui;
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
  for (const auto& c : commands) {
    for (char ch : c)
      line.insert(ch);
    // CommandLine::submit() clears its text, so the command is captured before it.
    const std::string submitted = line.text();
    line.submit(submitted);
    const auto applied = programmer.apply(gma2port::parse_command(submitted, summary.attribute_names));
    std::printf("command=%s ok=%d msg=%s\n", submitted.c_str(), applied.ok ? 1 : 0,
                applied.message.c_str());
  }
  // The console exists so the frame can show setup state (the patch panel) that
  // only lives in the console. Without it, offscreen frames could never prove the
  // panel draws, which would leave the panel unverified.
  gma2port::Console console;
  // Load the show's patch into the console before drawing. Without this the patch
  // panel rendered from `console.patch()` was always empty, so every offscreen frame
  // showed a blank patch panel even for a show with 66 patched fixtures. The live
  // window loaded the patch and the offscreen renderer did not, which is exactly the
  // kind of divergence the shared-summary design was meant to prevent.
  if (summary.file != "demo show") {
    gma2port::load_patch_from(summary, console.patch());
    // The same channel -> attribute link the live window builds, so a rendered frame
    // and the window cannot disagree about which channel an attribute drives.
    std::map<std::pair<int, int>, std::string> chan_attrs;
    const std::size_t linked =
        gma2port::load_channel_attributes(summary, console.patch(), chan_attrs);
    for (const auto& [key, name] : chan_attrs)
      console.patch().set_channel_attribute(key.first, key.second, name);
    std::printf("channel-attributes: %zu linked\n", linked);
  }
  // Declared before the replay so `Window` can set it: the screen is session state and the
  // command must reach the same object the renderer reads.
  gma2port::SessionState session;
  {
    // Replay through the console so the rendered frame and the console agree.
    gma2port::Programmer replay;
    for (const auto& c : commands) {
      const auto cmd = gma2port::parse_command(c, summary.attribute_names);
      auto pr = replay.apply(cmd);
      const auto cr = console.apply(cmd, replay);
      // Window is screen state, so it is applied here exactly as the window applies it. Without
      // this the command existed but could only be exercised by hand in the GUI, which is not
      // testable and is how a feature ends up broken without anyone noticing.
      if (cmd.kind == gma2port::CommandKind::Window) {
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
      std::printf("console=%s ok=%d msg=%s\n", c.c_str(), cr.ok ? 1 : 0,
                  cr.message.c_str());
    }
  }
  // One tick so the DMX monitor has a frame to show. A monitor that renders only
  // after a redraw triggered by something else would stay blank in this harness,
  // which would make the panel impossible to verify.
  static_cast<void>(console.tick(0.0, false));

  // Text proof that colour is listed in the programmer panel, not only drawn.
  for (const auto& v : programmer.values())
    std::printf("prog: fixture=%d attr=%s pct=%.0f\n", v.number,
                v.attribute.empty() ? "(dim)" : v.attribute.c_str(), v.percent);
  session.command = &line;
  session.programmer = &programmer;
  session.console = &console;
  session.protocol = "art-net";
  // Draw the executor column too, so the offscreen frame matches the window and
  // the faders can be verified without a display. Same bank the window builds.
  gma2port::ExecutorBank bank;
  {
    std::vector<std::string> labels;
    labels.reserve(summary.sequences.size());
    for (const auto& it : summary.sequences)
      labels.push_back(it.name);
    bank.assign_sequences(labels);
  }
  if (bank.size() > 0) {
    // A non-full fader makes the drawn fill proportional, so the image proves the
    // level is rendered rather than the bar merely being present.
    bank.set_fader(0, 0.4);
  }
  session.executors = &bank;
  ui.render(surface, summary, browser, session);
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

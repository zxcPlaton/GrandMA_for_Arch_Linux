#include "gma2port/ui.hpp"
#include <cstdio>
#include <string>

namespace gma2port {

namespace {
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
// Detail strip: three text lines plus padding.
constexpr int kCueDetailHeight = 56;

// Formats a timing value, or "--" when the field is not set.
std::string fmt_time(const std::optional<double>& v) {
  if (!v)
    return "--";
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.2fs", *v);
  return buf;
}
} // namespace

Ui::Rect Ui::command_line(int width, int height) const {
  const int h = t_.command_bar;
  return {0, height - t_.status_bar - h, width, h};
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
  // The scope statement stays visible at all times: this port reads shows and
  // models a programmer, it does not drive output.
  s.text(8, y + (t_.status_bar - 7) / 2, "READ ONLY SHOW DATA  --  NO DMX OUTPUT",
         t_.text_dim, 1);

  std::string stats = std::to_string(browser.cue_count()) + " CUES  " +
                      std::to_string(browser.sequence_count()) + " SEQS  " +
                      std::to_string(show.objects) + " ROOTS";
  if (session.programmer != nullptr && !session.programmer->selection().empty()) {
    stats += "  SEL ";
    const auto& sel = session.programmer->selection();
    stats += std::to_string(sel.size()) + "F";
  }
  if (!browser.filter().empty())
    stats += "  [" + browser.filter() + "]";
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
  const int bottom = height - t_.status_bar - t_.command_bar - t_.gap;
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

  s.fill_rect(x, y, w, kCueDetailHeight, t_.panel_dark);
  s.frame_rect(x, y, w, kCueDetailHeight, t_.panel);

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
  s.fill_rect(x, y, w, h, t_.panel_dark);
  s.frame_rect(x, y, w, h, t_.panel);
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
    s.fill_rect(x + 1, row_y, w - 2, row_h, even ? t_.panel_dark : t_.background);
    const std::string line = it.number + " " + it.name;
    s.text(x + 5, row_y + 4, line, it.active ? t_.accent : t_.text_dim, 1);
    row_y += row_h;
  }
}

void Ui::command_bar(Surface& s, int width, int height, const SessionState& session) const {
  const auto cmd = command_line(width, height);
  s.fill_rect(cmd.x, cmd.y, cmd.w, cmd.h, t_.panel);
  s.fill_rect(cmd.x, cmd.y, cmd.w, 1, t_.accent);

  // Response line: the console prints the last command's result just above the
  // input, and turns it red on failure. Keeping that colour rule means a
  // rejected command cannot be mistaken for a successful one.
  if (session.programmer != nullptr) {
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
    std::snprintf(buf, sizeof buf, "%d  %.1f%%", v.number, v.percent);
    s.text(x + 5, row_y, buf, t_.accent, 1);
    row_y += 12;
  }
}

void Ui::render(Surface& s, const ShowSummary& show, const Browser& browser,
                const SessionState& session) const {
  s.clear(t_.background);
  title_bar(s, show);

  const int w = s.width();
  const int h = s.height();
  const int top = t_.title_bar + t_.gap;
  const int bottom = h - t_.status_bar - t_.command_bar - t_.gap;

  const int left_w = static_cast<int>(w * kLeftPoolFraction);
  const int right_w = static_cast<int>(w * kRightPoolFraction);
  const int viewport_x = left_w + t_.gap;
  const int viewport_w = w - left_w - right_w - 2 * t_.gap;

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
  const int programmer_top =
      (show.presets.empty() && show.fixtures.empty())
          ? top + show_pool_h + t_.gap
          : top + show_pool_h + t_.gap + kPoolBlockH + t_.gap;
  if (!show.presets.empty() || !show.fixtures.empty()) {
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
  }
  programmer_panel(s, t_.gap, programmer_top, left_w - t_.gap,
                   bottom - programmer_top, session);

  // Viewport: the area where the console draws its programme. It uses the
  // window background measured from the real capture (0x1A1A1A, 60.6% of the
  // window), not the input-well black: the well is only for text inputs, and
  // filling half the window with it would contradict the measurement.
  s.fill_rect(viewport_x, top, viewport_w, bottom - top, t_.background);
  s.frame_rect(viewport_x, top, viewport_w, bottom - top, t_.panel);

  cue_browser(s, viewport_x + 8, top + 8, viewport_w - 16, browser);
  cue_detail(s, viewport_x + 8, bottom - kCueDetailHeight - 8, viewport_w - 16, browser);

  pool(s, w - right_w, top, right_w - t_.gap, bottom - top, "SEQUENCES",
       show.sequences);

  command_bar(s, w, h, session);
  status_bar(s, w, h, show, browser, session);
}

} // namespace gma2port

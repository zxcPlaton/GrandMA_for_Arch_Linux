#include "gma2port/ui.hpp"
#include <string>

namespace gma2port {

namespace {
// Panel geometry as fractions of the window, taken from the real onPC layout:
// a narrow title bar, a left pool column, the viewport, a right column, the
// command line across the bottom and a thin status bar.
constexpr double kLeftPoolFraction = 0.22;
constexpr double kRightPoolFraction = 0.20;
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

void Ui::status_bar(Surface& s, int width, int height, const ShowSummary& show) const {
  const int y = height - t_.status_bar;
  s.fill_rect(0, y, width, t_.status_bar, t_.panel_dark);
  s.fill_rect(0, y, width, 1, t_.panel);
  s.text(8, y + (t_.status_bar - 7) / 2, "READ ONLY  --  NATIVE GMA2 PORT",
         t_.text_dim, 1);
  const std::string stats = std::to_string(show.objects) + " ROOTS  " +
                            std::to_string(show.tree_nodes) + " OBJECTS";
  s.text(width - Surface::text_width(stats, 1) - 8, y + (t_.status_bar - 7) / 2, stats,
         t_.text_dim, 1);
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

void Ui::render(Surface& s, const ShowSummary& show) const {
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

  const std::vector<PoolItem> show_items = {
      PoolItem{show.version, show.show_name.empty() ? "NO SHOW" : show.show_name, true},
      PoolItem{std::to_string(show.objects), "OBJECTS", false},
      PoolItem{std::to_string(show.text_fields), "TEXT FIELDS", false}};
  pool(s, t_.gap, top, left_w - t_.gap, bottom - top, "SHOW", show_items);

  // Viewport: the dark well area where the console draws its programme.
  s.fill_rect(viewport_x, top, viewport_w, bottom - top, t_.well);
  s.frame_rect(viewport_x, top, viewport_w, bottom - top, t_.panel);
  s.text_centered(viewport_x, top + 8, viewport_w, "VIEWPORT", t_.text_muted, 1);

  // Viewport lists recovered cues; when a show has none, say so plainly
  // instead of padding the area with unrelated class names.
  int line_y = top + 26;
  if (show.cues.empty()) {
    s.text(viewport_x + 8, line_y, "NO CUES IN THIS SHOW", t_.text_muted, 1);
  } else {
    s.text(viewport_x + 8, line_y, "CUES", t_.accent, 1);
    line_y += 16;
    for (const auto& c : show.cues) {
      if (line_y + 12 > bottom - 6)
        break;
      s.text(viewport_x + 8, line_y, c.number + "  " + c.name, t_.text_dim, 1);
      line_y += 13;
    }
  }

  pool(s, w - right_w, top, right_w - t_.gap, bottom - top, "SEQUENCES",
       show.sequences);

  // Command line, the signature element of the console.
  const auto cmd = command_line(w, h);
  s.fill_rect(cmd.x, cmd.y, cmd.w, cmd.h, t_.panel);
  s.fill_rect(cmd.x, cmd.y, cmd.w, 1, t_.accent);
  s.text(8, cmd.y + (cmd.h - 7) / 2, "CMD", t_.accent, 1);
  s.fill_rect(46, cmd.y + 6, cmd.w - 54, cmd.h - 12, t_.well);
  s.text(52, cmd.y + (cmd.h - 7) / 2, ">", t_.text_dim, 1);

  status_bar(s, w, h, show);
}

} // namespace gma2port

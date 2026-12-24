#include "gma2port/backup.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <system_error>

namespace gma2port {
namespace fs = std::filesystem;
namespace {
constexpr int kRows = 7;

fs::path absolute_path(const std::string& text) {
    std::error_code ec;
    auto p = fs::absolute(fs::path(text), ec);
    return ec ? fs::path(text) : p.lexically_normal();
}

bool show_filename(const fs::path& path) {
    auto name = path.filename().string();
    for (char& ch : name)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return name.ends_with(".show") || name.ends_with(".show.gz") || name.ends_with(".gma2port");
}

std::string fit(std::string s, std::size_t limit, bool tail = false) {
    if (s.size() <= limit)
        return s;
    if (limit <= 3)
        return s.substr(0, limit);
    return tail ? "..." + s.substr(s.size() - limit + 3) : s.substr(0, limit - 3) + "...";
}
}

BackupLayout backup_layout(BackupView view, int width, int height) {
    BackupLayout l;
    if (view == BackupView::Closed)
        return l;
    const int w = std::max(1, std::min(width - 20, 860));
    const int h = std::max(1, std::min(height - 20, 480));
    l.body = {(width - w) / 2, (height - h) / 2, w, h};
    const int x = l.body.x, y = l.body.y;
    const auto button = [&](BackupButton b, int lx, int ly, int bw, int bh, const char* label) {
        l.controls.push_back({b, {x + lx, y + ly, bw, bh}, label});
    };
    button(BackupButton::Close, w - 80, 8, 70, 32, "Close");
    if (view == BackupView::Menu) {
        const int col = (w - 48) / 3;
        button(BackupButton::NewShow, 12, 118, col, 58, "New Show");
        button(BackupButton::LoadShow, 24 + col, 118, col, 58, "Load Show");
        button(BackupButton::SaveShow, 36 + 2 * col, 118, col, 58, "Save Show");
    } else if (view == BackupView::SavePath || view == BackupView::LoadPath) {
        l.path = {x + 12, y + 100, w - 105, 34};
        button(BackupButton::ClearPath, w - 85, 100, 72, 34, "Clear");
        button(BackupButton::UpFolder, 12, 143, 92, 26, "Up folder");
        for (int i = 0; i < kRows; ++i)
            if (180 + (i + 1) * 26 < h - 78)
                l.rows.push_back({x + 12, y + 180 + i * 26, w - 24, 24});
        button(BackupButton::Back, 12, h - 47, 130, 34, "Cancel");
        button(BackupButton::Confirm, w - 166, h - 47, 154, 34,
               view == BackupView::SavePath ? "Save Show" : "Load Show");
    } else {
        button(BackupButton::Back, 12, h - 47, 170, 34, "Cancel");
        button(BackupButton::Confirm, w - 195, h - 47, 183, 34,
               view == BackupView::ConfirmOverwrite ? "Overwrite" : "Do not save");
    }
    return l;
}

void BackupWindow::message(std::string text, bool ok) {
    status_ = std::move(text);
    status_ok_ = ok;
}

void BackupWindow::set_current_path(const std::string& path) {
    current_path_ = path.empty() ? "" : absolute_path(path).string();
}

void BackupWindow::open() {
    view_ = BackupView::Menu;
    message("Choose a show operation. The command line is unchanged.");
    std::fprintf(stderr, "backup: opened\n");
}

void BackupWindow::cancel() {
    switch (view_) {
    case BackupView::Closed: return;
    case BackupView::Menu: view_ = BackupView::Closed; break;
    case BackupView::ConfirmLoad: view_ = BackupView::LoadPath; break;
    case BackupView::ConfirmOverwrite: view_ = BackupView::SavePath; break;
    default: view_ = BackupView::Menu; break;
    }
    message("Cancelled; no show data changed");
}

void BackupWindow::navigate(const fs::path& requested) {
    std::error_code ec;
    auto folder = absolute_path(requested.string());
    if (!fs::is_directory(folder, ec) || ec) {
        message("Cannot open folder: " + folder.string(), false);
        return;
    }
    std::vector<Entry> entries;
    fs::directory_iterator it(folder, ec), end;
    while (!ec && it != end) {
        const auto candidate = it->path();
        std::error_code type_error;
        const bool dir = it->is_directory(type_error);
        if (!type_error && (dir || (it->is_regular_file(type_error) && show_filename(candidate))))
            entries.push_back({candidate, dir});
        it.increment(ec);
    }
    if (ec) {
        message("Cannot list folder: " + folder.string() + " (" + ec.message() + ")", false);
        return;
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.directory != b.directory)
            return a.directory;
        return a.path.filename() < b.path.filename();
    });
    directory_ = folder;
    entries_ = std::move(entries);
    offset_ = 0;
    if (view_ == BackupView::SavePath)
        path_.set_text((folder / "Untitled.show").string());
    else
        path_.set_text(folder.string() + "/");
    replace_path_ = true;
    message("Select a folder or show, or type the complete path.");
}

void BackupWindow::begin_path(BackupView mode) {
    view_ = mode;
    const auto existing = fs::path(current_path_);
    std::error_code ec;
    auto cwd = fs::current_path(ec);
    if (ec)
        cwd = "/";
    const fs::path folder = current_path_.empty() ? cwd : existing.parent_path();
    navigate(folder);
    if (mode == BackupView::SavePath && !current_path_.empty())
        path_.set_text(current_path_);
    replace_path_ = true;
}

void BackupWindow::select_path() { replace_path_ = true; }
void BackupWindow::insert(const std::string& text) {
    if (!editing()) return;
    if (replace_path_) path_.clear();
    replace_path_ = false;
    path_.insert(text);
}
void BackupWindow::backspace() {
    if (replace_path_) path_.clear();
    else path_.backspace();
    replace_path_ = false;
}
void BackupWindow::delete_forward() {
    if (replace_path_) path_.clear();
    else path_.delete_forward();
    replace_path_ = false;
}
void BackupWindow::move_left() { replace_path_ = false; path_.move_left(); }
void BackupWindow::move_right() { replace_path_ = false; path_.move_right(); }
void BackupWindow::move_home() { replace_path_ = false; path_.move_home(); }
void BackupWindow::move_end() { replace_path_ = false; path_.move_end(); }

void BackupWindow::scroll(int delta) {
    if (!editing()) return;
    const std::size_t last = entries_.size() > 0 ? entries_.size() - 1 : 0;
    if (delta < 0 && offset_ > 0)
        --offset_;
    else if (delta > 0 && offset_ < last)
        ++offset_;
}

void BackupWindow::execute(BackupView action, Console& console, Programmer& programmer) {
    if (action == BackupView::ConfirmNew) {
        console.new_show(programmer);
        current_path_.clear();
        view_ = BackupView::Menu;
        message("Created new independent show (not yet saved)");
        std::fprintf(stderr, "backup: new ok=1\n");
        return;
    }
    const bool load = action == BackupView::ConfirmLoad;
    Command command;
    command.kind = load ? CommandKind::Load : CommandKind::Save;
    command.path = pending_path_;
    const auto result = console.apply(command, programmer);
    std::fprintf(stderr, "backup: %s ok=%d %s\n", load ? "load" : "save",
                 result.ok ? 1 : 0, result.message.c_str());
    message(result.message, result.ok);
    if (result.ok) {
        set_current_path(pending_path_);
        view_ = BackupView::Menu;
    } else {
        view_ = load ? BackupView::LoadPath : BackupView::SavePath;
    }
}

void BackupWindow::submit(Console& console, Programmer& programmer) {
    if (editing()) {
        if (path_.empty()) {
            message("Enter a show file path first", false);
            return;
        }
        auto requested = fs::path(path_.text());
        if (requested.is_relative() && !directory_.empty())
            requested = directory_ / requested;
        const auto full = absolute_path(requested.string());
        std::error_code ec;
        const bool directory = fs::is_directory(full, ec);
        if (directory && !ec) {
            navigate(full);
            return;
        }
        pending_path_ = full.string();
        if (view_ == BackupView::LoadPath) {
            ec.clear();
            if (!fs::is_regular_file(full, ec) || ec) {
                message("Load: no readable show file at " + pending_path_, false);
                return;
            }
            view_ = BackupView::ConfirmLoad;
        } else {
            ec.clear();
            const auto st = fs::symlink_status(full, ec);
            if (ec && ec != std::errc::no_such_file_or_directory) {
                message("Save: cannot inspect target: " + ec.message(), false);
                return;
            }
            if (fs::exists(st)) {
                if (!fs::is_regular_file(st)) {
                    message("Save: target exists and is not a regular file", false);
                    return;
                }
                view_ = BackupView::ConfirmOverwrite;
            } else {
                execute(BackupView::ConfirmOverwrite, console, programmer);
            }
        }
        return;
    }
    // A destructive confirmation must be clicked explicitly. Enter cannot
    // accidentally discard an active show or overwrite an existing file.
}

void BackupWindow::activate(BackupButton button, Console& console, Programmer& programmer) {
    switch (button) {
    case BackupButton::NewShow: view_ = BackupView::ConfirmNew; break;
    case BackupButton::LoadShow: begin_path(BackupView::LoadPath); break;
    case BackupButton::SaveShow: begin_path(BackupView::SavePath); break;
    case BackupButton::Close: view_ = BackupView::Closed; break;
    case BackupButton::Back: cancel(); break;
    case BackupButton::UpFolder: navigate(directory_.parent_path()); break;
    case BackupButton::ClearPath: path_.clear(); replace_path_ = false; break;
    case BackupButton::Confirm:
        if (editing()) submit(console, programmer);
        else if (view_ == BackupView::ConfirmNew || view_ == BackupView::ConfirmLoad ||
                 view_ == BackupView::ConfirmOverwrite)
            execute(view_, console, programmer);
        break;
    }
}

void BackupWindow::click(int width, int height, int x, int y, Console& console, Programmer& programmer) {
    const auto layout = backup_layout(view_, width, height);
    for (const auto& control : layout.controls)
        if (control.rect.contains(x, y)) {
            activate(control.button, console, programmer);
            return;
        }
    if (!editing()) return;
    if (layout.path.contains(x, y)) {
        select_path();
        return;
    }
    for (std::size_t i = 0; i < layout.rows.size(); ++i)
        if (layout.rows[i].contains(x, y) && offset_ + i < entries_.size()) {
            const auto entry = entries_[offset_ + i]; // navigate replaces entries_
            if (entry.directory)
                navigate(entry.path);
            else {
                path_.set_text(entry.path.string());
                replace_path_ = true;
                message("Selected " + entry.path.filename().string());
            }
            return;
        }
}

void BackupWindow::draw(Surface& s, const Theme& t) const {
    if (!visible()) return;
    const auto l = backup_layout(view_, s.width(), s.height());
    const auto& r = l.body;
    const auto chars = static_cast<std::size_t>(std::max(12, (r.w - 24) / 8));
    s.blend_rect(0, 0, s.width(), s.height(), 0, 145);
    s.fill_rect(r.x, r.y, r.w, r.h, t.panel_dark);
    s.frame_rect(r.x, r.y, r.w, r.h, t.accent);
    s.fill_rect(r.x + 1, r.y + 1, r.w - 2, 45, t.title_blue);
    s.stroke_text_line(r.x + 12, r.y + 12, "Backup", t.title_blue_text, 18);
    s.stroke_text_line(r.x + 12, r.y + 54,
                       fit("Current Show: " + (current_path_.empty() ? std::string("Untitled (unsaved)") : current_path_), chars),
                       t.text, 12);
    if (view_ == BackupView::Menu) {
        s.stroke_text_line(r.x + 12, r.y + 82, "Independent show management", t.text_dim, 10);
        s.stroke_text_line(r.x + 12, r.y + 202, "New show: starts without any vendor file.", t.text, 11);
        s.stroke_text_line(r.x + 12, r.y + 224, "Save .show for editable native-port data; existing .show.gz edit is limited.", t.text, 11);
    } else if (editing()) {
        s.stroke_text_line(r.x + 12, r.y + 80, view_ == BackupView::SavePath ?
                           "Save Show - file path (.show recommended)" : "Load Show - file path", t.accent, 11);
        s.fill_rect(l.path.x, l.path.y, l.path.w, l.path.h, t.well);
        s.frame_rect(l.path.x, l.path.y, l.path.w, l.path.h, t.accent);
        s.stroke_text_line(l.path.x + 5, l.path.y + 8,
                           fit(path_.text(), static_cast<std::size_t>(std::max(8, l.path.w / 8)), true),
                           t.text, 12);
        s.stroke_text_line(r.x + 114, r.y + 150,
                           fit(directory_.string(), static_cast<std::size_t>(std::max(8, (r.w - 130) / 8)), true),
                           t.text_dim, 10);
        for (std::size_t i = 0; i < l.rows.size() && offset_ + i < entries_.size(); ++i) {
            const auto& entry = entries_[offset_ + i];
            const auto& row = l.rows[i];
            s.fill_rect(row.x, row.y, row.w, row.h, t.well);
            s.frame_rect(row.x, row.y, row.w, row.h, t.frame);
            const std::string name = (entry.directory ? "[DIR] " : "[SHOW] ") + entry.path.filename().string();
            s.stroke_text_line(row.x + 5, row.y + 5, fit(name, chars), t.text, 11);
        }
    } else {
        const bool overwrite = view_ == BackupView::ConfirmOverwrite;
        const std::string instruction = overwrite ?
            "The selected file already exists. Overwrite it?" :
            "The current show will be replaced. Unsaved changes will be lost.";
        s.stroke_text_line(r.x + 12, r.y + 118, fit(instruction, chars), t.warn, 12);
        if (view_ != BackupView::ConfirmNew)
            s.stroke_text_line(r.x + 12, r.y + 146, fit(pending_path_, chars, true), t.text, 12);
        if (!overwrite)
            s.stroke_text_line(r.x + 12, r.y + 176, "Cancel if you want to save the current show first.", t.text_dim, 11);
    }
    for (const auto& control : l.controls) {
        const auto& c = control.rect;
        s.fill_rect(c.x, c.y, c.w, c.h, t.panel);
        s.frame_rect(c.x, c.y, c.w, c.h, t.accent_dark);
        s.stroke_text_line(c.x + 6, c.y + (c.h - 12) / 2, control.label, t.text, 12);
    }
    s.stroke_text_line(r.x + 12, r.y + r.h - 72, fit(status_, chars), status_ok_ ? t.text : t.warn, 11);
}
} // namespace gma2port

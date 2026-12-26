#pragma once

#include "gma2port/command_line.hpp"
#include "gma2port/console.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {

// A minimal independent Backup workflow. The controls are not claimed to
// reproduce the native onPC Backup configuration or its proprietary writer.
enum class BackupView { Closed, Menu, SavePath, LoadPath, ConfirmNew, ConfirmLoad, ConfirmOverwrite, ConfirmNewOverwrite };
enum class BackupButton { NewShow, LoadShow, SaveShow, Close, Back, Confirm, UpFolder, ClearPath, Internal, CheckAll, ClearData, ClearProfiles, SaveAs, Setup };
enum class BackupNavigation { Setup };
struct BackupControl { BackupButton button; Rect rect; const char* label; };
struct BackupLayout {
    Rect body, path;
    bool reference_menu=false;
    Rect title, drive_label, space_meter, options_title, server_label, autosave_label, status;
    std::vector<std::pair<Rect,const char*>> unavailable_settings;
    std::vector<BackupControl> controls;
    std::vector<Rect> rows;
};
[[nodiscard]] BackupLayout backup_layout(BackupView view, int width, int height, const Theme& theme=Theme{});

class BackupWindow {
public:
    void open();
    std::optional<BackupNavigation> take_navigation() {
        auto r=navigation_;navigation_.reset();return r;
    }
    void cancel();
    void set_current_path(const std::string& path);
    [[nodiscard]] const std::string& current_path() const { return current_path_; }
    [[nodiscard]] bool visible() const { return view_ != BackupView::Closed; }
    [[nodiscard]] BackupView view() const { return view_; }
    [[nodiscard]] const std::string& status() const { return status_; }
    [[nodiscard]] bool status_ok() const { return status_ok_; }
    [[nodiscard]] const CommandLine& path() const { return path_; }
    [[nodiscard]] const std::filesystem::path& directory() const { return directory_; }
    [[nodiscard]] bool editing() const { return view_ == BackupView::SavePath || view_ == BackupView::LoadPath || view_ == BackupView::ConfirmNew; }
    [[nodiscard]] bool clears_data() const { return clear_data_; }
    [[nodiscard]] bool clears_profiles() const { return clear_profiles_; }
    // Set only after the new named show was saved AND loaded.
    std::optional<bool> take_new_profile_policy() { auto r=new_profile_policy_; new_profile_policy_.reset(); return r; }
    void profile_write_failed() { message("Show saved; its view profile could not be saved",false); }
    std::optional<std::string> take_saved_path() { auto result=std::move(saved_path_);saved_path_.reset();return result; }
    void select_path(); // typing replaces the current string after a field click
    void insert(const std::string& text);
    void backspace();
    void delete_forward();
    void move_left();
    void move_right();
    void move_home();
    void move_end();
    void scroll(int delta);
    void submit(Console& console, Programmer& programmer);
    void click(int width,int height,int x,int y,Console& console,Programmer& programmer,const Theme& theme=Theme{});
    void draw(Surface& surface, const Theme& theme) const;
private:
    struct Entry { std::filesystem::path path; bool directory = false; };
    BackupView view_ = BackupView::Closed;
    std::string current_path_, status_, pending_path_;
    bool status_ok_ = true, replace_path_ = false;
    CommandLine path_;
    bool clear_data_ = true, clear_profiles_ = false;
    std::optional<bool> new_profile_policy_;
    std::optional<BackupNavigation> navigation_;
    std::optional<std::string> saved_path_;
    std::filesystem::path directory_;
    std::vector<Entry> entries_;
    std::size_t offset_ = 0;
    void message(std::string text, bool ok = true);
    void navigate(const std::filesystem::path& directory);
    void begin_path(BackupView mode,bool save_as=false);
    void begin_new();
    void prepare_new(Console&, Programmer&);
    void execute(BackupView action, Console& console, Programmer& programmer);
    void activate(BackupButton button, Console& console, Programmer& programmer);
};

} // namespace gma2port

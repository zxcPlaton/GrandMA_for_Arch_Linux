#include "gma2port/backup.hpp"
#include "gma2port/command_dialog.hpp"
#include "gma2port/show_summary.hpp"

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

BackupLayout backup_layout(BackupView view,int width,int height,const Theme& theme) {
    BackupLayout l;
    if (view == BackupView::Closed)
        return l;
    const auto host=command_dialog_rect(width,height,theme);
    if(view==BackupView::Menu&&!host.empty()) {
        l.reference_menu=true;l.body=host;
        const auto at=[&](int x,int y,int w,int h){return dialog_relative(host,x,y,w,h,1114,669);};
        const auto button=[&](BackupButton b,int x,int y,int w,int h,const char* label) {
            l.controls.push_back({b,at(x,y,w,h),label});
        };
        const auto disabled=[&](int x,int y,int w,int h,const char* label) {
            l.unavailable_settings.push_back({at(x,y,w,h),label});
        };
        l.title=at(1,1,685,50);
        disabled(689,1,109,50,"Tools");
        button(BackupButton::Setup,800,1,111,50,"Setup");
        disabled(913,1,97,50,"Change Screen");
        button(BackupButton::Close,1012,1,100,50,"X");
        button(BackupButton::Internal,1,53,366,56,"Internal");
        disabled(370,53,368,56,"Demoshows");
        disabled(741,53,371,56,"Templates");
        l.drive_label=at(7,113,1099,36);
        l.space_meter=at(7,153,1100,42);
        l.status=at(8,199,1098,20);
        button(BackupButton::NewShow,33,223,340,56,"New Show");
        button(BackupButton::LoadShow,388,223,339,56,"Load Show");
        disabled(741,223,340,56,"Partial Show Read\nInitialize");
        button(BackupButton::SaveShow,33,312,340,55,"Save Show");
        button(BackupButton::SaveAs,388,312,339,55,"Save Show as");
        disabled(741,312,340,55,"Partial Show Read\n(first initialize)");
        disabled(33,400,340,55,"Delete Show(s)");
        disabled(388,400,339,55,"Ascii Show Read");
        disabled(741,400,340,55,"Save as grandMA3");
        l.options_title=at(1,486,1111,51);
        l.server_label=at(10,556,320,31);
        l.autosave_label=at(747,556,320,31);
        disabled(8,594,152,50,"Setup Server");
        disabled(748,594,152,50,"Unavailable");
        return l;
    }
    const int w = std::max(1, std::min(width - 20, view == BackupView::ConfirmNew ? 418 : 860));
    const int h = std::max(1, std::min(height - 20, view == BackupView::ConfirmNew ? 378 : 480));
    l.body = {(width - w) / 2, (height - h) / 2, w, h};
    const int x = l.body.x, y = l.body.y;
    const auto button = [&](BackupButton b, int lx, int ly, int bw, int bh, const char* label) {
        l.controls.push_back({b, {x + lx, y + ly, bw, bh}, label});
    };
    if (view == BackupView::ConfirmNew) {
        // Proportions and control order from the 3.9 guide, chapter 1, screenshot.
        // Unsupported configuration sections must never pretend to clear anything.
        const int half=(w-24)/2, bh=std::max(20,(h-162)/4-5);
        const int row0=96, dy=bh+5;
        button(BackupButton::Close,w-56,1,55,34,"X");
        l.path={x+100,y+52,w-112,36};
        button(BackupButton::ClearData,10,row0,half,bh,"Clear Show Data");
        button(BackupButton::ClearProfiles,10,row0+3*dy,half,bh,"Clear User Profiles");
        const auto unavailable=[&](int col,int row,const char* label){
            l.unavailable_settings.push_back({{x+10+col*(half+4),y+row0+row*dy,half,bh},label});
        };
        unavailable(1,0,"Clear Time Config"); unavailable(0,1,"Clear Global Settings");
        unavailable(1,1,"Clear Local Settings"); unavailable(0,2,"Clear Network Protocols");
        unavailable(1,2,"Clear Network Config");
        button(BackupButton::CheckAll,w-252,h-49,117,39,"Check All");
        button(BackupButton::Confirm,w-130,h-49,119,39,"Please");
        return l;
    }
    button(BackupButton::Close, w - 80, 8, 70, 32, "Close");
    if (view == BackupView::Menu) {
        button(BackupButton::Internal,12,78,105,30,"Internal");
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
               (view == BackupView::ConfirmOverwrite || view == BackupView::ConfirmNewOverwrite) ? "Overwrite" : "Do not save");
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
    navigation_.reset();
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
    case BackupView::ConfirmNewOverwrite: view_ = BackupView::ConfirmNew; break;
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

void BackupWindow::begin_path(BackupView mode,bool save_as) {
    view_ = mode;
    const auto existing = fs::path(current_path_);
    std::error_code ec;
    auto cwd = fs::current_path(ec);
    if (ec)
        cwd = "/";
    const fs::path folder = current_path_.empty() ? cwd : existing.parent_path();
    navigate(folder);
    if (mode == BackupView::SavePath && !save_as && !current_path_.empty())
        path_.set_text(current_path_);
    replace_path_ = true;
}

void BackupWindow::begin_new() {
    std::error_code ec;
    directory_=current_path_.empty()?fs::current_path(ec):fs::path(current_path_).parent_path();
    if(ec||directory_.empty()){message("Cannot locate internal show directory",false);return;}
    if(current_path_.empty() && fs::is_directory(directory_/"shows",ec))directory_/="shows";
    view_=BackupView::ConfirmNew;
    clear_data_=true;clear_profiles_=false;
    path_.set_text("Untitled");replace_path_=true;
    message("Grey settings are not stored by the native desk.");
}
void BackupWindow::prepare_new(Console& console, Programmer& programmer) {
    std::string name=path_.text();
    const auto l=name.find_first_not_of(' '), r=name.find_last_not_of(' ');
    if(l==std::string::npos){message("Enter a show name",false);return;}
    name=name.substr(l,r-l+1);
    if(name.size()>128||name.front()=='.'||name.find_first_of("/\\")!=std::string::npos ||
       std::any_of(name.begin(),name.end(),[](unsigned char ch){return ch<32||ch==127;})){
        message("Use a file name, not a path (maximum 128 bytes)",false);return;
    }
    std::string lower=name;
    for(char& c:lower)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if(lower.ends_with(".show.gz")){message("New Show creates an independent .show only",false);return;}
    if(!lower.ends_with(".show"))name+=".show";
    if(!clear_data_ && !console.source_show().empty()){
        message("Cannot clone all original show data; use Clear Show Data or cancel",false);return;
    }
    pending_path_=(directory_/name).string();
    std::error_code ec;
    auto st=fs::symlink_status(pending_path_,ec);
    if(ec&&ec!=std::errc::no_such_file_or_directory){message("Cannot inspect target: "+ec.message(),false);return;}
    if(fs::exists(st)){
        if(!fs::is_regular_file(st)||!is_port_show(pending_path_)){
            message("An unrelated file already uses this name; choose another",false);return;
        }
        view_=BackupView::ConfirmNewOverwrite;
        message("Choose Cancel to change the name; Overwrite replaces this show.");
        return;
    }
    execute(BackupView::ConfirmNew,console,programmer);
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
    if (view_ != BackupView::SavePath && view_ != BackupView::LoadPath) return;
    const std::size_t last = entries_.size() > 0 ? entries_.size() - 1 : 0;
    if (delta < 0 && offset_ > 0)
        --offset_;
    else if (delta > 0 && offset_ < last)
        ++offset_;
}

void BackupWindow::execute(BackupView action, Console& console, Programmer& programmer) {
    if (action == BackupView::ConfirmNew || action == BackupView::ConfirmNewOverwrite) {
        // Make/validate the new file BEFORE touching the current desk. No output
        // sink is attached to the empty staging console.
        Console blank;
        Programmer empty;
        ExecutorBank bank;
        bank.new_show();blank.set_executors(&bank);
        Command store;store.kind=CommandKind::Save;store.path=pending_path_;
        auto saved=clear_data_?blank.apply(store,empty):console.apply(store,programmer);
        if(!saved.ok){view_=BackupView::ConfirmNew;message(saved.message,false);return;}
        Command open;open.kind=CommandKind::Load;open.path=pending_path_;
        const auto loaded=console.apply(open,programmer);
        if(!loaded.ok){view_=BackupView::ConfirmNew;message(loaded.message,false);return;}
        set_current_path(pending_path_);view_=BackupView::Menu;
        new_profile_policy_=clear_profiles_;
        message("Created "+fs::path(pending_path_).filename().string());
        std::fprintf(stderr,"backup: new ok=1 data-clear=%d profiles-clear=%d\n",clear_data_?1:0,clear_profiles_?1:0);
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
        if(!load)saved_path_=pending_path_;
        set_current_path(pending_path_);
        view_ = BackupView::Menu;
    } else {
        view_ = load ? BackupView::LoadPath : BackupView::SavePath;
    }
}

void BackupWindow::submit(Console& console, Programmer& programmer) {
    if(view_==BackupView::ConfirmNew){message("Click Please to create this show");return;}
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
    case BackupButton::NewShow: begin_new(); break;
    case BackupButton::Internal: message("Internal show storage selected"); break;
    case BackupButton::ClearData: clear_data_=!clear_data_; break;
    case BackupButton::ClearProfiles: clear_profiles_=!clear_profiles_; break;
    case BackupButton::CheckAll: clear_data_=true;clear_profiles_=true;message("All supported areas selected");break;
    case BackupButton::LoadShow: begin_path(BackupView::LoadPath); break;
    case BackupButton::SaveShow: begin_path(BackupView::SavePath); break;
    case BackupButton::SaveAs: begin_path(BackupView::SavePath,true); break;
    case BackupButton::Setup:
        navigation_=BackupNavigation::Setup;view_=BackupView::Closed;break;
    case BackupButton::Close: if(view_==BackupView::ConfirmNew){cancel();}else view_=BackupView::Closed; break;
    case BackupButton::Back: cancel(); break;
    case BackupButton::UpFolder: navigate(directory_.parent_path()); break;
    case BackupButton::ClearPath: path_.clear(); replace_path_ = false; break;
    case BackupButton::Confirm:
        if(view_==BackupView::ConfirmNew)prepare_new(console,programmer);
        else if (editing()) submit(console, programmer);
        else if (view_ == BackupView::ConfirmNewOverwrite || view_ == BackupView::ConfirmLoad ||
                 view_ == BackupView::ConfirmOverwrite)
            execute(view_, console, programmer);
        break;
    }
}

void BackupWindow::click(int width,int height,int x,int y,Console& console,Programmer& programmer,const Theme& theme) {
    const auto layout=backup_layout(view_,width,height,theme);
    for (const auto& control : layout.controls)
        if (control.rect.contains(x, y)) {
            activate(control.button, console, programmer);
            return;
        }
    for(const auto& [r,label]:layout.unavailable_settings)if(r.contains(x,y)){
        std::string name(label);
        std::replace(name.begin(),name.end(),'\n',' ');
        message(name+(layout.reference_menu?": not implemented by this desk":": not stored by this desk"),false);return;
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
    const auto l=backup_layout(view_,s.width(),s.height(),t);
    const auto& r=l.body;
    if(l.reference_menu) {
        // This is the actual Command workspace panel, NOT a global dimmer
        // over other controls. It preserves encoder/physical-key pixels.
        s.fill_rect(r.x,r.y,r.w,r.h,t.background);
        s.rounded_frame(r.x,r.y,r.w,r.h,4,t.accent_dark);
        const std::string show=current_path_.empty()?"Untitled (unsaved)":fs::path(current_path_).filename().string();
        dialog_tile(s,l.title,"Backup - Current Show: "+show+"\ngma2-port - Independent storage",t,true,true,false,true);
        dialog_label(s,l.drive_label,"Internal drive",t.text_dim,std::max(8,l.drive_label.h/2));
        // Real filesystem capacity, not the original screenshot's green
        // bar transplanted as a made-up value.
        const auto bar=l.space_meter;
        s.rounded_rect(bar.x,bar.y,bar.w,bar.h,4,t.well);
        s.rounded_frame(bar.x,bar.y,bar.w,bar.h,4,t.accent_dark);
        std::error_code ec;
        const auto dir=current_path_.empty()?fs::current_path(ec):fs::path(current_path_).parent_path();
        const auto space=ec?fs::space_info{}:fs::space(dir,ec);
        if(!ec&&space.capacity>0) {
            const int inner=std::max(0,bar.w-8);
            const double free=std::clamp(static_cast<double>(space.available)/static_cast<double>(space.capacity),0.,1.);
            const int filled=static_cast<int>(inner*free);
            s.rounded_rect(bar.x+4,bar.y+4,filled,std::max(0,bar.h-8),3,0x24A700);
            dialog_label(s,bar,std::to_string(static_cast<int>(free*100))+"% available",t.text,std::max(8,bar.h/3));
        }else dialog_label(s,bar,"Storage capacity unavailable",t.text_dim,std::max(8,bar.h/3));
        dialog_label(s,l.status,status_,status_ok_?t.text_dim:t.warn,std::max(7,l.status.h*3/4),true);
        dialog_tile(s,l.options_title,"Backup Options",t,true,true);
        dialog_label(s,l.server_label,"Server Backup:",t.text,std::max(8,l.server_label.h/2),true);
        dialog_label(s,l.autosave_label,"Auto Save:",t.text,std::max(8,l.autosave_label.h/2),true);
        for(const auto& item:l.controls) {
            if(item.button==BackupButton::Close){dialog_close_tile(s,item.rect,t);continue;}
            if(item.button==BackupButton::Internal) {
                const Rect q=item.rect;
                s.rounded_rect(q.x,q.y,q.w,q.h,3,t.background);
                s.rounded_frame(q.x,q.y,q.w,q.h,3,t.accent_dark);
                dialog_label(s,q,item.label,t.accent,std::max(8,q.h/3));
                continue;
            }
            dialog_tile(s,item.rect,item.label,t);
        }
        for(const auto& [q,title]:l.unavailable_settings) dialog_tile(s,q,title,t,false);
        return;
    }
    if(view_==BackupView::ConfirmNew){
        const auto ink=t.accent;
        s.blend_rect(0,0,s.width(),s.height(),0,145);
        s.fill_rect(r.x,r.y,r.w,r.h,t.panel_dark);s.frame_rect(r.x,r.y,r.w,r.h,ink);
        s.fill_rect(r.x+1,r.y+1,r.w-58,34,t.title_blue);
        s.stroke_text_line(r.x+r.w/3,r.y+10,"New Show",t.title_blue_text,14);
        s.stroke_text_line(r.x+12,r.y+60,"Show Name",t.text_dim,11);
        s.fill_rect(l.path.x,l.path.y,l.path.w,l.path.h,0x0d370b);
        s.frame_rect(l.path.x,l.path.y,l.path.w,l.path.h,ink);
        s.stroke_text_line(l.path.x+5,l.path.y+11,fit(path_.text(),static_cast<std::size_t>(std::max(4,l.path.w/8)),true),t.text,12);
        for(const auto& [q,title]:l.unavailable_settings){
            s.fill_rect(q.x,q.y,q.w,q.h,t.well);s.frame_rect(q.x,q.y,q.w,q.h,t.frame);
            s.stroke_text_line(q.x+5,q.y+q.h/2-5,title,t.text_dim,10);
            s.stroke_text_line(q.x+q.w-26,q.y+q.h/2-5,"n/a",t.text_dim,9);
        }
        for(const auto& control:l.controls){
            const auto& q=control.rect;
            const bool option=control.button==BackupButton::ClearData||control.button==BackupButton::ClearProfiles;
            const bool checked=(control.button==BackupButton::ClearData?clear_data_:clear_profiles_);
            s.fill_rect(q.x,q.y,q.w,q.h,option&&checked?0x392802:t.well);s.frame_rect(q.x,q.y,q.w,q.h,ink);
            s.stroke_text_line(q.x+7,q.y+q.h/2-6,control.label,t.text,12);
            if(option){s.frame_rect(q.x+q.w-25,q.y+q.h/2-10,19,19,ink);
                if(checked)s.stroke_text_line(q.x+q.w-22,q.y+q.h/2-7,"X",ink,14);}
        }
        // Keep feedback separate from choices and the bottom action buttons.
        s.stroke_text_line(r.x+12,r.y+r.h-64,fit(status_,47),status_ok_?t.text_dim:t.warn,10);
        return;
    }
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
        s.stroke_text_line(r.x + 125, r.y + 86, "Independent show storage", t.text_dim, 10);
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
        const bool overwrite = view_ == BackupView::ConfirmOverwrite || view_==BackupView::ConfirmNewOverwrite;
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

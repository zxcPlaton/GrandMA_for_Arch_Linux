#include "gma2port/backup.hpp"
#include "gma2port/console_panel.hpp"
#include "gma2port/command_dialog.hpp"
#include "gma2port/basic_window_menu.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>

using namespace gma2port;
namespace fs = std::filesystem;
struct TempDir {
    fs::path path;
    TempDir() { char p[] = "/tmp/gma2-backup-test-XXXXXX"; const auto* d = ::mkdtemp(p); assert(d); path = d; }
    ~TempDir() { std::error_code e; fs::remove_all(path, e); }
};

int main() {
    TempDir tmp;
    Console c;
    Programmer p;
    ExecutorBank bank;
    bank.new_show();
    c.set_executors(&bank);
    auto run = [&](const std::string& line) {
        const auto cmd = parse_command(line);
        const auto pr = p.apply(cmd);
        const auto cr = c.apply(cmd,p);
        assert(cr.message.empty() ? pr.ok : cr.ok);
    };
    run("Patch Fixture 1 At Universe 1 Address 11");
    run("Fixture 1 At 50");
    run("Store Cue 1");
    run("Store Group 1");

    BackupWindow b;
    Theme theme;theme.set_reference_chrome(true);
    auto click = [&](BackupButton which) {
        const auto layout = backup_layout(b.view(),1280,800,theme);
        for (const auto& k : layout.controls)
            if (k.button == which) {
                b.click(1280,800,k.rect.x+k.rect.w/2,k.rect.y+k.rect.h/2,c,p,theme);
                return;
            }
        assert(false && "button not available");
    };
    auto set_path = [&](const fs::path& path) {
        b.select_path();
        b.insert(path.string());
    };
    b.open();
    assert(b.view() == BackupView::Menu);
    // Compare the actual measured client-space bands and keep both the
    // underlying right-hand panel and physical executor keys unchanged.
    {
        const auto rect=command_dialog_rect(1920,1111,theme);
        assert(rect.x==0&&rect.y==326&&rect.w==1114&&rect.h==669);
        const auto layout=backup_layout(b.view(),1920,1111,theme);
        assert(layout.reference_menu&&layout.body.y==326);
        Surface s(1920,1111);
        s.clear(0x123456);b.draw(s,theme);
        assert(s.at(10,100)==0x123456&&s.at(1200,700)==0x123456&&s.at(300,1015)==0x123456);
        assert(s.at(12,340)!=0x123456);
        for(const auto& item:layout.controls) {
            assert(!item.rect.empty()&&rect.contains(item.rect.x,item.rect.y));
            assert(rect.contains(item.rect.x+item.rect.w-1,item.rect.y+item.rect.h-1));
        }
        for(const auto& [q,label]:layout.unavailable_settings) {
            assert(!q.empty());
            const auto old_rev=c.load_revision();
            b.click(1920,1111,q.x+q.w/2,q.y+q.h/2,c,p,theme);
            assert(b.view()==BackupView::Menu&&!b.status_ok()&&c.load_revision()==old_rev);
        }
        theme.set_workspace_screen(4);
        const auto unmeasured=backup_layout(b.view(),1350,793,theme);
        assert(!unmeasured.reference_menu&&command_dialog_rect(1350,793,theme).empty());
        const auto menu=basic_window_menu_layout({0,0,1267,793});
        assert(menu.box.x==284&&menu.box.y==210&&menu.box.w==699&&menu.box.h==373);
        for(std::size_t i=0;i<basic_window_items(BasicWindowTab::Sheets).size();++i) {
            const auto q=menu.items[i];
            assert(basic_window_item_at(menu,BasicWindowTab::Sheets,q.x+q.w/2,q.y+q.h/2)==static_cast<int>(i));
        }
        theme.set_workspace_screen(1);
        click(BackupButton::Setup);
        assert(!b.visible()&&b.take_navigation()==BackupNavigation::Setup&&!b.take_navigation());
        b.open();
    }
    click(BackupButton::SaveShow);
    const auto saved = tmp.path / "show with spaces.show";
    set_path(saved);
    click(BackupButton::Confirm);
    assert(b.status_ok() && b.view() == BackupView::Menu);
    assert(fs::is_regular_file(saved) && b.current_path() == saved.string());
    const auto old_rev = c.load_revision();

    click(BackupButton::SaveAs);
    assert(b.view()==BackupView::SavePath&&fs::path(b.path().text()).filename()=="Untitled.show");
    click(BackupButton::Back);
    // Existing target requires the separate overwrite confirmation, and cancel preserves it.
    click(BackupButton::SaveShow);
    set_path(saved);
    click(BackupButton::Confirm);
    assert(b.view() == BackupView::ConfirmOverwrite);
    b.submit(c,p);
    assert(b.view() == BackupView::ConfirmOverwrite); // Enter cannot confirm
    click(BackupButton::Back);
    assert(b.view() == BackupView::SavePath);
    click(BackupButton::Back);
    assert(b.view() == BackupView::Menu);

    click(BackupButton::Internal);
    click(BackupButton::NewShow);
    assert(b.view() == BackupView::ConfirmNew && c.cues().size() == 1);
    assert(b.clears_data() && !b.clears_profiles());
    click(BackupButton::Close);
    assert(b.view()==BackupView::Menu && c.cues().size() == 1 && c.load_revision() == old_rev);
    click(BackupButton::NewShow);
    // Name is a leaf in the chosen Internal folder; validation/collision
    // must not change either the current desk or unrelated files.
    set_path("../escape");click(BackupButton::Confirm);
    assert(!b.status_ok() && c.cues().size()==1);
    set_path("show with spaces");click(BackupButton::Confirm);
    assert(b.view()==BackupView::ConfirmNewOverwrite && c.cues().size()==1);
    b.submit(c,p);
    assert(b.view()==BackupView::ConfirmNewOverwrite);
    click(BackupButton::Back);
    set_path("Quick Start Guide 1");
    click(BackupButton::CheckAll);
    assert(b.clears_data() && b.clears_profiles());
    click(BackupButton::Confirm);
    assert(c.cues().empty() && c.patch().size() == 0 && p.groups().empty());
    assert(c.load_revision()==old_rev+1 && b.current_path()==(tmp.path/"Quick Start Guide 1.show").string());
    assert(fs::is_regular_file(b.current_path()) && b.take_new_profile_policy()==true);
    c.tick(0,false);
    assert(c.dmx_frame(1)[10] == 0 && bank.size() == ExecutorBank::kPhysicalPageSize && bank.sequence_of(0)==0 &&
           bank.addressing()==ExecutorAddressing::Physical);

    // Independent authoring cannot silently create a proprietary native container.
    click(BackupButton::SaveShow);
    const auto native = tmp.path / "unsupported.show.gz";
    set_path(native);
    click(BackupButton::Confirm);
    assert(!b.status_ok() && b.view() == BackupView::SavePath && !fs::exists(native));
    click(BackupButton::Back);

    // Invalid Load stays in its path view. Existing malformed file must not
    // mutate a working model even after confirmation.
    click(BackupButton::LoadShow);
    set_path(tmp.path / "missing.show");
    click(BackupButton::Confirm);
    assert(!b.status_ok() && b.view() == BackupView::LoadPath);
    const auto bad = tmp.path / "bad.show";
    { std::ofstream out(bad); out << "not a show"; }
    set_path(bad);
    click(BackupButton::Confirm);
    assert(b.view() == BackupView::ConfirmLoad);
    click(BackupButton::Confirm);
    assert(!b.status_ok() && c.load_revision() == old_rev+1);
    set_path(saved);
    click(BackupButton::Confirm);
    assert(b.view() == BackupView::ConfirmLoad);
    click(BackupButton::Confirm);
    assert(b.status_ok() && b.view() == BackupView::Menu);
    assert(c.load_revision() == old_rev+2 && c.cues().size() == 1 && c.patch().size() == 1);
    run("Go Cue 1");
    c.tick(1,false);
    assert(c.dmx_frame(1)[10] == 128);
    // Clearing nothing clones the supported show under a new name. Saving
    // into an unrelated regular file is refused even if it has a .show name.
    click(BackupButton::NewShow);click(BackupButton::ClearData);
    assert(!b.clears_data() && !b.clears_profiles());
    set_path("bad.show");click(BackupButton::Confirm);
    assert(!b.status_ok() && c.cues().size()==1);
    set_path("clone");click(BackupButton::Confirm);
    assert(b.status_ok() && c.cues().size()==1 && c.patch().size()==1);
    assert(b.take_new_profile_policy()==false && fs::is_regular_file(tmp.path/"clone.show"));
    // A deliberate second confirmation changes the colliding *own* show.
    click(BackupButton::NewShow);set_path("clone");click(BackupButton::Confirm);
    assert(b.view()==BackupView::ConfirmNewOverwrite && c.cues().size()==1);
    click(BackupButton::Confirm);
    assert(b.status_ok() && c.cues().empty() && fs::is_regular_file(saved));
    click(BackupButton::Close);
    assert(!b.visible());

    // The hardware's Backup key must be an immediate screen action, not text.
    bool found = false;
    for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
        const auto& key = ConsolePanel::keys()[i];
        if (std::string(key.label) == "Backup") {
            assert(key.kind == ConsolePanel::KeyKind::Screen && std::string(key.text).empty());
            const auto r = ConsolePanel::key_rect(1280,800,Theme{},i);
            std::cout << "Backup key center: " << r.x+r.w/2 << "," << r.y+r.h/2 << "\n";
            found = true;
        }
    }
    assert(found);
    std::cout << "ok: real Backup workflow, safe New/Load/Save confirmations and replay frame\n";
}

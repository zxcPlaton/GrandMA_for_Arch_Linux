#include "gma2port/backup.hpp"
#include "gma2port/console_panel.hpp"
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
    auto click = [&](BackupButton which) {
        const auto layout = backup_layout(b.view(), 1280, 800);
        for (const auto& k : layout.controls)
            if (k.button == which) {
                b.click(1280,800,k.rect.x+k.rect.w/2,k.rect.y+k.rect.h/2,c,p);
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
    click(BackupButton::SaveShow);
    const auto saved = tmp.path / "show with spaces.show";
    set_path(saved);
    click(BackupButton::Confirm);
    assert(b.status_ok() && b.view() == BackupView::Menu);
    assert(fs::is_regular_file(saved) && b.current_path() == saved.string());
    const auto old_rev = c.load_revision();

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

    click(BackupButton::NewShow);
    assert(b.view() == BackupView::ConfirmNew && c.cues().size() == 1);
    click(BackupButton::Back);
    assert(c.cues().size() == 1 && c.load_revision() == old_rev);
    click(BackupButton::NewShow);
    click(BackupButton::Confirm);
    assert(c.cues().empty() && c.patch().size() == 0 && p.groups().empty());
    assert(c.load_revision() == old_rev+1 && b.current_path().empty());
    c.tick(0,false);
    assert(c.dmx_frame(1)[10] == 0 && bank.size() == 12);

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

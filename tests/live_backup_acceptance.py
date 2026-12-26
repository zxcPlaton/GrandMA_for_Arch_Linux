"""Actual X11 Backup key workflow. Uses synthetic private files, no lighting output."""
from live_x11_driver import Desk
import argparse
import pathlib

parser = argparse.ArgumentParser()
parser.add_argument("binary", type=pathlib.Path)
parser.add_argument("xvfb", type=pathlib.Path)
parser.add_argument("output", type=pathlib.Path)
parser.add_argument("--tcp-loopback", action="store_true")
parser.add_argument("--display-number", type=int, default=167)
args = parser.parse_args()
desk = Desk(args.binary,args.xvfb,args.output,number=args.display_number,tcp_loopback=args.tcp_loopback)

def click_logged(x, y, needle):
    """Retry a lost XTest click; accepted actions have already changed modal state."""
    before = len(desk.logs())
    for attempt in range(3):
        desk.click(x,y)
        try:
            return desk.wait_log(needle,before,timeout=4)
        except AssertionError:
            if attempt == 2:
                raise

def choose_file(path):
    entries = sorted([p for p in desk.root.iterdir() if p.is_dir() or p.name.endswith(".show")],
                     key=lambda p:(not p.is_dir(), p.name))
    row = entries.index(path)
    assert row < 7
    desk.click(370,160+180+26*row+12)

try:
    # Begin without any vendor or authored input. Preserve the actual pending prompt.
    desk.type("Channel 9")
    desk.wait_log('cmd="Channel 9"')
    opened = click_logged(1054,34,"backup: opened")
    desk.wait_log('cmd="Channel 9"',start=len(desk.logs())-len(opened))
    assert "Channel 9Backup" not in opened
    desk.grab("backup-open-pending-command")

    # Save the new independent show using the actual default filename, mouse only.
    desk.backup_menu("save") # Save Show
    desk.grab("backup-save-path")
    click_logged(981,610,"backup: save ok=1")
    empty_path = desk.root / "Untitled.show"
    empty = empty_path.read_text()
    assert "\ncue " not in empty and "\npatch " not in empty

    # Synthetic authored own-format show, never an original vendor file.
    seed = desk.root / "demo show.show"
    seed.write_text("gma2port-show 1\ncue 1 1 fade=- delay=-\nv 1 50\n"
                    "patch 1 universe=1 address=11 footprint=1\n")
    desk.backup_menu("load") # Load Show
    choose_file(seed)
    desk.grab("backup-load-selection")
    desk.click(981,610)
    desk.grab("backup-confirm-load")
    click_logged(966,610,"backup: load ok=1")
    desk.grab("backup-loaded")

    desk.backup_menu("save")
    desk.type("copy show.show")
    click_logged(981,610,"backup: save ok=1")
    copied = desk.root / "copy show.show"
    projection = lambda text: [l for l in text.splitlines() if l.startswith(("cue ","v ","ch ","patch "))]
    assert "v 1 50" in copied.read_text()
    assert "patch 1 universe=1 address=11 footprint=1" in copied.read_text()

    desk.backup_menu("new") # New Show
    desk.grab("backup-named-new")
    desk.type("Quick Start Guide 1")
    desk.click(652,558) # Check All
    click_logged(775,558,"backup: new ok=1 data-clear=1 profiles-clear=1")
    assert (desk.root / "Quick Start Guide 1.show").is_file()
    assert list((desk.root / "config/gma2port/show-profiles").rglob("views-v1.txt"))

    desk.backup_menu("save")
    desk.type("fresh.show")
    click_logged(981,610,"backup: save ok=1")
    fresh = (desk.root / "fresh.show").read_text()
    assert "\ncue " not in fresh and "\npatch " not in fresh

    desk.backup_menu("load")
    choose_file(copied)
    desk.click(981,610)
    click_logged(966,610,"backup: load ok=1")
    desk.backup_menu("save")
    desk.type("roundtrip.show")
    click_logged(981,610,"backup: save ok=1")
    assert projection(copied.read_text()) == projection((desk.root / "roundtrip.show").read_text())
    desk.backup_menu("close")
    print("ok: actual Backup key preserves pending prompt; named New Show, Check All, own show file and scoped views; Save/Load roundtrip",flush=True)
finally:
    desk.close()

"""Reproduce the VM Setup/Backup miss on the real native X11 product, without lighting output."""
import argparse
import pathlib
from PIL import ImageChops
from live_x11_driver import Desk

parser = argparse.ArgumentParser()
parser.add_argument("binary", type=pathlib.Path)
parser.add_argument("xvfb", type=pathlib.Path)
parser.add_argument("output", type=pathlib.Path)
parser.add_argument("--tcp-loopback", action="store_true")
parser.add_argument("--display-number", type=int, default=193)
args = parser.parse_args()
desk = Desk(args.binary, args.xvfb, args.output, number=args.display_number, tcp_loopback=args.tcp_loopback)


def clicked(x, y, needle):
    start = len(desk.logs())
    for attempt in range(3):
        desk.click(x, y)
        try:
            return desk.wait_log(needle, start=start, timeout=4)
        except AssertionError:
            if attempt == 2:
                raise


try:
    # The user's recording shows the physical Setup key appending to an unfinished line.
    desk.type("backup")
    desk.wait_log('cmd="backup"')
    before = desk.grab("before")
    opened = clicked(1003, 34, "console: Setup -> Setup")
    assert 'backupSetup' not in opened
    desk.wait_log('cmd="backup"', start=len(desk.logs()) - len(opened))
    home = desk.grab("setup_home")
    area = (1, 246, 741, 521)
    assert ImageChops.difference(before.crop(area), home.crop(area)).getbbox()
    clicked(98,338, "setup: ok=1 Patch & Fixture Schedule")
    desk.grab("empty_schedule")
    clicked(77,285, "Finish or clear the pending command")
    for _ in range(6):
        desk.key("BackSpace")
    desk.wait_log('cmd=""')
    # Add Fixture now opens the real searchable catalog. The first built-in
    # profile is DIMMER; selecting it proposes the first free start address.
    clicked(77,285, "Add Fixture: choose a supported fixture type")
    clicked(240,322, "Review fixture number and address")
    clicked(1040, 570, "-> ok=1 Patched fixture")
    desk.grab("patched")
    clicked(158,319, "setup: ok=1 Fixture 1")
    clicked(628,319, "Enter new address")
    desk.type("12")
    clicked(1040, 570, 'Address 12" -> ok=1')
    clicked(223,285, "Fixture Types")
    desk.grab("types")
    clicked(723,253, "Setup closed")

    desk.cmd("fixture 1 at 37", please=(1040, 570))
    desk.cmd("store cue 1", please=(1040, 570))
    # Integrated route: Setup bar Backup must open the real modal, preserving edited patch/cue.
    clicked(1003, 34, "console: Setup -> Setup")
    clicked(580,253, "backup: opened")
    desk.grab("setup_to_backup")
    desk.backup_menu("save")
    clicked(981, 610, "backup: save ok=1")
    data = (desk.root / "Untitled.show").read_text()
    assert "universe=1 address=12 footprint=1" in data and "cue 1 1 " in data, data
    desk.grab("backup_saved_from_setup")
    desk.backup_menu("close")
    print("ok: direct Setup click, pending prompt, real Schedule Add/Edit, Types, Close, Setup-to-Backup Save", flush=True)
finally:
    desk.close()

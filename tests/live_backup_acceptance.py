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
try:
    # Exact reported problem: Backup hardware key must act directly, not append text.
    desk.type("Channel 9")
    desk.wait_log('cmd="Channel 9"')
    opened = desk.click_wait(1045,57,"backup: opened")
    desk.wait_log('cmd="Channel 9"',start=len(desk.logs())-len(opened))
    assert "Channel 9Backup" not in opened
    desk.grab("backup-open-pending-command")
    desk.click(1025,184) # close, leaving the pending command intact
    desk.key("Return")
    desk.wait_log('cmd: "Channel 9" -> ok=1')
    desk.cmd("Patch Fixture 1 At Universe 1 Address 11")
    desk.cmd("Fixture 1 At 50")
    desk.cmd("Store Cue 1")
    desk.click_wait(1045,57,"backup: opened")
    desk.click(921,307) # Save Show
    desk.type("demo show.show") # exact relative filename (including space)
    desk.grab("backup-save-path")
    desk.click_wait(981,610,"backup: save ok=1")
    saved = desk.root / "demo show.show"
    data = saved.read_text()
    assert "cue 1 1 " in data and "patch 1 universe=1 address=11 footprint=1" in data

    desk.click(357,307) # New Show
    desk.grab("backup-confirm-new")
    desk.click_wait(966,610,"backup: new ok=1")
    desk.click(921,307)
    desk.type("empty.show")
    desk.click_wait(981,610,"backup: save ok=1")
    empty = (desk.root / "empty.show").read_text()
    assert "\ncue " not in empty and "\npatch " not in empty

    # Load a file selected via the actual directory list, not typed command.
    desk.click(639,307)
    entries = sorted([p for p in desk.root.iterdir() if p.is_dir() or p.name.endswith(".show")],
                     key=lambda p:(not p.is_dir(), p.name))
    row = entries.index(saved)
    assert row < 7
    desk.click(370,160+180+26*row+12)
    desk.grab("backup-load-selection")
    desk.click(981,610)
    desk.grab("backup-confirm-load")
    desk.click_wait(966,610,"backup: load ok=1")
    desk.grab("backup-loaded")
    desk.click(1025,184)
    desk.cmd("Go Cue 1")
    private_copy = desk.root / "roundtrip.show"
    desk.cmd("Save roundtrip.show")
    after = private_copy.read_text()
    projection = lambda text: [l for l in text.splitlines() if l.startswith(("cue ","v ","ch ","patch "))]
    assert projection(data) == projection(after)
    print("ok: actual Backup key preserves pending prompt, Save/New/Load through mouse, own show roundtrip",flush=True)
finally:
    desk.close()

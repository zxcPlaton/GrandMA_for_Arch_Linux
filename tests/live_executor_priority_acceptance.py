"""Actual Assign menu Priority clicks and visible DMX-cell arbitration.
All levels are synthetic in-memory DMX; no output flags are used."""
from live_x11_driver import Desk
from PIL import ImageChops
import argparse,pathlib

p=argparse.ArgumentParser()
p.add_argument("binary",type=pathlib.Path)
p.add_argument("xvfb",type=pathlib.Path)
p.add_argument("output",type=pathlib.Path)
p.add_argument("--tcp-loopback",action="store_true")
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=192,tcp_loopback=a.tcp_loopback)
try:
    s.create_command_sheets(("Fixture Sheet", "Channel Sheet", "DMX"))
    s.cmd("Patch Fixture 1 At Universe 1 Address 1 Type Dimmer")
    for seq,val in [(1,30),(2,80)]:
        s.cmd(f"Fixture 1 At {val}")
        s.cmd(f"Store Sequence {seq} Cue 1")
        s.cmd(f"Assign Executor {200+seq} Sequence {seq}")
        for _ in range(3):s.cmd("Clear")
        s.cmd(f"Assign Executor {200+seq} /Priority = LTP")
    s.click(515,245,wait=.35)
    s.click_wait(623,310,"sheet: tab 1")
    s.click_wait(622,383,"'Columns' number editor opened")
    s.type("4");s.key("Return",wait=.30)
    s.wait_log("sheet-edit-commit: ok=1 DMX Sheet Columns: 4")
    s.click(703,281,wait=.4)
    s.cmd("Goto Cue 1 Executor 201 Time 0")
    low=s.grab("normal_30")
    s.cmd("Goto Cue 1 Executor 202 Time 0")
    high=s.grab("normal_latest_80")
    # Assign key followed by actual executor title, then High priority row
    # in the Assign dialog (Types 0-6, functions 8-13, options 15-17).
    s.click_wait(952,77,"console: Assign -> line='Assign ")
    s.click_wait(32,563,"workspace: executor 201 assign menu")
    s.grab("assign_priority_menu")
    s.click(300,390)
    s.click_wait(300,390,"assign-dialog: Assign Executor 201 /Priority = High ok=1")
    s.grab("high_assigned")
    s.click(1040,686,wait=.3)
    chosen=s.grab("high_30_over_normal_80")
    s.cmd("Off Executor 201")
    released=s.grab("released_back_to_80")
    roi=(514,274,570,290)
    def same(a,b):
        return ImageChops.difference(a.crop(roi).convert("RGB"),b.crop(roi).convert("RGB")).getbbox() is None
    assert not same(low,high)
    assert same(low,chosen), "High must pick the lower 30% rather than latest 80%"
    assert same(high,released), "release must reveal the still-playing 80% cue"
    s.cmd("Save result.show")
    text=(s.root/"result.show").read_text()
    assert any(line.startswith("executor 201 ") and "priority=High" in line for line in text.splitlines())
    assert any(line.startswith("executor 202 ") and "priority=LTP" in line for line in text.splitlines())
    print("ok: actual Assign/High click, visible DMX cell chooses 30 over 80, release restores 80, settings persisted")
finally:
    s.close()

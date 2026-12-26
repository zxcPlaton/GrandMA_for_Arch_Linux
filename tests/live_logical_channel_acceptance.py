"""Mouse wizard creates a logical Channel whose ID is independent of U2 DMX address."""
import argparse,pathlib
from live_x11_driver import Desk
p=argparse.ArgumentParser()
p.add_argument("binary",type=pathlib.Path);p.add_argument("xvfb",type=pathlib.Path)
p.add_argument("output",type=pathlib.Path);p.add_argument("--tcp-loopback",action="store_true")
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=199,tcp_loopback=a.tcp_loopback)
def field(row, value):
    s.click(448,240+45*row)
    s.type(str(value))
try:
    s.click_wait(1003,34,"console: Setup -> Setup")
    s.click_wait(98,338,"Patch & Fixture Schedule")
    s.click_wait(77,285,"Add Fixture: choose a supported fixture type")
    s.click_wait(240,322,"Review fixture number and address")
    field(1,"U2 Dimmer");field(2,1);field(3,0);field(4,700);field(5,"2.023")
    s.grab("logical_channel_wizard")
    s.click_wait(495,589,"Patched fixture batch count=1")
    s.grab("logical_channel_schedule")
    s.click_wait(723,253,"Setup closed")
    s.cmd("700 at 25",please=(1040,570))
    s.cmd("channel 23 at 100",ok=False)
    s.cmd("store cue 1")
    s.click_wait(1054,34,"backup: opened")
    s.backup_menu("save")
    s.click_wait(981,610,"backup: save ok=1")
    saved=(s.root/"Untitled.show").read_text()
    patch=next(line for line in saved.splitlines() if line.startswith("patch "))
    assert patch.startswith("patch 700 universe=2 address=23 footprint=1"),patch
    assert "channel_id=700" in patch and "logical_channel=1" in patch,patch
    assert "v 700 25" in saved and "ch 23" not in saved
    s.grab("logical_channel_saved")
    print("ok: actual fixture wizard logical Channel 700 on U2.023; numeric default selection, unknown refusal and GUI Backup Save",flush=True)
finally:
    s.close()

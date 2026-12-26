"""Official quickstart 02: patch forty independent dimmer channels by mouse."""
import argparse,pathlib,re
from live_x11_driver import Desk
p=argparse.ArgumentParser()
p.add_argument("binary",type=pathlib.Path);p.add_argument("xvfb",type=pathlib.Path)
p.add_argument("output",type=pathlib.Path);p.add_argument("--tcp-loopback",action="store_true")
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=197,tcp_loopback=a.tcp_loopback)
def field(row, value):
    s.click(448,240+45*row)
    s.type(str(value))
try:
    s.click_wait(1003,34,"console: Setup -> Setup")
    s.click_wait(98,338,"Patch & Fixture Schedule")
    s.click_wait(77,285,"Add Fixture: choose a supported fixture type")
    s.click_wait(240,322,"Review fixture number and address")
    field(1,"Dim 1");field(2,40);field(3,0);field(4,1)
    s.grab("batch_wizard_40_dimmers")
    s.click_wait(495,589,"Patched fixture batch count=40")
    s.grab("batch_patch_schedule")
    # Attempt to apply a collision; the whole batch must be refused.
    s.click_wait(77,285,"Add Fixture: choose a supported fixture type")
    s.click_wait(240,322,"Review fixture number and address")
    field(2,2);field(3,100);field(4,0);field(5,"1.001")
    s.click_wait(495,589,"fixture-wizard: Apply -> ok=0")
    s.grab("batch_wizard_refused")
    s.click(250,589)
    s.click_wait(723,253,"Setup closed")
    s.cmd("channel 1 at 50")
    s.cmd("store cue 1")
    s.click_wait(1054,34,"backup: opened")
    s.backup_menu("save")
    s.click_wait(981,610,"backup: save ok=1")
    saved=(s.root/"Untitled.show").read_text()
    patches=[line for line in saved.splitlines() if line.startswith("patch ")]
    assert len(patches)==40,patches
    assert "patch 40 universe=1 address=40" in saved
    assert "Dim 40" in saved
    assert "v 1 50" in saved and "logical_channel=1" in saved
    print("ok: actual fixture wizard 40 dimmers with independent channel IDs; colliding second batch refused atomically; real Backup Save",flush=True)
finally:
    s.close()

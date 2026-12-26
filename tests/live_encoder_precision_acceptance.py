"""Actual Normal/Fine/Ultra value turns on a synthetic 16-bit pan attribute."""
import argparse,pathlib,re
from live_x11_driver import Desk
p=argparse.ArgumentParser()
p.add_argument('binary',type=pathlib.Path);p.add_argument('xvfb',type=pathlib.Path)
p.add_argument('output',type=pathlib.Path);p.add_argument('--tcp-loopback',action='store_true')
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=190,tcp_loopback=a.tcp_loopback)
def click(x,y,needle):
    start=len(s.logs())
    for i in range(3):
        s.click(x,y)
        try:return s.wait_log(needle,start,timeout=3)
        except AssertionError:
            if i==2:raise
try:
    s.cmd("Patch Fixture 1 At Universe 1 Address 1 Type SPOT",please=(1040,570))
    s.cmd("Fixture 1 At Pan 30",please=(1040,570))
    # Real turnable dials are on Command. Screen 2 has labels and precision selectors only.
    click(172,21,"attribute tab 1")
    click(190,94,"encoder 0 precision=0")
    click(153,180,"encoder Pan + -> ok=1")
    s.cmd("Store Cue 1",please=(1040,570))
    click(190,107,"encoder 0 precision=1")
    click(153,180,"encoder Pan + -> ok=1")
    s.cmd("Store Cue 2",please=(1040,570))
    click(190,120,"encoder 0 precision=2")
    click(153,180,"encoder Pan + -> ok=1")
    s.cmd("Store Cue 3",please=(1040,570))
    s.grab("ultra_pan")
    click(1054,34,"backup: opened")
    s.backup_menu("save")
    click(981,610,"backup: save ok=1")
    levels=[float(v) for v in re.findall(r"^a 1 pan ([-+0-9.eE]+)$",(s.root/'Untitled.show').read_text(),re.M)]
    assert len(levels)==3 and all(abs(v-e)<1e-8 for v,e in zip(levels,[35.,36.,36.1])),levels
    print("ok: actual Normal/Fine/Ultra control writes distinct +5, +1, +0.1 percent to decoded 16-bit pan cue values")
finally:s.close()

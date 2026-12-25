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
    s.cmd("Patch Fixture 1 At Universe 1 Address 1 Type SPOT",please=(1030,560))
    s.cmd("Fixture 1 At Pan 30",please=(1030,560))
    click(1230,478,"console: Screen 2")
    click(175,570,"attribute tab 1")
    click(140,634,"encoder 0 precision=0")
    click(125,723,"encoder Pan + -> ok=1")
    s.cmd("Store Cue 1",please=(1030,560))
    click(140,646,"encoder 0 precision=1")
    click(125,723,"encoder Pan + -> ok=1")
    s.cmd("Store Cue 2",please=(1030,560))
    click(140,657,"encoder 0 precision=2")
    click(125,723,"encoder Pan + -> ok=1")
    s.cmd("Store Cue 3",please=(1030,560))
    s.grab("ultra_pan")
    click(1045,57,"backup: opened")
    s.click(921,307)
    click(981,610,"backup: save ok=1")
    levels=[float(v) for v in re.findall(r"^a 1 pan ([-+0-9.eE]+)$",(s.root/'Untitled.show').read_text(),re.M)]
    assert len(levels)==3 and all(abs(v-e)<1e-8 for v,e in zip(levels,[35.,36.,36.1])),levels
    print("ok: actual Normal/Fine/Ultra control writes distinct +5, +1, +0.1 percent to decoded 16-bit pan cue values")
finally:s.close()

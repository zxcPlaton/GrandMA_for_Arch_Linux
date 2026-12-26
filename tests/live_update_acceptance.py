"""X11 acceptance: actual desk Update key, Cue Only, exact cue and saved successor.
Uses a new disposable own-format show and disabled hardware output."""
from live_x11_driver import Desk
import argparse,pathlib

p=argparse.ArgumentParser()
p.add_argument("binary",type=pathlib.Path)
p.add_argument("xvfb",type=pathlib.Path)
p.add_argument("output",type=pathlib.Path)
p.add_argument("--tcp-loopback",action="store_true")
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=194,tcp_loopback=a.tcp_loopback)
try:
    s.cmd("Fixture 1 At 25")
    s.cmd("Store Sequence 1 Cue 1")
    s.cmd("Store Sequence 2 Cue 1")
    for _ in range(3): s.cmd("Clear")
    s.cmd("Fixture 2 At 30")
    s.cmd("Store Sequence 2 Cue 2")
    for _ in range(3): s.cmd("Clear")
    s.cmd("Fixture 1 At 80")
    # Actual hardware Update opens dialog, not Store Options or dead text.
    s.click_wait(794,343,"update-dialog: opened")
    s.grab("update_menu")
    # 1280x800 modal rows begin y=110 with row height=16. With this
    # fixture/cue state, the two cue rows are followed by options.
    s.click(300,246)
    s.click_wait(300,246,"Update: tracking Update Cue Only")
    s.grab("cue_only_selected")
    s.click(300,150)
    s.click_wait(300,150,"update-dialog: sequence=2 cue=1 only=1 ok=1")
    s.grab("update_completed")
    s.cmd("Save result.show")
    text=(s.root/"result.show").read_text()
    cues={}
    for line in text.splitlines():
        toks=line.split()
        if toks and toks[0]=="cue":
            current=(int(toks[1]),int(toks[2])); cues[current]={}
        elif toks and toks[0]=="v":
            cues[current][int(toks[1])]=float(toks[2])
    assert cues[(1,1)][1]==25
    assert cues[(2,1)][1]==80
    assert cues[(2,2)]=={1:25,2:30},cues
    print("ok: actual Update key, Cue Only option, selected sequence 2 cue 1, saved successor restored")
finally:
    s.close()

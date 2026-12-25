"""Actual Sequence Executor sheet CMD-cell acceptance with isolated synthetic show."""
from live_x11_driver import Desk
import argparse,pathlib

p=argparse.ArgumentParser()
p.add_argument("binary",type=pathlib.Path)
p.add_argument("xvfb",type=pathlib.Path)
p.add_argument("output",type=pathlib.Path)
p.add_argument("--tcp-loopback",action="store_true")
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=193,tcp_loopback=a.tcp_loopback)
try:
    for sequence,fixture,level in [(1,1,25),(2,2,40),(3,3,70)]:
        s.cmd(f"Fixture {fixture} At {level}")
        s.cmd(f"Store Sequence {sequence} Cue 1")
        s.cmd(f"Assign Executor {sequence} Sequence {sequence}")
        for _ in range(3): s.cmd("Clear")
    s.cmd("Select Executor 2")
    s.click_wait(1230,478,"console: Screen 2 -> view 4")
    s.click_wait(360,340,"basic-window: opened screen=4")
    s.numbered_menu(603,333,"basic-window: created cell=1 type=Cue Sheet")
    s.grab("sequence2_sheet")
    # Screen 2 full-width sheet with fitted columns; CMD is between the
    # Out Delay and Info columns. Right-click is the actual cell editor.
    s.click_wait(834,65,"col CMD",button=3)
    s.type("Goto Cue 1 Executor 3")
    s.key("Return",wait=.30)
    s.wait_log("cell-edit: CMD commit=1 Goto Cue 1 Executor 3")
    s.grab("command_written")
    s.cmd("Save result.show")
    text=(s.root/"result.show").read_text()
    current=None; commands={}
    for line in text.splitlines():
        toks=line.split()
        if toks and toks[0]=="cue": current=(int(toks[1]),int(toks[2]))
        if toks and toks[0]=="ccmd": commands[current]=(int(toks[1]),int(toks[2]))
    assert commands=={(2,1):(1,3)},commands # never write sequence 1's hidden row
    log=s.cmd("Goto Cue 1 Executor 2 Time 0")
    assert "Cue CMD executed 1 internal Goto(s)" in log
    s.grab("command_running")
    s.cmd("Load result.show")
    log=s.cmd("Goto Cue 1 Executor 2 Time 0")
    assert "Cue CMD executed 1 internal Goto(s)" in log
    s.grab("reopened_command_running")
    print("ok: actual mouse CMD editor on selected sequence 2, saved/reloaded internal Goto executes")
finally:
    s.close()

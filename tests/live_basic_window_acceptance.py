"""A mouse-only reproduction of the official grandMA2 quick-start window path.

The patch and lights are synthetic, command setup is not the navigation under
test. No hardware output and no vendor images or shows are used.
"""
from live_x11_driver import Desk
from PIL import ImageChops
import argparse,pathlib

p=argparse.ArgumentParser()
p.add_argument("binary",type=pathlib.Path)
p.add_argument("xvfb",type=pathlib.Path)
p.add_argument("output",type=pathlib.Path)
p.add_argument("--tcp-loopback",action="store_true")
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=196,tcp_loopback=a.tcp_loopback)
def differs(a,b,region):
    return ImageChops.difference(a.crop(region),b.crop(region)).getbbox() is not None
try:
    s.cmd("patch fixture 71 at universe 1 address 71 type dimmer")
    s.cmd("StagePosition Fixture 71 X 0 Y 0 Z 4")
    s.cmd("fixture 71 at 100")
    initial=s.grab("initial_command")
    # Match the user's start: three default sheets and a genuine uncovered
    # area beneath them. No Window command, no CLI to choose the window.
    s.click_wait(360,500,"basic-window: opened screen=0")
    sheets=s.grab("create_basic_window_sheets")
    assert differs(initial,sheets,(74,240,667,562))
    s.click_wait(521,284,"basic-window: tab=4")
    other=s.grab("create_basic_window_other")
    assert differs(sheets,other,(74,300,667,538))
    # Unsupported original Agenda remains honestly unavailable.
    s.click_wait(130,333,"basic-window: unavailable 0")
    s.click_wait(484,445,"basic-window: opened Stage with native 3D")
    added=s.grab("command_stage_added")
    assert differs(initial,added,(556,250,739,467))
    # Numbered screen is real and initially empty; add a full-width Stage.
    s.click_wait(1230,478,"console: Screen 2 -> view 4")
    empty=s.grab("screen2_empty")
    s.click_wait(360,340,"basic-window: opened screen=4")
    s.click_wait(521,284,"basic-window: tab=4")
    s.click_wait(484,445,"basic-window: opened Stage with native 3D")
    stage=s.grab("screen2_stage_3d")
    assert differs(empty,stage,(4,246,739,467))
    s.click_wait(60,286,"stage-3d: control=0 enabled=0 ok=1")
    plan=s.grab("screen2_plan")
    assert differs(stage,plan,(25,319,700,460))
    s.click_wait(60,286,"stage-3d: control=0 enabled=1 ok=1")
    # Screen 3 is independent; coming back restores the full-size window.
    s.click_wait(1230,555,"console: Screen 3 -> view 5")
    s.grab("screen3_empty")
    s.click_wait(1230,478,"console: Screen 2 -> view 4")
    restored=s.grab("screen2_stage_restored")
    assert not differs(stage,restored,(15,319,720,460))
    # Clear Screen removes window arrangement only, not the command screen
    # or patch/cue state. Stage still visible on the command screen.
    s.click_wait(360,500,"basic-window: opened screen=4")
    s.click_wait(559,253,"basic-window: cleared active screen=4")
    cleared=s.grab("screen2_cleared")
    assert not differs(empty,cleared,(10,246,730,465))
    s.click_wait(1155,55,"console: CMD\nScr -> view 0")
    back=s.grab("command_restored")
    assert not differs(added,back,(560,319,735,460))
    print("ok: actual mouse Create Basic Window Sheets/Other, unsupported refusal, Stage opens 3D, real Screen 2/3, Plan return, screen-specific Clear Screen, CMD Scr restore",flush=True)
finally:
    s.close()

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
    s.numbered_menu(521,284,"basic-window: tab=4")
    s.numbered_menu(484,445,"basic-window: opened Stage with native 3D")
    stage=s.grab("screen2_stage_3d")
    assert differs(empty,stage,(4,27,1065,575))
    s.click_wait(55,70,"stage-3d: control=0 enabled=0 ok=1")
    plan=s.grab("screen2_plan")
    assert differs(stage,plan,(25,100,1065,550))
    s.click_wait(55,70,"stage-3d: control=0 enabled=1 ok=1")
    # Official Store -> View button -> naming and selected screen; current
    # state is captured, not a fake screenshot or a hard-coded preset.
    s.wing(True);s.click_wait(778,384,"console: Store -> line='Store ");s.wing(False)
    s.numbered_view(1,"view-button: store dialog screen=2 slot=1")
    s.grab("store_view_dialog")
    s.type("Stage view")
    s.key("Return",wait=.30)
    s.wait_log("view-button: stored screen=2 slot=1 id=1")
    s.wait_log("view-profile: save ok=1")
    assert (s.root/"config/gma2port/views-v1.txt").is_file()
    s.grab("view_saved")
    # Screen 3 is independent; coming back restores the full-size window.
    s.click_wait(1230,555,"console: Screen 3 -> view 5")
    s.grab("screen3_empty")
    s.click_wait(360,340,"basic-window: opened screen=5")
    s.numbered_menu(621,284,"basic-window: tab=5")
    s.numbered_menu(132,333,"basic-window: created cell=1 type=Command Feedback")
    feedback=s.grab("feedback_initial")
    s.cmd("fixture")
    s.cmd("71 at 27")
    changed=s.grab("feedback_command")
    assert differs(feedback,changed,(5,53,1065,550))
    s.cmd("71 at 100")
    s.cmd("channel")
    s.click_wait(1230,478,"console: Screen 2 -> view 4")
    restored=s.grab("screen2_stage_restored")
    assert not differs(stage,restored,(15,100,1065,550))
    # Clear Screen removes window arrangement only, not the command screen
    # or patch/cue state. Stage still visible on the command screen.
    s.click_wait(360,500,"basic-window: opened screen=4")
    s.numbered_menu(559,253,"basic-window: cleared active screen=4")
    cleared=s.grab("screen2_cleared")
    assert not differs(empty,cleared,(10,27,1065,575))
    s.numbered_view(1,"view-button: recalled screen=2 slot=1")
    recalled=s.grab("view_recalled")
    assert not differs(stage,recalled,(15,100,1065,550))
    s.numbered_command()
    back=s.grab("command_restored")
    assert not differs(added,back,(560,319,735,460))
    print("ok: actual mouse Create Basic Window Sheets/Other, unsupported refusal, Stage opens 3D, real Screen 2/3, Plan return, scoped Clear Screen, Store/recall View, Command Line Feedback, context, CMD Scr restore",flush=True)
finally:
    s.close()

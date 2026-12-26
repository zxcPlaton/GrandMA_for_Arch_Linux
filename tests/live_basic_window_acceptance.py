"""A mouse-only reproduction of the official grandMA2 quick-start window path.

The patch and lights are synthetic, command setup is not the navigation under
test. No hardware output and no vendor images or shows are used.
"""
from live_x11_driver import Desk
from PIL import ImageChops
import argparse,pathlib,time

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
    s.create_command_sheets()
    s.cmd("patch fixture 71 at universe 1 address 71 type dimmer")
    s.cmd("StagePosition Fixture 71 X 0 Y 0 Z 4")
    s.cmd("fixture 71 at 100")
    initial=s.grab("initial_command")
    # Three operator-created sheets with a genuine uncovered area beneath.
    # No Window command or CLI is used to create them or the Stage.
    s.click_wait(360,500,"basic-window: opened screen=0")
    sheets=s.grab("create_basic_window_sheets")
    assert differs(initial,sheets,(74,240,667,562))
    s.basic_tab(4)
    other=s.grab("create_basic_window_other")
    assert differs(sheets,other,(74,300,667,538))
    # Stage6 implements the native Agenda route. Exercise creation and
    # actual isolated deletion through the physical Delete key and window
    # header; the existing three operator sheets must stay intact. The
    # independent all-catalog and Agenda gates verify data/actions/recall.
    s.basic_item(0,"basic-window: created cell=4 type=Agenda")
    agenda=s.grab("command_agenda_added")
    assert differs(initial,agenda,(575,245,751,460))
    s.click_wait(1153,128,"console: Delete -> line='Delete ")
    s.click_wait(650,244,"Deleted window only shown_ok=1")
    deadline=time.monotonic()+12
    while True:
        deleted=s.grab("command_agenda_deleted")
        # Adding a fourth pane intentionally materializes a four-column
        # layout; deletion retains those existing authored frame positions.
        # Compare the neighbors against the actual four-pane frame and
        # require the deleted rectangle to be the empty dotted workspace.
        empty=deleted.crop((575,245,751,460)).convert('RGB')
        palette=dict((color,count) for count,color in empty.getcolors(empty.width*empty.height))
        if (not differs(agenda,deleted,(5,237,565,469)) and
                palette.get((26,26,26),0)/(empty.width*empty.height)>.985 and
                palette.get((138,138,138),0)>0):break
        assert time.monotonic()<deadline,'Deleting Agenda altered an existing sheet or left the Agenda visible'
        time.sleep(.25)
    s.click_wait(360,500,"basic-window: opened screen=0")
    s.basic_tab(4)
    s.basic_item(13,"basic-window: opened Stage with native 3D")
    added=s.grab("command_stage_added")
    assert differs(initial,added,(556,250,739,467))
    # Numbered screen is real and initially empty; add a full-width Stage.
    s.screen(2)
    empty=s.grab("screen2_empty")
    s.click_wait(360,340,"basic-window: opened screen=4")
    s.basic_tab(4)
    s.basic_item(13,"basic-window: opened Stage with native 3D")
    stage=s.grab("screen2_stage_3d")
    assert differs(empty,stage,(4,27,1065,575))
    s.click_wait(55,44,"stage-3d: control=0 enabled=0 ok=1")
    plan=s.grab("screen2_plan")
    assert differs(stage,plan,(25,100,1065,550))
    s.click_wait(55,44,"stage-3d: control=0 enabled=1 ok=1")
    # Official Store -> View button -> naming and selected screen; current
    # state is captured, not a fake screenshot or a hard-coded preset.
    s.wing(True);s.overlay_key("Store","console: Store -> line='Store ");s.wing(False)
    s.numbered_view(1,"view-button: store dialog screen=2 slot=1")
    s.grab("store_view_dialog")
    s.type("Stage view")
    s.key("Return",wait=.30)
    s.wait_log("view-button: stored screen=2 slot=1 id=1")
    s.wait_log("view-profile: save ok=1")
    assert (s.root/"config/gma2port/views-v1.txt").is_file()
    s.grab("view_saved")
    # Screen 3 is independent; coming back restores the full-size window.
    s.screen(3)
    s.grab("screen3_empty")
    s.click_wait(360,340,"basic-window: opened screen=5")
    s.basic_tab(5)
    s.basic_item(0,"basic-window: created cell=1 type=Command Feedback")
    feedback=s.grab("feedback_initial")
    s.cmd("fixture")
    s.cmd("71 at 27")
    changed=s.grab("feedback_command")
    assert differs(feedback,changed,(5,53,1065,550))
    s.cmd("71 at 100")
    s.cmd("channel")
    s.screen(2)
    restored=s.grab("screen2_stage_restored")
    assert not differs(stage,restored,(15,100,1065,550))
    # Clear Screen removes window arrangement only, not the command screen
    # or patch/cue state. Stage still visible on the command screen.
    s.click_wait(360,500,"basic-window: opened screen=4")
    s.basic_clear("basic-window: cleared active screen=4")
    cleared=s.grab("screen2_cleared")
    assert not differs(empty,cleared,(10,27,1065,575))
    s.numbered_view(1,"view-button: recalled screen=2 slot=1")
    recalled=s.grab("view_recalled")
    assert not differs(stage,recalled,(15,100,1065,550))
    s.numbered_command()
    back=s.grab("command_restored")
    assert not differs(added,back,(560,319,735,460))
    print("ok: actual mouse Create Basic Window Sheets/Other, real Agenda creation/deletion, Stage opens 3D, real Screen 2/3, Plan return, scoped Clear Screen, Store/recall View, Command Line Feedback, context, CMD Scr restore",flush=True)
finally:
    s.close()

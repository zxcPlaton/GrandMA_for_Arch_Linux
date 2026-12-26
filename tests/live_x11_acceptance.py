"""Live X11 test of the actual console, no output-enabled flag and only a private authenticated display."""
from live_x11_driver import Desk
from PIL import ImageChops
import argparse,pathlib,time,json,re

parser=argparse.ArgumentParser(description="Synthetic native live X11 UI acceptance (no output device)")
parser.add_argument("binary",type=pathlib.Path)
parser.add_argument("xvfb",type=pathlib.Path)
parser.add_argument("output",type=pathlib.Path,help="new directory, never overwritten")
parser.add_argument("--tcp-loopback",action="store_true",help="only in isolated test environments with Unix sockets blocked")
args=parser.parse_args()
binary,xvfb,root=args.binary,args.xvfb,args.output.resolve()
report=[]
def note(name, **kwargs):
    item={'test':name,**kwargs};report.append(item);print(name,kwargs,flush=True)
def difference(a,b,roi):
    diff=ImageChops.difference(a.crop(roi).convert('RGB'), b.crop(roi).convert('RGB'))
    pixels=diff.get_flattened_data() if hasattr(diff,'get_flattened_data') else diff.getdata()
    return sum(1 for p in pixels if p != (0,0,0))

def changed_capture(desk,name,before,roi,timeout=8.0):
    # The action log precedes the software-rendered XPutImage. Under sustained
    # concurrent CPU load a fixed 200ms sleep can capture the old frame even
    # though the real action has completed. Never replay the action; require
    # the exact same visible-region difference before a bounded deadline.
    deadline=time.monotonic()+timeout
    while True:
        image=desk.grab(name)
        if difference(before,image,roi)>0:return image
        if time.monotonic()>=deadline:raise AssertionError(f'no actual visible ROI change: {name}')
        time.sleep(.10)

s=Desk(binary,xvfb,root,number=159,tcp_loopback=args.tcp_loopback)
try:
    s.create_command_sheets()
    for fx,addr,val in [(11,1,37),(22,2,65),(33,3,90)]:
        s.cmd(f'patch fixture {fx} at universe 1 address {addr} type dimmer')
        s.cmd(f'fixture {fx} at {val}')
    s.cmd('store cue 1')
    for _ in range(3):s.cmd('clear')
    s.cmd('go cue 1')
    s.cmd('window 3 dmx',please=(1040,570))
    note('actual Please submitted a Window command')
    # Sheet Options: actual DMX numeric Columns edited by physical Please, not typed Return.
    s.click(515,245,wait=.35);s.grab('dmx_dialog_initial')
    s.click_wait(623,310,'sheet: tab 1')
    s.click_wait(622,383,"'Columns' number editor opened")
    s.type('4');time.sleep(.4);s.click_wait(1040,570,'sheet-edit-commit: ok=1 DMX Sheet Columns: 4')
    s.click(703,281,wait=.4);s.grab('dmx_columns4')
    note('Please committed numeric DMX editor')
    s.cmd('fixture 11'); baseline=s.grab('baseline_all_cue_output')
    s.click_wait(1054,632,'console: Solo ->')
    solo1=s.grab('solo_fixture11')
    # Real pointer on fixture 22's second displayed row; no typed command between the clicks.
    s.click_wait(27,289,'fixture-select: row 1 fixture 22 -> ok=1')
    solo2=s.grab('solo_fixture22_clicked')
    s.click_wait(1054,632,'console: Solo ->')
    normal=s.grab('solo_off')
    # Pixel crops include just the independently addressed DMX cells, not command line or encoders.
    cells=[(514,274,570,290),(571,274,627,290),(628,274,684,290)]
    d1=[difference(baseline,solo1,r) for r in cells]
    d2=[difference(solo1,solo2,r) for r in cells]
    d3=[difference(baseline,normal,r) for r in cells]
    note('Solo key and fixture mouse selection affect live DMX cells',baseline_to_solo=d1,selection_change=d2,back_to_baseline=d3)
    assert d1[0]==0 and d1[1]>0 and d1[2]>0, d1
    assert d2[0]>0 and d2[1]>0 and d2[2]==0, d2
    assert d3==[0,0,0], d3
    # Fixture Sort really uses the user-entered selection order; the first row hit must be fixture 33.
    # Give the first sheet its compact-width headings using the actual grip.
    # At width 244 the full Dimmer heading fills the row. At 236 the
    # compact heading leaves room for the real, clickable Fixture Sort.
    s.drag_window(1,245,465,237,465)
    s.cmd('fixture 33 and 11')
    s.click_wait(193,262,'fixture-title-press: Fixture Sort: On ok=1')
    s.grab('fixture_sort')
    s.click_wait(25,275,'fixture-select: row 2 fixture 33 -> ok=1')
    selected=s.grab('fixture_selected')
    s.cmd('clear')
    # The receipt emitted before a repaint may leave precisely the prior
    # selected-row pixels in the first capture. Require a real changed row;
    # no extra Clear is sent and the original pixel assertion is unchanged.
    deadline=time.monotonic()+12
    while True:
        cleared=s.grab('fixture_clear')
        sel_diff=difference(selected,cleared,(4,268,247,290))
        if sel_diff>0:break
        assert time.monotonic()<deadline,sel_diff
        time.sleep(.25)
    note('fixture order and first Clear visible',changed_pixels=sel_diff)
    # Channel mask on raw address 1 must paint (and click) the address, despite owner fixture 11.
    s.cmd('channel 1')
    s.click(264,245,wait=.35);s.click_wait(334,310,'sheet: tab 1')
    s.click_wait(416,384,"'Enable Mask' -> 1")
    s.click(452,281,wait=.4)
    s.wait_log('channel-render: 1/3')
    s.grab('channel_raw_mask')
    s.click_wait(264,275,'channel-click: chan_id=0 addr=1 fixture=11 ok=1')
    note('raw-channel mask rendered and hit the intended owner')
    # Turn mask off; Display Channel Sort follows real selection order and wheel stays modal.
    s.click(264,245,wait=.35);s.click_wait(334,310,'sheet: tab 1');s.click_wait(416,384,"'Enable Mask' -> 0")
    s.click_wait(376,310,'sheet: tab 2');start=len(s.logs())
    for _ in range(16):s.click(406,360,button=5,wait=.10)
    time.sleep(.5)
    wheel_log=s.logs()[start:]
    scroll=max(int(n) for n in re.findall(r'sheet-wheel: scroll=(\d+)',wheel_log))
    assert 5<=scroll<=9,scroll
    assert 'channel-wheel:' not in wheel_log, 'wheel leaked through dialog'
    s.grab('channel_sort_dialog_last_page')
    s.click_wait(416,340+(9-scroll)*22,"'Channel Sort' -> 1")
    s.click(452,281,wait=.4);s.cmd('fixture 33 and 11')
    s.grab('channel_sort')
    s.click_wait(264,275,'channel-click: chan_id=0 addr=3 fixture=33 ok=1')
    note('Channel Sort live cell follows selection order; dialog boundary does not scroll underlying sheet')
    # New independent physical addressing: the first fader and the first action
    # button on page 2 are DIFFERENT executors. Exercise the visible sheet
    # press as well as independent stored assignments and actual DMX pixels.
    for _ in range(3):s.cmd('clear')
    for seq,address,level in [(9,221,66),(10,321,95)]:
        s.cmd(f'Fixture 11 At {level}')
        s.cmd(f'Store Sequence {seq} Cue 1')
        s.cmd(f'Assign Executor {address} Sequence {seq}')
        for _ in range(3):s.cmd('clear')
    s.cmd('page 2');s.cmd('window 1 playback big')
    s.click_wait(25,279,'playback-window: executor 221 Go seq=9 ok=1')
    fader=s.grab('physical_page2_fader1')
    s.cmd('window 1 action buttons');s.click_wait(193,262,'playback-window: Direct Action On')
    s.click_wait(25,279,'playback-window: executor 321 Go seq=10 ok=1')
    button=s.grab('physical_page2_button101')
    assert difference(fader,button,cells[0])>0, 'Different page-2 physical domains left the first DMX cell unchanged'
    s.click_wait(193,262,'playback-window: Direct Action Off')
    s.cmd('page 1')
    note('physical page2 fader1 vs button101 play different assigned sequences and levels')
    # The independent v2 format below is deliberately OLD: changing new physical
    # models must not reinterpret a saved legacy 30-slot page as the new 220-slot page.
    # Real page/slot action using our own synthetic, deliberately non-vendor show.
    page=root/'page.show'
    page.write_text('gma2port-show 2\ncue 1 1 fade=0 delay=0\nch 4 37\ncue 31 1 fade=0 delay=0\nch 5 65\n'+''.join(f'executor {i} "Slot {i}" seq={i} fader=1 on=0 button=Go\n' for i in range(1,61)))
    s.cmd('load page.show');s.create_command_sheets();s.cmd('window 1 playback big');s.cmd('page 2',please=(1040,570))
    s.grab('playback_page2_before')
    s.click_wait(25,279,'playback-window: executor 31 Go seq=31 ok=1')
    s.grab('playback_page2_go31')
    note('real Playback Big page 2 button started executor 31/sequence 31')
    s.cmd('window 1 action buttons');s.click_wait(193,262,'playback-window: Direct Action On')
    s.cmd('off sequence 31');s.click_wait(25,279,'playback-window: executor 31 Go seq=31 ok=1')
    s.grab('action_page2_go31')
    note('real Action Buttons page 2 used the same slot')
    s.cmd('window 3 stage');s.click_wait(577,262,'stage-bar: Follow ok=0');s.grab('stage_follow_refused')
    note('Stage Follow refused visibly rather than pretending to select all scenery')
    # Native 3D is deliberately separate from the measured original bar.
    # This still uses the real console and synthetic patch, no output flag.
    s.cmd('patch fixture 71 at universe 1 address 71 type dimmer')
    s.cmd('patch fixture 72 at universe 1 address 72 type dimmer')
    s.cmd('fixture 71 at 100')
    s.click_wait(529,276,'stage-3d: control=0 enabled=1 ok=1')
    viewport=(512,310,750,495)
    lit=s.grab('stage_native_3d')
    s.cmd('fixture 71 at 0')
    dark=changed_capture(s,'stage_native_dark',lit,viewport)
    s.cmd('fixture 71 at 100')
    fit=changed_capture(s,'stage_native_relit',dark,viewport)
    s.click_wait(627,399,'stage-3d: wheel zoom',button=4)
    zoomed=changed_capture(s,'stage_native_zoom',fit,viewport)
    start=len(s.logs())
    s.motion(615,409)
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XFlush(s.d);time.sleep(.12)
    s.motion(650,425)
    s.x.XFlush(s.d);time.sleep(.12)
    s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XFlush(s.d)
    s.wait_log('stage-3d: orbit drag',start=start)
    orbited=changed_capture(s,'stage_native_orbit',zoomed,viewport)
    s.click_wait(598,276,'stage-3d: control=2 enabled=1 ok=1')
    start=len(s.logs())
    s.motion(615,409)
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XFlush(s.d);time.sleep(.12)
    s.motion(650,425)
    s.x.XFlush(s.d);time.sleep(.12)
    s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XFlush(s.d)
    s.wait_log('stage-3d: pan drag',start=start)
    s.click_wait(701,276,'stage-3d: control=5 enabled=1 ok=1')
    s.grab('stage_native_fit')
    s.click_wait(735,276,'stage-3d: scenery visible=1')
    s.click_wait(735,276,'stage-3d: scenery visible=0')
    s.click_wait(529,276,'stage-3d: control=0 enabled=0 ok=1')
    note('Stage native perspective toggle, camera wheel, orbit/pan drag, fit, scenery toggle and plan return')
finally:
    (root/'live-results.json').write_text(json.dumps(report,indent=2))
    s.close()

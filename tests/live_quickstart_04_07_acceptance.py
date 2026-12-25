"""Physical desk tour: official quick start 04–07, with synthetic patch and disabled output."""
import argparse,pathlib,time,re
from live_x11_driver import Desk
from PIL import ImageChops
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("binary",type=pathlib.Path);p.add_argument("xvfb",type=pathlib.Path)
p.add_argument("output",type=pathlib.Path);p.add_argument("--tcp-loopback",action="store_true")
p.add_argument("--display-number",type=int,default=201)
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=a.display_number,tcp_loopback=a.tcp_loopback)
keys={"0":(934,510),"1":(934,458),"2":(973,458),"3":(1011,458),"4":(934,404),"5":(973,404),"6":(1011,404),"7":(934,351),"8":(973,351),"9":(1011,351),
      "+":(1051,351),"-":(1051,458),"Thru":(1051,404),"At":(1051,510),".":(973,510),"Please":(1030,560),"Clear":(830,344),"Store":(778,384),"Assign":(941,98),"Select":(830,112),"Channel":(940,258),"Time":(778,267),"Off":(880,112)}
numbered=False
def press(*labels):
    start=len(s.logs())
    if numbered:s.wing(True)
    for key in labels:s.click(*keys[key],wait=.15)
    if numbered:s.wing(False)
    return start
def field(row,value):
    s.click(448,240+45*row);s.type(str(value))
def drag(x1,y1,x2,y2):
    start=len(s.logs())
    s.xt.XTestFakeMotionEvent(s.d,0,x1,y1,0)
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XFlush(s.d);time.sleep(.12)
    s.xt.XTestFakeMotionEvent(s.d,0,x2,y2,0);s.x.XFlush(s.d);time.sleep(.12)
    s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XFlush(s.d)
    s.wait_log("window-drag: cell=1 end",start)
def capture(name):
    # The command response redraw precedes the next 25ms compute tick; on
    # debug builds the X11 paint can lag by another frame. Wait for steady pixels.
    time.sleep(.65)
    return s.grab(name)
def diff(a,b,region):
    return ImageChops.difference(a.crop(region).convert("RGB"),b.crop(region).convert("RGB")).getbbox() is not None
try:
    # Normal patch wizard. No typed desk commands anywhere in this tour.
    s.click_wait(993,57,"console: Setup -> Setup")
    s.click_wait(19,306,"Patch & Fixture Schedule")
    s.click_wait(77,281,"Add Fixture: choose a supported fixture type")
    s.click_wait(240,318,"Review fixture number and address")
    field(1,"Dim 1");field(2,40);field(3,0);field(4,1)
    s.click_wait(495,589,"Patched fixture batch count=40")
    s.click_wait(727,257,"Setup closed")
    s.click_wait(1230,478,"console: Screen 2 -> view 4");numbered=True
    s.click_wait(360,340,"basic-window: opened screen=4")
    s.numbered_menu(130,333,"type=Channel Sheet")
    capture("channel_sheet_initial")
    # DMX sheet is an independent screen; bytes are displayed from real in-memory frames.
    s.click_wait(1230,555,"console: Screen 3 -> view 5");numbered=True
    s.click_wait(360,340,"basic-window: opened screen=5")
    s.numbered_menu(247,333,"type=DMX")
    zero=capture("01_dmx_zero")
    start=press("1","At","At")
    s.wait_log('cmd: "1 At At " -> ok=1',start)
    full=capture("02_at_at_full")
    assert diff(zero,full,(10,45,1060,445)),"At At did not affect DMX pixels"
    start=press(".",".")
    s.wait_log('cmd: ".." -> ok=1',start)
    dot_zero=capture("03_double_dot_zero")
    assert not diff(zero,dot_zero,(10,45,1060,445)),"double-dot did not restore zero DMX"
    start=press("At","5","0","Please")
    s.wait_log('cmd: "At 50" -> ok=1',start)
    half=capture("04_half")
    assert diff(zero,half,(10,45,1060,445)) and diff(full,half,(10,45,1060,445))
    start=press("Clear");s.wait_log("console: Clear",start)
    first=capture("05_clear_selection")
    assert not diff(half,first,(10,45,1060,445)),"first Clear changed output"
    start=press("Clear");s.wait_log("prog=0",start)
    second=capture("06_clear_active")
    assert not diff(half,second,(10,45,1060,445)),"second Clear changed output"
    start=press("Clear");s.wait_log("console: Clear",start)
    third=capture("07_clear_all")
    assert not diff(zero,third,(10,45,1060,445)),"third Clear did not remove output"
    # Select ranges with physical Thru/+/- and relative +/- levels.
    start=press("1","Thru","1","0","+","2","0","At","2","0","Please");s.wait_log("-> ok=1",start)
    many=capture("07a_range_plus")
    start=press("1","Thru","1","0","+","2","0","-","5",".",".");s.wait_log("-> ok=1",start)
    excluded=capture("07b_range_minus")
    assert diff(many,excluded,(10,45,1060,445)) and diff(zero,excluded,(10,45,1060,445))
    start=press("5","At","+","3","0","Please");s.wait_log("-> ok=1",start)
    relative=capture("07c_relative_plus")
    assert diff(excluded,relative,(10,45,1060,445))
    start=press("5","At","-","5","0","Please");s.wait_log("-> ok=1",start)
    relzero=capture("07d_relative_minus")
    assert not diff(zero,relzero,(10,45,1060,445))
    start=press("Off","Channel","5","Please");s.wait_log("-> ok=1",start)
    # Hold the actual physical Clear button: it must complete all stages
    # before release, not rely on a synthetic command or three fake taps.
    start=press("1","At","At");s.wait_log('cmd: "1 At At " -> ok=1',start)
    s.wing(True);start=len(s.logs());s.xt.XTestFakeMotionEvent(s.d,0,*keys["Clear"],0)
    s.x.XSync(s.d,0);time.sleep(.35)
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XSync(s.d,0)
    s.wait_log("console: Clear hold -> programmer cleared",start,timeout=4)
    held=capture("07e_clear_held")
    assert not diff(zero,held,(10,45,730,445)),"hold Clear did not remove output"
    s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XSync(s.d,0);time.sleep(.2);s.wing(False)
    # Actual numeric key sequence and operator order; Store + empty Group button.
    s.click_wait(1230,478,"console: Screen 2 -> view 4");numbered=True
    # The Channel sheet has independent selection and programmer provenance
    # indicators; prove the real render distinguishes all four Clear states.
    channel_zero=capture("channel_zero")
    start=press("1","At","5","0","Please");s.wait_log('cmd: "1 At 50" -> ok=1',start)
    channel_active=capture("channel_active_selected")
    press("Clear");channel_deselected=capture("channel_active_unselected")
    press("Clear");channel_released=capture("channel_released")
    press("Clear");channel_cleared=capture("channel_fully_cleared")
    cell=(20,61,51,74)
    def color_count(img,rgb):
        tile=img.crop(cell).convert("RGB")
        return sum(px==rgb for px in (tile.get_flattened_data() if hasattr(tile,"get_flattened_data") else tile.getdata()))
    assert color_count(channel_active,(80,0,0))>0
    assert color_count(channel_deselected,(80,0,0))>0
    assert color_count(channel_released,(80,0,0))==0
    assert diff(channel_released,channel_cleared,cell)
    assert not diff(channel_zero,channel_cleared,cell)
    drag(1057,466,1057,258)
    capture("channel_sheet_resized")
    s.click_wait(360,350,"basic-window: opened screen=4")
    s.numbered_menu(223,284,"basic-window: tab=1")
    s.numbered_menu(598,333,"type=Group Grid")
    capture("08_group_pool_empty")
    start=press("5","+","7","+","9","+","1","1","Please")
    s.wait_log('cmd: "5 + 7 + 9 + 11" -> ok=1',start)
    press("Store")
    s.click_wait(46,310,"Stored Group 1")
    press("Assign","Assign")
    s.click_wait(46,310,"pool-edit: group 1")
    for _ in range(24):s.key("BackSpace")
    s.type("FOH Warm")
    s.wing(True);s.click_wait(*keys["Please"],"pool-edit-commit: ok=1 Group 1");s.wing(False)
    press("Clear")
    s.click_wait(46,310,"pool-click: row 0 (group 1)")
    capture("09_foh_group_recalled")
    press("Clear")
    # First normally empty executor on the mini executor panel is 202.
    # It must allocate a sequence only after Store/Please succeeds.
    s.numbered_command();numbered=False
    press("Select")
    s.click_wait(111,568,"workspace: select executor 202 (no Go)")
    start=press("2","0","At","4","0","Please");s.wait_log("-> 1 fixture",start)
    start=press("Store","Please");s.wait_log("Stored 1 cue(s)",start)
    capture("10_first_cue")
    press("Clear","Clear","Clear")
    start=press("2","0","At","8","0","Please");s.wait_log("-> 1 fixture",start)
    start=press("Store","Time","0","Time","0","Time","0","Time","0","Please");s.wait_log("Stored 1 cue(s)",start)
    press("Clear","Clear","Clear")
    capture("11_second_cue")
    # Go must be the actual executor playback button; compare actual DMX pixels.
    s.click_wait(111,724,"workspace: executor 202 key ok=1")
    s.click_wait(1230,555,"console: Screen 3 -> view 5");numbered=True
    cue1=capture("12_cue1_output")
    assert diff(zero,cue1,(10,45,1060,445))
    s.numbered_command();numbered=False
    s.click_wait(111,724,"workspace: executor 202 key ok=1")
    s.click_wait(1230,555,"console: Screen 3 -> view 5");numbered=True
    cue2=capture("13_cue2_output")
    assert diff(cue1,cue2,(10,45,1060,445))
    s.wing(True);s.click_wait(1045,57,"backup: opened")
    s.click(921,307)
    s.click_wait(981,610,"backup: save ok=1")
    saved=(s.root/"Untitled.show").read_text()
    assert "group 1 5 7 9 11" in saved and 'glabel 1 FOH Warm' in saved,saved
    cues={};current=None
    for line in saved.splitlines():
        toks=line.split()
        if toks and toks[0]=="cue":current=tuple(map(int,toks[1:3]));cues[current]={}
        elif toks and toks[0]=="v":cues[current][int(toks[1])]=float(toks[2])
    assert cues[(2,1)]=={20:40} and cues[(2,2)]=={20:80},cues
    timing=next(line for line in saved.splitlines() if line.startswith("cue 2 2 "))
    assert all(f"{field}=0" in timing for field in ("fade","delay","outfade","outdelay")),timing
    assert re.search(r'^executor 2 .*\bseq=2\b',saved,re.M),saved
    print("ok: physical GUI default Channel, At At, dot-dot, Clear stages, Group Store/Assign/recall, selected empty executor and two stored/played cues, GUI Backup Save")
finally:
    s.close()

"""Stage5 real Page, Universe and authored local Timecode X11 acceptance.

Fresh ordinary launch, synthetic local patch/cues, Create Basic Window via
actual mouse and physical controls. No native user show, output or device
flags. Real recorded actions are replayed only after explicit Timecode Go;
an actual DMX monitor provides visual equality with the manual cue.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil
import time
from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command,arch_server_command
from live_monitor_acceptance import fresh_frame
from live_control_color_acceptance import VIEW_ENUM,frame_command,center,box

def body(frame):
    x,y,w,h=frame
    return x,y+18,w,h-18

def legacy_pool_point(frame,n):
    x,y,w,h=body(frame)
    cols=max(1,w//86);rows=max(0,(h-15)//38)
    i=n-1;assert 0<=i<cols*rows
    c,r=i%cols,i//cols
    left=x+c*w//cols;right=x+(c+1)*w//cols
    return (left+right)//2,y+14+r*38+17

def measured_pool_rect(frame,physical):
    x,y,w,h=body(frame)
    cols=max(1,min(128,w//86));rows=max(1,min(128,h//55,4096//cols))
    assert 0<=physical<cols*rows
    c,r=physical%cols,physical//cols
    l=x+c*w//cols;rr=x+(c+1)*w//cols
    top=y+r*h//rows;bottom=y+(r+1)*h//rows
    return l+1,top+1,max(0,rr-l-3),max(0,bottom-top-3)

def timecode_slot_geometry(frame,n):
    r=measured_pool_rect(frame,n) # TCSP first header occupies physical0
    x,y,w,h=r;top=max(1,h//2);indexh=min(13,top)
    clock=(x+2,y+indexh+1,max(0,w-4),max(0,top-indexh-1))
    label=(x+1,y+top,w-2,max(0,h-top-1))
    assert h>=42 and w>=48
    gh=min(16,max(12,label[3]//2))
    generator=(label[0]+1,label[1]+label[3]-gh,label[2]-2,gh-1)
    return (x+2,y+1,w-4,indexh),clock,generator

def timeline_geometry(frame):
    x,y,w,h=body(frame)
    status_h=max(13,min(28,h//12));toolbar_h=max(16,min(30,h//10));ruler_h=max(14,min(24,h//12))
    status=(x+1,y+1,w-2,status_h)
    toolbar=(x+1,status[1]+status[3]+1,w-2,toolbar_h)
    controls={}
    for i,name in enumerate(("Record","Go","Pause","Stop","<",">","Zoom -","Zoom +")):
        l=toolbar[0]+i*toolbar[2]//8;rr=toolbar[0]+(i+1)*toolbar[2]//8
        controls[name]=(l+1,toolbar[1]+1,max(0,rr-l-2),toolbar[3]-2)
    left=max(45,min(min(190,w//2),w//4));ry=toolbar[1]+toolbar[3]+1
    ruler=(x+left+1,ry,max(0,w-left-2),ruler_h)
    track=(ruler[0],ry+ruler_h,ruler[2],max(0,y+h-ry-ruler_h-1))
    return status,controls,ruler,track

def dmx_cell(frame,address):
    x,y,w,h=body(frame)
    cols=20;cw=max(1,(w-10)//cols);row=(address-1)//cols;c=(address-1)%cols
    # Actual default 12px DMX readout with 16px rows. Read glyph itself,
    # away from first-row all-zero banner and other UI markers.
    return x+5+c*cw,y+20+row*16,min(cw,32),10

def same(a,b,r):
    return ImageChops.difference(a.crop(box(r)).convert("RGB"),b.crop(box(r)).convert("RGB")).getbbox() is None

def create(desk,screen,tab,item,label):
    desk.screen(screen)
    desk.click_wait(360,500 if screen==1 else 340,f"basic-window: opened screen={VIEW_ENUM[screen]}")
    if tab:desk.basic_tab(tab)
    desk.basic_item(item,f"basic-window: created cell=1 type={label}")
    return frame_command() if screen==1 else fresh_frame(screen)

def physical_select(desk,screen,n,absolute,expected_sequence):
    desk.screen(screen)
    if screen==1:
        desk.click_wait(843,91,"console: Select -> line='Select ")
        point=(31,568) if n==201 else (719,648)
    else:
        desk.wing(True);desk.overlay_key("Select","console: Select -> line='Select ");desk.wing(False)
        point=(34,610 if n==1 else 728)
    mark=len(desk.logs())
    desk.click_wait(*point,f"workspace: select executor {absolute} (no Go)")
    assert f"workspace: console selected sequence {expected_sequence}\n" in desk.logs()[mark:]

def parse_own(path):
    selected,clock,objects=None,None,{}
    ex={};active=None
    for line in path.read_text().splitlines():
        bits=shlex.split(line)
        if not bits:continue
        if bits[0]=="TIMECODE_STORE":
            assert bits[1:3]==["1","1"]
            selected,clock,count=map(int,bits[3:6]);assert count==1
        elif bits[0]=="timecode":
            slot=int(bits[1]);active=slot;objects[slot]={"name":bits[2],"native":int(bits[3]),"known":int(bits[4]),
                "source":int(bits[5]),"source_slot":int(bits[6]),"duration":int(bits[7]),"count":int(bits[8]),"events":[]}
        elif bits[0]=="event":
            assert active is not None
            objects[active]["events"].append(tuple([*map(int,bits[1:6]),float(bits[6])]))
        elif bits[0]=="END_TIMECODE_STORE":active=None
        elif bits[0]=="executor":
            fields=dict(s.split("=",1)for s in bits[3:] if "=" in s);ex[int(bits[1])]=(int(fields["seq"]),float(fields["fader"]))
    assert selected==1 and clock==8 and set(objects)=={1}
    obj=objects[1];assert obj["native"]==0 and obj["known"]==1 and obj["source"]==0 and obj["source_slot"]==0
    assert obj["duration"]>0 and obj["count"]==len(obj["events"])==2,obj
    e1,e2=obj["events"]
    assert e1[1:5]==(1,101,0,0) and e2[1:5]==(1,1,5,0),obj
    assert 0<=e1[0]<=e2[0]<=obj["duration"] and 0<e2[-1]<1
    assert ex[1][0]==1 and ex[101][0]==2 and ex[201][0]==3 and ex[441][0]==4,ex
    assert abs(ex[1][1]-e2[-1])<1e-8
    return obj,ex

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary",type=Path);parser.add_argument("xvfb",type=Path);parser.add_argument("output",type=Path)
    parser.add_argument("--display-number",type=int,default=486)
    parser.add_argument("--tcp-loopback",action="store_true");parser.add_argument("--arch-root",type=Path)
    parser.add_argument("--arch-native-server",action="store_true");parser.add_argument("--arch-x11",type=Path)
    a=parser.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/"package";(package/"bin").mkdir(parents=True)
    binary=package/"bin/gma2-port";shutil.copy2(a.binary,binary)
    binary_sha=hashlib.sha256(binary.read_bytes()).digest()
    session=root/"session";app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index("--chdir")+1]="/root"
    own=session/"stage5-recorded.show";own_client="/root/stage5-recorded.show" if a.arch_root else str(own)
    second=session/"stage5-reopened.show";second_client="/root/stage5-reopened.show" if a.arch_root else str(second)
    desk=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
        launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth="/root/auth" if server else None,
        env_overrides={"HOME":str(session),"XDG_DATA_HOME":str(session/"data")})
    try:
        # Distinct physical addresses and real patched universes.
        desk.cmd("Patch Fixture 1 At Universe 1 Address 21 Type Dimmer")
        desk.cmd("Patch Fixture 2 At Universe 3 Address 21 Type Dimmer")
        for seq,fx,value in ((1,2,45),(2,1,73),(3,2,61),(4,2,83)):
            for _ in range(3):desk.cmd("Clear")
            desk.cmd(f"Fixture {fx} At {value}");desk.cmd(f"Store Sequence {seq} Cue 1")
        for _ in range(3):desk.cmd("Clear")
        for number,seq in ((1,1),(101,2),(201,3),(441,4)):desk.cmd(f"Assign Executor {number} Sequence {seq}")
        pf=create(desk,2,1,11,"Pages Exec")
        uf=create(desk,3,1,17,"Universes")
        tf=create(desk,4,1,13,"Timecode Pool")
        sf=create(desk,5,1,14,"Timecode Slots Pool")
        vf=create(desk,6,4,14,"Timecode View")
        df=create(desk,1,0,1,"DMX")
        ids=desk.windows();assert set(ids)==set(range(1,7)) and len(set(ids.values()))==6

        def page(n,expected,ok=True):
            desk.screen(2)
            desk.click_wait(*legacy_pool_point(pf,n),f"page-pool: cell=0 ok={int(ok)} page={expected}")
        def universe(n):
            desk.screen(3)
            desk.click_wait(*legacy_pool_point(uf,n),f"universe-pool: cell=0 ok=1 universe={n}")
        def timeline(name,ok=True,selected=1):
            desk.screen(6)
            _,buttons,_,_=timeline_geometry(vf)
            desk.click_wait(*center(buttons[name]),f"timecode-window: cell=0 kind=2 ok={int(ok)} selected={selected}")
        def tc_slot(n,selected,ok=True):
            desk.screen(4)
            desk.click_wait(*center(measured_pool_rect(tf,n+2)),f"timecode-window: cell=0 kind=0 ok={int(ok)} selected={selected}")
        def dmx(name,condition=None):
            # Real dirty Console tick, then actual glyph. No screenshots of
            # private data; this entire desk/patch is generated synthetic.
            until=time.monotonic()+8
            while True:
                mark=len(desk.logs());desk.wait_log("tick:",mark)
                desk.screen(1);im=desk.grab(name)
                if condition is None or condition(im):return im
                if time.monotonic()>until:raise AssertionError("DMX glyph did not reach expected state: "+name)
        page(3,3);physical_select(desk,4,1,441,4)
        page(2,3,False);page(1,1)
        physical_select(desk,4,1,1,1);physical_select(desk,4,101,101,2);physical_select(desk,1,201,201,3)
        universe(3);universe(1)
        assert desk.windows()==ids
        zero=dmx("01-zero")
        cell=dmx_cell(df,21);neighbor=dmx_cell(df,22)

        # Real Store prefix and actual Timecode Pool object tile (header +
        # two source information cells are NOT recording slots).
        desk.screen(4);desk.wing(True);desk.overlay_key("Store","console: Store -> line='Store ");desk.wing(False)
        tc_slot(1,0);tc_slot(1,1)
        timeline("Record")
        desk.screen(4)
        desk.click_wait(34,783,"workspace: executor 101 key ok=1 Go cue 1")
        desk.click_wait(25,690,"shown=Executor master changed shown_ok=1")
        timeline("Stop")
        status,_,ruler,tracks=timeline_geometry(vf)
        recorded=desk.grab("02-recorded-timeline")
        timeline("Zoom +");zoomed=desk.grab("03-timeline-zoomed")
        assert not same(recorded,zoomed,ruler)
        timeline("Zoom -")
        manual=dmx("04-manual-cue",lambda im:not same(zero,im,cell) and same(zero,im,neighbor))
        desk.cmd("Off Executor 101")
        dmx("05-off-before-replay",lambda im:same(zero,im,cell) and same(zero,im,neighbor))
        # Change the recorded fader outside Record, so replay must restore
        # the distinct recorded authored level rather than just a log.
        desk.screen(4);desk.click_wait(55,690,"shown=Executor master changed shown_ok=1")
        mark=len(desk.logs());timeline("Go")
        desk.wait_log("timecode-event: page=1 executor=101 action=0 ok=1",mark)
        desk.wait_log("timecode-event: page=1 executor=1 action=5 ok=1",mark)
        replay=dmx("06-replayed-cue",lambda im:same(manual,im,cell) and same(zero,im,neighbor))
        assert not same(zero,replay,cell);timeline("Stop")

        # Actual source generator slot8, local clock changes while running,
        # and freezes on explicit Stop. No external SMPTE/MIDI source.
        desk.screen(5);index,clock_rect,generator=timecode_slot_geometry(sf,8)
        desk.click_wait(*center(index),"timecode-window: cell=0 kind=1 ok=1 selected=1")
        initial=desk.grab("07-slot8-stopped")
        desk.click_wait(*center(generator),"timecode-window: cell=0 kind=1 ok=1 selected=1")
        time.sleep(.65);running=desk.grab("08-slot8-running")
        assert not same(initial,running,clock_rect)
        desk.click_wait(*center(generator),"timecode-window: cell=0 kind=1 ok=1 selected=1")
        stopped=desk.grab("09-slot8-stopped-again")
        time.sleep(.65);assert same(stopped,desk.grab("10-slot8-frozen"),clock_rect)
        # Save while a local generator is active, then real Load. Authored
        # events/selected slot persist, transient running states do not.
        desk.click_wait(*center(generator),"timecode-window: cell=0 kind=1 ok=1 selected=1")
        desk.screen(1);desk.cmd("Save "+own_client)
        original=parse_own(own)
        mark=len(desk.logs());desk.cmd("Load "+own_client)
        time.sleep(.55);desk.screen(5);reset=desk.grab("11-reloaded-generator-reset")
        assert same(initial,reset,clock_rect)
        time.sleep(.5);assert same(reset,desk.grab("12-reloaded-generator-stopped"),clock_rect)
        assert "timecode-event:" not in desk.logs()[mark:]
        # Paused/stopped runtime stays stopped; neither Save nor Load plays.
        desk.screen(1);desk.cmd("Save "+second_client)
        assert parse_own(second)==original
        ticks=re.findall(r"(?m)^tick: .*? frames=(\d+)",desk.logs())
        assert ticks and all(int(v)==0 for v in ticks)
        assert hashlib.sha256(binary.read_bytes()).digest()==binary_sha
        assert set(desk.windows())==set(ids)
        print("PASS: real PagesExec and Universe selections; Timecode slot8 generator, Record manual physical button/fader, actual DMX cue replay, sparse page/no aliases, own Save/Load stopped; frames=0")
        (root/"result.json").write_text(json.dumps({"result":"PASS","physical_pages":True,"universes":True,
            "recorded_physical_events":2,"actual_dmx_replay":True,"slot_generator_reset":True,"own_roundtrip":True,
            "output_frames":0},sort_keys=True)+"\n")
    finally:desk.close()

if __name__=="__main__":main()


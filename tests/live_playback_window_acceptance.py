"""PLAY / WING / BUTT real independent-window action acceptance.

Ordinary launch, real Create Basic Window menu, generated dimmer cues and
independent physical page-2 fader1/button101. No real show, output or device
flags. Actual shared DMX glyphs compare to independently programmed values.
The current fader-pane body is a readout, NOT an interactive level control:
prove its refusal, then exercise the separate physical fader and verify both
pane tracks follow it. Do not silently count that as in-pane fader support.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil
import time

from live_x11_driver import Desk
from live_pages_timecode_acceptance import create,dmx_cell,same
from live_control_color_acceptance import VIEW_ENUM,center
from live_monitor_acceptance import save_view
from live_release_view_acceptance import launch_command,arch_server_command


def geometry(frame,kind,index=0):
    # Shared production playback_cell_rect / playback_cell_button geometry.
    x,y,w,h=frame;y+=18;h-=18
    cell_h={"PLAY":48,"WING":26,"BUTT":30}[kind]
    cols=max(1,(w-8)//74);row,col=divmod(index,cols)
    cx=x+5+74*col;cy=y+16+row*cell_h+(row*cols//5)*3
    ch=cell_h-4;bh=min(14,max(6,ch//3))
    assert cy+ch<=y+h
    return {"cell":(cx,cy,70,ch),"button":(cx+2,cy+2,66,bh),
            "fader":(cx+3,cy+bh+5,8,max(1,ch-bh-8)),
            "direct":(x+w-102,y+2,96,12)}


def parse_executors(path):
    result={}
    for line in path.read_text().splitlines():
        if line.startswith("executor "):
            bits=shlex.split(line);fields=dict(s.split("=",1) for s in bits[3:] if "=" in s)
            result[int(bits[1])]=(int(fields["seq"]),float(fields["fader"]))
    return result


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("binary",type=Path);p.add_argument("xvfb",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--display-number",type=int,default=493);p.add_argument("--expected-sha")
    p.add_argument("--tcp-loopback",action="store_true");p.add_argument("--arch-root",type=Path)
    p.add_argument("--arch-native-server",action="store_true");p.add_argument("--arch-x11",type=Path)
    a=p.parse_args();root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/"package";(package/"bin").mkdir(parents=True)
    binary=package/"bin/gma2-port";shutil.copy2(a.binary,binary)
    sha=hashlib.sha256(binary.read_bytes()).hexdigest()
    if a.expected_sha:assert sha==a.expected_sha
    session=root/"session";app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index("--chdir")+1]="/root"
    desk=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
        launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth="/root/auth" if server else None,
        env_overrides={"HOME":str(session),"XDG_DATA_HOME":str(session/"data")})
    try:
        def cmd(s):desk.screen(1);return desk.cmd(s)
        def clear():
            for _ in range(3):cmd("Clear")
        for fx,addr in [(1,21),(2,22),(3,23)]:cmd(f"Patch Fixture {fx} At Universe 1 Address {addr} Type Dimmer")
        df=create(desk,1,0,1,"DMX")
        definitions={"PLAY":(2,1,"Playback Big"),"WING":(3,2,"Playback Small"),"BUTT":(4,0,"Action Buttons")}
        frames={k:create(desk,screen,3,item,label) for k,(screen,item,label) in definitions.items()}
        rects={k:geometry(f,k) for k,f in frames.items()}
        ids=desk.windows();assert len(set(ids.values()))==len(ids) and all(n in ids for n in (1,2,3,4))
        cells=[dmx_cell(df,n) for n in (21,22,23)]
        def eq(im,reference,indices=(0,1,2)):return all(same(im,reference,cells[i]) for i in indices)
        def dmx(name,pred=None):
            deadline=time.monotonic()+12
            while True:
                mark=len(desk.logs());desk.wait_log("tick:",mark);desk.screen(1)
                im=desk.grab(name)
                if pred is None or pred(im):return im
                assert time.monotonic()<deadline,"DMX mismatch: "+name
        def pane(kind,name):desk.screen(definitions[kind][0]);return desk.grab(name)
        def pane_click(kind,region,needle):
            desk.screen(definitions[kind][0]);desk.click_wait(*center(rects[kind][region]),needle)
        def pane_after(kind,name,region,before):
            deadline=time.monotonic()+12
            while True:
                mark=len(desk.logs());desk.wait_log("tick:",mark);im=pane(kind,name)
                if not same(im,before,rects[kind][region]):return im
                assert time.monotonic()<deadline,"Pane did not repaint: "+kind+" "+name
        clear();zero=dmx("01-clear")
        cmd("Fixture 1 At 64");fader_ref=dmx("02-reference-fader",lambda im:not eq(im,zero,(0,)) and eq(im,zero,(1,2)))
        cmd("Store Sequence 1 Cue 1");clear();dmx("03-cleared-after-store",lambda im:eq(im,zero))
        cmd("Fixture 2 At 78");button_ref=dmx("04-reference-button",lambda im:not eq(im,zero,(1,)) and eq(im,zero,(0,2)))
        cmd("Store Sequence 2 Cue 1");clear();dmx("05-cleared-after-store",lambda im:eq(im,zero))
        # Distinct page-2 physical namespaces. Page1 remains an independent
        # empty fader/button, and fixture3 is an unaddressed sentinel.
        cmd("Assign Executor 221 Sequence 1");cmd("Assign Executor 321 Sequence 2");cmd("Page 1")
        pane_click("PLAY","button","playback-window: executor 1 has no sequence")
        dmx("06-page1-no-alias",lambda im:eq(im,zero));cmd("Page 2")
        pane_click("PLAY","button","playback-window: executor 221 Go seq=1 ok=1")
        dmx("07-PLAY-go",lambda im:eq(im,fader_ref))
        cmd("Off Executor 221");dmx("08-PLAY-off",lambda im:eq(im,zero))
        pane_click("WING","button","playback-window: executor 221 Go seq=1 ok=1")
        dmx("09-WING-go",lambda im:eq(im,fader_ref))
        # Direct Action defaults OFF. Hit outside the editor's middle third;
        # no Go and no implicit sequence reassignment is allowed.
        desk.screen(4);cx,cy,cw,ch=rects["BUTT"]["cell"]
        desk.click_wait(cx+6,cy+ch//2,"playback-window: press refused, direct_action=0")
        dmx("10-BUTT-disarmed",lambda im:eq(im,fader_ref))
        pane_click("BUTT","direct","playback-window: Direct Action On")
        pane_click("BUTT","cell","playback-window: executor 321 Go seq=2 ok=1")
        both=dmx("11-BUTT-go",lambda im:eq(im,fader_ref,(0,2)) and eq(im,button_ref,(1,)))
        pane_click("BUTT","direct","playback-window: Direct Action Off")
        # Exact limitation in current production: the visible pane fader
        # track follows the shared executor but a left body click is refused.
        # This assertion is not a waiver nor a fake in-pane fader pass.
        for kind in ("PLAY","WING"):
            pane_click(kind,"fader","playback-window: body press ignored (not the button)")
            dmx("12-"+kind+"-readout-no-action",lambda im:eq(im,both))
        full={k:pane(k,"13-"+k+"-full") for k in ("PLAY","WING")}
        # Use the actual physical page-2 fader1, separate from the window pane.
        desk.screen(4);desk.click_wait(34,690,"shown=Executor master changed shown_ok=1")
        half=dmx("14-shared-fader-reduced",lambda im:not eq(im,both,(0,)) and not eq(im,zero,(0,)) and eq(im,both,(1,2)))
        for kind in ("PLAY","WING"):pane_after(kind,"15-"+kind+"-fader-follows", "fader",full[kind])
        # Verify exact independent manual reference for the saved physical
        # level (the save is an actual UI operation, not a direct state read).
        path=session/"playbacks.show";client="/root/playbacks.show" if a.arch_root else str(path)
        reopened=session/"reopened.show";client2="/root/reopened.show" if a.arch_root else str(reopened)
        for kind,(screen,_,_) in definitions.items():
            desk.screen(screen);save_view(desk,screen,1,kind)
        cmd("Save "+client);saved=parse_executors(path)
        assert saved[221][0]==1 and saved[321][0]==2 and 0<saved[221][1]<1 and saved[321][1]==1,saved
        assert 1 not in saved or saved[1][0]==0
        assert 101 not in saved or saved[101][0]==0
        cmd("Off Executor 221");dmx("16-fader-off-button-held",lambda im:eq(im,button_ref))
        cmd(f"Fixture 1 At {64*saved[221][1]:.6f}")
        dmx("17-independent-half-reference",lambda im:eq(im,half));clear()
        dmx("18-clear-while-button-running",lambda im:eq(im,button_ref))
        # Switching named Views must restore the real pane layout, with
        # distinct XIDs and the running button's existing shared DMX state.
        for kind,(screen,_,label) in definitions.items():
            desk.screen(screen);desk.click_wait(360,500,f"basic-window: opened screen={VIEW_ENUM[screen]}")
            desk.basic_clear(f"basic-window: cleared active screen={VIEW_ENUM[screen]}")
            desk.numbered_view(1,f"view-button: recalled screen={screen} slot=1")
            assert desk.windows()[screen]==ids[screen]
        dmx("19-views-recalled-no-action",lambda im:eq(im,button_ref))
        cmd("Load "+client);dmx("20-reloaded-stopped",lambda im:eq(im,zero))
        cmd("Page 2");pane_click("PLAY","button","playback-window: executor 221 Go seq=1 ok=1")
        dmx("21-reloaded-fader-retains-level",lambda im:eq(im,half,(0,)) and eq(im,zero,(1,2)))
        cmd("Off Executor 221")
        pane_click("WING","button","playback-window: executor 221 Go seq=1 ok=1")
        dmx("22-reloaded-WING-go",lambda im:eq(im,half,(0,)) and eq(im,zero,(1,2)))
        pane_click("BUTT","direct","playback-window: Direct Action On")
        pane_click("BUTT","cell","playback-window: executor 321 Go seq=2 ok=1")
        dmx("23-reloaded-BUTT-go",lambda im:eq(im,half))
        pane_click("BUTT","direct","playback-window: Direct Action Off")
        cmd("Off Executor 221");cmd("Off Executor 321");dmx("24-final-stopped",lambda im:eq(im,zero))
        cmd("Save "+client2);assert parse_executors(reopened)==saved
        assert desk.windows()==ids
        ticks=re.findall(r"(?m)^tick: .*? frames=(\d+)",desk.logs());assert ticks and all(int(v)==0 for v in ticks)
        assert hashlib.sha256(binary.read_bytes()).hexdigest()==sha
        result={"result":"PASS_SUPPORTED_ACTIONS","elf_sha256":sha,"panes":["PLAY","WING","BUTT"],
                "physical_page":2,"independent_slots":[221,321],"physical_fader_level":saved[221][1],
                "pane_fader_input":"explicitly refused (readout only); physical fader updates both tracks",
                "direct_action_off_refused":True,"view_recall_and_own_roundtrip":True,
                "dmx_independent_pixel_checks":True,"tick_receipts":len(ticks),"output_frames":0,"xids_retained":len(ids)}
        (root/"result.json").write_text(json.dumps(result,indent=2)+"\n")
        print(json.dumps(result),flush=True)
    finally:desk.close()


if __name__=="__main__":main()

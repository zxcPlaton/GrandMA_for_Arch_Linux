"""Permanent Color Picker / CSEC / CBAR / EBAR real X11 acceptance.

Ordinary no-arguments launch in a clean private profile. Synthetic fixtures,
cue authoring and actual Create Basic Window mouse navigation. No real show,
output protocol, or lighting/network/device request. --color-only can verify
COLW before the three shared control windows are integrated.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import time

from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_monitor_acceptance import fresh_frame, save_view

VIEW_ENUM = {1: 0, 2: 4, 3: 5, 4: 6, 5: 2, 6: 3}


def inset(r, n):
    x, y, w, h = r
    return x+n, y+n, max(0,w-2*n), max(0,h-2*n)


def sub(r,x,y,w,h):
    rx,ry,rw,rh=r
    a=max(0,min(rw,x));b=max(0,min(rh,y))
    c=max(0,min(rw,x+w));d=max(0,min(rh,y+h))
    return rx+a,ry+b,max(0,c-a),max(0,d-b)


def split(r,i,n,horizontal=True):
    x,y,w,h=r
    if horizontal:
        a=w*i//n;b=w*(i+1)//n
        return x+a,y,b-a,h
    a=h*i//n;b=h*(i+1)//n
    return x,y+a,w,b-a


def center(r):
    x,y,w,h=r
    assert w>0 and h>0,r
    return x+w//2,y+h//2


def box(r):
    x,y,w,h=r
    return x,y,x+w,y+h


def frame_command():
    # Current measured 1280x800 Command workspace before any user pane:
    # 1114/1877 width and y326..735 of the 1111 reference client.
    aw=1280
    w=aw*1114//1877
    top=round(800*326/1111)
    bottom=round(800*735/1111)
    area_w=w-2;area_h=bottom-top-2
    gap=max(1,area_w//60)
    return 1+gap,top+1,area_w-2*gap,area_h*4//5


def col_geometry(frame,page):
    x,y,w,h=frame
    th=max(16,min(max(16,min(40,h//3)),w*28//600))
    font=max(8,min(13,th//3))
    top=sub(frame,0,0,w,th)
    title_w=w*383//600
    buttons=sub(top,title_w,0,w-title_w,th)
    body=inset(sub(frame,0,th,w,h-th),1)
    area=inset(body,2)
    notice_h=max(11,font+4)
    content=sub(area,0,0,area[2],area[3]-notice_h)
    if page==0:
        fields_h=min(content[3]//4,font*2+5)
        content=content[:3]+(content[3]-fields_h,)
    label_h=min(content[3]//4,font+6)
    controls=sub(content,0,label_h,content[2],content[3]-label_h)
    palette=inset(sub(controls,0,0,controls[2]*79//100,controls[3]),2)
    brightness=inset(sub(controls,controls[2]*79//100,0,controls[2]*10//100,controls[3]),2)
    q=inset(sub(controls,controls[2]*89//100,0,controls[2]-controls[2]*89//100,controls[3]),2)
    fa=sub(controls,0,0,controls[2]*89//100,controls[3])
    faders=[]
    for i in range(9):
        col=split(fa,i,9);faders.append(inset(col,min(4,col[2]//5)))
    rods=[]
    for row in range(12):
        strip=split(content,row,12,False)
        rods.append([inset(split(strip,col,4),max(1,min(strip[3]//4,3))) for col in range(4)])
    arrows=min(26,max(8,content[2]//14))
    raw_rows=sub(content,arrows,0,content[2]-2*arrows,content[3])
    raw_visible=max(1,min(16,raw_rows[2]//max(38,font*5)))
    raw=[]
    for i in range(raw_visible):
        cell=split(raw_rows,i,raw_visible)
        raw.append(sub(cell,cell[2]//4,font*3,max(2,cell[2]//2),cell[3]-font*3-2))
    def menu(count,index):
        mw=min(area[2],max(110,buttons[2]*2//3))
        m=sub(area,area[2]-mw,0,mw,min(area[3],count*max(22,th)))
        return inset(split(m,index,count,False),1)
    return {"body":body,"palette":palette,"brightness":brightness,"q":q,
            "linked":inset(split(buttons,0,3),1),"page":inset(split(buttons,1,3),1),
            "engine":inset(split(buttons,2,3),1),"faders":faders,"rods":rods,"raw":raw,"menu":menu}


def parse_cues(path):
    cues={};key=None
    for line in path.read_text().splitlines():
        bits=line.split()
        if bits[:1]==["cue"]:
            key=int(bits[1]),int(bits[2]);cues[key]={}
        if bits[:1]==["a"]:
            assert key is not None
            cues[key][int(bits[1]),bits[2]]=float(bits[3])
    return cues


def color_values(cues,seq,cue):
    return [cues[seq,cue].get((1,a),0.) for a in ("red","green","blue","white")]


def same(a,b,region):
    return ImageChops.difference(a.crop(box(region)).convert("RGB"),b.crop(box(region)).convert("RGB")).getbbox() is None


def create(desk,screen,index,label):
    desk.screen(screen) if screen!=1 else desk.select_window(1)
    desk.click_wait(360,500 if screen==1 else 340,f"basic-window: opened screen={VIEW_ENUM[screen]}")
    desk.basic_tab(4)
    desk.basic_item(index,f"basic-window: created cell=1 type={label}")
    frame=frame_command() if screen==1 else fresh_frame(screen)
    x,y,w,h=frame
    captured=desk.grab(f"{screen}-{label.lower().replace(' ','-')}-created")
    title_x=x+w*34//100 if label=="Command Wing Bar" else x
    title_w=w//5 if label=="Command Wing Bar" else w//3
    pixels=captured.crop((title_x,y,title_x+title_w,y+22)).convert("RGB").getdata()
    assert sum(color==(0,0,127) for color in pixels)>100,label
    return frame


def color_gate(desk,session):
    desk.cmd("Patch Fixture 1 At Universe 1 Address 1 Type RGBW")
    desk.cmd("Patch Fixture 2 At Universe 1 Address 20 Type Dimmer")
    for _ in range(3):desk.cmd("Clear")
    frame=create(desk,1,3,"Color Picker")
    page=0

    def g():return col_geometry(frame,page)
    def click_at(point,ok=True):
        return desk.click_wait(*point,f"color-window: cell=0 ok={int(ok)}")
    def press(r,ok=True):return click_at(center(r),ok)
    def choice(which,count,index):
        press(g()[which]);press(g()["menu"](count,index))
    def show_page(index):
        nonlocal page
        choice("page",5,index);page=index
    def store(cue):desk.cmd(f"Store Sequence 12 Cue {cue}")

    # The window has a real palette before selection, but application must
    # refuse rather than invent a fixture, dimmer, or default color output.
    press(g()["palette"],False)
    desk.cmd("Fixture 1")
    r=g()["palette"]
    click_at((r[0]+(r[2]-1)//3,r[1]+1))
    store(1)
    # Link actual HSB encoders; turn the original physical Command encoder 0
    # clockwise, not a simulated click into the popup.
    choice("linked",4,1)
    desk.click_wait(153,180,"color-window: encoder=0 ok=1")
    store(2)
    show_page(4)
    desk.grab("color-permanent-optical-faders")
    r=g()["faders"][6];x=r[0]+r[2]//2
    mark=len(desk.logs())
    desk.motion(x,r[1]+1);desk.xt.XTestFakeButtonEvent(desk.d,1,1,0);desk.x.XFlush(desk.d);time.sleep(.12)
    desk.motion(x,r[1]+(r[3]-1)//2);desk.x.XFlush(desk.d);time.sleep(.18)
    desk.xt.XTestFakeButtonEvent(desk.d,1,0,0);desk.x.XFlush(desk.d)
    desk.wait_log("color-window: cell=0 ok=1",mark)
    store(3)
    show_page(2)
    desk.grab("color-permanent-raw-faders")
    # RGBW built-in has actual declared Blue/Green/Red/White, sorted by
    # canonical spelling. Dimmer is never a fabricated raw MixColor channel.
    r=g()["raw"][3]
    click_at((r[0]+r[2]//2,r[1]))
    store(4)
    show_page(3)
    rods=desk.grab("color-permanent-predefined")
    press(g()["rods"][0][3]) # mathematically defined 0deg, saturated primary red
    store(5)
    show_page(1)
    press(g()["body"],False) # no vendor gel data
    show_page(0)
    press(g()["q"],False)
    choice("engine",3,2)
    press(g()["palette"],False) # no fabricated ColorWheel mapping
    choice("engine",3,0)
    desk.cmd("Fixture 1 Thru 2")
    press(g()["palette"],False) # mixed unsupported dimmer selection: no partial mix
    desk.cmd("Fixture 1")
    store(6)
    show_page(3)
    desk.cmd("Save color-controls.show")
    path=session/"color-controls.show"
    cues=parse_cues(path)
    c1,c2,c3,c4,c5,c6=[color_values(cues,12,i) for i in range(1,7)]
    assert c1[0]<4 and c1[1]>97 and c1[2]<4 and c1[3]==0.,c1
    assert c2[1]>97 and c2[2]>c1[2]+10 and c2[3]==0.,(c1,c2)
    assert 47<=c3[0]<=53 and abs(c3[1]-c2[1])<.01 and abs(c3[2]-c2[2])<.01,c3
    assert c4[:3]==c3[:3] and c4[3]==100.,c4
    assert c5==[100.,0.,0.,0.] and c6==c5,(c5,c6)
    # Independent numbered window with its own Color page; named View recall
    # must recover actual per-window settings, not the Command pane's page.
    frame2=create(desk,2,3,"Color Picker")
    layout=col_geometry(frame2,0)
    press(layout["page"]);press(layout["menu"](5,4))
    view_faders=desk.grab("color-numbered-faders-before-view")
    save_view(desk,2,1,"Color faders")
    layout=col_geometry(frame2,4)
    press(layout["page"]);press(layout["menu"](5,3))
    view_rods=desk.grab("color-numbered-rods")
    assert not same(view_faders,view_rods,layout["body"])
    desk.numbered_view(1,"view-button: recalled screen=2 slot=1")
    recalled=desk.grab("color-numbered-faders-recalled")
    # Compare stable palette/body above the notice (last response may differ).
    x,y,w,h=layout["body"];assert same(view_faders,recalled,(x,y,w,h-20))
    desk.select_window(1)
    command_rods=desk.grab("color-command-rods-before-restart")
    desk.wait_log("working-layout: save ok=1")
    desk.restart();desk.wait_log("working-layout: restored six screens")
    desk.cmd("Load color-controls.show")
    restored=desk.grab("color-command-rods-restored")
    # Own show was saved before the numbered pane was created; its own scope
    # should preserve the recorded Command COLW mode, not a new HSB default.
    for row in (0,3,6,9,11):
        for r in g()["rods"][row]:
            assert same(command_rods,restored,r),(row,r)
    desk.cmd("Save color-roundtrip.show")
    assert parse_cues(session/"color-roundtrip.show")==cues
    return {"permanent_color_picker_real_create":True,"mouse_hsb_and_linked_encoder":True,
            "optical_fader_drag":True,"actual_raw_white_only":True,"predefined_primary":True,
            "unsupported_and_mixed_refusal_no_mutation":True,"named_view_and_own_show_roundtrip":True}


def controls_gate(desk,session):
    # Integration-specific log/geometry for CSEC/CBAR/EBAR. Implemented below
    # using the same real control windows; --color-only does not depend on them.
    desk.select_window(1)
    desk.cmd("Patch Fixture 3 At Universe 1 Address 40 Type SPOT")
    for seq,cue,level in ((20,1,25),(20,2,60),(21,1,45),(22,1,80)):
        desk.cmd("Fixture 2 At "+str(level))
        desk.cmd(f"Store Sequence {seq} Cue {cue}")
        for _ in range(3):desk.cmd("Clear")
    desk.cmd("Assign Executor 1 Sequence 20")
    desk.cmd("Assign Executor 101 Sequence 21")
    desk.cmd("Assign Executor 201 Sequence 22")
    desk.cmd("Select Executor 1")
    desk.cmd("Go Executor 201")
    # Screen2 from own show may not carry the named view's transient window;
    # use fresh hosts 3,4,5 rather than changing user-created pane geometry.
    csec=create(desk,3,5,"Command Section")
    # Relative CSEC measured 13% header, left 60% selected cue/Master/XFade,
    # whose lower region is split into two halves, each 52% fader + 3 keys.
    def selected_geometry(host):
        x,y,w,h=host;left=(x,y,w*60//100,h);cue_h=h*33//100
        lower=sub(left,0,cue_h,left[2],left[3]-cue_h)
        out=[]
        for i in range(2):
            col=split(lower,i,2);fw=col[2]*52//100
            fader=inset(sub(col,0,0,fw,col[3]),1);keys=sub(col,fw,0,col[2]-fw,col[3])
            out.append((fader,[inset(split(keys,k,3,False),1) for k in range(3)]))
        return out
    th=max(16,min(max(16,min(54,csec[3]//3)),csec[3]*13//100))
    host=inset(sub(csec,0,th,csec[2],csec[3]-th),1)
    selected=selected_geometry(host)
    # Match the actual semantic action and success, not merely any generic
    # click log. Verify selected cue advance/back and Off via response.
    for r,action,response in (
        (selected[0][0],5,"Selected executor master changed"),
        (selected[0][1][1],10,"Go cue 1"),
        (selected[0][1][2],7,"Go cue 2"),
        (selected[1][1][1],8,"Go cue 1"),
        (selected[0][1][0],9,"Off Sequence 20")):
        mark=len(desk.logs())
        desk.click_wait(*center(r),f"control-window: kind=0 action={action} ok=1")
        desk.wait_log("shown="+response,mark)
    desk.grab("csec-selected-controls")
    # CSEC Manual Time controls are explicitly unsupported, not synthetic
    # edits to timer/other master/fixture state.
    x,y,w,h=host;desk.click_wait(x+w*70//100,y+h//2,"control-window: kind=0 action=14 ok=0")
    # CBAR true faders 1..6 and buttons 101..106. Select pending + each
    # distinct title hits actual physical addresses; 201 remains unrelated.
    wing=create(desk,4,6,"Command Wing Bar")
    x,y,w,h=wing;left=sub(wing,0,0,w*197//600,h)
    fh=max(9,left[3]*8//100);half=left[3]*55//100
    rows=(sub(left,0,fh,left[2],half-fh),sub(left,0,half+fh,left[2],left[3]-half-fh))
    for row,number in ((0,1),(1,101)):
        desk.type("Select ")
        card=inset(split(rows[row],0,6),1);title=inset(sub(card,0,0,card[2],max(9,card[3]//5)),1)
        desk.click_wait(*center(title),f"workspace: select executor {number} (no Go)")
    desk.grab("cbar-selected-button101")
    # EBAR dynamic attribute tabs and genuine precision/encoder turns.
    desk.select_window(1)
    desk.cmd("Fixture 3 At Pan 30")
    ebar=create(desk,5,7,"Encoder Bar")
    # The synthetic SPOT profile carries actual PAN/TILT/RGB/DIM; RGBW
    # and Dimmer add no extra types. Three declared tabs, no phantom Gobo,
    # Beam, Focus, Control or Shapers.
    x,y,w,h=ebar;th=max(16,min(max(16,min(54,h//3)),h*16//100))
    host=inset(sub(ebar,0,th,w,h-th),1)
    tab_h=host[3]*31//100
    tab=sub(host,0,0,host[2],tab_h)
    desk.click_wait(*center(split(tab,1,3)),"control-window: kind=2 action=20 ok=1")
    rem=sub(host,0,tab_h,host[2],host[3]-tab_h)
    mode_h=rem[3]*51//100
    fields=sub(rem,0,mode_h,rem[2],rem[3]-mode_h)
    field=split(fields,0,4);width=field[2]*73//100
    value=inset(sub(field,0,0,width,field[3]),1)
    precision=inset(sub(field,width,0,field[2]-width,field[3]),1)
    desk.click_wait(*center(split(precision,1,3,False)),"control-window: kind=2 action=22 ok=1")
    desk.click_wait(*center(value),"control-window: kind=2 encoder-turn=0",button=4)
    desk.grab("ebar-pan-one-step")
    desk.select_window(1);desk.cmd("Store Sequence 24 Cue 1");desk.cmd("Save control-color-final.show")
    final=session/"control-color-final.show";cues=parse_cues(final)
    assert abs(cues[24,1][3,"pan"]-31.)<1.e-6,cues[24,1]
    executors={int(n):(int(seq),float(fader)) for n,seq,fader in re.findall(r"^executor (\d+) .*?seq=(\d+) fader=([\d.]+)",final.read_text(),re.M)}
    assert executors[1][0]==20 and .45<executors[1][1]<.55
    assert executors[101][0]==21 and executors[201][0]==22
    return {"csec_actual_selected_actions":True,"cbar_distinct_physical_selection":True,"ebar_actual_pan_precision_turn":True}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary",type=Path);parser.add_argument("xvfb",type=Path);parser.add_argument("output",type=Path)
    parser.add_argument("--display-number",type=int,default=484);parser.add_argument("--tcp-loopback",action="store_true")
    parser.add_argument("--arch-root",type=Path);parser.add_argument("--arch-x11",type=Path);parser.add_argument("--arch-native-server",action="store_true")
    parser.add_argument("--expected-sha");parser.add_argument("--color-only",action="store_true")
    a=parser.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/"package";(package/"bin").mkdir(parents=True)
    elf=package/"bin/gma2-port";shutil.copy2(a.binary,elf)
    digest=hashlib.sha256(elf.read_bytes()).hexdigest()
    if a.expected_sha:assert digest==a.expected_sha,(digest,a.expected_sha)
    session=root/"session";app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index("--chdir")+1]="/root"
    desk=Desk(elf,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,
              xvfb_argv=server,xvfb_auth="/root/auth" if server else None,
              env_overrides={"HOME":str(session),"XDG_DATA_HOME":str(session/"data")})
    try:
        result={"sha256":digest,"ordinary_no_args":True,"arch_xvfb":a.arch_native_server,"color_only":a.color_only}
        result.update(color_gate(desk,session))
        if not a.color_only:result.update(controls_gate(desk,session))
        assert hashlib.sha256(elf.read_bytes()).hexdigest()==digest
        (root/"results.json").write_text(json.dumps(result,indent=2)+"\n")
        print(json.dumps(result,indent=2),flush=True)
    finally:desk.close()


if __name__=="__main__":main()

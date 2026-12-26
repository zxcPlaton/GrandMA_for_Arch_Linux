"""Real, local-only system windows gate on an ordinary no-arguments Arch X11 launch.

Creates STAT, DBUG, STAW, PERF through visible basic-window menu. Uses synthetic
patch/playback and genuine command feedback, filters, selected detail, status
scroll, real timing redraw history, display-only Pause, named View/settings
persistence. Tests never enable output or contact MA devices.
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
from live_control_color_acceptance import VIEW_ENUM, center, box


def clamp(a, lo, hi):
    return min(max(a, lo), hi)


def geometry(frame, kind, opened=-1):
    x, y, w, h = frame
    font = clamp(h // 24, 10, 16)
    rh = font + 5
    th = min(h, clamp(w // 16, 22, 50))
    body = (x + 2, y + th + 2, max(0, w - 4), max(0, h - th - 4))
    bx, by, bw, bh = body
    sw = min(bw // 5, clamp(w // 20, 16, 34))
    sh = min(bh // 5, clamp(h // 14, 18, 34))
    result = {"frame": frame, "title": (x, y, w, th), "body": body, "rh": rh}
    if kind == 3:
        btn_w = min(w // 4, max(54, w // 9))
        result.update({"pause": (x + w - 2*btn_w, y, btn_w, th), "mode": (x + w - btn_w, y, btn_w, th)})
        return result
    top = by
    bottom = by + bh
    if kind == 0:
        rows = (bx, by, max(0, bw - sw - 1), bh)
        height = bh
    else:
        if kind == 2:
            fh = min(max(0, bh // 5), rh + 5)
            filters = [(bx + bw*i//4, by, bx + bw*(i+1)//4 - (bx + bw*i//4) - 1, fh) for i in range(4)]
            top += fh + 1
            header = (bx, top, max(0, bw-sw), min(rh,max(0,bottom-top)))
            top += header[3]
            detail_h = min(max(0,bottom-top)//4,h//5)
            detail = (bx,bottom-detail_h,bw,detail_h)
            bottom -= detail_h + 2
            result.update({"filters": filters, "header": header, "detail": detail})
            if opened >= 0:
                a = filters[opened]
                menu_w = min(bw,max(135,a[2]))
                menu_y = a[1]+a[3]+1
                menu = (clamp(a[0],bx,bx+bw-menu_w),menu_y,menu_w,max(0,(by+bh-menu_y)//rh*rh))
                result["menu_row"] = lambda i: (menu[0],menu[1]+i*rh,menu[2],rh)
        height = max(0,bottom-top-sh-1)
        rows = (bx, top, max(0,bw-sw-1), height)
    result["rows"] = rows
    result["row"] = lambda i: (rows[0],rows[1]+i*rh,rows[2],rh)
    sx = bx+bw-sw
    result.update({"up": (sx,top,sw,min(sh,height)),
                   "down": (sx,top+max(0,height-sh),sw,min(sh,height))})
    return result


def same(a,b,r):
    return ImageChops.difference(a.crop(box(r)).convert("RGB"),b.crop(box(r)).convert("RGB")).getbbox() is None


def count(image,r,pixel):
    return sum(c==pixel for c in image.crop(box(r)).convert("RGB").getdata())


def create(desk, screen, index, label):
    desk.screen(screen)
    desk.click_wait(360,340,f"basic-window: opened screen={VIEW_ENUM[screen]}")
    desk.basic_tab(5)
    desk.basic_item(index,f"basic-window: created cell=1 type={label}")
    frame=fresh_frame(screen)
    g=geometry(frame,0)
    capture=desk.grab(f"{screen}-{label.lower().replace(' ','-')}-created")
    assert count(capture,g["title"],(0,0,127))>100,label
    return frame


def exercise(desk,session):
    status=create(desk,2,1,"Desk Status")
    monitor=create(desk,3,8,"System Monitor")
    messages=create(desk,4,3,"Message Center")
    perf=create(desk,5,5,"Performance")
    sg,mg,cg,pg=(geometry(r,i) for i,r in enumerate((status,monitor,messages,perf)))

    def snapshot(screen,name):
        desk.screen(screen)
        return desk.grab(name)

    status_before=snapshot(2,"desk-status-empty")
    monitor_before=snapshot(3,"system-monitor-before-commands")
    messages_before=snapshot(4,"message-center-before-commands")
    # Actual production command path populates one shared runtime journal and
    # updates real executor/fixture counts. No injected diagnostic rows.
    desk.select_window(1)
    desk.cmd("Patch Fixture 1 At Universe 1 Address 1 Type Dimmer")
    desk.cmd("Fixture 1 At 25")
    desk.cmd("Store Sequence 12 Cue 1")
    desk.cmd("Assign Executor 1 Sequence 12")
    desk.cmd("Go Executor 1")
    desk.cmd("Go Executor 999",ok=False)
    time.sleep(1.25)
    status_after=snapshot(2,"desk-status-playing")
    # Executor section follows Version, Memory and Disk in actual local
    # status window. On stock Arch these two kernel resource rows are valid.
    # Check count-bearing rows, not process CPU/clock changes.
    assert not same(status_before,status_after,sg["row"](13)) or not same(status_before,status_after,sg["row"](14))
    def press(kind,r,ok=True,button=1):
        desk.click_wait(*center(r),f"system-window: kind={kind} cell=0 ok={int(ok)}",button=button)
    press(0,sg["down"])
    scrolled=desk.grab("desk-status-scrolled")
    assert not same(status_after,scrolled,sg["rows"])
    press(0,sg["up"])

    monitor_after=snapshot(3,"system-monitor-real-commands")
    assert not same(monitor_before,monitor_after,mg["rows"])
    messages_after=snapshot(4,"message-center-real-commands")
    assert not same(messages_before,messages_after,cg["rows"])
    # Actual successful commands are green new entries; the rejected Go is
    # amber warning. The dropdown lists <Any>, Error, Info, Warning.
    assert count(messages_after,cg["rows"],(50,196,50))>0
    assert count(messages_after,cg["rows"],(192,128,32))>0
    press(2,cg["filters"][2])
    press(2,geometry(messages,2,2)["menu_row"](3))
    filtered=desk.grab("message-center-warning-only")
    assert count(filtered,cg["rows"],(50,196,50))==0
    assert count(filtered,cg["rows"],(192,128,32))>0
    assert not same(messages_after,filtered,cg["filters"][2])
    press(2,cg["row"](0))
    detail=desk.grab("message-center-selected-detail")
    assert not same(filtered,detail,cg["detail"])
    # Named View settings survive a real Store and recall. Ignore changing
    # journal rows: only the category filter button must round-trip exactly.
    save_view(desk,4,1,"Warnings")
    press(2,cg["filters"][2]);press(2,geometry(messages,2,2)["menu_row"](0))
    all_rows=desk.grab("message-center-any")
    assert not same(filtered,all_rows,cg["filters"][2])
    desk.numbered_view(1,"view-button: recalled screen=4 slot=1")
    recalled=desk.grab("message-center-warning-view-recalled")
    assert same(filtered,recalled,cg["filters"][2])

    # The chart is instrumented from the engine's actual tick/draw durations.
    # Pause must freeze ONLY its own snapshot while the event loop, commands,
    # other windows and new timing samples continue.
    realtime=snapshot(5,"performance-realtime")
    assert count(realtime,pg["body"],(24,24,95))>100 # real graph grid
    press(3,pg["pause"])
    paused=desk.grab("performance-paused")
    start=len(desk.logs())
    desk.select_window(1)
    desk.cmd("Fixture 1 At 50")
    desk.cmd("Store Sequence 12 Cue 2")
    desk.cmd("Go Executor 1")
    time.sleep(1.2)
    desk.wait_log("tick:",start)
    paused_later=snapshot(5,"performance-paused-engine-continued")
    assert same(paused,paused_later,pg["body"]),"Pause did not freeze the local chart"
    assert desk.focus()==desk.win
    press(3,pg["mode"])
    draw_paused=desk.grab("performance-draw-paused")
    assert not same(paused_later,draw_paused,pg["body"])
    press(3,pg["pause"])
    time.sleep(.8)
    draw_running=desk.grab("performance-draw-running")
    assert not same(draw_paused,draw_running,pg["body"])
    assert count(draw_running,pg["body"],(160,0,0))>0,"No actual measured local paint duration"

    # Save+restart through actual application and recall persisted independent
    # window settings. The bounded local diagnostics journal is runtime-only;
    # a native MA message history is not fabricated or imported.
    desk.select_window(1);desk.cmd("Save system-observe.show")
    assert (session/"system-observe.show").is_file()
    desk.wait_log("working-layout: save ok=1")
    desk.restart();desk.wait_log("working-layout: restored six screens")
    desk.cmd("Load system-observe.show")
    restored_messages=snapshot(4,"message-center-filter-restored")
    assert same(filtered,restored_messages,cg["filters"][2])
    restored_perf=snapshot(5,"performance-draw-mode-restored")
    assert same(draw_running,restored_perf,pg["mode"])
    frame_counts=re.findall(r"^tick: .*?frames=(\d+)",desk.logs(),re.M)
    assert frame_counts and set(frame_counts)=={"0"},"Unexpected physical output counter"
    return {"actual_status_counts":True,"system_monitor_live_command_feedback":True,"message_severity_filter_and_detail":True,
            "named_view_filter_roundtrip":True,"real_measured_local_draw_history":True,"pause_display_only":True,
            "working_profile_and_own_show_settings":True,"no_physical_output":True}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary",type=Path);parser.add_argument("xvfb",type=Path);parser.add_argument("output",type=Path)
    parser.add_argument("--display-number",type=int,default=486);parser.add_argument("--tcp-loopback",action="store_true")
    parser.add_argument("--arch-root",type=Path);parser.add_argument("--arch-x11",type=Path);parser.add_argument("--arch-native-server",action="store_true")
    parser.add_argument("--expected-sha")
    args=parser.parse_args()
    root=args.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/"package";(package/"bin").mkdir(parents=True)
    elf=package/"bin/gma2-port";shutil.copy2(args.binary,elf)
    digest=hashlib.sha256(elf.read_bytes()).hexdigest()
    if args.expected_sha:assert digest==args.expected_sha,(digest,args.expected_sha)
    session=root/"session";app=launch_command(package,session,args);server=arch_server_command(session,args)
    if args.arch_root:app[app.index("--chdir")+1]="/root"
    desk=Desk(elf,args.xvfb,session,number=args.display_number,tcp_loopback=args.tcp_loopback,launch_argv=app,launch_cwd=session,
              xvfb_argv=server,xvfb_auth="/root/auth" if server else None,
              env_overrides={"HOME":str(session),"XDG_DATA_HOME":str(session/"data"),"TZ":"UTC"})
    try:
        result={"sha256":digest,"ordinary_no_args":True,"arch_xvfb":args.arch_native_server,"system_windows_real_create":True}
        result.update(exercise(desk,session))
        assert hashlib.sha256(elf.read_bytes()).hexdigest()==digest
        (root/"results.json").write_text(json.dumps(result,indent=2)+"\n")
        print(json.dumps(result,indent=2),flush=True)
    finally:desk.close()


if __name__=="__main__":main()

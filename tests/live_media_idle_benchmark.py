"""Sequential, exact-ELF X11 A/B benchmark of six mapped static media hosts.

Fresh synthetic PNG only; no physical output, network media, or user files.
Measures actual application CPU ticks from its own descendant process (when
accessible) and real X11 command receipt time at identical UI geometry.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import time

from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import hardware
from live_pages_timecode_acceptance import create
from live_agenda_media_acceptance import (synthetic_png, image_slot, citp_layout,
    pixel_layout, click, color_checks, sample_colors, video_square, EXPECTED_COLORS)


def descendant_app(pid):
    """Find only the test process spawned by Desk, never scan other apps."""
    seen=set();todo=[pid]
    while todo:
        p=todo.pop()
        if p in seen:continue
        seen.add(p)
        try:
            if Path(f'/proc/{p}/comm').read_text().strip()=='gma2-port':return p
            todo.extend(map(int,Path(f'/proc/{p}/task/{p}/children').read_text().split()))
        except (OSError,ValueError):pass
    return None


def own_ticks(pid):
    try:
        fields=Path(f'/proc/{pid}/stat').read_text().rsplit(')',1)[1].split()
        return int(fields[19]),int(fields[11])+int(fields[12]) # starttime, utime+stime
    except (OSError,ValueError,IndexError):return None


def idle_cpu(desk):
    pid=descendant_app(desk.app.pid)
    if pid is None:return None
    tick_hz=os.sysconf('SC_CLK_TCK');results=[]
    for _ in range(3):
        a=own_ticks(pid);t=time.monotonic();time.sleep(2);b=own_ticks(pid);elapsed=time.monotonic()-t
        if not a or not b or a[0]!=b[0] or b[1]<a[1]:return None
        results.append(round((b[1]-a[1])*100/(tick_hz*elapsed),2))
    return {'samples_percent_of_one_core':results,'median_percent_of_one_core':statistics.median(results)}


def measure(desk,label):
    # All named physical native windows are actually mapped; focus Command.
    desk.screen(1);assert set(desk.windows())==set(range(1,7))
    assert all(desk.geometry(n)==(0,0,1280,800) for n in range(1,7))
    time.sleep(1)
    cpu=idle_cpu(desk);latencies=[]
    # Real hardware-independent command entry through normal keyboard path.
    # Same command, 5 trials, no retried/dropped events accepted as successes.
    for i in range(5):
        start=time.monotonic();desk.cmd('Clear');latencies.append(round(time.monotonic()-start,4))
    return {'phase':label,'native_hosts':6,'geometry':[1280,800],
            'idle_app_cpu':cpu,'command_seconds':latencies,
            'median_command_seconds':statistics.median(latencies)}


def run(a,binary,out,display):
    out.mkdir();package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    copy=package/'bin/gma2-port';shutil.copy2(binary,copy)
    digest=hashlib.sha256(copy.read_bytes()).hexdigest()
    png=package/'shows/synthetic-bench.png';synthetic_png(png);source_hash=hashlib.sha256(png.read_bytes()).hexdigest()
    session=out/'session'
    desk=Desk(copy,a.xvfb,session,number=display,tcp_loopback=True,
        launch_argv=launch_command(package,session,a),launch_cwd=package,
        xvfb_argv=arch_server_command(session,a),xvfb_auth='/root/auth',
        env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    try:
        cf=create(desk,2,4,1,'CITP Video Viewer');cl=citp_layout(cf)
        pf=create(desk,3,4,15,'VPU Pixel Mapper View');pl=pixel_layout(pf)
        imf=create(desk,4,1,5,'Images')
        desk.screen(5);desk.screen(6)
        # Same six windows, no providers in phase 1.
        desk.screen(2);blank=desk.grab('citp-no-source')
        assert sample_colors(blank,video_square(cl['video']))!=EXPECTED_COLORS
        baseline=measure(desk,'no_source')
        # Explicit source selection, no file or provider inferred from UI.
        desk.screen(4);hardware(desk,'Store');desk.click(*image_slot(imf,1))
        desk.type('/opt/shows/synthetic-bench.png');desk.key('Return',wait=.4)
        desk.wait_log('image-pool: import slot=1 ok=1');desk.click(*image_slot(imf,1))
        desk.screen(2);click(desk,cl['Options'],'media-window: kind=citp cell=0 ok=1')
        modal=citp_layout(cf,True);click(desk,modal['Use Image'],'media-window: kind=citp cell=0 ok=1')
        click(desk,modal['Close'],'media-window: kind=citp cell=0 ok=1')
        click(desk,cl['Start'],'media-window: kind=citp cell=0 ok=1')
        color_checks(desk.grab('citp-static'),video_square(cl['video']))
        desk.screen(3);click(desk,pl['Setup'],'media-window: kind=pixel cell=0 ok=1')
        click(desk,pl['Add Area'],'media-window: kind=pixel cell=0 ok=1')
        click(desk,pl['Add Output'],'media-window: kind=pixel cell=0 ok=1')
        click(desk,pl['Use Image'],'media-window: kind=pixel cell=0 ok=1')
        # The default 8x8 output creates the same quadrant colors in every
        # interior fourth of the area, both before and after the patch.
        pl=pixel_layout(pf,True);color_checks(desk.grab('pixel-static'),pl['area_rect'])
        static=measure(desk,'static_local_image')
        logs=desk.logs();assert set(re.findall(r'frames=(\d+)',logs))=={'0'}
        assert hashlib.sha256(copy.read_bytes()).hexdigest()==digest
        assert hashlib.sha256(png.read_bytes()).hexdigest()==source_hash
        return {'binary_sha256':digest,'actual_gui':True,'hardware_output_flags':[],
                'source_sha256':source_hash,'phases':[baseline,static]}
    finally:desk.close()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('before',type=Path);p.add_argument('after',type=Path)
    p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=548);p.add_argument('--arch-root',type=Path,required=True)
    a=p.parse_args();a.tcp_loopback=True;a.arch_native_server=True;a.arch_x11=None
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    results=[]
    for i,(label,binary) in enumerate((('before',a.before),('after',a.after))):
        evidence=run(a,binary.resolve(),out/label,a.display_number+i);evidence['variant']=label
        results.append(evidence);(out/f'{label}.json').write_text(json.dumps(evidence,indent=2)+'\n')
    assert results[0]['source_sha256']==results[1]['source_sha256']
    assert results[0]['binary_sha256']!=results[1]['binary_sha256']
    (out/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    print(json.dumps(results,indent=2))

if __name__=='__main__':main()

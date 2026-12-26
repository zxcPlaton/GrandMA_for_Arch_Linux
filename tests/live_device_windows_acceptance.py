"""Actual RDM and MA Dimmer Network no-configured-source X11 acceptance.

Only an ordinary synthetic no-arguments launch. This deliberately does not
open a socket or device, discover responders, configure NDP, or emit DMX.
The independent model gate supplies actual typed synthetic observations;
this gate verifies production Create, read-only view controls, no-source
refusals and persisted local presentation settings.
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
from live_layout_acceptance import make_window, center
from live_monitor_acceptance import save_view


def same(a,b,r):
    x,y,w,h=r
    return ImageChops.difference(a.crop((x,y,x+w,y+h)).convert('RGB'),b.crop((x,y,x+w,y+h)).convert('RGB')).getbbox() is None


def await_title(s,expected,rect,name,equal=True):
    # X geometry/command logs can settle before the rendered frame does.
    # Require the exact expected comparison, with a bounded real repaint.
    until=time.monotonic()+12
    while time.monotonic()<until:
        capture=s.grab(name)
        if same(expected,capture,rect)==equal:return capture
        time.sleep(.10)
    raise AssertionError(f'Expected title repaint not observed: {name}')


def geom(frame,rdm=True):
    x,y,w,h=frame
    th=max(18,min(w*50//1600,max(18,min(50,h//3))))
    font=max(9,min(16,th//3+2));rowh=font+6
    arrow=min(28,max(12,th//2));body=(x+2,y+th+2,w-4,max(0,h-rowh-th-3))
    bx,by,bw,bh=body
    if rdm:
        edges=[76,88,100]
    else:
        edges=[57,67,77,92,100]
    buttons=[]
    for a,b in zip(edges,edges[1:]):buttons.append((x+w*a//100+1,y+1,w*b//100-w*a//100-2,th-2))
    header=(bx,by,bw-arrow,min(th,bh))
    return {'title':(x,y,w,th),'buttons':buttons,'body':body,'rowh':rowh,'header':header,
            'row':(bx+12,by+(th if rdm else 0)+rowh//2)}


def dropdown(g,which,index):
    bx,by,bw,bh=g['body'];buttons=g['buttons'];rowh=g['rowh']
    count=5 if which==0 else 3
    w=min(bw,max(150,buttons[0][2]+buttons[1][2]));h=min(bh,count*rowh)
    return bx+bw-w//2,by+(2*index+1)*h//(2*count)


def run(s,session):
    frame=make_window(s,2,0,6,'RDM');g=geom(frame)
    initial=s.grab('rdm-no-configured-source')
    s.click_wait(*g['row'],'device-window: kind=rdm cell=0 ok=0 RDM backend unavailable')
    def choice(which,index):
        s.click(*center(g['buttons'][which]));s.click_wait(*dropdown(g,which,index),'device-window: kind=rdm cell=0 ok=1 RDM display filter changed')
    choice(0,3);choice(1,2)
    x,y,w,h=g['header'];s.click_wait(x+w//6,y+h//2,'device-window: kind=rdm cell=0 ok=1 RDM column sort changed',button=3)
    selected=await_title(s,initial,g['title'],'rdm-local-alert-sensor-settings',False)
    save_view(s,2,1,'RDM local display options')
    choice(0,0);choice(1,0)
    await_title(s,selected,g['title'],'rdm-local-options-changed',False)
    s.numbered_view(1,'view-button: recalled screen=2 slot=1')
    await_title(s,selected,g['title'],'rdm-local-options-view-recalled')
    frame2=make_window(s,3,5,4,'Network Dimmer');n=geom(frame2,False)
    initial2=s.grab('ndp-no-configured-source')
    s.click_wait(*n['row'],'device-window: kind=ndp cell=0 ok=0 MA NDP / dimMA backend unavailable')
    s.click_wait(*center(n['buttons'][1]),'device-window: kind=ndp cell=0 ok=0 Confirm Errors requires supported MA NDP connection; no command sent')
    def view():s.click_wait(*center(n['buttons'][0]),'device-window: kind=ndp cell=0 ok=1 MA Dimmer Network view changed')
    def readout():s.click_wait(*center(n['buttons'][2]),'device-window: kind=ndp cell=0 ok=1 MA Dimmer Network readout changed')
    view();view();readout();readout();readout()
    selected2=await_title(s,initial2,n['title'],'ndp-local-log-consumption-options',False)
    save_view(s,3,1,'Network Dimmer local display')
    view();readout();await_title(s,selected2,n['title'],'ndp-local-options-changed',False)
    s.numbered_view(1,'view-button: recalled screen=3 slot=1')
    assert same(selected2,s.grab('ndp-local-options-view-recalled'),n['title'])
    s.screen(1);s.cmd('Save device-panes.show')
    assert (session/'device-panes.show').is_file()
    s.wait_log('working-layout: save ok=1')
    before_restart=re.findall(r'^tick: .*?frames=(\d+)',s.logs(),re.M);assert before_restart and set(before_restart)=={'0'}
    s.restart();s.wait_log('working-layout: restored six screens');s.cmd('Load device-panes.show')
    s.screen(2);await_title(s,selected,g['title'],'rdm-local-options-show-reloaded')
    s.screen(3);await_title(s,selected2,n['title'],'ndp-local-options-show-reloaded')
    frames=re.findall(r'^tick: .*?frames=(\d+)',s.logs(),re.M);assert frames and set(frames)=={'0'}
    return {'rdm_real_create_and_local_filters':True,'ndp_real_create_and_local_readouts':True,
            'explicit_no_source_and_remote_action_refusal':True,'named_view_v9_and_own_show_presentation':True,'no_physical_output':True}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=531);p.add_argument('--tcp-loopback',action='store_true')
    p.add_argument('--arch-root',type=Path);p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true');p.add_argument('--expected-sha');a=p.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/'package';(package/'bin').mkdir(parents=True);elf=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),elf)
    digest=hashlib.sha256(elf.read_bytes()).hexdigest()
    if a.expected_sha: assert digest==a.expected_sha,(digest,a.expected_sha)
    session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index('--chdir')+1]='/root'
    s=Desk(elf,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,
           xvfb_argv=server,xvfb_auth='/root/auth' if server else None,env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    try:
        result=run(s,session);result['sha256']=digest;(root/'result.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)
    finally:s.close()


if __name__=='__main__':main()

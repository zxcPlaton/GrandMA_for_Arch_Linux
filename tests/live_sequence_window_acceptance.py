"""Actual X11 Create Basic Window Sequence Content/Tracking and stored edit.

Uses only a fresh synthetic show; no hardware protocol/output flags or native
vendor media. The visible editor must mutate only the targeted stored cue,
not the programmer, another cue/sequence, or a different window's settings.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--display-number',type=int,default=484)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path)
p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true')
a=p.parse_args()
out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
package=out/'package';(package/'bin').mkdir(parents=True)
binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
digest=hashlib.sha256(binary.read_bytes()).hexdigest()
session=out/'session'
cmd=launch_command(package,session,a);server=arch_server_command(session,a)
s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
       launch_argv=cmd,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
       env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})

def frame():
    # One real first-created window in a 1280x800 secondary client.
    width=1280*1622//1877;area_w=width-2;area_h=int(800*.7309)-2
    gap=max(1,area_w//60)
    return 1+gap,1,area_w-2*gap,area_h*4//5

def toolbar(i):
    x,y,w,_=frame()
    return x+(2*i+1)*w//16,y+18+18+11

def cell(row,col):
    x,y,w,_=frame();label=min(170,max(54,w//4));cw=min(95,max(45,w//7))
    return x+label+cw*col+cw//2,y+18+58+18*row+9

def click(p,kind,button=1):
    s.click_wait(*p,f'sequence-sheet: {kind}',button=button)

def differ(im1,im2,roi):
    return ImageChops.difference(im1.crop(roi).convert('RGB'),im2.crop(roi).convert('RGB')).getbbox() is not None

def edit(p,kind,value):
    click(p,kind,3);s.type(str(value));mark=len(s.logs());s.key('Return',wait=.2)
    s.wait_log('sequence-sheet: edit ok=1',mark)

def create(n,index,name):
    s.screen(n);s.click_wait(360,340,'basic-window: opened')
    s.basic_item(index,f'type={name}')

def snapshot(path):
    data={};active=None
    for line in path.read_text().splitlines():
        toks=line.split()
        if toks and toks[0]=='cue':active=(int(toks[1]),int(toks[2]));data[active]={}
        if toks and toks[0]=='v' and active:data[active][int(toks[1])]=float(toks[2])
    return data

try:
    s.cmd('Patch Fixture 11 At Universe 1 Address 11 Type Dimmer')
    s.cmd('Patch Fixture 12 At Universe 1 Address 12 Type Dimmer')
    for seq,cue,fx,level in [(12,1,11,30),(12,2,12,50),(23,1,11,81)]:
        s.cmd(f'Fixture {fx} At {level}');s.cmd(f'Store Sequence {seq} Cue {cue}')
        for _ in range(3):s.cmd('Clear')
    s.cmd('Assign Executor 1 Sequence 12');s.cmd('Assign Executor 2 Sequence 23')
    s.cmd('Select Executor 1');s.cmd('Go Executor 1')
    create(2,3,'Sequence Content')
    current=s.grab('content-current');click(toolbar(4),'content')
    next_cue=s.grab('content-manual-next')
    assert differ(current,next_cue,(30,20,800,140))
    click(toolbar(5),'content')
    tracking_content=s.grab('content-tracked')
    # In manual cue 2, first row inherited Fixture11, second row directly stored Fixture12.
    assert differ(next_cue,tracking_content,(30,76,500,130))
    edit(cell(1,0),'content',64)
    edited=s.grab('content-edited')
    assert differ(tracking_content,edited,(185,95,290,118))
    click(toolbar(1),'content') # Not Linked, choose actual Executor1
    click(cell(0,0),'content')
    # Store view captures the window's manual link and tracking settings.
    s.wing(True);s.overlay_key('Store',"console: Store -> line='Store ");s.wing(False)
    s.numbered_view(1,'view-button: store dialog screen=2 slot=1')
    s.type('Synthetic content');s.key('Return',wait=.3)
    s.wait_log('view-button: stored screen=2 slot=1')
    create(3,5,'Sequence Tracking');before=s.grab('tracking-linked-sequence12')
    edit(cell(1,1),'tracking',72)
    s.cmd('Select Executor 2')
    different=s.grab('tracking-linked-sequence23')
    assert differ(before,different,(30,20,800,140))
    s.screen(2);pinned=s.grab('content-pinned-sequence12')
    click(toolbar(0),'content') # last Go link, then selected
    click(toolbar(0),'content')
    assert differ(pinned,s.grab('content-switched-selected'),(30,20,800,140))
    s.numbered_view(1,'view-button: recalled screen=2 slot=1')
    recalled=s.grab('content-recalled-pinned')
    assert differ(pinned,recalled,(25,20,800,70)) is False
    s.screen(1);path=session/'sequence-edit.show'
    client='/root/sequence-edit.show' if a.arch_root else str(path)
    s.cmd('Save '+client)
    values=snapshot(path)
    assert values[(12,1)][11]==30 and values[(12,2)][12]==72 and values[(23,1)][11]==81,values
    assert 11 not in values[(12,2)],values
    assert hashlib.sha256(binary.read_bytes()).hexdigest()==digest
    (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'actual_mouse_basic_window':True,'content_stored_edit':64,'tracking_stored_edit':72,'linked_executor_scope':True,'view_recall':True,'hardware_output_flags':[]},indent=2)+'\n')
    print('PASS: Sequence Content, Tracking, stored cell edits, independent links, named View and own Save')
finally:
    s.close()

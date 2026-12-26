"""Actual X11 Layout Pool/View acceptance using a fresh synthetic show.

Real GUI menu creation and hardware Store/Copy/Delete; actual Layout View
selection, lasso, Setup drag, zoom/pan, Link Selected/fixed and View recall.
Own-show persistence and restart checked through the normal application
entry point. No user/vendor shows or hardware output flags.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shlex
import shutil
import time

from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command


def same(a,b,region):
    return ImageChops.difference(a.crop(region).convert('RGB'),b.crop(region).convert('RGB')).getbbox() is None


def center(r):
    x,y,w,h=r
    return x+w//2,y+h//2


def image_rect(r):
    x,y,w,h=r
    return x,y,x+w,y+h


def workspace(desk):
    # Derive from the live native client's actual size and documented
    # compact-screen proportions. Every host has independent geometry.
    _,_,w,h=desk.geometry()
    aw=min(w,h*1877//1111)
    return 1,1,aw*1622//1877-2,int(h*.7309)-2


def first_frame(desk):
    x,y,w,h=workspace(desk)
    gap=max(1,w//60)
    return x+gap,y,max(90,w-2*gap),max(56,h*4//5)


def layout_geometry(frame):
    x,y,w,h=frame
    th=min(32,max(18,w//18));tw=max(1,w//5);rest=w-tw
    sh=min(16,max(10,h//10));zw=min(25,max(14,w//30))
    buttons={}
    for i,name in enumerate(('DMX Layer','Edit','Frame','Select/Move','Zoom Fit','Setup','Link')):
        left=x+tw+i*rest//7;right=x+tw+(i+1)*rest//7
        buttons[name]=(left,y,right-left,th)
    canvas=(x+1,y+th+1,w-zw-3,max(0,h-th-sh-2))
    zoom=(x+w-zw,y+th,zw,h-th);zx,zy,_,zh=zoom
    key_h=min(zw,max(1,zh//2))
    buttons['+']=(zx,zy+zh-2*key_h,zw,key_h)
    buttons['-']=(zx,zy+zh-key_h,zw,key_h)
    mw=min(200,w-4);mh=min(240,h-th-5)
    menu=(x+w-mw-2,y+th+2,mw,mh)
    return canvas,buttons,menu


def pool_point(frame,slot):
    # A user-created local Layout Pool has the ordinary responsive grid,
    # not a fabricated measured shape or data fixture.
    x,y,w,h=frame
    body=(x,y+18,w,h-18);x,y,w,h=body
    cols=max(1,w//86);rows=max(0,(h-15)//38)
    index=slot-1
    assert 0<=index<cols*rows
    left=x+(index%cols)*w//cols;right=x+(index%cols+1)*w//cols
    return center((left+1,y+14+(index//cols)*38,max(0,right-left-3),35))


def fit(canvas,geometry):
    # Independently calculated from the actual synthetic authored positions
    # and fitted canvas. Click exactly the geometric center of real members.
    x,y,w,h=canvas
    min_x=min(a-c/2 for a,b,c,d in geometry);max_x=max(a+c/2 for a,b,c,d in geometry)
    min_y=min(b-d/2 for a,b,c,d in geometry);max_y=max(b+d/2 for a,b,c,d in geometry)
    cx=(min_x+max_x)/2;cy=(min_y+max_y)/2
    scale=min(w*.8/max(1,max_x-min_x),h*.8/max(1,max_y-min_y))
    def point(a,b):
        return round(x+w/2+(a-cx)*scale),round(y+h/2-(b-cy)*scale)
    return scale,point


def make_window(desk,screen,tab,item,name):
    desk.screen(screen)
    # First unused host: click the actual clear workspace.
    x,y,w,h=workspace(desk)
    desk.click_wait(x+w//3,y+h//2,'basic-window: opened')
    desk.basic_tab(tab)
    desk.basic_item(item,f'basic-window: created cell=1 type={name}')
    return first_frame(desk)


def click_button(desk,buttons,name,ok=True):
    return desk.click_wait(*center(buttons[name]),f'layout-view: cell=0 ok={int(ok)}')


def link_choice(desk,buttons,menu,index):
    click_button(desk,buttons,'Link')
    mx,my,mw,mh=menu
    assert 0<=index<(mh-2)//22
    return desk.click_wait(mx+mw//2,my+1+index*22+11,'layout-view: cell=0 ok=1')


def view_click(desk,x,y):
    # A genuine pointer press/release, not a command pretending to select
    # the fixture. The release log establishes actual captured routing.
    mark=len(desk.logs());desk.click(x,y)
    desk.wait_log('layout-view: release cell=0 ok=1',mark)


def view_drag(desk,x1,y1,x2,y2):
    mark=len(desk.logs())
    rx,ry=desk.motion(x1,y1)
    desk.xt.XTestFakeButtonEvent(desk.d,1,1,0);desk.x.XFlush(desk.d)
    desk.wait_pointer(rx,ry,1,True,require_target=False);time.sleep(.12)
    rx,ry=desk.motion(x2,y2);time.sleep(.18)
    desk.xt.XTestFakeButtonEvent(desk.d,1,0,0);desk.x.XFlush(desk.d)
    desk.wait_pointer(rx,ry,1,False,require_target=False)
    desk.wait_log('layout-view: release cell=0 ok=1',mark)


def hardware(desk,key):
    desk.wing(True)
    desk.overlay_key(key,f"console: {key} -> line='{key} ")
    desk.wing(False)


def pool_click(desk,slot,selected,ok=True):
    return desk.click_wait(*pool_point(first_frame(desk),slot),f'layout-pool: cell=0 ok={int(ok)} selected={selected}')


def store_view(desk,screen,slot,name):
    hardware(desk,'Store')
    desk.numbered_view(slot,f'view-button: store dialog screen={screen} slot={slot}')
    desk.type(name);desk.key('Return',wait=.3)
    desk.wait_log(f'view-button: stored screen={screen} slot={slot}')
    desk.wait_log('view-profile: save ok=1')


def parse_show(path):
    layouts={};groups={};selected=None;complete=None
    for line in path.read_text().splitlines():
        # The own format quotes labels and has explicit layout element records.
        p=shlex.split(line)
        if not p:continue
        if p[0]=='layout-pool':selected=int(p[1]);complete=int(p[2])
        if p[0]=='layout-object':
            layouts[int(p[1])]={'name':p[2],'count':int(p[-1]),'elements':[]}
        if p[0]=='layout-element':
            layouts[int(p[1])]['elements'].append({
                'id':int(p[2]),'kind':int(p[3]),'target':int(p[4]),'display_id':int(p[5]),
                'center':[float(p[6]),float(p[7])],'extent':[float(p[8]),float(p[9])]})
        if p[0]=='group':groups[int(p[1])]=list(map(int,p[2:]))
    return selected,complete,layouts,groups


def persisted_camera(path):
    # Named View serialization's final ten fields are Layout(6)+Color(4).
    # Read only our synthetic view name and its actual screen cell.
    active=False
    for line in path.read_text().splitlines():
        p=shlex.split(line)
        if not p:continue
        if p[0]=='view':
            active='Pinned Layout' in p
        elif active and p[0]=='cell' and int(p[1])==0:
            return tuple(map(float,p[-10:-4]))
    raise AssertionError('Persisted named Layout View absent')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path);parser.add_argument('xvfb',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--display-number',type=int,default=487)
    parser.add_argument('--tcp-loopback',action='store_true');parser.add_argument('--arch-root',type=Path)
    parser.add_argument('--arch-x11',type=Path);parser.add_argument('--arch-native-server',action='store_true')
    a=parser.parse_args()
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True)
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
    digest=hashlib.sha256(binary.read_bytes()).hexdigest()
    session=out/'session'
    launch=launch_command(package,session,a);server=arch_server_command(session,a)
    s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=launch,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    try:
        # No physical frames are sent: no protocol flag is in argv.
        for n in (11,12,23):s.cmd(f'Patch Fixture {n} At Universe 1 Address {n} Type Dimmer')
        s.cmd('Fixture 11 At 31');s.cmd('Fixture 12 At 65')
        s.cmd('Fixture 11 + 12')
        make_window(s,2,1,6,'Layout Pool')
        pool_empty=s.grab('layout-pool-empty')
        hardware(s,'Store');pool_click(s,3,0)
        pool_stored=s.grab('layout-pool-slot3-stored')
        assert not same(pool_empty,pool_stored,image_rect(first_frame(s)))
        s.cmd('Label Layout 3 "Rig A"')
        # Copy using the actual pending hardware verb and two pool clicks;
        # Delete only the temporary destination via its real pool tile.
        hardware(s,'Copy');pool_click(s,3,0);pool_click(s,5,0)
        hardware(s,'Delete');pool_click(s,5,0)
        s.cmd('Fixture 23');s.cmd('Store Layout 8');s.cmd('Label Layout 8 "Rig B"')
        make_window(s,3,4,9,'Layout View')
        blank=s.grab('layout-view-no-selected-layout')
        s.screen(2);pool_click(s,3,3)
        s.screen(3)
        frame=first_frame(s);canvas,buttons,menu=layout_geometry(frame)
        populated=s.grab('layout-view-layout3')
        assert not same(blank,populated,image_rect(canvas)),'Selecting Layout in another host did not change linked view'
        scale,point=fit(canvas,[(0,0,1,1),(1,0,1,1)])
        x1,y1=point(0,0);x2,y2=point(1,0)
        view_click(s,x1,y1);s.cmd('Store Group 11')
        # A lasso intersects both drawn member rectangles in their actual
        # positions; the subsequent real Group captures programmer selection.
        view_drag(s,x1,y1,x2,y2);s.cmd('Store Group 12')
        # Setup's local geometry edit must not change programmer selection.
        click_button(s,buttons,'Setup');delta=round(scale*.55)
        view_drag(s,x1,y1,x1-delta,y1-delta)
        click_button(s,buttons,'Setup');s.cmd('Store Group 13')
        # Fix this host to Layout 3; live Link Selected on different host
        # must continue following the pool, not overwrite the fixed view.
        link_choice(s,buttons,menu,1) # Link Selected, Layout3, Layout8
        click_button(s,buttons,'Zoom Fit')
        fitted=s.grab('layout-view-moved-zoomfit')
        click_button(s,buttons,'+')
        zoomed=s.grab('layout-view-zoomed')
        assert not same(fitted,zoomed,image_rect(canvas))
        click_button(s,buttons,'Select/Move')
        cx,cy=center(canvas);view_drag(s,cx,cy,cx+round(canvas[2]*.08),cy+round(canvas[3]*.08))
        panned=s.grab('layout-view-panned')
        assert not same(zoomed,panned,image_rect(canvas))
        # Persist an independent fixed linked view and camera while Move
        # remains selected. The transient Setup state is not persisted.
        store_view(s,3,1,'Pinned Layout')
        s.wait_log('view-profile: save ok=1')
        profile=session/'config/gma2port/views-v1.txt'
        camera=persisted_camera(profile)
        assert camera[0]==3 and camera[1]==0 and camera[-1]==1 and camera[4]>0,camera
        pinned=s.grab('layout-view-pinned-stored')
        make_window(s,4,4,9,'Layout View')
        linked_a=s.grab('layout-view-second-host-linked-a')
        s.screen(2);pool_click(s,8,8)
        s.screen(4)
        other_canvas,_,_=layout_geometry(first_frame(s))
        linked_b=s.grab('layout-view-second-host-linked-b')
        assert not same(linked_a,linked_b,image_rect(other_canvas)),'Link Selected host did not follow pool'
        s.screen(3)
        assert same(pinned,s.grab('layout-view-fixed-host-unaffected'),image_rect(canvas)),'Pool selection leaked into fixed linked host'
        link_choice(s,buttons,menu,0)
        assert not same(pinned,s.grab('layout-view-unpinned'),image_rect(canvas))
        s.numbered_view(1,'view-button: recalled screen=3 slot=1')
        recalled=s.grab('layout-view-recalled-pinned')
        assert same(pinned,recalled,image_rect(canvas)),'View Recall did not restore actual fixed camera'
        # Own Save and Load through ordinary command entry. Parse only the
        # generated synthetic show, checking all stored geometry and groups.
        path=session/'layout-result.show';client='/root/layout-result.show' if a.arch_root else str(path)
        s.screen(1);s.cmd('Save '+client)
        original=parse_show(path)
        selected,complete,layouts,groups=original
        assert selected==8 and complete==1 and set(layouts)=={3,8},original
        assert layouts[3]['name']=='Rig A' and layouts[8]['name']=='Rig B'
        assert layouts[3]['count']==2 and layouts[8]['count']==1
        e=layouts[3]['elements']
        assert [(d['target'],d['center'],d['extent']) for d in e]==[(11,[-.5,.5],[1,1]),(12,[1,0],[1,1])],e
        assert layouts[8]['elements'][0]['target']==23 and layouts[8]['elements'][0]['center']==[0,0]
        assert groups[11]==[11] and groups[12]==[11,12] and groups[13]==[11,12],groups
        # An own Load must replace rather than merge Layout objects.
        s.cmd('Fixture 11');s.cmd('Store Layout 9')
        s.cmd('Load '+client)
        roundtrip=session/'layout-loaded.show';load_client='/root/layout-loaded.show' if a.arch_root else str(roundtrip)
        s.cmd('Save '+load_client);assert parse_show(roundtrip)==original
        # Normal startup --open, fresh process in same disposable context.
        s.launch_argv=launch+['--open',client]
        s.restart('desk-layout-restart.log')
        s.screen(3);s.numbered_view(1,'view-button: recalled screen=3 slot=1')
        restarted=s.grab('layout-view-restarted-recalled')
        assert not same(blank,restarted,image_rect(canvas))
        # Geometry/colors can change with programmer runtime reset. Verify
        # camera by the persisted named View file after normal Save/Load,
        # and actual model by another Save from the restarted process.
        scoped=list((session/'config/gma2port/show-profiles').rglob('views-v1.txt'))
        matching=[persisted_camera(x) for x in scoped if 'Pinned Layout' in x.read_text()]
        assert camera in matching,matching
        s.screen(1);reopened=session/'layout-reopened.show';rclient='/root/layout-reopened.show' if a.arch_root else str(reopened)
        s.cmd('Save '+rclient);assert parse_show(reopened)==original
        assert hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'actual_gui_menu':True,'actual_pool_store_copy_delete':True,
            'shared_programmer_selection':True,'layout_coordinates':e,'setup_no_programmer_change':True,'independent_fixed_link':True,
            'named_view_camera':camera,'own_load_and_restart':True,'hardware_output_flags':[]},indent=2)+'\n')
        print('PASS: actual Layout Pool/View X11, real programmer/lasso/Setup, independent fixed link and camera, Own Save/Load/restart')
    finally:
        s.close()


if __name__=='__main__':main()

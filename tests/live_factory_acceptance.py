"""Fresh native desk: measured 3.9.63.11 empty-screen geometry, user workspace scope.

No screenshot asset from the original, vendor show, device or output flag is used.
Uses the documented ordinary executable entry point and real X11 pointer events.
Measured client dimensions omit OS title bars; no-args and New are independent gates.
"""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import shutil
import time
from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--display-number',type=int,default=249)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path)
p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true')
a=p.parse_args()
root=a.output.resolve();root.mkdir(parents=True,exist_ok=False)
package=root/'package';(package/'bin').mkdir(parents=True)
binary=package/'bin/gma2-port';shutil.copy2(a.binary,binary)
session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
# New Show takes a basename, as in the actual Backup dialog; the isolated
# process must have a writable working directory, not the read-only app mount.
if a.arch_root:app[app.index('--chdir')+1]='/root'
s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
       launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
       env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')},screen_size=(1920,1111))
s.x.XMoveResizeWindow.argtypes=[C.c_void_p,C.c_ulong,C.c_int,C.c_int,C.c_uint,C.c_uint]
size=(1280,800)

def resize(w,h):
    global size
    s.x.XMoveResizeWindow(s.d,s.win,0,0,w,h);s.x.XSync(s.d,0);time.sleep(.45);size=(w,h)

def grab(name):
    # Xvfb is larger than two measured clients. Evidence records the actual
    # client crop, not the unused surrounding desktop.
    client=s.grab(name).convert('RGB').crop((0,0,*size))
    client.save(s.root/(name+'.png'))
    return client
def width(): return min(size[0],size[1]*1877//1111)
def screen(n):
    if n==1:s.select_window(1)
    else:s.screen(n)
def workspace(n):
    aw=width();h=size[1]
    return (3,int(h*326/1111)+3,aw*1114//1877-3,int(h*735/1111)-3) if n==1 else (3,3,aw*1622//1877-3,int(h*.7309)-3)

def empty(n,img):
    rect=workspace(n);crop=img.crop(rect);pixels=crop.getcolors(crop.width*crop.height)
    palette={color:count for count,color in pixels}
    dots=palette.get((138,138,138),0)
    expected=27 if n==1 else 105
    # The original dots are antialiased; count a component at each measured
    # intersection, not an incidental single exact-color center pixel.
    marked=sum(count for (r,g,b),count in palette.items() if r==g==b and r>75)
    assert expected<=marked<=16*expected,(n,size,marked,expected)
    assert palette.get((26,26,26),0)/(crop.width*crop.height)>.985,(n,size,palette.get((26,26,26),0))
    # Count and placement distinguish the measured 10×4 and 16×8 grid.
    cols,rows=(10,4) if n==1 else (16,8)
    for i in range(1,cols):
        for j in range(1,rows):
            x=(rect[0]+rect[2])/cols*i;y=rect[1]+(rect[3]-rect[1])*j/rows
            vicinity=img.crop((int(x)-5,int(y)-5,int(x)+6,int(y)+6))
            assert any(r==g==b and r>75 for r,g,b in vicinity.getdata()),(n,i,j,size)
    if n in (1,2):
        # The two observed olive mode tiles exist even before patching a fixture.
        aw=width();h=size[1]
        if n==1: mode=img.crop((aw*324//1877,h*62//1111,aw*631//1877,h*117//1111))
        else: mode=img.crop((aw*571//1877,h*946//1111,aw*879//1877,h*1025//1111))
        assert sum(1 for r,g,b in mode.getdata() if (r,g,b)==(84,85,0))>100,'factory mode strip missing'
    if n==4:
        h=size[1];aw=width();header=img.crop((3,int(h*.751)+2,aw*1622//1877//15-5,int(h*.79)))
        assert sum(1 for r,g,b in header.getdata() if r<12 and g>190 and b<12)>20,'empty executor 1 is not selected'
    elif n in (1,3):
        part=img.crop((3,int(size[1]*(.70 if n==1 else .75)),rect[2],int(size[1]*.90)))
        assert not any(r<12 and g>190 and b<12 for r,g,b in part.getdata()),'selection leaked to a different executor domain'

def wait_empty(n,name):
    # XResizeWindow changes the server-side client rectangle before the app's
    # software frame is rebuilt. Wait for the actual measured grid, not a
    # padded, previous-size framebuffer during parallel CTest compilation.
    deadline=time.monotonic()+8
    while True:
        img=grab(name)
        try:empty(n,img);return img
        except AssertionError:
            if time.monotonic()>=deadline:raise
            time.sleep(.25)

def same(a,b,area):return ImageChops.difference(a.crop(area),b.crop(area)).getbbox() is None

def wait_same(expected,name,area):
    # The command/profile receipt can arrive before this host's next X11
    # repaint. Preserve the exact pixel equality requirement; no action is
    # repeated, and an unchanged pre-load image never satisfies the check.
    deadline=time.monotonic()+12
    while True:
        image=grab(name)
        if same(expected,image,area):return image
        if time.monotonic()>=deadline:
            raise AssertionError(f'Expected workspace was not rendered: {name}')
        time.sleep(.25)

def named_new(name,clear):
    s.click_wait(1054,34,'backup: opened');s.backup_menu('new');s.type(name)
    if clear:s.click(652,558)
    s.click_wait(775,558,f'backup: new ok=1 data-clear=1 profiles-clear={int(clear)}')
    s.backup_menu('close')
    f=session/(name+'.show');text=f.read_text()
    assert '\ncue ' not in text and '\npatch ' not in text
    assert 'executor-addressing physical-v1' in text
    assert all(' seq=0 ' in l and '""' in l for l in text.splitlines() if l.startswith('executor '))
    return f

try:
    s.wait_log('default holds 0 fixture(s)')
    results=[]
    # All measured client geometries, click navigators at the new viewport.
    for n,dimensions in ((1,(1920,1111)),(2,(1920,1111)),(3,(1692,1001)),(4,(1350,791))):
        screen(n);resize(*dimensions)
        image=wait_empty(n,f'clean-reference-{n}')
        results.append({'screen':n,'client':list(dimensions)})
    screen(1);resize(1280,800)
    pristine=wait_empty(1,'clean-command-1280')
    s.click_wait(305,64,'workspace: layer 1 (Eff.Layer)')
    s.click_wait(249,64,'workspace: layer 0 (Value Layer)')
    assert not (session/'config/gma2port/views-v1.txt').exists(),'fresh launch invented named Views'
    assert not (session/'config/gma2port/working-v1.txt').exists(),'fresh launch wrote a user override'
    s.click_wait(360,500,'basic-window: opened screen=0');s.basic_item(2,'basic-window: created cell=1 type=Fixture Sheet')
    changed=grab('user-command-layout');assert not same(pristine,changed,workspace(1))
    s.wait_log('working-layout: save ok=1')
    assert not (session/'config/gma2port/views-v1.txt').exists(),'current layout became a named View'
    s.restart();size=(1280,800);s.wait_log('working-layout: restored six screens');assert same(changed,grab('restart-user-layout'),workspace(1))
    kept=named_new('Factory Keep',False)
    assert same(changed,grab('new-kept-user-layout'),workspace(1))
    cleared=named_new('Factory Reset',True)
    for n in (1,2,3,4):
        screen(n);resize(1280,800)
        wait_empty(n,f'new-reset-{n}')
    s.numbered_command()
    s.cmd('Load '+('"/root/Factory Keep.show"' if a.arch_root else '"'+str(kept)+'"'))
    wait_same(changed,'own-kept-layout-loaded',workspace(1))
    s.cmd('Load '+('"/root/Factory Reset.show"' if a.arch_root else '"'+str(cleared)+'"'))
    wait_empty(1,'own-reset-layout-loaded')
    output={'tested':results,'no_args':True,'fresh_HOME':True,'new_keep_and_reset':True,'restart_working_layout':True,'own_show_layout_scope':True,'no_fake_executor_assignment':True,'arch_xvfb':a.arch_native_server,'source_binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest()}
    (root/'results.json').write_text(json.dumps(output,indent=2)+'\n');print(json.dumps(output),flush=True)
finally:s.close()

"""Real Executor bank switches in each independent physical X11 client.

The measured original changes the content of the same Command/Screen 2 HWND,
retains the numbered rail, switches bank 1 to bank 2 and restores the original
working view on a repeated active-bank press. The native port tests that
same-host temporary presentation across all six actual X11 clients. No app
test mode or lighting output; optional authorized native show is read-only
and never captured or disclosed.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--display-number',type=int,default=377)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path)
p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true')
p.add_argument('--private-show',type=Path,help='Optional authorized local native show; no screenshot or data report')
p.add_argument('--private-profile',type=int,default=1);p.add_argument('--private-page',type=int,default=1)
a=p.parse_args()
root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
package=root/'package';(package/'bin').mkdir(parents=True)
binary=package/'bin/gma2-port';shutil.copy2(a.binary,binary)
session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
if a.arch_root:app[app.index('--chdir')+1]='/root'
private=bool(a.private_show);source_hash=None
if private:
    source=a.private_show.resolve()
    source_hash=hashlib.sha256(source.read_bytes()).digest()
    copied=package/'private-regression.show.gz';shutil.copy2(source,copied);copied.chmod(0o400)
    app+=['--open','/opt/private-regression.show.gz' if a.arch_root else str(copied),
          '--user-profile',str(a.private_profile),'--view-page',str(a.private_page)]
s=None
events=[]
ALL=set(range(1,7))

def body(n):
    # The right-hand screen navigation keys sit outside every region.
    # Command has no View rail; numbered/external clients retain their rail.
    return (3,3,1210,792) if n==1 else (3,3,1090 if n>=5 else 1100,792)

def rail(n):
    assert n in range(2,7)
    return (1100 if n>=5 else 1110,8,1205,792)

def same(a,b,region):
    return ImageChops.difference(a.crop(region),b.crop(region)).getbbox() is None

def snap(n,name):
    assert not private,'private sample screenshots forbidden'
    return s.grab(name,screen=n)

def select(n,focus=True):
    return s.select_window(n,raise_window=False,focus=focus)

def tile(n,w=1280,h=800):
    s.move_resize(n,1360*((n-1)%3),900*((n-1)//3),w,h)

def inventory(expected):
    live=s.windows()
    assert set(live)==expected,(live,expected)
    assert len(set(live.values()))==len(live)
    return live

def geometry_for(xid):
    # Reuse the already verified XID rather than repeatedly enumerating
    # every other client for each geometry observation.
    info=s.xwininfo(xid)
    assert info.returncode==0
    return tuple(int(re.search(r'^\s*'+key+r':\s*(-?\d+)',info.stdout,re.M)[1])
                 for key in ('Absolute upper-left X','Absolute upper-left Y','Width','Height'))

def bank_point(n,bank):
    _,_,w,h=s.geometry()
    aw=min(w,h*1266//789 if n>=5 else h*1877//1111)
    return round(aw*(1244 if n>=5 else 1246)/1280),round(h*(254 if bank==1 else 327)/800)

def route(source,bank,mode,expected):
    """Actual key changes only the source client, never its HWND/XID."""
    before=inventory(expected)
    geometry={n:geometry_for(xid) for n,xid in before.items()}
    select(source)
    mark=len(s.logs())
    s.click_wait(*bank_point(source,bank),
                 f'executor-navigation: source={source} bank={bank} target={source} mode={mode} action=local')
    s.wait_log('console: Executor '+('1-15\n101-115' if bank==1 else '16-30\n116-130'),mark)
    after=inventory(expected)
    assert after==before,'bank presentation replaced/opened a native client'
    assert all(geometry_for(xid)==geometry[n] for n,xid in after.items()),'bank presentation resized or moved a client'
    assert s.focus()==before[source],'same-host bank switch lost actual X11 focus'
    assert s.app.poll() is None
    events.append({'source':source,'bank':bank,'mode':mode,'target':source,'action':'local',
                   'mapped':{n:hex(xid) for n,xid in sorted(after.items())}})
    return after

def yellow_label(image,y):
    # Interior label (exclude surrounding gold key borders).
    colors=image.crop((1219,y-23,1272,y+23)).convert('RGB').getdata()
    return sum(r>205 and g>205 and b<55 for r,g,b in colors)

def bank_lamps(n,active,name,image=None):
    if image is None:image=snap(n,name)
    for bank,y in ((1,254),(2,327)):
        yellow=yellow_label(image,y)
        assert (yellow>8)==(bank==active),(n,bank,yellow,active)

def open_grid(n):
    s.toggle_screen(n);tile(n)

def create(n,tab,item,label):
    select(n)
    v={1:0,2:4,3:5,4:6,5:2,6:3}[n]
    s.click_wait(360,500 if n==1 else 340,f'basic-window: opened screen={v}')
    if tab:s.basic_tab(tab)
    s.basic_item(item,f'type={label}')

def first_card(n,y,number,expected,x=34):
    # Pending physical Select originates in the normal Command view (not
    # a fabricated test action) and is fulfilled by the real physical card.
    select(n,focus=False)
    s.click_wait(x,y,f'workspace: select executor {number} (no Go)')
    inventory(expected)

def synthetic():
    tile(1);first=inventory({1});blank=snap(1,'01-clean-command')
    bank_lamps(1,0,'02-banks-unlit')
    # Fresh Command: physical Select survives bank presentation on the
    # SAME existing window, which has no numbered View rail.
    select(1);s.click_wait(843,91,"console: Select -> line='Select ")
    assert route(1,1,1,{1})==first
    low=snap(1,'03-command-bank1-same-xid')
    assert not same(blank,low,body(1))
    assert not same(blank,low,(800,60,1205,450)),'physical Command keyboard area was not replaced'
    bank_lamps(1,1,'04-command-bank1-lit',low)
    first_card(1,54,1,{1})
    assert route(1,2,2,{1})==first
    high=snap(1,'05-command-bank2-same-xid')
    assert not same(low,high,body(1))
    bank_lamps(1,2,'06-command-bank2-lit',high)
    # The far navigation remains usable inside the full bank surface. A
    # real Screen 2 key may now explicitly open the independent child;
    # doing so must leave Command's existing bank presentation intact.
    open_grid(2)
    both=inventory({1,2});assert both[1]==first[1]
    command_bank=snap(1,'06a-command-bank-after-screen2-open')
    assert same(high,command_bank,body(1))
    bank_lamps(1,2,'06a-command-bank-after-screen2-open',command_bank)
    assert route(1,2,0,{1,2})==both
    restored=snap(1,'07-command-after-repeat')
    assert same(blank,restored,(4,240,738,520)),'repeat active bank failed to restore original Command work area'
    bank_lamps(1,0,'08-command-banks-unlit',restored)
    for n in (3,4,5,6):open_grid(n)
    create(1,0,2,'Fixture Sheet')
    create(2,3,1,'Playback Big') # independent saved Playback window, not a physical bank view
    create(3,0,0,'Channel Sheet')
    create(4,1,4,'Group Grid')
    create(5,0,0,'Channel Sheet')
    create(6,0,4,'Cue Sheet')
    # Non-default page proves navigation does not accidentally select page 1.
    select(1);s.cmd('Page 2')
    all_ids=inventory(ALL)
    arranged={n:snap(n,'arranged-%d'%n) for n in ALL}
    for source in range(1,7):
        assert route(source,1,1,ALL)==all_ids
        bank1=snap(source,f'bank1-{source}')
        assert not same(arranged[source],bank1,body(source))
        if source>=2:assert same(arranged[source],bank1,rail(source)),(source,'bank1 removed View rail')
        bank_lamps(source,1,f'lit1-{source}',bank1)
        assert route(source,2,2,ALL)==all_ids
        bank2=snap(source,f'bank2-{source}')
        assert not same(bank1,bank2,body(source))
        if source>=2:assert same(arranged[source],bank2,rail(source)),(source,'bank2 removed View rail')
        bank_lamps(source,2,f'lit2-{source}',bank2)
        for other in ALL-{source}:
            image=snap(other,f'unchanged-{source}-{other}')
            assert same(arranged[other],image,body(other))
            bank_lamps(other,0,f'other-unlit-{source}-{other}',image)
        assert route(source,2,0,ALL)==all_ids
        image=snap(source,f'restored-{source}')
        assert same(arranged[source],image,body(source)),(source,'working layout changed')
        if source>=2:assert same(arranged[source],image,rail(source))
        bank_lamps(source,0,f'unlit-{source}',image)
    # Per-window mutually exclusive lamps and independent bank modes coexist.
    route(1,1,1,ALL);route(2,2,2,ALL);route(5,1,1,ALL)
    for n,mode in ((1,1),(2,2),(3,0),(4,0),(5,1),(6,0)):bank_lamps(n,mode,f'independent-lamps-{n}')
    source1=snap(1,'command-kept-bank1');ext5=snap(5,'extern5-kept-bank1')
    route(2,1,1,ALL)
    assert same(source1,snap(1,'command-still-bank1'),body(1))
    assert same(ext5,snap(5,'extern5-still-bank1'),body(5))
    route(1,1,0,ALL);route(2,1,0,ALL);route(5,1,0,ALL)
    for n in (1,2,5):assert same(arranged[n],snap(n,f'multi-restored-{n}'),body(n))
    # In the measured original, hiding and reopening Extern1 while a
    # bank is active retains the actual host, mode and underlying user grid.
    route(5,1,1,ALL)
    ext_bank=snap(5,'extern5-active-before-hide')
    ext_geometry=s.geometry(5)
    s.toggle_screen(5);inventory(ALL-{5})
    s.toggle_screen(5);assert inventory(ALL)==all_ids
    assert s.geometry(5)==ext_geometry
    assert same(ext_bank,snap(5,'extern5-active-after-reopen'),body(5))
    bank_lamps(5,1,'extern5-active-lamp-reopened')
    route(5,1,0,ALL)
    assert same(arranged[5],snap(5,'extern5-original-grid-after-reopen'),body(5))
    # The measured floating Command Overlay has a translucent blue title
    # and a grey navigation label, not a latched gold Wing lamp. Verify
    # actual panel visibility through both banks and the return to Command.
    def overlay_visible(image):
        crop=image.crop(s.overlay_box((10,5,500,24))).convert('RGB')
        colors=list(crop.getdata())
        return sum(b>r+35 and b>g+35 for r,g,b in colors)>len(colors)//4
    route(1,1,1,ALL);select(1);s.wing(True)
    wing=snap(1,'command-overlay-open-in-bank1')
    assert overlay_visible(wing) and yellow_label(wing,690)<=8
    route(1,2,2,ALL)
    wing=snap(1,'command-overlay-retained-in-bank2')
    assert overlay_visible(wing) and yellow_label(wing,690)<=8
    route(1,2,0,ALL)
    wing=snap(1,'command-overlay-retained-after-bank-repeat')
    assert overlay_visible(wing) and yellow_label(wing,690)<=8
    bank_lamps(1,0,'command-no-bank-with-overlay',wing)
    select(1);s.wing(False)
    closed=snap(1,'command-overlay-closed')
    assert not overlay_visible(closed) and yellow_label(closed,690)<=8
    # Resize a physical client while temporary bank is active; leave bank at
    # the new viewport, then return to the original size without layout drift.
    route(2,1,1,ALL)
    geoms={n:s.geometry(n) for n in ALL};others={n:snap(n,f'resize-before-{n}') for n in ALL-{2}}
    tile(2,1320,840)
    assert s.geometry(2)==(*geoms[2][:2],1320,840)
    assert all(s.geometry(n)==geoms[n] for n in ALL-{2})
    assert inventory(ALL)==all_ids
    route(2,1,0,ALL);tile(2)
    assert same(arranged[2],snap(2,'screen2-restored-after-bank-resize'),body(2))
    for n,i in others.items():assert same(i,snap(n,f'resize-unchanged-{n}'),body(n))
    # Different physical fader/button addresses on non-default page 2,
    # through actual first titles. Command stays a normal physical keypad
    # when selecting from the other independently mapped bank client.
    for source in range(1,7):
        for bank,fader,button in ((1,221,321),(2,236,336)):
            for y,number in ((54,fader),(662,button)):
                select(1);s.click_wait(843,91,"console: Select -> line='Select ")
                route(source,bank,bank,ALL)
                first_card(source,y,number,ALL)
                route(source,bank,0,ALL)
    # Command's bank spans all fifteen columns up to the far navigation
    # strip. The last real title in the former View-rail region proves no
    # phantom rail replaces physical executor 15/30 (page 2: 235/250).
    for bank,number in ((1,235),(2,250)):
        select(1);s.click_wait(843,91,"console: Select -> line='Select ")
        route(1,bank,bank,ALL)
        first_card(1,54,number,ALL,x=1160)
        route(1,bank,0,ALL)
    select(1);s.cmd('Save navigation-empty.show')
    saved=(session/'navigation-empty.show').read_text()
    assert '\ncue ' not in saved and '\npatch ' not in saved
    assert all(int(x)==0 for x in re.findall(r'(?m)^executor .*?\bseq=(\d+)',saved))

def native_private():
    # Test the actual loaded show and chosen profile without saving any
    # preview or fixture data into the report. Source stays strictly read-only.
    assert f'native-view: imported profile={a.private_profile} page={a.private_page}' in s.logs()
    tile(1)
    for n in (2,3,4,5,6):open_grid(n)
    initial=inventory(ALL)
    for source in range(1,7):
        for bank,mode in ((1,1),(2,2),(2,0)):
            assert route(source,bank,mode,ALL)==initial
    assert hashlib.sha256(a.private_show.resolve().read_bytes()).digest()==source_hash

try:
    s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')},screen_size=(4096,1840))
    if private:
        def deny_capture(*args,**kwargs):raise AssertionError('private screenshots disabled')
        s.grab=deny_capture
        native_private()
    else:synthetic()
    logs=s.logs()
    assert not re.search(r'(?im)^(?:art-?net|sacn):\s+\S+',logs)
    assert all(int(x)==0 for x in re.findall(r'(?m)^tick: .*? frames=(\d+)',logs))
    result={'binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),
            'arch_native_xvfb':a.arch_native_server,'private_native':private,
            'output_frames':0,'routes':events}
    (root/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(f'PASS: {len(events)} real same-host executor-bank switches across genuine X11 clients; output disabled; private={private}.',flush=True)
except BaseException:
    if private:raise RuntimeError('Private native executor-navigation gate failed; inspect restricted session locally') from None
    raise
finally:
    if s is not None:s.close()

"""Measured floating translucent Command Overlay on actual native X11 hosts.

Ordinary launch, real XTest actions, no app diagnostics or physical output.
Optional authorized private native show is imported read-only and never imaged.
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
from live_release_view_acceptance import launch_command, arch_server_command, preview_pixels

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--display-number',type=int,default=383)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path)
p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true')
p.add_argument('--private-show',type=Path);p.add_argument('--private-profile',type=int,default=1);p.add_argument('--private-page',type=int,default=1)
a=p.parse_args()
root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
package=root/'package';(package/'bin').mkdir(parents=True)
binary=package/'bin/gma2-port';shutil.copy2(a.binary,binary)
session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
if a.arch_root:app[app.index('--chdir')+1]='/root'
private=bool(a.private_show);source_hash=None
if private:
    source=a.private_show.resolve();source_hash=hashlib.sha256(source.read_bytes()).digest()
    copied=package/'private-regression.show.gz';shutil.copy2(source,copied);copied.chmod(0o400)
    app+=['--open','/opt/private-regression.show.gz' if a.arch_root else str(copied),
          '--user-profile',str(a.private_profile),'--view-page',str(a.private_page)]
s=None
ALL=set(range(1,7));PANEL=(20,28,1060,448)
# Raw U1.021/.022 on the second 16px DMX grid row. The first-row
# "all channels at zero" banner never overlaps either asserted glyph.
CELLS=[(24,54,74,63),(77,54,127,63)]
events=[]

def visible_windows(expected=ALL):
    ids=s.windows()
    assert set(ids)==expected and len(ids)==len(set(ids.values()))
    return ids

def geometry_map():return {n:s.geometry(n) for n in s.windows()}

def select(n,focus=True):return s.select_window(n,raise_window=False,focus=focus)

def tile(n,w=1280,h=800):s.move_resize(n,1360*((n-1)%3),900*((n-1)//3),w,h)

def snap(n,name):
    assert not private,'private screenshots forbidden'
    return s.grab(name,screen=n)

def region(n):return (5,240,740,520) if n==1 else PANEL

def same(a,b,region):
    return ImageChops.difference(a.crop(region),b.crop(region)).getbbox() is None

def distance(a,b,region):
    d=ImageChops.difference(a.crop(region).convert('RGB'),b.crop(region).convert('RGB'))
    pixels=d.get_flattened_data() if hasattr(d,'get_flattened_data') else d.getdata()
    return sum(sum(pixel) for pixel in pixels)

def title_visible(n,image,offset=(0,0)):
    # The measured blue floating header is present at the actual location,
    # irrespective of the changing translucent background underneath.
    area=image.crop(s.overlay_box((10,5,500,24),screen=n,offset=offset)).convert('RGB')
    colors=area.get_flattened_data() if hasattr(area,'get_flattened_data') else area.getdata()
    return sum(b>r+35 and b>g+35 for r,g,b in colors)>area.width*area.height//4

def grey_nav(n,image):
    # The original nav Overlay label stays grey, not a lit toggle.
    x,y=1244 if n>=5 else 1246,690
    crop=image.crop((x-25,y-23,x+26,y+23)).convert('RGB')
    colors=crop.get_flattened_data() if hasattr(crop,'get_flattened_data') else crop.getdata()
    return sum(r>205 and g>205 and b<55 for r,g,b in colors)<=8

def open_overlay(n):
    select(n);before=s.windows();dims=geometry_map()
    s.wing(True)
    assert s.windows()==before and geometry_map()==dims and s.focus()==before[n]
    events.append({'screen':n,'event':'nav-open','xid':hex(before[n])})

def close_overlay(n,method='X',offset=(0,0)):
    select(n);before=s.windows();dims=geometry_map()
    if method=='X':s.overlay_key('X',f'command-overlay: open=0 screen={n} reason=X',offset=offset)
    else:s.wing(False)
    assert s.windows()==before and geometry_map()==dims and s.focus()==before[n]
    events.append({'screen':n,'event':method+'-close','xid':hex(before[n])})

def create(n,tab,item,label):
    select(n)
    v={1:0,2:4,3:5,4:6,5:2,6:3}[n]
    s.click_wait(360,500 if n==1 else 340,f'basic-window: opened screen={v}')
    if tab:s.basic_tab(tab)
    s.basic_item(item,label)

def press(n,*keys,receipt=None):
    """Actual overlay tiles; verify the dedicated hit trace and backend result."""
    select(n);start=len(s.logs())
    for key in keys:
        s.overlay_key(key,f'command-overlay: key screen={n} label={key}')
    if receipt:s.wait_log(receipt,start)
    events.append({'screen':n,'event':'physical-controls','keys':list(keys),'receipt':receipt})
    return s.logs()[start:]

def dmx_frame(name,expected=None):
    # The simulation's actual latest DMX frame is published at the next
    # Console::tick, not at the earlier parser receipt. On six clients a
    # queued repaint can outlive a generic screenshot delay. Wait for a
    # post-action real tick, then a neutral physical key event serviced
    # after that tick, and poll actual visible Screen3 pixels to the strict
    # condition (never substitute a model-only success or ignore a cell).
    mark=len(s.logs());trace=s.wait_log('tick:',mark,timeout=15)
    tick=re.search(r'(?m)^tick: .*? frames=(\d+)',trace)
    assert tick and int(tick[1])==0
    mark=len(s.logs());s.key('Shift_L');s.wait_log('ks=0xffe1 n=0',mark,timeout=15)
    until=time.monotonic()+10
    while True:
        image=snap(3,name)
        if expected is None or expected(image):return image
        if time.monotonic()>=until:raise AssertionError(f'actual post-tick DMX pixels did not satisfy {name}')
        time.sleep(.15)

def command(text):
    select(1);s.cmd(text)

def drag_overlay(n,dx,dy):
    select(n);before=s.windows();dims=geometry_map()
    x,y=s.overlay_point('Title');s.motion(x,y)
    mark=len(s.logs());s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XSync(s.d,0)
    try:
        s.wait_log(f'command-overlay: drag begin screen={n}',mark)
        s.motion(x+dx,y+dy);time.sleep(.12)
    finally:
        s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XSync(s.d,0)
    s.wait_log(f'command-overlay: drag end screen={n}',mark)
    assert s.windows()==before and geometry_map()==dims,'panel drag moved an OS client'
    events.append({'screen':n,'event':'drag','delta':[dx,dy]})

def bank(n,button,mode):
    select(n);before=s.windows()
    s.click_wait(1244 if n>=5 else 1246,254 if button==1 else 327,
                 f'executor-navigation: source={n} bank={button} target={n} mode={mode} action=local')
    assert s.windows()==before

def base_screens():
    tile(1)
    assert set(s.windows())=={1}
    for n in range(2,7):s.toggle_screen(n);tile(n)
    return visible_windows()

def synthetic():
    all_ids=base_screens()
    # User-visible working areas on every host; all are real independent
    # X11 clients, not a screen switch. Test both X and navigation close.
    create(1,0,2,'type=Fixture Sheet')
    create(3,0,1,'type=DMX')
    create(4,1,4,'type=Group Grid')
    create(5,0,0,'type=Channel Sheet')
    create(6,0,4,'type=Cue Sheet')
    initial={n:snap(n,f'normal-{n}') for n in ALL}
    for n in range(1,7):
        open_overlay(n)
        image=snap(n,f'overlay-{n}')
        assert title_visible(n,image) and grey_nav(n,image)
        x,y,w,h=s.overlay_rect(n)
        assert not same(initial[n],image,(x+4,y+4,x+w-4,y+h-4))
        # The panel does not reflow the existing desk above/to its left.
        assert same(initial[n],image,(20,30,x-5,130)) if y>135 else True
        mark=len(s.logs())
        s.key('Escape');s.wait_log(f'command-overlay: Esc screen={n} (kept open)',mark)
        assert title_visible(n,snap(n,f'escape-kept-{n}'))
        close_overlay(n)
        assert same(initial[n],snap(n,f'X-restored-{n}'),region(n))
        open_overlay(n);close_overlay(n,'nav')
        assert same(initial[n],snap(n,f'nav-restored-{n}'),region(n))
        assert visible_windows()==all_ids
    # Transparent composition must distinguish two independent real
    # underlying images even in the overlay's background and key faces.
    empty=snap(2,'empty-underlay');open_overlay(2)
    empty_overlay=snap(2,'overlay-over-empty');close_overlay(2)
    create(2,4,13,'basic-window: opened Stage with native 3D')
    stage=snap(2,'stage-underlay');open_overlay(2)
    stage_overlay=snap(2,'overlay-over-stage')
    for logical in ((66,145,22,195),(96,96,41,41)):
        area=s.overlay_box(logical,screen=2)
        original=distance(empty,stage,area);blended=distance(empty_overlay,stage_overlay,area)
        assert original>100 and 0.08*original<blended<0.7*original,(logical,original,blended)
        events.append({'screen':2,'event':'transparency','logical_area':logical,'underlying_delta':original,'composite_delta':blended})
    close_overlay(2);assert same(stage,snap(2,'stage-restored'),PANEL)
    # Store from the real overlay while a full bank temporarily covers the
    # Stage. View1 is visibly exposed above the overlay. The saved thumbnail
    # must be the underlying normal Stage, not either temporary presentation.
    underlying=snap(2,'view-save-underlying-stage')
    bank(2,1,1);open_overlay(2);visible=snap(2,'view-save-bank-and-overlay')
    mark=len(s.logs())
    s.overlay_key('Store',"console: Store -> line='Store ")
    s.numbered_view(1,'view-button: store dialog screen=2 slot=1')
    s.type('Overlay Stage');s.key('Return');s.wait_log('view-button: stored screen=2 slot=1',mark)
    s.wait_log('view-profile: save ok=1',mark)  # receipt can precede atomic file replacement
    bounds=tuple(map(int,re.search(r'view-button: thumbnail area=(\d+),(\d+),(\d+),(\d+)',s.logs()[mark:]).groups()))
    profile=(session/'config/gma2port/views-v1.txt').read_text().splitlines()
    start=profile.index('thumbnail RGB565 36 20')+1;thumb=profile[start:start+20]
    assert thumb==preview_pixels(underlying,bounds),'saved View thumbnail includes a temporary bank/Overlay instead of underlying Stage'
    assert thumb!=preview_pixels(visible,bounds),'thumbnail check failed to distinguish visible temporary presentation'
    # Modal behavior may temporarily obscure the panel; if still present,
    # dismiss via its real X. Explicit bank repeat restores its base layout.
    restored=snap(2,'view-saved-current-presentation')
    if title_visible(2,restored):close_overlay(2)
    bank(2,1,0)
    assert same(stage,snap(2,'view-saved-stage-restored'),PANEL)
    # The same physical coordinate is demonstrably interactive with the
    # overlay closed (actual Group slot 92), but its translucent gap must
    # consume both press and wheel; the exposed outside group still works.
    select(4);point=s.overlay_point('Background')
    s.click_wait(*point,'pool-click: row 91 (group 92)')
    open_overlay(4);mark=len(s.logs())
    s.overlay_key('Background');s.overlay_key('Background',button=4)
    leak=s.logs()[mark:]
    assert not any(token in leak for token in ('pool-click:','workspace: focus window','window-drag:','basic-window: opened'))
    s.click_wait(46,50,'pool-click: row 0 (group 1)')
    assert title_visible(4,snap(4,'outside-click-kept-overlay'))
    close_overlay(4)
    # Actual overlay controls drive the shared programmer, not a local
    # decoration. The separate inactive DMX XID supplies live pixel evidence.
    # The real Patch wizard supplies independent logical Fixture/Channel
    # IDs 1/2, but physical addresses 21/22. Unlike raw-address shorthand,
    # Channel 2 must address the second logical ID on U1.022.
    select(1);s.click_wait(1003,34,'console: Setup -> Setup')
    s.click_wait(98,338,'Patch & Fixture Schedule')
    s.click_wait(77,285,'Add Fixture: choose a supported fixture type')
    s.click_wait(240,322,'Review fixture number and address')
    for row,value in ((1,'Overlay Dimmer 1'),(2,'2'),(3,'1'),(4,'1'),(5,'1.021')):
        s.click(448,240+45*row);s.type(value)
    s.click_wait(495,589,'Patched fixture batch count=2')
    s.click_wait(723,253,'Setup closed')
    command('Fixture 1 + 2');command('Store Group 1')
    for _ in range(3):command('Clear')
    zero=dmx_frame('dmx-zero')
    open_overlay(2)
    press(2,'Fixture','1','At','4','2','Please',receipt='cmd: "Fixture 1 At 42" -> ok=1')
    fixture=dmx_frame('dmx-fixture-42',lambda im:not same(zero,im,CELLS[0]) and same(zero,im,CELLS[1]))
    assert not same(zero,fixture,CELLS[0]) and same(zero,fixture,CELLS[1])
    press(2,'Fixture','1','At','Full','Please',receipt='At 100.0')
    full=dmx_frame('dmx-fixture-full',lambda im:not same(fixture,im,CELLS[0]) and same(zero,im,CELLS[1]))
    assert not same(fixture,full,CELLS[0]) and same(zero,full,CELLS[1])
    press(2,'Channel','2','At','2','5','Please',receipt='cmd: "Channel 2 At 25" -> ok=1')
    channel=dmx_frame('dmx-channel-25',lambda im:same(full,im,CELLS[0]) and not same(full,im,CELLS[1]))
    assert same(full,channel,CELLS[0]) and not same(full,channel,CELLS[1])
    press(2,'Group','1','At','3','0','Please',receipt='cmd: "Group 1 At 30" -> ok=1')
    group=dmx_frame('dmx-group-30',lambda im:not same(channel,im,CELLS[0]) and not same(channel,im,CELLS[1]))
    assert not same(channel,group,CELLS[0]) and not same(channel,group,CELLS[1])
    press(2,'Store','Cue','1','Please',receipt='Stored 1 cue(s)')
    # Three actual Clear presses preserve the old staged semantics.
    for i in range(3):
        press(2,'Clear',receipt='console: Clear')
        expected=group if i<2 else zero
        value=dmx_frame(f'dmx-clear-{i+1}',lambda im:all(same(expected,im,r) for r in CELLS))
        assert all(same(expected,value,r) for r in CELLS),(i,'Clear pixel mismatch')
    # The input buffer and caret are shared across clients and real field
    # focus: type part on Command, complete it using physical overlay tiles.
    select(1);mark=len(s.logs());s.type('Fixture 1 At ');s.wait_log('cmd="Fixture 1 At "',mark)
    select(2);s.overlay_key('Field','command-overlay: command focus screen=2')
    s.key('End');press(2,'6','7','Please',receipt='cmd: "Fixture 1 At 67" -> ok=1')
    value67=dmx_frame('dmx-shared-line-67',lambda im:not same(zero,im,CELLS[0]) and same(zero,im,CELLS[1]))
    assert not same(zero,value67,CELLS[0]) and same(zero,value67,CELLS[1])
    # Original Escape cancels pending command input but DOES NOT close the
    # overlay or clear existing programmer output; test keyboard and tile.
    mark=len(s.logs());s.key('Escape');s.wait_log('command-overlay: Esc screen=2 (kept open)',mark)
    assert title_visible(2,snap(2,'empty-escape-overlay-kept'))
    escaped=dmx_frame('dmx-escape-kept',lambda im:all(same(value67,im,r) for r in CELLS));assert all(same(value67,escaped,r) for r in CELLS)
    s.overlay_key('Field','command-overlay: command focus screen=2')
    mark=len(s.logs());s.type('Fixture 2 At ');s.wait_log('cmd="Fixture 2 At "',mark)
    cancel_mark=len(s.logs());press(2,'Esc',receipt='command-overlay: Esc screen=2 (kept open)')
    s.wait_log('cmd=""',cancel_mark)
    assert title_visible(2,snap(2,'physical-escape-kept'))
    escaped=dmx_frame('dmx-physical-escape-kept',lambda im:all(same(value67,im,r) for r in CELLS));assert all(same(value67,escaped,r) for r in CELLS)
    for _ in range(3):press(2,'Clear',receipt='console: Clear')
    close_overlay(2)
    command('Save overlay-synthetic.show')
    saved=(session/'overlay-synthetic.show').read_text()
    assert 'group 1 1 2' in saved and 'v 1 30' in saved and 'v 2 30' in saved,saved
    for fixture,address in ((1,21),(2,22)):
        assert any(line.startswith(f'patch {fixture} universe=1 address={address} footprint=1')
                   and f'channel_id={fixture}' in line and 'logical_channel=1' in line
                   for line in saved.splitlines()),'logical ID/address independence was lost'
    # Host-local overlay state and movement; hide/reopen preserves its
    # measured position, explicit X close/reopen resets the default anchor.
    before_stage=snap(2,'before-drag-stage')
    open_overlay(2);offset=(-180,-90);drag_overlay(2,*offset)
    moved=snap(2,'overlay-dragged')
    assert title_visible(2,moved,offset)
    assert not title_visible(2,moved),'header unexpectedly remained at its old position'
    geometry=s.geometry(2)
    s.toggle_screen(2);assert visible_windows(ALL-{2})=={n:x for n,x in all_ids.items() if n!=2}
    s.toggle_screen(2);assert visible_windows()==all_ids and s.geometry(2)==geometry
    assert title_visible(2,snap(2,'dragged-overlay-reopened'),offset)
    close_overlay(2,offset=offset)
    assert same(before_stage,snap(2,'drag-close-restored-stage'),PANEL)
    open_overlay(2);assert title_visible(2,snap(2,'overlay-reopen-default-anchor'))
    # A deliberate rightward drag may cover the far navigation. Its
    # transparent interior then owns that point; the underlying native
    # Screen 3 key must NOT toggle a sibling window. X still closes it.
    cover=(50,-30);drag_overlay(2,*cover)
    assert title_visible(2,snap(2,'overlay-drag-over-nav'),cover)
    mark=len(s.logs());s.click(1246,472)
    assert visible_windows()==all_ids and 'console: Screen 3 ->' not in s.logs()[mark:]
    close_overlay(2,offset=cover)
    assert same(before_stage,snap(2,'overlay-covered-nav-restored'),PANEL)
    open_overlay(2)
    # Resize the actual overlay host while open; X is hit at responsive
    # measured coordinates, and the original workspace is restored afterward.
    dims=geometry_map();tile(2,1320,840)
    assert s.geometry(2)==(*dims[2][:2],1320,840)
    assert all(s.geometry(n)==dims[n] for n in ALL-{2})
    assert title_visible(2,snap(2,'overlay-responsive-resize'))
    close_overlay(2);tile(2)
    assert same(before_stage,snap(2,'overlay-resize-restored-stage'),PANEL)
    # Independent simultaneously open local panels, not a shared global flag.
    open_overlay(1);open_overlay(2);open_overlay(5)
    for n in (1,2,5):assert title_visible(n,snap(n,f'independent-overlay-{n}'))
    close_overlay(2)
    for n in (1,5):assert title_visible(n,snap(n,f'overlay-{n}-unaffected-by-other-X'))
    close_overlay(5)
    # Original bank transitions leave the floating panel in the same host.
    bank(1,1,1);assert title_visible(1,snap(1,'overlay-kept-bank1'))
    bank(1,2,2);assert title_visible(1,snap(1,'overlay-kept-bank2'))
    bank(1,2,0);assert title_visible(1,snap(1,'overlay-kept-after-bank-repeat'))
    close_overlay(1);assert visible_windows()==all_ids

def native_private():
    assert f'native-view: imported profile={a.private_profile} page={a.private_page}' in s.logs()
    initial=base_screens()
    for n in range(1,7):
        open_overlay(n)
        bank(n,1,1);bank(n,2,2);bank(n,2,0)
        mark=len(s.logs());s.key('Escape')
        s.wait_log(f'command-overlay: Esc screen={n} (kept open)',mark)
        close_overlay(n);open_overlay(n);close_overlay(n,'nav')
        assert visible_windows()==initial
    open_overlay(5);geometry=s.geometry(5)
    s.toggle_screen(5);assert visible_windows(ALL-{5})=={n:x for n,x in initial.items() if n!=5}
    s.toggle_screen(5);assert visible_windows()==initial and s.geometry(5)==geometry
    close_overlay(5)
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
    logs=s.logs();assert not re.search(r'(?im)^(?:art-?net|sacn):\s+\S+',logs)
    assert all(int(x)==0 for x in re.findall(r'(?m)^tick: .*? frames=(\d+)',logs))
    result={'binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),
            'arch_native_xvfb':a.arch_native_server,'private_native':private,
            'output_frames':0,'events':events}
    (root/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(f'PASS: real floating Command Overlay, six genuine X11 hosts, {len(events)} verified events; output disabled; private={private}.',flush=True)
except BaseException:
    if private:raise RuntimeError('Private native overlay gate failed; inspect restricted session locally') from None
    raise
finally:
    if s is not None:s.close()

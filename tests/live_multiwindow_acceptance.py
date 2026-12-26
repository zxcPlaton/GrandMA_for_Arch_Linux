"""Simultaneous native X11 screens, one programmer and independent workspaces.

Ordinary no-argument launch, authenticated disposable X server, private profile
and synthetic data. Six non-overlapping clients receive real XTest input by
distinct XID; no command to switch a shared window or app test mode is used.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path
import shutil
import subprocess
from PIL import ImageChops, ImageGrab
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--display-number',type=int,default=365)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path)
p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true')
a=p.parse_args()
root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
package=root/'package';(package/'bin').mkdir(parents=True)
binary=package/'bin/gma2-port';shutil.copy2(a.binary,binary)
session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
if a.arch_root:app[app.index('--chdir')+1]='/root'
s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
       launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
       env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')},screen_size=(4096,1840))
ALL=set(range(1,7))
PANEL=(20,28,1060,448)
DMX=(20,35,100,54)
FIXTURE=(22,36,380,70)
events=[]

def same(a,b,region):
    return ImageChops.difference(a.crop(region),b.crop(region)).getbbox() is None

def snap(n,name):
    return s.grab(name,screen=n)

def inventory(label,expected):
    """Use X server's named clients, not the application's screen log."""
    live=s.windows()
    assert set(live)==expected,(label,live,expected)
    assert len(set(live.values()))==len(live)
    info={n:{'xid':hex(xid),'geometry':s.geometry(n)} for n,xid in live.items()}
    for n,r in info.items():
        x,y,w,h=r['geometry']
        assert 0<=x<x+w<=4096 and 0<=y<y+h<=1840,(n,r)
        for k,r2 in info.items():
            if k<=n:continue
            u,v,ww,hh=r2['geometry']
            assert x+w<=u or u+ww<=x or y+h<=v or v+hh<=y,(n,k,r,r2)
    (root/(label+'.xwininfo.txt')).write_text(subprocess.check_output(
        ['xwininfo','-root','-tree'],env=s.env,text=True))
    events.append({'event':label,'windows':info})
    return live

def tile(n,w=1280,h=800):
    s.move_resize(n,1360*((n-1)%3),900*((n-1)//3),w,h)

def target(n):
    # Change the harness coordinate origin ONLY. A physical click, not a
    # scripted focus or raise, must activate the native app window.
    s.select_window(n,raise_window=False,focus=False)

def activate(n,x,y,needle=None):
    target(n);start=len(s.logs());previous_focus=s.focus()
    if needle:s.click_wait(x,y,needle)
    else:s.click(x,y)
    if previous_focus!=s.win:s.wait_log(f'screen-window: activated screen={n}',start)
    assert s.focus()==s.win,(n,'pointer press did not focus the actual client')
    return s.logs()[start:]

def basic(n,index,label,tab=None):
    activate(n,360,340,f'basic-window: opened screen={n+2 if n<=4 else n-3}')
    if tab is not None:s.basic_tab(tab)
    s.basic_item(index,f'type={label}')

def command(text):
    s.select_window(1,raise_window=False,focus=True)
    s.cmd(text)

def close_and_reopen(n,kind):
    original=snap(n,f'{kind}-before-close')
    before=s.windows();geometry=s.geometry(n);target(n)
    if kind=='wm':s.close_window(n)
    else:s.toggle_screen(n)
    remaining=inventory(kind+'-closed',ALL-{n})
    assert all(remaining[i]==before[i] for i in remaining),'one close destroyed another screen'
    assert s.app.poll() is None,'child close stopped the desk'
    s.toggle_screen(n)
    assert s.geometry(n)==geometry,'reopened child lost its X11 geometry'
    opened=inventory(kind+'-reopened',ALL)
    assert all(opened[i]==before[i] for i in remaining)
    assert same(original,snap(n,f'{kind}-layout-retained'),PANEL),'child reopen lost its working arrangement'

try:
    s.wait_log('default holds 0 fixture(s)')
    tile(1)
    first=inventory('fresh-command-only',{1})
    base_command=snap(1,'01-clean-command')
    for n in range(2,7):
        s.toggle_screen(n);tile(n)
    initial_ids=inventory('all-six-simultaneous',ALL)
    assert initial_ids[1]==first[1]
    # The visible window-move handle relocates the actual Screen 2 XID.
    # XTest motion in root coordinates is appropriate during this drag
    # because the target client origin changes while the button is held.
    before={n:s.geometry(n) for n in ALL}
    target(2)
    rx,ry=s.motion(1246,763)
    start=len(s.logs())
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XSync(s.d,0)
    s.wait_log('screen-window: move begin screen=2',start)
    s.xt.XTestFakeMotionEvent(s.d,0,rx+24,ry+30,0);s.x.XSync(s.d,0)
    s.wait_pointer(rx+24,ry+30,1,True)
    s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XSync(s.d,0)
    s.wait_log('screen-window: move end screen=2',start)
    x,y,w,h=before[2]
    assert s.geometry(2)==(x+24,y+30,w,h)
    assert all(s.geometry(n)==before[n] for n in ALL-{2})
    assert inventory('native-window-move-only-one',ALL)==initial_ids
    tile(2)
    ImageGrab.grab(xdisplay=s.display).save(root/'02-six-native-windows.png')
    empty={n:snap(n,'empty-%d'%n) for n in range(2,7)}
    # Five independently mouse-created workspaces, never a saved seed.
    basic(2,2,'Fixture Sheet')
    basic(3,1,'DMX')
    basic(4,4,'Group Grid',tab=1)
    basic(5,0,'Channel Sheet')
    basic(6,4,'Cue Sheet')
    configured={n:snap(n,'configured-%d'%n) for n in range(2,7)}
    assert all(not same(empty[n],configured[n],PANEL) for n in configured)
    assert same(base_command,snap(1,'03-command-layout-untouched'),(5,240,740,520))
    assert inventory('layout-edit-kept-xids',ALL)==initial_ids
    # External windows expose independent measured bank modes. Bank toggle
    # must keep the original external grid and must not mutate its sibling.
    activate(5,1244,254,'console: Executor 1-15\n101-115 -> view 2')
    low=snap(5,'extern5-bank-1')
    activate(6,1244,327,'console: Executor 16-30\n116-130 -> view 3')
    high=snap(6,'extern6-bank-2')
    assert not same(configured[5],low,PANEL) and not same(configured[6],high,PANEL)
    assert same(low,snap(5,'extern5-independent-bank'),PANEL)
    activate(5,1244,254,'console: Executor 1-15\n101-115 -> view 2')
    assert same(configured[5],snap(5,'extern5-channel-restored'),PANEL)
    assert same(high,snap(6,'extern6-independent-bank'),PANEL)
    activate(6,1244,327,'console: Executor 16-30\n116-130 -> view 3')
    assert same(configured[6],snap(6,'extern6-cue-restored'),PANEL)
    command('Patch Fixture 71 At Universe 1 Address 1 Type Dimmer')
    command('Patch Fixture 72 At Universe 1 Address 2 Type Dimmer')
    fixture_zero=snap(2,'04-fixture-patched')
    dmx_zero=snap(3,'05-dmx-patched-zero')
    channel_zero=snap(5,'06-channel-patched-zero')
    assert not same(configured[2],fixture_zero,FIXTURE)
    # Enter the start of one command on Command, then physically submit using
    # the secondary screen Wing. The shared line is not a copy.
    s.select_window(1,raise_window=False,focus=True)
    start=len(s.logs());s.type('Fixture 71 At 42');s.wait_log('cmd="Fixture 71 At 42"',start)
    activate(2,1246,690,'command-wing: open=1')
    s.overlay_key("Please",'cmd: "Fixture 71 At 42" -> ok=1')
    s.wing(False)
    fixture_lit=snap(2,'07-fixture-shared-programmer')
    dmx_lit=snap(3,'08-dmx-live-while-inactive')
    channel_lit=snap(5,'09-channel-live-while-inactive')
    assert not same(fixture_zero,fixture_lit,FIXTURE)
    assert not same(dmx_zero,dmx_lit,DMX),'inactive DMX screen not updated by shared programmer'
    assert not same(channel_zero,channel_lit,PANEL),'inactive Channel Sheet did not reflect the shared programmer'
    activate(2,37,41,'fixture-select: row 0 fixture 71 -> ok=1')
    s.cmd('At 67')
    dmx_changed=snap(3,'10-dmx-updated-from-fixture-window')
    assert not same(dmx_lit,dmx_changed,DMX)
    command('Store Cue 1')
    cue=snap(6,'11-cue-on-inactive-extern')
    assert not same(configured[6],cue,PANEL),'inactive cue screen did not show stored cue'
    command('Clear');command('Clear');command('Clear');command('Go Cue 1')
    assert not same(dmx_zero,snap(3,'12-playback-shared'),DMX)
    ImageGrab.grab(xdisplay=s.display).save(root/'12-six-native-windows-shared-backend.png')
    # A real momentary Flash cannot remain latched if a different native
    # window gains focus while the source button is still physically held.
    command('Off Sequence 1')
    command('Assign Executor 201 Sequence 1')
    command('Assign Flash Executor 201')
    dark=snap(3,'flash-before-hold')
    assert same(dmx_zero,dark,DMX)
    s.select_window(1,raise_window=False,focus=True)
    fx,fy=s.motion(32,736);start=len(s.logs())
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XSync(s.d,0)
    try:
        s.wait_pointer(fx,fy,1,True)
        s.wait_log('workspace: executor 201 key ok=1',start)
        assert not same(dark,snap(3,'flash-held-output'),DMX),'physical Flash did not actuate'
        mark=len(s.logs())
        # A window-manager focus change is legal even during a mouse hold.
        s.select_window(3,raise_window=False,focus=True)
        s.wait_log('screen-window: activated screen=3',mark)
        assert same(dark,snap(3,'flash-released-by-other-window-focus'),DMX),'FocusOut left a latched Flash'
        x,y,_,_=s.geometry(3)
        s.xt.XTestFakeMotionEvent(s.d,0,x+100,y+100,0);s.x.XSync(s.d,0)
    finally:
        s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XSync(s.d,0)
    assert same(dark,snap(3,'flash-physical-release-on-other-window'),DMX),'cross-window release left a latched Flash'
    command('Save flash-check.show')
    saved_flash=(session/'flash-check.show').read_text()
    assert any(line.startswith('executor 201 ') and 'button=Flash' in line and ' on=0 ' in line
               for line in saved_flash.splitlines()),'Flash executor remained active'
    command('Go Cue 1')
    # Only one X11 client resizes. Other clients retain their dimensions.
    before={n:s.geometry(n) for n in ALL}
    before_panels={n:snap(n,'resize-before-%d'%n) for n in (2,4,5,6)}
    s.move_resize(3,*before[3][:2],1320,840)
    changed=inventory('single-client-resized',ALL)
    assert changed==initial_ids and s.geometry(3)==(*before[3][:2],1320,840)
    assert all(s.geometry(n)==before[n] for n in ALL-{3})
    assert all(same(image,snap(n,'resize-unaffected-%d'%n),PANEL)
               for n,image in before_panels.items()),'resize changed another live workspace'
    close_and_reopen(3,'wm')
    tile(3)
    assert same(dmx_changed,snap(3,'13-dmx-resize-returned'),DMX)
    close_and_reopen(6,'toggle')
    # Close a child with a genuine nested Backup editor active. Neither
    # a hidden modal nor an unconfirmed file write may leak into Command.
    prior=snap(2,'child-before-backup')
    activate(2,1246,690,'command-wing: open=1')
    s.overlay_key("Backup",'backup: opened')
    menu=snap(2,'child-backup-menu')
    s.backup_menu('save')
    path_editor=snap(2,'child-backup-path')
    assert not same(menu,path_editor,(220,200,730,448)),'Save path editor did not open'
    s.type('must-not-be-saved.show')
    modal=snap(2,'child-backup-path-before-close')
    assert not same(path_editor,modal,(220,200,1040,360)),'nested path editor did not receive filename'
    assert not same(prior,modal,(220,200,730,448))
    s.close_window(2)
    inventory('backup-child-closed',ALL-{2})
    assert not (session/'must-not-be-saved.show').exists()
    command('Page 1')  # the nested editor must not intercept this real command
    s.toggle_screen(2);tile(2)
    assert same(prior,snap(2,'child-after-abandoned-backup'),(20,28,730,448))
    assert not (session/'must-not-be-saved.show').exists()
    inventory('backup-child-reopened',ALL)
    # One named View belongs to S4. Clearing and recalling it cannot erase
    # the independent Cue or Fixture screens.
    activate(4,1246,690,'command-wing: open=1')
    s.overlay_key("Store","console: Store -> line='Store ");s.wing(False)
    s.numbered_view(1,'view-button: store dialog screen=4 slot=1')
    s.type('S4 group');s.key('Return');s.wait_log('view-button: stored screen=4 slot=1')
    group=snap(4,'14-group-before-clear');fixture=snap(2,'14-fixture-before-clear')
    activate(4,360,520,'basic-window: opened screen=6')
    s.basic_clear('basic-window: cleared active screen=6')
    assert same(empty[4],snap(4,'15-screen4-cleared'),PANEL)
    assert same(fixture,snap(2,'16-screen2-unaffected'),PANEL)
    s.numbered_view(1,'view-button: recalled screen=4 slot=1')
    assert same(group,snap(4,'17-group-recalled'),PANEL)
    inventory('view-recall-kept-six',ALL)
    # A real CMD Scr press on Screen 4 returns focus to Command without
    # closing or replacing Screen 4 (or any of its siblings).
    target(4);s.click_wait(1159,740,"console: CMD\nScr -> view 0")
    assert s.focus()==s.windows()[1],'native CMD Scr did not focus the existing Command window'
    assert set(s.windows())==ALL
    # Store only synthetic show data; restart the real executable with no
    # args and the same private profile. Explicit Load restores show data.
    command('Save multiwindow.show')
    f=session/'multiwindow.show';assert f.is_file()
    assert 'patch 71 universe=1 address=1' in f.read_text()
    s.restart('restart.log');s.wait_log('working-layout: restored six screens')
    tile(1)
    # Don't require OS window visibility to persist across a new process.
    for n in range(2,7):
        if n not in s.windows():s.toggle_screen(n)
        tile(n)
    inventory('restart-six-restored',ALL)
    s.wait_log('default holds 0 fixture(s)')
    for n in range(2,7):
        image=snap(n,'restored-layout-%d'%n)
        assert not same(empty[n],image,PANEL),n
        # The recognizable no-fixture sheet/grid was captured before patch
        # creation. This checks restored window content, not merely a changed
        # focus color, pending popup, or different screen dimensions.
        assert same(configured[n],image,PANEL),(n,'restored arrangement changed before explicit show Load')
    command('Load multiwindow.show')
    command('Go Cue 1')
    assert not same(dmx_zero,snap(3,'18-explicit-restored-show-shared'),DMX)
    # Closing Command must end the single desk process and every native client.
    s.close_window(1);s.app.wait(timeout=10)
    assert not s.windows(mapped_only=False),'closing Command did not close every client'
    traces=(session/'desk.log').read_text()+(session/'restart.log').read_text()
    assert not re.search(r'(?im)^(?:art-?net|sacn):\s+\S+',traces)
    assert all(int(x)==0 for x in re.findall(r'(?m)^tick: .*? frames=(\d+)',traces)),'network output was active'
    result={'binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),
            'arch_native_xvfb':a.arch_native_server,'no_args':True,'fresh_private_profile':True,'output_frames':0,
            'shared_programmer_and_playback':True,'cross_window_flash_release':True,'six_independent_x11_windows':True,
            'native_window_move_handle':True,'child_close_cancels_nested_backup':True,'independent_geometry_and_close_reopen':True,'external_bank_isolation':True,'working_layout_restart':True,
            'named_view_scope':True,'window_evidence':events}
    (root/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    print('PASS: six simultaneously mapped native X11 clients, mouse-created layouts, shared programmer/playback, independent resize and close/reopen, scoped View and private profile restart.',flush=True)
finally:s.close()

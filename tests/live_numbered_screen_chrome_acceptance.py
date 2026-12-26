"""Expanded numbered screens, temporary physical Command Wing, real View buttons."""
import argparse
import shutil
from pathlib import Path
from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command,arch_server_command
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--display-number',type=int,default=252)
p.add_argument('--arch-root',type=Path);p.add_argument('--arch-native-server',action='store_true');p.add_argument('--arch-x11',type=Path)
a=p.parse_args();root=a.output.resolve();root.mkdir(parents=True,exist_ok=False)
package=root/'package';(package/'bin').mkdir(parents=True);shutil.copy2(a.binary.resolve(),package/'bin/gma2-port')
runner=launch_command(package,root/'session',a);server=arch_server_command(root/'session',a)
s=Desk(package/'bin/gma2-port',a.xvfb,root/'session',number=a.display_number,tcp_loopback=a.tcp_loopback,
       launch_argv=runner,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
       env_overrides={'HOME':str(root/'session'),'XDG_DATA_HOME':str(root/'session/data')})
def same(x,y,region):return ImageChops.difference(x.crop(region),y.crop(region)).getbbox() is None
panel=(20,45,1060,465)
try:
    # The actual Command screen remains the full old physical desk.
    command=s.grab('01-command-wing')
    s.screen(2)
    empty=s.grab('02-wide-empty')
    assert not same(command,empty,(790,60,1060,450)), 'Physical Command key area still occupies numbered workspace'
    s.wing(True)
    empty_overlay=s.grab('02a-overlay-over-empty')
    s.wing(False);assert same(empty,s.grab('02b-empty-restored'),panel)
    s.click_wait(360,340,'basic-window: opened screen=4')
    s.basic_tab(4)
    s.basic_item(13,'basic-window: opened Stage with native 3D')
    stage=s.grab('03-wide-stage')
    assert not same(empty,stage,(855,45,1055,450)), 'Stage did not occupy the reclaimed right-hand workspace'
    s.wing(True)
    over=s.grab('04-floating-command-overlay')
    left,top,w,h=s.overlay_rect()
    assert same(stage,over,(20,45,left-4,450))
    assert same(stage,over,(left+4,45,1060,top-4))
    assert not same(stage,over,(left+4,top+4,1060,450))
    # The same floating panel over two genuinely different workspaces must
    # preserve an attenuated image of the background in its measured gap.
    gap=s.overlay_box((66,145,22,195))
    def distance(a,b,region):
        d=ImageChops.difference(a.crop(region).convert('RGB'),b.crop(region).convert('RGB'))
        return sum(sum(pixel) for pixel in d.getdata())
    underlying=distance(empty,stage,gap)
    composite=distance(empty_overlay,over,gap)
    assert underlying>0 and 0<composite<underlying,(underlying,composite)
    # A *transparent* blank gap still owns its press and wheel. The Stage
    # underneath must not receive the event or lose its exact saved layout.
    mark=len(s.logs());s.overlay_key("Background");s.overlay_key("Background",button=4)
    assert not any(k in s.logs()[mark:] for k in ('stage-3d:','workspace: focus window','window-drag:','basic-window: opened')), 'Covered window received a transparent overlay click'
    s.wing(False);assert same(stage,s.grab('05-overlay-dismissed'),panel)
    s.wing(True);s.overlay_key("Store","console: Store -> line='Store ");s.wing(False)
    s.numbered_view(1,'view-button: store dialog screen=2 slot=1')
    s.type('Expanded Stage');s.key('Return');s.wait_log('view-button: stored screen=2 slot=1')
    s.screen(3)
    third=s.grab('06-screen3-independent')
    s.screen(2)
    s.click_wait(360,520,'basic-window: opened screen=4')
    s.basic_clear('basic-window: cleared active screen=4')
    assert same(empty,s.grab('07-screen2-cleared'),panel)
    s.numbered_view(1,'view-button: recalled screen=2 slot=1')
    assert same(stage,s.grab('08-expanded-view-recalled'),panel)
    s.screen(3)
    assert same(third,s.grab('09-screen3-unchanged'),panel)
    s.numbered_command();returned=s.grab('10-command-restored')
    # The last pressed CMD key is highlighted; all other hardware pixels
    # in the physical command region must remain unchanged.
    assert same(command,returned,(760,50,1110,600))
    assert same(command,returned,(1110,85,1150,600))
    assert 'cmd: "' not in s.logs()
    print('PASS: actual responsive numbered workspace, compact View rail, translucent floating Overlay, inert covered chrome, Store/Recall and independent screens; no typed desk commands or lighting output',flush=True)
finally:s.close()

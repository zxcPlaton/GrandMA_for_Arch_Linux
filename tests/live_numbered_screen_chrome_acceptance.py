"""Expanded numbered screens, temporary physical Command Wing, real View buttons."""
import argparse
from pathlib import Path
from PIL import ImageChops
from live_x11_driver import Desk
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--display-number',type=int,default=252)
a=p.parse_args();s=Desk(a.binary,a.xvfb,a.output,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=[str(a.binary.resolve())])
def same(x,y,region):return ImageChops.difference(x.crop(region),y.crop(region)).getbbox() is None
panel=(20,45,1060,465)
try:
    # The actual Command screen remains the full old physical desk.
    command=s.grab('01-command-wing')
    s.click_wait(1230,478,'console: Screen 2 -> view 4')
    empty=s.grab('02-wide-empty')
    assert not same(command,empty,(790,60,1060,450)), 'Original Command Wing still occupies numbered workspace'
    s.click_wait(360,340,'basic-window: opened screen=4')
    s.numbered_menu(521,284,'basic-window: tab=4')
    s.numbered_menu(484,445,'basic-window: opened Stage with native 3D')
    stage=s.grab('03-wide-stage')
    assert not same(empty,stage,(855,45,1055,450)), 'Stage did not occupy the reclaimed right-hand workspace'
    s.wing(True)
    over=s.grab('04-temporary-command-wing')
    assert same(stage,over,(20,45,730,450));assert not same(stage,over,(790,60,1060,450))
    # Deliberately click empty chrome: the covered Stage must not see the
    # press/wheel, and the same working framebuffer must return after close.
    mark=len(s.logs());s.click(742,100);s.click(742,100,button=4)
    assert 'stage-3d:' not in s.logs()[mark:]
    s.wing(False);assert same(stage,s.grab('05-wing-dismissed'),panel)
    s.wing(True);s.click_wait(778,384,"console: Store -> line='Store ");s.wing(False)
    s.numbered_view(1,'view-button: store dialog screen=2 slot=1')
    s.type('Expanded Stage');s.key('Return');s.wait_log('view-button: stored screen=2 slot=1')
    s.click_wait(1230,555,'console: Screen 3 -> view 5')
    third=s.grab('06-screen3-independent')
    s.click_wait(1230,478,'console: Screen 2 -> view 4')
    s.click_wait(360,520,'basic-window: opened screen=4')
    s.numbered_menu(559,253,'basic-window: cleared active screen=4')
    assert same(empty,s.grab('07-screen2-cleared'),panel)
    s.numbered_view(1,'view-button: recalled screen=2 slot=1')
    assert same(stage,s.grab('08-expanded-view-recalled'),panel)
    s.click_wait(1230,555,'console: Screen 3 -> view 5')
    assert same(third,s.grab('09-screen3-unchanged'),panel)
    s.numbered_command();assert same(command,s.grab('10-command-restored'),(760,50,1150,600))
    assert 'cmd: "' not in s.logs()
    print('PASS: actual 84%-width numbered workspace, compact View rail, temporary Wing, inert covered chrome, Store/Recall and independent screens; no typed desk commands or lighting output',flush=True)
finally:s.close()

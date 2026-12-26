"""Chapter 10 mouse options, Save to Default and delete/recreate. Synthetic patch only."""
from live_x11_driver import Desk
from PIL import ImageChops
import argparse,pathlib

p=argparse.ArgumentParser()
p.add_argument('binary',type=pathlib.Path)
p.add_argument('xvfb',type=pathlib.Path)
p.add_argument('output',type=pathlib.Path)
p.add_argument('--tcp-loopback',action='store_true')
a=p.parse_args()
s=Desk(a.binary,a.xvfb,a.output,number=197,tcp_loopback=a.tcp_loopback)
try:
    # Synthetic programmer state only. Navigation and options use the real visible controls.
    s.cmd('Patch Fixture 1 At Universe 1 Address 1 Type RGB')
    s.cmd('Patch Fixture 2 At Universe 1 Address 4 Type Dimmer')
    s.cmd('Fixture 1 At Red Full')
    s.cmd('Fixture 1 At 50')
    s.screen(2)
    s.click_wait(360,340,'basic-window: opened screen=4')
    s.numbered_menu(365,333,'basic-window: created cell=1 type=Fixture Sheet')
    before=s.grab('fixture_before')
    s.click_wait(26,10,'workspace: sheet options cell 0')
    s.click_wait(552,94,'sheet: tab 2')
    default=s.grab('display_initial')
    s.click_wait(887,190,'fixture: symbol output -> 1')
    s.click_wait(887,212,'fixture: symbol feature -> 1')
    s.click(887,344)
    s.click_wait(887,432,'fixture: hide empty -> 1')
    s.click_wait(887,454,'fixture: merge same values -> 1')
    s.click_wait(887,454,'fixture: merge same values -> 0')
    configured=s.grab('display_configured')
    assert ImageChops.difference(default.crop((202,110,902,469)),configured.crop((202,110,902,469))).getbbox()
    s.click_wait(282,63,'saved Fixture Sheet defaults')
    assert (s.root/'config/gma2-port/sheet-defaults.txt').is_file()
    s.click_wait(822,63,'closed by X')
    rendered=s.grab('fixture_configured')
    # The zero-output patched dimmer row must remain present when Hide Empty Cells is enabled.
    # Names and rows remain visible; only the unsupported feature cell may disappear.
    assert ImageChops.difference(before.crop((20,47,132,68)),rendered.crop((20,47,132,68))).getbbox() is None
    # The output indicator is explicitly derived from the simulation frame, not UI accent color.
    # A red sample at 50% is approximately 128 red, zero green and blue.
    assert any(115 <= r <= 140 and g==0 and b==0 for r,g,b in list(rendered.crop((192,33,224,50)).convert('RGB').getdata()))
    s.click_wait(26,10,'workspace: sheet options cell 0')
    s.click_wait(642,63,'deleted')
    s.click_wait(360,340,'basic-window: opened screen=4')
    s.numbered_menu(365,333,'basic-window: created cell=1 type=Fixture Sheet')
    new=s.grab('fixture_recreated')
    assert ImageChops.difference(rendered.crop((20,33,1045,68)),new.crop((20,33,1045,68))).getbbox() is None
    s.click_wait(26,10,'workspace: sheet options cell 0')
    s.click_wait(552,94,'sheet: tab 2')
    restored=s.grab('display_recreated')
    assert ImageChops.difference(configured.crop((202,110,902,469)),restored.crop((202,110,902,469))).getbbox() is None
    print('ok: real Chapter 10 display clicks, Auto simulated RGB, retained zero-output row, saved defaults in new Fixture Sheet and matching pixels',flush=True)
finally:
    s.close()

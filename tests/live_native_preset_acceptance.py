"""Actual X11 native PRE04/PRE01 import and sparse pool recall acceptance.

Generated native show only. Real separate screen windows, real view rail and
preset cells, no direct backend setup hooks or physical output.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path
import shutil
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command,arch_server_command
from native_preset_entrypoint import build,assert_cue

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path)
p.add_argument('xvfb',type=Path)
p.add_argument('output',type=Path)
p.add_argument('--display-number',type=int,default=471)
p.add_argument('--tcp-loopback',action='store_true')
p.add_argument('--arch-root',type=Path)
p.add_argument('--arch-x11',type=Path)
p.add_argument('--arch-native-server',action='store_true')
a=p.parse_args()
out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
binary=package/'bin/gma2-port'
shutil.copy2(a.binary.resolve(),binary)
binary_hash=hashlib.sha256(binary.read_bytes()).hexdigest()
native=package/'shows/native-presets.show.gz';build(native,with_views=True)
source_hash=hashlib.sha256(native.read_bytes()).hexdigest()
session=out/'session'
cmd=launch_command(package,session,a)
xserver=arch_server_command(session,a)
app_show='/opt/shows/native-presets.show.gz' if a.arch_root else str(native)
save_host=session/'own-native-presets.show'
save_client='/root/own-native-presets.show' if a.arch_root else str(save_host)
s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
       launch_argv=cmd+['--open',app_show],launch_cwd=package,
       xvfb_argv=xserver,xvfb_auth='/root/auth' if xserver else None,
       env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
try:
    s.wait_log('native-view: imported profile=1 page=1')
    s.wait_log('presets-loaded: 5')
    s.cmd('Fixture 1')
    s.screen(2);s.grab('native-color-working')
    s.numbered_view(3,'view-button: recalled screen=2 slot=3')
    # 16x8 measured imported pool, header tile occupies physical column 0.
    # Slot 5 is physical column 5 (center x=380), first row near y=54.
    s.click_wait(380,54,'pool-click: row 4 (preset 4.5)')
    s.wait_log('Applied preset 4.5 to 1 fixture(s), 1 value(s)')
    s.grab('native-color-recalled')
    s.screen(3)
    s.numbered_view(3,'view-button: recalled screen=3 slot=3')
    s.click_wait(380,54,'pool-click: row 4 (preset 1.5)')
    s.wait_log('Applied preset 1.5 to 1 fixture(s), 1 value(s)')
    s.grab('native-dimmer-recalled')
    s.screen(1);s.cmd('Store Sequence 1 Cue 1');s.cmd('Save '+save_client)
    data=save_host.read_text()
    assert_cue(data,1,75,(1,5))
    assert {line for line in data.splitlines() if line.startswith('preset ')}=={
        'preset 0.1','preset 1.1','preset 1.5','preset 4.1','preset 4.5'},data
    assert hashlib.sha256(native.read_bytes()).hexdigest()==source_hash
    assert hashlib.sha256(binary.read_bytes()).hexdigest()==binary_hash
    ticks=re.findall(r'(?m)^tick: .*? frames=(\d+)',s.logs())
    assert ticks and all(int(v)==0 for v in ticks), 'Native preset gate must never transmit physical output'
    results={'binary_sha256':binary_hash,'native_arch_xvfb':a.arch_native_server,
             'native_type4_slot5_real_ui_recall':True,'native_type1_slot5_real_ui_recall':True,
             'native_source_unchanged':True,'own_saved_values_verified':True,
             'lighting_output_flags':[],'output_frames':0}
    (out/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    print('PASS: native preset windows PRE04/PRE01, real sparse slot5 GUI recall and own Save')
finally:
    s.close()

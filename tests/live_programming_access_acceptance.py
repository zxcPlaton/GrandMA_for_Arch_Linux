"""Actual X11 ordered MAtricks and scoped World gate, no user show or output.

Uses a fresh genuine desk, native windows, actual pool tiles/physical keys,
command-line entry and exact independently parsed saved objects. The fixture
World option is intentionally separate: select it only once production display
and hit routes declare that specific readiness. No hidden product hooks.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil

from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import (make_window, first_frame, hardware, pool_point,
                                    layout_geometry, fit, view_click, view_drag, center, same, image_rect)
from live_selection_pool_acceptance import parse_saved


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=561);p.add_argument('--tcp-loopback',action='store_true')
    p.add_argument('--arch-root',type=Path);p.add_argument('--arch-x11',type=Path)
    p.add_argument('--arch-native-server',action='store_true');p.add_argument('--fixture-world',action='store_true')
    a=p.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
    digest=hashlib.sha256(binary.read_bytes()).hexdigest();session=out/'session'
    launch=launch_command(package,session,a);server=arch_server_command(session,a)
    s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=launch,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    def command(text,ok=True):
        s.screen(1);return s.cmd(text,ok=ok)
    def group(n):command(f'Store Group {n}')
    def physical(host,key):
        s.screen(host);s.wing(True)
        s.overlay_key(key,f'matricks-key: {key} ok=1')
        s.wing(False)
    def tile(host,slot,kind):
        s.screen(host);s.click_wait(*pool_point(first_frame(s),slot),f'selection-pool: cell=0 kind={kind} ok=1')
    def actual_frame():
        if s.active_screen<5:return first_frame(s)
        _,_,w,h=s.geometry();active=min(w,h*1266//789);aw=active*1083//1266-2;ah=h-2;gap=max(1,aw//60)
        return 1+gap,1,aw-2*gap,ah*4//5
    def save(name):
        path=session/name;client='/root/'+name if a.arch_root else str(path)
        command('Save '+client)
        rows=[shlex.split(line) for line in path.read_text().splitlines() if line.strip()]
        groups={int(row[1]):list(map(int,row[2:])) for row in rows if row[0]=='group'}
        worlds={int(row[1]):row[2:] for row in rows if row[0]=='sp-world'}
        matrices={int(row[1]):row[2:] for row in rows if row[0]=='sp-matricks'}
        return path,client,groups,worlds,matrices,parse_saved(path)
    try:
        for fixture,address in ((1,1),(2,11),(3,21),(4,31)):
            command(f'Patch Fixture {fixture} At Universe 1 Address {address} Type RGBW')
        make_window(s,2,1,9,'MAtricks');make_window(s,3,1,18,'Worlds');make_window(s,4,0,2,'Fixture Sheet')
        command('Fixture 4 + 1 + 3 + 2');command('MAtricksInterleave 2')
        # Actual Store key and sparse user-created slot, not a direct state setter.
        s.screen(2);hardware(s,'Store');tile(2,7,3);s.grab('matricks-sparse-slot')
        tile(2,7,3);group(10)
        physical(2,'Next');group(11);command('At 40');command('Store Sequence 1 Cue 1')
        physical(1,'Next');group(12)
        physical(4,'Prev');group(13)
        command('All');group(14)
        command('NextRow');group(15)
        command('AllRows');group(16)
        physical(2,'Next');physical(3,'Set');group(17);physical(3,'Set');group(18)
        # Explicit re-selection of the *same* visible subset is a new authored
        # base even though the fixture IDs don't change at that instant.
        command('Fixture 4 + 3');command('All');group(19)
        # Visible Fixture Sheet hit is another genuine rebase; Next cannot
        # silently resurrect the pre-click four-fixture base.
        s.screen(4);f=first_frame(s)
        s.click_wait(f[0]+12,f[1]+18+14+7,'fixture-select: row 0 fixture 1 -> ok=1')
        command('All');group(20)
        command('ClearAll');command('Fixture 1 + 3')
        s.screen(3);hardware(s,'Store');tile(3,7,2);s.grab('world-authored-slot')
        # An actually authored fixture-only World; readiness must be truthful.
        command('Fixture 2 At 90');command('Fixture 1 + 2 + 3')
        if a.fixture_world:
            command('Store Layout 8');command('Layout 8')
            make_window(s,5,0,0,'Channel Sheet');make_window(s,6,4,9,'Layout View')
            canvas,buttons,_=layout_geometry(actual_frame())
            _,point=fit(canvas,[(0,0,1,1),(1,0,1,1),(2,0,1,1)])
            lx1,ly1=point(0,0);lx2,ly2=point(1,0);lx3,ly3=point(2,0)
            layout_full=s.grab('layout-full-world-before')
        command('World 7',ok=a.fixture_world)
        if a.fixture_world:
            command('Fixture 2',ok=False)
            # Original identities remain the hit targets; the second painted
            # row is actual fixture3, never hidden patch fixture2.
            s.screen(4);f=actual_frame();s.click_wait(f[0]+12,f[1]+18+14+7+13,'fixture-select: row 2 fixture 3 -> ok=1');group(24)
            # RGBW has exactly four physical channels. After World projection
            # the fifth compact channel cell is U1.021 (fixture3), NOT U1.011.
            s.screen(5);f=actual_frame();cw=f[2]//20
            s.click_wait(f[0]+4*cw+cw//2,f[1]+18+16+6,'addr=21 fixture=3 ok=1');group(25)
            s.screen(6);layout_scoped=s.grab('layout-scoped-world');assert not same(layout_full,layout_scoped,image_rect(canvas))
            command('Fixture 1');s.screen(6);view_click(s,lx2,ly2);group(26)  # hidden fixture2 must not retarget
            s.screen(6);view_drag(s,lx1,ly1,lx3,ly3);group(27)
            s.screen(6);s.click_wait(*center(buttons['Setup']),'layout-view: cell=0 ok=0')
            command('Fixture 1 + 2 + 3');group(21)
            command('At 65');command('Store Sequence 1 Cue 2');command('ClearAll');command('Off Fixture 2',ok=False)
            command('World 1');command('Fixture 2 At 99');command('Store Sequence 1 Cue 3')
        else:
            command('At 65');command('Store Sequence 1 Cue 2')
        command('ClearAll');command('Fixture 4 + 1 + 3 + 2');tile(2,7,3)
        physical(2,'Next');group(22)
        _,client,groups,worlds,matrices,saved=save('programming-access.show')
        expected={10:[4,1,3,2],11:[4,3],12:[1,2],13:[4,3],14:[4,1,3,2],15:[4,1],
                  16:[4,1,3,2],17:[4,1,3,2],18:[4,3],19:[4,3],20:[1],22:[4,3]}
        if a.fixture_world:expected.update({21:[1,3],24:[3],25:[3],26:[1],27:[1,3]})
        assert groups==expected,(groups,expected)
        assert worlds[7][-6:]==['0','2','1','3','A','0'],worlds[7]
        assert matrices[7][-2:]==['0','2'],matrices[7]
        assert saved['cues'][(1,1)]['v']=={3:40,4:40},saved['cues'][(1,1)]
        assert saved['cues'][(1,2)]['v']==({1:65,3:65} if a.fixture_world else {1:65,2:65,3:65}),saved['cues'][(1,2)]
        if a.fixture_world:assert saved['cues'][(1,3)]['v']=={2:99}
        command('Load '+client)
        command('Fixture 4 + 1 + 3 + 2');tile(2,7,3);physical(2,'Next');group(23)
        _,_,reloaded,worlds2,matrices2,data=save('programming-access-reloaded.show')
        assert reloaded=={**expected,23:[4,3]} and worlds==worlds2 and matrices==matrices2
        assert data['cues']==saved['cues']
        # Actual Backup New Show destroys only this synthetic temporary show.
        # It must reset the cursor/pools but not lose the application's verified
        # capability flags (which are not user-show state).
        s.screen(1);s.click_wait(1054,34,'backup: opened');s.backup_menu('new')
        s.type('MAtricks Fresh');s.click(652,558);s.click_wait(775,558,'backup: new ok=1 data-clear=1 profiles-clear=1');s.backup_menu('close')
        for fixture,address in ((11,1),(12,11),(13,21)):
            command(f'Patch Fixture {fixture} At Universe 1 Address {address} Type Dimmer')
        command('Fixture 13 + 11 + 12');command('MAtricksInterleave 2');physical(1,'Next');group(1)
        _,_,fresh_groups,fresh_worlds,fresh_matrices,fresh_data=save('programming-access-new.show')
        assert fresh_groups=={1:[13,12]} and fresh_data['cues']=={} and set(fresh_worlds)=={1} and set(fresh_matrices)=={1}
        ticks=re.findall(r'(?m)^tick: .*? frames=(\d+)',s.logs());assert ticks and all(int(v)==0 for v in ticks)
        assert hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'actual_x11':True,'ordered_matricks_groups':len(reloaded),
              'fixture_world_enabled':a.fixture_world,'persisted_exact':True,'backup_new_ma_tricks_ready':True,'output_frames':0},indent=2)+'\n')
        print('PASS: actual MAtricks Store/Recall, physical Next/Prev/Set across clients, typed rows/All, explicit rebase, World truthful access state, exact Saved objects')
    finally:s.close()

if __name__=='__main__':main()

"""Actual native Layout profile/window import through --open and GUI.

Generated synthetic native fixture only: measured widget codes, sparse slots,
strict class46 sentinel ownership and fixture geometry. Verify real native
Layout Pool/View clicks select the canonical port member, not the native raw
subfixture ID or author-facing fixture number. Unknown shapes stay unavailable.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import workspace, layout_geometry, fit, same, image_rect, view_click, click_button, link_choice
from native_layout_entrypoint import build, layout_records


def native_pool_point(frame,slot):
    # The imported full 16x8 cell grid preserves the real header tile.
    x,y,w,h=frame;y+=18;h-=18
    cols,rows=16,8;physical=slot
    c,r=physical%cols,physical//cols
    assert r<rows
    return (x+c*w//cols+(x+(c+1)*w//cols-x-c*w//cols)//2,
            y+r*h//rows+(y+(r+1)*h//rows-y-r*h//rows)//2)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path);parser.add_argument('xvfb',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--display-number',type=int,default=488)
    parser.add_argument('--tcp-loopback',action='store_true');parser.add_argument('--arch-root',type=Path)
    parser.add_argument('--arch-x11',type=Path);parser.add_argument('--arch-native-server',action='store_true')
    a=parser.parse_args()
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
    digest=hashlib.sha256(binary.read_bytes()).hexdigest()
    source=package/'shows/native-layout.show.gz';build(source)
    source_hash=hashlib.sha256(source.read_bytes()).hexdigest()
    session=out/'session'
    launch=launch_command(package,session,a);server=arch_server_command(session,a)
    client='/opt/shows/native-layout.show.gz' if a.arch_root else str(source)
    s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=launch+['--open',client],launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    try:
        s.wait_log('native-layouts: objects=3 complete=1 resolved=3 unresolved=0 unavailable=1')
        s.wait_log('native-view: imported profile=1 page=1')
        assert 'unsupported widget type LAY' not in s.logs()
        s.screen(3);canvas,buttons,menu=layout_geometry(workspace(s))
        blank=s.grab('native-layout-blank')
        s.screen(2);s.grab('native-layout-sparse-pool')
        s.click_wait(*native_pool_point(workspace(s),1),'layout-pool: cell=0 ok=1 selected=1')
        s.click_wait(*native_pool_point(workspace(s),2),'layout-pool: cell=0 ok=0 selected=1')
        s.screen(3)
        filled=s.grab('native-layout-actual-pair')
        assert not same(blank,filled,image_rect(canvas))
        _,point=fit(canvas,[(0,0,1,1),(1,0,1,1)])
        # Source fixture public ID1 / raw subfixture4 is the second
        # canonical port key. Actual UI click must select key2.
        view_click(s,*point(0,0));s.cmd('Store Group 77')
        click_button(s,buttons,'Setup',ok=False)
        s.numbered_view(1,'view-button: recalled screen=3 slot=1')
        # Native stored View restores the real widget, not a fake panel.
        s.grab('native-layout-recall')
        # A geometrically valid short LAYO widget without independently
        # verified settings must not silently follow the selected Layout.
        s.numbered_view(2,'view-button: recalled screen=3 slot=2')
        unbound=s.grab('native-layout-link-unavailable')
        assert not same(filled,unbound,image_rect(canvas))
        click_button(s,buttons,'Setup',ok=False)
        link_choice(s,buttons,menu,0) # explicit Link Selected, never silent retarget
        rebound=s.grab('native-layout-explicitly-rebound')
        assert not same(unbound,rebound,image_rect(canvas))
        s.numbered_view(1,'view-button: recalled screen=3 slot=1')
        s.screen(2)
        s.click_wait(*native_pool_point(workspace(s),4),'layout-pool: cell=0 ok=1 selected=4')
        s.screen(3);unavailable=s.grab('native-layout-unavailable-shapes')
        assert not same(filled,unavailable,image_rect(canvas))
        click_button(s,buttons,'Setup',ok=False)
        s.screen(1);saved=session/'native-layout-converted.show'
        converted='/root/native-layout-converted.show' if a.arch_root else str(saved)
        s.cmd('Save '+converted)
        selected,objects,items=layout_records(saved)
        assert selected==(4,1) and set(objects)=={1,3,4} and objects[4][1]==2 and 4 not in items
        assert items[1]==[(0,2,1,0.,0.,1.,1.),(0,1,2,1.,0.,1.,1.)]
        assert 'group 77 2\n' in saved.read_text(),saved.read_text()
        assert hashlib.sha256(source.read_bytes()).hexdigest()==source_hash and hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'source_sha256':source_hash,
            'native_widget_codes':['LAYP','LAYO'],'actual_gui_canonical_fixture':2,'partial_setup_refused':True,
            'unknown_shape_preserved':True,'sparse_hole_refused':True,'source_unchanged':True,'hardware_output_flags':[]},indent=2)+'\n')
        print('PASS: native LAYP/LAYO profile, sparse pool, real source geometry, canonical UI selection, unknown shape and Own conversion')
    finally:s.close()


if __name__=='__main__':main()

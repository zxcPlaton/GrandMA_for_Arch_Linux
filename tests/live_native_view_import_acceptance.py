"""Synthetic GUI acceptance of native .show.gz profile isolation.

The optional fixture directory is supplied only by the independent fixture
maker, never a user's show or vendor asset. Without one, this exercises the
negative profile case (valid native show with no profile) and refused Load.
Run in a fresh native Arch root with stock Xvfb, or on development Xvfb.
"""
import argparse
import hashlib
import gzip
import json
from pathlib import Path
import shutil
import time

from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from native_patch_entrypoint import build

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('package', type=Path, help='Independent gma2-port ELF or package directory containing bin/gma2-port')
p.add_argument('xvfb', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--tcp-loopback', action='store_true')
p.add_argument('--display-number', type=int, default=251)
p.add_argument('--arch-root', type=Path)
p.add_argument('--arch-native-server', action='store_true')
p.add_argument('--arch-x11', type=Path)
p.add_argument('--synthetic-fixtures', type=Path, help='Generator output with a.show.gz, b.show.gz and manifest.json')
a=p.parse_args()
root=a.output.resolve(); root.mkdir(parents=True, exist_ok=False)
package=root/'package'; package.mkdir(); (package/'bin').mkdir()
source=a.package.resolve();source=source if source.is_file() else source/'bin/gma2-port'
shutil.copy2(source,package/'bin/gma2-port')
elf_sha256=hashlib.sha256((package/'bin/gma2-port').read_bytes()).hexdigest()
fixtures=package/'shows'; fixtures.mkdir()
absent=fixtures/'absent.show.gz';build(absent,[366,365]);absent.write_bytes(gzip.compress(gzip.decompress(absent.read_bytes()),mtime=0))
(fixtures/'broken.show.gz').write_bytes(b'\x1f\x8b\x08\x00')
manifest=None
if a.synthetic_fixtures:
    src=a.synthetic_fixtures.resolve()
    manifest=json.loads((src/'manifest.json').read_text())
    for key in ('a','b','multi','badprofile'):
        shutil.copyfile(src/(key+'.show.gz'),fixtures/(key+'.show.gz'))
    # Each manifest entry declares two nonoverlapping views on Screen 2 and a
    # separate view on Screen 3. The known generator, not the application log,
    # supplies the names/slots and the expected nonempty view differences.
    for key in ('a','b'):
        for field in ('screen2_slot','screen2_alternate','screen3_slot'):
            assert 1 <= manifest[key][field] <= 10
        assert manifest[key]['screen2_slot'] != manifest[key]['screen2_alternate']
initial_hashes={x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in fixtures.glob('*.show.gz')}
binary=package/'bin/gma2-port'; session=root/'session'
cmd=launch_command(package,session,a)
xserver=arch_server_command(session,a)
app_root='/opt' if a.arch_root else str(package)
s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
       launch_argv=cmd,launch_cwd=package,xvfb_argv=xserver,xvfb_auth='/root/auth' if xserver else None,
       env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
panel=(15,30,1095,550)
def same(i,j,region=panel):
    return ImageChops.difference(i.crop(region),j.crop(region)).getbbox() is None

def screen(n):
    s.screen(n)

def wait_image(label,predicate):
    # The receipt is emitted before the X server necessarily presents the
    # resulting frame. In particular never use the still-open create menu
    # as a reference Stage. Keep the actual target pixels as the assertion.
    deadline=time.monotonic()+12
    while True:
        image=s.grab(label).convert('RGB')
        if predicate(image):return image
        assert time.monotonic()<deadline,f'Expected live frame not rendered: {label}'
        time.sleep(.25)

def recall(n,slot,label):
    screen(n);s.numbered_view(slot,f'view-button: recalled screen={n} slot={slot}')
    return s.grab(label)

def empty_button(n,slot,label):
    screen(n); before=s.grab(label+'-before');mark=len(s.logs())
    s.click(1159,(2*slot-1)*800//22,wait=.5)
    assert f'view-button: recalled screen={n} slot={slot}' not in s.logs()[mark:], 'Another show\'s View leaked'
    assert same(before,s.grab(label+'-after')), 'Empty view changed the workspace'

def load(name,ok=True,profile=None,path=None,skip_layout=False):
    s.wing(True);s.overlay_key("Backup",'backup: opened'); s.backup_menu('load')
    s.type(path or f'{app_root}/shows/{name}.show.gz');s.click(981,610)
    mark=len(s.logs());s.click_wait(966,610,f'backup: load ok={int(ok)}')
    if profile is not None:
        s.wait_log('native-view: select profile and page',mark)
        s.grab('native-profile-picker')
        s.click(450,270 if profile==2 else 240);s.click(670,270)
        s.click_wait(885,573,f'native-view: imported profile={profile} page=1')
    if skip_layout:
        s.wait_log('native-view: select profile and page',mark)
        s.click_wait(394,574,'native-view: layout skipped')
    # Backup's load log precedes layout projection and the synchronous redraw.
    # Wait for the state after the last accepted action before the close click.
    trace=s.logs();markers=['backup: load ok=','native-view: imported profile=','native-view: layout skipped']
    start=max(trace.rfind(m) for m in markers)
    s.wait_log('state:',start)
    # Failed Load remains in the path chooser; popup cross is common to both.
    mark=len(s.logs());s.backup_menu('close');s.wait_log('state:',mark)

try:
    screen(2); empty=s.grab('01-empty-screen2')
    s.click_wait(360,340,'basic-window: opened screen=4')
    s.basic_tab(4)
    s.basic_item(13,'basic-window: opened Stage with native 3D')
    stage=wait_image('02-local-stage',lambda im: im.getpixel((200,8))==(0,0,127) and im.getpixel((300,300))!=(26,26,26)); assert not same(stage,empty)
    s.wing(True);s.overlay_key("Store","console: Store -> line='Store ");s.wing(False)
    s.numbered_view(1,'view-button: store dialog screen=2 slot=1')
    s.type('Local sentinel');s.click_wait(668,565,'view-button: stored screen=2 slot=1')
    local_profile=session/'config/gma2port/views-v1.txt'
    old_local=local_profile.read_bytes()
    load('broken',False)
    recall(2,1,'03-refused-load-kept-local-stage'); kept=wait_image('03-refused-load-kept-local-stage',lambda im:same(im,stage)); assert same(kept,stage)
    mark=len(s.logs());load('absent');s.wait_log('native-view: profile missing',mark)
    empty_button(2,1,'04-no-profile-no-local-view')
    assert same(empty,s.grab('04-absent-layout-reset')), 'Previous working Stage layout leaked into profileless show'
    assert local_profile.read_bytes()==old_local, 'Native loading overwrote unrelated local profile'
    s.launch_argv=cmd+['--open',f'{app_root}/shows/absent.show.gz']
    s.restart('desk-startup-absent.log');empty_button(2,1,'04b-startup-no-profile-no-local-view')
    if manifest:
        # Distinguish both layouts through real screen pixels, independent
        # recalls, repeated successful Load, and stale-button rejection.
        def verify(key,tag):
            v=manifest[key]
            screen(2);working=s.grab(tag+'-working2')
            first=recall(2,v['screen2_slot'],tag+'-screen2')
            assert same(working,first), 'Stored View does not match imported working Display'
            if key=='a':
                # Imported native Stage is Plan. Act on its real control to
                # verify the type is not an unrelated/chosen-looking panel.
                s.click_wait(55,44,'stage-3d: control=0 enabled=1 ok=1')
                assert not same(first,s.grab(tag+'-stage-3d'))
                assert same(first,recall(2,v['screen2_slot'],tag+'-stage-plan-restored'))
            screen(4);empty4=s.grab(tag+'-screen4-factory');assert same(empty,empty4,panel), 'Missing or explicitly empty display inherited previous working layout'
            screen(3);working3=s.grab(tag+'-working3')
            third=recall(3,v['screen3_slot'],tag+'-screen3')
            assert same(working3,third), 'Stored View does not match imported working Display 3'
            second=recall(2,v['screen2_alternate'],tag+'-alternate')
            assert not same(first,second), 'Two imported geometry/options indistinguishable'
            # Alternate is explicitly right-half only. The left-half must be
            # uncovered, not an automatic window-grid arrangement.
            assert same(empty,second,(15,30,500,550)), 'Imported right-half geometry is wrong'
            if key=='b':
                s.click_wait(590,44,'stage-3d: control=0 enabled=1 ok=1')
                assert not same(second,s.grab(tag+'-right-stage-3d'))
                assert same(second,recall(2,v['screen2_alternate'],tag+'-right-stage-plan-restored'))
            screen(3);assert same(third,s.grab(tag+'-screen3-unchanged'))
            assert same(first,recall(2,v['screen2_slot'],tag+'-screen2-again'))
            return first,third
        load('a');s.wait_log('native-view: imported profile=1 page=1');original=verify('a','05-a')
        s.wait_log('unsupported widget type TEST')
        unsupported=recall(2,8,'05a-unsupported-widget')
        assert same(empty,unsupported,(15,30,500,550))
        assert not same(empty,unsupported,(570,30,1095,550)), 'Unsupported rectangle vanished'
        s.click(590,44,wait=.3)
        assert same(unsupported,s.grab('05b-unsupported-widget-inert')), 'Unknown type responded like a supported window'
        if 'unassigned_view' in manifest['a']:
            # Imported pool slot 9 is intentionally unreferenced by every
            # View button. Open the real View Pool from an unused screen.
            screen(4);s.click_wait(360,340,'basic-window: opened screen=6')
            s.basic_tab(1)
            s.basic_item(16,'type=View Pool')
            s.grab('05c-imported-view-pool')
            s.click_wait(775,50,'view-pool: recalled view=9')
            screen(2);unassigned=s.grab('05d-unassigned-left-stage')
            assert same(empty,unassigned,(570,30,1095,550)), 'Unassigned View rectangle not preserved'
            assert not same(empty,unassigned,(15,30,500,550))
            s.click_wait(25,44,'stage-3d: control=0 enabled=1 ok=1')
            assert not same(unassigned,s.grab('05e-unassigned-stage-mode'))
            screen(3);assert same(original[1],s.grab('05f-view-pool-did-not-affect-screen3'))
        # Save As native content into independent .show, keeping imported
        # ViewStore in its own local scope rather than the native source.
        own_path=('/root' if a.arch_root else str(session))+'/converted.show'
        s.wing(True);s.overlay_key("Backup",'backup: opened');s.backup_menu('save')
        s.type(own_path);s.click_wait(981,610,'backup: save ok=1');s.backup_menu('close')
        own=(session/'converted.show').read_text()
        assert 'patch 1 universe=1 address=366 footprint=2' in own and 'cue 1 1' in own
        load('converted',path=own_path)
        own_stage=recall(2,manifest['a']['screen2_slot'],'05g-own-format-view2')
        # Independent .show has its own source-metadata caption (native
        # mesh unavailable); verify every remaining panel pixel and the live
        # Mode control rather than requiring identical provenance text.
        assert same(original[0],own_stage,(15,30,1095,53))
        assert same(original[0],own_stage,(15,65,1095,550))
        s.click_wait(55,44,'stage-3d: control=0 enabled=1 ok=1')
        assert not same(own_stage,s.grab('05g-own-stage-3d'))
        assert same(own_stage,recall(2,manifest['a']['screen2_slot'],'05g-own-stage-plan-restored'))
        assert same(original[1],recall(3,manifest['a']['screen3_slot'],'05h-own-format-view3'))
        assert local_profile.read_bytes()==old_local
        load('a');verify('a','05i-native-after-own-copy')
        load('b');other=verify('b','06-b')
        assert not same(original[0],other[0]), 'Second show did not change imported layout'
        if manifest['a']['screen2_slot'] not in (manifest['b']['screen2_slot'],manifest['b']['screen2_alternate']):
            empty_button(2,manifest['a']['screen2_slot'],'07-no-a-button-in-b')
        load('broken',False)
        assert same(other[0],recall(2,manifest['b']['screen2_slot'],'08-b-kept-after-failure'))
        load('a');returned=verify('a','09-a-reloaded')
        assert same(original[0],returned[0]);assert same(original[1],returned[1])
        load('multi',profile=2);selected=verify('b','09b-picker-profile2')
        assert same(other[0],selected[0]);assert same(other[1],selected[1])
        empty_button(2,manifest['a']['screen2_slot'],'09c-picker-no-profile1-buttons')
        load('multi',skip_layout=True);empty_button(2,manifest['b']['screen2_slot'],'09d-skip-layout')
        assert same(empty,s.grab('09e-skipped-layout-factory')), 'Skip retained previous imported working layout'
        # A new process opening a native file must not recycle a stale local
        # profile. This uses the documented --open entry point.
        s.launch_argv=cmd+['--open',f'{app_root}/shows/b.show.gz']
        s.restart('desk-startup-b.log');startup=verify('b','10-b-startup')
        assert same(other[0],startup[0]);assert same(other[1],startup[1])
        # Explicit startup selection must choose the second profile, not
        # the first profile in the native file's tree.
        s.launch_argv=cmd+['--open',f'{app_root}/shows/multi.show.gz','--user-profile','2','--view-page','1']
        s.restart('desk-startup-multi.log');s.wait_log('native-view: imported profile=2 page=1')
        multi=verify('b','11-multi-profile2')
        assert same(other[0],multi[0]);assert same(other[1],multi[1])
        empty_button(2,manifest['a']['screen2_slot'],'12-no-profile1-buttons')
        mark=len(s.logs());load('badprofile');s.wait_log('native-view: profile unavailable',mark);empty_button(2,manifest['b']['screen2_slot'],'13-no-stale-layout-after-malformed-profile')
        assert same(empty,s.grab('13-malformed-profile-layout-reset'))
        load('absent');empty_button(2,manifest['b']['screen2_slot'],'14-no-b-layout-in-profileless-show')
    assert initial_hashes=={x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in fixtures.glob('*.show.gz')}
    all_logs='\n'.join(f.read_text(errors='replace') for f in session.glob('desk*.log'))
    assert 'cmd: "' not in all_logs, 'Unexpected command-line submission'
    assert hashlib.sha256(binary.read_bytes()).hexdigest()==elf_sha256
    results={'binary_sha256':elf_sha256,'native_arch_xvfb':a.arch_native_server,'no_arguments_initial_launch':True,
             'native_profile_positive_fixture_verified':bool(manifest),'absent_profile_suppresses_stale_views':True,
             'failed_load_keeps_local_view':True,'show_inputs_unchanged':True,'lighting_output_flags':[],
             'native_show_fixture_sha256':initial_hashes,'badprofile_clears_previous_views':bool(manifest),
             'actual_gui_profile_picker_and_direct_slot2_match':bool(manifest),'sparse_view_button_identity_preserved':bool(manifest),
             'actual_working_display_restored':bool(manifest),'other_screen_independent_pixel_checks':bool(manifest),
             'right_half_frame_geometry_verified':bool(manifest),'actual_stage_plan_and_3d_toggle_verified':bool(manifest),
             'unsupported_widget_rectangle_inert':bool(manifest),'unassigned_view_pool_recall':bool(manifest and 'unassigned_view' in manifest['a']),'native_to_own_save_load_view_recall':bool(manifest),'command_line_submissions':0}
    (root/'results.json').write_text(json.dumps(results,indent=2)+'\n');print(json.dumps(results),flush=True)
finally:
    s.close()

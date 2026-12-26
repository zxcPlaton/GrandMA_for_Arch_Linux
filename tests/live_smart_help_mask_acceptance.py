"""Ordinary no-argument X11 Smart, local Help, and true Channel Mask gate.

Uses only generated fixture metadata, a private empty show, actual physical UI
buttons and named set clicks. No network lighting, native user show, or assets.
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
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import workspace, make_window, center
from live_monitor_acceptance import save_view, title_button, monitor_body, pixel_count, changed
from live_pages_timecode_acceptance import create as create_numbered, timecode_slot_geometry
from live_control_color_acceptance import parse_cues


def same(a,b,r):
    x,y,w,h=r
    return ImageChops.difference(a.crop((x,y,x+w,y+h)).convert('RGB'),b.crop((x,y,x+w,y+h)).convert('RGB')).getbbox() is None


def smart_geometry(frame):
    x,y,w,h=frame
    title=max(16,min(w*29//600,max(16,min(50,h//3))))
    font=max(8,min(15,title//3))
    bx,by,bw,bh=x+2,y+title+2,w-4,h-title-4
    status=min(bh//5,max(12,font+5))
    bars=min(max(0,bh-status)//3,max(18,title))
    tileh=max(0,bh-status-2*bars)
    rows=max(1,tileh//max(36,font*4));cols=max(1,min(16,bw//max(42,font*5)))
    def tile(i):
        c=i%cols;r=i//cols
        return bx+c*bw//cols,by+r*tileh//rows, (c+1)*bw//cols-c*bw//cols,(r+1)*tileh//rows-r*tileh//rows
    return tile,(x+1,y+1,w-2,title-2)


def help_geometry(frame,search_open=False):
    x,y,w,h=frame;th=min(h,max(18,min(50,w*27//600)))
    bw=min(max(1,w//8),max(1,th*4//3));tw=max(0,w-6*bw)
    top=y+th+2+(th+2 if search_open else 0)
    def key(i):return (x+tw+i*bw,y,bw,th)
    return key,(x+2,y+th+2,w-th-5,th),(x+w-th-2,y+th+2,th,th),(x+w*24//100+2,top,w-w*24//100-th//2-5,y+h-2-top)


def channel_mask_options(s):
    # Geometry shared by the real sheet dialog. No hidden control command.
    x,y,w,h=workspace(s);gap=max(1,w//60);titleh=max(12,min(24,h//12))
    sx=x+gap;sy=y+titleh+1;sw=w-2*gap;sh=y+h-sy
    dw=min(720,max(120,sw-16));dh=min(520,max(100,sh-16))
    dx=sx+(sw-dw)//2;dy=sy+(sh-dh)//2
    s.click(sx+8,y+12)
    tabsw=(dw-16)//5
    s.click_wait(dx+8+tabsw+tabsw//2,dy+38+12,'sheet: tab 1')
    s.click_wait(dx+dw//2,dy+70+2*22+11,'channel: enable mask -> 1')
    s.click_wait(dx+dw//2,dy+70+3*22+11,'channel: follow mask -> 1')
    s.click(dx+8+3*((dw-40)//4+8)+(dw-40)//8,dy+19)


def run(s,session):
    s.wait_log('fixture-library: 1 profile(s) added')
    mark=len(s.logs())
    s.type('Patch Fixture 1 At Universe 1 Address 1 Type "XML:SYNTHETIC')
    s.key('bar',shift=True);s.type('SMARTSPOT');s.key('bar',shift=True);s.type('SAFE"')
    s.key('Return');s.wait_log('Patched fixture 1',mark)
    s.cmd('Patch Fixture 2 At Universe 1 Address 20 Type Dimmer')
    s.cmd('Fixture 1')
    s.click_wait(172,21,'workspace: attribute tab 1')  # actual physical Position tab
    frame=make_window(s,2,4,12,'Smart')
    tile,title=smart_geometry(frame)
    s.grab('smart-declared-position-sets')
    def smart(i,ok=True):return s.click_wait(*center(tile(i)),f'smart-window: cell=0 ok={int(ok)}')
    smart(0);s.grab('smart-real-home')
    s.screen(1);s.cmd('Store Sequence 20 Cue 1')
    s.cmd('Fixture 1 + 2')
    s.screen(2);smart(0,False)
    s.screen(1);s.cmd('Store Sequence 20 Cue 2');s.cmd('Fixture 1')
    s.screen(2);smart(1);s.grab('smart-real-park')
    s.screen(1);s.cmd('Store Sequence 20 Cue 3')
    s.screen(2);s.grab('smart-before-view');save_view(s,2,1,'Smart settings')
    # Actual Help tree/search/navigation and context command are display-only.
    hf=make_window(s,3,5,2,'Help');button,_,_,_=help_geometry(hf)
    s.click_wait(*center(button(0)),'help-window: cell=0 topic=start ok=1')
    s.type('Smart channel sets');s.key('Return')
    button,_,close,article=help_geometry(hf,True)
    s.click_wait(*center(close),'help-window: cell=0 topic=smart ok=1')
    button,_,_,article=help_geometry(hf)
    smart_article=s.grab('help-smart-topic')
    s.click_wait(*center(button(2)),'help-window: cell=0 topic=color ok=1')
    color_article=s.grab('help-color-topic');assert not same(smart_article,color_article,article)
    s.click_wait(*center(button(4)),'help-window: cell=0 topic=smart ok=1')
    returned=s.grab('help-history-back');assert same(smart_article,returned,article)
    save_view(s,3,1,'Help on Smart')
    s.cmd('Help Fixture');fixture_article=s.grab('help-command-fixture');assert not same(returned,fixture_article,article)
    s.cmd('help color');assert same(color_article,s.grab('help-command-lowercase'),article)
    s.numbered_view(1,'view-button: recalled screen=3 slot=1')
    restored=s.grab('help-topic-view-recalled');assert same(returned,restored,article)
    # True numeric MaskPool route, not the old selection-only shortcut.
    s.screen(1)
    for _ in range(3):s.cmd('Clear')
    s.cmd('Fixture 2 At 50');s.cmd('Mask 3')
    cf=make_window(s,4,0,0,'Channel Sheet')
    channel_mask_options(s)
    s.wait_log('channel-render: 1/4')
    s.grab('channel-mask-active-only')
    x,y,w,h=cf;row=(x+12,y+18+16+6)
    s.click_wait(*row,'channel-click: chan_id=0 addr=20 fixture=2 ok=1')
    s.screen(1);s.cmd('Mask 1');s.screen(4)
    s.wait_log('channel-render: 4/4')
    unmasked=s.grab('channel-mask-none')
    s.screen(1);s.cmd('Mask 4');s.screen(4)
    unavailable=s.grab('channel-mask-unavailable-fallback')
    assert same(unmasked,unavailable,(x,y+18,w,h-18)), 'Unknown Parked facts changed the real rows'
    assert not same(unmasked,unavailable,(x,y,w,18)), 'Missing mask-unavailable title notice'
    s.click_wait(*row,'channel-click: chan_id=0 addr=1 fixture=1 ok=1')
    # The Clock links the actual selected generated Timecode Slot. No signal
    # is painted while the local generator is stopped; no external LTC/MTC.
    slots=create_numbered(s,5,1,14,'Timecode Slots Pool')
    clock=create_numbered(s,6,4,2,'Clock');roi=monitor_body(clock)
    s.click_wait(*title_button(clock,'Clock',3),'monitor-window: kind=0 cell=0 editor=0 ok=1')
    absent=s.grab('clock-local-timecode-no-signal')
    assert pixel_count(absent,roi,(245,195,0))==0
    s.screen(5);index,_,generator=timecode_slot_geometry(slots,8)
    s.click_wait(*center(index),'timecode-window: cell=0 kind=1 ok=1')
    s.click_wait(*center(generator),'timecode-window: cell=0 kind=1 ok=1')
    s.screen(6);running=s.grab('clock-local-timecode-running')
    assert pixel_count(running,roi,(245,195,0))>300
    time.sleep(.65);assert changed(running,s.grab('clock-local-timecode-running-later'),roi)
    s.screen(5);s.click_wait(*center(generator),'timecode-window: cell=0 kind=1 ok=1')
    s.screen(6);assert pixel_count(s.grab('clock-local-timecode-stopped'),roi,(245,195,0))==0
    s.screen(1);s.cmd('Save smart-help-mask.show')
    cues=parse_cues(session/'smart-help-mask.show')
    assert abs(cues[20,1][1,'pan']-32768*100/65535)<1e-8,cues[20,1]
    assert cues[20,2]==cues[20,1],(cues[20,1],cues[20,2])
    assert abs(cues[20,3][1,'pan']-4096*100/65535)<1e-8,cues[20,3]
    s.wait_log('working-layout: save ok=1')
    s.restart();s.wait_log('working-layout: restored six screens');s.cmd('Load smart-help-mask.show')
    s.screen(3);assert same(returned,s.grab('help-topic-show-restored'),article)
    counts=re.findall(r'^tick: .*?frames=(\d+)',s.logs(),re.M)
    assert counts and set(counts)=={'0'},counts
    return {'smart_named_set_exact_16bit':True,'smart_mixed_selection_atomic_refusal':True,
            'help_local_search_history_command_view_roundtrip':True,'channel_numeric_mask_real_row_hit':True,
            'unknown_mask_explicit_notice_no_hidden_rows':True,'clock_actual_local_timecode_source':True,'own_show_and_profile_restore':True,'no_physical_output':True}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=527);p.add_argument('--tcp-loopback',action='store_true')
    p.add_argument('--arch-root',type=Path);p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true')
    p.add_argument('--expected-sha');a=p.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/'package';(package/'bin').mkdir(parents=True);(package/'fixtures').mkdir()
    elf=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),elf)
    digest=hashlib.sha256(elf.read_bytes()).hexdigest()
    if a.expected_sha: assert digest==a.expected_sha,(digest,a.expected_sha)
    (package/'fixtures/smart-spot.xml').write_text('''<MA><FixtureType name="SmartSpot" mode="Safe"><manufacturer>Synthetic</manufacturer><Modules><Module index="0">
<ChannelType attribute="DIM" coarse="1"/><ChannelType attribute="PAN" coarse="2" fine="3" feature="POSITION" preset="POSITION">
<ChannelFunction index="0" from="-270" to="270" physfrom="-1.5" physto="1.5" min_dmx_24="0" max_dmx_24="16777215" subattribute="PAN">
<ChannelSet index="0" name="Home" from_dmx="32768" to_dmx="32768"/><ChannelSet index="1" name="Park" from_dmx="4096" to_dmx="4096"/>
</ChannelFunction></ChannelType></Module></Modules><Instances><Instance index="0" module_index="0"/></Instances></FixtureType></MA>''')
    session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index('--chdir')+1]='/root'
    s=Desk(elf,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,
           xvfb_argv=server,xvfb_auth='/root/auth' if server else None,env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    try:
        result=run(s,session);result['sha256']=digest
        (root/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result),flush=True)
    finally:s.close()


if __name__=='__main__':main()

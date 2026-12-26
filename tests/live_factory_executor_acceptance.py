"""Factory physical address isolation, mouse Store/Go and Screen 2 controls.

Runs the production app without arguments, using only a synthetic single dimmer.
No device/output flags. The only typed operations are the synthetic fixture and
test data; selection, storing cues, playback and writing the result use the desk.
"""
import argparse
import re
import shutil
from pathlib import Path
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
p.add_argument('--display-number',type=int,default=286)
p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path)
p.add_argument('--arch-native-server',action='store_true');p.add_argument('--arch-x11',type=Path)
a=p.parse_args()
root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
package=root/'package';(package/'bin').mkdir(parents=True)
elf=package/'bin/gma2-port';shutil.copy2(a.binary,elf)
session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
# Run from the isolated writable working directory, never write beside the
# read-only installed executable. Untitled.show is then /root/Untitled.show
# in Arch or inside the disposable fixture directory on the host.
if a.arch_root:app[app.index('--chdir')+1]='/root'
s=Desk(elf,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=app,
       launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
       env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
# Independently chosen interior points on the 1280x800 client. The number 1
# appears on Screen 4, not on the independent Command button numbered 201.
title={1:(34,610),101:(34,728),201:(31,568),220:(719,648)}
def snap_state(screen,expected,tag):
    # Click receipts precede redraw. A subsequent neutral X11 KeyPress can
    # only be processed after the previous mouse event has presented its frame.
    mark=len(s.logs());s.key('Shift_L');s.wait_log('ks=0xffe1 n=0',mark)
    image=s.grab(tag).convert('RGB');numbers=(1,101) if screen==4 else (201,220)
    for n in numbers:
        x,y=title[n];pixel=image.getpixel((x+10,y))
        assert (pixel[0]<15 and pixel[1]>190 and pixel[2]<15)==(n==expected),(n,expected,tag,pixel)
def choose(screen,n):
    if screen!=1:
        s.wing(True);s.overlay_key("Select","console: Select -> line='Select ");s.wing(False)
    else:s.click_wait(843,91,"console: Select -> line='Select ")
    s.click_wait(*title[n],f'workspace: select executor {n} (no Go)')
def store():
    start=len(s.logs());s.click_wait(794,385,"console: Store -> line='Store ")
    s.click(1040,570);s.wait_log('Stored 1 cue(s)',start)
def button(rect,needle):
    start=len(s.logs());s.click(*rect);s.wait_log(needle,start)
try:
    s.screen(4);snap_state(4,1,'01-selected-empty-fader-1')
    choose(4,101);snap_state(4,101,'02-selected-empty-button-101')
    s.numbered_command();snap_state(1,None,'03-101-not-201')
    choose(1,201);snap_state(1,201,'04-201-selected')
    choose(1,220);snap_state(1,220,'05-220-selected')
    s.screen(4);snap_state(4,None,'06-220-not-fader-or-button')
    choose(4,1);s.numbered_command()
    s.cmd('Patch Fixture 7 At Universe 1 Address 7 Type Dimmer')
    s.cmd('Fixture 7 At 25');store()
    s.cmd('Fixture 7 At 70');store()
    for _ in range(3):s.click(843,343)
    s.screen(2)
    # Go, Go then GoBack address the genuine selected executor sequence.
    button((176,782),'Go cue 1');button((176,782),'Go cue 2');button((176,754),'Go cue 1')
    button((52,737),'Executor master changed shown_ok=1')
    button((974,705),'Manual XFade / Program Time / Exec Time are not implemented shown_ok=0')
    # Real external bank: the upper Empty keys must refuse instead of
    # pretending to run the selected sequence, and the fader changes its
    # actual master in the same model, not a local decorative value.
    s.screen(5)
    s.click_wait(1246,254,'console: Executor 1-15\n101-115 -> view')
    button((33,160),'Executor key function not implemented shown_ok=0')
    button((33,410),'Executor master changed shown_ok=1')
    s.select_window(1)
    s.click_wait(1054,34,'backup: opened');s.backup_menu('save')
    s.click_wait(981,610,'backup: save ok=1')
    saved=(session/'Untitled.show').read_text()
    assert 'executor-addressing physical-v1' in saved
    entries=[(int(m[1]),int(m[2]),float(m[3])) for m in re.finditer(r'^executor (\d+) .*?\bseq=(\d+) fader=([\d.]+)',saved,re.M)]
    assigned={n:seq for n,seq,_ in entries if seq}
    assert assigned=={1:1},assigned
    assert 0<next(v for n,_,v in entries if n==1)<1
    cues=re.findall(r'^cue (\d+) (\d+)\b',saved,re.M)
    assert cues==[('1','1'),('1','2')],cues
    print('PASS: independent empty fader 1, buttons 101, 201 and 220; Store and selected Go/GoBack/master; unsupported Time refused; saved assignments verified.')
finally:
    s.close()

"""Actual stock Arch X11 local Group Master + native inventory acceptance.

Generated patch/cues and synthetic native class75/98/105 records only.
No physical output or network flags; local DMX monitor is a visual oracle.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil
import struct
import time
from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command,arch_server_command
from live_pages_timecode_acceptance import create,dmx_cell,same
from synthetic_native_view_fixture import append_records,lp,u32


def center(r):return r[0]+r[2]//2,r[1]+r[3]//2

def master_layout(frame,tab,total):
    x,y,w,h=frame;rh=max(16,min(25,h//8));tw=(w-2)//4
    tabs=[(x+n*tw,y+rh,tw,rh) for n in range(4)]
    bottom=y+h-(rh if tab==0 else 0);body=(x,y+rh*2,w-16,max(0,bottom-y-rh*2))
    bx,by,bw,bh=body;cols=max(1,bw//92);rows=max(0,bh//86);cw=bw//cols
    cards=[]
    for i in range(min(total,rows*cols)):
        cx=bx+(i%cols)*cw;cy=by+(i//cols)*86;c=cw-3
        cards.append({'frame':(cx+1,cy+1,c,83),'title':(cx+1,cy+1,c,20),'fader':(cx+3,cy+22,c//2-3,60),'full':(cx+c//2,cy+22,c-c//2,29),'zero':(cx+c//2,cy+52,c-c//2,29)})
    return tabs,cards

def physical_fader(number):
    assert 1<=number<=15
    # The numbered factory Screen4 host is 1622/1877 of 1280. Port uses
    # three measured groups of five, 2.34% gaps and 0.4% far edge.
    host=1280*1622//1877;gap=max(1,int(host*.0234+.5));edge=max(1,int(host*.004+.5));avail=max(0,host-edge-2*gap)
    n=number-1;group=n//5;x=group*gap+avail*n//15;x2=group*gap+avail*(n+1)//15
    # numbered fader band 0.751..0.878, gap 1px top/bottom.
    return x+1,601,max(0,x2-x-2),100

def selected_green(im,r):
    x,y,w,h=r;pixels=im.crop((x+1,y+1,x+w-1,y+min(18,h))).convert('RGB').getdata()
    return any(g>190 and r<20 and b<20 for r,g,b in pixels)

def source(path):
    data=bytearray(b'MA DATA\0'+u32(0x03093f0b))
    gid,ga=33554437,2182436
    group=(75,u32(gid,ga)+bytes(40)+lp('Native Group')+u32(1,4)+bytes(12),None)
    append_records(data,73,bytes(24),[(74,bytes(32),[None,None,group])])
    def identities(f,n):
        if f==1:return (0xb+n*0x02000000 if n<9 else 0x0230000b if n==9 else 0x0430000b),('Master','XFade','XFade A','XFade B','Rate','Fade','MFade','Temp','Speed','IFad','OFad')[n]
        if f==2:return 0x1200000b+n*0x02000000,('Grand','Program Time','Exec Time','Snd Out','Snd In','Snd Fade')[n]
        if f==3:return 0x1e00000b+n*0x02000000,('BPM' if n==15 else f'Speed {n+1}')
        if f==4:return (0x3e00000b if n==0 else 0x0010000b+(n-1)*0x02000000),f'Rate {n+1}'
        return (0x1e10000b+n*0x02000000 if n<17 else 0x0020000b+(n-17)*0x02000000 if n<49 else 0x0030000b),f'Playback {n+1}'
    fam=[];speed=None
    for f,count in enumerate((11,6,16,16,50),1):
        records=[]
        for n in range(count):
            id,name=identities(f,n);aux=0x500000+100*f+n
            if f==3 and n==0:speed=id,aux
            payload=u32(id,aux)+bytes(24)+lp(name)+u32(12,0,64,0,20,0)+bytes(332-36-24)
            records.append((98,payload,None))
        fam.append((288,bytes(32),records))
    append_records(data,97,bytes(24),fam)
    def ex(kind,id,aux,size):
        q=bytearray(size);struct.pack_into('<III',q,32,kind,id,aux);struct.pack_into('<13I',q,44,*range(100,113));return (105,q,None)
    slots=[None]*220;slots[4]=ex(75,gid,ga,389);slots[5]=ex(98,*speed,109)
    page=(104,bytes(32)+lp('Synthetic native master page')+bytes(12),slots)
    append_records(data,101,bytes(24),[None,(103,bytes(32),[None,page])])
    path.write_bytes(gzip.compress(data,mtime=0))
    return (gid,ga),speed

def saved(path):
    local={};native={};special={}
    for line in path.read_text().splitlines():
        v=shlex.split(line)
        if not v:continue
        if v[0]=='groupmaster':local[int(v[1]),int(v[2])]=(int(v[3]),int(v[4]),float(v[5]))
        elif v[0]=='nativemaster':native[int(v[1]),int(v[2])]=tuple([*map(int,v[3:10]),v[10],*map(int,v[11:])])
        elif v[0]=='specialmaster':special[int(v[1]),int(v[2])]=(int(v[3]),int(v[4]),int(v[5]),int(v[6]),int(v[7]),v[8])
    return local,native,special

def own_path(session,arch,name):
    return session/name,('/root/'+name if arch else str(session/name))

def zero_output(desk):
    ticks=re.findall(r'(?m)^tick: .*? frames=(\d+)',desk.logs());assert ticks and all(int(v)==0 for v in ticks)

def local_gate(desk,session,arch):
    def cmd(s,ok=True):desk.screen(1);return desk.cmd(s,ok=ok)
    # Three actual patched dimmers, addresses off the all-zero banner.
    for fx,address in ((1,21),(2,22),(3,23)):cmd(f'Patch Fixture {fx} At Universe 1 Address {address} Type Dimmer')
    cmd('Fixture 1 + 2');cmd('Store Group 3');cmd('Label Group 3 "Local group"')
    cmd('Fixture 3');cmd('Store Group 4');cmd('Label Group 4 "Independent group"')
    df=create(desk,1,0,1,'DMX');mf=create(desk,2,4,10,'Masters');tabs,cards=master_layout(mf,0,2);card=cards[0]
    cells=[dmx_cell(df,n) for n in (21,22,23)]
    def dmx(name,pred=None):
        end=time.monotonic()+8
        while True:
            mark=len(desk.logs());desk.wait_log('tick:',mark);desk.screen(1);im=desk.grab(name)
            if pred is None or pred(im):return im
            if time.monotonic()>end:raise AssertionError('DMX mismatch '+name)
    def eq(a,b,indices=(0,1,2)):return all(same(a,b,cells[i]) for i in indices)
    def group_zero(im):return eq(im,zero,(0,1)) and eq(im,base,(2,))
    def click(part,needle,button=1):desk.screen(2);desk.click_wait(*center(card[part]),needle,button=button)
    def mode(tab):desk.screen(2);desk.click_wait(*center(tabs[tab]),'master-window: cell=0 ok=1')
    def bulk(index):
        x,y,w,h=mf;rh=max(16,min(25,h//8));bw=w//6
        desk.screen(2);desk.click_wait(x+index*bw+bw//2,y+h-rh+rh//2,'master-window: cell=0 ok=1 Set all local Group Masters of selected mode')
    for _ in range(3):cmd('Clear')
    zero=dmx('01-zero')
    cmd('Fixture 3 At 30');cmd('Fixture 1 + 2 At Full')
    maximum=dmx('02-manual-full',lambda im:all(not same(im,zero,c) for c in cells))
    cmd('Fixture 1 At 80');cmd('Fixture 2 At 50');cmd('Store Sequence 1 Cue 1')
    base=dmx('03-manual-base',lambda im:not eq(im,maximum,(0,1)) and eq(im,maximum,(2,)))
    for _ in range(3):cmd('Clear')
    dmx('04-cleared',lambda im:eq(im,zero));cmd('Go Sequence 1 Cue 1');dmx('05-playback-base',lambda im:eq(im,base))
    # Assignment on non-current Page2 does not move the desk Page1 or create
    # a sequence assignment. Neutral local positive master leaves light.
    cmd('Page 1');cmd('Assign Group 3 At Executor 2.5');cmd('Assign Group 4 At Executor 2.6')
    dmx('06-neutral',lambda im:eq(im,base))
    bulk(1);dmx('06a-positive-bulk-zero',lambda im:eq(im,zero));bulk(0);dmx('06b-positive-bulk-full',lambda im:eq(im,base))
    pr=physical_fader(5);desk.screen(4);before=desk.grab('07-before-locate');assert not selected_green(before,pr)
    click('zero','master-window: cell=0 ok=1 Set local Group Master level');dmx('08-positive-zero',group_zero)
    click('full','master-window: cell=0 ok=1 Set local Group Master level');dmx('09-positive-full',lambda im:eq(im,base))
    click('title','master-window: cell=0 ok=1 Changed Group Master mode at neutral level',3);dmx('10-negative-neutral',lambda im:eq(im,base))
    bulk(3);dmx('10a-negative-bulk-only',group_zero);bulk(2);dmx('10b-negative-bulk-full',lambda im:eq(im,base))
    click('zero','master-window: cell=0 ok=1 Set local Group Master level');dmx('11-negative-zero',group_zero)
    click('full','master-window: cell=0 ok=1 Set local Group Master level');dmx('12-negative-full',lambda im:eq(im,base))
    click('title','master-window: cell=0 ok=1 Changed Group Master mode at neutral level',3);dmx('13-additive-neutral',lambda im:eq(im,base))
    bulk(4);dmx('13a-additive-bulk-only',lambda im:eq(im,maximum));bulk(5);dmx('13b-additive-bulk-neutral',lambda im:eq(im,base))
    click('full','master-window: cell=0 ok=1 Set local Group Master level');dmx('14-additive-full',lambda im:eq(im,maximum))
    click('zero','master-window: cell=0 ok=1 Set local Group Master level');dmx('15-additive-zero',lambda im:eq(im,base))
    click('title','master-window: cell=0 ok=1 Changed Group Master mode at neutral level',3);dmx('16-positive-again',lambda im:eq(im,base))
    click('title','master-window: cell=0 ok=1 Located Group Master 2.5')
    desk.screen(4);located=desk.grab('17-located-page2-slot5');assert selected_green(located,pr) and not selected_green(located,physical_fader(1))
    # Physical fader uses the exact same local master, not sequence or page1.
    x=pr[0]+(pr[2]-1)//2;y=690;level=(x-pr[0])/(pr[2]-1);assert .45<level<.55
    desk.click_wait(x,y,'shown=Set local Group Master level shown_ok=1')
    half=dmx('18-physical-half',lambda im:all(not same(im,base,cells[i]) and not same(im,zero,cells[i]) for i in (0,1)) and eq(im,base,(2,)))
    # Independently obtain the exact DMX-byte glyphs via ordinary programmer
    # values at the same measured ratio while the group master is neutral.
    click('full','master-window: cell=0 ok=1 Set local Group Master level');cmd('Off Sequence 1');cmd(f'Fixture 1 At {80*level:.6f}');cmd(f'Fixture 2 At {50*level:.6f}');cmd('Fixture 3 At 30')
    dmx('19-manual-half-reference',lambda im:eq(im,half))
    for _ in range(3):cmd('Clear')
    cmd('Go Sequence 1 Cue 1');dmx('20-restored-base',lambda im:eq(im,base))
    click('title','master-window: cell=0 ok=1 Located Group Master 2.5');desk.screen(4);desk.click_wait(x,y,'shown=Set local Group Master level shown_ok=1');dmx('21-physical-half-repeat',lambda im:eq(im,half))
    cmd('Assign Executor 225 Sequence 1',ok=False);cmd('Delete Group 3',ok=False);dmx('22-bound-refusals',lambda im:eq(im,half))
    # Every special tab contains measured real inventory, rendered without
    # a fake actionable fader. Clicking first card explicitly refuses.
    for tab,total in ((1,16),(2,16),(3,50)):
        mode(tab);_,s_cards=master_layout(mf,tab,total);desk.screen(2)
        desk.click_wait(*center(s_cards[0]['title']),'master-window: cell=0 ok=0 Special master runtime not implemented; source inventory only')
    mode(0);dmx('23-special-actions-no-output',lambda im:eq(im,half))
    f,client=own_path(session,arch,'masters-local.show');f2,client2=own_path(session,arch,'masters-local-reopened.show')
    cmd('Save '+client);before_save=saved(f);local,native,special=before_save
    assert set(local)=={(2,5),(2,6)} and local[(2,5)][:2]==(3,0) and abs(local[(2,5)][2]-level)<1e-8 and local[(2,6)]==(4,0,1.0),local
    assert not native and len(special)==99 and special[(3,16)][-1]=='BPM'
    cmd('Load '+client);dmx('24-load-stopped',lambda im:eq(im,zero));cmd('Go Sequence 1 Cue 1');dmx('25-replayed-master-half',lambda im:eq(im,half))
    click('title','master-window: cell=0 ok=1 Located Group Master 2.5');desk.screen(4);assert selected_green(desk.grab('26-restored-slot5'),pr)
    cmd('Save '+client2);assert saved(f2)==before_save;zero_output(desk)

def native_gate(desk,session,arch,group,speed):
    desk.wait_log('native-stage6: ok=1 images=0 plugins=0 timers-known=0 timers-unavailable=0 channel-pages=0 native-master-targets=2')
    mf=create(desk,2,4,10,'Masters');tabs,cards=master_layout(mf,0,1);card=cards[0]
    desk.screen(2);desk.click_wait(*center(card['title']),'master-window: cell=0 ok=0 Native Group Master mode/level unavailable; source assignment retained')
    desk.click_wait(*center(card['full']),'master-window: cell=0 ok=0 Native Group Master mode/level unavailable; source assignment retained')
    for tab,total in ((1,16),(2,16),(3,50)):
        desk.click_wait(*center(tabs[tab]),'master-window: cell=0 ok=1');_,cards=master_layout(mf,tab,total)
        desk.click_wait(*center(cards[0]['title']),'master-window: cell=0 ok=0 Special master runtime not implemented; source inventory only')
    desk.screen(1);desk.cmd('Assign Group 3 At Executor 2.5',ok=False)
    f,client=own_path(session,arch,'masters-native-converted.show');f2,client2=own_path(session,arch,'masters-native-reopened.show')
    desk.cmd('Save '+client);before=saved(f);local,native,special=before
    assert not local and set(native)=={(2,5),(2,6)} and native[(2,5)][:8]==(75,*group,3,0,1,1,'Native Group') and native[(2,6)][:8]==(98,*speed,1,3,1,1,'Speed 1')
    assert native[(2,5)][8:]==tuple(range(100,113)) and native[(2,6)][8:]==tuple(range(100,113)) and len(special)==99 and special[(3,1)][-1]=='Speed 1'
    desk.cmd('Load '+client);desk.screen(2);desk.click_wait(*center(tabs[0]),'master-window: cell=0 ok=1');_,cards=master_layout(mf,0,1)
    desk.click_wait(*center(cards[0]['title']),'master-window: cell=0 ok=0 Native Group Master mode/level unavailable; source assignment retained')
    desk.screen(1);desk.cmd('Save '+client2);assert saved(f2)==before;zero_output(desk)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path);p.add_argument('--display-number',type=int,default=490);p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path);p.add_argument('--arch-native-server',action='store_true');p.add_argument('--arch-x11',type=Path);a=p.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False);package=root/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary,binary);hash0=hashlib.sha256(binary.read_bytes()).digest();native=package/'shows/masters-synthetic.show.gz';group,speed=source(native);source_hash=hashlib.sha256(native.read_bytes()).digest()
    for j,name in enumerate(('local','native')):
        session=root/name;app=launch_command(package,session,a);server=arch_server_command(session,a)
        if a.arch_root:app[app.index('--chdir')+1]='/root'
        if j:app+=['--open','/opt/shows/masters-synthetic.show.gz' if a.arch_root else str(native)]
        desk=Desk(binary,a.xvfb,session,number=a.display_number+j,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
        try:
            if j:native_gate(desk,session,a.arch_root,group,speed)
            else:local_gate(desk,session,a.arch_root)
        finally:desk.close()
    assert hashlib.sha256(binary.read_bytes()).digest()==hash0 and hashlib.sha256(native.read_bytes()).digest()==source_hash
    (root/'result.json').write_text(json.dumps({'result':'PASS','noncurrent_page_master':True,'actual_dmx_group_modes':True,'physical_fader_shared':True,'special_inventory_no_action':True,'native_modes_unavailable':True,'own_roundtrip':True,'output_frames':0},sort_keys=True)+'\n')
    print('PASS: actual noncurrent local Group Master, physical fader, Positive/Negative/Additive DMX pixels, immutable native special/group source metadata, own roundtrip; frames=0')
if __name__=='__main__':main()

"""Actual stock Arch X11 Stage6 Channel Pages, Images and Timer acceptance.

Generated fixtures, native records and PNG only. No user source, network or
DMX output flags. Use real menu, hardware Store, path modal, command line,
and selected pane clicks. Two independent fresh native/own sessions.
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
import zlib
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command,arch_server_command
from live_pages_timecode_acceptance import create,body
from live_native_executor_acceptance import build as build_executor_source
from synthetic_native_view_fixture import append_records,lp,u32

COLORS=((31,99,123),(231,13,91),(11,223,52),(234,201,23))
LOCK=(168,49,49)

def chunk(tag,payload):return struct.pack('>I',len(payload))+tag+payload+struct.pack('>I',zlib.crc32(tag+payload)&0xffffffff)
def png():
    hdr=struct.pack('>IIBBBBB',2,2,8,2,0,0,0)
    pixels=b''.join(b'\0'+bytes(sum(COLORS[i:i+2],())) for i in (0,2))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',hdr)+chunk(b'IDAT',zlib.compress(pixels))+chunk(b'IEND',b'')

def native_source(path,png_data):
    build_executor_source(path);data=bytearray(gzip.decompress(path.read_bytes()))
    def cp(name,raw=None):
        refs=[0xffffffff]*30
        if raw is not None:refs[6]=raw
        return (104,bytes(32)+lp(name)+u32(30,*refs,0,0),None)
    append_records(data,103,bytes(32),[cp('Native page one'),None,cp('Native page three',16)])
    def timer(name,custom,variant=False):
        prefix=bytearray(24)
        if custom:
            struct.pack_into('<I',prefix,12,10)
            fields=(13,14,15,16,17,18,36,0,0,0,2,1,2 if variant else 0,0,struct.unpack('<I',struct.pack('<f',37.25))[0],0,0,0,0,0)
        else:fields=(0,0,36,1,0,0,2,1,2,0,1092616192,0,0,0,0,0)
        return (297,bytes(prefix)+u32(*fields)+lp(name)+u32(20,0,0,0xffffffff,0,123,0,0,0),None)
    prefix=bytearray(88);struct.pack_into('<I',prefix,24,36)
    append_records(data,296,prefix,[timer('Stopwatch',False),None,timer('Native countdown',True),timer('Native variant',True,True)])
    def image(name,payload,tail=0):
        return (291,bytes(32)+lp(name)+u32(1,2,2,16384)+bytes(16384)+u32(len(payload))+payload+u32(111,222,0,0,tail),None)
    append_records(data,290,bytes(24),[image('Native supplied PNG',png_data),None,image('Native unavailable PNG',png_data,1)])
    path.write_bytes(gzip.compress(data,mtime=0))

def page_rect(frame,n):
    x,y,w,h=body(frame);cols=max(1,w//86);rows=max(0,(h-15)//38);i=n-1;assert 0<=i<cols*rows
    c,r=i%cols,i//cols;l=x+c*w//cols;right=x+(c+1)*w//cols
    return l+1,y+14+r*38,max(0,right-l-3),35

def image_rect(frame,n):
    x,y,w,h=body(frame);cols=max(1,min(128,w//88));rows=min(max(1,min(128,h//76)),4096//cols)
    i=n;assert 0<=i<cols*rows # measured header occupies physical0
    c,r=i%cols,i//cols;l=x+c*w//cols;right=x+(c+1)*w//cols;t=y+r*h//rows;bottom=y+(r+1)*h//rows
    return l+1,t+1,max(0,right-l-3),max(0,bottom-t-3)

def timer_rect(frame,n):
    x,y,w,h=body(frame);cols=max(1,min(128,w//86));rows=min(max(1,min(128,h//78)),4096//cols)
    i=n;assert 0<=i<cols*rows # measured header occupies physical0
    c,r=i%cols,i//cols;l=x+c*w//cols;right=x+(c+1)*w//cols;t=y+r*h//rows;bottom=y+(r+1)*h//rows
    return l+1,t+1,max(0,right-l-3),max(0,bottom-t-3)

def center(r):return r[0]+r[2]//2,r[1]+r[3]//2

def colors(im,r):
    x,y,w,h=r;assert w>0 and h>0
    return set(im.crop((x,y,x+w,y+h)).convert('RGB').getdata())

def green(im,r):
    x,y,w,h=r;return (0,255,0) in colors(im,(x+w-20,y,20,min(14,h)))

def padlock(im,r):
    x,y,w,h=r;return LOCK in colors(im,(x+w-12,y+3,10,min(12,h-3)))

def real_png(im,r):
    x,y,w,h=r;return set(COLORS)<=colors(im,(x+2,y+15,w-4,h-min(18,h//3)-17))

def timer_query(desk,n,expected=None):
    desk.screen(1);seg=desk.cmd(f'Timer {n}')
    m=re.search(rf'cmd: "Timer {n}" -> ok=1 Timer {n} .*? ([0-9]+\.[0-9]+) s (running|paused|stopped)',seg)
    assert m,seg[-1500:]
    result=float(m[1]),m[2]
    if expected is not None:assert result==expected,result
    return result

def timer_cycle(desk,n,seconds):
    timer_query(desk,n,(seconds,'stopped'));desk.cmd(f'Go Timer {n}');time.sleep(.65)
    value,mode=timer_query(desk,n);assert mode=='running' and 0<value<seconds,(value,mode)
    desk.cmd(f'Pause Timer {n}');a=timer_query(desk,n);time.sleep(.75);b=timer_query(desk,n);assert a==b and a[1]=='paused'
    desk.cmd(f'Off Timer {n}');timer_query(desk,n,(seconds,'stopped'))
    desk.cmd(f'Go Timer {n}');assert timer_query(desk,n)[1]=='running' # Save while running: restore must stop

def store_pending(desk,screen):
    desk.screen(screen);desk.wing(True);desk.overlay_key('Store',"console: Store -> line='Store ");desk.wing(False)

def delete_pending(desk,screen):
    desk.screen(screen);desk.wing(True);desk.overlay_key('Delete',"console: Delete -> line='Delete ");desk.wing(False)

def wizard(desk):
    desk.screen(1);desk.click_wait(1003,34,'console: Setup -> Setup');desk.click_wait(98,338,'Patch & Fixture Schedule')
    desk.click_wait(77,285,'Add Fixture: choose a supported fixture type');desk.click_wait(240,322,'Review fixture number and address')
    for row,value in ((1,'Logical channel dimmer'),(2,'1'),(3,'100'),(4,'1'),(5,'2.023')):
        desk.click(448,240+45*row);desk.type(value)
    desk.click_wait(495,589,'Patched fixture batch count=1');desk.click_wait(723,253,'Setup closed')

def saved(path):
    lines=path.read_text().splitlines();header=next(l for l in lines if l.startswith('STAGE6_SHOW '));assert header.startswith('STAGE6_SHOW 2 ')
    flag=int(header.split()[2]);ch=next(shlex.split(l) for l in lines if l.startswith('CHANNEL_PAGES '));aux=next(shlex.split(l) for l in lines if l.startswith('AUXILIARY_POOLS '));assert aux[1]=='2'
    pages={};imgs={};timers={};native_timers={};patches={};active=None
    for i,line in enumerate(lines):
        if line.startswith('channelpage '):
            v=shlex.split(line);active=int(v[1]);pages[active]=(int(v[2]),int(v[3]),v[4],{})
        elif line.startswith('channelfader '):
            _,f,k,raw,fx,c=shlex.split(line);pages[active][3][int(f)]=tuple(map(int,(k,raw,fx,c)))
        elif line.startswith('image '):
            v=shlex.split(line);slot=int(v[1]);n=int(v[5]);chunks=[];j=i+1
            while sum(len(x) for x in chunks)<n:
                k,data=lines[j].split();assert k=='blob';chunks.append(bytes.fromhex(data));j+=1
            content=b''.join(chunks);assert len(content)==n
            imgs[slot]=(int(v[2]),v[3],int(v[6]),content)
        elif line.startswith('timer '):
            v=shlex.split(line);timers[int(v[1])]=(v[2],int(v[3]),int(v[4]),float(v[5]))
        elif line.startswith('nativetimer '):
            v=shlex.split(line);native_timers[int(v[1])]=(v[2],int(v[3]),int(v[5]),int(v[6]),int(v[7]),float(v[8]))
        elif line.startswith('patch '):
            v=shlex.split(line);patches[int(v[1])]={k:w for k,w in (x.split('=',1) for x in v[2:] if '=' in x)}
    return flag,int(ch[3]),int(aux[3]),pages,imgs,timers,native_timers,patches

def own_paths(session,arch,name):
    f=session/name;return f,('/root/'+name if arch else str(f))

def frames_zero(desk):
    ticks=re.findall(r'(?m)^tick: .*? frames=(\d+)',desk.logs());assert ticks and all(int(v)==0 for v in ticks)

def local_gate(desk,session,arch,png_data):
    wizard(desk)
    pf=create(desk,2,1,10,'Pages Channel');imf=create(desk,3,1,5,'Images');tf=create(desk,4,1,15,'Timer')
    p1,p2=(page_rect(pf,n) for n in (1,2));i7=image_rect(imf,7)
    desk.screen(1);desk.cmd('Store ChannelPage 2',ok=False)
    store_pending(desk,2);desk.click_wait(*center(p2),'channel-page: cell=0 ok=0 page=0')
    desk.screen(1);desk.cmd('Store ChannelPage 1')
    store_pending(desk,2);desk.click_wait(*center(p2),'channel-page: cell=0 ok=1 page=0')
    desk.click_wait(*center(p2),'channel-page: cell=0 ok=1 page=2');pic=desk.grab('local-channel-page2')
    assert green(pic,p2) and not green(pic,p1)
    desk.screen(1);desk.cmd('Label ChannelPage 2 "Local page two"');desk.cmd('ChannelPage 1')
    desk.screen(2);pic=desk.grab('local-channel-page1');assert green(pic,p1) and not green(pic,p2)
    desk.click_wait(*center(p2),'channel-page: cell=0 ok=1 page=2')
    desk.screen(1);desk.cmd('Assign Channel 1 At ChannelFader 2.7');desk.cmd('Assign Channel 23 At ChannelFader 2.8',ok=False);desk.cmd('Assign Channel 1 At ChannelFader 2.31',ok=False)
    image_file,image_client=own_paths(session,arch,'generated-image.png');image_file.write_bytes(png_data)
    store_pending(desk,3);desk.click_wait(*center(i7),'image-pool: cell=0 ok=1 selected=0');mark=len(desk.logs());desk.type(image_client);desk.key('Return');desk.wait_log('image-pool: import slot=7 ok=1',mark)
    desk.click_wait(*center(i7),'image-pool: cell=0 ok=1 selected=7');pic=desk.grab('local-image-unlocked');assert real_png(pic,i7) and not padlock(pic,i7)
    desk.screen(1);desk.cmd('Lock Image 7');desk.screen(3);pic=desk.grab('local-image-locked');assert real_png(pic,i7) and padlock(pic,i7)
    delete_pending(desk,3);desk.click_wait(*center(i7),'image-pool: cell=0 ok=0 selected=7');assert real_png(desk.grab('local-image-delete-refused'),i7)
    desk.screen(1);desk.cmd('Unlock Image 7');desk.screen(3);assert not padlock(desk.grab('local-image-unlock-action'),i7)
    desk.screen(1);desk.cmd('Lock Image 7');timer_query(desk,1,(0.,'stopped'))
    # Each real property assignment is independently acknowledged. Under
    # concurrent X11 gates the desk can take >30s to render every key of a
    # long combined line; splitting preserves the exact authored settings
    # and avoids submitting a partially delivered input queue.
    desk.cmd('Assign Timer 3 /timermode = Countdown')
    desk.cmd('Assign Timer 3 /countdowntime = 37.25')
    desk.cmd('Assign Timer 3 /name = "Local countdown"')
    desk.cmd('Assign Timer 3 /whenrestarting = Continue')
    desk.screen(4);desk.click_wait(*center(timer_rect(tf,3)),'timer-grid: cell=0 slot=3 ok=1')
    desk.click_wait(*center(timer_rect(tf,4)),'timer-grid: cell=0 slot=4 ok=0')
    timer_cycle(desk,3,37.25)
    f,client=own_paths(session,arch,'stage6-local.show');f2,client2=own_paths(session,arch,'stage6-local-reopened.show')
    desk.cmd('Save '+client);before=saved(f);origin,selected_page,selected_image,pages,imgs,timers,nt,patches=before
    assert origin==1 and selected_page==2 and selected_image==7 and set(pages)=={1,2} and pages[2][:3]==(0,1,'Local page two')
    actual_key=next(k for k,v in patches.items() if v.get('channel_id')=='1' and v.get('universe')=='2' and v.get('address')=='23')
    assert pages[2][3][7]==(3,0xffffffff,actual_key,1) and pages[2][3][8]==(0,0xffffffff,0,0)
    assert imgs=={7:(0,'generated-image',1,png_data)} and timers[3]==('Local countdown',1,0,37.25) and not nt
    desk.cmd('Load '+client);timer_query(desk,1,(0.,'stopped'));timer_query(desk,3,(37.25,'stopped'))
    desk.screen(2);assert green(desk.grab('local-channel-page-restored'),p2)
    desk.screen(3);pic=desk.grab('local-image-restored');assert real_png(pic,i7) and padlock(pic,i7)
    desk.screen(1);desk.cmd('Save '+client2);assert saved(f2)==before;frames_zero(desk)

def native_gate(desk,session,arch,png_data):
    desk.wait_log('native-stage6: ok=1 images=2 plugins=0 timers-known=2 timers-unavailable=1 channel-pages=2')
    pf=create(desk,2,1,10,'Pages Channel');imf=create(desk,3,1,5,'Images');tf=create(desk,4,1,15,'Timer')
    p1,p3=page_rect(pf,1),page_rect(pf,3);i1,i3=image_rect(imf,1),image_rect(imf,3)
    desk.screen(2);desk.click_wait(*center(page_rect(pf,2)),'channel-page: cell=0 ok=0 page=0')
    desk.click_wait(*center(p3),'channel-page: cell=0 ok=1 page=3');pic=desk.grab('native-page3');assert green(pic,p3) and not green(pic,p1)
    desk.screen(3);desk.click_wait(*center(i1),'image-pool: cell=0 ok=1 selected=1');pic=desk.grab('native-images')
    assert real_png(pic,i1) and padlock(pic,i1) and not real_png(pic,i3) and padlock(pic,i3)
    desk.screen(1);desk.cmd('Unlock Image 1',ok=False)
    delete_pending(desk,3);desk.click_wait(*center(i1),'image-pool: cell=0 ok=0 selected=1')
    timer_query(desk,1,(0.,'stopped'));desk.cmd('Go Timer 4',ok=False);desk.cmd('Assign Timer 4 /name = Invalid',ok=False)
    desk.screen(4);desk.click_wait(*center(timer_rect(tf,3)),'timer-grid: cell=0 slot=3 ok=1')
    desk.click_wait(*center(timer_rect(tf,4)),'timer-grid: cell=0 slot=4 ok=0')
    timer_cycle(desk,3,37.25)
    f,client=own_paths(session,arch,'stage6-native-converted.show');f2,client2=own_paths(session,arch,'stage6-native-reopened.show')
    desk.cmd('Save '+client);before=saved(f);origin,selected_page,selected_image,pages,imgs,timers,nt,_=before
    assert origin==0 and selected_page==3 and selected_image==1 and set(pages)=={1,3} and pages[3][:3]==(1,1,'Native page three') and pages[3][3][7]==(1,16,0,0)
    assert imgs=={1:(1,'Native supplied PNG',0,png_data),3:(1,'Native unavailable PNG',0,b'')}
    assert set(nt)=={1,3,4} and nt[1][1]==1 and nt[3][2:]==(1,1,0,37.25) and nt[4][2]==0 and timers[3]==('Native countdown',1,0,37.25)
    desk.cmd('Load '+client);timer_query(desk,1,(0.,'stopped'));timer_query(desk,3,(37.25,'stopped'));desk.cmd('Go Timer 4',ok=False)
    desk.screen(2);assert green(desk.grab('native-page-restored'),p3)
    desk.screen(3);pic=desk.grab('native-image-restored');assert real_png(pic,i1) and padlock(pic,i1) and not real_png(pic,i3)
    desk.screen(1);desk.cmd('Save '+client2);assert saved(f2)==before;frames_zero(desk)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=488);p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path);p.add_argument('--arch-native-server',action='store_true');p.add_argument('--arch-x11',type=Path);a=p.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False);package=root/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary,binary);hash0=hashlib.sha256(binary.read_bytes()).digest();png_data=png();source=package/'shows/stage6-synthetic.show.gz';native_source(source,png_data);source_hash=hashlib.sha256(source.read_bytes()).digest()
    for j,(name,gate) in enumerate((('local',local_gate),('native',native_gate))):
        session=root/name;app=launch_command(package,session,a);server=arch_server_command(session,a)
        if a.arch_root:app[app.index('--chdir')+1]='/root'
        if j:app+=['--open','/opt/shows/stage6-synthetic.show.gz' if a.arch_root else str(source)]
        desk=Desk(binary,a.xvfb,session,number=a.display_number+j,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
        try:gate(desk,session,a.arch_root,png_data)
        finally:desk.close()
    assert hashlib.sha256(binary.read_bytes()).digest()==hash0 and hashlib.sha256(source.read_bytes()).digest()==source_hash
    (root/'result.json').write_text(json.dumps({'result':'PASS','real_channel_pages':True,'exact_png_thumbnail_and_lock':True,'native_image_lock':True,'actual_timer_runtime_and_stopped_restore':True,'native_unknown_timer_refused':True,'output_frames':0},sort_keys=True)+'\n')
    print('PASS: actual ChannelPage sequential Store, logical fader assignment, native sparse identity, real PNG pixels and Image lock, native Timer3 countdown/unknown refusal, Timer1 and exact own Save/Load stopped; output frames=0')
if __name__=='__main__':main()

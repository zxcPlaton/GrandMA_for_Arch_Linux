"""Actual offline Stage6 Sound Input / Plugins X11 acceptance.

Synthetic 250 Hz PCM test signal (not music) and local harmless inert Lua
text. Actual Create Basic Window, explicit file selection, no microphone,
sound playback, network media, Lua execution or physical DMX. Verify real
waveform/spectrum/RMS, stop/disconnect, and exact plug-in text own roundtrip.
Native mode generates sparse opaque plug-in slots, never native code.
"""
import argparse
import gzip
import hashlib
import json
import math
from pathlib import Path
import re
import shlex
import shutil
import struct
import time
import wave

from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import workspace, hardware, pool_point, image_rect, center, same, store_view
from live_pages_timecode_acceptance import create
from native_layout_entrypoint import fixture
from synthetic_native_view_fixture import append_records, lp, u32, widget, view, collection, button

# This is a fixed-frequency nonmusical electrical test tone, not a melody,
# song, external recording or reconstructed musical passage.
def synthetic_wav(path):
    rate=8000;seconds=30;frequency=250
    samples=bytearray()
    for i in range(rate*seconds):
        value=round(0.7*32767*math.sin(2*math.pi*frequency*i/rate))
        samples.extend(struct.pack('<h',value))
    with wave.open(str(path),'wb') as out:
        out.setnchannels(1);out.setsampwidth(2);out.setframerate(rate);out.writeframes(samples)


def synthetic_native(path):
    data=bytearray(b'MA DATA\0'+u32(0x03093f0b))
    append_records(data,*fixture('Synthetic dimmer',1,4,20,1))
    cue=bytearray(84);struct.pack_into('<I',cue,64,0x2001);struct.pack_into('<f',cue,80,40.)
    append_records(data,93,b'',[(95,cue,None)])
    # Exact measured positional framing, opaque class262 bodies are not
    # native Lua and cannot be executed. Only slots 1 and 3 exist.
    append_records(data,261,bytes(24),[(262,bytes(12),None),None,(262,bytes(16),None)])
    widgets=[widget('SCRI',1,0,0,8,16),widget('SOUN',2,0,0,8,16)]
    working=[None]+[view('Synthetic window '+str(i),i,[w]) for i,w in enumerate(widgets,1)]
    stored=[view('Synthetic stored '+str(i),i,[w]) for i,w in enumerate(widgets,1)]
    buttons=[None]*11
    for i in range(2):buttons[i*10]=button(i)
    children=[None]*27
    children[4]=collection(126,working);children[5]=collection(126,stored)
    children[9]=collection(135,[(136,bytes(24)+lp('Synthetic page')+bytes(8),buttons)])
    profile=(117,bytes(24)+lp('Synthetic Sound Plugin profile')+bytes(16),children)
    append_records(data,116,bytes(28),[profile])
    path.write_bytes(gzip.compress(data,mtime=0))


def sound_layout(frame):
    x,y,w,h=frame;row=max(15,min(25,h//8));top=y+2*row;graph=max(1,h-4*row);base=top+graph;qw=w//4
    return {'Open':(x,y+row,w//3,row),'Run':(x+w//3,y+row,w//4,row),
            'status':(x+w//3+w//4,y+row,w-w//3-w//4,row),
            'wave':(x,top,w//2,graph),'spectrum':(x+w//2,top,w-w//2,graph),
            'RMS':(x,base,qw,row),'gain':(x+qw,base,qw,row),
            'smoothing':(x+2*qw,base,qw,row),'BPM':(x+3*qw,base,w-3*qw,row),
            'Half':(x,base+row,qw,row),'Learn':(x+qw,base+row,2*qw,row),'Double':(x+3*qw,base+row,w-3*qw,row)}


def native_pool_point(frame,n):
    x,y,w,h=frame;y+=18;h-=18
    cols,rows=16,8;assert 0<n<cols*rows
    c,r=n%cols,n//cols
    return x+(2*c+1)*w//(2*cols),y+(2*r+1)*h//(2*rows)


def count_color(im,rect,rgb):
    return sum(c==rgb for c in im.crop(image_rect(rect)).convert('RGB').getdata())


def parse_plugins(path):
    header=None;objects={};selected=None;source=None
    for line in path.read_text().splitlines():
        p=shlex.split(line)
        if not p:continue
        if p[0]=='AUXILIARY_POOLS':
            assert p[1]=='2';header=tuple(map(int,p[2:10]));selected=int(p[6]);source=None
        elif p[0]=='plugin':
            n,native,locked=map(int,p[1:4]);size=int(p[6])
            objects[n]={'native':native,'locked':locked,'name':p[4],'diagnostic':p[5],'size':size,'source':b''}
            source=n if size else None
        elif p[0]=='blob' and source is not None:
            objects[source]['source']+=bytes.fromhex(p[1])
            assert len(objects[source]['source'])<=objects[source]['size']
            if len(objects[source]['source'])==objects[source]['size']:source=None
        elif p[0] in ('image','nativetimer','END_AUXILIARY_POOLS'):
            source=None
    assert header is not None and all(len(o['source'])==o['size'] for o in objects.values())
    return selected,objects


def wait_signal(desk,layout,quiet,tag):
    until=time.monotonic()+8
    while True:
        im=desk.grab(tag)
        green=count_color(im,layout['wave'],(76,154,76))
        yellow=count_color(im,layout['spectrum'],(255,255,0))
        if green>20 and yellow>20 and not same(im,quiet,image_rect(layout['RMS'])):
            return im,green,yellow
        assert time.monotonic()<until,f'No actual received PCM waveform/spectrum/RMS ({green}, {yellow})'
        time.sleep(.15)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path);parser.add_argument('xvfb',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--display-number',type=int,default=543)
    parser.add_argument('--tcp-loopback',action='store_true');parser.add_argument('--arch-root',type=Path)
    parser.add_argument('--arch-x11',type=Path);parser.add_argument('--arch-native-server',action='store_true')
    parser.add_argument('--native',action='store_true')
    a=parser.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
    digest=hashlib.sha256(binary.read_bytes()).hexdigest();session=out/'session'
    launch=launch_command(package,session,a);server=arch_server_command(session,a)
    wav=package/'shows/synthetic-analysis.wav';lua=package/'shows/inert-synthetic.lua'
    synthetic_wav(wav)
    text=b'-- Synthetic local text; not executed.\nreturn 42\n'
    lua.write_bytes(text)
    wav_hash=hashlib.sha256(wav.read_bytes()).digest();lua_hash=hashlib.sha256(text).digest()
    source=package/'shows/native-plugin-sound.show.gz'
    args=[]
    if a.native:
        synthetic_native(source);source_hash=hashlib.sha256(source.read_bytes()).digest()
        args=['--open','/opt/shows/native-plugin-sound.show.gz' if a.arch_root else str(source)]
    desk=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=launch+args,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    def save(name):
        desk.screen(1);path=session/name;client='/root/'+name if a.arch_root else str(path)
        desk.cmd('Save '+client)
        assert wav.name not in path.read_text(), 'Runtime PCM source path was persisted'
        return path,client,parse_plugins(path)
    def sound(layout,name,ok=True,message=None):
        needle=f'sound-input: cell=0 ok={int(ok)}'
        if message:needle+=' '+message
        return desk.click_wait(*center(layout[name]),needle)
    def plugin(point,selected,ok=True):
        return desk.click_wait(*point,f'plugin-pool: cell=0 ok={int(ok)} selected={selected}')
    manual=False;green=yellow=0
    try:
        if a.native:
            desk.wait_log('native-view: imported profile=1 page=1')
            desk.screen(2);pf=workspace(desk);desk.grab('native-opaque-plugin-pool')
            plugin(native_pool_point(pf,1),1)
            hardware(desk,'Edit');refused=plugin(native_pool_point(pf,1),1,False)
            assert 'Lua execution unavailable' in desk.logs()
            hardware(desk,'Delete');plugin(native_pool_point(pf,1),1,False)
            plugin(native_pool_point(pf,2),1,False)
            plugin(native_pool_point(pf,3),3)
            desk.screen(3);sf=workspace(desk);sl=sound_layout(sf);desk.grab('native-sound-disconnected')
            sound(sl,'Run',False,'No local WAV selected')
            _,_,data=save('native-plugin-sound-own.show')
            selected,objects=data;assert selected==3 and set(objects)=={1,3}
            assert all(o['native']==1 and o['size']==0 and not o['source'] and 'never executed' in o['diagnostic'] for o in objects.values())
            assert hashlib.sha256(source.read_bytes()).digest()==source_hash
            assert not any('unsupported widget type '+name in desk.logs() for name in ('SCRI','SOUN'))
        else:
            sf=create(desk,2,5,7,'Sound Input');sl=sound_layout(sf)
            quiet=desk.grab('sound-no-provider')
            assert count_color(quiet,sl['wave'],(76,154,76))==0
            sound(sl,'Run',False,'No local WAV selected')
            sound(sl,'Half',False,'No measured or learned tempo')
            sound(sl,'Open')
            desk.type('/opt/shows/synthetic-analysis.wav' if a.arch_root else str(wav))
            desk.key('Return',wait=.4);desk.wait_log('sound-input: import ok=1')
            configured=desk.grab('sound-configured-not-started')
            assert count_color(configured,sl['wave'],(76,154,76))==0 and same(quiet,configured,image_rect(sl['RMS']))
            sound(sl,'Run',True,'Local WAV analysis running')
            _,green,yellow=wait_signal(desk,sl,quiet,'sound-real-pcm')
            sound(sl,'Run',True,'Local WAV analysis stopped')
            stopped=desk.grab('sound-stopped')
            assert count_color(stopped,sl['wave'],(76,154,76))==0 and same(quiet,stopped,image_rect(sl['RMS']))
            # Optional stable local tap tempo: timing depends on X11 load,
            # only report success if actual learned response was observed.
            target=time.monotonic();last_tap_response=''
            for i in range(5):
                if i:target+=.9;time.sleep(max(0,target-time.monotonic()))
                last_tap_response=sound(sl,'Learn')
            if 'Local manual tempo learned' in last_tap_response:
                learned=desk.grab('sound-local-manual-tempo')
                sound(sl,'Half',True,'Local tempo multiplier changed')
                half=desk.grab('sound-local-half-tempo')
                assert not same(learned,half,image_rect(sl['BPM']))
                sound(sl,'Double',True,'Local tempo multiplier changed')
                doubled=desk.grab('sound-local-double-tempo')
                assert same(learned,doubled,image_rect(sl['BPM']))
                manual=True
            store_view(desk,2,1,'Local Sound Input')
            pf=create(desk,3,5,6,'Plugins')
            # Measured locked local factory identity has no executable body.
            plugin(pool_point(pf,1),1)
            hardware(desk,'Edit');plugin(pool_point(pf,1),1,False)
            hardware(desk,'Delete');plugin(pool_point(pf,1),1,False)
            hardware(desk,'Store')
            desk.click(*pool_point(pf,3))
            desk.type('/opt/shows/inert-synthetic.lua' if a.arch_root else str(lua))
            desk.key('Return',wait=.4);desk.wait_log('plugin-pool: import slot=3 ok=1')
            plugin(pool_point(pf,3),3);desk.grab('plugin-local-inert-text-selected')
            # Actual user-level attempt at execution is refused. No script
            # contains an external action or is evaluated by this test.
            hardware(desk,'Edit');plugin(pool_point(pf,3),3,False)
            assert 'Lua execution unavailable' in desk.logs()
            hardware(desk,'Copy');plugin(pool_point(pf,3),3);plugin(pool_point(pf,5),3)
            hardware(desk,'Delete');plugin(pool_point(pf,5),3)
            store_view(desk,3,1,'Local Plugins')
            desk.screen(2)
            sound(sl,'Run',True,'Local WAV analysis running')
            wait_signal(desk,sl,quiet,'sound-second-real-pcm')
            # Save during actual analysis; loading must disconnect source
            # and not restore transport or any PCM sample path.
            path,client,data=save('sound-plugin-result.show')
            selected,objects=data;assert selected==3 and set(objects)=={1,3}
            factory=objects[1]
            assert factory['native']==0 and factory['locked']==1 and factory['name']=='LUA'
            assert factory['size']==0 and not factory['source'] and 'runtime unavailable' in factory['diagnostic']
            obj=objects[3]
            assert obj['native']==0 and obj['locked']==0 and obj['name']=='inert-synthetic'
            assert obj['size']==len(text) and obj['source']==text and 'execution unavailable' in obj['diagnostic']
            desk.cmd('Load '+client)
            _,_,loaded=save('sound-plugin-loaded.show');assert loaded==data
            desk.screen(2);desk.numbered_view(1,'view-button: recalled screen=2 slot=1')
            after=desk.grab('sound-disconnected-after-load')
            assert count_color(after,sl['wave'],(76,154,76))==0 and same(quiet,after,image_rect(sl['RMS']))
            sound(sl,'Run',False,'No local WAV selected')
            desk.screen(3);desk.numbered_view(1,'view-button: recalled screen=3 slot=1')
            plugin(pool_point(pf,3),3);hardware(desk,'Edit');plugin(pool_point(pf,3),3,False)
            desk.launch_argv=launch+['--open',client];desk.restart('desk-sound-plugin-restart.log')
            desk.screen(2);desk.numbered_view(1,'view-button: recalled screen=2 slot=1')
            restarted=desk.grab('sound-disconnected-after-restart')
            assert count_color(restarted,sl['wave'],(76,154,76))==0 and same(quiet,restarted,image_rect(sl['RMS']))
            sound(sl,'Run',False,'No local WAV selected')
            desk.screen(3);desk.numbered_view(1,'view-button: recalled screen=3 slot=1')
            plugin(pool_point(pf,3),3);hardware(desk,'Edit');plugin(pool_point(pf,3),3,False)
            _,_,restored=save('sound-plugin-restarted.show');assert restored==data
        assert hashlib.sha256(wav.read_bytes()).digest()==wav_hash and hashlib.sha256(lua.read_bytes()).digest()==lua_hash
        assert hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        all_log='\n'.join(p.read_text() for p in session.glob('desk*.log'))
        assert re.search(r'frames=(\d+)',all_log) and not any(int(n)>0 for n in re.findall(r'frames=(\d+)',all_log))
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'native':a.native,
            'actual_gui':True,'source_unchanged':True,'wave_pixels':green,'spectrum_pixels':yellow,
            'manual_tap_learn_half_double_verified':manual,'hardware_output_flags':[]},
            indent=2)+'\n')
        print('PASS: real X11 '+('native opaque plug-in and no PCM provider guards' if a.native else
              'real nonmusical PCM analysis, explicit stop/disconnect, inert local plugin exact own reload/restart'))
    finally:desk.close()


if __name__=='__main__':main()

"""Actual X11 Filter/Mask/Command Filter acceptance; generated shows only.

Factory path uses genuine Create Basic Window, modal mouse/key controls, shared
programmer filtering, a real fixture-sheet mask hit, and own Save/Load.
Native path uses independently measured sparse record grammar and class33
attribute indices, not user data. No physical output or diagnostic hooks.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil
import time

from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import (workspace, first_frame, center, image_rect,
                                    same, make_window, hardware, pool_point)
from native_preset_entrypoint import build as build_presets
from synthetic_native_view_fixture import append_records, lp, u32, widget, view, collection, button

def clamp(n,lo,hi): return max(lo,min(hi,n))

def body(frame):
    x,y,w,h=frame
    return x,y+18,w,h-18

def modal(s):
    _,_,w,h=s.geometry()
    active=min(w,h*1877//1111)
    hostw=active*1778//1877
    mw=min(hostw-12,960);mh=min(h-12,620)
    return (hostw-mw)//2,(h-mh)//2,mw,mh

def filter_controls(frame,command=False):
    x,y,w,h=frame
    top=min(clamp(h//18,20,34),max(1,w//5));bottom=clamp(h//15,23,36);m=3
    work=(x+m,y+top+m,w-2*m,h-top-bottom-2*m)
    wx,wy,ww,wh=work
    right=clamp(ww//5,75,170);left=ww-right-m;group=max(24,left//5)
    aw=max(1,left-2*group-3*m);cols=clamp(aw//94,1,4);cw=max(1,aw//cols)
    attrx=wx+2*group+m
    rh=max(14,min(40,(wh-4*m)//5))
    controls={'none':(x+w-3*top,y,top,top),
              'all':(x+w-2*top,y,top,top),
              'values':(wx+ww-right,wy,right,rh),
              'times':(wx+ww-right,wy+rh+m,right,rh),
              'effects':(wx+ww-right,wy+2*(rh+m),right,rh),
              'keep':(wx+ww-right,wy+3*(rh+m),right,rh),
              'store':(wx+ww-right,wy+4*(rh+m),right,rh)}
    bw=max(40,w//5)
    controls['save']=(x+w-bw-m,y+h-bottom,bw,bottom-m)
    controls['label']=(x+w-3*bw-3*m,y+h-bottom,bw,bottom-m)
    def attr(n):
        return attrx+(n%cols)*cw,wy+(n//cols)*27,cw-m,27-m
    return controls,attr

def mask_controls(frame):
    x,y,w,h=frame;top=clamp(h//17,20,32);bottom=clamp(h//12,26,40);m=3
    half=w//2;ww=half-2*m
    rowh=max(12,(h-2*top-2*bottom-5*m)//4)
    a=ww*23//100;b=ww*13//100;c=ww*45//100
    # The first fixture row's predicate, and Selected in the rule chooser
    # (first seven enum values all legal on this side).
    pred=(x+m+a+b,y+2*top+2*m,c-m,rowh-m)
    chooser=(x+w//5,y+top+h//12,3*w//5,h*3//4)
    qx,qy,qw,qh=chooser;pw=qw//2;ph=qh//10
    selected=(qx+2,qy+3*ph+2,pw-4,ph-4)
    bw=max(30,w//7);yy=y+h-2*bottom
    return pred,selected,(x+4*bw,yy,bw-m,bottom-m),(x+6*bw,yy,w-6*bw-m,bottom-m)

def mask_follow_options(s):
    # The sheet dialog uses Workspace::window_body_rect, not the resizable
    # object's clipped paint area. Visible Layer Mask rows 2/3 are the two
    # documented switches; click real title, tab, toggles, X.
    x,y,w,h=workspace(s);gap=max(1,w//60);titleh=max(12,min(24,h//12))
    sx=x+gap;sy=y+titleh+1;sw=w-2*gap;sh=y+h-sy
    dw=min(720,max(120,sw-16));dh=min(520,max(100,sh-16))
    dx=sx+(sw-dw)//2;dy=sy+(sh-dh)//2
    s.click(sx+8,y+12)
    tabsw=(dw-16)//5
    s.click_wait(dx+8+tabsw+tabsw//2,dy+38+12,'sheet: tab 1')
    s.click_wait(dx+dw//2,dy+70+2*22+11,'fixture: enable mask -> 1')
    s.click_wait(dx+dw//2,dy+70+3*22+11,'fixture: follow mask -> 1')
    s.click(dx+8+3*((dw-40)//4+8)+(dw-40)//8,dy+19)

def parse_saved(path):
    cues={};filters={};masks={};states={};attrs={};current=None;profile=0;mask=None
    for line in path.read_text().splitlines():
        p=shlex.split(line)
        if not p:continue
        tag=p[0]
        if tag=='cue':
            current=tuple(map(int,p[1:3]));cues[current]={'v':{},'a':{},'prefv':{},'prefa':{}}
        elif tag in ('v','a','prefv','prefa') and current:
            if tag=='v':cues[current]['v'][int(p[1])]=float(p[2])
            elif tag=='a':cues[current]['a'][(int(p[1]),p[2].lower())]=float(p[3])
            elif tag=='prefv':cues[current]['prefv'][int(p[1])]=tuple(map(int,p[2:4]))
            else:cues[current]['prefa'][(int(p[1]),p[2].lower())]=(int(p[3]),int(p[4]),p[5].lower())
        else:current=None
        if tag=='sp-attr':attrs[p[2]]=int(p[1])
        elif tag=='sp-filter':filters[int(p[1])]=p[2:]
        elif tag=='sp-profile':profile=int(p[1])
        elif tag=='sp-mask':
            mask=(profile,int(p[1]));masks[mask]={'head':p[2:],'rules':[]}
        elif tag=='sp-rule':masks[mask]['rules'].append(p[1:])
        elif tag=='sp-state':states[int(p[1])]=tuple(map(int,p[2:]))
    return dict(cues=cues,filters=filters,masks=masks,states=states,attrs=attrs)

def build_native(path):
    # The prior preset control already supplies three native class33 attributes
    # at indices70/71/72, and a real mapped fixture with two typed preset pools.
    build_presets(path,with_views=False)
    raw=bytearray(gzip.decompress(path.read_bytes()))
    def filter_record(builtin,label,words):
        return 68,bytes(32 if builtin else 48)+lp(label)+u32(73,*words,0,7,0,0,0),None
    all_filter=filter_record(True,'All',[0,0,0])
    dim_filter=filter_record(False,'Synthetic native DIM',[0,0,1<<(70-64)])
    color_filter=filter_record(False,'Synthetic native blue',[0,0,1<<(72-64)])
    append_records(raw,66,bytes(24),[all_filter,None,dim_filter,None,None,None,color_filter])
    append_records(raw,67,bytes(24),[filter_record(True,'Full',[0,0,0])])
    def mask_record(label,fixture_rule):
        words=[]
        for fixture in (False,True):
            words.append(4)
            for i in range(4):
                words.extend((12,fixture_rule if fixture and not i else 0,0xffff0000,0xffffffff,0,0))
                if fixture:words.extend((0,0))
        return 256,bytes(24)+lp(label)+u32(*words,0,4,0,0,0,0),None
    matrix=(238,bytes(24)+lp('Reset')+u32(48,0,0,0xffffffff,0xffffffff,1,1,1,1,1,1,0,0,0,0,0),None)
    windows=[widget('FILT',1,0,0,8,16),widget('SFIL',2,0,0,8,16)]
    working=[None,view('Synthetic filter grid',1,[windows[0]]),view('Synthetic mask grid',2,[windows[1]])]
    children=[None]*27
    children[4]=collection(126,working);children[5]=collection(126,working)
    children[8]=(239,bytes(24),[matrix])
    buttons=[None]*21;buttons[0]=button(1);buttons[10]=button(2)
    children[9]=collection(135,[(136,bytes(24)+lp('Synthetic selection page')+bytes(8),buttons)])
    children[23]=(255,bytes(24)+u32(4,0),[mask_record('None',0),None,None,None,None,None,mask_record('Synthetic selected',6)])
    append_records(raw,116,bytes(28),[(117,bytes(24)+lp('Synthetic selection profile')+bytes(16),children)])
    path.write_bytes(gzip.compress(raw,mtime=0))

def native_point(frame,slot):
    x,y,w,h=frame
    return x+(2*(slot%16)+1)*w//32,y+(2*(slot//16)+1)*h//16

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path);parser.add_argument('xvfb',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--display-number',type=int,default=524);parser.add_argument('--tcp-loopback',action='store_true')
    parser.add_argument('--arch-root',type=Path);parser.add_argument('--arch-x11',type=Path)
    parser.add_argument('--arch-native-server',action='store_true');parser.add_argument('--native',action='store_true')
    a=parser.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
    digest=hashlib.sha256(binary.read_bytes()).hexdigest();session=out/'session'
    launch=launch_command(package,session,a);server=arch_server_command(session,a)
    source=package/'shows/native-selection.show.gz';args=[]
    if a.native:
        build_native(source);source_hash=hashlib.sha256(source.read_bytes()).hexdigest()
        args=['--open','/opt/shows/native-selection.show.gz' if a.arch_root else str(source)]
    s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=launch+args,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    def save(name):
        s.screen(1);path=session/name;client='/root/'+name if a.arch_root else str(path)
        s.cmd('Save '+client)
        return path,client,parse_saved(path)
    def click(rect):s.click(*center(rect),wait=.15)
    try:
        if a.native:
            s.wait_log('native-view: imported profile=1 page=1')
            s.wait_log('presets-loaded: 5')
            s.screen(2);s.grab('native-filter-grid')
            s.click_wait(*native_point(workspace(s),2),'selection-pool: cell=0 kind=0 ok=0')
            # Stage both exact values and links before calling the native Filter.
            s.screen(1);s.cmd('Fixture 1');s.cmd('Preset 1.5');s.cmd('Preset 4.5')
            s.screen(2);s.click_wait(*native_point(workspace(s),3),'selection-pool: cell=0 kind=0 ok=1')
            s.screen(1);s.cmd('Store Sequence 1 Cue 1')
            # Successful Store consumes the called filter, so the second cue
            # carries both actual values and exact preset references.
            s.cmd('Store Sequence 1 Cue 2')
            s.screen(2);hardware(s,'Select');s.click_wait(*native_point(workspace(s),7),'selection-pool: cell=0 kind=0 ok=1')
            s.screen(1);s.cmd('At Preset 1.1',ok=False);s.cmd('At Preset 4.5')
            s.cmd('Store Sequence 1 Cue 3')
            s.screen(3);s.click_wait(*native_point(workspace(s),7),'selection-pool: cell=0 kind=1 ok=1')
            _,_,data=save('native-selection-converted.show')
            cues=data['cues'];assert cues[(1,1)]['v']=={1:75} and not cues[(1,1)]['a']
            assert cues[(1,1)]['prefv']=={1:(101005,0)}
            assert cues[(1,2)]['v']=={1:75} and cues[(1,2)]['a']=={(1,'colorrgb2'):66}
            assert cues[(1,2)]['prefa'][(1,'colorrgb2')]==(104005,1,'colorrgb2')
            assert not cues[(1,3)]['v'] and cues[(1,3)]['a']=={(1,'colorrgb2'):66}
            assert data['attrs']['DIM']==70 and data['attrs']['COLORRGB2']==72
            assert set(data['filters'])=={1,3,7} and data['filters'][3][-2:]==['1','70']
            assert data['states'][1][0:2]==(7,7)
            assert hashlib.sha256(source.read_bytes()).hexdigest()==source_hash
        else:
            s.cmd('Patch Fixture 1 At Universe 1 Address 11 Type RGBW')
            s.cmd('Patch Fixture 2 At Universe 1 Address 21 Type RGBW')
            s.cmd('Fixture 1 At 50');s.cmd('Fixture 1 At Red 20')
            s.cmd('Store Preset 0.1')
            # First actual Filter pool and create a sparse new Filter via Edit.
            make_window(s,2,1,2,'Filters');fp=first_frame(s)
            baseline=s.grab('filter-pool-empty')
            s.click_wait(*pool_point(fp,7),'selection-pool: cell=0 kind=0 ok=1',button=3)
            controls,attr=filter_controls(modal(s))
            click(controls['none']);click(attr(1)) # actual alphabetical blue/dim/green/red/white vocabulary: DIM index1
            click(controls['times']);click(controls['effects'])
            time.sleep(.3);s.grab('filter-editor-dim-only')
            click(controls['label']);s.type('Synthetic dim only');s.key('Return');click(controls['save'])
            stored=s.grab('filter-pool-slot7')
            assert not same(baseline,stored,image_rect(fp))
            s.click_wait(*pool_point(fp,7),'selection-pool: cell=0 kind=0 ok=1')
            s.screen(1);s.cmd('Fixture 1');s.cmd('At Red 80',ok=False)
            s.cmd('Store Sequence 1 Cue 1');s.cmd('Store Sequence 1 Cue 2')
            # Actual selected Filter persists, and retrieved dimmer source
            # link is retained without touching the denied color value.
            s.screen(2);hardware(s,'Select');s.click_wait(*pool_point(fp,7),'selection-pool: cell=0 kind=0 ok=1')
            s.screen(1);s.cmd('Fixture 1 At Preset 0.1')
            s.cmd('Store Sequence 1 Cue 2',ok=False) # protect recorded denied color on existing cue
            s.cmd('Store Sequence 1 Cue 6');s.cmd('Store Sequence 1 Cue 3')
            s.cmd('At 62');s.cmd('Update Sequence 1 Cue 3')
            s.cmd('Select Filter 1')
            # Create an actual Mask (selected fixtures only) and choose it.
            make_window(s,3,1,8,'Masks');mp=first_frame(s)
            s.click_wait(*pool_point(mp,7),'selection-pool: cell=0 kind=1 ok=1',button=3)
            pred,selected,label,save_button=mask_controls(modal(s))
            click(pred);click(selected);time.sleep(.3);s.grab('mask-editor-selected')
            click(label);s.type('Synthetic selected fixtures');s.key('Return');click(save_button)
            s.click_wait(*pool_point(mp,7),'selection-pool: cell=0 kind=1 ok=1')
            make_window(s,4,0,2,'Fixture Sheet');s.screen(1);s.cmd('Fixture 2')
            s.screen(4);mask_follow_options(s)
            s.grab('fixture-sheet-follow-mask')
            f=first_frame(s)
            # Actual first visible row must be patch index1 / fixture2;
            # clicking an unfiltered hidden fixture would be a regression.
            s.click_wait(f[0]+12,f[1]+18+14+7,'fixture-select: row 1 fixture 2 -> ok=1')
            s.screen(1);s.cmd('Mask 1')
            s.screen(4);s.click_wait(f[0]+12,f[1]+18+14+7,'fixture-select: row 0 fixture 1 -> ok=1')
            # Real Command Filter in fresh Command workspace. Compare temporary
            # keep-until-clear behavior via stored cues, not just selected tile.
            s.screen(1);s.click_wait(360,500,'basic-window: opened screen=0');s.basic_tab(4)
            s.basic_item(4,'basic-window: created cell=1 type=Command Filter')
            cp=(13,236,733,233)
            cc,ca=filter_controls(body(cp),True)
            click(cc['none']);click(ca(3));click(cc['times']);click(cc['effects']);click(cc['keep'])
            s.grab('command-filter-red-only')
            s.cmd('Fixture 1 At Red 91');s.cmd('Store Sequence 1 Cue 4')
            s.cmd('Fixture 1 At 99',ok=False)
            s.cmd('Clear');s.cmd('Fixture 1 At 99',ok=False)
            s.cmd('Clear');s.cmd('Fixture 1 At 99',ok=False)
            s.cmd('Clear');s.cmd('Fixture 1 At 47');s.cmd('Store Sequence 1 Cue 5')
            # Store a temporary red Filter through its actual Command Filter
            # control and confirm that the first free sparse slot becomes selected.
            click(cc['none']);click(ca(3));click(cc['times']);click(cc['effects'])
            click(cc['store']);s.type('Synthetic red temporary');s.key('Return')
            s.cmd('Fixture 1 At 88',ok=False)
            s.grab('command-filter-stored-and-selected')
            # A second temporary restriction must be removed by the actual
            # long-held Clear key, not by a synthesized test-only Clear.
            s.cmd('Select Filter 1')
            click(cc['none']);click(ca(3));click(cc['times']);click(cc['effects']);click(cc['keep'])
            s.cmd('Fixture 1 At Red 35');s.cmd('Fixture 1 At 88',ok=False)
            s.wing(True);mark=len(s.logs());s.motion(*s.overlay_point('Clear'))
            s.x.XSync(s.d,0);time.sleep(.35)
            s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XSync(s.d,0)
            s.wait_log('console: Clear hold -> programmer cleared',mark,timeout=4)
            s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XSync(s.d,0);time.sleep(.2);s.wing(False)
            s.cmd('Fixture 1 At 46');s.cmd('Store Sequence 1 Cue 7')
            # Reopen original mask/filter after Save and Load; persistent typed
            # objects and selected IDs are exact, runtime filter is not saved.
            s.cmd('Select Filter 7');s.cmd('Mask 7')
            path,client,data=save('selection-own.show')
            cues=data['cues']
            assert cues[(1,1)]['v']=={1:50} and not cues[(1,1)]['a']
            assert cues[(1,2)]['v']=={1:50} and cues[(1,2)]['a']=={(1,'red'):20}
            assert cues[(1,3)]['v']=={1:62} and not cues[(1,3)]['a']
            assert cues[(1,6)]['v']=={1:50} and cues[(1,6)]['prefv']=={1:(100001,1)} and not cues[(1,6)]['a']
            assert cues[(1,4)]['a']=={(1,'red'):91} and not cues[(1,4)]['v']
            assert cues[(1,5)]['v']=={1:47}
            assert cues[(1,7)]['v']=={1:46} and not cues[(1,7)]['a']
            assert data['filters'][7][-3:]==['N','1','dim'],data['filters'][7]
            assert data['filters'][2][2]=='Synthetic red temporary' and data['filters'][2][-3:]==['N','1','red']
            assert data['masks'][(1,7)]['rules'][0][:5]==['F','0','6','0','0']
            assert data['states'][1][:2]==(7,7)
            s.cmd('Load '+client)
            _,_,reloaded=save('selection-own-reloaded.show')
            assert data==reloaded
        ticks=re.findall(r'(?m)^tick: .*? frames=(\d+)',s.logs())
        assert ticks and all(int(v)==0 for v in ticks)
        assert hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'native_control':a.native,
            'actual_x11_pool_and_command':True,'exact_saved_cues':True,'output_frames':0,
            'native_source_unchanged':True if a.native else None},indent=2)+'\n')
        print('PASS: actual Filter/Mask pool, filtered Store/Update/At, sparse typed persisted identities and no output')
    finally:s.close()

if __name__=='__main__':main()

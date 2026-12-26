"""Real, simulation-only X11 Camera / Form pool acceptance.

Creates production windows via Create Basic Window, uses real X11 pointer
clicks, link menu, stage gestures and pool hardware verbs. The only shows
are independently authored local fixtures and generated native grammar.
No vendor or user file, no physical output, no hidden action injection.
"""
import argparse
import gzip
import hashlib
import json
import math
from pathlib import Path
import shlex
import shutil
import struct
import time

from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import (workspace, first_frame, center, image_rect,
                                    same, make_window, hardware, pool_point,
                                    store_view)
from native_layout_entrypoint import fixture
from synthetic_native_view_fixture import append_records, lp, u32, widget, view, collection, button


def native_camera(name,eye,quaternion,kind):
    data=bytes(40)+lp(name)+struct.pack('<3f4df6I',*eye,*quaternion,math.pi/4,kind,1,0,0,0,0)
    return 61,data,None


def native_form(name,graphs):
    # Independently authored point coordinates; only Flat Low's isolated
    # analytic definition intentionally matches a measured stock form.
    children=[]
    for title,points in graphs:
        nodes=[(254,bytes(32)+struct.pack('<IffII',12,x,y,flag,0),None)
               for x,y,flag in points]
        children.append((253,bytes(32)+lp(title)+u32(0,0,12,0,0,0),nodes))
    return 78,bytes(32)+lp(name)+u32(4,0,0,0),children


def build_native(path):
    data=bytearray(b'MA DATA\0'+u32(0x03093f0b))
    append_records(data,*fixture('Synthetic A',1,4,16,1))
    append_records(data,*fixture('Synthetic B',2,3,11,5))
    cue=bytearray(84);struct.pack_into('<I',cue,64,0x2001);struct.pack_into('<f',cue,80,40.)
    append_records(data,93,b'',[(95,cue,None)])
    forms=[native_form('Opaque graph',[('x',[(.75,1,1),(.25,.125,0)])]),
           None,None,None,None,native_form('Flat Low',[('',[(0,0,0)])]),
           native_form('Opaque multi',[('a',[(0,0,1)]),('b',[(0,1,1)])])]
    append_records(data,77,bytes(24),forms)
    widgets=[widget('CAMP',1,0,0,8,16),widget('STGE',2,0,0,8,16),
             widget('FORM',3,0,0,8,16)]
    working=[None]+[view('Synthetic window '+str(i),i,[w]) for i,w in enumerate(widgets,1)]
    stored=[view('Synthetic stored '+str(i),i,[w]) for i,w in enumerate(widgets,1)]
    buttons=[None]*21
    for i in range(3):buttons[i*10]=button(i)
    children=[None]*27
    children[4]=collection(126,working);children[5]=collection(126,stored)
    children[9]=collection(135,[(136,bytes(24)+lp('Synthetic page')+bytes(8),buttons)])
    children[15]=(60,bytes(24)+u32(0),[
        native_camera('Synthetic camera A',(0,-12,4),(1,0,0,0),0),None,
        native_camera('Synthetic camera B',(-8,-10,5),(.9238795325,0,0,-.3826834324),1),
        native_camera('',(0,-10,2),(1,0,0,0),9)])
    profile=(117,bytes(24)+lp('Synthetic cameras and forms')+bytes(16),children)
    append_records(data,116,bytes(28),[profile])
    path.write_bytes(gzip.compress(data,mtime=0))


def body(frame):
    x,y,w,h=frame
    return x,y+18,w,h-18


def pool_native_point(frame,slot):
    x,y,w,h=body(frame);cols,rows=16,8;assert 0<slot<cols*rows
    c,r=slot%cols,slot//cols
    return x+(2*c+1)*w//(2*cols),y+(2*r+1)*h//(2*rows)


def stage_geometry(frame):
    x,y,w,h=body(frame)
    cw=(w-8)//5
    anchor=(x+3*(cw+2),y,cw,12)
    buttons=[(x+i*w//7,y+14,(i+1)*w//7-i*w//7-1,15) for i in range(7)]
    viewport=(x,y+52,w,max(0,h-52))
    fx,fy,fw,fh=frame
    mw=min(fw-4,240);top=max(fy+1,anchor[1]+anchor[3]+1)
    mh=min(240,fy+fh-top-2);mx=max(fx+1,min(anchor[0]+anchor[2]-mw,fx+fw-mw-1))
    return anchor,buttons,viewport,(mx+1,top+1,mw-2,mh-2)


def editor_geometry(frame):
    x,y,w,h=body(frame);bw,bh=min(w-8,520),min(h-8,320)
    bx,by=x+(w-bw)//2,y+(h-bh)//2
    graph=(bx+6,by+25,bw-12,bh-65)
    row=by+bh-36;cw=(bw-8)//5
    keys=[(bx+4+i*cw,row,cw-2,30) for i in range(4)]
    keys.append((bx+4+4*cw,row,bw-8-4*cw,30))
    return graph,keys


def camera(s,point,selected,ok=True):
    return s.click_wait(*point,f'camera-pool: cell=0 ok={int(ok)} selected={selected}')


def form(s,point,selected,apply=0,effect=None,ok=True,button=1):
    needle=f'form-pool: cell=0 ok={int(ok)} selected={selected} apply={apply}'
    if effect is not None:needle+=f' effect={effect}'
    return s.click_wait(*point,needle,button=button)


def stage_link(s,frame,index,fixed,count):
    anchor,_,_,rows=stage_geometry(frame)
    # First click opens the real menu. Do not rely on an opening log to
    # have a fixed value beyond its actual pointer release.
    s.click(*center(anchor))
    x,y,w,h=rows;visible=h//22;scroll=max(0,index-visible+1)
    assert index<count
    for _ in range(scroll):s.click(x+w//2,y+11,button=5)
    s.click_wait(x+w//2,y+(index-scroll)*22+11,
                 f'camera-link: cell=0 fixed={fixed} ok=1')


def stage_drag(s,viewport,dx,dy):
    x,y=center(viewport);mark=len(s.logs())
    rx,ry=s.motion(x,y)
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XFlush(s.d)
    s.wait_pointer(rx,ry,1,True,require_target=False);time.sleep(.12)
    rx,ry=s.motion(x+dx,y+dy);time.sleep(.18)
    s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XFlush(s.d)
    s.wait_pointer(rx,ry,1,False,require_target=False)
    s.wait_log('camera-pose: cell=0 ok=1',mark)


def parse_show(path):
    camera_header=form_header=None;cameras={};forms={};points={};segments={};native_points={}
    effects={};effect_curve={};effect_segments={}
    for line in path.read_text().splitlines():
        p=shlex.split(line)
        if not p:continue
        tag=p[0]
        if tag=='camera-pool':camera_header=tuple(map(int,p[1:]))
        if tag=='camera-object':cameras[int(p[1])]=(tuple(map(int,p[2:7])),p[7],p[8],tuple(map(float,p[9:])))
        if tag=='forms-pool':form_header=tuple(map(int,p[1:]))
        if tag=='form-object':forms[int(p[1])]=(tuple(map(int,p[2:7])),p[7],p[8],p[9])
        if tag=='form-point':points.setdefault(int(p[1]),[]).append(tuple(map(float,p[3:])))
        if tag=='form-segment':segments.setdefault(int(p[1]),[]).append(tuple(map(float,p[3:])))
        if tag=='form-native-point':native_points.setdefault(int(p[1]),[]).append(tuple(map(float,p[2:])))
        if tag=='effect':effects[int(p[1])]=tuple(p[2:])
        if tag=='effect-curve':effect_curve[int(p[1])]=tuple(map(int,p[2:]))
        if tag=='effect-segment':effect_segments.setdefault(int(p[1]),[]).append(tuple(map(float,p[3:])))
    return dict(camera_header=camera_header,cameras=cameras,form_header=form_header,forms=forms,
                points=points,segments=segments,native_points=native_points,effects=effects,
                effect_curve=effect_curve,effect_segments=effect_segments)


def saved_curve_value(segments,phase):
    # Independent evaluation of the persisted actual scalar curve.
    segment=next(s for s in reversed(segments) if s[0]<=phase)
    start,c0,c1,c2,c3=segment;d=phase-start
    return ((c3*d+c2)*d+c1)*d+c0


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path);parser.add_argument('xvfb',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--display-number',type=int,default=523)
    parser.add_argument('--tcp-loopback',action='store_true');parser.add_argument('--arch-root',type=Path)
    parser.add_argument('--arch-x11',type=Path);parser.add_argument('--arch-native-server',action='store_true')
    parser.add_argument('--native',action='store_true')
    a=parser.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
    digest=hashlib.sha256(binary.read_bytes()).hexdigest();session=out/'session'
    launch=launch_command(package,session,a);server=arch_server_command(session,a)
    source=package/'shows/native-camera-form.show.gz'
    args=[]
    if a.native:
        build_native(source);source_hash=hashlib.sha256(source.read_bytes()).hexdigest()
        args=['--open','/opt/shows/native-camera-form.show.gz' if a.arch_root else str(source)]
    s=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=launch+args,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    def save(name):
        s.screen(1);path=session/name
        client='/root/'+name if a.arch_root else str(path)
        s.cmd('Save '+client)
        return path,client,parse_show(path)
    try:
        if a.native:
            s.wait_log('native-view: imported profile=1 page=1')
            # Give the synthetic fixtures genuine asymmetric local geometry.
            # The source bytes remain untouched, and wireframe has real
            # placed fixtures to project rather than depending on empty grid.
            s.cmd('StagePosition Fixture 1 X -2 Y 0 Z 3')
            s.cmd('StagePosition Fixture 2 X 3 Y 1 Z 5')
            s.screen(3);vf=workspace(s);_,_,vp,_=stage_geometry(vf)
            stage_a=s.grab('native-stage-first-camera')
            s.screen(2);pf=workspace(s);s.grab('native-sparse-camera-pool')
            camera(s,pool_native_point(pf,2),1,False)
            camera(s,pool_native_point(pf,4),1,False)
            camera(s,pool_native_point(pf,3),3)
            s.screen(3);stage_b=s.grab('native-stage-second-camera')
            assert not same(stage_a,stage_b,image_rect(vp))
            s.screen(2);hardware(s,'Delete');camera(s,pool_native_point(pf,3),3,False)
            s.cmd('Effect 77 Fixture 1 Period 2 Base 50 Width 80');s.cmd('Off Effect 77')
            s.screen(4);ff=workspace(s);s.grab('native-sparse-forms')
            # Unknown native form can be selected for display, not applied;
            # clicking a sparse hole cannot mutate the effect or selection.
            form(s,pool_native_point(ff,1),1,0)
            form(s,pool_native_point(ff,2),1,0,ok=False)
            form(s,pool_native_point(ff,6),6,6,effect=77)
            _,_,data=save('native-camera-form-converted.show')
            assert data['camera_header']==(3,1) and set(data['cameras'])=={1,3,4}
            assert data['cameras'][4][0][0]==2 and not data['cameras'][4][-1]
            assert set(data['forms'])=={1,6,7} and data['forms'][1][0][0]==3
            assert data['native_points'][1]==[(0.,0.,.75,1.,1.),(0.,1.,.25,.125,0.)]
            assert 'running=0' in data['effects'][77] and data['effect_segments'][77]==data['segments'][6]
            assert hashlib.sha256(source.read_bytes()).hexdigest()==source_hash
        else:
            for n,x,z in [(11,-2,3),(12,3,5)]:
                s.cmd(f'Patch Fixture {n} At Universe 1 Address {n} Type Dimmer')
                s.cmd(f'StagePosition Fixture {n} X {x} Y 0 Z {z}')
                s.cmd(f'Fixture {n} At {30+n}')
            make_window(s,2,1,0,'Camera Pool')
            camera(s,pool_point(first_frame(s),1),1)
            make_window(s,3,4,13,'Stage')
            vf=first_frame(s);_,_,vp,_=stage_geometry(vf)
            image_a=s.grab('factory-stage-front')
            s.screen(2);pf=first_frame(s)
            camera(s,pool_point(pf,2),2)
            s.screen(3);image_b=s.grab('factory-stage-left')
            assert not same(image_a,image_b,image_rect(vp))
            s.screen(2)
            camera(s,pool_point(pf,10),2,False)
            hardware(s,'Store');camera(s,pool_point(pf,13),2)
            camera(s,pool_point(pf,13),13)
            s.screen(3);stage_link(s,vf,13,13,14)
            before_drag=s.grab('local-camera-before-orbit')
            stage_drag(s,vp,45,24)
            after_drag=s.grab('local-camera-after-orbit')
            assert not same(before_drag,after_drag,image_rect(vp))
            store_view(s,3,1,'Pinned Camera')
            s.screen(2);hardware(s,'Copy');camera(s,pool_point(pf,13),13);camera(s,pool_point(pf,15),13)
            hardware(s,'Delete');camera(s,pool_point(pf,15),13)
            camera(s,pool_point(pf,1),1)
            s.screen(3)
            assert same(after_drag,s.grab('fixed-camera-independent'),image_rect(vp))
            stage_link(s,vf,0,0,14)
            assert not same(after_drag,s.grab('stage-selected-camera'),image_rect(vp))
            s.numbered_view(1,'view-button: recalled screen=3 slot=1')
            assert same(after_drag,s.grab('stage-fixed-view-recalled'),image_rect(vp))

            s.cmd('Effect 77 Fixture 11 Period 2 Base 50 Width 80')
            s.cmd('Off Effect 77')
            make_window(s,4,1,3,'Forms')
            ff=first_frame(s);point=lambda n:pool_point(ff,n)
            graph,keys=editor_geometry(ff)
            # Blank slot 24, real hardware Edit, then author genuine points
            # with actual graph coordinates and choose the Linear mode.
            hardware(s,'Edit');form(s,point(24),0)
            s.grab('form-editor-initial')
            gx,gy,gw,gh=graph
            form(s,(gx,gy+round((gh-1)*.8)),0)
            form(s,(gx+round((gw-1)*.5),gy+round((gh-1)*.1)),0)
            form(s,(gx+gw-1,gy+round((gh-1)*.7)),0)
            form(s,center(keys[0]),0)
            s.grab('form-editor-authored')
            # Editor creates the object, selection remains prior value.
            form(s,center(keys[3]),0)
            form(s,point(24),24,24,effect=77)
            hardware(s,'Copy');form(s,point(24),24);form(s,point(26),24)
            # Verify actual cloned curve is persisted independently. Remove
            # temporary destination and retain only authored source.
            hardware(s,'Delete');form(s,point(26),24)
            form(s,point(1),1,0)
            form(s,point(24),24,24,effect=77)
            path,client,data=save('camera-form-result.show')
            assert data['camera_header']==(1,1) and set(data['cameras'])==set(range(1,14))
            assert data['cameras'][13][-1]!=data['cameras'][2][-1]
            assert abs(data['cameras'][13][-1][3]-data['cameras'][2][-1][3])>10
            assert data['form_header']==(24,1) and set(data['forms'])==set(range(1,25))
            assert data['forms'][24][0][0]==0 and len(data['points'][24])==3
            assert 'form=Custom' in data['effects'][77] and 'running=0' in data['effects'][77]
            assert data['effect_segments'][77]==data['segments'][24]
            points=data['points'][24]
            for (p,v),(ep,ev) in zip(points,[(0,.2),(.5,.9),(1,.3)]):
                assert abs(p-ep)<.01 and abs(v-ev)<.01
            assert .5<saved_curve_value(data['effect_segments'][77],.25)<.6
            # Own Load must replace local data rather than merge and preserve
            # the exact stopped custom effect and profile-linked poses.
            s.cmd('Load '+client)
            _,_,loaded=save('camera-form-loaded.show');assert loaded==data
            s.launch_argv=launch+['--open',client];s.restart('desk-camera-form-restart.log')
            s.screen(3);s.numbered_view(1,'view-button: recalled screen=3 slot=1')
            s.grab('restarted-fixed-camera')
            _,_,restarted=save('camera-form-restarted.show');assert restarted==data
        assert hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'native':a.native,
            'actual_gui':True,'exact_persisted_camera_form_effect':True,'hardware_output_flags':[]},
            indent=2)+'\n')
        print('PASS: real X11 '+('native sparse Camera/Form guard and conversion' if a.native else
              'Camera remember/link/update/copy, real Form graph applied to stopped Effect, own reload/restart'))
    finally:s.close()


if __name__=='__main__':main()

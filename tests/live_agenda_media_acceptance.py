"""Actual Stage6 Agenda / CITP / local Pixel Mapper stock Arch X11 gate.

No user/vendor show assets. Fresh synthetic cue/patch, explicit Image Pool
PNG import through actual Store file dialog, real pointer/editor interactions.
Native mode generates only known record framing (opaque native Agenda slots);
no native CMD, provider, physical DMX or network media connection is executed.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import shlex
import shutil
import struct
import time

from PIL import Image, ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import workspace, hardware, image_rect, center, same, store_view, layout_geometry, fit
from live_pages_timecode_acceptance import create, dmx_cell
from native_layout_entrypoint import fixture
from synthetic_native_view_fixture import append_records, lp, u32, widget, view, collection, button


def synthetic_png(path):
    im=Image.new('RGBA',(2,2))
    im.putdata([(255,0,0,255),(0,255,0,255),(0,0,255,255),(255,255,255,128)])
    im.save(path)


def synthetic_native(path):
    data=bytearray(b'MA DATA\0'+u32(0x03093f0b))
    append_records(data,*fixture('Synthetic dimmer',1,4,20,1))
    cue=bytearray(84);struct.pack_into('<I',cue,64,0x2001);struct.pack_into('<f',cue,80,40.)
    append_records(data,93,b'',[(95,cue,None)])
    # Exact measured positional framing, opaque class110 bodies are NOT
    # native commands or real appointment fields. Only slots 1 and 3 exist.
    append_records(data,109,bytes(24),[(110,bytes(12),None),None,(110,bytes(16),None)])
    widgets=[widget('AGEN',1,0,0,8,16),widget('CITP',2,0,0,8,16),widget('PMGE',3,0,0,8,16)]
    working=[None]+[view('Synthetic window '+str(i),i,[w]) for i,w in enumerate(widgets,1)]
    stored=[view('Synthetic stored '+str(i),i,[w]) for i,w in enumerate(widgets,1)]
    buttons=[None]*21
    for i in range(3):buttons[i*10]=button(i)
    children=[None]*27
    children[4]=collection(126,working);children[5]=collection(126,stored)
    children[9]=collection(135,[(136,bytes(24)+lp('Synthetic page')+bytes(8),buttons)])
    profile=(117,bytes(24)+lp('Synthetic Agenda media profile')+bytes(16),children)
    append_records(data,116,bytes(28),[profile])
    path.write_bytes(gzip.compress(data,mtime=0))


def agenda_layout(frame,day=False,all_list=False,editing=False):
    x,y,w,h=frame;hx,hy,hw,hh=x+1,y+1,w-2,22
    b=min(72,max(28,w//8))
    l={'all':(hx,hy,22,hh),'prev':(hx+23,hy,22,hh),'next':(hx+46,hy,22,hh),
       'today':(hx+69,hy,b,hh),'running':(hx+hw-b,hy,b,hh),'mode':(hx+hw-2*b,hy,b-1,hh)}
    bx,by,bw,bh=x+1,hy+hh+2,w-2,h-hh-4
    if day or all_list:
        left=min(100,max(48,bw//5));keyh=min(36,max(12,bh//4))
        for i,k in enumerate(('Add','Delete','Edit','Test')):l[k]=(bx,by+i*keyh,left,keyh)
        l['rows']=(bx+left+2,by,bw-left-2,bh)
    else:
        by+=18;bh-=18
        l['days']=[(bx+i*bw//7,by,bx+(i+1)*bw//7-(bx+i*bw//7)-1,bh-1) for i in range(7)]
    if editing:
        ew,eh=min(w-8,470),min(h-8,300);ex,ey=x+(w-ew)//2,y+(h-eh)//2
        fh=(eh-48)//9
        l['fields']=[(ex+4,ey+20+i*fh,ew-8,fh-1) for i in range(9)]
        l['Apply']=(ex+4,ey+eh-26,ew//2-6,22)
        l['Cancel']=(ex+ew//2+2,ey+eh-26,ew-ew//2-6,22)
    return l


def citp_layout(frame,options=False):
    x,y,w,h=frame;hx,hy,hw,hh=x+1,y+1,w-2,24
    cw=min(108,max(62,hw//4))
    l={'Options':(hx,hy,24,hh),'Start':(hx+hw-cw,hy,cw,hh),
       'FPS':(hx+hw-2*cw,hy,cw-1,hh),'video':(x+1,hy+hh+1,w-2,h-hh-3)}
    if options:
        vx,vy,vw,vh=l['video'];mw,mh=min(vw-8,520),min(vh-8,300)
        mx,my=vx+(vw-mw)//2,vy+(vh-mh)//2
        l['Use Image']=(mx+mw//3+1,my+mh-24,mw//3-3,21)
        l['Close']=(mx+2*mw//3+1,my+mh-24,mw-2*mw//3-4,21)
    return l


def pixel_layout(frame,area=False,edit_output=False,edit_area=False):
    x,y,w,h=frame;hx,hy,hw,hh=x+1,y+1,w-2,24
    cw=min(92,max(36,hw//8));l={}
    for i,n in enumerate(('Setup','Graph/Grid','Move','Areas/Outputs','Source','Use Image')):
        l[n]=(hx+i*cw,hy,cw-1,hh)
    bx,by,bw,bh=x+1,hy+hh+1,w-2,h-hh-3
    sw=min(220,max(100,bw//3));half=bh//2;rh=22
    l['area_rows']=(bx+1,by+14,sw-2,max(0,half-rh-15))
    l['output_rows']=(bx+1,by+half+14,sw-2,max(0,bh-half-rh-15))
    for label,top in [('Area',by+half-rh),('Output',by+bh-rh)]:
        l['Add '+label]=(bx+1,top,sw//3-2,rh-1)
        l['Edit '+label]=(bx+sw//3,top,sw//3-1,rh-1)
        l['Delete '+label]=(bx+2*sw//3,top,sw-2*sw//3-1,rh-1)
    bx+=sw+2;bw-=sw+2;l['canvas']=(bx,by,bw,bh)
    if area:
        # Test deliberately uses square physical area; exact full normalized output.
        scale=min(bw-12,bh-22);l['area_rect']=(bx+(bw-scale)//2,by+(bh-scale)//2,scale,scale)
    if edit_output or edit_area:
        count=7 if edit_output else 3
        ew,eh=min(w-8,440),min(h-8,count*28+54)
        ex,ey=x+(w-ew)//2,y+(h-eh)//2;row=(eh-48)//count
        l['fields']=[(ex+3,ey+20+i*row,ew-6,row-1) for i in range(count)]
        l['Apply']=(ex+3,ey+eh-24,ew//2-5,21)
    return l


def click(desk,rect,needle):
    return desk.click_wait(*center(rect),needle)


def editor_field(desk,rect,value,needle):
    click(desk,rect,needle)
    desk.type(value)
    desk.key('Return',wait=.2)

def pixel_drag(desk,x,y,dx,dy):
    mark=len(desk.logs());rx,ry=desk.motion(x,y)
    desk.xt.XTestFakeButtonEvent(desk.d,1,1,0);desk.x.XFlush(desk.d)
    desk.wait_pointer(rx,ry,1,True,require_target=False);time.sleep(.12)
    rx,ry=desk.motion(x+dx,y+dy);time.sleep(.18)
    desk.xt.XTestFakeButtonEvent(desk.d,1,0,0);desk.x.XFlush(desk.d)
    desk.wait_pointer(rx,ry,1,False,require_target=False)
    desk.wait_log('media-window: pixel drag ok=1',mark)


EXPECTED_COLORS=[(255,0,0),(0,255,0),(0,0,255),(128,128,128)]
def sample_colors(image,rect):
    x,y,w,h=rect
    pixels=[image.getpixel((x+w//4,y+h//4)),image.getpixel((x+3*w//4,y+h//4)),
            image.getpixel((x+w//4,y+3*h//4)),image.getpixel((x+3*w//4,y+3*h//4))]
    return [tuple(p[:3]) for p in pixels]
def color_checks(image,rect):
    colors=sample_colors(image,rect)
    assert colors==EXPECTED_COLORS,colors
def image_slot(frame,n):
    x,y,w,h=frame;y+=18;h-=18
    cols=max(1,min(128,w//88));rows=min(max(1,min(128,h//76)),4096//cols)
    assert 0<n<cols*rows
    c,r=n%cols,n//cols
    return (x+(2*c+1)*w//(2*cols),y+(2*r+1)*h//(2*rows))


def video_square(rect):
    x,y,w,h=rect;a=min(w,h);return x+(w-a)//2,y+(h-a)//2,a,a


def parse_own(path):
    result={'agenda':{},'areas':{},'outputs':{},'images':{},'layout_images':[]}
    for line in path.read_text().splitlines():
        p=shlex.split(line)
        if not p:continue
        if p[0]=='agenda-media-meta':result['meta']=tuple(map(int,p[1:]))
        if p[0]=='agenda-pool':result['agenda_header']=tuple(map(int,p[1:]))
        if p[0]=='agenda-object':result['agenda'][int(p[1])]=tuple(p[2:])
        if p[0]=='pixel-preview-pool':result['pixel_header']=int(p[1])
        if p[0]=='pixel-preview-area':result['areas'][int(p[1])]=tuple(p[2:])
        if p[0]=='pixel-preview-output':result['outputs'][tuple(map(int,p[1:3]))]=tuple(p[3:])
        if p[0]=='image':result['images'][int(p[1])]=tuple(p[2:])
        if p[0]=='layout-element' and int(p[3])==5:result['layout_images'].append(tuple(p[1:]))
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path);parser.add_argument('xvfb',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--display-number',type=int,default=541)
    parser.add_argument('--tcp-loopback',action='store_true');parser.add_argument('--arch-root',type=Path)
    parser.add_argument('--arch-x11',type=Path);parser.add_argument('--arch-native-server',action='store_true')
    parser.add_argument('--native',action='store_true')
    parser.add_argument('--keep-hosts-visible',action='store_true',help='Measure the actual six-native-host backup route without hiding media previews')
    a=parser.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary)
    digest=hashlib.sha256(binary.read_bytes()).hexdigest();session=out/'session'
    launch=launch_command(package,session,a);server=arch_server_command(session,a)
    source=package/'shows/native-agenda-media.show.gz';png=package/'shows/synthetic-preview.png'
    synthetic_png(png);png_hash=hashlib.sha256(png.read_bytes()).digest()
    args=[]
    if a.native:
        synthetic_native(source);source_hash=hashlib.sha256(source.read_bytes()).digest()
        args=['--open','/opt/shows/native-agenda-media.show.gz' if a.arch_root else str(source)]
    desk=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,
           launch_argv=launch+args,launch_cwd=package,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,
           env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    backup_seconds=[]
    def save(name):
        desk.screen(1);path=session/name;client='/root/'+name if a.arch_root else str(path)
        started=time.monotonic()
        desk.cmd('Save '+client)
        backup_seconds.append(round(time.monotonic()-started,3))
        return path,client,parse_own(path)
    def agenda(rect,ok=True):return click(desk,rect,f'agenda-window: cell=0 ok={int(ok)}')
    def citp(rect,ok=True):return click(desk,rect,f'media-window: kind=citp cell=0 ok={int(ok)}')
    def pixel(rect,ok=True):return click(desk,rect,f'media-window: kind=pixel cell=0 ok={int(ok)}')
    try:
        if a.native:
            desk.wait_log('native-view: imported profile=1 page=1')
            desk.screen(2);af=workspace(desk);al=agenda_layout(af)
            agenda(al['all']);al=agenda_layout(af,all_list=True);desk.grab('native-opaque-agenda-slots')
            x,y,w,h=al['rows'];agenda((x,y,w,22));agenda(al['Test'],False);agenda(al['running'],False)
            desk.screen(3);cf=workspace(desk);cl=citp_layout(cf);desk.grab('native-citp-no-feed');citp(cl['Start'],False)
            desk.screen(4);pf=workspace(desk);pl=pixel_layout(pf);desk.grab('native-pixel-no-device')
            pixel(pl['Setup']);pixel(pl['Add Area']);pixel(pl['Add Output'])
            desk.screen(1);refused=session/'native-refused.show.gz'
            refusal=desk.cmd('Save '+('/root/native-refused.show.gz' if a.arch_root else str(refused)),ok=False)
            assert 'Pixel Mapper' in refusal and not refused.exists()
            _,_,data=save('native-agenda-media-own.show')
            assert data['meta']==(1,1) and data['agenda_header']==(1,2)
            assert data['agenda']=={1:('0',),3:('0',)}
            assert data['pixel_header']==1 and set(data['areas'])=={1} and set(data['outputs'])=={(1,1)}
            assert hashlib.sha256(source.read_bytes()).digest()==source_hash
            assert not any('unsupported widget type '+name in desk.logs() for name in ('AGEN','CITP','PMGE'))
        else:
            desk.cmd('Patch Fixture 1 At Universe 1 Address 21 Type Dimmer')
            desk.cmd('Fixture 1 At 73');desk.cmd('Store Sequence 1 Cue 1')
            for _ in range(3):desk.cmd('Clear')
            desk.cmd('Assign Executor 101 Sequence 1')
            af=create(desk,2,4,0,'Agenda')
            imf=create(desk,3,1,5,'Images')
            cf=create(desk,4,4,1,'CITP Video Viewer')
            pf=create(desk,5,4,15,'VPU Pixel Mapper View')
            df=create(desk,1,0,1,'DMX')
            dm=dmx_cell(df,21);neighbor=dmx_cell(df,22);zero=desk.grab('agenda-dmx-before-test')
            # Real calendar date click opens Day, actual Add and text editor.
            desk.screen(2);al=agenda_layout(af);agenda(al['days'][2]);al=agenda_layout(af,day=True)
            agenda(al['Add']);al=agenda_layout(af,day=True,editing=True);desk.grab('agenda-appointment-editor')
            for field,value in ((0,'2030-01-02'),(1,'2030-01-02'),(2,'01:02:03'),(5,'101'),(8,'Synthetic appointment')):
                editor_field(desk,al['fields'][field],value,'agenda-window: cell=0 ok=1')
            agenda(al['Apply']);al=agenda_layout(af,day=True)
            agenda(al['all']);al=agenda_layout(af,day=True,all_list=True)
            x,y,w,h=al['rows'];agenda((x,y,w,22));desk.grab('agenda-owned-appointment')
            mark=len(desk.logs());agenda(al['Test']);desk.wait_log('agenda-test: slot=1 page=1 executor=101 action=0 ok=1',mark)
            desk.screen(1);until=time.monotonic()+8
            while True:
                tested=desk.grab('agenda-dmx-after-test')
                # A just-mapped X11 host can temporarily be entirely black.
                # Wait until the known unaffected readout is rendered too.
                if not same(zero,tested,image_rect(dm)) and same(zero,tested,image_rect(neighbor)):break
                assert time.monotonic()<until,'Actual DMX glyph did not change after Agenda Test with unaffected neighbor'
                time.sleep(.15)
            assert same(zero,tested,image_rect(neighbor))
            desk.cmd('Off Executor 101')
            # Explicit image import through actual Store / file dialog; no
            # path is inferred from a UI selection or native external device.
            desk.screen(3);hardware(desk,'Store')
            desk.click(*image_slot(imf,1))
            desk.type('/opt/shows/synthetic-preview.png' if a.arch_root else str(png))
            desk.key('Return',wait=.4);desk.wait_log('image-pool: import slot=1 ok=1')
            desk.click(*image_slot(imf,1));desk.grab('selected-real-image-pool')
            desk.screen(4);cl=citp_layout(cf);blank=desk.grab('citp-no-local-source')
            citp(cl['Options']);cl=citp_layout(cf,True);citp(cl['Use Image'])
            # Explicit binding stays stopped until Start; if Main closes
            # options on action, the Close click is harmless inside body.
            citp(cl['Close']);cl=citp_layout(cf);stopped=desk.grab('citp-bound-but-stopped')
            assert sample_colors(stopped,video_square(cl['video']))!=EXPECTED_COLORS
            citp(cl['Start']);image=desk.grab('citp-real-local-image');color_checks(image,video_square(cl['video']))
            # Pixel editor actually changes authored pixel sampling geometry.
            desk.screen(5);pl=pixel_layout(pf);pixel(pl['Setup']);pixel(pl['Add Area']);pixel(pl['Add Output'])
            pixel(pl['Edit Output']);pl=pixel_layout(pf,area=True,edit_output=True)
            editor_field(desk,pl['fields'][5],'2','media-window: kind=pixel cell=0 ok=1')
            editor_field(desk,pl['fields'][6],'2','media-window: kind=pixel cell=0 ok=1')
            pixel(pl['Apply']);pl=pixel_layout(pf,area=True);pixel(pl['Use Image'])
            pix_full=desk.grab('pixel-real-sampled-local-output');color_checks(pix_full,pl['area_rect'])
            # Real pointer resize at the selected output corner, then Move.
            pixel(pl['Move']);ax,ay,aw,ah=pl['area_rect']
            pixel_drag(desk,ax+aw-4,ay+ah-4,-aw//2,-ah//2)
            pixel_drag(desk,ax+aw//4,ay+ah//4,aw//4,ah//4)
            pixel_rect=(ax+aw//4,ay+ah//4,aw//2,ah//2)
            pix=desk.grab('pixel-real-moved-resized-output')
            color_checks(pix,pixel_rect)
            assert not same(pix_full,pix,image_rect(pl['area_rect']))
            # The same explicitly selected real Image object is also an
            # authored Layout element (no DMX/programmer target). Use the
            # actual sixth native host and Setup/Place Image hit path.
            store_view(desk,5,1,'Local Pixel Geometry')
            desk.screen(1);desk.cmd('Fixture 1');desk.cmd('Store Layout 3');desk.cmd('Layout 3')
            lf=create(desk,6,4,9,'Layout View')
            lc,lb,_=layout_geometry(lf)
            click(desk,lb['Setup'],'layout-view: cell=0 ok=1')
            # Existing title button is now explicitly Place Image in Setup.
            click(desk,lb['Edit'],'layout-view: cell=0 ok=1')
            scale,point=fit(lc,[(0,0,1,1)]);lx,ly=point(0,0)
            desk.click_wait(lx,ly,'layout-view: cell=0 ok=1')
            layout_image_rect=(round(lx-scale/2),round(ly-scale/2),round(scale),round(scale))
            layout_image=desk.grab('layout-actual-image-reference')
            color_checks(layout_image,layout_image_rect)
            store_view(desk,6,1,'Layout Image Reference')
            # Named views retain display preferences, never live provider.
            desk.screen(4);store_view(desk,4,1,'Local CITP Viewer')
            desk.screen(2);store_view(desk,2,1,'Local Agenda')
            # Save while explicitly armed, with only future synthetic
            # appointment. Own load must reset scheduler and media sources.
            agenda(agenda_layout(af,day=True,all_list=True)['running'])
            # Preserve live providers and authored geometry, but hide the
            # separate media hosts before entering lengthy backup commands.
            # This also exercises real host hide/reopen with no state loss.
            if not a.keep_hosts_visible:
                for host in (6,5,4,3,2):desk.toggle_screen(host)
            else:
                assert set(desk.windows())==set(range(1,7)), 'All six physical hosts must remain mapped'
            path,client,data=save('am.show')
            assert data['meta']==(1,0) and data['agenda_header']==(1,1)
            assert data['agenda']=={1:('1','2030-01-02','2030-01-02','3723','0','1','101','0','0','0','Synthetic appointment')},data
            assert data['pixel_header']==1 and set(data['areas'])=={1} and set(data['outputs'])=={(1,1)}
            geometry=tuple(map(float,data['outputs'][(1,1)][:4]));assert all(abs(a-b)<.015 for a,b in zip(geometry,(.25,.25,.5,.5))),geometry
            assert tuple(map(int,data['outputs'][(1,1)][4:6]))==(2,2)
            assert set(data['images'])=={1}
            assert len(data['layout_images'])==1 and tuple(map(int,data['layout_images'][0][0:5]))==(3,2,5,1,0)
            assert tuple(map(float,data['layout_images'][0][5:9]))==(0.,0.,1.,1.)
            desk.cmd('Load '+client)
            _,_,loaded=save('aml.show');assert loaded==data
            desk.screen(4);desk.numbered_view(1,'view-button: recalled screen=4 slot=1')
            after_load=desk.grab('citp-disconnected-after-load')
            assert sample_colors(after_load,video_square(cl['video']))!=EXPECTED_COLORS
            desk.screen(5);desk.numbered_view(1,'view-button: recalled screen=5 slot=1')
            after_pixel=desk.grab('pixel-disconnected-after-load')
            assert sample_colors(after_pixel,pixel_rect)!=EXPECTED_COLORS
            desk.screen(6);desk.numbered_view(1,'view-button: recalled screen=6 slot=1')
            loaded_layout_image=desk.grab('layout-image-own-reloaded')
            color_checks(loaded_layout_image,layout_image_rect)
            desk.launch_argv=launch+['--open',client];desk.restart('desk-agenda-media-restart.log')
            desk.screen(4);desk.numbered_view(1,'view-button: recalled screen=4 slot=1')
            restarted=desk.grab('citp-disconnected-after-restart')
            assert sample_colors(restarted,video_square(cl['video']))!=EXPECTED_COLORS
            desk.screen(6);desk.numbered_view(1,'view-button: recalled screen=6 slot=1')
            restarted_layout_image=desk.grab('layout-image-own-restarted')
            color_checks(restarted_layout_image,layout_image_rect)
            _,_,same_data=save('amr.show');assert same_data==data
        assert hashlib.sha256(png.read_bytes()).digest()==png_hash and hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'native':a.native,
            'actual_gui':True,'exact_authored_agenda_pixel_and_image_records':True,'hardware_output_flags':[],
            'six_hosts_kept_visible_at_first_save':a.keep_hosts_visible,'backup_seconds':backup_seconds},
            indent=2)+'\n')
        print('PASS: real X11 '+('native opaque Agenda/media guards and own conversion' if a.native else
              'Agenda typed Test, explicit real Image/CITP and sampled Pixel mapping, own disconnected reload/restart'))
    finally:desk.close()


if __name__=='__main__':main()

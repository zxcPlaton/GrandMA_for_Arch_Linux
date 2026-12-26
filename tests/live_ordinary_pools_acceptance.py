"""Actual ordinary Macro/Effect/Sequence pool actions, synthetic only.

MACR and SEQU currently are list rows (not full native sparse tile grids).
Verify actual enabled actions, and inert space/no synthetic Go. Explicit
command-line sequence playback is separately verified against simulated DMX.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil
import time

from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from live_layout_acceptance import pool_point, image_rect, center, same, store_view
from live_pages_timecode_acceptance import create, dmx_cell, body


def list_row(frame,row):
    x,y,w,h=body(frame);return (x+1,y+18+15*row,w-2,14)


def parse_records(path):
    data={'macro':[],'cue':{},'effect':{}};cue=None;effect=None
    for line in path.read_text().splitlines():
        p=shlex.split(line)
        if not p:continue
        if p[0]=='macro':data['macro'].append(tuple(p[1:]))
        elif p[0]=='cue':cue=(int(p[1]),int(p[2]));data['cue'][cue]={'meta':p[3:],'values':{}}
        elif p[0]=='v':assert cue;data['cue'][cue]['values'][int(p[1])]=float(p[2])
        elif p[0]=='effect':effect=int(p[1]);data['effect'][effect]={'meta':p[2:],'fixtures':[]}
        elif p[0]=='efixture':assert effect;data['effect'][effect]['fixtures'].append(int(p[1]))
    return data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=550);p.add_argument('--arch-root',type=Path,required=True)
    a=p.parse_args();a.tcp_loopback=True;a.arch_native_server=True;a.arch_x11=None
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    package=out/'package';(package/'bin').mkdir(parents=True);(package/'shows').mkdir()
    binary=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),binary);digest=hashlib.sha256(binary.read_bytes()).hexdigest()
    session=out/'session'
    desk=Desk(binary,a.xvfb,session,number=a.display_number,tcp_loopback=True,
        launch_argv=launch_command(package,session,a),launch_cwd=package,
        xvfb_argv=arch_server_command(session,a),xvfb_auth='/root/auth',
        env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    def dmx(name,base=None,changed=None):
        desk.screen(1);deadline=time.monotonic()+12
        while True:
            img=desk.grab(name)
            if img.convert('RGB').getbbox() is not None and (base is None or (same(img,base,image_rect(target))!=changed and same(img,base,image_rect(neighbor)))):return img
            assert time.monotonic()<deadline,'DMX target or unaffected neighbor did not match'
            time.sleep(.15)
    def macro():
        desk.screen(2);mark=len(desk.logs());desk.click_wait(*center(list_row(mf,0)),'pool-click: row 0 (macro 5)')
        desk.wait_log('Macro 5 ran 1 command(s)',mark)
    def inert_blank(frame,row):
        mark=len(desk.logs());desk.click(*center(list_row(frame,row)));time.sleep(.4)
        assert 'pool-click:' not in desk.logs()[mark:], 'Blank non-object list region routed a pool action'
    def effect(n,ok):
        desk.screen(3);mark=len(desk.logs());desk.click(*pool_point(ef,n))
        desk.wait_log(f'Effect {n} selected' if ok else 'Empty Effect pool slot',mark)
    def seq():
        desk.screen(4);mark=len(desk.logs());desk.click_wait(*center(list_row(sf,0)),'pool-click: row 0 (sequence 7)')
        desk.wait_log('Sequence 7',mark)
        # Assert a real selected-row color, not only feedback.
        sel=desk.grab('sequence-7-selected');x,y,w,h=list_row(sf,0)
        assert tuple(sel.getpixel((x+w-15,y+h//2))[:3])==(74,90,70)
    def save(name):
        desk.screen(1);desk.cmd('Save /root/'+name);return parse_records(session/name)
    try:
        desk.cmd('Patch Fixture 1 At Universe 1 Address 21 Type Dimmer')
        desk.cmd('Macro 5 "Fixture 1 At 50"')
        for n in (4,5):
            desk.cmd(f'Effect {n} Fixture 1 Period 2 Base 50 Width 80');desk.cmd(f'Off Effect {n}')
        desk.cmd('ClearAll')
        df=create(desk,1,0,1,'DMX');target=dmx_cell(df,21);neighbor=dmx_cell(df,22)
        zero=dmx('ordinary-dmx-zero')
        mf=create(desk,2,1,7,'Macro');inert_blank(mf,1)
        assert same(zero,dmx('macro-blank-inert',zero,False),image_rect(target))
        macro();lit=dmx('macro-actual-dimmer-50',zero,True)
        desk.cmd('Store Sequence 7 Cue 1');desk.cmd('ClearAll')
        dmx('macro-stored-and-cleared',zero,False)
        ef=create(desk,3,1,1,'Effect')
        effect(5,True);effect(4,True);effect(6,False)
        desk.grab('effect-4-selection');dmx('effect-selection-not-playback',zero,False)
        sf=create(desk,4,1,12,'Sequence');inert_blank(sf,1);seq()
        dmx('sequence-selection-not-playback',zero,False)
        # No direct Sequence pool Go currently exists. Explicit real command
        # demonstrates the selected object's actual stored cue, separately.
        desk.cmd('Go Sequence 7');dmx('explicit-sequence-go-actual-dimmer',lit,False)
        desk.cmd('Off Sequence 7');dmx('explicit-sequence-off',zero,False)
        for screen,name in ((2,'Local Macro'),(3,'Local Effect'),(4,'Local Sequence')):
            desk.screen(screen);store_view(desk,screen,1,name)
        data=save('ordinary.show')
        assert data['macro']==[('5','Fixture 1 At 50')]
        assert set(data['cue'])=={(7,1)} and data['cue'][(7,1)]['values']=={1:50.}
        assert set(data['effect'])=={4,5} and all(e['fixtures']==[1] and 'running=0' in e['meta'] for e in data['effect'].values())
        desk.cmd('Load /root/ordinary.show')
        for screen in (2,3,4):desk.screen(screen);desk.numbered_view(1,f'view-button: recalled screen={screen} slot=1')
        seq();macro();dmx('macro-own-reload',lit,False);desk.cmd('ClearAll');dmx('own-cleared',zero,False)
        effect(4,True);effect(6,False)
        assert save('ordinary-reloaded.show')==data
        desk.launch_argv=launch_command(package,session,a)+['--open','/root/ordinary.show'];desk.restart('desk-ordinary-restart.log')
        for screen in (2,3,4):desk.screen(screen);desk.numbered_view(1,f'view-button: recalled screen={screen} slot=1')
        macro();dmx('macro-own-restart',lit,False);desk.cmd('ClearAll');seq();desk.cmd('Go Sequence 7');dmx('sequence-own-restart',lit,False)
        desk.cmd('Off Sequence 7');effect(4,True);effect(6,False)
        assert save('ordinary-restarted.show')==data
        assert hashlib.sha256(binary.read_bytes()).hexdigest()==digest
        logs='\n'.join(f.read_text() for f in session.glob('desk*.log'))
        assert set(re.findall(r'frames=(\d+)',logs))=={'0'}
        (out/'results.json').write_text(json.dumps({'binary_sha256':digest,'actual_gui':True,
            'MACR':'Actual local macro execution and inert blank list area; sparse native tile grid not implemented',
            'ENGI':'Real stopped effect exact selection and empty refusal',
            'SEQU':'Actual local list row selection and explicit command playback; no direct pool Go or sparse tile grid',
            'own_save_reload_restart':True,'hardware_output_flags':[]},indent=2)+'\n')
        print('PASS: actual MACR/ENGI/SEQU available actions, real macro and explicit sequence DMX, exact own reload/restart')
    finally:desk.close()

if __name__=='__main__':main()

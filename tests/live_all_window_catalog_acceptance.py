"""All 67 controlled MA3.9 basic-window identities through real Arch X11.

This gate verifies actual Create Basic Window tabs/items, actual local type
and pool-kind placement from the saved working profile, and batched named
View recall. It does NOT imply action parity; the generated per-ID ledger
names the independent subsystem tests and unresolved backend limitations.
Only a synthetic patch/profile and local no-output application are used.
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
from live_layout_acceptance import workspace
from live_monitor_acceptance import save_view


def fourcc(s):return int.from_bytes(s.encode('ascii'),'big')
# Manual creation route, raw controlled identity, exact WindowType + PoolKind.
# For non-pool windows the base kind is not semantically significant.
CATALOG=[
 [ ('Channel Sheet','CHAN',2,None,'channel/fixture sheet','Native unknown fields stay unavailable'),
   ('DMX','DMX ',7,None,'DMX monitor','No output requested'),
   ('Fixture Sheet','OUTP',1,None,'fixture/channel sheets + masks','Unknown native fields stay unavailable'),
   ('Sequence Content','FCON',17,None,'sequence windows','Unverified source cues refused'),
   ('Cue Sheet','EXEC',3,None,'sequence/cue commands','Unverified executor metadata refused'),
   ('Sequence Tracking','TRAC',18,None,'sequence windows','Unverified tracking source unavailable'),
   ('RDM','RDMV',48,None,'device window model + no-source X11','No RDM transport/remote writes') ],
 [ ('Camera Pool','CAMP',38,None,'camera/form X11','Orthographic/control data partial'),
   ('Effect','ENGI',12,4,'effect/running effects','Unverified native effects unexecutable'),
   ('Filters','FILT',40,None,'selection pools X11','Unverified filter layers/metadata refused'),
   ('Forms','FORM',39,None,'camera/form X11','Unverified native forms refused'),
   ('Group Grid','GROU',12,7,'pool/command X11','Actual supported group data'),
   ('Images','IMGP',56,None,'auxiliary pool X11/model','Local PNG; unknown native image bodies opaque'),
   ('Layout Pool','LAYP',24,None,'layout X11','Unverified object geometry unavailable'),
   ('Macro','MACR',12,3,'pool/command X11','Unknown native commands not fabricated'),
   ('Masks','SFIL',41,None,'selection pools/Smart-Help-Mask X11','Unknown facts explicitly unavailable'),
   ('MAtricks','MATX',43,None,'selection pools + routing model','Unsupported native/custom modes guarded'),
   ('Pages Channel','PAGC',57,None,'channel page auxiliary X11/model','Known mappings only; hardware control partial'),
   ('Pages Exec','PAGE',34,None,'page/timecode X11','Known executor namespace only'),
   ('Sequence','SEQU',12,2,'sequence/pool X11','Unknown native cues remain unavailable'),
   ('Timecode Pool','TCOD',45,None,'page/timecode X11','Native event bodies unexecutable'),
   ('Timecode Slots Pool','TCSP',46,None,'page/timecode and Clock X11','Local generated clocks; no external LTC/MTC'),
   ('Timer','TIMP',12,6,'timer grid/auxiliary X11','Only verified timer runtime and local editor; no alerts/triggers'),
   ('View Pool','VIEW',16,None,'factory/release View X11','Local presentation and known native geometry'),
   ('Universes','DMXP',35,None,'page/timecode X11','Real patched universe inventory, no fake RDM'),
   ('Worlds','WELT',42,None,'selection pools/world routing model','Unsupported attribute World guarded') ],
 [('Preset Dynamic',0x505245ff,12,8,'scoped/native preset X11','Actual declared attributes only')]+[(name,0x50524500+i,12,9+i,'scoped/native preset X11','Actual supported preset attributes; per-type action not all individually tested') for i,name in enumerate(('Preset All','Preset Dimmer','Preset Position','Preset Gobo','Preset Color','Preset Beam','Preset Focus','Preset Control','Preset Shapers','Preset Video'))],
 [ ('Action Buttons','BUTT',11,None,'executor/playback X11','Known physical executor mappings'),
   ('Playback Big','PLAY',9,None,'executor/playback X11','Known physical executor mappings'),
   ('Playback Small','WING',10,None,'executor/playback X11','Known physical executor mappings'),
   ('Running Effects','REFF',22,None,'monitor/effect X11','Real active supported effects only'),
   ('Running Playbacks','EOFF',21,None,'monitor X11','Actual running supported sequences/timers') ],
 [ ('Agenda','AGEN',52,None,'agenda/media model + X11','Only authored supported events, native scripts not executed'),
   ('CITP Video Viewer','CITP',53,None,'media preview model + X11','Authorized local images/frames only, no CITP network'),
   ('Clock','UHR ',20,None,'monitor and local timecode X11','No fabricated external clock'),
   ('Color Picker','COLW',26,None,'control/color X11','Actual mapped colors; wheel/Q/gel unresolved'),
   ('Command Filter','CFIL',44,None,'selection pools X11','Actual supported filter predicates'),
   ('Command Section','CSEC',27,None,'control/color X11','Known local controls only'),
   ('Command Wing Bar','CBAR',28,None,'control/color X11','Known physical executor mappings'),
   ('Encoder Bar','EBAR',29,None,'control/color X11','Actual declared attributes only'),
   ('Info','SINF',19,None,'monitor/Info X11','Object-owned notes; unknown native note explicit'),
   ('Layout View','LAYO',25,None,'layout X11','Unknown native class237 link unbound; explicit user choice'),
   ('Masters','EGRM',55,None,'group/master model + X11','Native special controls/unknown targets read-only'),
   ('Sequence Info','INFO',23,None,'monitor/Info X11','Actual sequence data, not Info note editor'),
   ('Smart','SMAR',36,None,'Smart/Help/Mask X11','Actual channel-set mappings; unverified sets refused'),
   ('Stage','STGE',13,None,'Stage/factory X11','Verified virtual scene/fixtures; unavailable native geometry explicit'),
   ('Timecode View','TCDV',47,None,'page/timecode X11','Local authored events only, native event bodies unexecutable'),
   ('VPU Pixel Mapper View','PMGE',54,None,'media preview model + X11','Local preview geometry, no VPU/network output') ],
 [ ('Command Feedback','CONS',14,None,'system/command X11','Actual local command feedback'),
   ('Desk Status','STAT',30,None,'system windows X11','Local actual measurements; vendor/network unknown'),
   ('Help','HLPV',37,None,'Smart/Help/Mask X11','Local original help, no bundled vendor manual'),
   ('Message Center','STAW',32,None,'system windows X11','Actual local runtime messages'),
   ('Network Dimmer','ENDP',49,None,'device model + no-source X11','No MA-NDP/MA-Net transport/remote configuration'),
   ('Performance','PERF',33,None,'system windows X11','Measured local timing, not fabricated vendor load'),
   ('Plugins','SCRI',51,None,'auxiliary pool model/X11','Local script inspect/import only; no native Lua execution'),
   ('Sound Input','SOUN',50,None,'PCM/sound model + X11','Explicit local PCM source; no auto capture or playback'),
   ('System Monitor','DBUG',31,None,'system windows X11','Actual local diagnostics') ]]


def parse_profile(path):
    views={};buttons={};view=None;screen=None
    for line in path.read_text().splitlines():
        parts=shlex.split(line)
        if not parts:continue
        if parts[0]=='view':view=int(parts[1]);views[view]={'name':parts[2],'screens':{}}
        elif parts[0]=='screen':screen=int(parts[1]);views[view]['screens'][screen]=[]
        elif parts[0]=='cell':
            cell,kind,pool=map(int,parts[1:4]);rect=tuple(map(float,parts[4:8]));native=int(parts[10]);
            if kind:views[view]['screens'][screen].append((cell,kind,pool,rect,native))
        elif parts[0]=='button':buttons[int(parts[1]),int(parts[2])]=int(parts[3])
    return views,buttons


def working(s,screen,count,timeout=12,path=None):
    path=path or s.root/'config/gma2port/working-v1.txt';until=time.monotonic()+timeout
    while time.monotonic()<until:
        try:
            views,_=parse_profile(path);cells=views[1]['screens'][screen]
            if len(cells)==count:return cells
        except (OSError,ValueError,KeyError):pass
        time.sleep(.10)
    raise AssertionError(f'working profile screen {screen} did not reach {count} cells')


def scoped_catalog_profile(session):
    candidates=[p for p in (session/'config/gma2port/show-profiles').rglob('catalog.show') if p.is_dir()]
    assert len(candidates)==1,candidates
    return candidates[0]


def same_placement(actual,expected):
    return len(actual)==len(expected) and all(a[:3]==b[:3] and a[4]==b[4] and all(abs(x-y)<=1e-8 for x,y in zip(a[3],b[3])) for a,b in zip(actual,expected))


def recalled_placement(s,screen,expected,path=None,timeout=12):
    # Wait for the actual persisted arrangement, not a stale same-count
    # profile file from the previous named View. Verify geometry as well
    # as the exact type and pool identity after the real rail click.
    path=path or s.root/'config/gma2port/working-v1.txt';until=time.monotonic()+timeout
    while time.monotonic()<until:
        try:
            views,_=parse_profile(path);cells=views[1]['screens'][screen]
            if same_placement(cells,expected):return cells
        except (OSError,ValueError,KeyError):pass
        time.sleep(.10)
    raise AssertionError(f'working profile screen {screen} did not restore exact named View placement')


def catalog_workspace(s):
    if s.active_screen<5:return workspace(s)
    _,_,w,h=s.geometry();aw=min(w,h*1266//789)
    return 1,1,aw*1083//1266-2,h-2


def free_point(s,cells):
    x,y,w,h=catalog_workspace(s);rects=[]
    for _,_,_,(rx,ry,rw,rh),_ in cells:
        rects.append((x+rx*w-6,y+ry*h-6,x+(rx+rw)*w+6,y+(ry+rh)*h+6))
    candidates=[(x+w//2,y+h//2),(x+w//3,y+9*h//10),(x+w//2,y+9*h//10)]
    candidates.extend((a,b) for b in range(y+h-15,y+12,-14)for a in range(x+14,x+w-12,16))
    for a,b in candidates:
        if x+8<=a<x+w-8 and y+8<=b<y+h-8 and all(not (l<=a<r and t<=b<bot) for l,t,r,bot in rects):return a,b
    return None


def clear_current(s,screen,cells):
    point=free_point(s,cells)
    if point is None:
        # A local user-arranged batch can genuinely fill the workspace.
        # Use the normal Window command to free one cell, then the actual
        # Create Basic Window Clear Screen control; no geometry/test hook.
        assert cells
        s.cmd(f'Window {cells[0][0]+1} Empty');cells=working(s,screen,len(cells)-1)
        point=free_point(s,cells)
    assert point is not None,'No actual uncovered workspace for scoped Clear Screen'
    s.click_wait(*point,'basic-window: opened');s.basic_clear('basic-window: cleared active screen=');working(s,screen,0)


def prove(cells,batch):
    assert len(cells)==len(batch),(cells,batch)
    for i,((cell,kind,pool,rect,raw),item) in enumerate(zip(cells,batch)):
        tab,index,name,code,expected_kind,expected_pool,_,_=item
        assert cell==i and kind==expected_kind and (expected_pool is None or pool==expected_pool), (name,cells[i])
        assert raw in (0,code),(name,raw,code)
        x,y,w,h=rect;assert w>0 and h>0 and x>=0 and y>=0 and x+w<=1.00001 and y+h<=1.00001,(name,rect)
        assert kind!=15,(name,'UnsupportedImported')
    return [c[:3] for c in cells]


def catalog_items():
    items=[(tab,index,name,code if isinstance(code,int) else fourcc(code),kind,pool,gate,limit) for tab,entries in enumerate(CATALOG) for index,(name,code,kind,pool,gate,limit) in enumerate(entries)]
    assert len(items)==67 and len({i[3] for i in items})==67
    return items


def run(s,session,root,shard,shards):
    full=catalog_items();items=full[len(full)*shard//shards:len(full)*(shard+1)//shards]
    assert items
    s.wait_log('fixture-library: 1 profile(s) added')
    mark=len(s.logs());s.type('Patch Fixture 1 At Universe 1 Address 1 Type "XML:SYNTHETIC');s.key('bar',shift=True);s.type('CATALOG');s.key('bar',shift=True);s.type('SAFE"');s.key('Return');s.wait_log('Patched fixture 1',mark)
    s.cmd('Fixture 1')
    views_path=session/'config/gma2port/views-v1.txt';ledger=[];batches=[];cursor=0;number=0
    # Four small groups per batch leave a visible workspace gutter. If the
    # actual persisted geometry fills it sooner, finish the batch there.
    hosts=3 if shards>1 else 5
    while cursor<len(items):
        screen=2+number%hosts;rail=number//hosts+1;assert rail<=10
        s.screen(screen)
        # Clean no-args startup deliberately writes no working override;
        # once the first real edit has persisted, every arrangement is read
        # back from actual v9 profile data, including scoped empty screens.
        old=[] if number==0 and not (session/'config/gma2port/working-v1.txt').exists() else working(s,screen,0)
        batch=[]
        while cursor<len(items) and len(batch)<4:
            point=free_point(s,old)
            if point is None:break
            item=items[cursor];tab,index,name,*_=item
            s.click_wait(*point,'basic-window: opened');s.basic_tab(tab);s.basic_item(index,f'basic-window: created cell={len(batch)+1} type={name}')
            batch.append(item);cursor+=1;old=working(s,screen,len(batch));prove(old,batch)
        assert batch,'No real free workspace for batch'
        title=f'Catalog {number+1}';s.grab(f'batch-{number+1:02}-created')
        save_view(s,screen,rail,title)
        until=time.monotonic()+10
        while time.monotonic()<until:
            try:
                views,buttons=parse_profile(views_path);viewid=buttons[screen,rail];saved=views[viewid]
                if saved['name']==title:break
            except (OSError,KeyError,ValueError):pass
            time.sleep(.1)
        else: raise AssertionError('named View not saved')
        expected=saved['screens'][screen];prove(expected,batch)
        clear_current(s,screen,old)
        s.numbered_view(rail,f'view-button: recalled screen={screen} slot={rail}');recalled=recalled_placement(s,screen,expected);prove(recalled,batch)
        s.grab(f'batch-{number+1:02}-recalled')
        for tab,index,name,code,kind,pool,gate,limit in batch:
            ledger.append({'native_id':f'{code:08X}','tab':tab,'item':index,'manual_route':name,'window_type':kind,'pool_kind':pool,'create':True,'named_view_recall':True,'view':title,'screen':screen,'button':rail,'separate_action_evidence':gate,'limitations':limit})
        batches.append((screen,rail,title,batch));clear_current(s,screen,recalled)
        number+=1
    assert len(ledger)==len(items) and len({x['native_id'] for x in ledger})==len(items)
    s.screen(1);s.cmd('Save catalog.show');s.wait_log('working-layout: save ok=1')
    before_restart=re.findall(r'^tick: .*?frames=(\d+)',s.logs(),re.M);assert before_restart and set(before_restart)=={'0'}
    s.restart();s.wait_log('working-layout: restored six screens');s.cmd('Load catalog.show')
    # Named own shows have a separate actual profile, never the anonymous
    # arrangement. Verify every disk-loaded arrangement from that scope.
    scope=scoped_catalog_profile(session);views,buttons=parse_profile(scope/'views-v1.txt')
    for screen,rail,title,batch in batches:
        v=views[buttons[screen,rail]];assert v['name']==title;prove(v['screens'][screen],batch)
    for screen,rail,title,batch in batches[-3:]:
        s.screen(screen);s.numbered_view(rail,f'view-button: recalled screen={screen} slot={rail}')
        prove(recalled_placement(s,screen,views[buttons[screen,rail]]['screens'][screen],scope/'working-v1.txt'),batch)
    counts=re.findall(r'^tick: .*?frames=(\d+)',s.logs(),re.M);assert counts and set(counts)=={'0'}
    (root/'catalog-ledger.json').write_text(json.dumps(ledger,indent=2)+'\n')
    return {'native_catalog_ids':len(items),'actual_manual_create':len(items),'actual_named_view_recall':len(items),'batches':number,'disk_typed_arrangements':len(items),'shard':shard,'shards':shards,'no_physical_output':True,'action_parity':'separate subsystem evidence; not claimed by this creation/recall test'}


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=532);p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path);p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true');p.add_argument('--expected-sha');p.add_argument('--shard',type=int,default=0);p.add_argument('--shards',type=int,default=1);a=p.parse_args()
    assert 1<=a.shards<=67 and 0<=a.shard<a.shards
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False);package=root/'package';(package/'bin').mkdir(parents=True);(package/'fixtures').mkdir();elf=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),elf)
    digest=hashlib.sha256(elf.read_bytes()).hexdigest()
    if a.expected_sha:assert digest==a.expected_sha,(digest,a.expected_sha)
    # Actual declared fixture schedule makes all stock preset headings meaningful.
    fields=[('DIM','DIMMER','DIMMER',1),('PAN','POSITION','POSITION',2),('GOBO1','GOBO1','GOBO',3),('COLORRGB1','MIXCOLOR','COLOR',4),('ZOOM','BEAM','BEAM',5),('FOCUS','FOCUS','FOCUS',6),('RESET','CONTROL','CONTROL',7),('SHAPER1','SHAPERS','SHAPERS',8),('VIDEO1','VIDEO','VIDEO',9)]
    xml=''.join(f'<ChannelType attribute="{attr}" feature="{feature}" preset="{preset}" coarse="{coarse}"/>' for attr,feature,preset,coarse in fields)
    (package/'fixtures/catalog.xml').write_text('<MA><FixtureType name="Catalog" mode="Safe"><manufacturer>Synthetic</manufacturer><Modules><Module index="0">'+xml+'</Module></Modules><Instances><Instance index="0" module_index="0"/></Instances></FixtureType></MA>')
    session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index('--chdir')+1]='/root'
    s=Desk(elf,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    try:
        result=run(s,session,root,a.shard,a.shards);result['sha256']=digest;(root/'result.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)
    finally:s.close()


if __name__=='__main__':main()

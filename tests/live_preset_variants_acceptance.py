"""Per-ID actual X11 PRE00..PRE09/PREff store/recall on a declared synthetic fixture.

Uses the same explicitly declared nine feature/channel attributes as catalog
acceptance. Every static pool and Dynamic are actually created by the Basic
Window menu, held Store explicitly selects Selective scope, and actual pool
recall writes existing programmer values/links. A numeric declared channel is
not a claim about a real fixture's Gobo/Control/Video physical behavior.
"""
import argparse,hashlib,json,re,shlex,shutil,time
from pathlib import Path
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command,arch_server_command
from live_layout_acceptance import make_window,first_frame,pool_point
from live_selection_pool_acceptance import parse_saved

FIELDS=[('DIM','DIMMER','DIMMER',1,11),('PAN','POSITION','POSITION',2,22),
        ('GOBO1','GOBO1','GOBO',3,33),('COLORRGB1','MIXCOLOR','COLOR',4,44),
        ('ZOOM','BEAM','BEAM',5,55),('FOCUS','FOCUS','FOCUS',6,66),
        ('RESET','CONTROL','CONTROL',7,77),('SHAPER1','SHAPERS','SHAPERS',8,88),
        ('VIDEO1','VIDEO','VIDEO',9,99)]
NAMES=['Preset All','Preset Dimmer','Preset Position','Preset Gobo','Preset Color','Preset Beam','Preset Focus','Preset Control','Preset Shapers','Preset Video']

def parse_presets(path):
    out={};key=None
    for line in path.read_text().splitlines():
        row=shlex.split(line)
        if not row:continue
        if row[0]=='preset':key=row[1];out[key]={'v':{},'a':{},'scope':None}
        elif key is not None and row[0]=='pscope':out[key]['scope']=row[1]
        elif key is not None and row[0]=='pv':out[key]['v'][int(row[1])]=float(row[2])
        elif key is not None and row[0]=='pa':out[key]['a'][(int(row[1]),row[2].lower())]=float(row[3])
        else:key=None
    return out

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--display-number',type=int,default=534);p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path);p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true');p.add_argument('--expected-sha');a=p.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/'package';(package/'bin').mkdir(parents=True);(package/'fixtures').mkdir();(package/'shows').mkdir()
    elf=package/'bin/gma2-port';shutil.copy2(a.binary.resolve(),elf);digest=hashlib.sha256(elf.read_bytes()).hexdigest()
    if a.expected_sha:assert digest==a.expected_sha
    channels=''.join(f'<ChannelType attribute="{attr}" feature="{feature}" preset="{preset}" coarse="{coarse}"/>' for attr,feature,preset,coarse,_ in FIELDS)
    (package/'fixtures/catalog.xml').write_text('<MA><FixtureType name="Catalog" mode="Safe"><manufacturer>Synthetic</manufacturer><Modules><Module index="0">'+channels+'</Module></Modules><Instances><Instance index="0" module_index="0"/></Instances></FixtureType></MA>')
    session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index('--chdir')+1]='/root'
    s=Desk(elf,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    ledger=[];created=False;cue=0;expected_presets={};expected_cues={};supported={}
    def command(text,expect=None,host=1):
        s.screen(host);start=len(s.logs());s.type(text);s.wait_log('cmd="'+text+'"',start,timeout=90)
        s.key('Return',wait=.2);s.wait_log('cmd: "'+text+'" -> ok=',start,timeout=90)
        matched=re.findall(r'(?m)^cmd: "'+re.escape(text)+r'" -> ok=([01])(?: (.*))?$',s.logs()[start:]);assert matched,text
        ok,message=matched[-1];ok=ok=='1'
        if expect is not None:assert ok==expect,(text,message)
        return ok,message
    def level(attr,value):return command('At '+(str(value) if attr=='DIM' else f'{attr} {value}'))
    def create(index,name):
        nonlocal created
        if created:command('Window 1 Empty',True,2)
        make_window(s,2,2,index,name);created=True
    def scope_store(slot):
        s.screen(2);s.wing(True);mark=len(s.logs());s.motion(*s.overlay_point('Store'))
        s.x.XSync(s.d,0);s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XSync(s.d,0);time.sleep(.85)
        s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XSync(s.d,0);s.wait_log('preset-scope: store options opened',mark)
        _,_,w,h=s.geometry();aw=min(w,h*1877//1111);hostw=aw*1778//1877;boxw=min(400,hostw-16);boxh=min(140,h-16)
        x=(hostw-boxw)//2+8+(boxw-24)//4;y=(h-boxh)//2+48+21
        s.click_wait(x,y,'preset-scope: selected selective');s.wing(False)
        start=len(s.logs());s.click(*pool_point(first_frame(s),slot));s.wait_log('pool-click: row ',start,timeout=45)
        # The actual click response is rendered asynchronously. Wait for the
        # true success/refusal record, not elapsed sleep or any backend hook.
        deadline=time.monotonic()+60
        while time.monotonic()<deadline:
            log=s.logs()[start:]
            match=re.search(r'Stored Selective Preset (\d+\.\d+) \((\d+) values\)',log)
            if match:return match[1],int(match[2])
            if 'No eligible active values for this preset type' in log:return None,0
            if s.app.poll() is not None:raise AssertionError('desk exited during actual preset Store')
            time.sleep(.1)
        raise AssertionError('No actual preset Store result: '+s.logs()[start:][-1000:])
    def values_for(typ):
        if typ==0:return {1:float(supported['DIM'])} if 'DIM' in supported else {},{(1,k.lower()):float(v) for k,v in supported.items() if k!='DIM'}
        attr=FIELDS[typ-1][0]
        return ({1:float(supported[attr])},{}) if attr=='DIM' and attr in supported else ({},{(1,attr.lower()):float(supported[attr])}) if attr in supported else ({},{})
    def prove_variant(typ,slot,window,raw):
        nonlocal cue
        address=f'{typ}.{slot}';v,attrs=values_for(typ);count=len(v)+len(attrs);result,n=scope_store(slot)
        if count==0:
            assert result is None and n==0,(window,address,result,n)
            ledger.append({'native_id':raw,'window':window,'typed_address':address,'status':'unverified_no_supported_declared_active_attribute','store_refused':True});s.screen(2);s.key('Escape');return
        assert (result,n)==(address,count),(window,address,result,n)
        expected_presets[address]={'v':v,'a':attrs,'scope':'selective'}
        # Deliberately change the authored parameter(s) before recall. All
        # recalls must restore through the actual clicked typed pool identity.
        if typ==0:
            for k,orig in supported.items():assert level(k,101-orig)[0]
        else:
            attr=FIELDS[typ-1][0];assert level(attr,101-supported[attr])[0]
        s.screen(2);s.click_wait(*pool_point(first_frame(s),slot),f'Applied {address} scoped preset ({count} values)')
        cue+=1;command(f'Store Sequence 1 Cue {cue}',True);expected_cues[cue]=(typ,slot,v,attrs)
        ledger.append({'native_id':raw,'window':window,'typed_address':address,'status':'verified_actual_create_store_recall','selective_parameter_count':count,'cue':cue})
    def feature(tab,label):
        s.screen(2);_,_,w,h=s.geometry();aw=min(w,h*1877//1111);ww=aw*1622//1877
        x=round((305+132*tab+65)*ww/1622);y=round((866+36)*h/1111)
        s.click_wait(x,y,f'workspace: attribute tab {tab} ({label})')
    try:
        s.wait_log('fixture-library: 1 profile(s) added')
        mark=len(s.logs());s.type('Patch Fixture 1 At Universe 1 Address 1 Type "XML:SYNTHETIC');s.key('bar',shift=True);s.type('CATALOG');s.key('bar',shift=True);s.type('SAFE"');s.key('Return');s.wait_log('Patched fixture 1',mark,timeout=90)
        command('Fixture 1',True)
        refusals={}
        for attr,_,__,___,v in FIELDS:
            ok,msg=level(attr,v)
            if ok:supported[attr]=v
            else:refusals[attr]=msg
        assert supported,'No actual declared fixture attributes accepted'
        # Each actual static category stores from the exact complete programmer,
        # proving Selective filters other categories rather than storing All.
        for typ,name in enumerate(NAMES):
            create(typ+1,name);prove_variant(typ,1,name,f'0x505245{typ:02x}')
        create(0,'Preset Dynamic');feature(3,'Color');prove_variant(4,2,'Preset Dynamic (Color)','0x505245ff')
        feature(1,'Position');prove_variant(2,2,'Preset Dynamic (Position)','0x505245ff')
        # Same dynamic window switches category on a genuine feature tab;
        # never conflate its PREff identity with static All/PRE00 storage.
        if 'COLORRGB1' in supported:
            feature(3,'Color');s.screen(2);s.click_wait(*pool_point(first_frame(s),2),'Applied 4.2 scoped preset (1 values)')
        path=session/'preset-variants.show';command('Save '+('/root/preset-variants.show' if a.arch_root else str(path)),True)
        assert parse_presets(path)==expected_presets,(parse_presets(path),expected_presets)
        data=parse_saved(path);basev,basea=values_for(0)
        assert set(data['cues'])=={(1,n) for n in expected_cues}
        for n,(typ,slot,v,attrs) in expected_cues.items():
            actual=data['cues'][(1,n)];assert actual['v']==basev and actual['a']==basea,(n,actual,basev,basea)
            key=100000+typ*1000+slot
            for fx in v:assert actual['prefv'][fx]==(key,fx),(n,actual)
            for fx,attr in attrs:assert actual['prefa'][(fx,attr)]==(key,fx,attr),(n,actual)
        ticks=re.findall(r'(?m)^tick: .*? frames=(\d+)',s.logs());assert ticks and all(int(x)==0 for x in ticks)
        assert hashlib.sha256(elf.read_bytes()).hexdigest()==digest
        result={'binary_sha256':digest,'actual_x11':True,'native_ids_created':11,'native_ids_verified_store_recall':len({r['native_id'] for r in ledger if r['status'].startswith('verified')}),
                'declared_attribute_count':9,'accepted_numeric_attributes':supported,'actual_attribute_refusals':refusals,'exact_own_presets':len(expected_presets),'exact_cues_and_links':len(expected_cues),'dynamic_feature_categories':[4,2],
                'physical_attribute_semantics_claimed':False,'output_frames':0,'items':ledger}
        (root/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)
    finally:s.close()

if __name__=='__main__':main()

"""Finish a prior synthetic all-catalog run that reached own-show Load.

The initial gate's anonymous working-profile lookup incorrectly used the
anonymous scope after named Show Load. Preserve and strictly validate its
actual complete create/store/clear/recall/clear traffic, exact typed saved
geometry and zero output. Using a fresh X11 process and a copy of that
synthetic show/profile, independently reload and recall EVERY saved View,
requiring the exact scoped persisted frame geometry. No original evidence
or product files are changed; no test-only injection into the app.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command,arch_server_command
from live_all_window_catalog_acceptance import catalog_items,parse_profile,prove,scoped_catalog_profile,recalled_placement,same_placement


def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()


def validate_prior(prior,sha,shard,shards):
    assert digest(prior/'package/bin/gma2-port')==sha
    session=prior/'session';scope=scoped_catalog_profile(session)
    views,buttons=parse_profile(scope/'views-v1.txt')
    anon,anon_buttons=parse_profile(session/'config/gma2port/views-v1.txt')
    assert views==anon and buttons==anon_buttons
    all_items=catalog_items();items=all_items[len(all_items)*shard//shards:len(all_items)*(shard+1)//shards]
    log=(session/'desk.log').read_text();restart=(session/'desk-restart.log').read_text()
    for observed in (log,restart):
        frames=re.findall(r'^tick: .*?frames=(\d+)',observed,re.M);assert frames and set(frames)=={'0'}
    assert 'cmd: "Save catalog.show" -> ok=1' in log
    assert 'cmd: "Load catalog.show" -> ok=1' in restart and 'view-profile: load ok=1' in restart
    assert (session/'catalog.show').is_file()
    phase='create';cursor=0;batch=[];batches=[];ledger=[];host=None;rail=None;title=None
    for line in log.splitlines():
        if m:=re.fullmatch(r'basic-window: created cell=(\d+) type=(.+)',line):
            assert phase=='create' and cursor<len(items)
            item=items[cursor];assert (int(m[1]),m[2])==(len(batch)+1,item[2]),(line,item)
            batch.append(item);cursor+=1
        elif m:=re.fullmatch(r'view-button: stored screen=(\d+) slot=(\d+) id=(\d+)',line):
            assert phase=='create' and batch
            number=len(batches);host=2+number%3;rail=number//3+1;title=f'Catalog {number+1}'
            assert (int(m[1]),int(m[2]))==(host,rail) and buttons[host,rail]==int(m[3]),line
            saved=views[int(m[3])];assert saved['name']==title and set(saved['screens'])=={host};prove(saved['screens'][host],batch)
            phase='clear-before'
        elif m:=re.fullmatch(r'basic-window: cleared active screen=(\d+)',line):
            assert phase in ('clear-before','clear-after') and int(m[1])==host+2,line
            if phase=='clear-before':phase='recall'
            else:
                for tab,index,name,code,kind,pool,gate,limit in batch:
                    ledger.append({'native_id':f'{code:08X}','tab':tab,'item':index,'manual_route':name,'window_type':kind,'pool_kind':pool,'create':True,'named_view_recall':True,'view':title,'screen':host,'button':rail,'separate_action_evidence':gate,'limitations':limit})
                b=len(batches)+1
                for suffix in ('created','recalled'):
                    capture=session/f'batch-{b:02}-{suffix}.png';assert capture.is_file() and capture.stat().st_size>1000,capture
                batches.append((host,rail,title,batch));batch=[];phase='create'
        elif m:=re.fullmatch(r'view-button: recalled screen=(\d+) slot=(\d+)',line):
            assert phase=='recall' and (int(m[1]),int(m[2]))==(host,rail),line;phase='clear-after'
    assert phase=='create' and not batch and cursor==len(items)==len(ledger)
    assert len(views)==len(batches) and len(buttons)==len(batches)
    prior_files=[session/'desk.log',session/'desk-restart.log',session/'catalog.show',scope/'views-v1.txt',scope/'working-v1.txt',session/'config/gma2port/views-v1.txt',session/'config/gma2port/working-v1.txt',prior/'package/bin/gma2-port']
    return session,batches,ledger,views,buttons,{path:digest(path) for path in prior_files}


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('binary',type=Path);p.add_argument('xvfb',type=Path);p.add_argument('output',type=Path);p.add_argument('prior',type=Path);p.add_argument('--display-number',type=int,required=True);p.add_argument('--tcp-loopback',action='store_true');p.add_argument('--arch-root',type=Path);p.add_argument('--arch-x11',type=Path);p.add_argument('--arch-native-server',action='store_true');p.add_argument('--expected-sha',required=True);p.add_argument('--shard',type=int,required=True);p.add_argument('--shards',type=int,required=True);a=p.parse_args()
    assert 1<=a.shards<=67 and 0<=a.shard<a.shards and digest(a.binary.resolve())==a.expected_sha
    prior=a.prior.resolve();previous,batches,ledger,expected,expected_buttons,hashes=validate_prior(prior,a.expected_sha,a.shard,a.shards)
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False);package=root/'package';shutil.copytree(prior/'package',package)
    elf=package/'bin/gma2-port';assert digest(elf)==a.expected_sha
    session=root/'session';app=launch_command(package,session,a);server=arch_server_command(session,a)
    if a.arch_root:app[app.index('--chdir')+1]='/root'
    s=Desk(elf,a.xvfb,session,number=a.display_number,tcp_loopback=a.tcp_loopback,launch_argv=app,launch_cwd=session,xvfb_argv=server,xvfb_auth='/root/auth' if server else None,env_overrides={'HOME':str(session),'XDG_DATA_HOME':str(session/'data')})
    try:
        shutil.copytree(previous/'config/gma2port',session/'config/gma2port',dirs_exist_ok=True)
        shutil.copy2(previous/'catalog.show',session/'catalog.show')
        s.restart();s.wait_log('working-layout: restored six screens');s.cmd('Load catalog.show')
        scope=scoped_catalog_profile(session);views,buttons=parse_profile(scope/'views-v1.txt')
        assert views==expected and buttons==expected_buttons
        for number,(screen,rail,title,batch) in enumerate(batches,1):
            s.screen(screen);s.numbered_view(rail,f'view-button: recalled screen={screen} slot={rail}')
            saved=views[buttons[screen,rail]];assert saved['name']==title
            cells=recalled_placement(s,screen,saved['screens'][screen],scope/'working-v1.txt');prove(cells,batch)
            s.grab(f'reloaded-batch-{number:02}')
        frames=re.findall(r'^tick: .*?frames=(\d+)',s.logs(),re.M);assert frames and set(frames)=={'0'}
        assert all(digest(path)==sha for path,sha in hashes.items()),'prior synthetic evidence changed'
        result={'native_catalog_ids':len(ledger),'actual_manual_create':len(ledger),'actual_named_view_recall':len(ledger),'disk_typed_arrangements':len(ledger),'batches':len(batches),'shard':a.shard,'shards':a.shards,'no_physical_output':True,'sha256':a.expected_sha,'reloaded_all_batch_geometry':True,'initial_actual_gui_log_sha256':hashes[previous/'desk.log'],'action_parity':'separate subsystem evidence; not claimed by this creation/recall test'}
        (root/'catalog-ledger.json').write_text(json.dumps(ledger,indent=2)+'\n');(root/'result.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)
    finally:s.close()


if __name__=='__main__':main()

"""Native physical executor import, safe real UI selection, sparse pages, own roundtrip.

Only generated records. Exact original-confirmed 3.9.63.11 framing, no original
binary assets or private show data. No Go, fader/master changes, or output
flags. Real X11 clicks select the distinct physical domains and do not play.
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
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command
from synthetic_native_view_fixture import append_records, lp, u32

# Six distinct canonical sequence ordinals; source object IDs aren't slot
# numbers. Source sequence pool also contains a real null slot.
TARGET_IDS={i:0x10000003+(i-1)*0x10000 for i in range(1,7)}
PAGES=293
ASSIGNMENTS={(1,1):1,(1,30):2,(1,101):3,(1,130):4,(1,201):5,(1,220):6,
             (3,1):2,(289,220):4}
UNASSIGNED={(1,106):(0,0xffffffff)}
UNRESOLVED={(1,208):(81,TARGET_IDS[1])}
PAGE_NAMES={1:"Synthetic first",3:"Synthetic sparse third",289:"Synthetic high page"}

def build(path):
    data=bytearray(b"MA DATA\0"+u32(0x03093f0b))
    sequences=[]
    for n in range(1,7):
        head=bytearray(48)
        struct.pack_into("<I",head,0,TARGET_IDS[n])
        name=lp("Synthetic sequence "+str(n))
        tail=bytes(28)+u32(0xffffffff,0,0)
        # One independently shaped native cue part. No levels, no playback.
        part=bytes(32)+lp("")+bytes(160)
        cue=(95,bytes(116),[(96,part,None)])
        if n==3:sequences.append(None)
        sequences.append((93,head+name+tail,[cue]))
    append_records(data,91,bytes(24),[(92,bytes(32),sequences)])
    pages=[None]*PAGES
    for p,name in PAGE_NAMES.items():
        records=[None]*220
        def slot(number,cls,reference):
            payload=bytearray(657 if number%2 else 789)
            struct.pack_into("<II",payload,32,cls,reference)
            records[number-1]=(105,payload,None)
        for (page,number),seq in ASSIGNMENTS.items():
            if page==p:slot(number,93,TARGET_IDS[seq])
        for (page,number),(cls,ref) in {**UNASSIGNED,**UNRESOLVED}.items():
            if page==p:slot(number,cls,ref)
        page_head=bytearray(32)
        struct.pack_into("<I",page_head,24,0xb6700951)
        pages[p-1]=(104,page_head+lp(name)+bytes(12),records)
    append_records(data,101,bytes(24),[None,(103,bytes(32),pages)])
    path.write_bytes(gzip.compress(data,mtime=0))

def absolute(page,number):return (page-1)*220+number

def title_point(number):
    # Independently measured safe interior title points at client1280x800.
    # Numbered screen 4 is low bank, screen3 high; Command X-keys 201..220.
    if number in (1,101):return (4,34,610 if number==1 else 728)
    if number in (30,130):return (3,1065,610 if number==30 else 728)
    if number==201:return (1,31,568)
    if number==220:return (1,719,648)
    # Button 106 is second five-column block on Screen4.
    if number==106:return (4,405,728)
    if number==208:return (1,575,568)
    raise ValueError(number)

def choose(desk,page,number,expected):
    n,x,y=title_point(number)
    desk.screen(n);xid=desk.win
    if n==1:desk.click_wait(843,91,"console: Select -> line='Select ")
    else:
        desk.wing(True)
        desk.overlay_key("Select","console: Select -> line='Select ")
        desk.wing(False)
    start=len(desk.logs())
    desk.click_wait(x,y,f"workspace: select executor {absolute(page,number)} (no Go)")
    segment=desk.logs()[start:]
    assert f"workspace: console selected sequence {expected}\n" in segment,segment[-1500:]
    assert desk.windows()[n]==xid and desk.app.poll() is None

def read_save(path):
    text=path.read_text()
    assert "executor-addressing native-physical-v1\n" in text
    assert "executor-native-pages 289\n" in text
    pages={}
    entries={}
    for line in text.splitlines():
        if line.startswith("executor-native-page "):
            _,p,name=shlex.split(line);pages[int(p)]=name
        elif line.startswith("executor "):
            fields=shlex.split(line);number=int(fields[1])
            entries[number]={k:int(v) for k,v in (kv.split("=",1) for kv in fields[3:] if "=" in kv)
                             if k in {"seq","native-record","native-occupied","native-class","native-id","native-controls"}}
    assert pages==PAGE_NAMES,pages
    expected={}
    for address,seq in ASSIGNMENTS.items():
        expected[absolute(*address)]={"seq":seq,"native-record":1,"native-occupied":1,"native-class":93,
                                     "native-id":TARGET_IDS[seq],"native-controls":0}
    for addresses,occupied in [(UNASSIGNED,0),(UNRESOLVED,1)]:
        for address,(cls,target) in addresses.items():
            expected[absolute(*address)]={"seq":0,"native-record":1,"native-occupied":occupied,
                                         "native-class":cls,"native-id":target,"native-controls":0}
    assert entries==expected,(entries,expected)
    return entries

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary",type=Path);parser.add_argument("xvfb",type=Path);parser.add_argument("output",type=Path)
    parser.add_argument("--display-number",type=int,default=484)
    parser.add_argument("--tcp-loopback",action="store_true");parser.add_argument("--arch-root",type=Path)
    parser.add_argument("--arch-native-server",action="store_true");parser.add_argument("--arch-x11",type=Path)
    a=parser.parse_args()
    root=a.output.resolve();root.mkdir(mode=0o700,parents=True,exist_ok=False)
    package=root/"package";(package/"bin").mkdir(parents=True)
    (package/"shows").mkdir()
    binary=package/"bin/gma2-port";shutil.copy2(a.binary,binary)
    native=package/"shows/native-executors.show.gz";build(native)
    original=hashlib.sha256(native.read_bytes()).digest();elf=hashlib.sha256(binary.read_bytes()).digest()
    readable="/opt/shows/native-executors.show.gz" if a.arch_root else str(native)
    session=root/"session"; app=launch_command(package,session,a);server=arch_server_command(session,a)
    save_path=session/"native-roundtrip.show";save_client="/root/native-roundtrip.show" if a.arch_root else str(save_path)
    second=session/"native-reopened.show";second_client="/root/native-reopened.show" if a.arch_root else str(second)
    desk=Desk(binary,a.xvfb,session,number=a.display_number,
        tcp_loopback=a.tcp_loopback,launch_argv=app+["--open",readable],launch_cwd=session,
        xvfb_argv=server,xvfb_auth="/root/auth" if server else None,
        env_overrides={"HOME":str(session),"XDG_DATA_HOME":str(session/"data")})
    try:
        desk.wait_log("native-executors: state=2 imported=8 unresolved=1 addressing=physical declared_pages=293 present_pages=3 unassigned_records=1 omitted=0")
        for (page,n),seq in ASSIGNMENTS.items():
            desk.screen(1);desk.cmd(f"Page {page}")
            choose(desk,page,n,seq)
        # Distinguish an explicit unassigned target and unknown occupied target;
        # selection is safe, does not claim either is a sequence.
        for page,n in [*UNASSIGNED,*UNRESOLVED]:
            desk.screen(1);desk.cmd(f"Page {page}")
            choose(desk,page,n,0)
        desk.screen(1);desk.cmd("Page 2")
        desk.screen(4);desk.wing(True);desk.overlay_key("Select","console: Select -> line='Select ");desk.wing(False)
        mark=len(desk.logs());desk.click(34,610)
        desk.wait_log("Executor namespace/position not available in this show",mark)
        assert "workspace: select executor" not in desk.logs()[mark:]
        # Escape is genuine programmer Clear, not command-line cancellation.
        # Remove the still-pending Select text using actual keyboard BackSpace.
        desk.screen(1)
        mark=len(desk.logs())
        for _ in "Select ":desk.key("BackSpace")
        desk.wait_log('cmd=""',mark)
        desk.cmd("Page 1");desk.cmd("Save "+save_client)
        before=read_save(save_path)
        desk.cmd("Load "+save_client)
        desk.cmd("Page 289");choose(desk,289,220,4)
        desk.screen(1);desk.cmd("Page 1");choose(desk,1,1,1);choose(desk,1,101,3);choose(desk,1,201,5)
        desk.screen(1);desk.cmd("Save "+second_client)
        assert read_save(second)==before
        ticks=re.findall(r"(?m)^tick: .*? frames=(\d+)",desk.logs())
        assert ticks and all(int(v)==0 for v in ticks)
        assert hashlib.sha256(native.read_bytes()).digest()==original
        assert hashlib.sha256(binary.read_bytes()).digest()==elf
        assert "-> ok=1 Go cue " not in desk.logs()
        print("PASS: native physical independent 1/30/101/130/201/220, sparse named page3/high289, unresolved/unassigned targets, no alias/null-page refusal, actual own Save/Load roundtrip; output frames=0")
        (root/"result.json").write_text(json.dumps({"result":"PASS","native_assignments":8,"present_pages":3,
            "verified_high_page":289,"unassigned":1,"unresolved":1,"synthetic_source_unchanged":True,
            "output_frames":0},sort_keys=True)+"\n")
    finally:desk.close()

if __name__=="__main__":main()

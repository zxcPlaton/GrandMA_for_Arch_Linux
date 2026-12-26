"""Generated native Layout Pool/Layout View fixture and offscreen gate.

No raw original/vendor/user show content. Only controlled 3.9.63.11 framing
and independently known constants. Source class47 raw allocation is used
solely to exercise the port's canonical internal fixture-key mapping; it
does not establish an original physical DMX patch.
"""
import gzip
import hashlib
from pathlib import Path
import shlex
import struct
import subprocess
import sys
import tempfile

from synthetic_native_view_fixture import append_records, lp, u32, widget, view, collection, button


def fixture(label,display_id,raw_ref,raw_allocation,footprint):
    body=bytearray(bytes(24)+lp(label)+bytes(60))
    tail=28+len(label.encode('ascii'))
    struct.pack_into('<III',body,tail,0x30,display_id,display_id)
    struct.pack_into('<I',body,tail+36,raw_ref)
    sub=bytearray(204)
    struct.pack_into('<III',sub,28,0x90,raw_ref,0xffffffff)
    channels=[]
    for i in range(footprint):
        ch=bytearray(68)
        struct.pack_into('<I',ch,28,raw_allocation+i)
        channels.append((47,ch,None))
    return (45,body,[(46,sub,channels)])


def layout(name,refs,items,unknown_shapes=False):
    data=bytearray(84+76*len(items)+8)
    struct.pack_into('<IIIffffIIIIII',data,32,36,1,0xff000000,1.,1.,.5,.5,1,2,int(unknown_shapes),0,0,len(items))
    for i,(ref,x,y,w,h) in enumerate(items):
        at=84+i*76
        struct.pack_into('<IIffff',data,at,48,145555712,x,y,w,h)
        # Controlled fixture discriminator, independent source identity,
        # variable style flags are deliberately not interpreted.
        struct.pack_into('<III',data,at+64,8,ref,7 if i==0 else 32767)
    styles=[(289,bytes(84),None),(289,bytes(84),None)]
    group=bytes(48)+lp(name)+u32(len(refs),*refs,0,0)
    return 75,group,[(236,data,styles)]


def layout_widget(display,x,y,rows,cols,target=0xffffffff):
    """Independent synthetic widget with the actually controlled class237
    Selected vs fixed Layout1 field pattern; sibling bodies opaque.
    Short/other variants intentionally use widget() to exercise unknown."""
    kind,base,_=widget('LAYO',display,x,y,rows,cols)
    body=bytes(base)+bytes(28)  # counted child block begins at +92
    measured=bytes(24)+u32(24,63536,0,target,191,2,0,0,0)
    return kind,body,[(237,measured,None),(61,bytes(116),None),(256,bytes(28),None)]

def build(path: Path):
    data=bytearray(b'MA DATA\0'+u32(0x03093f0b))
    # Synthetic order intentionally differs from canonical allocation order:
    # raw ref4/user1 -> canonical fixture2 (raw range16);
    # raw ref3/user2 -> canonical fixture1 (raw range11..15).
    append_records(data,*fixture('Synthetic A',1,4,16,1))
    append_records(data,*fixture('Synthetic B',2,3,11,5))
    # Minimal native cue structure keeps native Load entrypoints exercisable.
    cue=bytearray(84)
    struct.pack_into('<I',cue,64,0x2001)
    struct.pack_into('<I',cue,76,0)
    struct.pack_into('<f',cue,80,40.)
    append_records(data,93,b'',[(95,cue,None)])
    slots=[
        layout('Native pair',[4,3],[(4,0.,0.,1.,1.),(3,1.,0.,1.,1.)]),
        None,
        layout('Native sparse',[4],[(4,2.,-3.,1.5,2.)]),
        layout('Unknown shapes',[4],[(4,0.,0.,1.,1.)],True),
    ]
    append_records(data,299,bytes(24),[(235,bytes(24),slots)])
    # Actual native profile that projects both measured widget type codes
    # onto independent hosts and stores their corresponding View buttons.
    pool=widget('LAYP',1,0,0,8,16)
    lay=layout_widget(2,0,0,8,16)
    working=[None,view('Working layout pool',1,[pool]),view('Working layout view',2,[lay])]
    stored=[view('Native layout pool',1,[pool]),None,view('Native layout view',2,[lay]),view('Unknown native link',2,[widget('LAYO',2,0,0,8,16)])]
    buttons=[None]*12
    buttons[0]=button(0);buttons[10]=button(2);buttons[11]=button(3)
    page=(136,bytes(24)+lp('Native layout page')+bytes(8),buttons)
    children=[None]*27
    children[4]=collection(126,working);children[5]=collection(126,stored);children[9]=collection(135,[page])
    profile=(117,bytes(24)+lp('Synthetic layout profile')+bytes(16),children)
    append_records(data,116,bytes(28),[profile])
    path.write_bytes(gzip.compress(data,mtime=0))


def layout_records(path):
    selected=None;objects={};items={}
    for line in path.read_text().splitlines():
        p=shlex.split(line)
        if not p:continue
        if p[0]=='layout-pool':selected=tuple(map(int,p[1:]))
        if p[0]=='layout-object':objects[int(p[1])]=(p[2],int(p[10]),int(p[11]),int(p[13]))
        if p[0]=='layout-element':
            items.setdefault(int(p[1]),[]).append((int(p[3]),int(p[4]),int(p[5]),*map(float,p[6:10])))
    return selected,objects,items


def main():
    offscreen=Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);source=root/'native-layout.show.gz'
        build(source)
        before=hashlib.sha256(source.read_bytes()).digest()
        saved=root/'layout-own.show';reopened=root/'layout-reopened.show';png=root/'render.png'
        def run(src,commands):
            return subprocess.run([str(offscreen),str(png),str(src),'',*commands,'submit'],check=True,capture_output=True,text=True).stdout
        log=run(source,['Window 1 Layout Pool','Window 2 Layout View','Layout 1','Layout 2','Delete Layout 1',f'Save {saved}'])
        assert 'native-layouts: objects=3 complete=1 resolved=3 unresolved=0 unavailable=1' in log,log
        for good in ('Window 1 Layout Pool','Window 2 Layout View','Layout 1',f'Save {saved}'):
            assert f'command={good} ok=1' in log,log
        for refused in ('Layout 2','Delete Layout 1'):
            assert f'command={refused} ok=0' in log,log
        expected=((1,1),{1:('Native pair',1,0,2),3:('Native sparse',1,0,1),4:('Unknown shapes',2,0,0)},
            {1:[(0,2,1,0.,0.,1.,1.),(0,1,2,1.,0.,1.,1.)],3:[(0,2,1,2.,-3.,1.5,2.)]})
        assert layout_records(saved)==expected,layout_records(saved)
        again=run(saved,['Layout 3','Layout 1',f'Save {reopened}'])
        assert 'command=Layout 3 ok=1' in again and 'command=Layout 1 ok=1' in again,again
        assert layout_records(reopened)==expected
        assert hashlib.sha256(source.read_bytes()).digest()==before
        print('Native Layout actual entrypoint: sparse pool, exact fixture geometry/reference, unsupported shape preserved, Own Save/Load PASS')


if __name__=='__main__':main()

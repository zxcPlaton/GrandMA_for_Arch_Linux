"""Independent, deterministic fixture for the measured 3.9 UserProfile subset.

Uses only generated records. No original binary assets and no user show bytes.
This tests the parser/integration against proved field shapes; it is not an
original-runtime export nor independent proof of unknown field semantics.
"""
import gzip
import json
from pathlib import Path
import struct
import sys
from native_patch_entrypoint import build


def u32(*v): return struct.pack('<'+'I'*len(v),*v)
def lp(name):
    n=name.encode('ascii')
    return u32(len(n))+n


def append_records(buf,kind,payload,children=()):
    start=len(buf)
    buf.extend(struct.pack('<IQ',kind,0));buf.extend(payload)
    if children is not None:
        buf.extend(u32(len(children)))
        for c in children:
            if c is None: buf.extend(u32(0))
            else: append_records(buf,*c)
    struct.pack_into('<Q',buf,start+4,len(buf))


def widget(kind,display,x,y,rows,cols):
    # fourcc is the numeric big-endian spelling, serialized LE as u32
    body=bytearray(64)
    struct.pack_into('<IIHBBiiii',body,24,64,int.from_bytes(kind.encode(),'big'),display,1,1,x,y,rows,cols)
    return 128,body,None


def view(name,display,widgets):
    # no bitmap: dimensions fields and remaining opaque bytes zero
    payload=bytes(24)+lp(name)+u32(1<<display)+bytes(26)
    return 127,payload,widgets


def collection(kind,items):return kind,bytes(24),items


def button(view_index):return 137,bytes(24)+u32(127,0xffffffff,view_index,0),None


def write_view_case(output,tag,profile_tree):
    path=output/(tag+'.show.gz');build(path,[366,365]);buf=bytearray(gzip.decompress(path.read_bytes()))
    append_records(buf,*profile_tree)
    path.write_bytes(gzip.compress(buf,mtime=0))


def main():
    output=Path(sys.argv[1]);output.mkdir(parents=True,exist_ok=False)
    manifest={}; profiles=[]
    for tag in ('a','b'):
        # Original physical displays 2/3 are zero-based 1/2 here and each
        # uses the documented 16×8 grid. Arrange different supported types
        # and nontrivial geometry; sparse view and button positions are
        # deliberate, to catch accidental compaction.
        first=widget('STGE' if tag=='a' else 'CHAN',1,0,0,8,16)
        alternate=widget('CHAN' if tag=='a' else 'STGE',1,8,0,8,8)
        third=widget('CHAN' if tag=='a' else 'STGE',2,0,0,8,16)
        working=[None]*8
        working[1]=view(f'{tag} working two',1,[first])
        working[2]=view(f'{tag} working three',2,[third])
        # Profile A explicitly clears screen 4; profile B omits it entirely.
        # Both differ from an imported nonempty display and must not inherit
        # stale local layout. The projection preserves presence separately.
        if tag=='a': working[3]=view('Explicitly empty display',3,[])
        stored=[view(f'{tag} first',1,[first]),None,view(f'{tag} alternate',1,[alternate]),None,view(f'{tag} third',2,[third])]
        v1,v2,v3=(1,4,1) if tag=='a' else (2,5,2)
        buttons=[None]*60
        buttons[v1-1]=button(0);buttons[v2-1]=button(2);buttons[10+v3-1]=button(4)
        if tag=='a':
            # Unsupported type must occupy its real rectangle rather than
            # becoming some supported window or disappearing.
            stored.extend([None,view('Unknown widget',1,[widget('TEST',1,8,0,8,8)]),None,view('Unassigned stage',1,[widget('STGE',1,0,0,8,8)])])
            buttons[7]=button(6)
        page=(136,bytes(24)+lp('Synthetic page')+bytes(8),buttons)
        children=[None]*27
        children[4]=collection(126,working);children[5]=collection(126,stored);children[9]=collection(135,[page])
        profile=(117,bytes(24)+lp('Synthetic profile '+tag)+bytes(16),children)
        profiles.append(profile)
        root=(116,bytes(28),[profile])
        write_view_case(output,tag,root)
        manifest[tag]={'screen2_slot':v1,'screen2_alternate':v2,'screen3_slot':v3}
        if tag=='a':manifest[tag]['unassigned_view']=9
    write_view_case(output,'multi',(116,bytes(28),profiles))
    bad=(117,bytes(24)+lp('Malformed synthetic profile')+bytes(16),[None]*26)
    write_view_case(output,'badprofile',(116,bytes(28),[bad]))
    (output/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')

if __name__=='__main__':main()

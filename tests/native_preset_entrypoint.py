"""Generated native preset pools: real native entrypoint, no user show bytes.

The fixture uses the independently measured class27/30/31 and 62/64/65
positional framing, with explicit null slots and native attribute references.
"""
import gzip
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from synthetic_native_view_fixture import append_records, lp, u32, widget, view, collection, button


def build(path: Path, corrupt_type=False, with_views=False):
    data = bytearray(b"MA DATA\0" + u32(0x03093f0b))
    names = ("ALL", "DIMMER", "POSITION", "GOBO", "COLOR", "BEAM", "FOCUS",
             "CONTROL", "SHAPERS", "VIDEO")
    types = []
    for i, name in enumerate(names):
        t = 3 if corrupt_type and i == 4 else i
        types.append((31, bytes(24)+lp(name)+lp(name.title())+u32(t,t), None))
    append_records(data, 27, bytes(68), [(30, bytes(32), types)])

    # Native channel definitions resolve a channel to its true attribute ID.
    # This fixture has physical dimmer and two color channels, IDs 0/1/2.
    for i, name in enumerate(("DIM", "COLORRGB1", "COLORRGB2")):
        append_records(data, 33, bytes(24)+lp(name)+lp(name)+u32(0x18,70+i), None)
        body = bytearray(120)
        struct.pack_into("<III", body, 24, 0x34, 400+i, 400+i)
        struct.pack_into("<I", body, 80, 70+i)
        append_records(data, 38, body, None)
    channels = []
    for i in range(3):
        body = bytearray(68)
        struct.pack_into("<IIII", body, 24, 0x20,21+i,21+i,400+i)
        channels.append((47,body,None))
    sub = bytearray(68)
    struct.pack_into("<I",sub,32,21)
    # A second empty subfixture prevents the generic patch tree from flattening
    # the native block, as in the existing native_patch_entrypoint.
    append_records(data,45,b"",[(46,sub,channels),(46,bytes(sub),None)])

    def preset(label, value, target=None):
        tail = bytearray(52)
        if target is None:
            struct.pack_into("<f",tail,16,value)
            struct.pack_into("<I",tail,28,0x3fe3fffe)
        else:
            struct.pack_into("<If",tail,28,target,value)
        return (65,bytes(0x30)+lp(label)+tail,None)

    pools = [(64,bytes(24),[]) for _ in names]
    pools[0] = (64,bytes(24),[preset("All first",11)])
    pools[1] = (64,bytes(24),[
        preset("Dim first",25),None,None,None,preset("Dim fifth",75)])
    pools[4] = (64,bytes(24),[
        preset("Color first",33,1),None,None,None,preset("Color fifth",66,2)])
    append_records(data,62,bytes(72),pools)
    if with_views:
        color = widget("PRE"+chr(4),1,0,0,8,16)
        dim = widget("PRE"+chr(1),2,0,0,8,16)
        working = [None,view("Working Color",1,[color]),view("Working Dimmer",2,[dim])]
        stored = [None,None,view("Color native",1,[color]),None,view("Dimmer native",2,[dim])]
        buttons = [None]*13
        buttons[2] = button(2); buttons[12] = button(4)
        page = (136,bytes(24)+lp("Synthetic preset page")+bytes(8),buttons)
        children = [None]*27
        children[4] = collection(126,working)
        children[5] = collection(126,stored)
        children[9] = collection(135,[page])
        profile=(117,bytes(24)+lp("Synthetic typed preset profile")+bytes(16),children)
        append_records(data,116,bytes(28),[profile])
    path.write_bytes(gzip.compress(data,mtime=0))


def assert_cue(text, number, dimmer, dimmer_address):
    """Check the newly stored cue, not any earlier cue or transient programmer."""
    lines=[];found=False;active=False
    for line in text.splitlines():
        if line.startswith("cue "):
            active=line.split()[1:3]==["1",str(number)]
            if active: found=True
        elif active:
            if line.split(" ",1)[0] not in {"v","a","ch","clabel","ccmd","prefv","prefa"}:
                break
            lines.append(line)
    assert found, text
    assert f"v 1 {dimmer}" in lines and "a 1 COLORRGB2 66" in lines, lines
    # Persist the actual preset links as well as their numeric fallback.
    # Packed keys preserve the already established typed address format:
    # 100000 + type*1000 + positive object slot.
    dt,ds=dimmer_address
    assert f"prefv 1 {100000+dt*1000+ds} 0" in lines, lines
    assert 'prefa 1 "COLORRGB2" 104005 1 "COLORRGB2"' in lines, lines


def main():
    offscreen = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        native = root/"sparse-native.show.gz"
        saved = root/"sparse-own.show"
        reopened = root/"sparse-reopen.show"
        png = root/"frame.png"
        build(native)
        original = hashlib.sha256(native.read_bytes()).digest()

        def run(source, commands):
            p = subprocess.run([str(offscreen),str(png),str(source),"",*commands,"submit"],
                               check=True, capture_output=True,text=True)
            return p.stdout

        log = run(native,["Fixture 1","Preset 0.1","Preset 1.5","Preset 4.5",
                          "Preset 1.2","Preset 4.2","Preset 5.1","Store Sequence 1 Cue 1",f"Save {saved}"])
        for good in ("Fixture 1","Preset 0.1","Preset 1.5","Preset 4.5","Store Sequence 1 Cue 1",f"Save {saved}"):
            assert f"command={good} ok=1" in log, log
        for empty in ("Preset 1.2","Preset 4.2","Preset 5.1"):
            assert f"command={empty} ok=0" in log, log
        data = saved.read_text()
        assert {line for line in data.splitlines() if line.startswith("preset ")} == {
            "preset 0.1","preset 1.1","preset 1.5","preset 4.1","preset 4.5"}, data
        assert_cue(data,1,75,(1,5))
        # The imported Color 4.5 is the *second physical color attribute*, not
        # dimmer, not the first color entry, and not shifted to Beam 5.
        assert "pa 1 COLORRGB2 66\n" in data, data
        assert "plabel 4.5 Color fifth\n" in data, data
        assert hashlib.sha256(native.read_bytes()).digest()==original

        log2 = run(saved,["Clear","Clear","Clear","Fixture 1","Preset 4.5",
                          "Preset 1.5","Store Sequence 1 Cue 2",f"Save {reopened}"])
        for good in ("Preset 4.5","Preset 1.5","Store Sequence 1 Cue 2",f"Save {reopened}"):
            assert f"command={good} ok=1" in log2, log2
        text = reopened.read_text()
        assert_cue(text,2,75,(1,5))
        assert {line for line in text.splitlines() if line.startswith("preset ")} == {
            "preset 0.1","preset 1.1","preset 1.5","preset 4.1","preset 4.5"}, text
        # A saved authored mixed preset may contain a selection-relative
        # dimmer (key zero) as well as an actual mapped color source. Recall
        # via the same command path must not use up the target with key zero.
        mixed = root/"mixed-own.show"
        mixed_saved = root/"mixed-roundtrip.show"
        assert data.count("preset 4.5\n")==1
        mixed.write_text(data.replace("preset 4.5\n","preset 4.5\npv 0 42\n"))
        m = run(mixed,["Clear","Clear","Clear","Fixture 1","Preset 4.5","Store Sequence 1 Cue 3",f"Save {mixed_saved}"])
        assert "command=Preset 4.5 ok=1" in m and "command=Store Sequence 1 Cue 3 ok=1" in m, m
        mixed_data = mixed_saved.read_text()
        assert_cue(mixed_data,3,42,(4,5))

        bad = root/"wrong-index.show.gz"
        build(bad,True)
        refused = root/"refused.show"
        log3 = run(bad,["Fixture 1","Preset 1.1","Preset 4.5",f"Save {refused}"])
        assert "command=Preset 1.1 ok=0" in log3 and "command=Preset 4.5 ok=0" in log3, log3
        assert not any(line.startswith("preset ") for line in refused.read_text().splitlines())
        print("Native sparse Dimmer/Color preset addresses, real attribute recall, refusal and own-show round-trip PASS")


if __name__=="__main__":
    main()

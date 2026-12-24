"""Generate minimal native-shaped synthetic containers; no vendor fixtures needed."""
import gzip
import pathlib
import struct
import subprocess
import sys
import tempfile

def build(path, addresses):
    b = bytearray(b"MA DATA\0" + struct.pack("<I", 0x03093f0b))

    def record(kind, payload=b"", children=()):
        start = len(b)
        b.extend(struct.pack("<IQ", kind, 0))
        b.extend(payload)
        if children:
            b.extend(struct.pack("<I", len(children)))
            for child in children:
                record(*child)
        struct.pack_into("<Q", b, start + 4, len(b))

    def channel(address):
        body = bytearray(68)
        struct.pack_into("<I", body, 28, address)
        return (47, body)

    sub = bytearray(68)
    struct.pack_into("<I", sub, 32, 49)  # legacy hypothesis would light 49 instead of 367
    # Two real fixture children make the outer child block decisive; otherwise
    # the generic tree heuristic can flatten the nested channel block.
    record(45, b"", [(46, sub, [channel(a) for a in addresses]), (46, bytes(sub))])
    cue = bytearray(84)
    struct.pack_into("<I", cue, 64, 0x2001)
    struct.pack_into("<I", cue, 76, 0)
    struct.pack_into("<f", cue, 80, 65.0)
    record(93, b"", [(95, cue)])
    path.write_bytes(gzip.compress(b))

def main():
    cli = pathlib.Path(sys.argv[1]).resolve()
    offscreen = pathlib.Path(sys.argv[2]).resolve()
    with tempfile.TemporaryDirectory() as td:
        root = pathlib.Path(td)
        for tag, addresses, expected in (("valid", [366,365], True), ("conflicting", [366,366], False)):
            native = root / (tag + ".show.gz")
            saved = root / (tag + ".show")
            png = root / (tag + ".png")
            build(native, addresses)
            subprocess.run([str(cli), "--check", str(native)], check=True)
            out = subprocess.run([str(offscreen), str(png), str(native), "", "Go Cue 1", f"Save {saved}", "submit"],
                                 check=True, capture_output=True, text=True)
            assert "ok=0" not in out.stdout, out.stdout
            data = saved.read_text()
            if expected:
                assert "patch 1 universe=1 address=366 footprint=2" in data, data
                assert "ch 367 65" in data, data
                assert "ch 49 " not in data, data
            else:
                assert "\npatch " not in data and "\nch " not in data, data
            if expected:
                # The native cue addresses are absolute: a repatch must not silently
                # move the fixture while the cue stays at the old wire address.
                before = native.read_bytes()
                denied = subprocess.run([str(offscreen), str(png), str(native), "",
                    "Patch Fixture 1 At Universe 1 Address 400",
                    "Go Cue 1", f"Save {saved}", "submit"],
                    check=True, capture_output=True, text=True)
                assert "command=Patch Fixture 1 At Universe 1 Address 400 ok=0" in denied.stdout, denied.stdout
                assert "absolute raw channel levels" in denied.stdout, denied.stdout
                assert saved.read_text() == data and native.read_bytes() == before
            print(f"{tag}: entrypoint patch and cue are consistent")
if __name__ == "__main__":
    main()

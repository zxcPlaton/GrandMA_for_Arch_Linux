"""Synthetic whole-product command and playback-page check, no real output."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

exe = pathlib.Path(sys.argv[1]).resolve()

def pixel(path, x, y):
    raw_png = path.read_bytes()
    chunks = []
    pos = 8
    while pos < len(raw_png):
        size = struct.unpack_from(">I", raw_png, pos)[0]
        kind = raw_png[pos+4:pos+8]
        data = raw_png[pos+8:pos+8+size]
        pos += size+12
        if kind == b"IHDR":
            width, height = struct.unpack_from(">II", data)
            assert data[8:10] == bytes((8, 2))
        if kind == b"IDAT":
            chunks.append(data)
    raw = zlib.decompress(b"".join(chunks))
    stride = width*3+1
    assert raw[y*stride] == 0 and x < width and y < height
    start = y*stride+1+x*3
    return raw[start:start+3]

with tempfile.TemporaryDirectory() as work:
    root = pathlib.Path(work)
    show = root / "synthetic.show"
    show.write_text("gma2port-show 1\n" + "".join(
        f'executor {i} "Slot {i}" seq={i} fader={int(i>30)} on=0 button=Go\n'
        for i in range(1, 61)))
    for kind, y in (("Playback Big", 308), ("Playback Small", 288), ("Playback", 288)):
        pixels = []
        for page in (1, 2):
            png = root / f"frame{page}.png"
            # Build the three-window comparison through the production dispatcher.
            # The operator no longer inherits convenience sheets on fresh load.
            commands = ["Window 2 Fixture Sheet", "Window 3 Channel Sheet",
                        f"Window 1 {kind}", f"Page {page}", "Fixture 2 At 65 Please",
                        "Store Group 9", "Store Preset 5", "Go Cue 123456"]
            proc = subprocess.run([str(exe), str(png), str(show), "", *commands, "submit"],
                                  check=True, capture_output=True, text=True)
            responses = [line for line in proc.stdout.splitlines() if line.startswith("command=")]
            assert len(responses) == len(commands), responses
            for i, command in enumerate(commands):
                assert responses[i].startswith(f"command={command} ok={int(i<len(commands)-1)} "), responses
            pixels.append(pixel(png, 14, y))
        assert pixels == [b"\x00\x00\x00", b"\xff\xff\x00"], (kind, pixels)
    print("ok: actual offscreen command results and page-1/page-2 fader pixels in three windows")

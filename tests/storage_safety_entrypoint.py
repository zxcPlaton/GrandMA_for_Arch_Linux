"""Retest the historical P0 filename and failed-Load cases via the actual offscreen entry point."""
import hashlib
import pathlib
import subprocess
import sys
import tempfile
from native_patch_entrypoint import build


def main():
    exe = pathlib.Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="gma2-storage-audit-") as temp:
        root = pathlib.Path(temp)
        names = [".show.gz", "TAKE.SHOW.GZ", "show.gz", "renamed-native"]
        for name in names:
            build(root / name, [366, 365])
        originals = {name: (root / name).read_bytes() for name in names}
        neighbor = root / "safe.show.tmp"
        neighbor.write_bytes(b"FOREIGN NEIGHBOUR")
        (root / "broken.show").write_text(
            "gma2port-show 2\npatch 1 universe=1 address=1 footprint=3\n"
            "patch 2 universe=1 address=2 footprint=3\n"
        )
        (root / "broken.show.gz").write_bytes(originals[".show.gz"][:20])
        commands = [
            "Fixture 1 At 37", "Channel 10 At 50", "Store Cue 7",
            "Save before.show", "Save safe.show",
            *["Save " + name for name in names],
            "Load broken.show", "Load broken.show.gz", "Load missing.show", "Save after.show",
        ]
        p = subprocess.run([str(exe), str(root / "frame.png"), "--new", "", *commands],
                           cwd=root, text=True, capture_output=True, check=True)
        responses = [line for line in p.stdout.splitlines() if line.startswith("command=")]
        assert len(responses) == len(commands), p.stdout
        assert sum("ok=0" in line for line in responses) == 7, p.stdout
        assert all((root / name).read_bytes() == data for name, data in originals.items())
        assert neighbor.read_bytes() == b"FOREIGN NEIGHBOUR"
        assert (root / "before.show").read_bytes() == (root / "safe.show").read_bytes() == (root / "after.show").read_bytes()
        print("Four native targets, foreign temp, and failed Load state preserved exactly:",
              hashlib.sha256((root / "after.show").read_bytes()).hexdigest())


if __name__ == "__main__":
    main()

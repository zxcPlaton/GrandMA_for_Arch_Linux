"""Real offscreen acceptance probe for destructive command rejection and atomic preset Store."""
import pathlib
import subprocess
import sys
import tempfile


def main():
    offscreen = pathlib.Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="gma2-command-safety-") as temp:
        d = pathlib.Path(temp)
        before, after = d / "before.show", d / "after.show"
        rejects = [
            "Delete Preset 5.4294967297",             # atoi overflow used to alias 5.1
            "Delete Sequence 1 CUEE 2",             # typo used to erase entire sequence
            "Move Cue 1.9 At Cue 2.8 nonsense",      # fractional truncation + ignored tail
            "Move Cue 1 Thru 2 At Cue 3 Thru 4",      # backend only acted on first of list
            "Copy Cue 1 At Cue 2 nonsense",
            "Delete Cue 1 nonsense",
            "Store Sequence 1 + 2 Cue 9",
            "Store Preset 5.1 + 6.1000",            # failed second address must leave first intact
            "Store Preset 5.1 Remove",
            "Store Group 11 Fixture 2",
            "Store Cue 0",
            "Off Fixture 1 unexpected",
            "Off Preset 999",
            "Black nonsense",
            "Page 2 nonsense",
            "Patch Fixture 1.9 At Universe 1 Address 11",
            "Clear",  # releases selection; Store Group must refuse an empty selection
            "Store Group 11",
        ]
        prefix = [
            "Fixture 1 At 37", "Store Sequence 1 Cue 1", "Store Preset 5.1", "Store Group 11",
            "Fixture 1 At 60", "Store Sequence 1 Cue 2",
            "Fixture 2 At 80", "Store Sequence 2 Cue 1", f"Save {before}",
        ]
        r = subprocess.run([str(offscreen), str(d / "frame.png"), "--new", "", *prefix, *rejects, f"Save {after}"],
                           cwd=d, capture_output=True, text=True, check=True)
        # The only non-refusal among the middle commands is the Clear selection action.
        failures = [line for line in r.stdout.splitlines() if line.startswith("command=") and "ok=0" in line]
        if len(failures) != len(rejects) - 1:
            raise AssertionError(f"expected {len(rejects)-1} refusals, found {len(failures)}\n{r.stdout}\n{r.stderr}")
        data = before.read_bytes()
        assert b"preset 5.1" in data and b"pv 1 37" in data
        assert data == after.read_bytes(), "a refused command modified authored data"
        print(f"{len(failures)} destructive/invalid actions refused; exact saved state preserved")


if __name__ == "__main__":
    main()

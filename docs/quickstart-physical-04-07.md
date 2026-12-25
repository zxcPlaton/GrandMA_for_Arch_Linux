# Physical desk acceptance: official quick start 04–07

The synthetic X11 test `tests/live_quickstart_04_07_acceptance.py` starts an
independent desk from an empty show with no output flag. Only fixture/group
names and wizard form numbers are typed into their editors. All other
interactions are actual mouse clicks/drag/hold on the desk's visible controls.

Tested on the 1280×800 disposable authenticated Xvfb display after the
physical keypad separator and hold-Clear fixes and Channel sheet visual
fixes, based on `a050b0b` plus the two fixes:

1. Setup → Patch & Fixture Schedule → wizard, 40 dimmers with independent
   authored Channel IDs. Screen 2 gets a Channel Sheet; Screen 3 gets DMX.
2. Default Channel numeric keys: `1 At At`, double dot, `At 50 Please`, three
   successive Clear presses. Actual DMX-screen pixels show nonzero/zero/50%
   changes, no frame change on the first or second Clear, and exact zero
   baseline restoration on the third. `1 Thru 10 + 20 At 20`, exclusion of 5
   with dot-dot, relative +30/-50, `Off Channel 5`, and a continuous physical
   Clear hold are exercised. The hold clears while still pressed. Channel
   sheet screenshot checks the active value background, released red text
   without the background, and identical fully cleared baseline.
3. Resize the Channel Sheet, open its real empty workspace's Pools tab →
   Groups, select `5 + 7 + 9 + 11 Please` with the numeric keys, Store → first
   empty Group button, physical Assign twice → Group → type name → Please,
   Clear and recall the button. Saved group is `5 7 9 11`, named `FOH Warm`.
4. Return to Command screen, physical Select → genuinely empty mini executor
   202. Numeric keys set Channel 20 to 40; Store → Please allocates sequence 2.
   Clear fully; set Channel 20 to 80; Store → four physical Time/0 fields →
   Please appends cue 2, all four stored timing fields are zero.
5. Clear programmer, use executor's actual Go button twice and compare real
   DMX frame pixels after each Go. Backup → Save through the GUI. Saved own
   format has both exact cue values (40 and 80), executor 2 assigned sequence
   2, the group and its label, and declared timing fields.

Result: complete synthetic walk passed without typed desk commands or vendor
assets. Run locally on isolated X11 (omit loopback flag if UNIX display works):

```sh
python3 tests/live_quickstart_04_07_acceptance.py /path/to/gma2-port /path/to/Xvfb /fresh/output-dir --tcp-loopback
```

This does **not** certify original runtime matching, all twelve training
Group names, immediate keyboard naming of the last touched object, original
Sequence Executor sheet editing/labeling, all ch7 timing directions in a
single example, real output, or arbitrary native show compatibility. The
sequence creation uses the actual empty Mini Executor unassigned slot rather
than an already-preassigned default Exec1. The test saves via Backup rather
than claiming an original-format/native save. Existing backend tests cover
additional stored-show roundtrips and nonzero transition timings separately.

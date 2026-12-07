# Patch table and snap-cue emission: verified live

## What was broken

Two defects, both found by running the real window, not by reading code.

1. **No patch.** Output assumed fixture N is channel N. Every patched show was
   therefore lit on the wrong channels.
2. **Snap cues were never sent.** The window loop emitted a frame only while a
   fade was running. A cue with no fade timing completes instantly, so nothing
   was ever put on the wire — while the console still reported `Go cue 1 -> ok=1`.
   A silent success that leaves the rig dark is the worst kind of bug.

## What was fixed

1. `PatchTable` + `Patch Fixture n At Universe u Address a` on the command line.
   Addresses past channel 512 are refused instead of wrapping into the next
   universe. Once any fixture is patched, unpatched fixtures are skipped rather
   than guessed. Universe numbering is 1-based where a user sees it and converted
   once, in the sender.
2. `Console::needs_frame()` reports owed output. The window loop uses it instead
   of "is a fade running", so a snap cue is emitted.

## Live evidence

Run: Xvfb `:78`, real show `for_my_deepseek.show.gz`, UDP listener on
`127.0.0.1:6454`, keystrokes delivered to the real window id from stderr.

Commands, as the console echoed them:

```text
cmd: "patch fixture 1 at universe 1 address 10" -> ok=1 Patched fixture 1 to universe 1 address 10
cmd: "clear"                                  -> ok=1 programmer cleared
cmd: "fixture 1 at 100"                       -> ok=1 At 100.0 -> 1 fixture
cmd: "store cue 1"                            -> ok=1 Stored 1 cue(s)
cmd: "go cue 1"                               -> ok=1 Go cue 1
```

Packets received: 6 (before the fix: 1, all zeros).

```text
non-zero slots ever: [9]
last: op=0050 len=512 slot[0]=0 slot[9]=255 slot[10]=0
```

Channel 10 is 0-based slot 9, so the patched fixture landed exactly on its
patched address, and channel 1 stayed dark — which an identity mapping would have
lit instead.

## Tests

- `patch-tests`: 8 cases, including a past-512 refusal and a universe-isolation
  case that originally compared one universe with itself and could not fail.
- `console-tests`: `test_snap_cue_requests_a_frame` covers the second defect.
- 24/24 CTest targets pass, no warnings at `-Wall -Wextra -Wpedantic -Wconversion`.

## Still not true

The cue's recorded **attribute levels** are still not readable from a grandMA
show file (see `native-cue-attribute-values-gap.md`). The values played here were
programmed through the port's own command line, not loaded from the show.

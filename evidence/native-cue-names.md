# Cue and sequence names recovered (2026-12-06)

## The rule, and why it is not a guess
`DB_SEQUENCE` (class 93) has a recovered property schema:
```
93 DB_SEQUENCE 0 ... 12 name b0
```
Property 0 is `name`, a string. So the name position for class 93 is *known*,
not assumed. Measured on the real demo show, class 93's name sits at
**payload + 20** and decodes as `Channel 1`.

`DB_CUE` (class 95) has no recovered schema row. The same +20 offset decodes as
`Test Cannel 1` — which is visibly the show's own cue name. So the offset is
applied to class 95 only because it was first proven on a class we do have a
schema for.

Rejected alternative: I tried to reach the constructor via Ghidra to get the
cue property array. The retained Ghidra installation is corrupt
(`ZipException: zip file is empty` for most feature jars), so that path is not
available right now. The schema-proven offset is the honest substitute, and it
is labelled as such in the code.

## Verified output
```
$ gma2-show --cues "rpu demo show.show.gz"
sequences: 1
  @182855  Channel 1
cues: 1
  @182908  Test Cannel 1
```

## What is deliberately NOT claimed
- No fade / delay / trigger timing values. Those live in fields whose offsets
  are unproven; reading them would be guessing with plausible-looking floats.
  (The payload does contain `100.0` and `-1` sentinels, but which property each
  is is not established.)
- No cue numbers. The number may be derived from list position, not stored.
- Modern (3.0.0.0) shows return no names: the offset is only proven for the
  legacy layout, so `read_object_name` returns nullopt there instead of junk.

## Tests
`tests/cue_tests.cpp`:
- sequence name (schema-backed case) must decode — pins the known-good anchor;
- cue name must decode and contain no control bytes;
- 40 bytes of `0xFF` must yield no name at all, so a bad offset fails loudly.

CTest **13/13** in Release and **13/13** under ASan+UBSan, 0 warnings with
`-Wall -Wextra -Wpedantic -Wconversion`.

## UI
The port window now shows the real cue name in the viewport and the real
sequence name in the right pool (was: the literal word "CUE"). Viewport text
pixels went 56 -> 169 in the same region, consistent with longer real names
being drawn. Capture: `evidence/port-ui-cue-names.png`.

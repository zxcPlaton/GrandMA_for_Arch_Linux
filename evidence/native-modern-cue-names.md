# Modern cue names recovered

## What was wrong before

An earlier experiment concluded that modern (3.9.x) cue names were
unrecoverable, after testing a fixed name offset on 314 cues and getting junk.
That conclusion was **wrong in its cause, not its measurement**: the measurement
was right, the search was in the wrong place.

The name is not at a fixed offset in a modern cue body. It sits inside a nested
block, at a position that varies with the cue's size (observed at body offsets
112 to 1152 in the same show).

## What the bytes actually show

The MA string grammar recovered from `gma2onpc.exe 140339300` is
`u32 LE length + exactly that many bytes`. Scanning the whole object body for
that grammar, instead of probing one offset, finds real names:

```
@3375909  body 164  'Start'
@3411785  body 144  'Clear Faders'
@3426128  body 384  'blackout'
@3426696  body 480  'general'
@3427359  body 584  'drums'
@3424795  body 1152 'start'
```

At the byte level the pattern around one of them is:

```
... 05 00 00 00 53 74 61 72 74 30 00 ...     len=5 "Start"
```

## Why this is not curve-fitting

The same scanner, unchanged, recovers names on object classes that were never
targeted:

| class | example recovered |
|---|---|
| `DB_FIXTURE` | `[Preset] C6000XE1` |
| `DB_PRESET` | `wash move`, `red` |
| `DB_SEQUENCE` | sequence names |

If the rule were fitted to cue bodies, it would not produce sensible fixture
preset names. And a body of pure `0xFF` yields zero candidates, so binary noise
does not pass.

## Honest limits

- **160 of 314** cues in `mean girls.show.gz` yield a unique name
  (12 of 14 in `theatre_demo_show`). The rest have no candidate (127) or
  several (27).
- When a body yields **more than one** candidate, no name is reported. There is
  no evidence which string is the `name` property, and picking the first would
  be a guess presented as data. That is why 27 cues stay unnamed rather than
  wrong.
- Names with leading/trailing spaces are shown as stored (` balc w`), not
  trimmed, because trimming would hide that the field may contain padding.

## Where it is used

`read_object_name` keeps the proven fixed-offset path for legacy records and
falls back to the scanner only for modern ones, accepting only a unique
candidate. The port therefore displays real names where they exist:

```
rows=409 cue_rows=314 named_cues=160
```

## Verification
- `cue-tests` on real shows: `187 / 314 cue(s) yielded a scanned name`
  (this counts all candidates before the uniqueness rule).
- Synthetic test: a name planted at body offset 60 is found exactly; a binary
  body returns nothing.
- 17/17 CTest on a clean Release build, 0 warnings.

## Correction to record
`evidence/native-modern-cue-layout-experiment.md` states that modern cue names
are unrecovered. That file is kept as the record of what was tested and why it
failed, but its conclusion is now superseded by this one.

# Attempt 3: property id table recovered. File layout still not.

## What was actually won

The 548-descriptor route paid off in one specific way: **property ids are stored
statically in the binary, not assigned at runtime.** The earlier conclusion that
the descriptor arrays "fill at runtime" was wrong in an important detail — the
`{id, type, memberOff, name}` arrays used by `DumpProps` really are empty, but
the ids exist elsewhere, in a packed marker record.

### The record format (proven by direct reading)

`.data` holds records of 0x20 bytes. A property marker carries the id:

```text
q0 = 0            q1 = 0 or 0x100
q2 = 0x2000 | id  <-- marker: 0x200a => id 0x0a
q3 = name pointer
```

Verified on consecutive records around `CmdDelay`:

```text
0x1413cd4e0  q2=0x0000000000002009  q3=0x140fbcd78   => id 0x09
0x1413cd520  q2=0x000000000000200a  q3=0x140fbcc98   => 'CmdDelay'
0x1413cd560  q2=0x000000000000200b  q3=0x140dac27c   => 'Time'
0x1413cd5a0  q2=0x000000000000200c  q3=0x140df7fb0   => 'EffectForm'
```

Note the earlier mistake this corrected: my first scan tested
`q[2] & 0xffff0000 == 0x20000000`, which can never match because the marker is a
16-bit value (`0x200a`), not a high-word tag. Fixing that turned 0 hits into 53.

### Recovered table

`evidence/cue-property-ids.tsv` (53 ids). The timing-relevant entries:

| id | name |
| --- | --- |
| 0x04 | `Fade` |
| 0x05 | `Delay` |
| 0x07 | `OutFade` |
| 0x08 | `OutDelay` |
| 0x09 | `SnapPercent` |
| 0x0a | `CmdDelay` |
| 0x0b | `Time` |
| 0x15 | `EffectFade` |
| 0x16 | `EffectDelay` |

This is the property list of the cue/part layer, and it matches the member
offsets recovered in attempt 1 (`+0xe4`..`+0xf4`).

## Where the file layout investigation ended

With the ids known, the values were searched for in real show bytes. Result: the
timing slots are present but **empty (sentinel) in both available shows**.

- `mean girls`: all 314 cue bodies are byte-identical in the region
  `0x30..0x68` (`0xffffffff`, `-1.0`, zeros), and no aligned slot in the part
  bodies holds varying plausible times.
- `theatre_demo_show`: same constant region; a 20-slot run of `-1.0` appears at
  the end of large cue bodies, aligned by block end with **all 20 slots `-1.0`
  in every cue that has the block**.

So the sentinel block is real and structural, but nothing in these two shows
fills it. Which means: with only these fixtures, "the timings are all defaults"
and "the layout is still unknown" cannot be separated. Testing a show with
non-default fade times is required.

### What was checked and rejected along the way

- Cue bodies `0x84`/`0x98`/`0xac`/`0xc0`/`0xd4`/`0xe8` do carry varied floats,
  but they cluster on `100.0` (40, 41, 60, 38, 37, 24 occurrences) plus round
  values like `50`, `75`, `25`. Round percentages are attribute values, not fade
  times in seconds, so these are not cue timing fields.
- Part bodies hold no aligned slot with varied small fractional times at all.

## Honest status

| item | state |
| --- | --- |
| timing fields exist in the binary | proven (attempt 1) |
| their member offsets | proven: `+0xe0`..`+0xf4` |
| `-1.0` sentinel rule | proven |
| property id table | **proven, recovered (this attempt)** |
| position of the values in show files | **not established** |

The remaining requirement is a show whose cues have explicitly set fade and
delay times. Without one, any claimed offset would be untestable, and the three
earlier coincidence-shaped candidates show how easily that would pass a weak
check.

## Evidence
- `evidence/cue-property-ids.tsv` — recovered id table with descriptor addresses.
- `evidence/native-cue-timings.md` — member offsets and sentinel.
- `evidence/native-cue-timings-attempt2.md` — the engine chain and the rejected
  candidate.

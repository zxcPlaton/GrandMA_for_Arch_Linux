# Cue attribute levels: FOUND in the class-95 (DB_CUE) body

Status: **located, partially decoded**. Supersedes
`native-cue-attribute-values-gap.md`, which recorded the levels as unrecovered.
Yes — that earlier note was correct for what it examined, and wrong about where to
look. The levels are not in the cue PART; they are in the cue itself.

## Why the earlier search failed

The previous work swept class 96 (`DB_CUE_PART`), on the reasonable assumption that
the part is where a cue's picture lives. Measured now, across all 390 canonical
196-byte parts of `for_my_deepseek.show.gz`:

| fact | number |
|---|---|
| byte offsets **identical** in every part | 168 |
| byte offsets that **vary** between parts | 28 |
| first byte offset that varies, past the name/timing header | +56, and everything from +56 to +195 is constant |

A 196-byte body whose last 140 bytes are byte-for-byte identical in every cue of the
show cannot hold per-fixture levels. There is physically no room for a
fixture-sized array. The part carries timing and bookkeeping, nothing else.

A second false lead is worth recording so it is not repeated: the part body has a
regular 4-byte-stride array at +106..+186, but its contents are the constant
`0xbf800000` = **-1.0f**, i.e. a sentinel array, not values. Aligned float sweeps of
that region produced numbers like `1039144815420772450304.0` only because unaligned
reads were being interpreted as floats.

## Where the levels actually are

class 95 = `DB_CUE`. Body length is **variable**: measured 308 bytes to 11137 bytes
across 515 cues in one show. Two 8728-byte cue bodies differ in 934 bytes — that is
data, not structure.

The body is a stream of **fixed 20-byte records**. The stream starts at +96 in a
long body (after a 20-byte block at +72..+91); each record is:

| offset | meaning |
|---|---|
| +0 | flags, seen as `0x20000001`, `0x20202001`, `0x20012001` |
| +4..+11 | `0x00010001`, `0x0000ffff` — constant per record |
| +12 | `u32` **attribute id**, increasing by 1 between records |
| +16 | `float` **level in percent** |

The ids run contiguously (0x52, 0x53, 0x54, 0x55, ...). They are indices into
`DB_ATTRIBUTE` (class 33), i.e. a per-fixture channel/attribute slot.

First cue of `for_my_deepseek.show.gz`, words from +96, 20 bytes per record:

```
+096: 00002001 00010001 0000ffff 00000052 00000000   id 0x52 value 0
+116: 00002001 00010001 0000ffff 00000053 00000000   id 0x53 value 0
+156: 20202001 00010001 0000ffff 00000055 42c80000   id 0x55 value 100.00f
+168: 00000000 00002001 00010001 0000ffff 00000056   id 0x56 value 0
```

The `0x20202001` flags word marks the record that carries a nonzero value; the
`0x20000001` form carries a zero and a literal `0x00000000` at +16.

### Verified on three shows

A 20-byte-stride scan from +96, taking `u32` at +12 and `float` at +16:

`for_my_deepseek.show.gz`, cue 1 (431 records, 181 nonzero):
```
id=0x55(85)  = 100.00
id=0x64(100) = 100.00
id=0x69(105) =  50.20
id=0x73(115) =  50.20
```

`theatre_demo_show.show.gz`, cue 2: `id=0x9d(157) = 40.00`, `id=0xb5(181) = 37.26`,
`id=0xba(186) = 85.72`.

`mean girls.show.gz`, cue 2: ids 0x44, 0x46, 0x48, 0x4a, every value 100.00 — an
RGBW fixture at full, one record per colour attribute.

These are the numbers a programmer displays. Nonzero values are sparse (181 of 431
in a big cue), which matches a cue that changes only part of the rig.

## Why it is not yet wired into the output

The record stream itself is settled (20-byte stride, id at +12, value at +16). What is
still open is the mapping from the `u32` id to a **(fixture, attribute)** pair. The
ids increase by 1 per record and per show they start at a different base
(0x44 in one show, 0x52 in another, 0x9d in a third), which is consistent with a
file-local index into `DB_ATTRIBUTE`, not with a global attribute number.

Until that map is established the port must keep loading cues with timing and no
levels: writing record N to fixture N would light the wrong channels with confident
numbers, which is worse than a dark rig.

## What is proven vs assumed

Proven:
- levels are NOT in class 96 (168/196 bytes constant across 390 parts)
- class 95 bodies are variable-length and differ between cues by hundreds of bytes
- the body is a 20-byte-record stream; id at +12, float level at +16
- the extracted values are programmer numbers on three different shows
  (100.00, 50.20, 40.00, 37.26, 85.72), sparse where the cue is sparse

Assumed, not proven:
- the `u32` at the record's +12 indexes `DB_ATTRIBUTE` and therefore identifies a
  (fixture, attribute) pair; the per-record increment and per-show base support it,
  but the mapping itself is not established

## Own measurement errors, recorded

Two wrong claims were made and corrected during this investigation, both by looking at
the bytes instead of trusting the model:

1. A records-at-28-bytes reading was taken from a dump where record 3 happened to be
   followed by two words of another record. The true stride is 20; the 28 came from
   misreading `0x20202001`'s extra-looking words as part of the same record.
2. A `u32` scan reported `attr=1120403456`, which is `0x42C80000` — that is the float
   100.0 being read as an id, i.e. the scan was four bytes out of phase. Aligned
   reads at +12/+16 removed it.

A third, earlier error is recorded in the previous note: unaligned 8-byte double
sweeps made "offset 0..12 plausible in 515/515 bodies", which was an artefact.

## Consequence for the port

`evidence/native-cue-attribute-values-gap.md` remains the accurate description of
what the LOADER does today: it loads cues with timing and an empty picture, and the
tests enforce that no cue claims levels. That stays true until the record parser
lands. What changes is the reason: not "the encoding cannot be found" but
"the encoding is located and its per-record framing is not finished".

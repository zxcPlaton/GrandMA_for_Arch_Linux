# Fixture numbering: dense walk, and why the console's exact number is not recovered

Status: the numbering defect is fixed (dense), the console's exact handle number is
**not** recovered. Both statements are measured against the real show files, not
inferred.

## The defect that was fixed

Fixture numbers came from the position in the object-tree walk:

```
before:  fx=1 addr=1  fp=8
         fx=2 addr=9  fp=10
         fx=3 addr=19 fp=14
         fx=5 addr=34 fp=5     <- fx4 missing
         fx=7 addr=51 fp=7     <- fx6 missing
         fx=8 addr=58 fp=2
         fx=9 addr=60 fp=5
         fx=14 addr=69 fp=2    <- fx10..13 missing
```

The gaps appear wherever an unpatched fixture sits in the show: it consumed a walk
index and left a hole. An operator never sees a hole — the console numbers the handles
it actually has. So a gap makes a typed number name a different fixture than intended,
and the same show loaded twice can disagree about what "fixture 4" is.

Now numbered by position among the **patched** fixtures:

```
after (mean girls):     fx=1..12 addr=1,9,19,34,51,58,60,69,71,73,75,77   (no gaps)
after (theatre_demo):   fx=1..8  addr=1,10,16,41,53,78,103,128            (no gaps)
```

Total counts are unchanged (66 entries for mean girls, 33 for theatre_demo_show) and
the address ranges are unchanged, so this is a renaming, not a re-patching. Verified
after the change: 66 entries covering 376 distinct channels with **0 collisions**;
theatre 33 entries / 349 channels / 0 collisions.

## Why the console's exact number is not recovered

The console shows `101` for the first fixture in mean girls (screenshot 272:
`101 = DIM, 10 ch, 1:013`). That number is **not stored anywhere**:

| Probe | Result |
| --- | --- |
| `u32 == 101` in any of the 174 fixture payloads, **full payload** (not a prefix; records are 397–721 bytes) | 0 hits |
| `u32 == 101` in the 8 header dwords before each fixture payload | 0 hits |
| Any ascending +1 number table anywhere in the 8.8 MB container, starting 90..120, length ≥ 8 | 0 runs |
| `101` in class 91 id records (147 records, ids 66..515, 128 distinct) | absent |
| Fields that increase monotonically across fixture records | none |

So the number is computed by the console at load time from the fixture set, not read
from the file. Dense 1-based numbering is the closest reproducible rule; the console's
own offset (handles starting at 101 in this show) is an unresolved difference and is
recorded as such rather than guessed at.

## A wrong intermediate result, recorded

An early probe reported 174 "patched" fixtures for mean girls with overlapping
addresses (`order=4 addr=3` while `order=2` already covered 9..18). That was a bug in
the **probe**, not the loader: it tested the subfixture `+32` and channel `+28` shapes
in sequence instead of exclusively, so a channel's 0-based address 0-from-zero was read
as address 1. The real table, measured through `load_patch_from`, is 66 entries with
376 distinct channels and 0 collisions — a wrong chain cannot give every channel a
unique owner across 66 fixtures, so the loader's exclusivity is the correct behaviour
and the probe was the liar.

## Reproduce

```
# address table (dense numbering)
/tmp/dump "/mnt/c/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/mean girls.show.gz"

# collisions must be 0
/tmp/coll ".../mean girls.show.gz"

# light on the wire
/tmp/peek3 ".../theatre_demo_show.show.gz"
#  -> patch=33 cues=14 / go=1 Go cue 2 / universe1 nonzero=7 highest=251
```

## Test that pins it

`tests/show_patch_tests.cpp` — `ok: fixture numbers are dense with no gaps`, which
asserts the numbered set is exactly 1..N with no gaps and no repeats. Dense numbering
is an invariant of the patch table, not of one show, so the test is on the table.

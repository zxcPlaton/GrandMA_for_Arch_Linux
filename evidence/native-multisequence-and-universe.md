# Multi-sequence play and the universe question, measured

## A wrong call of mine, recorded

I ran two `Go`s on mean girls, saw zero light, and nearly reported a defect. It was not
one. Mean girls has **95 sequences**, and sequence 1 holds a single cue with no levels.
The picture is elsewhere. Running it properly:

```text
Go Sequence 95 cue 1   nonzero=10  highest=336
Go Sequence 95 cue 2   nonzero=10  highest=336
Go Sequence 95 cue 3   nonzero=15  highest=294
```

Sequence 95 carries 118 cues with levels; sequence 1 carries none. "The show plays
nothing" and "I looked at an empty sequence" are different findings, and only a second
run separated them.

## Same run: the attribute path, on a real show

```text
Fixture 2 At Gobo1 100
  parse:      kind=SetAt  attr='gobo1'
  programmer: ok, 'set 1 fixture(s) gobo1'
  wire:       channel 13 = 255
```

Channel 13 is address 9 (fixture 2's block start) plus channel offset 4. That offset
comes from the show's own attribute index at channel `+36`, not from a hand-written
profile. Fixture 2's real layout in this show starts `GOBO1WHEELOFFSET, MP_SPIN_X,
MP_SPIN_Y, MP_SPIN_Z, GOBO1, GOBO1_POS, GOBO1OFFSET, GOBO2, GOBO2_POS, ...`.

## Universe: bounded by measurement, not left "unknown"

No channel record carries a universe — every dword of all 516 channels was checked and
no such field exists. But the question can still be answered for the shows that exist:
all 34 shows in the folder were measured, and **every one fits in a single universe**.

| show | entries | highest end address |
| --- | --- | --- |
| surpriz | 76 | 508 |
| theatre al 22-10-2025 | 76 | 508 |
| for_my_deepseek | 76 | 508 |
| summerfest 10.06.2025 | 76 | 498 |
| mean girls | 66 | 416 |
| theatre_demo_show | 33 | 364 |

None crosses 512. So `universe 1` is not a guess: with these address ranges it is the
only value that produces the correct result on every show present.

What cannot be tested, and is therefore not claimed: the universe 10 with addresses
`1001..1100` from a screenshot. The operator confirmed those fixtures never existed, and
no matching records are in the file. If a show ever does cross 512, this assumption
becomes wrong and the universe would have to be recovered for real.

## Reproduce

```text
/tmp/full4 ".../mean girls.show.gz"      # multi-sequence play, 3 channels counts
/tmp/full3 ".../mean girls.show.gz"      # attribute path end to end
/tmp/allshows <each show>                # per-show highest address
```

# Cue levels: the address chain, finally measured end to end

Status: **the link is found and the levels reach the wire.** The theatre demo show
outputs a credible RGB picture; Mean Girls decodes all 314 cues with no collision.
This document records what the previous attempts got wrong, so the reasoning can be
checked rather than trusted.

## The chain

```
a level record inside the DB_CUE body      (class 95)
    carries  id   at +12  and  value at +16
    id  ==  DFS position of a DB_CHANNEL record (class 47)
DB_CHANNEL's ancestor DB_FIXTURE           (class 45)
    holds one or more DB_SUBFIXTURE records (class 46)
    the first *patched* subfixture carries the block start at +32
address == block_start + the channel's own DFS index inside the fixture
```

A fixture with no subfixture, or whose subfixtures are all `0xffffffff`, has no patch
anywhere in the file. Its channels resolve to "unpatched" and are never written: the
original console does not output them either.

## What earlier attempts got wrong

| Claim | Why it was wrong |
|---|---|
| The address is the `DB_CHANNEL` word at `+36` | That word is a counter: in the DFS order it reads 0,1,2,3,… Measured, 386 channels gave 52 distinct values, so it cannot be an address. |
| The address is `DB_SUBFIXTURE +32 + (hi−1)` | It scored 19 resolved addresses on a 386-channel show and "129 collisions", but the collision count was itself meaningless: it counted the same address recurring across *different cues*, which is not a fault. |
| `w4` at `+4` is two fields, fixture and channel | Half true. `w4` is `(hi<<16)|lo`, and the pair is in bijection with `id` (39↔39, 450↔450, 426↔426 records). It identifies the channel; it is not an address. |
| The address is a `DB_FIXTURE` word | Scanned every word and every halfword of the fixture body across the whole show. Nothing is unique inside 1..512 for patched fixtures. |
| Reliable means "no two records in the show share an address" | Wrong denominator. The only collision that matters is two records **inside one cue** claiming one address. Trust is per cue. |

## Measurements now

Decoder output, `load_summary` over the real shows:

| show | cues | trusted | with levels | untrusted | levels |
|---|---|---|---|---|---|
| theatre_demo_show | 14 | 14 | 7 | 0 | 20 |
| mean girls | 314 | 314 | 32 | 0 | 599 |
| for_my_deepseek | 515 | 392 | 37 | 123 | 261 |

Theatre cue 2 decodes to `ch50=65%, ch51=65%, ch52=65%` — three adjacent channels at
equal level, which is what an RGB wash looks like and is not something a wrong address
map produces by accident.

## What is still not right

- **Mean Girls and Deepseek load few levels** (32 and 37 cues with a picture). Their
  fixtures are mostly unpatched in the file: Mean Girls has 516 channels over 174
  fixtures, of which only 108 have a usable subfixture address. Whether those fixtures
  really have no patch or the patch lives in an object not yet decoded is **open**.
- **Deepseek has only 7 patched fixtures.** Its cue records reach 426 distinct ids but
  almost all of them point at unpatched channels. Treat Deepseek levels as unusable.
- **`for_my_deepseek` has 123 untrusted cues** — those are refused and load dark.
- **No per-part timing.** Only canonical 196-byte part bodies are read.
- **Pan/tilt degrees are decoded but the loader still drops non-percent records**, so
  no position data is output yet.

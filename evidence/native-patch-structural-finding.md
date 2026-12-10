# Why most fixtures have no patch in the show file

This is the honest closing note on the patch hunt. It records a structural finding, the
eight approaches that failed, and the conclusion I am prepared to defend.

## The finding

Counted over every `DB_FIXTURE` (class 45) in the theatre demo show:

```
fixture channel counts       base address present?
  0 channels ->  6 fixtures     -
  1 channel  -> 37 fixtures     37 of 37   (all of them)
  5 channels -> 19 fixtures      0 of 19
  7 channels ->  1 fixture       0 of 1
 12 channels ->  6 fixtures      0 of 6
```

**Every single-channel fixture is patched. Every multi-channel fixture is not.**
That is not how a working rig looks: a rig made only of single-channel dimmers plus
unpatched RGB washes and moving heads cannot be operated.

The cascade: positions (pan/tilt) all resolve to multi-channel fixtures, and every one of
their addresses is 0. So positions were never unreadable — their fixtures carry no patch.

## The eight approaches that failed

| # | Hypothesis | Measurement that killed it |
|---|---|---|
| 1 | `DB_CHANNEL +36` is the address | 386 channels gave 52 distinct values; it is a counter (0,1,2,…) |
| 2 | `DB_SUBFIXTURE +32 + (hi−1)` | Only explains the 37 single-channel fixtures |
| 3 | `DB_FIXTURE +24` is the address | 10..17, 12 distinct values, never equal to the subfixture base |
| 4 | class 59 `+116` is a fixture id, `+32` an address | 0 agreements in all three shows; `+116` runs 20,21,22,23 |
| 5 | Some word of the fixture body is the address | Scanned every 4-byte word and halfword; none is unique in 1..512 |
| 6 | The address is 0-based (0..511) | Scanned all 33 unpatched multi-channel fixtures; no word qualifies |
| 7 | class 32 `+24` is an address table | Values are 8, 5, 5 — small counters that collided with small bases |
| 8 | `DB_SUBFIXTURE +184/+188` (in range for all 43 subfixtures) | Only 3 and 6 distinct values: a type or parent id, not an address |

## The conclusion, and its confidence

Probably: **the patch is not in the show file.** On a real grandMA system the DMX patch
for a multi-channel fixture is a property of the fixture *type* plus the patch record, and
both are stored elsewhere or normalised at load by the original binary. The show file we
have carries an address only for the trivial dimmer case.

I am not stating this as proven. What is proven is that eight independent searches failed,
each with a specific measurement, and that the surviving explanation has to account for the
single/multi-channel split.

## What this changes in the product

Nothing is faked to paper over it:

- `load_patch_from` loads the 37 (theatre) / 104 (Mean Girls) / 3 (Deepseek) fixtures the
  file really patches, and leaves the rest unpatched.
- The cue level decoder writes only onto patched channels; the rest are skipped, not
  guessed.
- A cue whose records collide on one address is refused as a whole.

So a show whose multi-channel fixtures are unpatched renders partly dark. That is the
truthful behaviour. Filling in 167 invented addresses in Deepseek would light the wrong
fixtures, which is worse than a visible gap the operator can patch by hand.

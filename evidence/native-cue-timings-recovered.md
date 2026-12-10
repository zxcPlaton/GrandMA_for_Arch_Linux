# Cue fade/delay values: RECOVERED and verified

Status: **solved**. Earlier documents (`native-cue-timings-attempt2.md`,
`native-cue-timings-attempt3.md`) reported this as blocked. The blocker was
fixture data, not the format: none of the shows on disk had a cue with a
non-default fade. The user created `for_my_deepseek.show.gz` with a cue set to
fade 2.5 / delay 1.0, which gave an external expectation to test against.

## Where the values live

Inside a `DB_CUE_PART` body (class 96), at fixed offsets:

| offset | field |
|---|---|
| `+0x2c` | InFade |
| `+0x30` | OutFade |
| `+0x34` | InDelay |
| `+0x38` | OutDelay |

A slot holding the `-1.0f` sentinel (`00 00 80 bf`) means "not set". This is the
same sentinel constant the serializer was proven to compare against at
`0x14107f794` in `native-cue-timings.md`, so the file layout and the member
offsets now agree two independent ways.

## The proof

`for_my_deepseek.show.gz`: 515 cues, 515 parts, 390 with the canonical 196-byte
part body.

Every part with a set fade, read through the port's reader:

```
InFade  OutFade  InDelay  OutDelay
 15.00    -1.00     0.00     -1.00
  3.00     0.00     3.00     -1.00
  2.00    -1.00     0.00     -1.00   (three cues)
  1.00    -1.00     0.00     -1.00   (six cues)
  2.50    -1.00     0.00     -1.00
  1.50    -1.00     0.00     -1.00
  0.50     0.50     0.00     -1.00
  2.50    -1.00     1.00     -1.00   <-- the stored fade 2.5 / delay 1.0
  2.50    -1.00     1.00     -1.00   <-- (two cues)
```

The requested pair appears exactly where the user set it, and every other value
is a plausible console time (0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 15.0). No value is
negative, `NaN`, or denormal — the reader rejects those.

## The offset is only valid for the canonical part shape

Measured over the same 515 parts: 35 bodies were longer than 196 bytes and held
unrelated data at `+0x2c` (values like `6.12e+31`). Those are refused, not
misread. The reader accepts timings only from parts whose body is exactly 196
bytes, and the UI says "part layout not recognised" otherwise.

This guard matters: without it, 35 of 515 parts (6.8%) would have printed
nonsense seconds.

## Verified by

- `cue-tests` with `GMA2_TIMING_SHOW` set: asserts timing recovered, asserts the
  values are in range, asserts fade 2.5 and the 2.5/1.0 pair are found.
  Output: `timing recovered on 390 cue(s)`, `found the stored fade 2.5 / delay 1.0`.
- `gma2-port-offscreen` prints a `timing:` line for the selected cue, so the value
  is checkable as text and not only in the rendered strip.
- 17/17 CTest pass, no warnings at `-Wall -Wextra -Wpedantic -Wconversion`.

## What is still not recovered

`CueTrigger`, `SnapDelay`, `MIBMode`, per-part timing for parts beyond the first,
and timing overrides per attribute. The trigger field was not located; it is not
shown rather than guessed.

# Cue attribute values in the show file: not found (negative result)

Status: **unrecovered**. Recorded so the port does not pretend otherwise.

## What is proven

- Cue timing is stored in `DB_CUE_PART` (class 96) at fixed offsets, and the port
  reads it (`+0x2c` InFade, `+0x30` OutFade, `+0x34` InDelay, `+0x38` OutDelay,
  canonical 196-byte body). Verified against the user-supplied fixture cue with
  fade 2.5 / delay 1.0.
- Cue and sequence names are recovered (nested block scan).

## What is NOT found

The **dimmer/attribute levels** of a cue — the 0..100 % values a grandMA user
sees in the programmer and on stage.

Measured on `for_my_deepseek.show.gz` (515 cues, 515 parts):

| probe | result |
|---|---|
| class 96 (cue part) bodies, 4-byte float sweep | every canonical 196-byte body is all zeros outside the timing slots |
| class 96 children | none (parts have no child records) |
| class 45 (presets) bodies | zeros at every 4-byte alignment |
| class 47 (508 objects, fixed 68 bytes) | counters and `-1` sentinels, no levels |
| class 57 (fixtures) | name, rotation/scale floats, no DMX address, no level |

## Conclusion

Levels are not stored as plain little-endian floats in object bodies. They are
almost certainly in a packed/delta/property-stream encoding that has not been
located, or are referenced indirectly (a preset link plus a value that lives in
a pool the port does not decode yet).

Therefore:

- `Go` on a cue loaded from a real grandMA show plays **timing** but not the
  recorded light levels, because those levels were never read.
- The port does not invent levels to look complete. Where a cue has no stored
  values, output stays at zero and the UI says so.

This is the single largest remaining gap between the port and the original for a
user working with real shows.

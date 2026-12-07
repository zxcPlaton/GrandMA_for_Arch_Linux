# Cue timing fields: property table recovered, file offsets not

## What this investigation established (positively)

The cue timing fields are now **proven** to exist and to have known member
offsets in the original binary. This came out of the function that prints a cue
part, `gma2onpc.exe 0x140ae9b50`.

Decompiled source (`FUN_140ae9b50`) and the exact instructions agree:

| member offset | property name | evidence |
| --- | --- | --- |
| `+0xe4` | `CueInFade` | `MOVSS XMM2,[R13+0xe4]` ... `FUN_14034dd40(...,0x140e06ce8)` = `"CueInFade"` |
| `+0xe8` | `CueOutFade` | `MOVSS XMM0,[R13+0xe8]` ... `"CueOutFade"` |
| `+0xec` | `CueInDelay` | `MOVSS XMM2,[R13+0xec]` ... `"CueInDelay"` |
| `+0xf0` | `CueOutDelay` | `MOVSS XMM2,[R13+0xf0]` ... `"CueOutDelay"` |
| `+0xe0` | `CmdDelay` | `MOVSS XMM2,[R13+0xe0]` ... `"CmdDelay"` |
| `+0xf4` | timing scale multiplier | `MULSS XMM0,[R13+0xec]` then divided by `0x14107f360` |

The property names were resolved from their addresses, not assumed:

```
0x140e06ce8 => 'CueInFade'
0x141070198 => 'CueOutFade'
0x1410701a8 => 'CueInDelay'
0x1410701b8 => 'CueOutDelay'
0x140fbcc98 => 'CmdDelay'
0x140dac418 => 'Part'
0x140d9cc50 => '%f'
```

**Sentinel rule proven:** both `CueOutFade` and `CueOutDelay` are only stored
when `0.0 <= value`, compared against the constant at `0x14107f794`, whose bytes
are `000080bf` = **-1.0f**. So `-1.0` means "not set", and a set fade may be `0.0`.

Roughly 20 consecutive `-1.0` floats sit in the part body (observed at
`+0x68`..`+0xb4`), consistent with a block of optional timing values.

## What this investigation did NOT establish

**Where those values live inside the show file.** That is the honest blocker,
and the evidence for it is specific:

1. The property names are **not stored in the show file at all**. Searching every
   `DB_CUE` and `DB_CUE_PART` body for `CueInFade`, `CueOutFade`, `CueInDelay`,
   `CueOutDelay`, `CmdDelay`, both raw and length-prefixed, gave **0 hits**, and
   the same search over the whole decompressed show found nothing. Objects store
   values positionally, not by name.

2. The cue-part property array is **empty in the file and filled at runtime**.
   Class 96 (`DB_CUE_PART`) is registered by `0x14001acb0`, which sets:
   - `DAT_1413e1c78 = 0x60` (class id 96)
   - `_DAT_1413e1cc0 = 0x178` (object size)
   - `_DAT_1413e1d28 = &DAT_1417b0710` (property array)

   Dumping `1417b0710` for 40 entries gives `id=0 type=0 name=<null>` for every
   slot, exactly like the cue array `1417b0680` before it. The registration then
   calls `FUN_140173910(&DAT_1413e1c70)`, which is what actually populates the
   property metadata. So the table is a runtime artifact.

3. Empirical searching produced **no stable offset**. Scanning every byte
   position in 314 cue-part bodies for 5 consecutive plausible floats gave many
   positions matching 100% of cues, all of which were `0.0` padding — i.e. noise,
   not signal. Restricting to unmistakable round values (0.5, 1, 2, 3, 5, 10, 20)
   left matches at scattered positions with 1–2 occurrences out of 314, and the
   positions differed between the two shows.

   That is the same failure mode already documented for cue numbers: a formula
   that matches a handful of objects by coincidence. It is not adopted.

## Why I am not printing timings anyway

Because I cannot distinguish "this cue fades in 3.0 s" from "these four bytes
happen to be the float 3.0". The port keeps saying that timings are not
recovered, which is true, rather than showing numbers that would look right and
could be wrong per cue.

## What would actually resolve it

- Running the original binary and dumping a cue-part object's `+0xe4..+0xf4`
  while a known show is loaded, then correlating with file bytes. This requires
  executing the vendor binary, which the native route deliberately excludes.
- Recovering `FUN_140173910` (the property-registration engine) far enough to
  learn the serialization order it assigns, which would turn the "block of
  optional values" into named positions. This is a Ghidra job on a large,
  template-heavy function; it has not been done.

## Evidence
- `evidence/cue-timing-fields.txt` — decompiled `0x140ae9b50`, the
  name/value pairs and the `-1.0` comparisons.
- `evidence/cue-part-registration.txt` — decompiled `0x14001acb0` and the
  all-zero property array.

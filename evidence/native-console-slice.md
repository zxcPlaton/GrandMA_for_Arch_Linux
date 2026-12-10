# Console slice: Store -> Go -> fade -> Art-Net

Status: **working end to end**. Before this increment the port was a show viewer:
it could read cues and print their fade times, but could not play anything or
emit a single byte of DMX.

## What was added

| piece | file | proven by |
|---|---|---|
| Fade engine with delay/fade | `port/src/fade.cpp` | `fade-tests` (8 cases) |
| ArtDMX packets + UDP sender | `port/src/artnet.cpp` | `artnet-tests` (7 cases, incl. real datagram) |
| Cue store, playhead, Go | `port/src/console.cpp` | `console-tests` (6 cases) |
| Toolbar wiring + frame clock | `port/src/main.cpp` | live run, packet capture |

## The fade engine

Time is injected, never read from a clock inside the engine, so the curve is
testable without sleeping and cannot disagree with the caller about "now".

Verified behaviour:

- unset timing **snaps** (an empty fade is a jump, not a slow creep)
- a 2.5 s fade reads exactly 50% at 1.25 s
- a delay holds the start value **exactly**, then the fade begins
- a fixture that was lit and is missing from the new cue fades out to zero
  instead of vanishing from the output
- values never leave 0..100, even with a malformed target
- time going backwards does not rewind values
- a new Go mid-fade starts from the current values

## The output

ArtDMX is built as bytes matching the Art-Net 4 layout, and checked field by
field against the spec offsets rather than trusted:

```
"Art-Net\0"  OpCode 0x5000 LE  ProtVer 14 BE  Seq  Physical
SubUni LE  Length 512 BE  512 data bytes
```

Percent to DMX hits the endpoints exactly: 100% is 255, 50% is 128 (rounded, not
truncated), out-of-range fixture numbers cannot write outside the universe.

The sender opens a UDP socket and reports failure instead of throwing, so a
missing network never takes the console down.

## The end-to-end proof

`console-tests` plays a stored cue with a 1 s fade and captures every frame off a
real socket:

```
ok: end-to-end ramp over UDP: 0 64 128 191 255
```

That ramp is monotonic from 0 to 255 across five frames: the value stored in the
cue, faded over the cue's own time, delivered as real UDP datagrams.

The running X11 window was also verified: started with `--artnet`, it emitted a
genuine 512-slot ArtDMX packet (`pkt[:8] == b"Art-Net\0"`, opcode `0x5000`,
length 512) that a listener received.

## A real test hole that was closed

Every test target was being compiled with `-DNDEBUG`, so all `assert()` checks
were compiled out while CTest still reported "100% tests passed". This was not
cosmetic: a deliberately falsified assertion was built with plain `-DNDEBUG` and
**exited 0** (silently passing). With `-UNDEBUG` appended by CMake for test
targets it exits 134, so the assertion actually fires.

All test targets now carry `-UNDEBUG`.

## Honest limits

- **No patch table.** Fixture N maps to channel N. The real console reads a patch
  from the show; until that is recovered this mapping is the only one the port
  can offer, and it is labelled as a simplification.
- **Timing commands are bare only.** `Fade 2.5` / `Delay 1` set what the next
  Store records. `Cue 3 Fade 2` on an existing cue is refused rather than
  accepted and ignored.
- No effects, executor faders, timecode, or show saving.
- The port only emits Art-Net when started with `--artnet`, so it cannot
  broadcast to a rig by accident.

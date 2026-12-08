# End to end: a keystroke in the live window lights 146 DMX channels on a real socket

This is the closest thing to a rig run that can be done without a rig. Every earlier
proof covered part of the path; this one covers all of it at once.

## The chain

X11 window -> xdotool keystrokes -> command line -> console -> cue fade -> Art-Net sender
-> real UDP datagram -> separate listener process.

## Measured

```text
window: 2097153 : grandMA2 onPC (native port)

cmd: "Go Sequence 95" -> ok=1 Go cue 1

pkt377 len=530 nonzero=146 first=[(37, 128), (40, 255), (41, 255)]
pkt378 len=530 nonzero=146 first=[(37, 128), (40, 255), (41, 255)]
...
TOTAL=381 PEAK=146 FIRST=[(37, 128), (40, 255), (41, 255)]
```

- 381 ArtDMX packets received, each 530 bytes (18-byte header + 512 slots).
- Packets before the Go are all zero: correct, nothing was playing.
- After the Go the peak is **146 non-zero slots**, the same number `dmx_frame(1)` reports
  for this cue. Channel 37 at 128 is the first lit slot.
- The stream continues while the cue is live, not a single burst.

## Why the earlier attempts showed nothing, and why that was my fault

Three attempts produced an empty listener. None of them was a defect in the port:

1. The listener was bound to the wrong port (16456) while the app sent to 6454.
2. The listener was killed before it could print: `settimeout(20)` against a 3-second
   sleep, and everything was buffered. Adding `flush=True` and waiting for the process
   made the output visible.
3. `values=0` in the tick log looked like a dead show. It is the FIXTURE layer; show cues
   live in the CHANNEL layer, so a zero there is correct and says nothing about the wire.

I wrote each of these down because all three looked exactly like "the port outputs
nothing", and only checking the socket's own counters separated them from a real fault.

## What remains unproven

- No DMX node, no fixture, no operator. A real node could still reject a packet this
  program considers valid, though the layout matches Art-Net 4 and is unit-tested.
- One cue of one show, one universe. Multi-universe sending is proven separately by test.
- Xvfb has no window manager; input routing under a real compositor is untested.

# Mouse: a click on an executor button lights the rig

The keyboard path was proven before. The mouse path is the one an operator actually uses
on a console, and it had only ever been tested by calling `executor_at()` directly. This
runs the real binary and a real X click.

## Setup

`Xvfb :197` 1280x800x24, `gma2-port "<mean girls>.show.gz" --artnet 127.0.0.1:6454`,
a UDP listener started first, `xdotool mousemove` + `click 1`.

Executor geometry comes from the same function the renderer uses, so the click coordinate
is derived, not guessed:

```text
right_w = 1280 * 0.20 = 256        -> column x = 1024
top     = title_bar(26) + gap(2)   = 28
cell    = 128 x 96, two per row
button  = top third of the cell    -> y in [28, 60]
click at (1090, 44)                -> cell 0, button
```

## Result

```text
cmd: "Assign Executor 1 Sequence 95" -> ok=1 Executor 1 -> Sequence 95
go: exec=0 seq=95 ok=1 Go cue 1
TOTAL=510 PEAK=146 FIRST=[(37, 128), (40, 255), (41, 255)]
```

A single physical click produced 146 non-zero DMX slots on a real socket, the same count
`dmx_frame(1)` reports for that cue, with channel 37 at 128 as the first lit slot.

## Three wrong clicks before it worked, all mine

Each one produced a plausible-looking log line and no light:

1. `(1180, 200)` — landed on executor 3's fader: `fader: exec=3 level=0.26`.
2. `(1090, 76)` — still below the button, because the button is only the top THIRD of a
   96 px cell: `fader: exec=0 level=0.78`.
3. `(1090, 44)` — correct cell, correct button: `go: exec=0 seq=1 ok=1 Go cue 1`. That
   Go was real but sequence 1 in this show holds one cue with no levels, so the wire
   stayed dark. The click was right; the target was empty.

The third case matters: "ok=1 and the rig is dark" is exactly what a broken click looks
like. It was resolved by assigning sequence 95 — the one that carries 118 cues with
levels — to executor 1 and clicking again.

## Still unproven

No DMX node or fixture. One executor, one cue, one universe. Xvfb has no window manager,
so click routing under a real compositor is untested.

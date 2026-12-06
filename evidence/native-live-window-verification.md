# Live window verification (real X server, not offscreen)

## Why this file exists
The earlier browser evidence was rendered **offscreen**. That proves the drawing
code, but not that the X11 window path works: a window that never maps, or keys
that never reach the app, would pass an offscreen test. This records a check of
the actual window on a real X server.

## Method
WSLg display `:0`, real 3.9.60.38 show (`mean girls`). The window id is printed on
startup, because WSLg's Weston compositor does not list client windows under the
root, so `xwininfo -root -children` finds nothing even for a bare X11 window
(verified separately with a 20-line control program).

```
gma2-port 'mean girls.show.gz'
window-id: 0x600001
```

`xwininfo -id 0x600001`:

```
Width: 1280
Height: 800
Map State: IsViewable
```

Frame captured with `xwd -id`, converted to PNG by a script that parses the XWD
header correctly (see the bug below).

## Keys actually work
Key events were delivered to the window id and the app's own state trace was
read back:

| action | selection | scroll | rows |
|---|---|---|---|
| start | 0 | 0 | 409 |
| 3x Page Down | 159 | 107 | 409 |
| End | 408 | 357 | 409 |
| Home | 0 | 0 | 409 |

Page Down moves by the drawn page height, End lands on the last of 409 rows,
Home returns to the top. Selection and scroll are consistent at every step.

Pixel confirmation of the selection band (accent_dark `0xA27501`, full width):

| frame | band rows | y span |
|---|---|---|
| top of list | 13 | 50..62 |
| after End | 13 | 713..725 |

The band is present at both ends, i.e. the selected row is always drawn.

Evidence images: `port-live-window-top.png`, `port-live-window-end.png`.

## Colours of the live window
Parsed with the corrected XWD reader:

| colour | share |
|---|---|
| `0x1A1A1A` background | 59.2% |
| `0x282828` panels | 32.3% |
| `0x000000` input well / selection text | 2.7% |
| `0x303030` frames | 2.3% |
| `0xA27501` accent bars | 1.8% |
| `0x7B7B7B` dim text | 1.2% |
| `0xE8A901` accent | present |

The real onPC capture this theme came from has `0x1A1A1A` at 60.6%; the port is
at 59.2% on the same 1280x800 window.

## Three real bugs found by this check

1. **No usable window id / no capture route.** WSLg does not expose client
   windows under the root, so the earlier "capture" attempts failed silently and
   the window was never actually verified. Fixed by printing the window id with
   `XSync` after `XMapWindow`.

2. **Selection band vanished at the end of the list.** `browser_rows()` counted
   rows from `bottom - top - 24`, but the pane is passed as `bottom - top - 12`
   and the drawing loop clipped again against that smaller box. The final row was
   therefore *counted* as visible (so `End` selected it) but *never drawn*. Proof:
   after `End`, accent_dark rows inside the viewport were `[]`. Fixed by deriving
   the row count from the same pane height the renderer uses and removing the
   second clip; after the fix the band is at y=713..725. A regression test
   (`test_last_row_stays_reachable`) now asserts the selected row is always inside
   `[scroll, scroll+rows)`.

3. **My own XWD parser was wrong, and it masked both of the above.** The header
   field at index 7 is `byte_order`, not `bytes_per_line` (index 12), and pixel
   data starts after `ncolors` 12-byte colour entries (`ncolors=256` here), not
   at the 100/128-byte header end. Early pixel statistics were computed on data
   shifted by 3100 bytes and were meaningless. Two intermediate conclusions drawn
   from them — "53% pure black" and "selection band at the top after Page Down" —
   were artefacts of this bug, not port defects. The viewport colour change to
   `0x1A1A1A` stands on its own because it matches the measured capture, but the
   percentage that motivated it was misread.

Recorded plainly because a wrong measurement that is not written down becomes a
wrong "fact" quoted later.

## Status
- 14/14 CTest pass (including the new regression test), 0 warnings.
- Live, mapped, 1280x800 window with working navigation and correct colours.
- Still read-only: no programmer, Store, playback, DMX or MA-Net.

# Interactive cue browser in the native port

## What was added
The native port moved from "prints a list" to "navigable show data":
sequence/cue hierarchy in the viewport, keyboard navigation, incremental filter,
and a pixel-verified frame rendered without X11.

## Components

| file | role |
|---|---|
| `port/include/gma2port/browser.hpp` | navigation model (no X11, no pixels) |
| `port/src/browser.cpp` | filtering, selection clamping, scroll follow |
| `port/src/ui.cpp` | draws the browser rows into the viewport |
| `port/src/offscreen.cpp` | renders the frame to PNG without a display |
| `tests/browser_tests.cpp` | 11 navigation tests |

Splitting the model out of the window code is deliberate: navigation rules are
now testable without a display server, so "it looks right" is replaced by
"these specific invariants hold".

## Real data, real counts

`gma2-port --check "mean girls.show.gz"` (3.9.60.38, 8.8 MB):

```
sequences: 95
cues:      314
tree:      13395 nodes, depth 7
browser rows: 409        (95 sequence headers + 314 cues)
```

The browser is fed the recovered `gma2::SequenceEntry` hierarchy directly, so it
cannot drift from what the show reader decoded.

## Invariants proven by tests

- rows: one header per sequence, cues nested with `indent=1`, and each cue keeps
  the index of *its own* sequence (checked on sequence 2, not just the first).
- missing names render as `SEQUENCE n` / `CUE n` — an empty string would look
  like a rendering failure instead of absent data.
- selection clamps at both ends: no wrap-around, so holding a key cannot jump.
- Page Up / Page Down are bounded; page size 0 is inert.
- scroll follows selection, never scrolls past the last row, and does not scroll
  at all when the list is shorter than the viewport.
- filter is case-insensitive, keeps a sequence header when *any* of its cues
  matches, keeps the cues when only the header matches, and collapses to an
  empty list (not stale rows) when nothing matches.
- changing the filter or reloading a show resets selection and scroll.
- an empty show navigates inertly instead of crashing.

Two real bugs were caught by these tests and fixed, not worked around:
1. `move_page` rejected negative page sizes, so Page Up silently did nothing.
2. `load()` kept the previous show's filter, which could hide objects of a newly
   opened show and look like a decode failure.

## Frame verification (no display server)

WSLg's X socket dropped mid-capture, so instead of relying on a screenshot the
port now has an offscreen renderer using the *same* `Ui`/`Surface` code:

`gma2-port-offscreen frame.png` → 1280x800 PNG.

Pixel audit of the frame:

| colour | share | meaning |
|---|---|---|
| `0x1A1A1A` | 51.6% | window background (measured 60.6% on real onPC) |
| `0x282828` | 41.2% | pool panels |
| `0x303030` | 2.3% | panel frames |
| `0xA27501` | 1.8% | accent bars |
| `0xE8A901` | 0.2% | accent / selected row |
| `0x7B7B7B` | 1763 px | dim text |
| `0xEDEDED` | 143 px | primary text |

8 distinct colours total, all from the measured theme — no uninitialised or
invented colours.

**A third real bug was found this way:** the viewport was filled with `well`
(`0x000000`), making 53% of the frame pure black, which contradicts the measured
capture where the window background is `0x1A1A1A`. Fixed to use `background`;
the black share dropped to 2.7% (now only the command-line input and the selected
row). This is exactly the class of error a screenshot would hide as "looks dark".

## Honest limits
- Read-only: no Store, no playback, no DMX, no MA-Net. Navigation cannot change
  the show.
- The filter is only reachable by typing in the window build via `set_filter`;
  the current key handling shortens an existing filter with Backspace but has no
  text-entry widget yet.
- Cue names still show as `CUE n` for modern (3.9.x) shows; the name field for
  that format was not recovered (see `native-modern-cue-layout-experiment.md`).

## Status
- 14/14 CTest targets pass, including `browser-unit`.
- 0 warnings at `-Wall -Wextra -Wpedantic -Wconversion` for all port targets.
- Dependencies unchanged: `libX11`, `libz`, `libc`, `libstdc++`.

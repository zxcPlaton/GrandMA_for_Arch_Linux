# Live window crash: reversed fill range (fixed)

## Symptom

Driving the real window over Xvfb, `help` executed and then the process died.
Exit status `-11` (SIGSEGV). Only 1 of 5 typed commands ever ran.

This was found by running the actual binary, not by reading code: the unit tests
were all green, because no test drew text past the right edge at the size that
made it happen.

## Cause

`Surface::fill_rect` clamped its rectangle like this:

```cpp
const int x0 = std::max(0, x);
const int x1 = std::min(w_, x + w);
for (int yy = y0; yy < y1; ++yy)
    std::fill(row + x0, row + x1, c);
```

When a glyph started past the right edge, `x0` was greater than `x1`. `std::fill`
with a reversed range is undefined behaviour. In practice it wrote outside the
pixel buffer and corrupted the heap.

The trigger was concrete: the help message is long, so it runs far past the
window's right edge, and every glyph beyond that edge produced a reversed range.

## Fix

`fill_rect` now returns early when `x0 >= x1`, and the empty case is stated in a
comment so nobody "simplifies" it away. A checked `Surface::at(x, y)` was added so
tests can read pixels without walking off the buffer.

## Verification

- `tests/surface_tests.cpp`: 4 cases — fully off right, off left/bottom/negative
  size, a straddling rectangle that must still paint its visible part, and 400
  characters drawn off the edge. The straddling case asserts exact pixels, so a
  "fix" that simply stops drawing would fail it.
- Live rerun of the same scenario that crashed: exit `-15` (our own SIGTERM on
  shutdown) instead of `-11`, and **5 of 5 commands executed**, including `help`.
- 26/26 CTest targets pass, no warnings.

## Why this matters beyond the crash

The same class of bug was one long label away from killing the window for a user:
a long cue name, a long file path echoed in the status bar, or a wide window
resize. The guard is at the primitive every drawing call goes through, so it
covers all of them.

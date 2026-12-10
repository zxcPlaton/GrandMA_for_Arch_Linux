# Patch: what is right and what is still wrong

Measured against `mean girls.show.gz` and screenshots of the same show on the
reference console.

## Right: addresses

Every multi-channel fixture stores its own 0-based DMX address at channel +28, and
the resulting table tiles the address space with no gaps:

    fx1 -> a1 fp8     fx2 -> a9 fp10    fx3 -> a19 fp14   fx5 -> a34 fp5
    fx7 -> a51 fp7    fx8 -> a58 fp2    fx9 -> a60 fp5    fx14 -> a69 fp2

66 fixtures cover 376 channels inside the 1..416 range, with 0 collisions: every
channel has exactly one owner. A wrong chain cannot give 66 fixtures 376 uniquely
owned channels, so the address side is trustworthy. The range is not fully packed --
measured gaps are 40 of 416 for mean girls (349 of 364, 15 gaps, for theatre) -- which
is expected: each fixture owns a contiguous block and the holes are addresses nobody
in that show was patched to. (An earlier version of this file said "gap-free"; that
was wrong and was corrected after measuring it.)

## Wrong: fixture numbering

The loader numbers fixtures by tree-walk position. Screenshots of the console show
fixture 101 as a DIM with 10 channels at 1:013-1:022 and fixture 102 as a
COLORRGB with 4 channels at 1:023-1:026.

The same show through the loader gives fx2 -> a9 fp10. Ten channels, so the
footprint agrees, but the address starts at 9 instead of 13 and the fixture is
number 2 instead of 101. The walk also skips numbers outright -- fx4, fx6 and
fx10..fx13 do not appear -- so the numbering is not merely offset, it is
incomplete.

In short: the DMX side of the patch is right, the handle the operator types is
wrong. Fixture selection by number will address the correct channels only when
the two happen to line up.

## Universes

Every entry is universe 1. The show does use other universes: the console shows
fixtures in universe 10 as well. No field in a channel record carries a universe,
and 1001..1100 (the ids that would be universe 10 on that screenshot) do not
exist in the file at all, so that screenshot refers to fixtures the show does not
contain. Universe assignment is therefore unresolved rather than known to be 1.

## Not to be re-chased

- fixture ids 1001..1100: searched every class; the values occur only as
  coincidental dwords, not as records.
- a universe field inside DB_CHANNEL: no dword position holds 10 more than once
  across 376 channels.

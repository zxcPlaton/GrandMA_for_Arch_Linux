# Cue detail strip

## What this adds

Selecting a cue in the browser now shows that cue's real facts underneath the
list, instead of leaving the selection with no consequence beyond a highlight.

```text
CUE   blackout
body 556 B   parts 1   children 1
fade/delay/trigger: not recovered (property names load at runtime)
```

## Why those three numbers and nothing else

`CueEntry` gained only fields that are provable:

| field | where it comes from |
| --- | --- |
| `body_size` | record boundaries (`end_offset - payload_offset`) |
| `part_count` | children whose class is 96 (`DB_CUE_PART`) |
| `child_count` | children accepted by the exact-end structural proof |
| `children_decoded` | whether that proof succeeded at all |

Fade, delay and trigger are **deliberately absent**. Their property names are
filled at runtime in the original binary — the static property array
`1417b0680` is all zero in the file. Printing a number at some offset 0x94 and
calling it "fade" would be fabrication, so the strip says plainly that the value
is not recovered instead of showing a plausible guess.

## Structural honesty in the type

The header comment on `CueEntry` states that these are structural facts, not
interpreted properties, and names the reason the timing fields are missing. The
type therefore cannot be mistaken later for a decoded cue.

## The sequence-header case

`Browser::selected_cue()` returns `nullptr` when the selected row is a sequence
header, and `cue_detail()` draws nothing. This matters: a header has no cue
facts, and filling the strip with zeros would read as "this cue has body 0 B".

Verified by text, not by eye:

```text
filter "CUE 1"     -> detail: name=<none> body=308 parts=1 children=1 decoded=1
filter "start"     -> detail: name=Start body=333 parts=1 children=1 decoded=1
filter "blackout"  -> detail: name=blackout body=556 parts=1 children=1 decoded=1
```

The first line is an honest unknown: that cue stores no name, and the strip says
`<none>` rather than inventing one.

## A test-harness bug found while wiring this

The offscreen renderer selected a hard-coded row index (2). With a filter
active, row 2 is usually a *sequence header*, so the readout said "no cue
selected" and made the detail strip look broken. Fixed by selecting the first
non-header row. This was a defect in my verification tool, not in the port, and
it would have let me "confirm" or "deny" the feature incorrectly.

## Tests

`test_selected_cue_matches_record` builds a sequence with two cues whose bodies
differ (111 B / 1 part vs 222 B / 3 parts) and checks the returned record matches
the selected row, that a header yields `nullptr`, and that an unnamed cue keeps
`name` empty rather than gaining a placeholder.

## Status
- 17/17 CTest on a clean Release build, 0 warnings.
- Evidence frame: `port-cue-detail.png`.

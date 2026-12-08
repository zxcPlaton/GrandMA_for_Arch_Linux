# Function keys: the hard keys an operator presses instead of typing

## Why this is the interface gap that matters most

A grandMA is operated with hard keys. Clear, Store, Go, Off, Delete, Copy, Move, Update,
Full, Highlight all sit under the command line, and a programmer's hand goes there
without looking. The port had only the command line, so every one of those actions
required typing a word — and the single most frequent action on a desk, Clear, required
typing the whole word each time.

That is the difference between "works like a console" and "is a tool with a command
line", which is exactly what the user asked not to be handed.

## What was added

A strip of ten keys between the panels and the command row:

```text
CLEAR  STORE  GO  OFF  DELETE  COPY  MOVE  UPDATE  FULL  HIGH
```

Ordered by how often they are pressed, not alphabetically. Each key sends a command the
console already understood, so a key cannot do anything the command line cannot — it
only removes the typing. `HIGH` is Highlight, labelled short because the strip is 26 px
tall and a clipped label is worse than an abbreviation.

## Geometry, shared with the hit test

```text
strip y = height - status_bar(22) - command_bar(34) - strip(26) = 718
key width = width / 10, remainder spread over the first keys
CLEAR centre = (64, 731) at 1280x800
```

`function_key_rect` is used by both the renderer and the mouse handler. Drawing and
clicking therefore cannot disagree — the failure mode that a previous patch-grid change
fixed and that is worth not repeating.

`command_line()` subtracts the strip height, so the command row and everything above it
move up by exactly the strip. Adding the strip in only one place would have made the
input well and the response line overlap the keys.

## Verified live

```text
cmd: "Fixture 2 At 100" -> ok=1 At 100.0 -> 1 fixture
fn-key: Clear -> ok=1 programmer cleared
```

A physical click at (64, 731) under Xvfb on the real binary cleared the programmer. The
key inverts while held and clears on ButtonRelease, so it cannot read as latched.

## Still missing from a real desk

- No hardware encoder wheels, no touch screens, no motorised faders.
- No shift/alt modifier layer (`Shift+Clear` etc.), which doubles the key count on a desk.
- Only ten keys. A real console has dozens, including Assign, Label, Time, and the
  cue-level verbs that here still require typing.
